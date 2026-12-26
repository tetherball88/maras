#include "maras/app/BanterSceneCoordinator.h"

#include "maras/app/AffectionEventCoordinator.h"
#include "maras/app/AppContext.h"
#include "maras/app/LineageUseCases.h"
#include "maras/app/RelationshipUseCases.h"
#include "maras/domain/agency/BanterPlanner.h"
#include "maras/domain/relationships/InfidelityRules.h"
#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/PromptStringsLoader.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldStore.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <limits>
#include <numbers>
#include <vector>

namespace MARAS::App {

    namespace {

        [[nodiscard]] std::string FormatHexFormId(RE::FormID id) {
            return (id != 0) ? std::format("0x{:08X}", id) : std::string{};
        }

        [[nodiscard]] RE::Actor* ResolveBanterActor(Foundation::ActorId actorId) noexcept {
            if (actorId.IsNull()) {
                return nullptr;
            }
            if (actorId.IsPlayer()) {
                return RE::PlayerCharacter::GetSingleton();
            }
            if (!actorId.HasPhysicalActor()) {
                return nullptr;
            }
            return RE::TESForm::LookupByID<RE::Actor>(actorId.raw());
        }

        [[nodiscard]] bool IsValidSceneXMarker(RE::TESObjectREFR* markerRef) noexcept {
            auto* xMarker = FormCache::GetSingleton().GetXMarkerStatic();
            return markerRef && !markerRef->IsDeleted() && xMarker && markerRef->GetBaseObject() == xMarker;
        }

        [[nodiscard]] std::string BuildInvalidPrepareJson() {
            nlohmann::json j;
            j["valid"] = false;
            return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        }

        void ReplaceAllInPlace(std::string& target, std::string_view token, std::string_view value) {
            if (token.empty()) {
                return;
            }
            std::size_t pos = 0;
            while ((pos = target.find(token, pos)) != std::string::npos) {
                target.replace(pos, token.size(), value);
                pos += value.size();
            }
        }

        [[nodiscard]] std::string FallbackInterruptPrompt(std::string_view promptKey) {
            if (promptKey == "maras_banter_interrupt_cheating") {
                return "{{values.playerName}} just walked right up and caught you ({{values.npcName}}) mid-conversation in a secret, intimate rendezvous with {{values.otherName}} at {{values.location}}. Your affair with {{values.otherName}} is now exposed. React immediately to {{values.playerName}} in character - startled, guilty, defensive, or defiant depending on your personality and relationship.";
            }
            if (promptKey == "maras_banter_interrupt_open") {
                return "{{values.playerName}} just walked up while you ({{values.npcName}}) were talking closely with your other partner {{values.otherName}} at {{values.location}}. Since you and {{values.playerName}} have an open relationship, acknowledge {{values.playerName}} naturally in character - warm, playful, or slightly flustered depending on your personality.";
            }
            return "{{values.playerName}} just walked up and interrupted your ({{values.npcName}}) private conversation with {{values.otherName}} at {{values.location}}. Turn to {{values.playerName}} and react naturally in character.";
        }

        [[nodiscard]] std::string ResolveSceneLocationDisplayName(RE::Actor* actor) {
            if (actor) {
                if (auto* loc = actor->GetCurrentLocation()) {
                    if (const char* locName = loc->GetFullName(); locName && locName[0] != '\0') {
                        return locName;
                    }
                }
                if (auto* cell = actor->GetParentCell()) {
                    if (const char* cellName = cell->GetName(); cellName && cellName[0] != '\0') {
                        return cellName;
                    }
                }
            }
            return "Skyrim";
        }

        [[nodiscard]] std::string BuildInterruptNarrationPrompt(
            std::string_view promptKey,
            RE::FormID spouseId,
            RE::FormID otherId,
            RE::Actor* spouseActor) {
            std::string templ = Engine::PromptStringsLoader::GetSingleton().GetPrompt(promptKey);
            if (templ.empty()) {
                templ = FallbackInterruptPrompt(promptKey);
            }
            const std::string spouseName = ActorSvc::GetName(spouseId);
            const std::string playerName = ActorSvc::GetName(Foundation::kPlayerRefRawId);
            const std::string otherName = ActorSvc::GetName(otherId);
            const std::string locationName = ResolveSceneLocationDisplayName(spouseActor);
            ReplaceAllInPlace(templ, "{{values.npcName}}", spouseName);
            ReplaceAllInPlace(templ, "{{values.playerName}}", playerName);
            ReplaceAllInPlace(templ, "{{values.otherName}}", otherName);
            ReplaceAllInPlace(templ, "{{values.location}}", locationName);
            return templ;
        }

        [[nodiscard]] bool AreActorsInSameSpace(RE::Actor* a, RE::Actor* b) noexcept {
            if (!a || !b) {
                return false;
            }
            auto* cellA = a->GetParentCell();
            auto* cellB = b->GetParentCell();
            if (!cellA || !cellB) {
                return false;
            }
            if (cellA->IsInteriorCell() || cellB->IsInteriorCell()) {
                return cellA == cellB;
            }
            auto* worldA = a->GetWorldspace();
            auto* worldB = b->GetWorldspace();
            return worldA != nullptr && worldA == worldB;
        }

        [[nodiscard]] bool IsPlayerNearSceneParticipants(
            RE::Actor* player,
            RE::Actor* npc1,
            RE::Actor* npc2,
            float maxDistance) noexcept {
            if (!player || !player->GetParentCell()) {
                return false;
            }
            const auto playerPos = player->GetPosition();
            auto checkActor = [&](RE::Actor* a) noexcept -> bool {
                if (!a || a->IsDeleted() || !a->Is3DLoaded() || !AreActorsInSameSpace(player, a)) {
                    return false;
                }
                return playerPos.GetDistance(a->GetPosition()) <= maxDistance;
            };
            return checkActor(npc1) || checkActor(npc2);
        }

        void CommitBanterAffairCaught(
            RE::FormID cheaterId,
            RE::FormID affairPartnerId,
            RE::FormID victimId,
            bool emitTalkingCaughtEffects,
            bool suppressCaughtNarration = true) {
            if (cheaterId == 0 || affairPartnerId == 0) {
                return;
            }
            const bool skyrimNetAvail = GetSkyrimNetGateway().IsAvailable();
            if (skyrimNetAvail && suppressCaughtNarration) {
                GetSkyrimNetGateway().SuppressNextActionNarration(5.0f);
            }
            const bool newlyDiscovered = RelationshipUseCases::GetSingleton().SetCheatingDiscovered(
                cheaterId, affairPartnerId, "caught", victimId);
            if (!newlyDiscovered || !emitTalkingCaughtEffects || victimId == 0) {
                return;
            }
            if (skyrimNetAvail) {
                GetSkyrimNetGateway().EmitCheatingCaught(
                    victimId, cheaterId, affairPartnerId, /*isWalkIn=*/false);
                if (!suppressCaughtNarration) {
                    GetSkyrimNetGateway().SuppressNextActionNarration(5.0f);
                }
                GetSkyrimNetGateway().RecordInfidelityEvent(
                    cheaterId, victimId, affairPartnerId, "caught_rendezvous", /*isWalkIn=*/false);
            }
            AffectionEventCoordinator::GetSingleton().OnCheatingCaught(cheaterId, victimId);
        }

    }  // namespace

    BanterSceneCoordinator& BanterSceneCoordinator::GetSingleton() {
        static BanterSceneCoordinator instance;
        return instance;
    }

    std::string BanterSceneCoordinator::PrepareBanterScene(
        RE::Actor* npc1In,
        RE::Actor* npc2In,
        std::string_view forcedScenario,
        bool hasSexFramework,
        bool hasBedsNearby) {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!npc1In || !npc2In || !player) {
            return BuildInvalidPrepareJson();
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->settings || !snap->relationships) {
            return BuildInvalidPrepareJson();
        }

        const auto* npc1Cell = npc1In->GetParentCell();
        Domain::Agency::BanterSceneSetupInput input{};
        input.npc1 = Foundation::ActorId{ npc1In->GetFormID() };
        input.npc2 = Foundation::ActorId{ npc2In->GetFormID() };
        input.forcedScenario = forcedScenario;
        input.cheatingEnv.hasSexFramework = hasSexFramework;
        input.cheatingEnv.isInterior = npc1Cell && npc1Cell->IsInteriorCell();
        input.cheatingEnv.hasBedsNearby = hasBedsNearby;
        input.cheatingEnv.allowCaught = true;

        auto rng = LineageUseCases::MakeEngineRng();
        const auto plan = Domain::Agency::PlanBanterSceneSetup(*snap, input, rng);
        if (!plan.valid) {
            return BuildInvalidPrepareJson();
        }

        RE::Actor* npc1 = ResolveBanterActor(plan.npc1);
        RE::Actor* npc2 = ResolveBanterActor(plan.npc2);
        RE::Actor* npc1MainPartner = ResolveBanterActor(plan.npc1MainPartner);
        RE::Actor* npc2MainPartner = ResolveBanterActor(plan.npc2MainPartner);
        if (!npc1 || !npc2) {
            return BuildInvalidPrepareJson();
        }

        if (npc1->GetCurrentScene() != nullptr || npc2->GetCurrentScene() != nullptr) {
            MARAS_LOG_DEBUG(
                "[BanterSceneCoordinator] PrepareBanterScene aborted: actor already in scene ({:08X}, {:08X})",
                npc1->GetFormID(),
                npc2->GetFormID());
            return BuildInvalidPrepareJson();
        }
        if (plan.isCheating && npc1MainPartner && npc1MainPartner->GetCurrentScene() != nullptr) {
            MARAS_LOG_DEBUG(
                "[BanterSceneCoordinator] PrepareBanterScene aborted: npc1MainPartner {:08X} already in scene",
                npc1MainPartner->GetFormID());
            return BuildInvalidPrepareJson();
        }

        auto* playerCell = player->GetParentCell();
        const bool npc1Same = (npc1->GetParentCell() == playerCell);
        const bool npc2Same = (npc2->GetParentCell() == playerCell);
        if (!npc1Same && !npc2Same && !plan.isForced) {
            MARAS_LOG_DEBUG(
                "[BanterSceneCoordinator] PrepareBanterScene aborted: neither {:08X} nor {:08X} in player cell",
                npc1->GetFormID(),
                npc2->GetFormID());
            return BuildInvalidPrepareJson();
        }

        nlohmann::json movedActors = nlohmann::json::array();
        auto* xMarker = FormCache::GetSingleton().GetXMarkerStatic();
        const auto existingMovedSnap = State::WorldStore::GetSingleton().Snapshot();
        auto moveNpc = [&movedActors, &existingMovedSnap, xMarker](RE::Actor* npc, RE::Actor* target) {
            if (!npc || !target || npc->IsPlayerRef()) {
                return;
            }
            if (xMarker) {
                bool hasValidExistingMarker = false;
                if (existingMovedSnap && existingMovedSnap->cooldowns) {
                    const auto it =
                        existingMovedSnap->cooldowns->movedSceneActors.find(Foundation::ActorId{ npc->GetFormID() });
                    if (it != existingMovedSnap->cooldowns->movedSceneActors.end() && !it->second.IsNull()) {
                        if (auto* existingRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(it->second.raw());
                            IsValidSceneXMarker(existingRef)) {
                            hasValidExistingMarker = true;
                        }
                    }
                }
                if (!hasValidExistingMarker) {
                    if (auto marker = npc->PlaceObjectAtMe(xMarker, true)) {
                        State::WorldStore::GetSingleton().Modify(
                            [npcId = npc->GetFormID(), markerId = marker->GetFormID()](State::WorldState& ws) {
                                ws.cooldowns.Write().movedSceneActors[Foundation::ActorId{ npcId }] =
                                    Foundation::RefId{ markerId };
                            });
                    }
                }
            } else {
                MARAS_LOG_WARN("[BanterSceneCoordinator] XMarker static not cached; cannot record return marker for {:08X}",
                               npc->GetFormID());
            }
            npc->MoveTo(target);
            npc->EvaluatePackage();
            movedActors.push_back(FormatHexFormId(npc->GetFormID()));
        };

        if (plan.needsPartnerMove && npc1MainPartner && !npc1MainPartner->IsPlayerRef()) {
            moveNpc(npc1MainPartner, player);
        }

        if (!npc1Same && !npc2Same) {
            moveNpc(npc1, player);
            moveNpc(npc2, npc1);
        } else if (!npc1Same) {
            moveNpc(npc1, npc2);
        } else if (!npc2Same) {
            moveNpc(npc2, npc1);
        }

        playerCell = player->GetParentCell();
        const bool shouldExposeNpc1 =
            plan.shouldExposeNpc1Affair ||
            (plan.isCheating && npc1MainPartner && npc1MainPartner->GetParentCell() == playerCell);
        const bool deferExposureNpc1 =
            shouldExposeNpc1 && plan.npc1MainPartner.IsPlayer() && !plan.shouldSetupSexScene;
        if (shouldExposeNpc1 && !deferExposureNpc1) {
            CommitBanterAffairCaught(
                npc1->GetFormID(),
                npc2->GetFormID(),
                npc1MainPartner ? npc1MainPartner->GetFormID() : 0u,
                /*emitTalkingCaughtEffects=*/!plan.shouldSetupSexScene);
        }

        const bool shouldExposeNpc2 =
            (plan.isForced || plan.isCheating) && npc2MainPartner &&
            npc2MainPartner->GetParentCell() == playerCell;
        const bool deferExposureNpc2 =
            shouldExposeNpc2 && plan.npc2MainPartner.IsPlayer() && !plan.shouldSetupSexScene;
        if (shouldExposeNpc2 && !deferExposureNpc2) {
            CommitBanterAffairCaught(
                npc2->GetFormID(),
                npc1->GetFormID(),
                npc2MainPartner ? npc2MainPartner->GetFormID() : 0u,
                /*emitTalkingCaughtEffects=*/!plan.shouldSetupSexScene);
        }

        const bool shouldMutePartner =
            plan.shouldSetupSexScene && npc1MainPartner && !npc1MainPartner->IsPlayerRef();

        nlohmann::json result;
        result["valid"] = true;
        result["sceneKind"] = static_cast<std::int32_t>(plan.sceneKind);
        result["sceneIdx"] = plan.sceneIdx;
        result["npc1"] = FormatHexFormId(npc1->GetFormID());
        result["npc2"] = FormatHexFormId(npc2->GetFormID());
        result["npc1MainPartner"] = npc1MainPartner ? FormatHexFormId(npc1MainPartner->GetFormID()) : "";
        result["npc2MainPartner"] = npc2MainPartner ? FormatHexFormId(npc2MainPartner->GetFormID()) : "";
        result["shouldSetupSexScene"] = plan.shouldSetupSexScene;
        result["shouldMutePartner"] = shouldMutePartner;
        result["deferExposureNpc1"] = deferExposureNpc1;
        result["deferExposureNpc2"] = deferExposureNpc2;
        result["movedActors"] = std::move(movedActors);
        return result.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    }

    void BanterSceneCoordinator::NotifyBanterSceneStarted(
        RE::TESForm* sceneForm,
        std::int32_t sceneKind,
        RE::Actor* npc1,
        RE::Actor* npc2,
        bool deferExposureNpc1,
        bool deferExposureNpc2) {
        // Finalize any prior scene that did not report OnEnd before evaluating the new scene.
        NotifyBanterSceneEnded(/*wasInterruptedByPlayer=*/false, nullptr);

        if (!npc1 || !npc2) {
            return;
        }
        if (sceneKind < static_cast<std::int32_t>(Domain::Agency::BanterSceneKind::Lover) ||
            sceneKind > static_cast<std::int32_t>(Domain::Agency::BanterSceneKind::CheatingCaught)) {
            return;
        }
        const auto kindEnum = static_cast<Domain::Agency::BanterSceneKind>(sceneKind);
        if (kindEnum == Domain::Agency::BanterSceneKind::CheatingDiscovered ||
            kindEnum == Domain::Agency::BanterSceneKind::CheatingCaught) {
            // 3-person NPC-victim confrontation scenes are never interrupted as 2-person spouse banter.
            return;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap) {
            return;
        }

        const Foundation::ActorId id1{ npc1->GetFormID() };
        const Foundation::ActorId id2{ npc2->GetFormID() };
        const auto partnerMatch = Domain::Agency::ResolvePlayerPartnerInBanterScene(
            *snap, id1, id2, /*preferNpc1=*/deferExposureNpc1 && !deferExposureNpc2);
        if (!partnerMatch.hasPlayerPartner) {
            // Only track scenes involving an active romantic partner of the Player.
            return;
        }

        ActivePlayerPartnerScene tracked{};
        tracked.sceneFormId = sceneForm ? sceneForm->GetFormID() : 0u;
        tracked.sceneKind = kindEnum;
        tracked.npc1Id = id1.raw();
        tracked.npc2Id = id2.raw();
        tracked.playerPartnerId = partnerMatch.playerPartner.raw();
        tracked.otherActorId = partnerMatch.otherActor.raw();
        tracked.deferExposureNpc1 = deferExposureNpc1;
        tracked.deferExposureNpc2 = deferExposureNpc2;
        tracked.elapsedSeconds = 0.0f;
        tracked.pollCooldown = 0.5f;
        tracked.interruptWatchdogSeconds = 0.0f;
        tracked.interruptDispatched = false;
        tracked.epoch = GetSessionEpoch();

        {
            std::lock_guard lock(activeSceneMutex_);
            activeScene_ = tracked;
            hasWork_.store(true, std::memory_order_release);
        }

        MARAS_LOG_INFO(
            "[BanterSceneCoordinator] Tracking active player-partner vanilla scene {:08X} (kind={}, partner={:08X} '{}', other={:08X} '{}', deferExp=({},{}))",
            tracked.sceneFormId,
            sceneKind,
            tracked.playerPartnerId,
            ActorSvc::GetName(tracked.playerPartnerId),
            tracked.otherActorId,
            ActorSvc::GetName(tracked.otherActorId),
            deferExposureNpc1,
            deferExposureNpc2);
    }

    void BanterSceneCoordinator::NotifyBanterSceneEnded(
        bool wasInterruptedByPlayer,
        RE::TESForm* endedScene) {
        const RE::FormID endedFormId = endedScene ? endedScene->GetFormID() : 0u;
        std::optional<ActivePlayerPartnerScene> finished;
        {
            std::lock_guard lock(activeSceneMutex_);
            if (activeScene_.has_value() && endedFormId != 0u && activeScene_->sceneFormId != 0u &&
                activeScene_->sceneFormId != endedFormId) {
                return;
            }
            finished = std::move(activeScene_);
            activeScene_.reset();
            hasWork_.store(pendingReaction_.has_value(), std::memory_order_release);
        }

        if (!finished.has_value() || !IsSessionEpochCurrent(finished->epoch)) {
            return;
        }

        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* npc1 = HasPhysicalActor(finished->npc1Id) ? RE::TESForm::LookupByID<RE::Actor>(finished->npc1Id) : nullptr;
        auto* npc2 = HasPhysicalActor(finished->npc2Id) ? RE::TESForm::LookupByID<RE::Actor>(finished->npc2Id) : nullptr;

        constexpr float kNaturalEndWitnessDistance = 1500.0f;
        const bool shouldExposeDeferred =
            wasInterruptedByPlayer || IsPlayerNearSceneParticipants(player, npc1, npc2, kNaturalEndWitnessDistance);

        const bool skyrimNetAvail = GetSkyrimNetGateway().IsAvailable();
        if (shouldExposeDeferred) {
            if (finished->deferExposureNpc1) {
                CommitBanterAffairCaught(
                    finished->npc1Id,
                    finished->npc2Id,
                    Foundation::kPlayerRefRawId,
                    /*emitTalkingCaughtEffects=*/true);
            }
            if (finished->deferExposureNpc2) {
                CommitBanterAffairCaught(
                    finished->npc2Id,
                    finished->npc1Id,
                    Foundation::kPlayerRefRawId,
                    /*emitTalkingCaughtEffects=*/true);
            }
        }

        if (!wasInterruptedByPlayer || !skyrimNetAvail) {
            MARAS_LOG_DEBUG(
                "[BanterSceneCoordinator] Active player-partner scene {:08X} ended (interrupted={}, exposedDeferred={})",
                finished->sceneFormId,
                wasInterruptedByPlayer,
                shouldExposeDeferred && (finished->deferExposureNpc1 || finished->deferExposureNpc2));
            return;
        }

        auto* spouseActor = HasPhysicalActor(finished->playerPartnerId)
                                ? RE::TESForm::LookupByID<RE::Actor>(finished->playerPartnerId)
                                : nullptr;
        if (!spouseActor || !player || spouseActor->IsDeleted() || spouseActor->IsDead()) {
            return;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        const bool partnerDeferredExposure =
            (finished->playerPartnerId == finished->npc1Id && finished->deferExposureNpc1) ||
            (finished->playerPartnerId == finished->npc2Id && finished->deferExposureNpc2);
        const bool isCheatingOnPlayer =
            partnerDeferredExposure ||
            (snap && Domain::Agency::IsPartnerCheatingOnPlayerWith(
                         *snap,
                         Foundation::ActorId{ finished->playerPartnerId },
                         Foundation::ActorId{ finished->otherActorId }));
        const bool isOpenWithPlayer =
            snap && snap->relationships &&
            snap->relationships->IsPairOpen(
                Foundation::ActorId::Player(),
                Foundation::ActorId{ finished->playerPartnerId });

        const auto promptKey = Domain::Agency::SelectBanterInterruptPromptKey(
            finished->sceneKind, isCheatingOnPlayer, isOpenWithPlayer);
        std::string prompt = BuildInterruptNarrationPrompt(
            promptKey, finished->playerPartnerId, finished->otherActorId, spouseActor);

        {
            std::lock_guard lock(activeSceneMutex_);
            pendingReaction_ = PendingInterruptReaction{
                .spouseId = finished->playerPartnerId,
                .otherId = finished->otherActorId,
                .prompt = std::move(prompt),
                .remainingSeconds = 0.4f,
                .epoch = finished->epoch,
            };
            hasWork_.store(true, std::memory_order_release);
        }

        MARAS_LOG_INFO(
            "[BanterSceneCoordinator] Scheduled SkyrimNet spouse->player reaction ({}) for {:08X} ('{}') after interrupting scene {:08X}",
            promptKey,
            finished->playerPartnerId,
            ActorSvc::GetName(finished->playerPartnerId),
            finished->sceneFormId);
    }

    void BanterSceneCoordinator::CommitDeferredBanterExposureOnStartFailure(
        RE::Actor* npc1,
        RE::Actor* npc2,
        bool deferExposureNpc1,
        bool deferExposureNpc2,
        bool isForced) {
        if (!npc1 || !npc2 || (!deferExposureNpc1 && !deferExposureNpc2)) {
            return;
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        constexpr float kStartFailWitnessDistance = 1500.0f;
        if (!isForced && !IsPlayerNearSceneParticipants(player, npc1, npc2, kStartFailWitnessDistance)) {
            return;
        }

        // Do not suppress `ttm_cheating_caught` here: the CK scene failed to start and participants
        // are already unmuted, so SkyrimNet can narrate the caught moment via `ttm_cheating_caught`
        // while still suppressing any secondary `ttm_spouse_affection_change` trigger.
        if (deferExposureNpc1) {
            CommitBanterAffairCaught(
                npc1->GetFormID(),
                npc2->GetFormID(),
                Foundation::kPlayerRefRawId,
                /*emitTalkingCaughtEffects=*/true,
                /*suppressCaughtNarration=*/false);
        }
        if (deferExposureNpc2) {
            CommitBanterAffairCaught(
                npc2->GetFormID(),
                npc1->GetFormID(),
                Foundation::kPlayerRefRawId,
                /*emitTalkingCaughtEffects=*/true,
                /*suppressCaughtNarration=*/false);
        }
        MARAS_LOG_INFO(
            "[BanterSceneCoordinator] Committed deferred affair exposure after scene start failure (npc1={:08X}, npc2={:08X}, isForced={})",
            npc1->GetFormID(),
            npc2->GetFormID(),
            isForced);
    }

    void BanterSceneCoordinator::TickActiveScene(float deltaSeconds) {
        if (!hasWork_.load(std::memory_order_acquire)) {
            return;
        }

        const float clampedDelta = std::clamp(deltaSeconds, 0.0f, 1.5f);

        // 1. Flush any post-unmute delayed SkyrimNet direct narration (spouse -> player)
        std::optional<PendingInterruptReaction> readyReaction;
        {
            std::lock_guard lock(activeSceneMutex_);
            if (pendingReaction_.has_value()) {
                if (!IsSessionEpochCurrent(pendingReaction_->epoch)) {
                    pendingReaction_.reset();
                } else {
                    pendingReaction_->remainingSeconds -= clampedDelta;
                    if (pendingReaction_->remainingSeconds <= 0.0f) {
                        readyReaction = std::move(pendingReaction_);
                        pendingReaction_.reset();
                    }
                }
            }
            hasWork_.store(activeScene_.has_value() || pendingReaction_.has_value(), std::memory_order_release);
        }

        if (readyReaction.has_value() &&
            IsSessionEpochCurrent(readyReaction->epoch) &&
            GetSkyrimNetGateway().IsAvailable()) {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* spouse = HasPhysicalActor(readyReaction->spouseId)
                               ? RE::TESForm::LookupByID<RE::Actor>(readyReaction->spouseId)
                               : nullptr;
            if (player && spouse && !spouse->IsDeleted() && !spouse->IsDead() &&
                GetSkyrimNetGateway().ShouldTriggerNarration(spouse, player)) {
                GetSkyrimNetGateway().EmitDirectNarration(
                    readyReaction->prompt, readyReaction->spouseId, Foundation::kPlayerRefRawId);
                MARAS_LOG_INFO(
                    "[BanterSceneCoordinator] Emitted SkyrimNet spouse->player reaction from {:08X} ('{}')",
                    readyReaction->spouseId,
                    ActorSvc::GetName(readyReaction->spouseId));
            }
        }

        // 2. Poll active player-partner vanilla scene for close-proximity interruption (~2 Hz)
        std::optional<ActivePlayerPartnerScene> sceneSnap;
        bool watchdogExpired = false;
        {
            std::lock_guard lock(activeSceneMutex_);
            if (!activeScene_.has_value()) {
                hasWork_.store(pendingReaction_.has_value(), std::memory_order_release);
                return;
            }
            if (!IsSessionEpochCurrent(activeScene_->epoch)) {
                activeScene_.reset();
                hasWork_.store(pendingReaction_.has_value(), std::memory_order_release);
                return;
            }

            activeScene_->elapsedSeconds += clampedDelta;
            if (activeScene_->interruptDispatched) {
                activeScene_->interruptWatchdogSeconds += clampedDelta;
                if (activeScene_->interruptWatchdogSeconds >= 4.0f) {
                    watchdogExpired = true;
                } else {
                    return;
                }
            } else {
                activeScene_->pollCooldown -= clampedDelta;
                if (activeScene_->pollCooldown > 0.0f) {
                    return;
                }
                activeScene_->pollCooldown = 0.5f;
                sceneSnap = *activeScene_;
            }
        }

        if (watchdogExpired) {
            MARAS_LOG_WARN("[BanterSceneCoordinator] Interrupt watchdog expired without OnEnd callback; finalizing interrupted state");
            (void)UnMuteBanterSceneParticipants();
            NotifyBanterSceneEnded(/*wasInterruptedByPlayer=*/true);
            return;
        }

        if (!sceneSnap.has_value()) {
            return;
        }

        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* npc1 = HasPhysicalActor(sceneSnap->npc1Id) ? RE::TESForm::LookupByID<RE::Actor>(sceneSnap->npc1Id) : nullptr;
        auto* npc2 = HasPhysicalActor(sceneSnap->npc2Id) ? RE::TESForm::LookupByID<RE::Actor>(sceneSnap->npc2Id) : nullptr;
        if (!player || !npc1 || !npc2 || npc1->IsDeleted() || npc2->IsDeleted() || npc1->IsDead() || npc2->IsDead()) {
            NotifyBanterSceneEnded(/*wasInterruptedByPlayer=*/false);
            return;
        }

        if (sceneSnap->elapsedSeconds >= 3.0f) {
            auto* s1 = npc1->GetCurrentScene();
            auto* s2 = npc2->GetCurrentScene();
            const bool stillPlaying =
                (s1 && s1->isPlaying && (sceneSnap->sceneFormId == 0 || s1->GetFormID() == sceneSnap->sceneFormId)) ||
                (s2 && s2->isPlaying && (sceneSnap->sceneFormId == 0 || s2->GetFormID() == sceneSnap->sceneFormId));
            if (!stillPlaying) {
                NotifyBanterSceneEnded(/*wasInterruptedByPlayer=*/false);
                return;
            }
        }

        const bool npc1InCell = (npc1->Is3DLoaded() && AreActorsInSameSpace(player, npc1));
        const bool npc2InCell = (npc2->Is3DLoaded() && AreActorsInSameSpace(player, npc2));
        const bool sameCell = npc1InCell || npc2InCell;

        float closestDist = (std::numeric_limits<float>::max)();
        const auto playerPos = player->GetPosition();
        if (npc1InCell) {
            closestDist = (std::min)(closestDist, playerPos.GetDistance(npc1->GetPosition()));
        }
        if (npc2InCell) {
            closestDist = (std::min)(closestDist, playerPos.GetDistance(npc2->GetPosition()));
        }

        bool hasLOS = false;
        if (sameCell && closestDist <= Domain::Agency::kBanterInterruptDistance) {
            constexpr float kFullViewCone = 2.0f * std::numbers::pi_v<float>;
            if (npc1InCell && player->CalculateLOS(npc1, kFullViewCone) != RE::ACTOR_LOS_LOCATION::kNone) {
                hasLOS = true;
            } else if (npc2InCell && player->CalculateLOS(npc2, kFullViewCone) != RE::ACTOR_LOS_LOCATION::kNone) {
                hasLOS = true;
            }
        }

        auto* ui = RE::UI::GetSingleton();
        Domain::Agency::BanterSceneInterruptInput input{};
        input.isActive = true;
        input.hasPlayerPartner = true;
        input.sceneKind = sceneSnap->sceneKind;
        input.elapsedSeconds = sceneSnap->elapsedSeconds;
        input.sameCell = sameCell;
        input.closestParticipantDistance = closestDist;
        input.hasLineOfSight = hasLOS;
        input.playerSneaking = player->IsSneaking();
        input.playerInDialogue = ui && ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME);
        input.playerInCombat = player->IsInCombat();

        if (Domain::Agency::EvaluateBanterScenePlayerInterrupt(input) !=
            Domain::Agency::BanterSceneInterruptOutcome::InterruptAndReact) {
            return;
        }

        {
            std::lock_guard lock(activeSceneMutex_);
            if (!activeScene_.has_value() || activeScene_->interruptDispatched ||
                !IsSessionEpochCurrent(activeScene_->epoch)) {
                return;
            }
            activeScene_->interruptDispatched = true;
            activeScene_->interruptWatchdogSeconds = 0.0f;
        }

        MARAS_LOG_INFO(
            "[BanterSceneCoordinator] Interrupting player-partner vanilla scene {:08X} (dist={:.1f}, LOS={}, sneak={}, partner={:08X} '{}', other={:08X} '{}')",
            sceneSnap->sceneFormId,
            closestDist,
            hasLOS,
            input.playerSneaking,
            sceneSnap->playerPartnerId,
            ActorSvc::GetName(sceneSnap->playerPartnerId),
            sceneSnap->otherActorId,
            ActorSvc::GetName(sceneSnap->otherActorId));

        if (auto* modEvents = SKSE::GetModCallbackEventSource()) {
            SKSE::ModCallbackEvent ev{
                RE::BSFixedString("maras_interrupt_banter_scene"),
                RE::BSFixedString(""),
                static_cast<float>(sceneSnap->sceneKind),
                nullptr
            };
            modEvents->SendEvent(&ev);
        }
    }

    void BanterSceneCoordinator::Revert() {
        std::lock_guard lock(activeSceneMutex_);
        activeScene_.reset();
        pendingReaction_.reset();
        hasWork_.store(false, std::memory_order_release);
    }

    std::string BanterSceneCoordinator::PlanBanterCheatingFallback(
        RE::Actor* npc1,
        RE::Actor* npc2,
        bool hasSexFramework,
        bool hasBedsNearby) {
        auto makeFallbackJson = [](Domain::Agency::BanterSceneKind kind, std::int32_t idx) {
            nlohmann::json j;
            j["sceneKind"] = static_cast<std::int32_t>(kind);
            j["sceneIdx"] = idx;
            return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        };

        if (!npc1 || !npc2) {
            return makeFallbackJson(Domain::Agency::BanterSceneKind::None, -1);
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->settings) {
            return makeFallbackJson(Domain::Agency::BanterSceneKind::None, -1);
        }

        const Foundation::ActorId npc1Id{ npc1->GetFormID() };
        const Foundation::ActorId npc2Id{ npc2->GetFormID() };
        const auto* cell = npc1->GetParentCell();
        const Domain::Agency::CheatingSceneEnvironment env{
            hasSexFramework,
            cell && cell->IsInteriorCell(),
            hasBedsNearby,
            /*allowCaught=*/false
        };

        auto rng = LineageUseCases::MakeEngineRng();
        const std::int32_t cheatingType =
            Domain::Agency::SelectCheatingSceneKindWithFallbacks(*snap, npc1Id, npc2Id, env, rng);

        Domain::Agency::BanterSceneKind kind = Domain::Agency::BanterSceneKind::None;
        switch (cheatingType) {
            case 0: kind = Domain::Agency::BanterSceneKind::CheatingSecret; break;
            case 1: kind = Domain::Agency::BanterSceneKind::CheatingDiscovered; break;
            default: kind = Domain::Agency::BanterSceneKind::None; break;
        }

        const std::int32_t sceneIdx =
            (cheatingType >= 0)
                ? Domain::Agency::SelectCheatingSceneVariantIndex(*snap, npc1Id, npc2Id, cheatingType, 0, rng)
                : -1;
        return makeFallbackJson(kind, sceneIdx);
    }

    std::int32_t BanterSceneCoordinator::PlanCaughtCheatingSceneIndex(
        RE::Actor* cheater,
        RE::Actor* affairPartner) {
        if (!cheater || !affairPartner || cheater->IsPlayerRef()) {
            return -1;
        }
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap) {
            return -1;
        }
        auto rng = LineageUseCases::MakeEngineRng();
        return Domain::Agency::SelectCheatingSceneVariantIndex(
            *snap,
            Foundation::ActorId{ cheater->GetFormID() },
            Foundation::ActorId{ affairPartner->GetFormID() },
            2,
            0,
            rng);
    }

    void BanterSceneCoordinator::MuteBanterSceneParticipants(
        RE::Actor* npc1,
        RE::Actor* npc2,
        RE::Actor* npc1Partner,
        bool shouldMutePartner) {
        if (!GetSkyrimNetGateway().IsAvailable()) {
            return;
        }
        auto* faction = FormCache::GetSingleton().GetSkyrimNetFilterFaction();
        if (!faction) {
            return;
        }

        std::vector<Foundation::ActorId> muted;
        auto tryMute = [&](RE::Actor* actor) {
            if (!actor || actor->IsDeleted()) {
                return;
            }
            Utils::AddToFaction(actor, faction, 0);
            muted.emplace_back(actor->GetFormID());
        };

        tryMute(npc1);
        tryMute(npc2);
        if (shouldMutePartner && npc1Partner && !npc1Partner->IsPlayerRef()) {
            tryMute(npc1Partner);
        }

        if (muted.empty()) {
            return;
        }

        State::WorldStore::GetSingleton().Modify([&muted](State::WorldState& ws) {
            auto& list = ws.cooldowns.Write().skyrimNetMutedActors;
            for (const Foundation::ActorId aid : muted) {
                if (!aid.IsNull() && std::find(list.begin(), list.end(), aid) == list.end()) {
                    list.push_back(aid);
                }
            }
        });
    }

    bool BanterSceneCoordinator::UnMuteBanterSceneParticipants() {
        std::vector<Foundation::ActorId> toUnmute;
        State::WorldStore::GetSingleton().Modify([&toUnmute](State::WorldState& ws) {
            auto& list = ws.cooldowns.Write().skyrimNetMutedActors;
            toUnmute = std::move(list);
            list.clear();
        });

        if (toUnmute.empty()) {
            return false;
        }
        auto* faction = FormCache::GetSingleton().GetSkyrimNetFilterFaction();
        if (!faction) {
            return false;
        }
        bool unmutedAny = false;
        for (const Foundation::ActorId aid : toUnmute) {
            if (HasPhysicalActor(aid.raw())) {
                Utils::RemoveFromFaction(aid.raw(), faction);
                Utils::PurgeNegativeFactionChange(aid.raw(), faction);
                unmutedAny = true;
            }
        }
        return unmutedAny;
    }

    void BanterSceneCoordinator::RecoverStaleMutesOnLoad() {
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->cooldowns || snap->cooldowns->skyrimNetMutedActors.empty()) {
            return;
        }

        const auto candidates = snap->cooldowns->skyrimNetMutedActors;
        const bool skyrimNetAvail = GetSkyrimNetGateway().IsAvailable();
        auto* faction = FormCache::GetSingleton().GetSkyrimNetFilterFaction();

        std::vector<Foundation::ActorId> stale;
        for (const Foundation::ActorId aid : candidates) {
            bool isStale = !skyrimNetAvail || !HasPhysicalActor(aid.raw());
            if (!isStale) {
                auto* actor = RE::TESForm::LookupByID<RE::Actor>(aid.raw());
                isStale = (!actor || actor->GetCurrentScene() == nullptr);
            }
            if (isStale) {
                stale.push_back(aid);
            }
        }

        if (stale.empty()) {
            return;
        }

        if (faction) {
            for (const Foundation::ActorId aid : stale) {
                if (HasPhysicalActor(aid.raw())) {
                    Utils::RemoveFromFaction(aid.raw(), faction);
                    Utils::PurgeNegativeFactionChange(aid.raw(), faction);
                }
            }
        }

        State::WorldStore::GetSingleton().Modify([&stale](State::WorldState& ws) {
            auto& list = ws.cooldowns.Write().skyrimNetMutedActors;
            std::erase_if(list, [&stale](Foundation::ActorId id) {
                return std::find(stale.begin(), stale.end(), id) != stale.end();
            });
        });

        MARAS_LOG_INFO("[BanterSceneCoordinator] RecoverStaleMutesOnLoad cleared {} stale SkyrimNet mutes",
                       stale.size());
    }

    void BanterSceneCoordinator::RestoreMovedBanterSceneNpcs() {
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->cooldowns || snap->cooldowns->movedSceneActors.empty()) {
            return;
        }

        const auto movedCopy = snap->cooldowns->movedSceneActors;
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* playerCell = player ? player->GetParentCell() : nullptr;

        std::vector<Foundation::ActorId> restoredIds;
        for (const auto& [actorId, markerId] : movedCopy) {
            RE::Actor* actor =
                HasPhysicalActor(actorId.raw()) ? RE::TESForm::LookupByID<RE::Actor>(actorId.raw()) : nullptr;
            if (actor && playerCell && actor->GetParentCell() == playerCell) {
                continue;
            }

            RE::TESObjectREFR* markerRef =
                (!markerId.IsNull()) ? RE::TESForm::LookupByID<RE::TESObjectREFR>(markerId.raw()) : nullptr;
            const bool validMarker = IsValidSceneXMarker(markerRef);

            if (actor && !actor->IsDeleted() && validMarker) {
                actor->MoveTo(markerRef);
                actor->EvaluatePackage();
            }
            if (validMarker && markerRef->IsDynamicForm()) {
                markerRef->Disable();
                markerRef->SetDelete(true);
            }
            restoredIds.push_back(actorId);
        }

        if (restoredIds.empty()) {
            return;
        }

        State::WorldStore::GetSingleton().Modify([&restoredIds](State::WorldState& ws) {
            auto& map = ws.cooldowns.Write().movedSceneActors;
            for (const Foundation::ActorId aid : restoredIds) {
                map.erase(aid);
            }
        });

        MARAS_LOG_DEBUG("[BanterSceneCoordinator] RestoreMovedBanterSceneNpcs restored {} actors",
                        restoredIds.size());
    }

    void BanterSceneCoordinator::CleanupRetiredSceneMarkers(std::span<const Foundation::RefId> markerIds) {
        if (markerIds.empty()) {
            return;
        }
        std::size_t cleaned = 0;
        for (const Foundation::RefId markerId : markerIds) {
            if (markerId.IsNull()) {
                continue;
            }
            auto* markerRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(markerId.raw());
            if (IsValidSceneXMarker(markerRef) && markerRef->IsDynamicForm()) {
                markerRef->Disable();
                markerRef->SetDelete(true);
                ++cleaned;
            }
        }
        if (cleaned > 0) {
            MARAS_LOG_DEBUG("[BanterSceneCoordinator] CleanupRetiredSceneMarkers cleaned {} retired XMarkers",
                            cleaned);
        }
    }

}  // namespace MARAS::App
