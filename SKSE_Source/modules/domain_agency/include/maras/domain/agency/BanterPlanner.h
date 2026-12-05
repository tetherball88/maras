#pragma once

#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/IRng.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/SpatialActorSnapshot.h"
#include "maras/state/WorldState.h"
#include "maras/state/WorldTables.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace MARAS::Domain::Agency {

    using Foundation::ActorId;
    using Foundation::RelationshipStatus;

    enum class BanterSceneKind : std::int32_t {
        None = 0,
        Lover = 1,
        Dating = 2,
        Engaged = 3,
        Married = 4,
        OpenRelationship = 5,
        CheatingSecret = 6,
        CheatingDiscovered = 7,
        CheatingCaught = 8,
    };

    struct CheatingSceneEnvironment {
        bool hasSexFramework{ false };
        bool isInterior{ false };
        bool hasBedsNearby{ false };
        bool allowCaught{ true };
    };

    struct BanterSceneSetupInput {
        ActorId npc1{};
        ActorId npc2{};
        std::string_view forcedScenario{};
        CheatingSceneEnvironment cheatingEnv{};
    };

    struct BanterSceneSetupPlan {
        bool valid{ false };
        BanterSceneKind sceneKind{ BanterSceneKind::None };
        std::int32_t sceneIdx{ -1 };
        ActorId npc1{};
        ActorId npc2{};
        ActorId npc1MainPartner{};
        ActorId npc2MainPartner{};
        bool isForced{ false };
        bool isCheating{ false };
        bool shouldSetupSexScene{ false };
        bool shouldExposeNpc1Affair{ false };
        bool needsPartnerMove{ false };
    };

    struct BanterCandidate {
        ActorId actorA{};
        ActorId actorB{};
        int tier{ 1 };  // 1 = both loaded nearby, 2 = one nearby + absent living partner
        float lastPlayedDay{ -1.0f };
        bool isOpen{ false };
        bool isCheating{ false };
        bool isDiscovered{ false };
        bool isCaught{ false };
    };

    [[nodiscard]] bool IsBanterQualifyingStatus(RelationshipStatus status) noexcept;

    [[nodiscard]] bool IsLocationKeywordAllowedForScenes(
        const State::SettingsData& settings,
        std::string_view keywordEditorId) noexcept;

    [[nodiscard]] bool AreAllLocationKeywordsAllowedForScenes(
        const State::SettingsData& settings,
        std::span<const std::string_view> keywordEditorIds) noexcept;

    [[nodiscard]] bool IsCoupleOnBanterCooldown(
        const State::WorldStateSnapshot& world,
        ActorId actorA,
        ActorId actorB,
        float currentGameDay) noexcept;

    [[nodiscard]] std::vector<BanterCandidate> FindBanterCoupleCandidates(
        const State::WorldStateSnapshot& world,
        const State::SpatialActorSnapshot& spatial,
        float scanRadius,
        float currentGameDay);

    [[nodiscard]] std::optional<BanterCandidate> SelectPrioritizedCouple(
        const std::vector<BanterCandidate>& candidates,
        Foundation::IRng& rng);

    /**
     * Selects a cheating banter type (0=Secret, 1=Discovered, 2=Caught, or -1=None)
     * honoring MCM toggles, player-victim protection, and environment fallbacks.
     */
    [[nodiscard]] std::int32_t SelectCheatingSceneKindWithFallbacks(
        const State::WorldStateSnapshot& world,
        ActorId npc1,
        ActorId npc2,
        const CheatingSceneEnvironment& env,
        Foundation::IRng& rng);

    /**
     * Selects a scene variant index (0..3/4/5) for a cheating banter scene type.
     */
    [[nodiscard]] std::int32_t SelectCheatingSceneVariantIndex(
        const State::WorldStateSnapshot& world,
        ActorId npc1,
        ActorId npc2,
        std::int32_t cheatingType,
        std::int32_t initialSceneIdx,
        Foundation::IRng& rng);

    /**
     * Plans a banter scene setup (scene kind, variant index, swapped actor order,
     * primary partners, affair exposure, and partner relocation flags).
     */
    [[nodiscard]] BanterSceneSetupPlan PlanBanterSceneSetup(
        const State::WorldStateSnapshot& world,
        const BanterSceneSetupInput& input,
        Foundation::IRng& rng);

    inline constexpr float kBanterInterruptGraceSeconds = 2.0f;
    inline constexpr float kBanterInterruptDistance = 400.0f;
    inline constexpr float kBanterInterruptNoLosDistance = 180.0f;
    inline constexpr float kBanterInterruptSneakBumpDistance = 150.0f;

    struct PlayerPartnerBanterMatch {
        bool hasPlayerPartner{ false };
        ActorId playerPartner{};
        ActorId otherActor{};
    };

    struct BanterSceneInterruptInput {
        bool isActive{ false };
        bool hasPlayerPartner{ false };
        BanterSceneKind sceneKind{ BanterSceneKind::None };
        float elapsedSeconds{ 0.0f };
        bool sameCell{ false };
        float closestParticipantDistance{ 1e9f };
        bool hasLineOfSight{ false };
        bool playerSneaking{ false };
        bool playerInDialogue{ false };
        bool playerInCombat{ false };
    };

    enum class BanterSceneInterruptOutcome : std::uint8_t {
        KeepRunning = 0,
        InterruptAndReact = 1,
    };

    /// Resolves whether either participant in a MARAS vanilla banter scene is an active romantic
    /// partner of the Player (`Dating`, `Engaged`, `Married`, or `Lover`), preferring main-tier
    /// partners (and `npc1` when `preferNpc1` is true or tied).
    [[nodiscard]] PlayerPartnerBanterMatch ResolvePlayerPartnerInBanterScene(
        const State::WorldStateSnapshot& world,
        ActorId npc1,
        ActorId npc2,
        bool preferNpc1 = false) noexcept;

    /// Returns true strictly when `playerPartner` is cheating ON the Player with `otherActor`
    /// (directional: never returns true merely because `otherActor` is cheating on an NPC spouse).
    [[nodiscard]] bool IsPartnerCheatingOnPlayerWith(
        const State::WorldStateSnapshot& world,
        ActorId playerPartner,
        ActorId otherActor) noexcept;

    /// Pure proximity/stealth/LOS gate deciding whether the Player walking close to an active
    /// MARAS vanilla scene involving a Player partner should interrupt it and trigger a reaction.
    /// Excludes 3-person NPC confrontation scenes (`CheatingDiscovered`, `CheatingCaught`).
    [[nodiscard]] BanterSceneInterruptOutcome EvaluateBanterScenePlayerInterrupt(
        const BanterSceneInterruptInput& in) noexcept;

    /// Returns the `promptStrings.json` key for the SkyrimNet partner->player direct narration
    /// fired after interrupting a MARAS vanilla scene involving a Player partner.
    [[nodiscard]] std::string_view SelectBanterInterruptPromptKey(
        BanterSceneKind sceneKind,
        bool isCheatingOnPlayer,
        bool isOpenWithPlayer = false) noexcept;

}  // namespace MARAS::Domain::Agency
