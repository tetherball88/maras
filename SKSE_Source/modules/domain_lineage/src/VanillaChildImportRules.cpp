#include "maras/domain/lineage/VanillaChildImportRules.h"

namespace MARAS::Domain::Lineage {

    namespace {

        [[nodiscard]] int RomanticPartnerPriority(Foundation::RelationshipStatus status) noexcept {
            switch (status) {
                case Foundation::RelationshipStatus::Married:
                    return 4;
                case Foundation::RelationshipStatus::Engaged:
                    return 3;
                case Foundation::RelationshipStatus::Dating:
                    return 2;
                case Foundation::RelationshipStatus::Lover:
                    return 1;
                default:
                    return 0;
            }
        }

        [[nodiscard]] bool HasNonVanillaMainTierRelationship(
            const State::WorldStateSnapshot& snap,
            ActorId actor) noexcept {
            if (actor.IsNull() || !snap.relationships) {
                return false;
            }
            for (const auto& [partnerId, status] : snap.relationships->GetActivePartners(actor)) {
                if (!Foundation::IsMainTierStatus(status)) {
                    continue;
                }
                const auto* edge = snap.relationships->FindEdge(actor, partnerId);
                if (!edge || edge->originalStatus == Foundation::RelationshipStatus::Unknown) {
                    return true;
                }
            }
            return false;
        }

    }  // namespace

    ActorId InferSecondaryParentFromRelationships(
        const State::WorldStateSnapshot& snap,
        ActorId parentA) noexcept {
        if (parentA.IsNull() || !snap.relationships) {
            return {};
        }

        ActorId bestPartner{};
        int bestPriority = 0;

        for (const auto& key : snap.relationships->GetAdjacentPairs(parentA)) {
            const auto* edge = snap.relationships->FindEdge(key);
            if (!edge) {
                continue;
            }
            const int prio = RomanticPartnerPriority(edge->status);
            if (prio <= 0) {
                continue;
            }
            const ActorId other = key.Other(parentA);
            if (other.IsNull()) {
                continue;
            }
            if (prio > bestPriority || (prio == bestPriority && other.raw() < bestPartner.raw())) {
                bestPriority = prio;
                bestPartner = other;
            }
        }

        return bestPartner;
    }

    std::pair<ActorId, ActorId> AssignBioParentsBySex(
        ActorId parentA,
        ActorSex sexA,
        ActorId parentB,
        ActorSex sexB,
        bool isAdopted) noexcept {
        if (isAdopted) {
            return { {}, {} };
        }

        ActorId bioMother{};
        ActorId bioFather{};
        bool assignedA = false;
        bool assignedB = false;

        // Pass 1: assign parents with explicit sex first so an Unknown-sex parent in slot A
        // never steals bioMother/bioFather from a known-sex parent in slot B.
        auto assignByExplicitSex = [&](ActorId parent, ActorSex sex, bool& assigned) noexcept {
            if (parent.IsNull()) {
                assigned = true;
                return;
            }
            if (sex == ActorSex::Female && bioMother.IsNull()) {
                bioMother = parent;
                assigned = true;
            } else if (sex == ActorSex::Male && bioFather.IsNull()) {
                bioFather = parent;
                assigned = true;
            }
        };

        assignByExplicitSex(parentA, sexA, assignedA);
        assignByExplicitSex(parentB, sexB, assignedB);

        // Pass 2: place any remaining parent (same-sex couple or Unknown sex) into an open slot.
        auto assignFallback = [&](ActorId parent, bool assigned) noexcept {
            if (assigned || parent.IsNull()) {
                return;
            }
            if (bioMother.IsNull()) {
                bioMother = parent;
            } else if (bioFather.IsNull()) {
                bioFather = parent;
            }
        };

        assignFallback(parentA, assignedA);
        assignFallback(parentB, assignedB);
        return { bioMother, bioFather };
    }

    VanillaChildImportPlan PlanVanillaChildImport(
        const State::WorldStateSnapshot& snap,
        const VanillaChildImportCandidate& candidate,
        const State::IActorMetadataProvider& meta) noexcept {
        VanillaChildImportPlan plan{};
        plan.childRefId = candidate.childRefId;
        plan.isAdopted = candidate.isAdopted;

        if (candidate.childBaseId.IsNull() ||
            (candidate.parentABaseId.IsNull() && candidate.parentARefId.IsNull() &&
             candidate.parentBBaseId.IsNull() && candidate.parentBRefId.IsNull())) {
            return plan;
        }

        if (snap.lineage) {
            if (snap.lineage->IsRetiredPlacedChildSource(candidate.childBaseId.raw()) ||
                (!candidate.childRefId.IsNull() &&
                 snap.lineage->IsRetiredPlacedChildSource(candidate.childRefId.raw()))) {
                return plan;
            }
            if (!candidate.childRefId.IsNull()) {
                if (const auto* existing = snap.lineage->FindChild(Foundation::ChildId{ candidate.childRefId.raw() });
                    existing && (existing->stage == Foundation::ChildStage::Training ||
                                 existing->stage == Foundation::ChildStage::Adult)) {
                    return plan;
                }
            }
        }

        BaseId parentABase = candidate.parentABaseId;
        RefId parentARef = candidate.parentARefId;
        BaseId parentBBase = candidate.parentBBaseId;
        RefId parentBRef = candidate.parentBRefId;

        // 1. If only one parent was authored on BGSRelationship records, infer their active partner.
        if (parentBBase.IsNull() && parentBRef.IsNull()) {
            const ActorId lookupParentA =
                !parentARef.IsNull() ? ActorId{ parentARef.raw() } : ActorId{ parentABase.raw() };
            const ActorId inferred = InferSecondaryParentFromRelationships(snap, lookupParentA);
            if (!inferred.IsNull() &&
                (candidate.childRefId.IsNull() || inferred.raw() != candidate.childRefId.raw())) {
                parentBRef = inferred.AsRefId();
                parentBBase = meta.GetActorBaseId(inferred);
            }
        }

        // 2. Determine biological parents strictly by actor sex before any divorce custody filtering.
        const ActorId bioCandidateA =
            !parentARef.IsNull() ? ActorId{ parentARef.raw() } : ActorId{ parentABase.raw() };
        const ActorId bioCandidateB =
            !parentBRef.IsNull() ? ActorId{ parentBRef.raw() } : ActorId{ parentBBase.raw() };

        const ActorSex sexA = !bioCandidateA.IsNull() ? meta.GetSex(bioCandidateA) : ActorSex::Unknown;
        const ActorSex sexB = !bioCandidateB.IsNull() ? meta.GetSex(bioCandidateB) : ActorSex::Unknown;
        const auto [bioMother, bioFather] =
            AssignBioParentsBySex(bioCandidateA, sexA, bioCandidateB, sexB, candidate.isAdopted);
        plan.bioMother = bioMother;
        plan.bioFather = bioFather;

        // 3. If parents were divorced during scan (one committed to Player / non-vanilla partner),
        //    keep custodial guardianship solely with the committed parent; bio parents stay unchanged.
        if (!parentARef.IsNull() && !parentBRef.IsNull() && snap.relationships) {
            const ActorId actorA{ parentARef.raw() };
            const ActorId actorB{ parentBRef.raw() };
            if (snap.relationships->GetStatus(actorA, actorB) == Foundation::RelationshipStatus::Divorced) {
                const bool aCommitted = HasNonVanillaMainTierRelationship(snap, actorA);
                const bool bCommitted = HasNonVanillaMainTierRelationship(snap, actorB);
                if (aCommitted && !bCommitted) {
                    parentBRef = {};
                    parentBBase = {};
                } else if (bCommitted && !aCommitted) {
                    parentARef = parentBRef;
                    parentABase = parentBBase;
                    parentBRef = {};
                    parentBBase = {};
                }
            }
        }

        plan.guardianA = !parentARef.IsNull() ? ActorId{ parentARef.raw() } : ActorId{};
        plan.guardianB = !parentBRef.IsNull() ? ActorId{ parentBRef.raw() } : ActorId{};

        const bool awaitingParentA = (!parentABase.IsNull() && parentARef.IsNull());
        const bool awaitingParentB = (!parentBBase.IsNull() && parentBRef.IsNull());

        plan.shouldRegisterNow =
            (!candidate.childRefId.IsNull() && (!plan.guardianA.IsNull() || !plan.guardianB.IsNull()));
        plan.shouldDeferPending = (!plan.shouldRegisterNow || awaitingParentA || awaitingParentB);

        if (plan.shouldDeferPending) {
            plan.pendingEntry.childBaseId = candidate.childBaseId;
            plan.pendingEntry.childRefId = candidate.childRefId;
            plan.pendingEntry.parentABaseId = parentABase;
            plan.pendingEntry.parentARefId = parentARef;
            plan.pendingEntry.parentBBaseId = parentBBase;
            plan.pendingEntry.parentBRefId = parentBRef;
            plan.pendingEntry.isAdopted = candidate.isAdopted;
        }

        return plan;
    }

}  // namespace MARAS::Domain::Lineage
