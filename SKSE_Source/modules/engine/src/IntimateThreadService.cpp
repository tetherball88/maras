#include "maras/engine/IntimateThreadService.h"

#include "maras/domain/relationships/GiftAndIntimacyRules.h"
#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/DeferredActorResolver.h"
#include "maras/engine/EngineEventHooks.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FactionReconciler.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/LocalizationService.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/EnumUtils.h"
#include "maras/foundation/StringUtils.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldStore.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <numbers>

namespace MARAS {

    namespace {

        [[nodiscard]] bool IsPlayerActiveMainPartner(const State::WorldStateSnapshot& snap, RE::FormID id) noexcept {
            if (id == 0 || id == kPlayerFormID || !snap.relationships) {
                return false;
            }
            return Foundation::IsMainTierStatus(
                snap.relationships->GetStatus(Foundation::ActorId{ id }, Foundation::ActorId::Player()));
        }

        [[nodiscard]] bool ContainsRawId(const std::vector<RE::FormID>& ids, RE::FormID id) noexcept {
            return id != 0 && std::find(ids.begin(), ids.end(), id) != ids.end();
        }

        void AppendUniqueRawId(std::vector<RE::FormID>& dst, RE::FormID id) {
            if (id != 0 && std::find(dst.begin(), dst.end(), id) == dst.end()) {
                dst.push_back(id);
            }
        }

        [[nodiscard]] std::vector<Foundation::ActorId> ToStrongActorIds(const std::vector<RE::FormID>& rawIds) {
            std::vector<Foundation::ActorId> out;
            out.reserve(rawIds.size());
            for (const RE::FormID raw : rawIds) {
                if (raw != 0) {
                    out.emplace_back(raw);
                }
            }
            return out;
        }

        std::vector<RE::FormID> ComputePlayerWalkInExternalSuppressions(
            const TrackedIntimateThread& thread,
            bool enableCheatingWalkIn,
            bool enableOpenWalkIn) {
            std::vector<RE::FormID> out;
            // Suppress OStimNet spectators as soon as the OStim thread starts (before hadSex flips true),
            // otherwise OStimNet grabs nearby partners during non-sexual intro poses (e.g. OStim2PStandingApartMF).
            if (!Foundation::StringUtils::CaseInsensitiveEquals(thread.framework, "ostim")) {
                return out;
            }
            if (std::find(thread.actorIDs.begin(), thread.actorIDs.end(), kPlayerFormID) == thread.actorIDs.end()) {
                return out;
            }
            if (enableCheatingWalkIn) {
                for (const auto& pc : thread.potentialCheaters) {
                    if (pc.cheaterID == kPlayerFormID) {
                        for (const RE::FormID victimId : pc.cachedVictimIDs) {
                            AppendUniqueRawId(out, victimId);
                        }
                    }
                }
            }
            if (enableOpenWalkIn) {
                for (const auto& ow : thread.openRelationshipWatchers) {
                    if (ow.actorID == kPlayerFormID) {
                        for (const RE::FormID partnerId : ow.cachedPartnerIDs) {
                            AppendUniqueRawId(out, partnerId);
                        }
                    }
                }
            }
            return out;
        }

        template <typename ThreadKeyT, typename ThreadMapT>
        void SyncThreadExternalSpectatorSuppressions(
            const ThreadKeyT& currentKey,
            TrackedIntimateThread& targetThread,
            const ThreadMapT& activeThreads,
            bool enableCheatingWalkIn,
            bool enableOpenWalkIn,
            std::vector<RE::FormID>& outToSuppress,
            std::vector<RE::FormID>& outToRelease) {
            auto nextSuppressed = ComputePlayerWalkInExternalSuppressions(
                targetThread, enableCheatingWalkIn, enableOpenWalkIn);
            for (const RE::FormID id : nextSuppressed) {
                if (std::find(targetThread.suppressedExternalSpectators.begin(),
                              targetThread.suppressedExternalSpectators.end(),
                              id) != targetThread.suppressedExternalSpectators.end()) {
                    continue;
                }
                bool alreadySuppressedElsewhere = false;
                for (const auto& [otherKey, otherThread] : activeThreads) {
                    if (otherKey == currentKey) {
                        continue;
                    }
                    if (std::find(otherThread.suppressedExternalSpectators.begin(),
                                  otherThread.suppressedExternalSpectators.end(),
                                  id) != otherThread.suppressedExternalSpectators.end()) {
                        alreadySuppressedElsewhere = true;
                        break;
                    }
                }
                if (!alreadySuppressedElsewhere) {
                    outToSuppress.push_back(id);
                }
            }
            for (const RE::FormID id : targetThread.suppressedExternalSpectators) {
                if (std::find(nextSuppressed.begin(), nextSuppressed.end(), id) != nextSuppressed.end()) {
                    continue;
                }
                bool stillSuppressedElsewhere = false;
                for (const auto& [otherKey, otherThread] : activeThreads) {
                    if (otherKey == currentKey) {
                        continue;
                    }
                    if (std::find(otherThread.suppressedExternalSpectators.begin(),
                                  otherThread.suppressedExternalSpectators.end(),
                                  id) != otherThread.suppressedExternalSpectators.end()) {
                        stillSuppressedElsewhere = true;
                        break;
                    }
                }
                if (!stillSuppressedElsewhere) {
                    outToRelease.push_back(id);
                }
            }
            targetThread.suppressedExternalSpectators = std::move(nextSuppressed);
        }

        void EmitExternalSpectatorSuppressionChanges(
            std::int32_t threadID,
            const std::vector<RE::FormID>& toSuppress,
            const std::vector<RE::FormID>& toRelease) {
            for (const RE::FormID id : toSuppress) {
                EmitModCallbackEvent("ostimnet_suppress_spectator", "maras_thread",
                                     static_cast<float>(threadID), id);
            }
            for (const RE::FormID id : toRelease) {
                EmitModCallbackEvent("ostimnet_release_spectator", "maras_thread",
                                     static_cast<float>(threadID), id);
            }
        }

        void ApplyCheatingCaughtFaction(std::vector<RE::FormID> actorIds, bool add) {
            if (actorIds.empty()) {
                return;
            }
            auto apply = [actorIds = std::move(actorIds), add]() {
                auto* fac = FormCache::GetSingleton().GetCheatingNpcCaughtFaction();
                if (!fac) {
                    return;
                }
                for (const RE::FormID id : actorIds) {
                    if (id == 0 || id == kPlayerFormID) {
                        continue;
                    }
                    if (add) {
                        Utils::AddToFaction(id, fac, 0);
                    } else {
                        Utils::RemoveFromFaction(id, fac);
                    }
                }
            };
            if (DeferredActorResolver::GetSingleton().CanSyncEngineInline()) {
                apply();
            } else {
                AddCurrentEpochTask("IntimateThreadService::ApplyCheatingCaughtFaction", std::move(apply));
            }
        }

        void RecordCheatingIncidentDirect(RE::FormID cheaterID,
                                          RE::FormID victimID,
                                          RE::FormID affairPartnerID,
                                          bool isSecret) {
            if (cheaterID == 0 || victimID == 0 || affairPartnerID == 0) {
                return;
            }
            if (auto* hooks = Engine::GetEngineEventHooks()) {
                (void)hooks->OnRecordIntimateCheating(cheaterID, victimID, affairPartnerID, isSecret);
            } else {
                MARAS_LOG_WARN(
                    "RecordCheatingIncidentDirect: EngineEventHooks unavailable for cheater={:08X}, victim={:08X}, partner={:08X}",
                    cheaterID, victimID, affairPartnerID);
            }
        }

    }  // namespace

    IntimateThreadService& IntimateThreadService::GetSingleton() {
        static IntimateThreadService instance;
        return instance;
    }

    void IntimateThreadService::Initialize() {
        lastPollTime_ = {};
        // Children flee from the cells where intimate scenes are running.
        ChildrenFleeService::GetSingleton().SetThreatProvider(
            [](ChildrenFleeService::ThreatMap& threats) { GetSingleton().CollectSceneThreats(threats); });
        MARAS_LOG_INFO("IntimateThreadService initialized");
    }

    void IntimateThreadService::Shutdown() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            activeThreads_.clear();
            hasActiveThreads_.store(false, std::memory_order_release);
        }
        lastPollTime_ = {};
        MARAS_LOG_INFO("IntimateThreadService shutdown");
    }

    void IntimateThreadService::ClearAll() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            activeThreads_.clear();
            hasActiveThreads_.store(false, std::memory_order_release);
        }
        lastPollTime_ = {};
        MARAS_LOG_INFO("IntimateThreadService: Cleared all active threads on session reset");
    }

    void IntimateThreadService::Tick(std::chrono::steady_clock::time_point now) {
        if (!hasActiveThreads_.load(std::memory_order_acquire)) {
            return;
        }
        if (now - lastPollTime_ < kPollInterval) {
            return;
        }
        lastPollTime_ = now;
        PollActiveThreads();
    }

    void IntimateThreadService::EvaluateParticipants(const std::vector<RE::FormID>& actorIDs,
                                                     const std::vector<RE::FormID>& victimActorIDs,
                                                     std::vector<PotentialCheater>& outCheaters,
                                                     std::vector<OpenRelationshipWatcher>& outOpenWatchers,
                                                     bool& outHasCheatingPotential,
                                                     bool& outHasOpenRelationshipPotential) {
        outCheaters.clear();
        outOpenWatchers.clear();
        outHasCheatingPotential = false;
        outHasOpenRelationshipPotential = false;

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->relationships) {
            return;
        }

        const auto strongActors = ToStrongActorIds(actorIDs);
        const auto strongVictims = ToStrongActorIds(victimActorIDs);
        const auto eval = Domain::Relationships::EvaluateIntimateThreadRelationshipTargets(
            *snap, strongActors, strongVictims);

        outCheaters.reserve(eval.potentialCheaters.size());
        for (const auto& pc : eval.potentialCheaters) {
            std::vector<RE::FormID> rawVictims;
            rawVictims.reserve(pc.absentClosedPartners.size());
            for (const auto partner : pc.absentClosedPartners) {
                rawVictims.push_back(partner.raw());
            }
            outCheaters.push_back(PotentialCheater{ pc.cheater.raw(), std::move(rawVictims) });
        }

        outOpenWatchers.reserve(eval.openRelationshipWatchers.size());
        for (const auto& ow : eval.openRelationshipWatchers) {
            std::vector<RE::FormID> rawOpen;
            rawOpen.reserve(ow.absentOpenPartners.size());
            for (const auto partner : ow.absentOpenPartners) {
                rawOpen.push_back(partner.raw());
            }
            outOpenWatchers.push_back(OpenRelationshipWatcher{ ow.participant.raw(), std::move(rawOpen) });
        }

        outHasCheatingPotential = eval.HasCheatingPotential();
        outHasOpenRelationshipPotential = eval.HasOpenRelationshipPotential();
    }

    bool IntimateThreadService::RegisterIntimateThread(const std::string& framework,
                                                       std::int32_t threadID,
                                                       const std::vector<RE::Actor*>& actors,
                                                       const std::vector<RE::Actor*>& nonConsentVictims) {
        if (actors.empty()) {
            MARAS_LOG_WARN("RegisterIntimateThread: Called with 0 actors (framework={}, threadID={})",
                           framework, threadID);
            return false;
        }

        std::vector<RE::FormID> actorIDs;
        actorIDs.reserve(actors.size());
        for (auto* actor : actors) {
            if (actor) {
                AppendUniqueRawId(actorIDs, actor->GetFormID());
            }
        }

        if (actorIDs.empty()) {
            MARAS_LOG_WARN("RegisterIntimateThread: No valid actors provided (framework={}, threadID={})",
                           framework, threadID);
            return false;
        }

        std::vector<RE::FormID> effectiveVictimIDs;
        effectiveVictimIDs.reserve(nonConsentVictims.size());
        for (auto* victim : nonConsentVictims) {
            if (victim) {
                AppendUniqueRawId(effectiveVictimIDs, victim->GetFormID());
            }
        }

        ThreadKey key{ framework, threadID };

        std::vector<PotentialCheater> evaluatedCheaters;
        std::vector<OpenRelationshipWatcher> evaluatedOpenWatchers;
        bool hasCheatingPotential = false;
        bool hasOpenRelationshipPotential = false;
        EvaluateParticipants(actorIDs, effectiveVictimIDs, evaluatedCheaters, evaluatedOpenWatchers,
                             hasCheatingPotential, hasOpenRelationshipPotential);

        const auto strongActorIds = ToStrongActorIds(actorIDs);
        const auto strongVictimIds = ToStrongActorIds(effectiveVictimIDs);
        std::vector<Foundation::ActorId> engineFamilyWithPlayer;
        for (const RE::FormID id : actorIDs) {
            if (id != kPlayerFormID && Utils::AreVanillaEngineFamily(id, kPlayerFormID)) {
                engineFamilyWithPlayer.emplace_back(id);
            }
        }
        const auto settingsSnap = State::WorldStore::GetSingleton().Snapshot();
        Domain::Relationships::IntimateThreadParticipantEvaluation participantEval{};
        if (settingsSnap) {
            participantEval = Domain::Relationships::EvaluateIntimateThreadParticipants(
                *settingsSnap,
                strongActorIds,
                hasCheatingPotential,
                engineFamilyWithPlayer,
                nullptr,
                strongVictimIds);
        }

        std::vector<RE::FormID> actorsToAddFaction;
        std::vector<RE::FormID> actorsToRemoveFaction;
        std::vector<RE::FormID> toSuppressSpectators;
        std::vector<RE::FormID> toReleaseSpectators;
        const bool enableCheatingDetection =
            settingsSnap && settingsSnap->settings ? settingsSnap->settings->enableIntimateCheatingDetection : true;
        const bool enableCheatingWalkIn =
            enableCheatingDetection &&
            (settingsSnap && settingsSnap->settings ? settingsSnap->settings->enableIntimateWalkIn_Cheating : true);
        const bool enableOpenWalkIn =
            settingsSnap && settingsSnap->settings ? settingsSnap->settings->enableIntimateWalkIn_OpenRelationship : true;

        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = activeThreads_.find(key);
            if (it != activeThreads_.end()) {
                // Update existing thread actors, non-consensual victims, and potential cheaters/open watchers
                // while preserving existing sexualPairs/hadSex.
                it->second.actorIDs = std::move(actorIDs);
                it->second.victimActorIDs = std::move(effectiveVictimIDs);
                it->second.potentialCheaters = std::move(evaluatedCheaters);
                it->second.openRelationshipWatchers = std::move(evaluatedOpenWatchers);
                it->second.hasCheatingPotential = hasCheatingPotential;
                it->second.hasOpenRelationshipPotential = hasOpenRelationshipPotential;

                if (ContainsRawId(it->second.victimActorIDs, kPlayerFormID)) {
                    it->second.playerIntimacyPartners.clear();
                } else if (!it->second.victimActorIDs.empty()) {
                    std::erase_if(it->second.playerIntimacyPartners, [&](RE::FormID partnerId) {
                        return ContainsRawId(it->second.victimActorIDs, partnerId);
                    });
                }
                for (const auto partnerId : participantEval.playerIntimacyPartners) {
                    AppendUniqueRawId(it->second.playerIntimacyPartners, partnerId.raw());
                }

                if (!enableCheatingDetection || !it->second.victimActorIDs.empty()) {
                    std::vector<RE::FormID> droppedCaught;
                    std::erase_if(it->second.caughtMidActFactionActors, [&](RE::FormID rawId) {
                        if (!enableCheatingDetection || ContainsRawId(it->second.victimActorIDs, rawId)) {
                            droppedCaught.push_back(rawId);
                            return true;
                        }
                        return false;
                    });
                    for (const RE::FormID droppedId : droppedCaught) {
                        bool stillCaughtElsewhere = false;
                        for (const auto& [otherKey, otherThread] : activeThreads_) {
                            if (otherKey == key) {
                                continue;
                            }
                            if (ContainsRawId(otherThread.caughtMidActFactionActors, droppedId)) {
                                stillCaughtElsewhere = true;
                                break;
                            }
                        }
                        if (!stillCaughtElsewhere) {
                            AppendUniqueRawId(actorsToRemoveFaction, droppedId);
                        }
                    }
                }
                for (const auto cheaterId : participantEval.cheatersCaughtMidAct) {
                    const RE::FormID rawId = cheaterId.raw();
                    if (!ContainsRawId(it->second.caughtMidActFactionActors, rawId)) {
                        it->second.caughtMidActFactionActors.push_back(rawId);
                        actorsToAddFaction.push_back(rawId);
                    }
                }
                SyncThreadExternalSpectatorSuppressions(
                    key, it->second, activeThreads_, enableCheatingWalkIn, enableOpenWalkIn,
                    toSuppressSpectators, toReleaseSpectators);
                MARAS_LOG_INFO(
                    "RegisterIntimateThread: Updated existing thread {} #{} (participants={}, victims={}, hasCheaters={}, hasOpenWatchers={}, playerPartners={}, caughtFactions={}, suppressedSpectators={})",
                    framework, threadID, it->second.actorIDs.size(), it->second.victimActorIDs.size(),
                    hasCheatingPotential, hasOpenRelationshipPotential,
                    it->second.playerIntimacyPartners.size(),
                    it->second.caughtMidActFactionActors.size(),
                    it->second.suppressedExternalSpectators.size());
            } else {
                TrackedIntimateThread thread;
                thread.framework = framework;
                thread.threadID = threadID;
                thread.actorIDs = std::move(actorIDs);
                thread.victimActorIDs = std::move(effectiveVictimIDs);
                thread.potentialCheaters = std::move(evaluatedCheaters);
                thread.openRelationshipWatchers = std::move(evaluatedOpenWatchers);
                for (const auto partnerId : participantEval.playerIntimacyPartners) {
                    AppendUniqueRawId(thread.playerIntimacyPartners, partnerId.raw());
                }
                for (const auto cheaterId : participantEval.cheatersCaughtMidAct) {
                    const RE::FormID rawId = cheaterId.raw();
                    AppendUniqueRawId(thread.caughtMidActFactionActors, rawId);
                }
                actorsToAddFaction = thread.caughtMidActFactionActors;
                thread.hasCheatingPotential = hasCheatingPotential;
                thread.hasOpenRelationshipPotential = hasOpenRelationshipPotential;
                auto [insertedIt, _] = activeThreads_.emplace(key, std::move(thread));
                SyncThreadExternalSpectatorSuppressions(
                    key, insertedIt->second, activeThreads_, enableCheatingWalkIn, enableOpenWalkIn,
                    toSuppressSpectators, toReleaseSpectators);
                MARAS_LOG_INFO(
                    "RegisterIntimateThread: Registered new thread {} #{} (participants={}, victims={}, hasCheaters={}, hasOpenWatchers={}, playerPartners={}, caughtFactions={}, suppressedSpectators={})",
                    framework, threadID, insertedIt->second.actorIDs.size(),
                    insertedIt->second.victimActorIDs.size(),
                    hasCheatingPotential, hasOpenRelationshipPotential,
                    insertedIt->second.playerIntimacyPartners.size(),
                    insertedIt->second.caughtMidActFactionActors.size(),
                    insertedIt->second.suppressedExternalSpectators.size());
            }

            hasActiveThreads_.store(!activeThreads_.empty(), std::memory_order_release);
        }

        EmitExternalSpectatorSuppressionChanges(threadID, toSuppressSpectators, toReleaseSpectators);
        ApplyCheatingCaughtFaction(std::move(actorsToRemoveFaction), /*add=*/false);
        ApplyCheatingCaughtFaction(std::move(actorsToAddFaction), /*add=*/true);
        ChildrenFleeService::GetSingleton().QueueRefresh();

        return hasCheatingPotential || hasOpenRelationshipPotential;
    }

    void IntimateThreadService::ReportIntimateInteraction(const std::string& framework,
                                                          std::int32_t threadID,
                                                          RE::Actor* actorA,
                                                          RE::Actor* actorB) {
        if (!actorA || !actorB || actorA == actorB) {
            return;
        }

        const RE::FormID idA = actorA->GetFormID();
        const RE::FormID idB = actorB->GetFormID();
        if (idA == idB) {
            return;
        }

        ThreadKey key{ framework, threadID };
        std::vector<RE::FormID> currentActorIDs;
        std::vector<RE::FormID> currentVictimIDs;

        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = activeThreads_.find(key);
            if (it == activeThreads_.end()) {
                MARAS_LOG_DEBUG("ReportIntimateInteraction: Thread {} #{} not registered, skipping",
                                framework, threadID);
                return;
            }

            // Deduplicate: if this sexual pair was already recorded in this thread, skip re-evaluating
            // so we don't increment the affair incident count multiple times across scenes in the same session.
            SexualPairRecord pairRec{ idA, idB };
            if (std::find(it->second.sexualPairs.begin(), it->second.sexualPairs.end(), pairRec) !=
                it->second.sexualPairs.end()) {
                return;
            }
            it->second.sexualPairs.push_back(pairRec);

            // Ensure both interacting actors are recorded in the thread's participant list
            // even if one joined dynamically before RegisterIntimateThread was re-called.
            AppendUniqueRawId(it->second.actorIDs, idA);
            AppendUniqueRawId(it->second.actorIDs, idB);
            currentActorIDs = it->second.actorIDs;
            currentVictimIDs = it->second.victimActorIDs;
        }

        // Re-evaluate participant relationships against live WorldStore state so any
        // relationship changes that occurred since RegisterIntimateThread are reflected accurately.
        std::vector<PotentialCheater> refreshedCheaters;
        std::vector<OpenRelationshipWatcher> refreshedOpenWatchers;
        bool hasCheatingPotential = false;
        bool hasOpenRelationshipPotential = false;
        EvaluateParticipants(currentActorIDs, currentVictimIDs, refreshedCheaters, refreshedOpenWatchers,
                             hasCheatingPotential, hasOpenRelationshipPotential);

        TrackedIntimateThread threadCopy;
        bool found = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = activeThreads_.find(key);
            if (it != activeThreads_.end()) {
                it->second.potentialCheaters = std::move(refreshedCheaters);
                it->second.openRelationshipWatchers = std::move(refreshedOpenWatchers);
                it->second.hasCheatingPotential = hasCheatingPotential;
                it->second.hasOpenRelationshipPotential = hasOpenRelationshipPotential;
                threadCopy = it->second;
                found = true;
                hasActiveThreads_.store(!activeThreads_.empty(), std::memory_order_release);
            }
        }

        if (!found || (!threadCopy.hasCheatingPotential && !threadCopy.hasOpenRelationshipPotential)) {
            return;
        }

        AddCurrentEpochTask(
            "IntimateThreadService::ReportIntimateInteraction",
            [this, key = std::move(key), idA, idB, threadCopy = std::move(threadCopy)]() {
                std::lock_guard papyrusLock(GetPapyrusMutex());
                const auto snap = State::WorldStore::GetSingleton().Snapshot();
                if (!snap || !snap->relationships) {
                    return;
                }

                const bool enableCheatingDetection =
                    snap->settings ? snap->settings->enableIntimateCheatingDetection : true;
                const auto participantActorIds = ToStrongActorIds(threadCopy.actorIDs);
                const auto nonConsentVictimIds = ToStrongActorIds(threadCopy.victimActorIDs);
                auto* actorA = RE::TESForm::LookupByID<RE::Actor>(idA);
                auto* actorB = RE::TESForm::LookupByID<RE::Actor>(idB);

                // 1. Process potential cheating
                if (threadCopy.hasCheatingPotential && enableCheatingDetection) {
                    auto processCheater = [&](RE::Actor* cheaterActor, RE::Actor* partnerActor,
                                              RE::FormID cheaterID, RE::FormID partnerID) {
                        if (ContainsRawId(threadCopy.victimActorIDs, cheaterID)) {
                            MARAS_LOG_DEBUG(
                                "ReportIntimateInteraction: Skipping cheating evaluation for non-consensual victim {:08X} ({}) in thread {} #{}",
                                cheaterID, ActorSvc::GetName(cheaterID), key.framework, key.threadID);
                            return;
                        }

                        for (const auto& pc : threadCopy.potentialCheaters) {
                            if (pc.cheaterID != cheaterID) {
                                continue;
                            }

                            for (RE::FormID victimID : pc.cachedVictimIDs) {
                                if (!Domain::Relationships::IsIntimateCheatingPairEligible(
                                        *snap,
                                        Foundation::ActorId{ cheaterID },
                                        Foundation::ActorId{ partnerID },
                                        Foundation::ActorId{ victimID },
                                        participantActorIds,
                                        nonConsentVictimIds)) {
                                    continue;
                                }

                                auto* victimActor = RE::TESForm::LookupByID<RE::Actor>(victimID);
                                const bool isVictimPresent = CheckVictimExposure(victimActor, cheaterActor);

                                if (isVictimPresent) {
                                    RecordCheatingIncidentDirect(cheaterID, victimID, partnerID, /*isSecret=*/false);
                                    {
                                        std::lock_guard<std::mutex> lock(mutex_);
                                        auto tIt = activeThreads_.find(key);
                                        if (tIt != activeThreads_.end()) {
                                            tIt->second.caughtEvents.insert(
                                                CaughtEventKey{ cheaterID, victimID, partnerID });
                                        }
                                    }
                                    MARAS_LOG_INFO(
                                        "ReportIntimateInteraction: Caught in the act! {:08X} with {:08X} exposed to victim {:08X}",
                                        cheaterID, partnerID, victimID);

                                    if (victimID == kPlayerFormID) {
                                        std::string cName = cheaterActor ? cheaterActor->GetDisplayFullName()
                                                                         : ActorSvc::GetName(cheaterID);
                                        std::string pName = partnerActor ? partnerActor->GetDisplayFullName()
                                                                         : ActorSvc::GetName(partnerID);
                                        std::string msg = TrFmt("hud.caught_cheating",
                                                                { { "cheater", cName }, { "partner", pName } });
                                        QueueHUDMessage(std::move(msg));
                                    }

                                    if (victimActor && cheaterActor) {
                                        SendCheatingCaughtEvent(victimActor, cheaterActor, partnerActor,
                                                                key.framework, key.threadID, /*isWalkIn=*/false,
                                                                partnerID);
                                    }
                                } else {
                                    RecordCheatingIncidentDirect(cheaterID, victimID, partnerID, /*isSecret=*/true);
                                    MARAS_LOG_INFO(
                                        "ReportIntimateInteraction: Secret affair registered: {:08X} cheated on {:08X} with {:08X}",
                                        cheaterID, victimID, partnerID);
                                }
                            }
                        }
                    };

                    processCheater(actorA, actorB, idA, idB);
                    processCheater(actorB, actorA, idB, idA);
                }

                // 2. Process open relationship detection
                const bool enableOpenWalkIn =
                    snap->settings ? snap->settings->enableIntimateWalkIn_OpenRelationship : true;
                if (threadCopy.hasOpenRelationshipPotential && enableOpenWalkIn) {
                    auto processOpenWatcher = [&](RE::Actor* partnerActor, RE::Actor* sexPartnerActor,
                                                  RE::FormID partnerID, RE::FormID sexPartnerID) {
                        if (ContainsRawId(threadCopy.victimActorIDs, partnerID) ||
                            ContainsRawId(threadCopy.victimActorIDs, sexPartnerID)) {
                            return;
                        }
                        for (const auto& ow : threadCopy.openRelationshipWatchers) {
                            if (ow.actorID != partnerID) {
                                continue;
                            }

                            for (RE::FormID witnessID : ow.cachedPartnerIDs) {
                                if (!Domain::Relationships::IsIntimateOpenRelationshipPairEligible(
                                        *snap,
                                        Foundation::ActorId{ partnerID },
                                        Foundation::ActorId{ sexPartnerID },
                                        Foundation::ActorId{ witnessID },
                                        participantActorIds,
                                        nonConsentVictimIds)) {
                                    continue;
                                }

                                auto* witnessActor = RE::TESForm::LookupByID<RE::Actor>(witnessID);
                                const bool isWitnessPresent = CheckVictimExposure(witnessActor, partnerActor);

                                if (isWitnessPresent) {
                                    CaughtEventKey witnessKey{ partnerID, witnessID, sexPartnerID };
                                    bool alreadySent = false;
                                    {
                                        std::lock_guard<std::mutex> lock(mutex_);
                                        auto tIt = activeThreads_.find(key);
                                        if (tIt != activeThreads_.end()) {
                                            if (tIt->second.openRelationshipWitnessEvents.contains(witnessKey)) {
                                                alreadySent = true;
                                            } else {
                                                tIt->second.openRelationshipWitnessEvents.insert(witnessKey);
                                            }
                                        }
                                    }

                                    if (!alreadySent && witnessActor && partnerActor && sexPartnerActor) {
                                        MARAS_LOG_INFO(
                                            "ReportIntimateInteraction: Open relationship witnessed! Partner {:08X} with {:08X} witnessed by {:08X}",
                                            partnerID, sexPartnerID, witnessID);

                                        SendOpenRelationshipWalkInEvent(witnessActor, partnerActor, sexPartnerActor,
                                                                         key.framework, key.threadID,
                                                                         /*isWalkIn=*/false);
                                    }
                                }
                            }
                        }
                    };

                    processOpenWatcher(actorA, actorB, idA, idB);
                    processOpenWatcher(actorB, actorA, idB, idA);
                }
            });
    }

    bool IntimateThreadService::IsIntimateThreadTracked(const std::string& framework, std::int32_t threadID) const {
        ThreadKey key{ framework, threadID };
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = activeThreads_.find(key);
        return it != activeThreads_.end() &&
               (it->second.hasCheatingPotential || it->second.hasOpenRelationshipPotential);
    }

    bool IntimateThreadService::HasIntimateThreadPlayerParticipants(const std::string& framework,
                                                                    std::int32_t threadID) const {
        ThreadKey key{ framework, threadID };
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = activeThreads_.find(key);
        return it != activeThreads_.end() && !it->second.playerIntimacyPartners.empty();
    }

    void IntimateThreadService::MarkIntimateThreadSexual(const std::string& framework, std::int32_t threadID) {
        ThreadKey key{ framework, threadID };
        const auto settingsSnap = State::WorldStore::GetSingleton().Snapshot();
        const bool enableCheatingDetection =
            settingsSnap && settingsSnap->settings ? settingsSnap->settings->enableIntimateCheatingDetection : true;
        const bool enableCheatingWalkIn =
            enableCheatingDetection &&
            (settingsSnap && settingsSnap->settings ? settingsSnap->settings->enableIntimateWalkIn_Cheating : true);
        const bool enableOpenWalkIn =
            settingsSnap && settingsSnap->settings ? settingsSnap->settings->enableIntimateWalkIn_OpenRelationship : true;
        std::vector<RE::FormID> toSuppressSpectators;
        std::vector<RE::FormID> toReleaseSpectators;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (auto it = activeThreads_.find(key); it != activeThreads_.end()) {
                it->second.hadSex = true;
                SyncThreadExternalSpectatorSuppressions(
                    key, it->second, activeThreads_, enableCheatingWalkIn, enableOpenWalkIn,
                    toSuppressSpectators, toReleaseSpectators);
            }
        }
        EmitExternalSpectatorSuppressionChanges(threadID, toSuppressSpectators, toReleaseSpectators);
    }

    void IntimateThreadService::ClearIntimateThread(const std::string& framework,
                                                    std::int32_t threadID,
                                                    bool hadSex) {
        ThreadKey key{ framework, threadID };
        bool found = false;
        bool finalHadSex = hadSex;
        std::vector<RE::FormID> recordedPartners;
        std::vector<RE::FormID> actorsToClearFaction;
        std::vector<RE::FormID> spectatorsToRelease;
        Engine::IEngineEventHooks::IntimateThreadEndedInfo sceneInfo{};
        sceneInfo.framework = framework;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = activeThreads_.find(key);
            if (it != activeThreads_.end()) {
                found = true;
                finalHadSex = it->second.hadSex || hadSex;
                recordedPartners = std::move(it->second.playerIntimacyPartners);
                sceneInfo.allActorIds = std::move(it->second.actorIDs);
                sceneInfo.victimActorIds = std::move(it->second.victimActorIDs);
                sceneInfo.sexualPairs.reserve(it->second.sexualPairs.size());
                for (const auto& sp : it->second.sexualPairs) {
                    sceneInfo.sexualPairs.emplace_back(sp.actorA, sp.actorB);
                }
                std::vector<RE::FormID> candidateClear = std::move(it->second.caughtMidActFactionActors);
                std::vector<RE::FormID> candidateReleaseSpectators =
                    std::move(it->second.suppressedExternalSpectators);
                activeThreads_.erase(it);
                hasActiveThreads_.store(!activeThreads_.empty(), std::memory_order_release);

                for (const RE::FormID actorId : candidateClear) {
                    bool stillCaughtElsewhere = false;
                    for (const auto& [otherKey, otherThread] : activeThreads_) {
                        (void)otherKey;
                        if (std::find(otherThread.caughtMidActFactionActors.begin(),
                                      otherThread.caughtMidActFactionActors.end(),
                                      actorId) != otherThread.caughtMidActFactionActors.end()) {
                            stillCaughtElsewhere = true;
                            break;
                        }
                    }
                    if (!stillCaughtElsewhere) {
                        actorsToClearFaction.push_back(actorId);
                    }
                }
                for (const RE::FormID actorId : candidateReleaseSpectators) {
                    bool stillSuppressedElsewhere = false;
                    for (const auto& [otherKey, otherThread] : activeThreads_) {
                        (void)otherKey;
                        if (std::find(otherThread.suppressedExternalSpectators.begin(),
                                      otherThread.suppressedExternalSpectators.end(),
                                      actorId) != otherThread.suppressedExternalSpectators.end()) {
                            stillSuppressedElsewhere = true;
                            break;
                        }
                    }
                    if (!stillSuppressedElsewhere) {
                        spectatorsToRelease.push_back(actorId);
                    }
                }
            }
        }

        if (!found) {
            MARAS_LOG_DEBUG("ClearIntimateThread: Thread {} #{} already cleared", framework, threadID);
            return;
        }

        EmitExternalSpectatorSuppressionChanges(threadID, {}, spectatorsToRelease);

        // Resolve human-readable location name outside mutex on game thread
        for (const RE::FormID rawId : sceneInfo.allActorIds) {
            if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(rawId); actor && !actor->IsDeleted()) {
                if (auto* loc = actor->GetCurrentLocation(); loc && loc->GetName() && loc->GetName()[0] != '\0') {
                    sceneInfo.locationName = loc->GetName();
                    break;
                }
                if (auto* cell = actor->GetParentCell(); cell && cell->GetName() && cell->GetName()[0] != '\0') {
                    sceneInfo.locationName = cell->GetName();
                    break;
                }
            }
        }

        ApplyCheatingCaughtFaction(std::move(actorsToClearFaction), /*add=*/false);
        if (auto* hooks = Engine::GetEngineEventHooks()) {
            hooks->OnIntimateThreadEnded(recordedPartners, finalHadSex, sceneInfo);
        }
        MARAS_LOG_INFO("ClearIntimateThread: Cleared thread {} #{} (partners={}, hadSex={})",
                       framework, threadID, recordedPartners.size(), finalHadSex);
        ChildrenFleeService::GetSingleton().QueueRefresh();
    }

    void IntimateThreadService::CollectSceneThreats(ChildrenFleeService::ThreatMap& threats) {
        std::vector<RE::FormID> actorIDs;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (const auto& [key, thread] : activeThreads_) {
                (void)key;
                actorIDs.insert(actorIDs.end(), thread.actorIDs.begin(), thread.actorIDs.end());
            }
        }
        for (RE::FormID id : actorIDs) {
            auto* participant = RE::TESForm::LookupByID<RE::Actor>(id);
            auto* cell = (participant && !participant->IsDeleted() && participant->Is3DLoaded())
                             ? participant->GetParentCell()
                             : nullptr;
            if (cell) {
                threats[cell->GetFormID()].push_back(participant->GetPosition());
            }
        }
    }

    bool IntimateThreadService::IsActorExposedToWitness(RE::Actor* witnessActor, RE::Actor* targetActor) {
        if (!witnessActor || !targetActor || witnessActor == targetActor) {
            return false;
        }
        if (!witnessActor->Is3DLoaded() || !targetActor->Is3DLoaded()) {
            return false;
        }
        if (witnessActor->IsDead()) {
            return false;
        }
        auto sitSleep = witnessActor->GetSitSleepState();
        if (sitSleep == RE::SIT_SLEEP_STATE::kIsSleeping ||
            sitSleep == RE::SIT_SLEEP_STATE::kWantToSleep ||
            sitSleep == RE::SIT_SLEEP_STATE::kWaitingForSleepAnim) {
            return false;
        }
        auto* witnessCell = witnessActor->GetParentCell();
        auto* targetCell = targetActor->GetParentCell();
        if (!witnessCell || !targetCell) {
            return false;
        }
        if (witnessCell->IsInteriorCell() || targetCell->IsInteriorCell()) {
            if (witnessCell != targetCell) {
                return false;
            }
        } else {
            auto* witnessWorld = witnessActor->GetWorldspace();
            auto* targetWorld = targetActor->GetWorldspace();
            if (!witnessWorld || witnessWorld != targetWorld) {
                return false;
            }
        }

        const float dist = witnessActor->GetPosition().GetDistance(targetActor->GetPosition());
        if (dist <= kCloseProximityDistance) {
            return true;
        }

        if (dist <= kVisualDistance) {
            if (witnessActor->CalculateLOS(targetActor, 2.0f * std::numbers::pi_v<float>) !=
                RE::ACTOR_LOS_LOCATION::kNone) {
                return true;
            }
        }
        return false;
    }

    bool IntimateThreadService::CheckVictimExposure(RE::Actor* victimActor, RE::Actor* cheaterActor) {
        return IsActorExposedToWitness(victimActor, cheaterActor);
    }

    void IntimateThreadService::PollActiveThreads() {
        if (auto* ui = RE::UI::GetSingleton(); ui && ui->GameIsPaused()) {
            return;
        }

        // Safety net for lost framework end events: ask Papyrus (which can query the framework API)
        // to confirm each tracked thread is still running. Papyrus clears the ones that are gone.
        std::vector<ThreadKey> trackedKeys;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            trackedKeys.reserve(activeThreads_.size());
            for (const auto& [key, thread] : activeThreads_) {
                (void)thread;
                trackedKeys.push_back(key);
            }
        }
        if (!trackedKeys.empty()) {
            auto* player = RE::PlayerCharacter::GetSingleton();
            const RE::FormID playerID = player ? player->GetFormID() : 0;
            for (const auto& key : trackedKeys) {
                EmitModCallbackEvent("maras_verify_intimate_thread",
                                     key.framework,
                                     static_cast<float>(key.threadID),
                                     playerID);
            }
        }

        std::vector<TrackedIntimateThread> threadsSnapshot;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            threadsSnapshot.reserve(activeThreads_.size());
            for (const auto& [key, thread] : activeThreads_) {
                (void)key;
                if ((thread.hasCheatingPotential || thread.hasOpenRelationshipPotential) &&
                    !thread.sexualPairs.empty()) {
                    threadsSnapshot.push_back(thread);
                }
            }
        }

        if (threadsSnapshot.empty()) {
            return;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->relationships || !snap->affairs) {
            return;
        }

        const bool enableCheatingDetection =
            snap->settings ? snap->settings->enableIntimateCheatingDetection : true;
        const bool enableOpenWalkIn =
            snap->settings ? snap->settings->enableIntimateWalkIn_OpenRelationship : true;

        for (const auto& thread : threadsSnapshot) {
            ThreadKey threadKey{ thread.framework, thread.threadID };
            const auto participantActorIds = ToStrongActorIds(thread.actorIDs);
            const auto nonConsentVictimIds = ToStrongActorIds(thread.victimActorIDs);

            // 1. Evaluate Cheaters
            if (enableCheatingDetection) {
                for (const auto& pc : thread.potentialCheaters) {
                    if (ContainsRawId(thread.victimActorIDs, pc.cheaterID)) {
                        continue;
                    }

                    // Find all partners this cheater engaged in sexual activity with in this thread
                    std::unordered_set<RE::FormID> activeAffairPartners;
                    for (const auto& sp : thread.sexualPairs) {
                        if (sp.actorA == pc.cheaterID) {
                            activeAffairPartners.insert(sp.actorB);
                        } else if (sp.actorB == pc.cheaterID) {
                            activeAffairPartners.insert(sp.actorA);
                        }
                    }

                    if (activeAffairPartners.empty()) {
                        continue;  // Scene hasn't reached sexual activity for this actor yet
                    }

                    auto* cheaterActor = RE::TESForm::LookupByID<RE::Actor>(pc.cheaterID);
                    if (!cheaterActor) {
                        continue;
                    }

                    for (RE::FormID victimID : pc.cachedVictimIDs) {
                        if (victimID == 0 || victimID == pc.cheaterID) {
                            continue;
                        }
                        if (ContainsRawId(thread.actorIDs, victimID)) {
                            continue;
                        }

                        // Re-verify that (cheaterID, victimID) is still a closed main-tier relationship
                        const auto* pairData = snap->relationships->FindEdge(
                            Foundation::ActorId{ pc.cheaterID }, Foundation::ActorId{ victimID });
                        if (!pairData || !Foundation::IsMainTierStatus(pairData->status) || pairData->isOpen) {
                            continue;
                        }

                        auto* victimActor = RE::TESForm::LookupByID<RE::Actor>(victimID);
                        if (!CheckVictimExposure(victimActor, cheaterActor)) {
                            continue;
                        }

                        // Victim is present and has LOS or close proximity
                        for (RE::FormID affairPartnerID : activeAffairPartners) {
                            if (!Domain::Relationships::IsIntimateCheatingPairEligible(
                                    *snap,
                                    Foundation::ActorId{ pc.cheaterID },
                                    Foundation::ActorId{ affairPartnerID },
                                    Foundation::ActorId{ victimID },
                                    participantActorIds,
                                    nonConsentVictimIds)) {
                                continue;
                            }

                            CaughtEventKey caughtKey{ pc.cheaterID, victimID, affairPartnerID };

                            // Deduplicate within the same thread session
                            {
                                std::lock_guard<std::mutex> lock(mutex_);
                                auto it = activeThreads_.find(threadKey);
                                if (it != activeThreads_.end()) {
                                    if (it->second.caughtEvents.contains(caughtKey)) {
                                        continue;
                                    }
                                    it->second.caughtEvents.insert(caughtKey);
                                }
                            }

                            // Check if the affair is actually secret from this victim
                            bool isSecretAffair = false;
                            const Foundation::CanonicalPairKey couplePair{
                                Foundation::ActorId{ pc.cheaterID },
                                Foundation::ActorId{ victimID },
                            };
                            for (const auto& rec : snap->affairs->GetForCouplePair(couplePair)) {
                                if (rec.cheater.raw() == pc.cheaterID &&
                                    rec.paramour.raw() == affairPartnerID &&
                                    rec.affairStatus == State::AffairStatus::Ongoing &&
                                    rec.isSecret) {
                                    isSecretAffair = true;
                                    break;
                                }
                            }

                            if (!isSecretAffair) {
                                // Affair was already discovered / known, do not re-expose or re-log
                                continue;
                            }

                            MARAS_LOG_INFO(
                                "PollActiveThreads: Walk-in caught! Cheater {:08X} with {:08X} caught by victim {:08X} in thread {} #{}",
                                pc.cheaterID, affairPartnerID, victimID, thread.framework, thread.threadID);

                            auto* partnerActor = RE::TESForm::LookupByID<RE::Actor>(affairPartnerID);
                            if (victimID == kPlayerFormID) {
                                std::string cName = cheaterActor->GetDisplayFullName();
                                std::string pName = partnerActor ? partnerActor->GetDisplayFullName()
                                                                 : ActorSvc::GetName(affairPartnerID);
                                std::string msg = TrFmt("hud.caught_cheating",
                                                        { { "cheater", cName }, { "partner", pName } });
                                QueueHUDMessage(std::move(msg));
                            }

                            // Notify Layer 4 + emit maras_cheating_caught event with victim as sender
                            SendCheatingCaughtEvent(victimActor, cheaterActor, partnerActor, thread.framework,
                                                    thread.threadID, /*isWalkIn=*/true, affairPartnerID);
                        }
                    }
                }
            }

            // 2. Evaluate Open Relationship Watchers
            if (!enableOpenWalkIn) {
                continue;
            }
            for (const auto& ow : thread.openRelationshipWatchers) {
                if (ContainsRawId(thread.victimActorIDs, ow.actorID)) {
                    continue;
                }
                // Find all partners this actor engaged in sexual activity with in this thread
                std::unordered_set<RE::FormID> activeSexPartners;
                for (const auto& sp : thread.sexualPairs) {
                    if (sp.actorA == ow.actorID) {
                        activeSexPartners.insert(sp.actorB);
                    } else if (sp.actorB == ow.actorID) {
                        activeSexPartners.insert(sp.actorA);
                    }
                }

                if (activeSexPartners.empty()) {
                    continue;  // Scene hasn't reached sexual activity for this actor yet
                }

                auto* partnerActor = RE::TESForm::LookupByID<RE::Actor>(ow.actorID);
                if (!partnerActor) {
                    continue;
                }

                for (RE::FormID witnessID : ow.cachedPartnerIDs) {
                    if (witnessID == 0 || witnessID == ow.actorID) {
                        continue;
                    }
                    if (std::find(thread.actorIDs.begin(), thread.actorIDs.end(), witnessID) !=
                        thread.actorIDs.end()) {
                        continue;
                    }

                    // Re-verify that (ow.actorID, witnessID) is still an open main-tier relationship
                    const auto* pairData = snap->relationships->FindEdge(
                        Foundation::ActorId{ ow.actorID }, Foundation::ActorId{ witnessID });
                    if (!pairData || !Foundation::IsMainTierStatus(pairData->status) || !pairData->isOpen) {
                        continue;
                    }

                    auto* witnessActor = RE::TESForm::LookupByID<RE::Actor>(witnessID);
                    if (!CheckVictimExposure(witnessActor, partnerActor)) {
                        continue;
                    }

                    // Open partner is present and has LOS or close proximity
                    for (RE::FormID sexPartnerID : activeSexPartners) {
                        if (!Domain::Relationships::IsIntimateOpenRelationshipPairEligible(
                                *snap,
                                Foundation::ActorId{ ow.actorID },
                                Foundation::ActorId{ sexPartnerID },
                                Foundation::ActorId{ witnessID },
                                participantActorIds,
                                nonConsentVictimIds)) {
                            continue;
                        }

                        CaughtEventKey witnessKey{ ow.actorID, witnessID, sexPartnerID };

                        // Deduplicate within the same thread session
                        {
                            std::lock_guard<std::mutex> lock(mutex_);
                            auto it = activeThreads_.find(threadKey);
                            if (it != activeThreads_.end()) {
                                if (it->second.openRelationshipWitnessEvents.contains(witnessKey)) {
                                    continue;
                                }
                                it->second.openRelationshipWitnessEvents.insert(witnessKey);
                            }
                        }

                        auto* sexPartnerActor = RE::TESForm::LookupByID<RE::Actor>(sexPartnerID);
                        MARAS_LOG_INFO(
                            "PollActiveThreads: Open relationship walk-in detected! Partner {:08X} with {:08X} detected by partner {:08X} in thread {} #{}",
                            ow.actorID, sexPartnerID, witnessID, thread.framework, thread.threadID);

                        // Send Papyrus event with witness as sender
                        SendOpenRelationshipWalkInEvent(witnessActor, partnerActor, sexPartnerActor,
                                                        thread.framework, thread.threadID, /*isWalkIn=*/true);
                    }
                }
            }
        }
    }

    void IntimateThreadService::SendCheatingCaughtEvent(RE::Actor* victimActor,
                                                        RE::Actor* cheaterActor,
                                                        RE::Actor* partnerActor,
                                                        const std::string& framework,
                                                        std::int32_t threadID,
                                                        bool isWalkIn,
                                                        RE::FormID fallbackPartnerID) {
        if (!victimActor) {
            return;
        }

        const RE::FormID victimID = victimActor->GetFormID();
        const RE::FormID cheaterID = cheaterActor ? cheaterActor->GetFormID() : 0;
        const RE::FormID partnerID = partnerActor ? partnerActor->GetFormID() : fallbackPartnerID;

        nlohmann::json payload;
        payload["victim"] = fmt::format("0x{:08X}", victimID);
        payload["victimName"] = victimActor->GetDisplayFullName();
        payload["cheater"] = fmt::format("0x{:08X}", cheaterID);
        payload["cheaterName"] = cheaterActor ? cheaterActor->GetDisplayFullName() : ActorSvc::GetName(cheaterID);
        payload["affairPartner"] = fmt::format("0x{:08X}", partnerID);
        payload["affairPartnerName"] = partnerActor ? partnerActor->GetDisplayFullName() : ActorSvc::GetName(partnerID);
        payload["framework"] = framework;
        payload["threadID"] = threadID;
        payload["isWalkIn"] = isWalkIn;

        std::string jsonStr = payload.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        EmitModCallbackEvent("maras_cheating_caught", std::move(jsonStr), static_cast<float>(threadID), victimID);
        MARAS_LOG_INFO(
            "IntimateThreadService: Sent maras_cheating_caught event: victim={:08X}, cheater={:08X}, partner={:08X}, walkIn={}",
            victimID, cheaterID, partnerID, isWalkIn);

        if (auto* hooks = Engine::GetEngineEventHooks()) {
            hooks->OnIntimateCheatingCaught(cheaterID, victimID, partnerID, framework, threadID, isWalkIn);
        }

        if (victimID == kPlayerFormID && cheaterID != 0 && cheaterID != kPlayerFormID) {
            bool needAddFaction = false;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (auto tIt = activeThreads_.find(ThreadKey{ framework, threadID });
                    tIt != activeThreads_.end()) {
                    if (std::find(tIt->second.caughtMidActFactionActors.begin(),
                                  tIt->second.caughtMidActFactionActors.end(),
                                  cheaterID) == tIt->second.caughtMidActFactionActors.end()) {
                        tIt->second.caughtMidActFactionActors.push_back(cheaterID);
                        needAddFaction = true;
                    }
                }
            }
            if (needAddFaction) {
                ApplyCheatingCaughtFaction({ cheaterID }, /*add=*/true);
            }
        }
    }

    void IntimateThreadService::SendOpenRelationshipWalkInEvent(RE::Actor* witnessActor,
                                                                RE::Actor* partnerActor,
                                                                RE::Actor* sexPartnerActor,
                                                                const std::string& framework,
                                                                std::int32_t threadID,
                                                                bool isWalkIn) {
        if (!witnessActor) {
            return;
        }

        const RE::FormID witnessID = witnessActor->GetFormID();
        const RE::FormID partnerID = partnerActor ? partnerActor->GetFormID() : 0;
        const RE::FormID sexPartnerID = sexPartnerActor ? sexPartnerActor->GetFormID() : 0;

        nlohmann::json payload;
        payload["witness"] = fmt::format("0x{:08X}", witnessID);
        payload["witnessName"] = witnessActor->GetDisplayFullName();
        payload["partner"] = fmt::format("0x{:08X}", partnerID);
        payload["partnerName"] = partnerActor ? partnerActor->GetDisplayFullName() : ActorSvc::GetName(partnerID);
        payload["sexPartner"] = fmt::format("0x{:08X}", sexPartnerID);
        payload["sexPartnerName"] =
            sexPartnerActor ? sexPartnerActor->GetDisplayFullName() : ActorSvc::GetName(sexPartnerID);
        payload["framework"] = framework;
        payload["threadID"] = threadID;
        payload["isWalkIn"] = isWalkIn;

        std::string jsonStr = payload.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        EmitModCallbackEvent("maras_open_relationship_walkin", std::move(jsonStr), static_cast<float>(threadID),
                             witnessID);
        MARAS_LOG_INFO(
            "IntimateThreadService: Sent maras_open_relationship_walkin event: witness={:08X}, partner={:08X}, sexPartner={:08X}, walkIn={}",
            witnessID, partnerID, sexPartnerID, isWalkIn);

        if (auto* hooks = Engine::GetEngineEventHooks()) {
            hooks->OnIntimateOpenRelationshipWalkIn(
                partnerID, witnessID, sexPartnerID, framework, threadID, isWalkIn);
        }
    }

}  // namespace MARAS
