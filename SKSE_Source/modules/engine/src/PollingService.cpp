#include "maras/engine/PollingService.h"

#include "RE/A/AIProcess.h"
#include "RE/D/DetectionPriorities.h"
#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/BuffReconciler.h"
#include "maras/engine/ChildIdentityClassifier.h"
#include "maras/engine/ChildrenFleeService.h"
#include "maras/engine/EngineEventHooks.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FactionReconciler.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/GlobalVarReconciler.h"
#include "maras/engine/IntimateThreadService.h"
#include "maras/engine/PackageReconciler.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/state/SpatialActorSnapshot.h"
#include "maras/state/WorldStore.h"

#include <Windows.h>
#include <mutex>
#include <string_view>

namespace MARAS {

    namespace {

        [[nodiscard]] bool IsLoadedActorWerewolfNoAlloc(
            RE::Actor* actor,
            RE::TESNPC* base,
            RE::FormID refID,
            RE::FormID baseID,
            bool isPlayer,
            const State::WorldStateSnapshot* worldSnap,
            FormCache& cache) {
            if (refID == 0 || refID == kUnknownFatherFormID) {
                return false;
            }
            if (worldSnap && worldSnap->lineage) {
                if (const auto* childRec = worldSnap->lineage->FindChild(State::ChildId{ refID });
                    childRec && childRec->hasBeastblood) {
                    return true;
                }
            }

            auto* wwChangeSpell = cache.GetWerewolfChangeSpell();
            auto* wwImmunitySpell = cache.GetWerewolfImmunitySpell();
            auto* wwBeastRace = cache.GetWerewolfBeastRace();

            if (isPlayer) {
                if (wwBeastRace && actor->GetRace() == wwBeastRace) {
                    return true;
                }
                if (wwChangeSpell && actor->HasSpell(wwChangeSpell)) {
                    return true;
                }
                if (wwImmunitySpell && actor->HasSpell(wwImmunitySpell)) {
                    return true;
                }
                return false;
            }

            if (baseID == 0x0001A692 || refID == 0x0001A693) {
                if (auto* cr13 = cache.GetCR13Quest(); cr13 && cr13->IsCompleted()) {
                    return false;
                }
            }
            if (baseID == 0x0001A694 || refID == 0x0001A695) {
                if (auto* cr14 = cache.GetCR14Quest(); cr14 && cr14->IsCompleted()) {
                    return false;
                }
            }

            if (baseID == 0x0001BDB0 || refID == 0x0001BDE7 ||
                baseID == 0x000136AC || refID == 0x0002ABBD) {
                return true;
            }

            auto* playerWwFaction = cache.GetPlayerWerewolfFaction();
            auto* wwFaction = cache.GetWerewolfFaction();
            auto* circleFaction = cache.GetCompanionsCircleFaction();
            auto* frostmoonFaction = cache.GetFrostmoonWerewolvesFaction();

            if (wwBeastRace && actor->GetRace() == wwBeastRace) {
                return true;
            }
            if (wwChangeSpell && actor->HasSpell(wwChangeSpell)) {
                return true;
            }
            if (wwImmunitySpell && actor->HasSpell(wwImmunitySpell)) {
                return true;
            }
            if (playerWwFaction && actor->IsInFaction(playerWwFaction)) {
                return true;
            }
            if (wwFaction && actor->IsInFaction(wwFaction)) {
                return true;
            }
            if (circleFaction && actor->IsInFaction(circleFaction)) {
                return true;
            }
            if (frostmoonFaction && actor->IsInFaction(frostmoonFaction)) {
                return true;
            }

            if (base) {
                if (wwBeastRace && base->race == wwBeastRace) {
                    return true;
                }
                if (auto* spellData = base->GetSpellList()) {
                    for (std::uint32_t i = 0; i < spellData->numSpells; ++i) {
                        auto* sp = spellData->spells ? spellData->spells[i] : nullptr;
                        if (sp && (sp == wwChangeSpell || sp == wwImmunitySpell)) {
                            return true;
                        }
                    }
                }
                for (const auto& f : base->factions) {
                    if (f.rank < 0 || !f.faction) {
                        continue;
                    }
                    if (f.faction == playerWwFaction ||
                        f.faction == wwFaction ||
                        f.faction == circleFaction ||
                        f.faction == frostmoonFaction) {
                        return true;
                    }
                }
            }

            return false;
        }

        [[nodiscard]] State::LoadedActorSample BuildLoadedActorSample(
            RE::Actor* actor,
            bool isPlayer,
            const State::WorldStateSnapshot* worldSnap,
            FormCache& cache,
            RE::BGSKeyword* kwActorTypeNpc,
            RE::TESFaction* trackedFaction) {
            State::LoadedActorSample sample{};
            const RE::FormID refID = actor->GetFormID();
            RE::TESNPC* base = actor->GetActorBase();
            const RE::FormID baseID = base ? base->GetFormID() : 0;

            sample.refId = State::RefId{ refID };
            sample.baseId = State::BaseId{ baseID };

            if (auto* cell = actor->GetParentCell()) {
                sample.parentCellId = State::CellId{ cell->GetFormID() };
            }
            if (auto* loc = actor->GetCurrentLocation()) {
                sample.currentLocationId = State::LocationId{ loc->GetFormID() };
            }

            auto* race = actor->GetRace();
            if (race) {
                sample.raceId = State::FormRawId{ race->GetFormID() };
            }

            const auto pos = actor->GetPosition();
            sample.x = pos.x;
            sample.y = pos.y;
            sample.z = pos.z;

            if (base) {
                const auto sex = base->GetSex();
                if (sex == RE::SEX::kFemale) {
                    sample.sex = State::ActorSex::Female;
                } else if (sex == RE::SEX::kMale) {
                    sample.sex = State::ActorSex::Male;
                }
            }

            const char* rawName = actor->GetDisplayFullName();
            if (!rawName || rawName[0] == '\0') {
                rawName = actor->GetName();
            }
            if ((!rawName || rawName[0] == '\0') && base) {
                rawName = base->GetName();
            }
            if (rawName && rawName[0] != '\0') {
                sample.SetDisplayName(std::string_view{ rawName });
            }

            const bool isDeleted = actor->IsDeleted();
            const bool is3DLoaded = actor->Is3DLoaded();

            sample.SetFlag(State::LoadedActorFlags::IsPlayer, isPlayer);
            sample.SetFlag(State::LoadedActorFlags::HasCurrentProcess, actor->GetActorRuntimeData().currentProcess != nullptr);
            sample.SetFlag(State::LoadedActorFlags::Is3DLoaded, is3DLoaded);
            sample.SetFlag(State::LoadedActorFlags::IsDead, actor->IsDead());
            sample.SetFlag(State::LoadedActorFlags::IsDisabled, actor->IsDisabled());
            sample.SetFlag(State::LoadedActorFlags::IsDeleted, isDeleted);
            sample.SetFlag(State::LoadedActorFlags::IsChild, IsEffectiveChild(actor));
            sample.SetFlag(State::LoadedActorFlags::IsInCombat, actor->IsInCombat());
            sample.SetFlag(State::LoadedActorFlags::IsInScene, actor->GetCurrentScene() != nullptr);
            sample.SetFlag(State::LoadedActorFlags::IsMannequin, Utils::IsMannequin(actor));
            sample.SetFlag(
                State::LoadedActorFlags::HasActorTypeNpc,
                race != nullptr && (!kwActorTypeNpc || race->HasKeyword(kwActorTypeNpc)));
            sample.SetFlag(
                State::LoadedActorFlags::IsPlayerTeammate,
                !isPlayer && is3DLoaded && !isDeleted && Utils::IsPlayerFollower(actor));
            sample.SetFlag(
                State::LoadedActorFlags::IsWerewolf,
                IsLoadedActorWerewolfNoAlloc(actor, base, refID, baseID, isPlayer, worldSnap, cache));
            sample.SetFlag(
                State::LoadedActorFlags::IsTrackedFaction,
                trackedFaction != nullptr && actor->IsInFaction(trackedFaction));
            sample.SetFlag(
                State::LoadedActorFlags::IsRegisteredAdult,
                worldSnap && worldSnap->actors && worldSnap->actors->IsRegisteredAdult(sample.refId));

            return sample;
        }

    }  // namespace

    PollingService& PollingService::GetSingleton() {
        static PollingService instance;
        return instance;
    }

    void PollingService::Initialize() {
        auto now = std::chrono::steady_clock::now();
        lastFastTick_ = now;
        lastSpatialSnapshot_ = now;
        lastTeammateCheck_ = now;
        lastDayCheck_ = now;
        lastChildOrderCheck_ = now;

        PublishSpatialSnapshot();

        // Initialize/reset state to current values to prevent false change events
        previousTeammates_ = GetCurrentTeammates();
        previousGameDay_ = GetCurrentGameDay();
        if (auto* cal = RE::Calendar::GetSingleton()) {
            previousGameHour_ = static_cast<int>(cal->GetHour());
        } else {
            previousGameHour_ = -1;
        }
        if (auto* player = RE::PlayerCharacter::GetSingleton()) {
            previousPlayerLevel_ = player->GetLevel();
        } else {
            previousPlayerLevel_ = 0;
        }

        // Check auto-marriage on load in case an engagement matured while away
        if (previousGameDay_ >= 0.0f) {
            const float day = previousGameDay_;
            AddCurrentEpochTask("PollingService::CheckAutoMarriageOnLoad", [day]() {
                std::lock_guard lock(GetPapyrusMutex());
                if (auto* hooks = Engine::GetEngineEventHooks()) {
                    hooks->OnPollingAutoMarriageTick(day);
                }
            });
        }

        if (!initialized_) {
            initialized_ = true;
            MARAS_LOG_INFO("PollingService initialized");
        } else {
            MARAS_LOG_INFO("PollingService state reset for game load");
        }
    }

    void PollingService::Shutdown() {
        const bool wasInitialized = initialized_;
        previousTeammates_.clear();
        previousPlayerLevel_ = 0;
        previousGameDay_ = -1.0f;
        previousGameHour_ = -1;
        lastFastTick_ = TimePoint{};
        lastSpatialSnapshot_ = TimePoint{};
        initialized_ = false;
        State::SpatialSnapshotStore::GetSingleton().Reset();
        if (wasInitialized) {
            MARAS_LOG_INFO("PollingService shutdown");
        }
    }

    void PollingService::Update() {
        if (!initialized_) {
            return;
        }
        auto* ui = RE::UI::GetSingleton();
        if (!ui || ui->GameIsPaused()) {
            MARAS_LOG_TRACE("Game is paused; skipping PollingService update");
            return;
        }

        std::lock_guard papyrusLock(GetPapyrusMutex());

        auto now = std::chrono::steady_clock::now();

        const float deltaSeconds = lastFastTick_.time_since_epoch().count() > 0
                                       ? std::clamp(std::chrono::duration<float>(now - lastFastTick_).count(), 0.0f, 1.5f)
                                       : 0.0f;
        lastFastTick_ = now;
        if (auto* hooks = Engine::GetEngineEventHooks()) {
            hooks->OnPollingFastTick(deltaSeconds);
        }

        if (now - lastSpatialSnapshot_ >= kSpatialSnapshotInterval) {
            PublishSpatialSnapshot();
            lastSpatialSnapshot_ = now;
        }

        // Check if Player leveled up (handles LevelUpMenu close, Experience mod, or console)
        CheckPlayerLevelChanged();

        // Poll active intimate threads and child flee state (~1.5s interval when active)
        IntimateThreadService::GetSingleton().Tick(now);
        ChildrenFleeService::GetSingleton().Tick(now);

        // Check teammates and sanitize player factions every 15 seconds
        if (now - lastTeammateCheck_ >= kTeammateCheckInterval) {
            CheckTeammateChanges();
            SanitizePlayerFactions();
            lastTeammateCheck_ = now;
        }

        // Check day & hour changes every 5 seconds
        if (now - lastDayCheck_ >= kDayCheckInterval) {
            CheckDayChanged();
            CheckHourChanged();
            lastDayCheck_ = now;
        }

        // Check child order expirations, child training progress, adult child travel, and memory tick every 5 seconds
        if (now - lastChildOrderCheck_ >= kChildOrderCheckInterval) {
            const float currentDay = GetCurrentGameDay();
            if (currentDay >= 0.0f) {
                if (auto* hooks = Engine::GetEngineEventHooks()) {
                    hooks->OnPollingUpdate(currentDay);
                }
            }
            lastChildOrderCheck_ = now;
        }
    }

    void PollingService::CheckTeammateChanges() {
        auto currentTeammates = GetCurrentTeammates();

        // Find added and removed teammates
        std::unordered_set<FormID> added;
        std::unordered_set<FormID> removed;

        // Find new teammates (in current but not in previous)
        for (auto formID : currentTeammates) {
            if (previousTeammates_.find(formID) == previousTeammates_.end()) {
                added.insert(formID);
            }
        }

        // Find removed teammates (in previous but not in current)
        for (auto formID : previousTeammates_) {
            if (currentTeammates.find(formID) == currentTeammates.end()) {
                removed.insert(formID);
            }
        }

        // Send event if there are changes
        if (!added.empty() || !removed.empty()) {
            MARAS_LOG_INFO("Teammate changes detected: {} added, {} removed", added.size(), removed.size());
            SendTeammateChangeEvent(added, removed);
            previousTeammates_ = std::move(currentTeammates);
            BuffReconciler::GetSingleton().ReconcilePlayerBuffs();
            for (const auto id : added) {
                FactionReconciler::GetSingleton().ReconcileActor(id);
                PackageReconciler::GetSingleton().ReconcileActor(id);
            }
            for (const auto id : removed) {
                FactionReconciler::GetSingleton().ReconcileActor(id);
                PackageReconciler::GetSingleton().ReconcileActor(id);
            }
        }
    }

    void PollingService::CheckDayChanged() {
        float currentDay = GetCurrentGameDay();
        if (currentDay < 0.0f) {
            return;
        }
        if (previousGameDay_ < 0.0f) {
            previousGameDay_ = currentDay;
            return;
        }

        // Only advance on forward day rollovers; re-sync silently if the clock moves backwards
        // (e.g., Alternate Start resetting GameDaysPassed during new-game setup).
        const int currentDayInt = static_cast<int>(currentDay);
        const int previousDayInt = static_cast<int>(previousGameDay_);
        if (currentDayInt < previousDayInt) {
            MARAS_LOG_INFO("Game day moved backwards: {} -> {} — re-syncing baseline without day-change tick",
                           previousGameDay_, currentDay);
            previousGameDay_ = currentDay;
            return;
        }

        if (currentDayInt > previousDayInt) {
            MARAS_LOG_INFO("Game day changed: {} -> {}", previousGameDay_, currentDay);

            if (auto* hooks = Engine::GetEngineEventHooks()) {
                hooks->OnPollingDayChanged(currentDay);
            }

            SendDayChangeEvent(currentDay);
            previousGameDay_ = currentDay;
        }
    }

    void PollingService::CheckHourChanged() {
        auto* cal = RE::Calendar::GetSingleton();
        if (!cal) {
            return;
        }
        const float rawHour = cal->GetHour();
        const int hourInt = static_cast<int>(rawHour);
        if (previousGameHour_ < 0) {
            previousGameHour_ = hourInt;
            return;
        }
        if (hourInt != previousGameHour_) {
            previousGameHour_ = hourInt;
            PackageReconciler::GetSingleton().EvaluateCommuteActorsOnHourChange();
            if (auto* hooks = Engine::GetEngineEventHooks()) {
                hooks->OnPollingHourChanged(rawHour, cal->GetDaysPassed());
            }
        }
    }

    void PollingService::CheckPlayerLevelChanged() {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return;
        }
        const std::uint16_t currentLevel = player->GetLevel();
        if (currentLevel == 0) {
            return;
        }
        if (previousPlayerLevel_ == 0) {
            previousPlayerLevel_ = currentLevel;
            return;
        }
        if (currentLevel != previousPlayerLevel_) {
            MARAS_LOG_INFO("Player level changed: {} -> {} — scaling active adult children",
                           previousPlayerLevel_, currentLevel);
            previousPlayerLevel_ = currentLevel;
            if (auto* hooks = Engine::GetEngineEventHooks()) {
                hooks->OnPollingRefreshChildVisuals();
            }
        }
    }

    std::unordered_set<PollingService::FormID> PollingService::GetCurrentTeammates() {
        std::unordered_set<FormID> teammates;
        const auto worldSnap = State::WorldStore::GetSingleton().Snapshot();
        const auto spatialSnap = State::SpatialSnapshotStore::GetSingleton().Snapshot();
        if (!spatialSnap) {
            return teammates;
        }

        const auto teammateIds = spatialSnap->GetPlayerTeammates(worldSnap ? worldSnap->actors.get() : nullptr);
        teammates.reserve(teammateIds.size());
        for (const auto refId : teammateIds) {
            if (!refId.IsNull()) {
                teammates.insert(refId.raw());
            }
        }

        return teammates;
    }

    float PollingService::GetCurrentGameDay() {
        auto calendar = RE::Calendar::GetSingleton();
        if (!calendar) {
            MARAS_LOG_ERROR("Calendar is null");
            return -1.0f;
        }

        return calendar->GetDaysPassed();
    }

    void PollingService::SendTeammateChangeEvent(const std::unordered_set<FormID>& added,
                                                 const std::unordered_set<FormID>& removed) {
        if (!added.empty() || !removed.empty()) {
            MARAS_LOG_INFO("Sending teammate change event: {} added, {} removed", added.size(), removed.size());
            EmitModCallbackEvent("maras_teammate_change", "", 0.0f, RE::FormID{ 0 });
        }

        // Send event for added teammates
        for (auto formID : added) {
            if (RE::TESForm::LookupByID(formID)) {
                EmitModCallbackEvent("maras_teammate_added", "", 0.0f, formID);
                MARAS_LOG_INFO("Sent maras_teammate_added event for actor {:08X}", formID);
            }
        }

        // Send event for removed teammates
        for (auto formID : removed) {
            if (RE::TESForm::LookupByID(formID)) {
                EmitModCallbackEvent("maras_teammate_removed", "", 0.0f, formID);
                MARAS_LOG_INFO("Sent maras_teammate_removed event for actor {:08X}", formID);
            }
        }
    }

    void PollingService::SendDayChangeEvent(float newDay) {
        EmitModCallbackEvent("maras_day_changed", "", newDay, RE::FormID{ 0 });
        MARAS_LOG_INFO("Sent maras_day_changed event for day {}", newDay);
    }

    void PollingService::SanitizePlayerFactions() {
        GlobalVarReconciler::GetSingleton().SyncExternalPolygamyGlobalToStore();
        FactionReconciler::GetSingleton().ReconcilePlayer();
        GlobalVarReconciler::GetSingleton().ReconcileGlobals();
    }

    void PollingService::PublishSpatialSnapshot() {
        auto* cal = RE::Calendar::GetSingleton();
        const float currentGameDay = cal ? cal->GetDaysPassed() : -1.0f;

        const auto worldSnap = State::WorldStore::GetSingleton().Snapshot();
        auto& cache = FormCache::GetSingleton();
        auto* trackedFaction = cache.GetTrackedFaction();
        static RE::BGSKeyword* s_kwActorTypeNpc =
            RE::TESForm::LookupByEditorID<RE::BGSKeyword>("ActorTypeNPC");

        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* processLists = RE::ProcessLists::GetSingleton();

        const bool skyrimNetAvailable =
            (!worldSnap || !worldSnap->settings || !worldSnap->settings->simulateNoSkyrimNet) &&
            (::GetModuleHandleW(L"SkyrimNet.dll") != nullptr);

        State::SpatialSnapshotStore::GetSingleton().Publish(
            currentGameDay,
            [&](State::SpatialActorSnapshot& outSnap) {
                const bool playerSneakingHidden =
                    skyrimNetAvailable && player && player->IsSneaking() && !player->IsInCombat();
                outSnap.SetPlayerSneakingHidden(playerSneakingHidden);

                if (player && player->GetFormID() != 0) {
                    outSnap.AddSample(BuildLoadedActorSample(
                        player,
                        /*isPlayer=*/true,
                        worldSnap.get(),
                        cache,
                        s_kwActorTypeNpc,
                        trackedFaction));
                }

                if (!processLists) {
                    return;
                }

                RE::TESObjectCELL* playerCell = (player && playerSneakingHidden) ? player->GetParentCell() : nullptr;
                const bool playerLoaded3d = player && playerSneakingHidden && player->Is3DLoaded();

                for (const auto& handle : processLists->highActorHandles) {
                    if (!handle) {
                        continue;
                    }
                    auto actorPtr = handle.get();
                    RE::Actor* actor = actorPtr.get();
                    if (!actor || actor == player || actor->GetFormID() == 0) {
                        continue;
                    }
                    outSnap.AddSample(BuildLoadedActorSample(
                        actor,
                        /*isPlayer=*/false,
                        worldSnap.get(),
                        cache,
                        s_kwActorTypeNpc,
                        trackedFaction));

                    if (playerSneakingHidden) {
                        if (actor->IsPlayerTeammate()) {
                            outSnap.AddPlayerDetector(State::RefId{ actor->GetFormID() });
                        } else if (playerLoaded3d && !actor->IsDead() && actor->Is3DLoaded() &&
                                   actor->GetActorRuntimeData().currentProcess != nullptr) {
                            auto* actorCell = actor->GetParentCell();
                            const bool sameSpace = actorCell && playerCell &&
                                                   (actorCell == playerCell ||
                                                    (actorCell->IsExteriorCell() && playerCell->IsExteriorCell()));
                            if (sameSpace &&
                                actor->RequestDetectionLevel(player, RE::DETECTION_PRIORITY::kNormal) > 0) {
                                bool unusedLos = false;
                                if (actor->HasLineOfSight(player, unusedLos)) {
                                    outSnap.AddPlayerDetector(State::RefId{ actor->GetFormID() });
                                }
                            }
                        }
                    }
                }
            });

        if (const auto publishedSnap = State::SpatialSnapshotStore::GetSingleton().Snapshot()) {
            SpatialWorldIndex::GetSingleton().SyncLoadedActorDisplayNames(*publishedSnap);
        }
    }

}  // namespace MARAS
