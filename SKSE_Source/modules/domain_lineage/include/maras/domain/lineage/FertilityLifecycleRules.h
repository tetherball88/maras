#pragma once

#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldState.h"
#include "maras/state/WorldTables.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace MARAS::Domain::Lineage {

    using Foundation::ActorId;
    using Foundation::ChildId;
    using Foundation::ChildStage;

    enum class FertilityProvider : std::uint8_t {
        Unknown = 0,
        Fmr = 1,
        BeeingFemale = 2
    };

    enum class BfCycleStateAction : std::uint8_t {
        None = 0,
        VisibleTrimesterReveal = 1,
        RecoveryDelivery = 2,
        ClearStaleUnborn = 3
    };

    enum class FmrUnbornReconciliationAction : std::uint8_t {
        None = 0,
        VisiblePregnancyReveal = 1,
        PromoteToInfant = 2,
        ClearStaleUnborn = 3
    };

    enum class BlockedFertilityMcmAction : std::uint8_t {
        SpawnYoungChild = 0,
        SendToTraining = 1,
        SendToOrphanage = 2,
        SpawnAdultChild = 3,
        DismissAdultChild = 4,
        GrowOrHatchChild = 5
    };

    struct BlockedFertilityMcmClick {
        FertilityProvider provider{ FertilityProvider::Unknown };
        BlockedFertilityMcmAction action{ BlockedFertilityMcmAction::SpawnYoungChild };

        bool operator==(const BlockedFertilityMcmClick&) const = default;
    };

    struct FertilityChildNamingPromptInfo {
        bool isChildNamingPrompt{ false };
        bool isFemale{ false };

        bool operator==(const FertilityChildNamingPromptInfo&) const = default;
    };

    struct FertilityAffectionTarget {
        ActorId targetActor{};
        bool isPlayerPregnant{ false };

        bool operator==(const FertilityAffectionTarget&) const = default;
    };

    struct BeginLaborBatchOutcome {
        bool startedNewBatch{ false };
        std::int32_t totalCount{ 0 };

        bool operator==(const BeginLaborBatchOutcome&) const = default;
    };

    struct RecordDeliveredChildOutcome {
        bool batchCompleted{ false };
        std::vector<ChildId> completedChildIds{};
        std::int32_t bornSoFar{ 0 };
        std::int32_t laborTotal{ 0 };

        bool operator==(const RecordDeliveredChildOutcome&) const = default;
    };

    struct SpawnedChildLineagePlan {
        bool isPlayerChild{ false };
        ActorId bioMother{};
        ActorId bioFather{};
        ActorId presumedFather{};
        ActorId coSpouse{};
        ActorId npcGuardianA{};
        ActorId npcGuardianB{};
        ActorId tenantHouseLookupActor{};

        bool operator==(const SpawnedChildLineagePlan&) const = default;
    };

    struct AdultGraduationPlan {
        ChildId previousId{};
        ChildStage previousStage{ ChildStage::_Count };
        bool alreadyAdultSameActor{ false };
        ActorId bioMother{};
        ActorId bioFather{};

        bool operator==(const AdultGraduationPlan&) const = default;
    };

    enum class FmrGrowUpTargetAction : std::uint8_t {
        None = 0,
        PromoteExistingNewborn = 1,
        PromoteExistingUnborn = 2,
        CreateFallbackChild = 3
    };

    struct FmrGrowUpTargetPlan {
        FmrGrowUpTargetAction action{ FmrGrowUpTargetAction::None };
        ChildId existingChildId{};
        ActorId presumedFather{};
        ActorId bioFather{};

        bool operator==(const FmrGrowUpTargetPlan&) const = default;
    };

    [[nodiscard]] FertilityProvider ParseFertilityProvider(std::string_view raw) noexcept;

    [[nodiscard]] constexpr bool IsFmrVisiblePregnancyRank(std::int32_t factionRank) noexcept {
        return (factionRank >= 34 && factionRank <= 100) || factionRank == 120;
    }

    [[nodiscard]] BfCycleStateAction ClassifyBfCycleState(std::int32_t currentState) noexcept;

    [[nodiscard]] BfCycleStateAction ClassifyBfUnbornReconciliation(
        std::int32_t currentState,
        std::int32_t bfNumChilds,
        float lastBornGameDay,
        float earliestConceptionGameDay,
        float currentGameDay,
        bool hasActiveDeliveryBatch,
        bool bfBirthCountIncreased = false) noexcept;

    [[nodiscard]] FmrUnbornReconciliationAction ClassifyFmrUnbornReconciliation(
        bool isTrackedInFmr,
        float fmrLastConception,
        float fmrBabyAdded,
        float fmrLastBirth,
        std::int32_t fmrImmersiveRank,
        float earliestConceptionGameDay,
        float currentGameDay) noexcept;

    [[nodiscard]] std::vector<ActorId> CollectExternalFertilityUnbornMothers(
        const State::LineageTable& lineage);

    [[nodiscard]] bool HasExternalFertilityUnbornForMother(
        const State::LineageTable& lineage,
        ActorId motherId) noexcept;

    [[nodiscard]] float GetEarliestExternalUnbornConceptionDay(
        const State::LineageTable& lineage,
        ActorId motherId) noexcept;

    [[nodiscard]] std::vector<ActorId> CollectExternalFertilityNewbornMothers(
        const State::LineageTable& lineage);

    [[nodiscard]] ChildId FindFmrWandererInfantForSpawn(
        const State::WorldStateSnapshot& snap,
        std::span<const ActorId> stillCarryingMothers) noexcept;

    [[nodiscard]] std::optional<BlockedFertilityMcmClick> ClassifyBlockedFertilityMcmClick(
        std::string_view configScriptName,
        std::string_view optionStateName) noexcept;

    [[nodiscard]] FertilityChildNamingPromptInfo ClassifyFertilityChildNamingPrompt(
        std::string_view promptText) noexcept;

    enum class DashboardInfantGrowthMode : std::uint8_t {
        None = 0,
        PromotePhysicalInPlace = 1,
        PromoteSyntheticAndSpawn = 2
    };

    struct DashboardInfantGrowthPlan {
        DashboardInfantGrowthMode mode{ DashboardInfantGrowthMode::None };
        bool needsGenderRoll{ false };
        bool needsNameFallback{ false };
        bool removeCarriedBfBabyItem{ false };
        bool removeCarriedFmrBabyItem{ false };
        ActorId bioMother{};
        ActorId bioFather{};
        std::uint8_t existingGender{ 2 };

        bool operator==(const DashboardInfantGrowthPlan&) const = default;
    };

    constexpr float kPhysicalInfantFullScaleThreshold = 0.99f;

    [[nodiscard]] constexpr float RefScaleRawToFloat(std::uint16_t rawRefScale) noexcept {
        return rawRefScale == 0 ? 1.0f : static_cast<float>(rawRefScale) / 100.0f;
    }

    [[nodiscard]] bool IsPhysicalInfantScaledDown(
        float actorRefScale,
        bool isStillGrowingFlag) noexcept;

    [[nodiscard]] bool ShouldPromotePhysicalInfantToChild(float actorRefScale) noexcept;

    [[nodiscard]] bool ShouldBlockHouseholdSandboxQuestPackage(
        ChildStage stage,
        bool isHousedPlayerChild,
        std::string_view questEditorId) noexcept;

    [[nodiscard]] bool ShouldPromptBeeingFemaleChildNaming(
        const State::WorldStateSnapshot& snap,
        ActorId motherId,
        ActorId bioFatherId,
        ActorId presumedFatherId,
        bool isSecretForBioFather = false) noexcept;

    [[nodiscard]] bool ShouldPromptBeeingFemaleChildNamingForRecord(
        const State::WorldStateSnapshot& snap,
        ChildId childId,
        ActorId motherHint = {},
        ActorId bioFatherHint = {}) noexcept;

    [[nodiscard]] std::vector<std::string> CollectExistingChildNamesForNaming(
        const State::LineageTable& lineage,
        ChildId excludeChildId);

    [[nodiscard]] ChildId ResolveNamingTargetChildId(
        const State::LineageTable& lineage,
        ChildId initialChildId,
        ActorId motherId,
        std::string_view initialName);

    [[nodiscard]] std::vector<ChildId> CollectPhysicalInfantIds(
        const State::LineageTable& lineage);

    [[nodiscard]] constexpr bool CanGrowInfantFromDashboard(
        ChildStage stage,
        bool hasPhysicalActor,
        bool hasSupportedFertilityMod) noexcept {
        return stage == ChildStage::Infant && (hasPhysicalActor || hasSupportedFertilityMod);
    }

    [[nodiscard]] DashboardInfantGrowthPlan PlanDashboardInfantGrowth(
        const State::LineageTable& lineage,
        ChildId childId,
        bool hasBeeingFemale,
        bool hasFmr = false) noexcept;

    [[nodiscard]] std::string ResolveSubmittedChildName(
        std::string_view buttonId,
        std::string_view typedName,
        std::string_view suggestedName,
        std::span<const std::string> existingNames,
        std::string_view randomFallback) noexcept;

    [[nodiscard]] ChildId FindSyntheticChildByName(
        const State::LineageTable& lineage,
        ActorId motherId,
        std::string_view name,
        std::optional<ChildStage> requiredStage = std::nullopt);

    [[nodiscard]] ChildId FindSyntheticInfantForSpawn(
        const State::LineageTable& lineage,
        ActorId motherId,
        std::string_view name,
        ActorId bioFatherId = {});

    [[nodiscard]] bool HasDuplicateFmrNewbornInfant(
        const State::LineageTable& lineage,
        ActorId motherId);

    [[nodiscard]] bool CanRegisterFertilityConception(
        const State::WorldStateSnapshot& snap,
        ActorId motherId,
        FertilityProvider provider);

    [[nodiscard]] FertilityAffectionTarget ResolveFertilityAffectionTarget(
        ActorId motherId,
        ActorId presumedFatherId,
        ActorId bioFatherId) noexcept;

    [[nodiscard]] ActorId ResolveFertilityEventPartner(
        ActorId presumedFatherId,
        ActorId bioFatherId) noexcept;

    BeginLaborBatchOutcome ApplyBeginLaborBatch(
        State::LineageTable& lineage,
        ActorId motherId,
        std::int32_t reportedChildCount,
        float currentGameDay);

    [[nodiscard]] ChildId ResolveBabyNtrCorrectionTarget(
        const State::LineageTable& lineage,
        ActorId motherId,
        ActorId bioFatherId);

    bool ApplyAppendBornToDeliveryBatch(
        State::LineageTable& lineage,
        ActorId motherId,
        ChildId childId);

    RecordDeliveredChildOutcome ApplyRecordDeliveredChild(
        State::LineageTable& lineage,
        ActorId motherId,
        ChildId childId,
        bool fromUnborn);

    std::optional<State::ActiveDeliveryBatch> ApplyPopDeliveryBatch(
        State::LineageTable& lineage,
        ActorId motherId);

    [[nodiscard]] SpawnedChildLineagePlan PlanSpawnedChildLineage(
        const State::WorldStateSnapshot& snap,
        ChildId syntheticOrExistingId,
        ActorId bioMotherHint,
        ActorId bioFatherHint,
        ChildStage stage = ChildStage::Child) noexcept;

    [[nodiscard]] AdultGraduationPlan ResolveAdultGraduationSource(
        const State::LineageTable& lineage,
        ActorId adultActorId,
        ActorId oldChildActorId,
        ActorId motherHintId,
        ActorId fatherHintId,
        std::string_view childName,
        bool allowFallbackToAdultId);

    [[nodiscard]] FmrGrowUpTargetPlan PlanFmrChildGrowUpTarget(
        const State::WorldStateSnapshot& snap,
        ActorId motherId,
        std::string_view childName,
        bool isNpcNpc,
        ActorId fatherHint = {}) noexcept;

}  // namespace MARAS::Domain::Lineage
