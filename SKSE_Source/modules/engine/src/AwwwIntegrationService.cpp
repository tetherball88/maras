#include "maras/engine/AwwwIntegrationService.h"

#include "AwwwApi.h"
#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/EngineEventHooks.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FactionReconciler.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/IntimateThreadService.h"
#include "maras/engine/LocalizationService.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/SessionEpoch.h"
#include "maras/state/WorldStore.h"

#include <Windows.h>
#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <string_view>
#include <vector>

namespace MARAS {

    namespace {

        constexpr std::string_view kEventSceneStarted = "Awww_SceneStarted";
        constexpr std::string_view kEventTouchStarted = "Awww_TouchStarted";
        constexpr std::string_view kEventSceneEnded = "Awww_SceneEnded";

    }  // namespace

    AwwwIntegrationService& AwwwIntegrationService::GetSingleton() {
        static AwwwIntegrationService instance;
        return instance;
    }

    void AwwwIntegrationService::RegisterSkseMessagingListener(const SKSE::LoadInterface* skse) {
        if (messagingRegistered_.exchange(true, std::memory_order_acq_rel)) {
            return;
        }
        const bool awwwLoaded = skse
            ? (skse->GetPluginInfo("Awww") != nullptr)
            : (::GetModuleHandleW(L"Awww.dll") != nullptr);
        if (!awwwLoaded) {
            MARAS_LOG_DEBUG("[AwwwIntegration] Optional SKSE plugin 'Awww' not loaded; skipping messaging listener");
            return;
        }
        const auto* messaging = SKSE::GetMessagingInterface();
        if (!messaging) {
            return;
        }
        (void)messaging->RegisterListener("Awww", [](SKSE::MessagingInterface::Message* msg) {
            if (!msg || msg->type != AwwwApi::kInterfaceMessage ||
                msg->dataLen != sizeof(void*) || !msg->data) {
                return;
            }
            const auto* iface = *static_cast<const AwwwApi::InterfaceV1* const*>(msg->data);
            if (!iface || iface->version < AwwwApi::kInterfaceVersion ||
                iface->size < sizeof(AwwwApi::InterfaceV1) ||
                !iface->Refuse || !iface->Allow || !iface->Interrupt) {
                MARAS_LOG_WARN("[AwwwIntegration] Ignored incompatible Awww interface message (len={})",
                               msg->dataLen);
                return;
            }
            AwwwIntegrationService::GetSingleton().api_.store(iface, std::memory_order_release);
            MARAS_LOG_INFO("[AwwwIntegration] Connected to Awww SKSE API v{} (size={})",
                           iface->version, iface->size);
        });
    }

    void AwwwIntegrationService::RegisterModCallbackSink() {
        if (!FormCache::GetSingleton().HasAwww() && !HasApi()) {
            return;
        }
        if (sinkRegistered_.exchange(true, std::memory_order_acq_rel)) {
            return;
        }
        if (auto* src = SKSE::GetModCallbackEventSource()) {
            src->AddEventSink(this);
            MARAS_LOG_INFO(
                "[AwwwIntegration] Registered Awww ModCallbackEvent sink (hasEsp={}, hasFaction={}, hasApi={})",
                FormCache::GetSingleton().HasAwww(),
                FormCache::GetSingleton().GetAwwwRelationshipFaction() != nullptr,
                HasApi());
        } else {
            sinkRegistered_.store(false, std::memory_order_release);
            MARAS_LOG_WARN("[AwwwIntegration] SKSE ModCallbackEventSource unavailable");
        }
    }

    void AwwwIntegrationService::SyncActorRefusal(
        RE::FormID actorId,
        const State::WorldStateSnapshot& snap,
        bool isBlockedPlayerFamily) {
        const auto* api = api_.load(std::memory_order_acquire);
        if (!api || actorId == 0 || actorId == kPlayerFormID || IsSyntheticChildID(actorId)) {
            return;
        }

        const auto plan = Domain::Relationships::ComputeAwwwRefusalPlan(
            snap, Foundation::ActorId{ actorId }, isBlockedPlayerFamily);

        if (plan.mode == Domain::Relationships::AwwwRefusalMode::None) {
            bool hadPrevious = false;
            {
                std::lock_guard lock(mutex_);
                hadPrevious = appliedRefusals_.contains(actorId);
            }
            if (!hadPrevious) {
                return;
            }
            const bool lifted = api->Allow(actorId, "all");
            {
                std::lock_guard lock(mutex_);
                appliedRefusals_.erase(actorId);
            }
            MARAS_LOG_DEBUG("[AwwwIntegration] Lifted Awww refusal on {} ({:08X}, lifted={})",
                            ActorSvc::GetName(actorId), actorId, lifted);
            return;
        }

        std::string reason = Tr(plan.reasonLocKey);
        bool hadPrevious = false;
        {
            std::lock_guard lock(mutex_);
            if (const auto it = appliedRefusals_.find(actorId); it != appliedRefusals_.end()) {
                if (it->second.mode == plan.mode && it->second.reason == reason) {
                    return;
                }
                hadPrevious = true;
            }
        }

        if (hadPrevious) {
            (void)api->Allow(actorId, "all");
        }
        const std::string whatStr(plan.refuseWhat);
        const bool applied = api->Refuse(actorId, whatStr.c_str(), reason.c_str(), 0.0f);
        {
            std::lock_guard lock(mutex_);
            if (applied) {
                appliedRefusals_[actorId] = AppliedRefusal{ plan.mode, reason };
            } else {
                appliedRefusals_.erase(actorId);
            }
        }
        MARAS_LOG_DEBUG(
            "[AwwwIntegration] Applied Awww refusal mode={} ('{}') on {} ({:08X}, applied={})",
            static_cast<int>(plan.mode), whatStr, ActorSvc::GetName(actorId), actorId, applied);
    }

    void AwwwIntegrationService::ClearActorRefusal(RE::FormID actorId) {
        const auto* api = api_.load(std::memory_order_acquire);
        if (!api || actorId == 0 || actorId == kPlayerFormID || IsSyntheticChildID(actorId)) {
            return;
        }
        bool hadPrevious = false;
        {
            std::lock_guard lock(mutex_);
            hadPrevious = appliedRefusals_.contains(actorId);
        }
        if (!hadPrevious) {
            return;
        }
        (void)api->Allow(actorId, "all");
        {
            std::lock_guard lock(mutex_);
            appliedRefusals_.erase(actorId);
        }
        MARAS_LOG_DEBUG("[AwwwIntegration] Cleared Awww refusal on unregistered actor {} ({:08X})",
                        ActorSvc::GetName(actorId), actorId);
    }

    void AwwwIntegrationService::ReapplyAllRefusalsOnPostLoad() {
        if (!HasApi()) {
            return;
        }
        {
            std::lock_guard lock(mutex_);
            appliedRefusals_.clear();
            activeSceneCaughtKeys_.clear();
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->actors || !snap->lineage) {
            return;
        }

        std::unordered_set<RE::FormID> targets;
        targets.reserve(snap->actors->AllProfiles().size() + snap->lineage->AllChildren().size());

        for (const auto& [refId, prof] : snap->actors->AllProfiles()) {
            (void)prof;
            if (!refId.IsNull() && !refId.IsPlayer() && !IsSyntheticChildID(refId.raw())) {
                targets.insert(refId.raw());
            }
        }

        for (const auto& [childId, rec] : snap->lineage->AllChildren()) {
            (void)rec;
            if (!childId.IsNull() && !childId.IsSynthetic()) {
                targets.insert(childId.raw());
            }
        }

        if (auto* processLists = RE::ProcessLists::GetSingleton()) {
            for (const auto& handle : processLists->highActorHandles) {
                if (!handle) {
                    continue;
                }
                auto actorPtr = handle.get();
                auto* actor = actorPtr.get();
                if (!actor || actor->IsPlayerRef() || actor->IsDeleted()) {
                    continue;
                }
                const RE::FormID id = actor->GetFormID();
                if (id != 0 && id != kPlayerFormID && !IsSyntheticChildID(id) &&
                    Utils::AreVanillaEngineFamily(id, kPlayerFormID)) {
                    targets.insert(id);
                }
            }
        }

        std::size_t syncedCount = 0;
        for (const RE::FormID id : targets) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            if (!actor || actor->IsDeleted()) {
                continue;
            }
            const bool isBlockedFamily = FactionReconciler::IsBlockedPlayerFamilyActor(id, *snap);
            SyncActorRefusal(id, *snap, isBlockedFamily);
            ++syncedCount;
        }

        MARAS_LOG_DEBUG("[AwwwIntegration] Reapplied Awww refusals across {} loaded actor(s) post-load",
                        syncedCount);
    }

    void AwwwIntegrationService::RefreshAppliedRefusals() {
        if (!HasApi()) {
            return;
        }
        std::vector<RE::FormID> actorIds;
        {
            std::lock_guard lock(mutex_);
            actorIds.reserve(appliedRefusals_.size());
            for (const auto& [id, _] : appliedRefusals_) {
                actorIds.push_back(id);
            }
        }
        if (actorIds.empty()) {
            return;
        }
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap) {
            return;
        }
        for (const RE::FormID id : actorIds) {
            const bool isBlockedFamily = FactionReconciler::IsBlockedPlayerFamilyActor(id, *snap);
            SyncActorRefusal(id, *snap, isBlockedFamily);
        }
    }

    void AwwwIntegrationService::Revert() noexcept {
        std::lock_guard lock(mutex_);
        appliedRefusals_.clear();
        activeSceneCaughtKeys_.clear();
    }

    RE::BSEventNotifyControl AwwwIntegrationService::ProcessEvent(
        const SKSE::ModCallbackEvent* a_event,
        RE::BSTEventSource<SKSE::ModCallbackEvent>*) {
        if (!a_event || State::IsLegacyMigrationActive()) {
            return RE::BSEventNotifyControl::kContinue;
        }

        const char* rawName = a_event->eventName.c_str();
        if (!rawName) {
            return RE::BSEventNotifyControl::kContinue;
        }
        const std::string_view eventName(rawName);
        if (eventName != kEventSceneStarted &&
            eventName != kEventTouchStarted &&
            eventName != kEventSceneEnded) {
            return RE::BSEventNotifyControl::kContinue;
        }

        const RE::FormID targetId = a_event->sender ? a_event->sender->GetFormID() : RE::FormID{ 0 };
        if (targetId == 0 || targetId == kPlayerFormID || IsSyntheticChildID(targetId)) {
            return RE::BSEventNotifyControl::kContinue;
        }

        const char* rawArg = a_event->strArg.c_str();
        std::string strArg = rawArg ? std::string(rawArg) : std::string{};
        const float numArg = a_event->numArg;

        if (eventName == kEventSceneStarted) {
            AddCurrentEpochTask("AwwwIntegration::OnSceneStarted", [this]() {
                std::lock_guard lock(mutex_);
                activeSceneCaughtKeys_.clear();
            });
        } else if (eventName == kEventTouchStarted) {
            AddCurrentEpochTask(
                "AwwwIntegration::OnTouchStarted",
                [this, targetId, strArg = std::move(strArg), numArg]() {
                    HandleTouchStartedOnMainThread(targetId, strArg, numArg);
                });
        } else if (eventName == kEventSceneEnded) {
            AddCurrentEpochTask(
                "AwwwIntegration::OnSceneEnded",
                [this, targetId, strArg = std::move(strArg), numArg]() {
                    HandleSceneEndedOnMainThread(targetId, strArg, numArg);
                });
        }

        return RE::BSEventNotifyControl::kContinue;
    }

    void AwwwIntegrationService::HandleTouchStartedOnMainThread(
        RE::FormID targetId,
        const std::string& strArg,
        float numArg) {
        if (State::IsLegacyMigrationActive()) {
            return;
        }

        const auto parsed = Domain::Relationships::ParseAwwwTouchStartedArgs(strArg, numArg);
        if (!Domain::Relationships::IsAwwwRomanticTouch(parsed.touch)) {
            return;
        }

        std::lock_guard papyrusLock(GetPapyrusMutex());

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->relationships) {
            return;
        }

        const auto candidates = Domain::Relationships::EvaluateAwwwRomanticTouchCheating(
            *snap, Foundation::ActorId{ targetId }, parsed.touch);
        if (candidates.empty()) {
            return;
        }

        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* targetActor = RE::TESForm::LookupByID<RE::Actor>(targetId);
        if (!player || !targetActor || targetActor->IsDeleted()) {
            return;
        }

        std::string firstWitnessName;
        auto* hooks = Engine::GetEngineEventHooks();

        for (const auto& cand : candidates) {
            const RE::FormID cheaterId = cand.cheaterId.raw();
            const RE::FormID victimId = cand.victimId.raw();
            const RE::FormID partnerId = cand.affairPartnerId.raw();

            auto* cheaterActor = cand.cheaterId.IsPlayer() ? static_cast<RE::Actor*>(player) : targetActor;
            auto* partnerActor = cand.affairPartnerId.IsPlayer() ? static_cast<RE::Actor*>(player) : targetActor;
            auto* victimActor = RE::TESForm::LookupByID<RE::Actor>(victimId);
            if (!IntimateThreadService::IsActorExposedToWitness(victimActor, cheaterActor)) {
                continue;
            }

            const CaughtKey key{ cheaterId, victimId, partnerId };
            {
                std::lock_guard lock(mutex_);
                if (!activeSceneCaughtKeys_.insert(key).second) {
                    continue;
                }
            }

            const std::string victimName =
                victimActor->GetDisplayFullName() ? victimActor->GetDisplayFullName() : ActorSvc::GetName(victimId);
            if (firstWitnessName.empty()) {
                firstWitnessName = victimName;
            }

            MARAS_LOG_INFO(
                "[AwwwIntegration] Romantic touch '{}' caught! cheater={:08X} ({}), partner={:08X} ({}), witness={:08X} ({})",
                parsed.touch, cheaterId, ActorSvc::GetName(cheaterId),
                partnerId, ActorSvc::GetName(partnerId), victimId, victimName);

            if (hooks) {
                (void)hooks->OnRecordIntimateCheating(cheaterId, victimId, partnerId, /*isSecret=*/false);
            }

            nlohmann::json payload;
            payload["victim"] = fmt::format("0x{:08X}", victimId);
            payload["victimName"] = victimName;
            payload["cheater"] = fmt::format("0x{:08X}", cheaterId);
            payload["cheaterName"] = cheaterActor->GetDisplayFullName()
                                         ? cheaterActor->GetDisplayFullName()
                                         : ActorSvc::GetName(cheaterId);
            payload["affairPartner"] = fmt::format("0x{:08X}", partnerId);
            payload["affairPartnerName"] = partnerActor->GetDisplayFullName()
                                               ? partnerActor->GetDisplayFullName()
                                               : ActorSvc::GetName(partnerId);
            payload["framework"] = "Awww";
            payload["threadID"] = 0;
            payload["isWalkIn"] = false;

            std::string jsonStr = payload.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
            EmitModCallbackEvent("maras_cheating_caught", std::move(jsonStr), 0.0f, victimId);

            if (hooks) {
                hooks->OnIntimateCheatingCaught(cheaterId, victimId, partnerId, "Awww", 0, /*isWalkIn=*/false);
            }
        }

        if (!firstWitnessName.empty()) {
            if (const auto* api = api_.load(std::memory_order_acquire)) {
                const std::string reason =
                    TrFmt("hud.awww_interrupt_caught", { { "witness", firstWitnessName } });
                const bool interrupted = api->Interrupt(targetId, reason.c_str(), /*a_endScene=*/true);
                MARAS_LOG_DEBUG(
                    "[AwwwIntegration] Interrupt on {} ({:08X}) after caught by {} (interrupted={})",
                    ActorSvc::GetName(targetId), targetId, firstWitnessName, interrupted);
            }
        }
    }

    void AwwwIntegrationService::HandleSceneEndedOnMainThread(
        RE::FormID targetId,
        const std::string& strArg,
        float numArg) {
        {
            std::lock_guard lock(mutex_);
            activeSceneCaughtKeys_.clear();
        }
        if (State::IsLegacyMigrationActive()) {
            return;
        }

        const auto parsed = Domain::Relationships::ParseAwwwSceneEndedArgs(strArg, numArg);

        std::lock_guard papyrusLock(GetPapyrusMutex());
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap) {
            return;
        }

        const bool isBlockedFamily = FactionReconciler::IsBlockedPlayerFamilyActor(targetId, *snap);
        const auto outcome = Domain::Relationships::EvaluateAwwwSceneEndedAffection(
            *snap, Foundation::ActorId{ targetId }, parsed, isBlockedFamily);
        if (!outcome.shouldApply) {
            return;
        }

        MARAS_LOG_DEBUG(
            "[AwwwIntegration] SceneEnded affection for {} ({:08X}): base={:.2f} (end='{}', gentle={}, rough={}, kisses={}, french={}, pecks={}, lap={}, sec={:.1f})",
            ActorSvc::GetName(targetId), targetId, outcome.baseAffection, parsed.endReason,
            parsed.gentle, parsed.rough, parsed.kisses, parsed.french, parsed.pecks, parsed.lap,
            parsed.secondsTouched);

        if (auto* hooks = Engine::GetEngineEventHooks()) {
            hooks->OnAwwwSceneEndedAffection(targetId, outcome.baseAffection);
        }
    }

}  // namespace MARAS
