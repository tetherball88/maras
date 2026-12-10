#pragma once

#include "maras/foundation/IRng.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldState.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace MARAS::Domain::Household {

    using Foundation::ActorId;
    using Foundation::ChildId;
    using Foundation::FormRawId;
    using Foundation::HouseId;

    // Minimum in-game days between normal Welcome Home forcegreets per house (matches vanilla Hearthfire's 1-day delay).
    // Newly adopted child welcomes (events 1-2) and first chest intro (event 3) bypass this cooldown.
    inline constexpr float kWelcomeHomeCooldownDays = 1.0f;

    struct IdeHearthfireChildMeta {
        ChildId childId{};
        bool hasVanillaChildVoice{ false };  // MaleChild (0x013AE8) or FemaleChild (0x013AE9)
        bool isPensive{ false };             // aaHFPensive (0x000805:IDE Hearthfire.esp)
        bool isCurious{ false };             // aaHFCurious (0x000806:IDE Hearthfire.esp)
    };

    struct IdeHearthfireInput {
        bool enabled{ false };
        std::int32_t questioningOverused{ 0 };  // aaHFQuestioningOverused (0x000B3F)
        std::vector<IdeHearthfireChildMeta> childMeta{};
    };

    struct ForcegreetSelectionInput {
        HouseId houseId{};
        bool hasAnimalCompanion{ false };
        float currentGameDays{ 0.0f };
        std::int32_t critterChance{ 10 };
        std::int32_t nameCallingChance{ 10 };
        IdeHearthfireInput ideHearthfire{};
        // Physical house children with vanilla MaleChild (0x013AE8) or FemaleChild (0x013AE9) voice types.
        // Preferred when choosing ForceGreet speakers so voiced children speak first, while seamlessly
        // falling back to unique/custom-voiced children when no vanilla-voiced candidate is eligible.
        std::vector<ChildId> vanillaVoicedChildren{};
    };

    struct ForcegreetSelectionPlan {
        std::int32_t eventNumber{ 0 };
        ChildId eventChild{};
        ChildId sceneChild1{};
        ChildId sceneChild2{};
        bool markChestIntroduced{ false };
        bool clearNewlyAdoptedForHouse{ false };
        bool clearNameCallingUsedLast{ false };
        std::optional<std::int32_t> nextIdeQuestioningOverused{};
    };

    struct PetSuitabilityDecision {
        bool isDog{ false };
        std::int32_t suitabilityRank{ 1 };  // 3 = All Children, 1 = None
    };

    struct ChildGiftTier {
        std::int32_t tierIndex{ 0 };      // 0=0000, 1=0025, 2=0050, 3=0100, 4=0250, 5=0500, 6=1000
        std::int32_t baseDeduction{ 1 };  // 1, 25, 50, 100, 250, 500, 1000
    };

    struct RegularGiftPlan {
        std::int32_t tierIndex{ 0 };
        std::int32_t count{ 1 };
        std::int32_t goldDeduction{ 0 };
    };

    struct ChestRefillPlan {
        std::vector<std::int32_t> junkItemCounts{};
        std::int32_t tier0025RollCount{ 0 };
        bool hasBonusGift{ false };
        ChildId richestChild{};
        std::int32_t bonusGiftTierIndex{ 0 };
        std::int32_t bonusGoldDeduction{ 0 };
    };

    /**
     * Returns true when a child is eligible for the one-time newly-adopted welcome greeting
     * (Events 1 & 2, where the child thanks the player for adopting them and giving them a home).
     * Excludes children born to the player (bioMother/bioFather == Player) or presumed born to
     * the player (presumedFather == Player, e.g. paternity secret).
     */
    [[nodiscard]] bool IsChildEligibleForAdoptionIntroGreeting(
        const State::ChildRecord* record) noexcept;

    /**
     * Plans the welcome-home child forcegreet event (Events 1-7, 10-13, plus optional IDE Hearthfire 14-17)
     * deterministically.
     * Priority: newly adopted (1/2) -> chest intro (3) -> pet (4) -> critter (5) ->
     * name-calling (6/7) -> balanced weighted vanilla (10-13) / IDE Hearthfire (14-17).
     */
    [[nodiscard]] ForcegreetSelectionPlan PlanReadyForcegreetEvent(
        const State::WorldStateSnapshot& snap,
        const ForcegreetSelectionInput& input,
        Foundation::IRng& rng);

    /**
     * Selects the best living married player spouse to fill IDE Hearthfire's aaHFChildren Spouse alias
     * for the given player house: prefers the highest-ranked living married spouse housed in houseId,
     * falling back to the player's highest-ranked living married spouse overall.
     */
    [[nodiscard]] ActorId SelectIdeHearthfireHouseSpouse(
        const State::WorldStateSnapshot& snap,
        HouseId houseId);

    /**
     * Counts living physical Stage 2 (Child) children belonging to player households.
     * Used to drive IDE Hearthfire runtime-patched `::numChildrenAdopted_var` dialogue conditions.
     */
    [[nodiscard]] std::int32_t CountLivingPlayerHouseholdChildren(
        const State::WorldStateSnapshot& snap) noexcept;

    struct IdeChildPromptRewriteResult {
        std::string text{};
        bool changed{ false };
        std::uint32_t matchedChildSlot{ 0 };  // 1-based slot (1..20) if a ChildN tag was matched
    };

    /**
     * Rewrites Hearthfire alias substitution tags `<Alias.ShortName=ChildN>` / `<Alias=ChildN>`
     * (1 <= N <= 20) to M.A.R.A.S's `TTM_ChildrenSandbox` alias names (`Child001`..`Child020`),
     * case-insensitively and without altering unrelated text.
     */
    [[nodiscard]] IdeChildPromptRewriteResult RewriteIdeChildPromptAliasTags(std::string_view prompt);

    /**
     * Substitutes any `<Alias.ShortName=ChildN>` / `<Alias=ChildN>` token in an IDE Hearthfire
     * prompt template directly with a child's live display name (e.g., `"How's <Alias.ShortName=Child1> doing?"`
     * -> `"How's Lucia doing?"`), preserving localized surrounding copy and working for aliases filled
     * via ForceRefTo after quest start or custom-named / Fertility-born children.
     */
    [[nodiscard]] std::string RenderIdeChildPromptWithName(
        std::string_view originalPrompt,
        std::string_view childDisplayName);

    /**
     * Selects up to `branchSlotCount` distinct 1-based child alias slots from `occupiedSlots`
     * using round-robin rotation (`rotationCursor`) so households with 3-20 children cycle fairly
     * across all living children without duplicating prompts when `occupiedSlots.size() < branchSlotCount`.
     * Unassigned trailing entries are 0.
     */
    [[nodiscard]] std::vector<std::uint32_t> SelectRotatedChildSlots(
        std::span<const std::uint32_t> occupiedSlots,
        std::size_t branchSlotCount,
        std::size_t rotationCursor);

    /**
     * Deterministically maps a child's FormID into `[0, factionCount)` for assigning an IDE
     * Hearthfire personality faction (`aaHFBossy`/`aaHFRowdy`/`aaHFCharming`/`aaHFPensive`/`aaHFCurious`)
     * to children who do not already belong to any IDE-owned faction.
     */
    [[nodiscard]] std::size_t SelectDeterministicIdePersonalityIndex(
        std::uint32_t rawChildFormId,
        std::size_t factionCount) noexcept;

    /**
     * Returns true for Skyrim's 5 major walled-city Location FormIDs (0x018A56..0x018A5A:
     * Whiterun, Markarth, Riften, Solitude, Windhelm) checked by IDE Hearthfire spouse-child banter quests.
     */
    [[nodiscard]] bool IsVanillaFiveCityLocationId(std::uint32_t rawFormId) noexcept;

    struct IdeHearthfireHealthProbe {
        bool hasChildrenQuest{ false };
        bool hasStarterScene{ false };
        bool hasPensiveFaction{ false };
        bool hasCuriousFaction{ false };
        bool hasQuestioningOverusedGlobal{ false };
        bool hasAdoptCritterQuest{ false };
        bool hasSpouseAlias{ false };
        bool hasEventChild1Alias{ false };
        bool hasEventChild2Alias{ false };
        std::vector<std::string> skippedBranchDetails{};
    };

    /**
     * Evaluates an IDE Hearthfire runtime health probe and returns human-readable diagnostic
     * warning strings ONLY for genuinely broken/missing integration points (never false-alarming
     * when a future IDE update already fixed upstream conditions or moved branches on its own).
     */
    [[nodiscard]] std::vector<std::string> EvaluateIdeHearthfireHealth(
        const IdeHearthfireHealthProbe& probe);

    /**
     * Plans a fallback generic forcegreet event (10-13) with weighted child selection,
     * preferring vanilla-voiced children when present in the house.
     */
    [[nodiscard]] ForcegreetSelectionPlan PlanGenericForcegreetFallback(
        const State::WorldStateSnapshot& snap,
        HouseId houseId,
        float currentGameDays,
        Foundation::IRng& rng,
        std::span<const ChildId> vanillaVoicedChildren = {});

    /**
     * Evaluates whether a companion animal race is a dog (AV Variable06 = 1) and whether any
     * child can adopt it (rank 3) or not (rank 1).
     */
    [[nodiscard]] PetSuitabilityDecision EvaluatePetRaceSuitability(
        FormRawId petRaceId,
        std::span<const FormRawId> dogRaceIds,
        std::span<const FormRawId> allowedRaceIds) noexcept;

    /**
     * Computes PoorCounter delta for given allowance gold amount (<=0 -> +1, >500 -> -5, etc.).
     */
    [[nodiscard]] std::int32_t CalculateAllowancePoorDelta(std::int32_t allowanceAmount) noexcept;

    /**
     * Applies a signed PoorCounter delta, clamping at 0.
     */
    [[nodiscard]] std::int32_t ApplyPoorCounterDelta(
        std::int32_t currentCounter,
        std::int32_t delta) noexcept;

    /**
     * Maps a child's current gold count to gift list tier index (0..6) and base deduction.
     */
    [[nodiscard]] ChildGiftTier SelectChildGiftTier(std::int32_t childGold) noexcept;

    /**
     * Rolls a regular child gift (tier index, luck count 1 or 2, clamped gold deduction).
     */
    [[nodiscard]] RegularGiftPlan PlanChildRegularGift(
        std::int32_t childGold,
        Foundation::IRng& rng) noexcept;

    /**
     * Plans child chest refill quantities and optional richest-child bonus item (> 25 gold).
     */
    [[nodiscard]] ChestRefillPlan PlanChildChestRefill(
        std::span<const std::pair<ChildId, std::int32_t>> childGolds,
        Foundation::IRng& rng);

}  // namespace MARAS::Domain::Household
