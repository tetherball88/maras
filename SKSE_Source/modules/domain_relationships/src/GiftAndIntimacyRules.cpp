#include "maras/domain/relationships/GiftAndIntimacyRules.h"

#include "maras/domain/relationships/RelationshipRules.h"

#include <algorithm>
#include <format>
#include <limits>

namespace MARAS::Domain::Relationships {

    namespace {

        [[nodiscard]] bool ContainsActor(std::span<const ActorId> actors, ActorId target) noexcept {
            return std::find(actors.begin(), actors.end(), target) != actors.end();
        }

    }  // namespace

    bool HasTrackedPlayerStatus(
        const State::WorldStateSnapshot& snap,
        ActorId actor,
        const State::IActorMetadataProvider* meta,
        bool isEngineFamilyWithPlayer) noexcept {
        if (isEngineFamilyWithPlayer || actor.IsNull() || actor.IsPlayer() ||
            actor.IsUnknownFather() || actor.IsSyntheticChild()) {
            return false;
        }
        try {
            State::DefaultActorMetadataProvider fallbackMeta{};
            const auto& activeMeta = meta ? *meta : fallbackMeta;
            if (AreMarasFamilyMembers(snap, activeMeta, actor, ActorId::Player())) {
                return false;
            }
        } catch (...) {
            return false;
        }
        if (snap.relationships &&
            snap.relationships->GetStatus(actor, ActorId::Player()) != RelationshipStatus::Unknown) {
            return true;
        }
        return snap.actors && snap.actors->IsRegisteredAdult(Foundation::RefId{ actor.raw() });
    }

    GiftSessionOutcome EvaluateGiftSession(
        const State::WorldStateSnapshot& snap,
        ActorId receiver,
        std::string_view playerName,
        std::string_view receiverName,
        std::span<const GiftedItemEntry> items,
        const State::IActorMetadataProvider* meta,
        bool isReceiverEngineFamilyWithPlayer) {
        GiftSessionOutcome outcome{};
        if (!HasTrackedPlayerStatus(snap, receiver, meta, isReceiverEngineFamilyWithPlayer) || items.empty()) {
            return outcome;
        }

        std::int64_t totalGold = 0;
        for (const auto& item : items) {
            if (item.count <= 0 || item.itemName.empty()) {
                continue;
            }
            if (!outcome.formattedItems.empty()) {
                outcome.formattedItems.push_back(',');
            }
            outcome.formattedItems.append(item.itemName);
            if (item.count > 1) {
                outcome.formattedItems.append(std::format("({})", item.count));
            }
            const std::int64_t unitGold = std::max<std::int32_t>(0, item.unitGoldValue);
            totalGold += static_cast<std::int64_t>(item.count) * unitGold;
        }

        if (outcome.formattedItems.empty()) {
            return outcome;
        }

        constexpr auto kMaxGold = static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max());
        outcome.totalGoldValue = static_cast<std::int32_t>(std::clamp<std::int64_t>(totalGold, 0, kMaxGold));
        outcome.valid = true;
        outcome.skyrimNetMessage = std::format(
            "{} gifted {} to {} of total value {}.",
            playerName,
            outcome.formattedItems,
            receiverName,
            outcome.totalGoldValue);
        return outcome;
    }

    IntimateThreadRelationshipTargets EvaluateIntimateThreadRelationshipTargets(
        const State::WorldStateSnapshot& snap,
        std::span<const ActorId> participants,
        std::span<const ActorId> nonConsensualVictims) {
        IntimateThreadRelationshipTargets result{};
        if (!snap.relationships || participants.empty()) {
            return result;
        }

        std::vector<ActorId> uniqueParticipants;
        uniqueParticipants.reserve(participants.size());
        for (const ActorId actor : participants) {
            if (!actor.IsNull() && !ContainsActor(uniqueParticipants, actor)) {
                uniqueParticipants.push_back(actor);
            }
        }
        if (uniqueParticipants.empty()) {
            return result;
        }

        const auto& allEdges = snap.relationships->AllEdges();
        const bool enableCheatingDetection =
            snap.settings ? snap.settings->enableIntimateCheatingDetection : true;
        const bool enablePolygamy = snap.settings ? snap.settings->enablePlayerPolygamy : false;
        const bool enableOpenWalkIn =
            snap.settings ? snap.settings->enableIntimateWalkIn_OpenRelationship : true;

        for (const ActorId actor : uniqueParticipants) {
            if (ContainsActor(nonConsensualVictims, actor)) {
                continue;
            }

            bool hasConsensualOther = false;
            for (const ActorId other : uniqueParticipants) {
                if (!other.IsNull() && other != actor && !ContainsActor(nonConsensualVictims, other)) {
                    hasConsensualOther = true;
                    break;
                }
            }
            if (!hasConsensualOther) {
                continue;
            }

            std::vector<ActorId> absentClosedPartners;
            std::vector<ActorId> absentOpenPartners;

            for (const auto& [pairKey, pairData] : allEdges) {
                if (!pairKey.Contains(actor) || !Foundation::IsMainTierStatus(pairData.status)) {
                    continue;
                }
                const ActorId partner = pairKey.Other(actor);
                if (partner.IsNull()) {
                    continue;
                }

                // 1. Group scene exemption: partner is participating in the thread
                if (ContainsActor(uniqueParticipants, partner)) {
                    continue;
                }

                // 2. Co-spouse intimacy exemption: two or more Player co-spouses intimate with no non-co-spouse third party
                if (partner.IsPlayer() && IsPlayerActiveMainPartner(snap, actor)) {
                    bool hasNonCoSpouseOther = false;
                    for (const ActorId other : uniqueParticipants) {
                        if (other.IsNull() || other == actor || other.IsPlayer() ||
                            ContainsActor(nonConsensualVictims, other)) {
                            continue;
                        }
                        if (!IsPlayerActiveMainPartner(snap, other)) {
                            hasNonCoSpouseOther = true;
                            break;
                        }
                    }
                    if (!hasNonCoSpouseOther) {
                        continue;
                    }
                }

                // 3. Open relationship
                if (pairData.isOpen) {
                    if (enableOpenWalkIn) {
                        absentOpenPartners.push_back(partner);
                    }
                    continue;
                }

                // 4. Master cheating detection toggle & Player polygamy exemption
                if (!enableCheatingDetection) {
                    continue;
                }
                if (actor.IsPlayer() && enablePolygamy) {
                    continue;
                }

                absentClosedPartners.push_back(partner);
            }

            if (!absentClosedPartners.empty()) {
                result.potentialCheaters.push_back(IntimatePotentialCheater{
                    .cheater = actor,
                    .absentClosedPartners = std::move(absentClosedPartners),
                });
            }
            if (!absentOpenPartners.empty()) {
                result.openRelationshipWatchers.push_back(IntimateOpenWatcher{
                    .participant = actor,
                    .absentOpenPartners = std::move(absentOpenPartners),
                });
            }
        }

        return result;
    }

    bool IsIntimateCheatingPairEligible(
        const State::WorldStateSnapshot& snap,
        ActorId cheater,
        ActorId affairPartner,
        ActorId absentPartner,
        std::span<const ActorId> threadParticipants,
        std::span<const ActorId> nonConsensualVictims) noexcept {
        if (!snap.relationships ||
            cheater.IsNull() || affairPartner.IsNull() || absentPartner.IsNull() ||
            cheater == affairPartner || absentPartner == cheater || absentPartner == affairPartner) {
            return false;
        }
        const bool enableCheatingDetection =
            snap.settings ? snap.settings->enableIntimateCheatingDetection : true;
        if (!enableCheatingDetection) {
            return false;
        }
        if (ContainsActor(nonConsensualVictims, cheater) ||
            ContainsActor(nonConsensualVictims, affairPartner)) {
            return false;
        }
        if (cheater.IsPlayer() && snap.settings && snap.settings->enablePlayerPolygamy) {
            return false;
        }
        if (ContainsActor(threadParticipants, absentPartner)) {
            return false;
        }
        if (absentPartner.IsPlayer() &&
            IsPlayerActiveMainPartner(snap, cheater) &&
            IsPlayerActiveMainPartner(snap, affairPartner)) {
            return false;
        }
        const auto* pairData = snap.relationships->FindEdge(cheater, absentPartner);
        return pairData && Foundation::IsMainTierStatus(pairData->status) && !pairData->isOpen;
    }

    bool IsIntimateOpenRelationshipPairEligible(
        const State::WorldStateSnapshot& snap,
        ActorId participant,
        ActorId sexPartner,
        ActorId absentOpenPartner,
        std::span<const ActorId> threadParticipants,
        std::span<const ActorId> nonConsensualVictims) noexcept {
        if (!snap.relationships ||
            participant.IsNull() || sexPartner.IsNull() || absentOpenPartner.IsNull() ||
            participant == sexPartner || absentOpenPartner == participant || absentOpenPartner == sexPartner) {
            return false;
        }
        const bool enableOpenWalkIn =
            snap.settings ? snap.settings->enableIntimateWalkIn_OpenRelationship : true;
        if (!enableOpenWalkIn) {
            return false;
        }
        if (ContainsActor(nonConsensualVictims, participant) ||
            ContainsActor(nonConsensualVictims, sexPartner)) {
            return false;
        }
        if (ContainsActor(threadParticipants, absentOpenPartner)) {
            return false;
        }
        if (absentOpenPartner.IsPlayer() &&
            IsPlayerActiveMainPartner(snap, participant) &&
            IsPlayerActiveMainPartner(snap, sexPartner)) {
            return false;
        }
        const auto* pairData = snap.relationships->FindEdge(participant, absentOpenPartner);
        return pairData && Foundation::IsMainTierStatus(pairData->status) && pairData->isOpen;
    }

    IntimateThreadParticipantEvaluation EvaluateIntimateThreadParticipants(
        const State::WorldStateSnapshot& snap,
        std::span<const ActorId> participants,
        bool hasThreadCheatingOrOpenPotential,
        std::span<const ActorId> engineFamilyWithPlayer,
        const State::IActorMetadataProvider* meta,
        std::span<const ActorId> nonConsensualVictims) {
        IntimateThreadParticipantEvaluation eval{};
        bool hasPlayer = false;
        std::vector<ActorId> uniqueParticipants;
        uniqueParticipants.reserve(participants.size());

        for (const ActorId actor : participants) {
            if (actor.IsNull()) {
                continue;
            }
            if (actor.IsPlayer()) {
                hasPlayer = true;
            }
            if (std::find(uniqueParticipants.begin(), uniqueParticipants.end(), actor) ==
                uniqueParticipants.end()) {
                uniqueParticipants.push_back(actor);
            }
        }

        const bool enableCheatingDetection =
            snap.settings ? snap.settings->enableIntimateCheatingDetection : true;
        const bool playerIsVictim = ContainsActor(nonConsensualVictims, ActorId::Player());

        for (const ActorId actor : uniqueParticipants) {
            if (actor.IsPlayer()) {
                continue;
            }
            const bool actorIsVictim = ContainsActor(nonConsensualVictims, actor);
            if (hasPlayer &&
                !playerIsVictim &&
                !actorIsVictim &&
                HasTrackedPlayerStatus(snap, actor, meta, ContainsActor(engineFamilyWithPlayer, actor))) {
                eval.playerIntimacyPartners.push_back(actor);
            }
            if (enableCheatingDetection &&
                !actorIsVictim &&
                hasThreadCheatingOrOpenPotential &&
                snap.relationships &&
                Foundation::IsMainTierStatus(snap.relationships->GetStatus(actor, ActorId::Player())) &&
                IsActorCheating(snap, actor) &&
                snap.affairs &&
                snap.affairs->HasCheatedOn(actor, ActorId::Player())) {
                eval.cheatersCaughtMidAct.push_back(actor);
            }
        }

        return eval;
    }

    IntimateThreadCompletionOutcome EvaluateIntimateThreadCompletion(
        const State::WorldStateSnapshot& snap,
        std::span<const ActorId> recordedPartners,
        bool hadSex,
        std::span<const ActorId> engineFamilyWithPlayer,
        const State::IActorMetadataProvider* meta) {
        IntimateThreadCompletionOutcome outcome{};
        outcome.baseAffection = hadSex ? 15.0f : 8.0f;

        for (const ActorId partner : recordedPartners) {
            if (!HasTrackedPlayerStatus(snap, partner, meta, ContainsActor(engineFamilyWithPlayer, partner))) {
                continue;
            }
            if (std::find(outcome.eligiblePartners.begin(), outcome.eligiblePartners.end(), partner) ==
                outcome.eligiblePartners.end()) {
                outcome.eligiblePartners.push_back(partner);
            }
        }

        return outcome;
    }

}  // namespace MARAS::Domain::Relationships
