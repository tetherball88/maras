#include "maras/domain/relationships/NpcCompatibilityRules.h"

#include "maras/foundation/StringUtils.h"

namespace MARAS::Domain::Relationships {

    namespace {

        [[nodiscard]] ResolvedCompatibilityFlag ResolveSimpleFlag(
            bool externalBaseline,
            std::optional<bool> patchValue,
            TriStateOverride userOverride) noexcept {
            ResolvedCompatibilityFlag out{};
            out.userOverride = userOverride;

            if (patchValue.has_value()) {
                out.baseline = *patchValue;
                if (*patchValue) {
                    out.source = CompatibilityFlagSource::Patch;
                }
            } else if (externalBaseline) {
                out.baseline = true;
                out.source = CompatibilityFlagSource::ExternalSpid;
            }

            switch (userOverride) {
                case TriStateOverride::ForceOn:
                    out.effective = true;
                    out.source = CompatibilityFlagSource::UserOverride;
                    break;
                case TriStateOverride::ForceOff:
                    out.effective = false;
                    out.source = CompatibilityFlagSource::UserOverride;
                    break;
                case TriStateOverride::Inherit:
                default:
                    out.effective = out.baseline;
                    break;
            }

            return out;
        }

        [[nodiscard]] ResolvedCompatibilityFlag ResolveVoiceFlag(
            const NpcCompatibilityInputs& in) noexcept {
            ResolvedCompatibilityFlag out{};
            out.userOverride = in.userUseNpcVoiceInMisc;

            // Layer 1: auto-detection & external SPID baseline
            if (in.externalUseNpcVoiceInMisc) {
                out.baseline = true;
                out.source = CompatibilityFlagSource::ExternalSpid;
            } else if (in.autoCustomVoiceGreetings && in.detectedCustomVoice) {
                out.baseline = true;
                out.source = CompatibilityFlagSource::AutoCustomVoice;
            } else if (in.autoDialogueExpansionGreetings && in.detectedDialogueExpansion) {
                out.baseline = true;
                out.source = CompatibilityFlagSource::AutoDialogueExpansion;
            }

            // Layer 2: patch overrides baseline when explicitly set
            if (in.patchUseNpcVoiceInMisc.has_value()) {
                out.baseline = *in.patchUseNpcVoiceInMisc;
                out.source = *in.patchUseNpcVoiceInMisc
                    ? CompatibilityFlagSource::Patch
                    : CompatibilityFlagSource::None;
            }

            // Layer 3: global user tri-state override
            switch (in.userUseNpcVoiceInMisc) {
                case TriStateOverride::ForceOn:
                    out.effective = true;
                    out.source = CompatibilityFlagSource::UserOverride;
                    break;
                case TriStateOverride::ForceOff:
                    out.effective = false;
                    out.source = CompatibilityFlagSource::UserOverride;
                    break;
                case TriStateOverride::Inherit:
                default:
                    out.effective = out.baseline;
                    break;
            }

            return out;
        }

    }  // namespace

    bool HasReachedPlayerMarriageLifecycle(
        const State::WorldStateSnapshot& snap,
        Foundation::ActorId npcId) noexcept {
        if (!snap.relationships || npcId.IsNull() || npcId.IsPlayer()) {
            return false;
        }
        const auto* edge = snap.relationships->FindEdge(npcId, Foundation::ActorId::Player());
        if (!edge) {
            return false;
        }
        if (IsPlayerMarriageLifecycleStatus(edge->status)) {
            return true;
        }
        for (const auto& entry : edge->statusHistory) {
            if (IsPlayerMarriageLifecycleStatus(entry.toStatus) ||
                IsPlayerMarriageLifecycleStatus(entry.fromStatus)) {
                return true;
            }
        }
        return false;
    }

    bool CanRetroactivelySyncQuestMarriage(
        const State::WorldStateSnapshot& snap,
        Foundation::ActorId npcId) noexcept {
        if (!snap.relationships || npcId.IsNull() || npcId.IsPlayer()) {
            return false;
        }
        const auto* edge = snap.relationships->FindEdge(npcId, Foundation::ActorId::Player());
        if (!edge) {
            return true;
        }
        if (edge->status == Foundation::RelationshipStatus::Married ||
            edge->status == Foundation::RelationshipStatus::Divorced ||
            edge->status == Foundation::RelationshipStatus::Jilted) {
            return false;
        }
        for (const auto& entry : edge->statusHistory) {
            if (entry.toStatus == Foundation::RelationshipStatus::Married ||
                entry.toStatus == Foundation::RelationshipStatus::Divorced ||
                entry.toStatus == Foundation::RelationshipStatus::Jilted ||
                entry.fromStatus == Foundation::RelationshipStatus::Married) {
                return false;
            }
        }
        return true;
    }

    EffectiveNpcCompatibility ResolveEffectiveNpcCompatibility(
        const NpcCompatibilityInputs& inputs) noexcept {
        EffectiveNpcCompatibility out{};
        out.ignoreInitialDialogue = ResolveSimpleFlag(
            inputs.externalIgnoreInitialDialogue,
            inputs.patchIgnoreInitialDialogue,
            inputs.userIgnoreInitialDialogue);

        out.ignoreProposal = ResolveSimpleFlag(
            inputs.externalIgnoreProposal,
            inputs.patchIgnoreProposal,
            inputs.userIgnoreProposal);

        if (inputs.hasReachedPlayerMarriageLifecycle) {
            out.ignoreProposalHiddenByMarriage = true;
            if (out.ignoreProposal.effective || out.ignoreProposal.baseline) {
                out.ignoreProposal.source = CompatibilityFlagSource::ReleasedAfterMarriage;
            }
            out.ignoreProposal.effective = false;
        }

        out.useNpcVoiceInMisc = ResolveVoiceFlag(inputs);
        return out;
    }

    std::string_view TriStateOverrideToString(TriStateOverride value) noexcept {
        switch (value) {
            case TriStateOverride::ForceOn:
                return "on";
            case TriStateOverride::ForceOff:
                return "off";
            case TriStateOverride::Inherit:
            default:
                return "inherit";
        }
    }

    TriStateOverride StringToTriStateOverride(std::string_view value) noexcept {
        if (Foundation::StringUtils::CaseInsensitiveEquals(value, "on") ||
            Foundation::StringUtils::CaseInsensitiveEquals(value, "true") ||
            Foundation::StringUtils::CaseInsensitiveEquals(value, "forceOn")) {
            return TriStateOverride::ForceOn;
        }
        if (Foundation::StringUtils::CaseInsensitiveEquals(value, "off") ||
            Foundation::StringUtils::CaseInsensitiveEquals(value, "false") ||
            Foundation::StringUtils::CaseInsensitiveEquals(value, "forceOff")) {
            return TriStateOverride::ForceOff;
        }
        return TriStateOverride::Inherit;
    }

    std::string_view CompatibilityFlagSourceToString(CompatibilityFlagSource source) noexcept {
        switch (source) {
            case CompatibilityFlagSource::AutoCustomVoice:
                return "auto_custom_voice";
            case CompatibilityFlagSource::AutoDialogueExpansion:
                return "auto_dialogue_expansion";
            case CompatibilityFlagSource::ExternalSpid:
                return "spid";
            case CompatibilityFlagSource::Patch:
                return "patch";
            case CompatibilityFlagSource::UserOverride:
                return "user";
            case CompatibilityFlagSource::ReleasedAfterMarriage:
                return "released_after_marriage";
            case CompatibilityFlagSource::None:
            default:
                return "none";
        }
    }

}  // namespace MARAS::Domain::Relationships
