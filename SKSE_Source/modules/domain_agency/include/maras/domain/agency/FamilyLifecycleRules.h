#pragma once

#include "maras/domain/lineage/TrainingCatalog.h"
#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/IRng.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldState.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace MARAS::Domain::Agency {

    using Foundation::ActorId;
    using Foundation::ActorSex;
    using Foundation::ChildId;
    using Foundation::ChildStage;
    using Foundation::RelationshipStatus;

    enum class ScheduledFamilyLifecycleGate : std::uint8_t {
        Run = 0,
        SkipDisabled = 1,
        SkipBeforeInitialScan = 2,
        SeedBaseline = 3,
        SkipCooldown = 4
    };

    struct FamilyBirthCandidate {
        ActorId motherId{};
        ActorId fatherId{};
        RelationshipStatus relationshipStatus{ RelationshipStatus::Candidate };
        bool isPlayerPartnerSideRelation{ false };
        bool isOpenLover{ false };
        bool isPhysicalAffair{ false };
        ActorId presumedFatherId{};
        std::int32_t coupleLivingChildren{ 0 };
        std::int32_t motherTotalLivingChildren{ 0 };
        float daysTogether{ 0.0f };
        int weight{ 1 };

        bool operator==(const FamilyBirthCandidate&) const = default;
    };

    struct FamilyTrainingCandidate {
        ChildId childId{};
        std::string childName{};
        ActorId parentAId{};
        ActorId parentBId{};
        bool hasBeastblood{ false };
        float daysInStage2{ 0.0f };
        std::vector<std::int32_t> eligibleClassIndices{};
        std::int32_t bestAffinityClassIndex{ -1 };

        bool operator==(const FamilyTrainingCandidate&) const = default;
    };

    struct AutonomousBirthProposal {
        ActorId motherId{};
        ActorId fatherId{};
        ActorId presumedFatherId{};
        bool isPlayerPartnerSideRelation{ false };
        bool isPhysicalAffair{ false };
        bool isOpenLover{ false };
        std::string reason{};
    };

    struct AutonomousTrainingProposal {
        ChildId childId{};
        std::int32_t trainingClassIndex{ -1 };
        std::string reason{};
    };

    struct AutonomousFamilyRollPlan {
        std::optional<AutonomousBirthProposal> birth{};
        std::optional<AutonomousTrainingProposal> training{};
    };

    [[nodiscard]] ScheduledFamilyLifecycleGate EvaluateScheduledFamilyLifecycleGate(
        const State::WorldStateSnapshot& snap,
        float currentGameDay) noexcept;

    [[nodiscard]] std::int32_t CountLivingSharedChildren(
        const State::WorldStateSnapshot& snap,
        ActorId actorA,
        ActorId actorB) noexcept;

    [[nodiscard]] std::int32_t CountLivingMotherBioChildren(
        const State::WorldStateSnapshot& snap,
        ActorId motherId) noexcept;

    [[nodiscard]] bool MotherHasActiveUnbornOrInfant(
        const State::WorldStateSnapshot& snap,
        ActorId motherId) noexcept;

    [[nodiscard]] std::vector<FamilyBirthCandidate> FilterEligibleBirthCouples(
        const State::WorldStateSnapshot& snap,
        float currentGameDay,
        const State::IActorMetadataProvider& meta);

    [[nodiscard]] std::vector<FamilyTrainingCandidate> FilterEligibleTrainingChildren(
        const State::WorldStateSnapshot& snap,
        float currentGameDay,
        const Domain::Lineage::TrainingCatalog& catalog,
        const State::IActorMetadataProvider& meta);

    /**
     * Deterministic non-SkyrimNet (or No-LLM) world family lifecycle fallback.
     * Produces at most 1 birth proposal and at most 1 training proposal from the
     * pre-filtered candidate lists.
     */
    [[nodiscard]] AutonomousFamilyRollPlan RollAutonomousFamilyEvents(
        const std::vector<FamilyBirthCandidate>& birthCandidates,
        const std::vector<FamilyTrainingCandidate>& trainingCandidates,
        Foundation::IRng& rng);

}  // namespace MARAS::Domain::Agency
