#pragma once

#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldState.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace MARAS::Domain::Relationships {

    enum class TriStateOverride : std::uint8_t {
        Inherit = 0,
        ForceOn = 1,
        ForceOff = 2
    };

    enum class CompatibilityFlagSource : std::uint8_t {
        None = 0,
        AutoCustomVoice = 1,
        AutoDialogueExpansion = 2,
        ExternalSpid = 3,
        Patch = 4,
        UserOverride = 5,
        ReleasedAfterMarriage = 6
    };

    struct ResolvedCompatibilityFlag {
        bool effective{ false };
        bool baseline{ false };
        CompatibilityFlagSource source{ CompatibilityFlagSource::None };
        TriStateOverride userOverride{ TriStateOverride::Inherit };

        bool operator==(const ResolvedCompatibilityFlag&) const noexcept = default;
    };

    struct NpcCompatibilityInputs {
        // Global auto-detection settings (custom voices OFF by default; dialogue expansions ON by default)
        bool autoCustomVoiceGreetings{ false };
        bool autoDialogueExpansionGreetings{ true };

        // Layer 1: Runtime auto-detection & External SPID/ESP baseline captured at kDataLoaded
        bool detectedCustomVoice{ false };
        bool detectedDialogueExpansion{ false };
        bool externalIgnoreInitialDialogue{ false };
        bool externalIgnoreProposal{ false };
        bool externalUseNpcVoiceInMisc{ false };

        // Layer 2: Bundled / third-party patch overrides (spousesTypes/*.json)
        std::optional<bool> patchIgnoreInitialDialogue{};
        std::optional<bool> patchIgnoreProposal{};
        std::optional<bool> patchUseNpcVoiceInMisc{};

        // Layer 3: Global user overrides (userNpcCompatibility.json)
        TriStateOverride userIgnoreInitialDialogue{ TriStateOverride::Inherit };
        TriStateOverride userIgnoreProposal{ TriStateOverride::Inherit };
        TriStateOverride userUseNpcVoiceInMisc{ TriStateOverride::Inherit };

        // Current save's Player <-> NPC marriage lifecycle state
        bool hasReachedPlayerMarriageLifecycle{ false };
    };

    struct EffectiveNpcCompatibility {
        ResolvedCompatibilityFlag ignoreInitialDialogue{};
        ResolvedCompatibilityFlag ignoreProposal{};
        ResolvedCompatibilityFlag useNpcVoiceInMisc{};
        bool ignoreProposalHiddenByMarriage{ false };

        [[nodiscard]] bool HasAnyRelevantRule() const noexcept {
            return ignoreInitialDialogue.effective ||
                   ignoreProposal.effective ||
                   useNpcVoiceInMisc.effective ||
                   ignoreInitialDialogue.userOverride != TriStateOverride::Inherit ||
                   ignoreProposal.userOverride != TriStateOverride::Inherit ||
                   useNpcVoiceInMisc.userOverride != TriStateOverride::Inherit ||
                   ignoreInitialDialogue.source != CompatibilityFlagSource::None ||
                   ignoreProposal.source != CompatibilityFlagSource::None ||
                   useNpcVoiceInMisc.source != CompatibilityFlagSource::None;
        }

        bool operator==(const EffectiveNpcCompatibility&) const noexcept = default;
    };

    [[nodiscard]] constexpr bool IsPlayerMarriageLifecycleStatus(Foundation::RelationshipStatus status) noexcept {
        return status == Foundation::RelationshipStatus::Engaged ||
               status == Foundation::RelationshipStatus::Married ||
               status == Foundation::RelationshipStatus::Divorced ||
               status == Foundation::RelationshipStatus::Jilted;
    }

    /// Returns true if the NPC is currently or has ever been Engaged, Married, Divorced, or Jilted with Player.
    [[nodiscard]] bool HasReachedPlayerMarriageLifecycle(
        const State::WorldStateSnapshot& snap,
        Foundation::ActorId npcId) noexcept;

    /// Returns true if a completed custom marriage quest stage may retroactively promote `npcId` to Married
    /// (i.e., not currently Married and never previously Married/Divorced/Jilted with Player in this save).
    [[nodiscard]] bool CanRetroactivelySyncQuestMarriage(
        const State::WorldStateSnapshot& snap,
        Foundation::ActorId npcId) noexcept;

    /// Resolves effective compatibility flags across the 3-layer stack:
    /// Auto-detection / External SPID -> Patch -> Global User Override, releasing `ignoreProposal`
    /// once the NPC has reached the player marriage lifecycle.
    [[nodiscard]] EffectiveNpcCompatibility ResolveEffectiveNpcCompatibility(
        const NpcCompatibilityInputs& inputs) noexcept;

    [[nodiscard]] std::string_view TriStateOverrideToString(TriStateOverride value) noexcept;
    [[nodiscard]] TriStateOverride StringToTriStateOverride(std::string_view value) noexcept;
    [[nodiscard]] std::string_view CompatibilityFlagSourceToString(CompatibilityFlagSource source) noexcept;

    enum class GlobalCompareOp : std::uint8_t {
        GreaterOrEqual = 0,
        Equal = 1,
        NotEqual = 2,
        Greater = 3,
        LessOrEqual = 4,
        Less = 5
    };

    struct ParsedGlobalTriggerExpr {
        std::string formKey{};
        GlobalCompareOp op{ GlobalCompareOp::GreaterOrEqual };
        float threshold{ 1.0f };

        bool operator==(const ParsedGlobalTriggerExpr&) const noexcept = default;
    };

    struct ParsedTopicInfoTriggerSpec {
        std::string formKey{};
        bool onBegin{ false };

        bool operator==(const ParsedTopicInfoTriggerSpec&) const noexcept = default;
    };

    /// Parses `"__formData|Plugin|0xHexID[<op><value>]"` into a FormKey, comparison operator, and threshold.
    /// Defaults to `>= 1.0` when no operator/value suffix is present.
    [[nodiscard]] std::optional<ParsedGlobalTriggerExpr> ParseGlobalTriggerExpr(std::string_view rawExpr);

    /// Evaluates a `TESGlobal::value` against `op` and `threshold` using floating-point epsilon tolerance.
    [[nodiscard]] bool EvaluateGlobalCondition(float currentValue, GlobalCompareOp op, float threshold) noexcept;

    [[nodiscard]] std::string_view GlobalCompareOpToString(GlobalCompareOp op) noexcept;

    /// Parses `"__formData|Plugin|0xHexID[:begin|:end]"` for `onTopicInfo` triggers (default: `end`).
    [[nodiscard]] std::optional<ParsedTopicInfoTriggerSpec> ParseTopicInfoTriggerSpec(std::string_view rawSpec);

}  // namespace MARAS::Domain::Relationships
