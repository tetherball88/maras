#include "maras/domain/household/TemporaryActorPersistenceRules.h"

#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/StrongIds.h"

#include <algorithm>
#include <unordered_map>

namespace MARAS::Domain::Household {

    namespace {

        constexpr std::uint8_t kTierChildrenAndTraining = 0u;
        constexpr std::uint8_t kTierPlayerPartnersAndTenants = 1u;
        constexpr std::uint8_t kTierPlayerExPartners = 2u;
        constexpr std::uint8_t kTierDynamicChildFollowParents = 3u;

        [[nodiscard]] constexpr bool IsActiveRomanticStatus(Foundation::RelationshipStatus status) noexcept {
            switch (status) {
                case Foundation::RelationshipStatus::Married:
                case Foundation::RelationshipStatus::Engaged:
                case Foundation::RelationshipStatus::Dating:
                case Foundation::RelationshipStatus::Lover:
                    return true;
                default:
                    return false;
            }
        }

        [[nodiscard]] constexpr bool IsExRomanticStatus(Foundation::RelationshipStatus status) noexcept {
            switch (status) {
                case Foundation::RelationshipStatus::Divorced:
                case Foundation::RelationshipStatus::Jilted:
                case Foundation::RelationshipStatus::ExDating:
                case Foundation::RelationshipStatus::ExLover:
                    return true;
                default:
                    return false;
            }
        }

        [[nodiscard]] bool IsEligiblePhysicalRawId(
            const State::WorldStateSnapshot& snap,
            std::uint32_t rawId) noexcept {
            if (!Foundation::HasPhysicalActorRawId(rawId) ||
                rawId == Foundation::kPlayerRefRawId ||
                rawId == Foundation::kPlayerBaseRawId ||
                rawId == 0xFFFFFFFFu) {
                return false;
            }
            if (snap.deceased && snap.deceased->IsDeceased(Foundation::ActorId{ rawId })) {
                return false;
            }
            return true;
        }

        [[nodiscard]] bool IsMarriedToPlayer(
            const State::WorldStateSnapshot& snap,
            Foundation::ActorId actor) noexcept {
            if (actor.IsNull() || actor.IsPlayer() || !snap.relationships) {
                return false;
            }
            return snap.relationships->GetStatus(actor, Foundation::ActorId::Player()) ==
                   Foundation::RelationshipStatus::Married;
        }

        [[nodiscard]] bool IsPlayerHouseholdChild(
            const State::WorldStateSnapshot& snap,
            Foundation::ChildId childId,
            const State::ChildRecord& rec) noexcept {
            if (rec.guardians.HasGuardian(Foundation::ActorId::Player())) {
                return true;
            }
            if (IsMarriedToPlayer(snap, rec.guardians.slotA) ||
                IsMarriedToPlayer(snap, rec.guardians.slotB)) {
                return true;
            }
            if (snap.household && snap.household->AllTenants().contains(childId.raw())) {
                return true;
            }
            return false;
        }

        [[nodiscard]] bool IsDynamicNonPlayerFollowChild(
            const State::WorldStateSnapshot& snap,
            Foundation::ChildId childId,
            const State::ChildRecord& rec) noexcept {
            if (!childId.IsDynamicRuntimeActor() || !IsEligiblePhysicalRawId(snap, childId.raw())) {
                return false;
            }
            if (rec.stage != Foundation::ChildStage::Child && rec.stage != Foundation::ChildStage::Infant) {
                return false;
            }
            return !IsPlayerHouseholdChild(snap, childId, rec);
        }

        [[nodiscard]] bool IsFollowParentOfChild(
            const State::ChildRecord& rec,
            std::uint32_t rawId) noexcept {
            if (rec.guardians.slotA.raw() == rawId ||
                rec.guardians.slotB.raw() == rawId ||
                rec.bioMother.raw() == rawId) {
                return true;
            }
            return !rec.bioFather.IsUnknownFather() && rec.bioFather.raw() == rawId;
        }

        void AssignTier(
            const State::WorldStateSnapshot& snap,
            std::unordered_map<std::uint32_t, std::uint8_t>& tiersById,
            std::uint32_t rawId,
            std::uint8_t tier) {
            if (!IsEligiblePhysicalRawId(snap, rawId)) {
                return;
            }
            auto [it, inserted] = tiersById.emplace(rawId, tier);
            if (!inserted && tier < it->second) {
                it->second = tier;
            }
        }

        [[nodiscard]] std::unordered_map<std::uint32_t, std::uint8_t> BuildPriorityMap(
            const State::WorldStateSnapshot& snap) {
            std::unordered_map<std::uint32_t, std::uint8_t> tiersById;

            if (snap.lineage) {
                for (const auto& [childId, rec] : snap.lineage->AllChildren()) {
                    if (IsPlayerHouseholdChild(snap, childId, rec)) {
                        AssignTier(snap, tiersById, childId.raw(), kTierChildrenAndTraining);
                        if (!rec.trainingSourceChildId.IsNull() &&
                            rec.stage == Foundation::ChildStage::Training) {
                            AssignTier(snap, tiersById, rec.trainingSourceChildId.raw(), kTierChildrenAndTraining);
                        }
                    } else if (childId.IsDynamicRuntimeActor() &&
                               rec.stage == Foundation::ChildStage::Training) {
                        AssignTier(snap, tiersById, childId.raw(), kTierDynamicChildFollowParents);
                    } else if (IsDynamicNonPlayerFollowChild(snap, childId, rec)) {
                        AssignTier(snap, tiersById, rec.guardians.slotA.raw(), kTierDynamicChildFollowParents);
                        AssignTier(snap, tiersById, rec.guardians.slotB.raw(), kTierDynamicChildFollowParents);
                        AssignTier(snap, tiersById, rec.bioMother.raw(), kTierDynamicChildFollowParents);
                        if (!rec.bioFather.IsUnknownFather()) {
                            AssignTier(snap, tiersById, rec.bioFather.raw(), kTierDynamicChildFollowParents);
                        }
                    }
                }
            }

            if (snap.household) {
                for (const auto& [tenantId, assignment] : snap.household->AllTenants()) {
                    (void)assignment;
                    AssignTier(snap, tiersById, tenantId, kTierPlayerPartnersAndTenants);
                }
            }

            if (snap.relationships) {
                const Foundation::ActorId player = Foundation::ActorId::Player();
                for (const auto& pairKey : snap.relationships->GetAdjacentPairs(player)) {
                    const auto* edge = snap.relationships->FindEdge(pairKey);
                    if (!edge) {
                        continue;
                    }
                    const Foundation::ActorId other =
                        pairKey.first.IsPlayer() ? pairKey.second : pairKey.first;
                    if (IsActiveRomanticStatus(edge->status)) {
                        AssignTier(snap, tiersById, other.raw(), kTierPlayerPartnersAndTenants);
                    } else if (IsExRomanticStatus(edge->status)) {
                        AssignTier(snap, tiersById, other.raw(), kTierPlayerExPartners);
                    }
                }
            }

            return tiersById;
        }

    }  // namespace

    std::vector<std::uint32_t> CollectTrackedPhysicalActorIds(const State::WorldStateSnapshot& snap) {
        const auto tiersById = BuildPriorityMap(snap);

        struct RankedId {
            std::uint8_t tier;
            std::uint32_t id;
        };
        std::vector<RankedId> ranked;
        ranked.reserve(tiersById.size());
        for (const auto& [id, tier] : tiersById) {
            ranked.push_back(RankedId{ tier, id });
        }
        std::sort(ranked.begin(), ranked.end(), [](const RankedId& a, const RankedId& b) noexcept {
            if (a.tier != b.tier) {
                return a.tier < b.tier;
            }
            return a.id < b.id;
        });

        std::vector<std::uint32_t> result;
        result.reserve(ranked.size());
        for (const auto& entry : ranked) {
            result.push_back(entry.id);
        }
        return result;
    }

    bool IsTrackedPhysicalActorInSnapshot(
        const State::WorldStateSnapshot& snap,
        std::uint32_t rawId) noexcept {
        if (!IsEligiblePhysicalRawId(snap, rawId)) {
            return false;
        }
        if (snap.household && snap.household->AllTenants().contains(rawId)) {
            return true;
        }
        if (snap.lineage) {
            if (const auto* rec = snap.lineage->FindChild(Foundation::ChildId{ rawId });
                rec && (IsPlayerHouseholdChild(snap, Foundation::ChildId{ rawId }, *rec) ||
                        (Foundation::ChildId{ rawId }.IsDynamicRuntimeActor() &&
                         rec->stage == Foundation::ChildStage::Training))) {
                return true;
            }
            for (const auto& [cid, rec] : snap.lineage->AllChildren()) {
                if (rec.trainingSourceChildId.raw() == rawId &&
                    rec.stage == Foundation::ChildStage::Training &&
                    IsPlayerHouseholdChild(snap, cid, rec)) {
                    return true;
                }
                if (IsDynamicNonPlayerFollowChild(snap, cid, rec) && IsFollowParentOfChild(rec, rawId)) {
                    return true;
                }
            }
        }
        if (snap.relationships) {
            const auto status =
                snap.relationships->GetStatus(Foundation::ActorId{ rawId }, Foundation::ActorId::Player());
            if (IsActiveRomanticStatus(status) || IsExRomanticStatus(status)) {
                return true;
            }
        }
        return false;
    }

    std::size_t ClampPersistedActorList(
        std::vector<std::uint32_t>& prioritizedIds,
        std::size_t maxCount) noexcept {
        if (prioritizedIds.size() <= maxCount) {
            return 0u;
        }
        const std::size_t truncated = prioritizedIds.size() - maxCount;
        prioritizedIds.resize(maxCount);
        return truncated;
    }

    std::vector<std::uint32_t> CollectDependentDynamicFollowChildren(
        const State::WorldStateSnapshot& snap,
        std::span<const std::uint32_t> newlyPersistedParentIds) {
        std::vector<std::uint32_t> out;
        if (!snap.lineage || newlyPersistedParentIds.empty()) {
            return out;
        }

        for (const auto& [cid, rec] : snap.lineage->AllChildren()) {
            if (!cid.IsDynamicRuntimeActor() || !IsEligiblePhysicalRawId(snap, cid.raw())) {
                continue;
            }
            if (rec.stage != Foundation::ChildStage::Child && rec.stage != Foundation::ChildStage::Infant) {
                continue;
            }
            if (snap.household && snap.household->AllTenants().contains(cid.raw())) {
                continue;
            }
            for (const std::uint32_t parentId : newlyPersistedParentIds) {
                if (parentId != 0u && IsFollowParentOfChild(rec, parentId)) {
                    out.push_back(cid.raw());
                    break;
                }
            }
        }

        std::sort(out.begin(), out.end());
        return out;
    }

}  // namespace MARAS::Domain::Household
