#include "maras/domain/agency/FamilyLifecycleRules.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace MARAS::Domain::Agency {

    namespace {

        constexpr float kMinRelationshipTenureDays = 7.0f;
        constexpr float kMinMotherConceptionCooldownDays = 21.0f;
        constexpr int kDiceRollBirthChancePct = 50;
        constexpr int kDiceRollTrainingChancePct = 50;

        [[nodiscard]] bool IsActiveRomanticStatus(RelationshipStatus s) noexcept {
            return s == RelationshipStatus::Married ||
                   s == RelationshipStatus::Engaged ||
                   s == RelationshipStatus::Dating ||
                   s == RelationshipStatus::Lover;
        }

        [[nodiscard]] bool IsMainPartnerStatus(RelationshipStatus s) noexcept {
            return s == RelationshipStatus::Married ||
                   s == RelationshipStatus::Engaged ||
                   s == RelationshipStatus::Dating;
        }

        [[nodiscard]] bool IsPlayerExclusivePartner(
            const State::WorldStateSnapshot& snap,
            ActorId npc) noexcept {
            if (!snap.relationships || npc.IsNull() || npc.IsPlayer()) {
                return false;
            }
            const RelationshipStatus st = snap.relationships->GetStatus(ActorId::Player(), npc);
            if (!IsMainPartnerStatus(st)) {
                return false;
            }
            if (snap.relationships->IsPairOpen(ActorId::Player(), npc)) {
                return false;
            }
            if (st == RelationshipStatus::Married && snap.settings && snap.settings->enablePlayerPolygamy) {
                return false;
            }
            return true;
        }

        [[nodiscard]] bool IsPlayerActivePartner(const State::WorldStateSnapshot& snap, ActorId npc) noexcept {
            if (!snap.relationships || npc.IsNull() || npc.IsPlayer()) {
                return false;
            }
            return IsActiveRomanticStatus(snap.relationships->GetStatus(ActorId::Player(), npc));
        }

        [[nodiscard]] bool IsNpcInPlayerHouseholdOrMarriedToPlayer(
            const State::WorldStateSnapshot& snap,
            ActorId npc) noexcept {
            if (npc.IsNull()) {
                return false;
            }
            if (npc.IsPlayer()) {
                return true;
            }
            if (snap.relationships &&
                snap.relationships->GetStatus(ActorId::Player(), npc) == RelationshipStatus::Married) {
                return true;
            }
            if (snap.household && !snap.household->GetTenantHouse(npc.raw()).IsNull()) {
                return true;
            }
            return false;
        }

        [[nodiscard]] bool IsActorChildStage(const State::WorldStateSnapshot& snap, ActorId actor) noexcept {
            if (!snap.lineage || actor.IsNull()) {
                return false;
            }
            const auto* rec = snap.lineage->FindChild(ChildId{ actor.raw() });
            return rec != nullptr && rec->stage != ChildStage::Adult;
        }

        [[nodiscard]] float ComputePairTenureDays(
            const State::RelationshipEdgeRecord* edge,
            float fallbackStartDay,
            float currentGameDay) noexcept {
            if (edge && !edge->statusHistory.empty()) {
                float earliestActiveDay = -1.0f;
                for (const auto& entry : edge->statusHistory) {
                    if (IsActiveRomanticStatus(entry.toStatus) && entry.timestamp > 0.0f) {
                        if (earliestActiveDay < 0.0f || entry.timestamp < earliestActiveDay) {
                            earliestActiveDay = entry.timestamp;
                        }
                    }
                }
                if (earliestActiveDay > 0.0f) {
                    return std::max(0.0f, currentGameDay - earliestActiveDay);
                }
            }
            if (fallbackStartDay > 0.0f) {
                return std::max(0.0f, currentGameDay - fallbackStartDay);
            }
            // Pre-existing vanilla couples imported without transition timestamps are already established.
            return kMinRelationshipTenureDays;
        }

        struct SideAffairInfo {
            bool hasPhysicalAffair{ false };
            bool hasTalkingOnlyAffair{ false };
            float earliestStageDay{ -1.0f };
        };

        [[nodiscard]] SideAffairInfo InspectOngoingAffairsBetween(
            const State::WorldStateSnapshot& snap,
            ActorId a,
            ActorId b) noexcept {
            SideAffairInfo info{};
            if (!snap.affairs) {
                return info;
            }
            for (const auto& [id, rec] : snap.affairs->AllRecords()) {
                (void)id;
                if (rec.affairStatus != Foundation::AffairStatus::Ongoing) {
                    continue;
                }
                const bool matchesPair =
                    (rec.cheater == a && rec.paramour == b) ||
                    (rec.cheater == b && rec.paramour == a);
                if (!matchesPair) {
                    continue;
                }
                if (rec.affairStage == Foundation::AffairStage::Physical) {
                    info.hasPhysicalAffair = true;
                    if (rec.stageStartDay > 0.0f &&
                        (info.earliestStageDay < 0.0f || rec.stageStartDay < info.earliestStageDay)) {
                        info.earliestStageDay = rec.stageStartDay;
                    }
                } else {
                    info.hasTalkingOnlyAffair = true;
                }
            }
            return info;
        }

        [[nodiscard]] bool IsConsensualSideRelationForPlayerPartner(
            const State::WorldStateSnapshot& snap,
            ActorId actorA,
            ActorId actorB,
            RelationshipStatus pairStatus) noexcept {
            if (!snap.relationships || !IsActiveRomanticStatus(pairStatus)) {
                return false;
            }
            auto isConsensualWithPlayer = [&](ActorId npc) noexcept -> bool {
                const RelationshipStatus st = snap.relationships->GetStatus(ActorId::Player(), npc);
                if (!IsActiveRomanticStatus(st)) {
                    return true;
                }
                if (st == RelationshipStatus::Lover) {
                    return true;
                }
                if (snap.relationships->IsPairOpen(ActorId::Player(), npc)) {
                    return true;
                }
                if (st == RelationshipStatus::Married && snap.settings && snap.settings->enablePlayerPolygamy) {
                    return true;
                }
                return false;
            };
            const bool aIsPlayerPartner = IsPlayerActivePartner(snap, actorA);
            const bool bIsPlayerPartner = IsPlayerActivePartner(snap, actorB);
            if (!aIsPlayerPartner && !bIsPlayerPartner) {
                return false;
            }
            return isConsensualWithPlayer(actorA) && isConsensualWithPlayer(actorB);
        }

    }  // namespace

    ScheduledFamilyLifecycleGate EvaluateScheduledFamilyLifecycleGate(
        const State::WorldStateSnapshot& snap,
        float currentGameDay) noexcept {
        if (!snap.settings || !snap.cooldowns) {
            return ScheduledFamilyLifecycleGate::SkipDisabled;
        }
        if (!snap.settings->enableAutonomousFamilyLifecycle) {
            return ScheduledFamilyLifecycleGate::SkipDisabled;
        }
        if (!snap.settings->initialRelationshipScanDone) {
            return ScheduledFamilyLifecycleGate::SkipBeforeInitialScan;
        }
        if (currentGameDay <= 0.0f) {
            return ScheduledFamilyLifecycleGate::SkipCooldown;
        }
        const float lastDay = snap.cooldowns->lastFamilyLifecycleDay;
        if (lastDay < 0.0f) {
            return ScheduledFamilyLifecycleGate::SeedBaseline;
        }
        const float interval = static_cast<float>(std::clamp(
            snap.settings->familyLifecycleIntervalDays,
            State::kMinFamilyLifecycleIntervalDays,
            State::kMaxFamilyLifecycleIntervalDays));
        if ((currentGameDay - lastDay) < interval) {
            return ScheduledFamilyLifecycleGate::SkipCooldown;
        }
        return ScheduledFamilyLifecycleGate::Run;
    }

    std::int32_t CountLivingSharedChildren(
        const State::WorldStateSnapshot& snap,
        ActorId actorA,
        ActorId actorB) noexcept {
        if (!snap.lineage || actorA.IsNull() || actorB.IsNull() || actorA == actorB) {
            return 0;
        }
        std::int32_t count = 0;
        for (const auto& [cid, rec] : snap.lineage->AllChildren()) {
            if (snap.deceased && snap.deceased->IsDeceased(ActorId{ cid.raw() })) {
                continue;
            }
            const bool sharedBio =
                (rec.bioMother == actorA && rec.bioFather == actorB) ||
                (rec.bioMother == actorB && rec.bioFather == actorA);
            const bool sharedPresumed =
                (rec.bioMother == actorA && rec.presumedFather == actorB) ||
                (rec.bioMother == actorB && rec.presumedFather == actorA);
            const bool sharedGuardians =
                rec.guardians.HasGuardian(actorA) && rec.guardians.HasGuardian(actorB);
            if (sharedBio || sharedPresumed || sharedGuardians) {
                ++count;
            }
        }
        return count;
    }

    std::int32_t CountLivingMotherBioChildren(
        const State::WorldStateSnapshot& snap,
        ActorId motherId) noexcept {
        if (!snap.lineage || motherId.IsNull()) {
            return 0;
        }
        std::int32_t count = 0;
        for (const auto& [cid, rec] : snap.lineage->AllChildren()) {
            if (snap.deceased && snap.deceased->IsDeceased(ActorId{ cid.raw() })) {
                continue;
            }
            if (rec.bioMother == motherId) {
                ++count;
            }
        }
        return count;
    }

    bool MotherHasActiveUnbornOrInfant(
        const State::WorldStateSnapshot& snap,
        ActorId motherId) noexcept {
        if (!snap.lineage || motherId.IsNull()) {
            return false;
        }
        for (const auto& [cid, rec] : snap.lineage->AllChildren()) {
            if (snap.deceased && snap.deceased->IsDeceased(ActorId{ cid.raw() })) {
                continue;
            }
            if (rec.bioMother == motherId &&
                (rec.stage == ChildStage::Unborn || rec.stage == ChildStage::Infant)) {
                return true;
            }
        }
        return false;
    }

    std::vector<FamilyBirthCandidate> FilterEligibleBirthCouples(
        const State::WorldStateSnapshot& snap,
        float currentGameDay,
        const State::IActorMetadataProvider& meta) {
        std::vector<FamilyBirthCandidate> out;
        if (!snap.settings || !snap.relationships || !snap.cooldowns) {
            return out;
        }

        const auto& settings = *snap.settings;
        const std::int32_t maxPerCouple = std::clamp(settings.maxChildrenPerNpcCouple, 1, 6);
        const std::int32_t maxPerMother = maxPerCouple + 1;
        const float conceptionCooldown = std::max(
            kMinMotherConceptionCooldownDays,
            static_cast<float>(std::clamp(settings.nativePregnancyDays, State::kMinNativePregnancyDays, State::kMaxNativePregnancyDays) +
                               std::clamp(settings.nativeInfancyDays, State::kMinNativeInfancyDays, State::kMaxNativeInfancyDays)));

        // Gather unique candidate pairs from active relationship edges AND ongoing physical affairs.
        std::vector<State::CanonicalPairKey> candidatePairs;
        std::unordered_set<State::CanonicalPairKey, State::CanonicalPairKeyHash> seenPairs;

        for (const auto& [pairKey, edge] : snap.relationships->AllEdges()) {
            if (!IsActiveRomanticStatus(edge.status)) {
                continue;
            }
            if (seenPairs.insert(pairKey).second) {
                candidatePairs.push_back(pairKey);
            }
        }

        if (snap.affairs) {
            for (const auto& [id, rec] : snap.affairs->AllRecords()) {
                (void)id;
                if (rec.affairStatus != Foundation::AffairStatus::Ongoing ||
                    rec.affairStage != Foundation::AffairStage::Physical) {
                    continue;
                }
                if (rec.cheater.IsNull() || rec.paramour.IsNull() || rec.cheater == rec.paramour) {
                    continue;
                }
                const State::CanonicalPairKey pairKey(rec.cheater, rec.paramour);
                if (seenPairs.insert(pairKey).second) {
                    candidatePairs.push_back(pairKey);
                }
            }
        }

        for (const auto& pairKey : candidatePairs) {
            const ActorId a = pairKey.first;
            const ActorId b = pairKey.second;
            if (a.IsNull() || b.IsNull() || a.IsPlayer() || b.IsPlayer()) {
                continue;
            }
            if (!meta.IsAliveAndValid(a) || !meta.IsAliveAndValid(b)) {
                continue;
            }
            if (snap.deceased && (snap.deceased->IsDeceased(a) || snap.deceased->IsDeceased(b))) {
                continue;
            }
            if (IsActorChildStage(snap, a) || IsActorChildStage(snap, b)) {
                continue;
            }

            const ActorSex sexA = meta.GetSex(a);
            const ActorSex sexB = meta.GetSex(b);
            if (sexA == ActorSex::Unknown || sexB == ActorSex::Unknown || sexA == sexB) {
                continue;
            }

            const ActorId mother = (sexA == ActorSex::Female) ? a : b;
            const ActorId father = (sexA == ActorSex::Male) ? a : b;

            const auto* edge = snap.relationships->FindEdge(pairKey);
            const RelationshipStatus pairStatus = edge ? edge->status : RelationshipStatus::Candidate;
            const SideAffairInfo affairInfo = InspectOngoingAffairsBetween(snap, mother, father);

            const bool motherIsPlayerMainPartner =
                IsMainPartnerStatus(snap.relationships->GetStatus(ActorId::Player(), mother));
            const bool fatherIsPlayerMainPartner =
                IsMainPartnerStatus(snap.relationships->GetStatus(ActorId::Player(), father));
            const bool pairHasOwnMainBond =
                IsMainPartnerStatus(pairStatus) &&
                !IsPlayerExclusivePartner(snap, mother) &&
                !IsPlayerExclusivePartner(snap, father);
            // Treat as a Player-partner side relationship when a committed Player partner
            // (Married/Engaged/Dating) is conceiving outside an independent non-exclusive NPC marriage/bond,
            // OR when a Player partner is in a side Lover/Affair pairing.
            const bool involvesPlayerPartner =
                (motherIsPlayerMainPartner || fatherIsPlayerMainPartner) ||
                (!pairHasOwnMainBond && (IsPlayerActivePartner(snap, mother) || IsPlayerActivePartner(snap, father)));

            bool isOpenLover = false;
            bool isPhysicalAffair = affairInfo.hasPhysicalAffair;

            if (involvesPlayerPartner) {
                if (!settings.autonomousFamilyAllowPlayerPartnerSideChildren) {
                    continue;
                }
                isOpenLover = IsConsensualSideRelationForPlayerPartner(snap, mother, father, pairStatus);
                // Strictly require either a consensual open/polygamous/non-exclusive side bond OR a Physical affair
                // (reject Talking-only affairs).
                if (!isOpenLover && !isPhysicalAffair) {
                    continue;
                }
            } else {
                // Normal NPC-NPC pair: must be Married/Engaged/Dating, an open/consensual Lover, or a Physical affair.
                if (!IsActiveRomanticStatus(pairStatus) && !isPhysicalAffair) {
                    continue;
                }
                if (pairStatus == RelationshipStatus::Lover &&
                    affairInfo.hasTalkingOnlyAffair && !affairInfo.hasPhysicalAffair) {
                    continue;
                }
            }

            // Hard per-mother active pregnancy/infant block
            if (MotherHasActiveUnbornOrInfant(snap, mother)) {
                continue;
            }

            // Hard per-mother conception cooldown
            if (const auto it = snap.cooldowns->npcLastConceptionDay.find(mother);
                it != snap.cooldowns->npcLastConceptionDay.end() && it->second > 0.0f &&
                (currentGameDay - it->second) < conceptionCooldown) {
                continue;
            }

            // Hard per-couple & per-mother caps (inclusive of existing children)
            const std::int32_t coupleChildren = CountLivingSharedChildren(snap, mother, father);
            if (coupleChildren >= maxPerCouple) {
                continue;
            }
            const std::int32_t motherChildren = CountLivingMotherBioChildren(snap, mother);
            if (motherChildren >= maxPerMother) {
                continue;
            }

            const float daysTogether = ComputePairTenureDays(edge, affairInfo.earliestStageDay, currentGameDay);
            if (!isPhysicalAffair && daysTogether < kMinRelationshipTenureDays) {
                continue;
            }

            int weight = 1;
            if (pairStatus == RelationshipStatus::Married) {
                weight = 10;
            } else if (pairStatus == RelationshipStatus::Engaged) {
                weight = 6;
            } else if (pairStatus == RelationshipStatus::Dating) {
                weight = 4;
            } else if (isOpenLover || isPhysicalAffair) {
                weight = 3;
            } else if (pairStatus == RelationshipStatus::Lover) {
                weight = 2;
            }
            // Prefer couples with fewer existing children
            if (coupleChildren == 0) {
                weight += 3;
            }

            const ActorId motherMain =
                snap.relationships->FindOtherCommittedPartner(mother, father, snap.deceased.get());
            const ActorId presumedFather = (!motherMain.IsNull() && motherMain != father) ? motherMain : ActorId{};

            FamilyBirthCandidate cand{};
            cand.motherId = mother;
            cand.fatherId = father;
            cand.relationshipStatus = pairStatus;
            cand.isPlayerPartnerSideRelation = involvesPlayerPartner;
            cand.isOpenLover = isOpenLover;
            cand.isPhysicalAffair = isPhysicalAffair;
            cand.presumedFatherId = presumedFather;
            cand.coupleLivingChildren = coupleChildren;
            cand.motherTotalLivingChildren = motherChildren;
            cand.daysTogether = daysTogether;
            cand.weight = weight;
            out.push_back(std::move(cand));
        }

        std::sort(out.begin(), out.end(), [](const FamilyBirthCandidate& lhs, const FamilyBirthCandidate& rhs) {
            if (lhs.weight != rhs.weight) {
                return lhs.weight > rhs.weight;
            }
            if (lhs.motherId != rhs.motherId) {
                return lhs.motherId < rhs.motherId;
            }
            return lhs.fatherId < rhs.fatherId;
        });

        return out;
    }

    std::vector<FamilyTrainingCandidate> FilterEligibleTrainingChildren(
        const State::WorldStateSnapshot& snap,
        float currentGameDay,
        const Domain::Lineage::TrainingCatalog& catalog,
        const State::IActorMetadataProvider& meta,
        const Domain::Lineage::IParentAffiliationPort* affiliationPort) {
        std::vector<FamilyTrainingCandidate> out;
        if (!snap.settings || !snap.lineage || !snap.settings->autonomousFamilyAllowTraining) {
            return out;
        }
        if (catalog.GetClassCount() <= 0) {
            return out;
        }

        const float minDays = static_cast<float>(std::clamp(
            snap.settings->minChildDaysBeforeAutonomousTraining,
            State::kMinChildDaysBeforeAutonomousTraining,
            State::kMaxChildDaysBeforeAutonomousTraining));

        auto evaluateParentGuildBonus = [&](ActorId pid, const Domain::Lineage::TrainingClassSpec& spec) -> int {
            if (!affiliationPort || pid.IsNull() || pid.IsPlayer()) {
                return 0;
            }
            for (const auto& npcKey : spec.leaderNpcKeys) {
                if (affiliationPort->MatchesNpcKey(pid, npcKey)) {
                    return 10;
                }
            }
            for (const auto& fKey : spec.leaderFactionKeys) {
                if (affiliationPort->GetFactionRank(pid, fKey) >= 0) {
                    return 10;
                }
            }
            for (const auto& fKey : spec.memberFactionKeys) {
                const std::int32_t rank = affiliationPort->GetFactionRank(pid, fKey);
                if (rank >= 0) {
                    return (spec.leaderFactionRank >= 0 && rank >= spec.leaderFactionRank) ? 10 : 6;
                }
            }
            if (!spec.requiredFactionKey.empty() &&
                affiliationPort->GetFactionRank(pid, spec.requiredFactionKey) >= 0) {
                return 6;
            }
            return 0;
        };

        for (const auto& [cid, rec] : snap.lineage->AllChildren()) {
            if (rec.stage != ChildStage::Child) {
                continue;
            }
            if (snap.deceased && snap.deceased->IsDeceased(ActorId{ cid.raw() })) {
                continue;
            }
            // Protect quest-involved children and honor the vanilla/placed (0x00..0xFE) opt-out toggle.
            const bool isPlacedPluginChild = !cid.IsSynthetic() && !cid.IsDynamicRuntimeActor();
            if (isPlacedPluginChild && !snap.settings->autonomousFamilyAllowVanillaChildren) {
                continue;
            }
            if (meta.IsChildQuestProtected(cid)) {
                continue;
            }
            // Never autonomously send player-lineage, player-custody, or player-household children to training.
            if (rec.guardians.HasGuardian(ActorId::Player()) ||
                rec.bioMother.IsPlayer() ||
                rec.bioFather.IsPlayer() ||
                rec.presumedFather.IsPlayer()) {
                continue;
            }
            bool inPlayerHousehold = false;
            for (const ActorId g : rec.guardians.AsArray()) {
                if (IsNpcInPlayerHouseholdOrMarriedToPlayer(snap, g)) {
                    inPlayerHousehold = true;
                }
            }
            if (inPlayerHousehold) {
                continue;
            }

            ActorId parentA{};
            ActorId parentB{};
            auto pushUniqueParent = [&](ActorId candidate) {
                if (candidate.IsNull() || candidate.IsUnknownFather() || candidate == parentA || candidate == parentB) {
                    return;
                }
                if (parentA.IsNull()) {
                    parentA = candidate;
                } else if (parentB.IsNull()) {
                    parentB = candidate;
                }
            };
            if (rec.guardians.HasAnyGuardian()) {
                for (const ActorId g : rec.guardians.AsArray()) {
                    pushUniqueParent(g);
                }
            } else if (!rec.isAdopted) {
                pushUniqueParent(rec.bioMother);
                const bool hideBioFather =
                    rec.paternitySecret.isSecretForPartner || rec.paternitySecret.isSecretForBioFather;
                pushUniqueParent(hideBioFather ? rec.presumedFather : rec.bioFather);
            }
            const bool hasLivingParent =
                (!parentA.IsNull() && !parentA.IsPlayer() && meta.IsAliveAndValid(parentA) &&
                 (!snap.deceased || !snap.deceased->IsDeceased(parentA))) ||
                (!parentB.IsNull() && !parentB.IsPlayer() && meta.IsAliveAndValid(parentB) &&
                 (!snap.deceased || !snap.deceased->IsDeceased(parentB)));
            if (!hasLivingParent) {
                continue;
            }

            // Pre-existing placed biological children (0x00..0xFE) were already raised in Skyrim before
            // ScanExistingRelationships stamped rec.timestamp; only adopted orphans and MARAS/FMR-born
            // children wait minChildDaysBeforeAutonomousTraining from their adoption/Stage-2 timestamp.
            const bool isPreExistingPlacedBioChild =
                isPlacedPluginChild && !rec.isAdopted && rec.birthTimestamp <= 0.0f;
            const float stage2Anchor =
                isPreExistingPlacedBioChild
                    ? 0.0f
                    : std::max(rec.birthTimestamp, static_cast<float>(rec.timestamp));
            const float daysInStage2 = (stage2Anchor > 0.0f && currentGameDay > stage2Anchor)
                                           ? (currentGameDay - stage2Anchor)
                                           : 0.0f;
            if (stage2Anchor > 0.0f && daysInStage2 < minDays) {
                continue;
            }

            // Collect valid training classes (Beastblood-gated; bypasses player faction & gold checks).
            std::vector<std::int32_t> eligibleIndices;
            eligibleIndices.reserve(static_cast<std::size_t>(catalog.GetClassCount()));
            std::vector<std::int32_t> topAffinityIndices;
            std::vector<std::int32_t> parentAffiliatedIndices;
            int bestScore = -1;

            auto getParentSkill = [&](ActorId pid) -> std::optional<Foundation::SkillType> {
                if (!snap.actors || pid.IsNull()) {
                    return std::nullopt;
                }
                if (const auto* prof = snap.actors->Find(pid.AsRefId())) {
                    return prof->skillType;
                }
                return std::nullopt;
            };
            const auto skillA = getParentSkill(parentA);
            const auto skillB = getParentSkill(parentB);

            for (const auto& spec : catalog.AllClasses()) {
                if (spec.requiresBeastblood && !rec.hasBeastblood) {
                    continue;
                }
                eligibleIndices.push_back(spec.index);

                int score = 1;
                if (rec.hasBeastblood && spec.requiresBeastblood) {
                    score += 6;
                }
                if (skillA.has_value() && spec.mappedSkillType == *skillA) {
                    score += 4;
                }
                if (skillB.has_value() && spec.mappedSkillType == *skillB) {
                    score += 4;
                }
                const int guildBonus =
                    evaluateParentGuildBonus(parentA, spec) + evaluateParentGuildBonus(parentB, spec);
                if (guildBonus > 0) {
                    score += guildBonus;
                    parentAffiliatedIndices.push_back(spec.index);
                }

                if (score > bestScore) {
                    bestScore = score;
                    topAffinityIndices.clear();
                    topAffinityIndices.push_back(spec.index);
                } else if (score == bestScore) {
                    topAffinityIndices.push_back(spec.index);
                }
            }

            if (eligibleIndices.empty()) {
                continue;
            }
            if (topAffinityIndices.empty()) {
                topAffinityIndices.push_back(eligibleIndices.front());
            }

            FamilyTrainingCandidate cand{};
            cand.childId = cid;
            cand.childName = rec.name;
            cand.parentAId = parentA;
            cand.parentBId = parentB;
            cand.hasBeastblood = rec.hasBeastblood;
            cand.isPreExistingPlacedChild = isPreExistingPlacedBioChild;
            cand.daysInStage2 = daysInStage2;
            cand.eligibleClassIndices = std::move(eligibleIndices);
            cand.topAffinityClassIndices = std::move(topAffinityIndices);
            cand.parentAffiliatedClassIndices = std::move(parentAffiliatedIndices);
            out.push_back(std::move(cand));
        }

        std::sort(out.begin(), out.end(), [](const FamilyTrainingCandidate& lhs, const FamilyTrainingCandidate& rhs) {
            if (lhs.daysInStage2 != rhs.daysInStage2) {
                return lhs.daysInStage2 > rhs.daysInStage2;
            }
            return lhs.childId < rhs.childId;
        });

        return out;
    }

    std::vector<FamilyBirthCandidate> SampleBirthShortlistWeighted(
        const std::vector<FamilyBirthCandidate>& birthCandidates,
        std::size_t maxCount,
        Foundation::IRng& rng) {
        if (maxCount == 0) {
            return {};
        }
        if (birthCandidates.size() <= maxCount) {
            return birthCandidates;
        }

        std::vector<FamilyBirthCandidate> pool = birthCandidates;
        std::vector<FamilyBirthCandidate> sampled;
        sampled.reserve(maxCount);

        while (sampled.size() < maxCount && !pool.empty()) {
            int totalWeight = 0;
            for (const auto& cand : pool) {
                totalWeight += std::max(1, cand.weight);
            }
            int pick = rng.NextInt(1, std::max(1, totalWeight));
            std::size_t chosenIdx = 0;
            for (std::size_t i = 0; i < pool.size(); ++i) {
                pick -= std::max(1, pool[i].weight);
                if (pick <= 0) {
                    chosenIdx = i;
                    break;
                }
            }
            sampled.push_back(std::move(pool[chosenIdx]));
            pool.erase(pool.begin() + static_cast<std::ptrdiff_t>(chosenIdx));
        }

        return sampled;
    }

    AutonomousFamilyRollPlan RollAutonomousFamilyEvents(
        const std::vector<FamilyBirthCandidate>& birthCandidates,
        const std::vector<FamilyTrainingCandidate>& trainingCandidates,
        Foundation::IRng& rng,
        bool forcePickWhenAvailable) {
        AutonomousFamilyRollPlan plan{};

        if (!birthCandidates.empty() &&
            (forcePickWhenAvailable || rng.NextInt(1, 100) <= kDiceRollBirthChancePct)) {
            int totalWeight = 0;
            for (const auto& cand : birthCandidates) {
                totalWeight += std::max(1, cand.weight);
            }
            int pick = rng.NextInt(1, std::max(1, totalWeight));
            const FamilyBirthCandidate* chosen = &birthCandidates.front();
            for (const auto& cand : birthCandidates) {
                pick -= std::max(1, cand.weight);
                if (pick <= 0) {
                    chosen = &cand;
                    break;
                }
            }
            AutonomousBirthProposal prop{};
            prop.motherId = chosen->motherId;
            prop.fatherId = chosen->fatherId;
            prop.presumedFatherId = chosen->presumedFatherId;
            prop.isPlayerPartnerSideRelation = chosen->isPlayerPartnerSideRelation;
            prop.isPhysicalAffair = chosen->isPhysicalAffair;
            prop.isOpenLover = chosen->isOpenLover;
            prop.reason = forcePickWhenAvailable
                              ? "Eligible couple ready to start or grow their family."
                              : "Weighted world family lifecycle roll";
            plan.birth = std::move(prop);
        }

        if (!trainingCandidates.empty() &&
            (forcePickWhenAvailable || rng.NextInt(1, 100) <= kDiceRollTrainingChancePct)) {
            const std::size_t idx =
                static_cast<std::size_t>(rng.NextInt(0, static_cast<int>(trainingCandidates.size()) - 1));
            const auto& chosen = trainingCandidates[idx];
            if (!chosen.eligibleClassIndices.empty()) {
                // 70% parent/guild/Beastblood top-affinity pool, 30% random valid academy for variety
                const bool useAffinity =
                    !chosen.topAffinityClassIndices.empty() && rng.NextInt(1, 100) <= 70;
                const auto& classPool =
                    useAffinity ? chosen.topAffinityClassIndices : chosen.eligibleClassIndices;
                const std::size_t cPos = static_cast<std::size_t>(
                    rng.NextInt(0, static_cast<int>(classPool.size()) - 1));
                AutonomousTrainingProposal prop{};
                prop.childId = chosen.childId;
                prop.trainingClassIndex = classPool[cPos];
                prop.reason = forcePickWhenAvailable
                                  ? "Eligible child ready to begin guild training."
                                  : "Weighted world family training roll";
                plan.training = std::move(prop);
            }
        }

        return plan;
    }

}  // namespace MARAS::Domain::Agency
