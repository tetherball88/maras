#pragma once

#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldState.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace MARAS::Domain::Relationships {

    using Foundation::ActorId;

    enum class AwwwRefusalMode : std::uint8_t {
        None = 0,
        BlockedFamily = 1,
        Estranged = 2,
        Troubled = 3
    };

    struct AwwwRefusalPlan {
        AwwwRefusalMode mode{ AwwwRefusalMode::None };
        std::string_view refuseWhat{};
        std::string_view reasonLocKey{};

        bool operator==(const AwwwRefusalPlan&) const noexcept = default;
    };

    struct AwwwTouchStartedEvent {
        std::string touch{};
        std::string rel{};
        bool lover{ false };
        bool held{ false };
        bool sit{ false };
        int countThisScene{ 0 };

        bool operator==(const AwwwTouchStartedEvent&) const = default;
    };

    struct AwwwSceneEndedEvent {
        std::string endReason{};
        std::string mood{};
        std::string rel{};
        int gentle{ 0 };
        int rough{ 0 };
        int kisses{ 0 };
        int french{ 0 };
        int pecks{ 0 };
        int pokes{ 0 };
        int pinches{ 0 };
        int boops{ 0 };
        int flicks{ 0 };
        int chin{ 0 };
        int lap{ 0 };
        bool asleep{ false };
        float secondsTouched{ 0.0f };

        bool operator==(const AwwwSceneEndedEvent&) const = default;
    };

    struct AwwwAffectionOutcome {
        bool shouldApply{ false };
        float baseAffection{ 0.0f };
        bool isNegative{ false };

        bool operator==(const AwwwAffectionOutcome&) const noexcept = default;
    };

    struct AwwwCheatingCandidate {
        ActorId cheaterId{};
        ActorId victimId{};
        ActorId affairPartnerId{};

        bool operator==(const AwwwCheatingCandidate&) const noexcept = default;
    };

    /// Parses Awww_TouchStarted key=value semicolon string by key name (ignores unknown future keys).
    [[nodiscard]] AwwwTouchStartedEvent ParseAwwwTouchStartedArgs(
        std::string_view strArg,
        float numArg = 0.0f);

    /// Parses Awww_SceneEnded key=value semicolon string by key name (ignores unknown future keys).
    [[nodiscard]] AwwwSceneEndedEvent ParseAwwwSceneEndedArgs(
        std::string_view strArg,
        float numArg = 0.0f);

    /// Returns true if an Awww touch key represents romantic intimacy (kiss, french, peck, lap).
    [[nodiscard]] bool IsAwwwRomanticTouch(std::string_view touch) noexcept;

    /// Computes MARAS's AwwwApi::Refuse policy for an actor based on blocked-family & partner affection state.
    [[nodiscard]] AwwwRefusalPlan ComputeAwwwRefusalPlan(
        const State::WorldStateSnapshot& snap,
        ActorId actorId,
        bool isEngineFamilyWithPlayer = false,
        const State::IActorMetadataProvider* meta = nullptr) noexcept;

    /// Computes daily intimacy base affection adjustment from an Awww_SceneEnded summary.
    [[nodiscard]] AwwwAffectionOutcome EvaluateAwwwSceneEndedAffection(
        const State::WorldStateSnapshot& snap,
        ActorId targetId,
        const AwwwSceneEndedEvent& event,
        bool isEngineFamilyWithPlayer = false,
        const State::IActorMetadataProvider* meta = nullptr) noexcept;

    /// Evaluates closed committed-partner victims who would treat a witnessed romantic touch
    /// between the Player and `targetId` as cheating.
    [[nodiscard]] std::vector<AwwwCheatingCandidate> EvaluateAwwwRomanticTouchCheating(
        const State::WorldStateSnapshot& snap,
        ActorId targetId,
        std::string_view touch);

}  // namespace MARAS::Domain::Relationships
