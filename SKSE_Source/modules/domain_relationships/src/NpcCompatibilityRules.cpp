#include "maras/domain/relationships/NpcCompatibilityRules.h"

#include "maras/foundation/StringUtils.h"

#include <charconv>
#include <cmath>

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

    std::optional<ParsedGlobalTriggerExpr> ParseGlobalTriggerExpr(std::string_view rawExpr) {
        const std::string_view trimmed = Foundation::StringUtils::TrimView(rawExpr);
        if (!Foundation::StringUtils::StartsWith(trimmed, "__formData|", false)) {
            return std::nullopt;
        }
        const auto lastPipe = trimmed.rfind('|');
        if (lastPipe == std::string_view::npos || lastPipe + 1 >= trimmed.size()) {
            return std::nullopt;
        }

        const std::string_view afterPipe = trimmed.substr(lastPipe + 1);
        std::size_t opPos = std::string_view::npos;
        std::size_t opLen = 0;
        GlobalCompareOp op = GlobalCompareOp::GreaterOrEqual;

        for (std::size_t i = 0; i < afterPipe.size(); ++i) {
            const char c = afterPipe[i];
            if (c == '>' || c == '<' || c == '=' || c == '!') {
                opPos = i;
                const char next = (i + 1 < afterPipe.size()) ? afterPipe[i + 1] : '\0';
                if (c == '>' && next == '=') {
                    op = GlobalCompareOp::GreaterOrEqual;
                    opLen = 2;
                } else if (c == '<' && next == '=') {
                    op = GlobalCompareOp::LessOrEqual;
                    opLen = 2;
                } else if (c == '=' && next == '=') {
                    op = GlobalCompareOp::Equal;
                    opLen = 2;
                } else if (c == '!' && next == '=') {
                    op = GlobalCompareOp::NotEqual;
                    opLen = 2;
                } else if (c == '>') {
                    op = GlobalCompareOp::Greater;
                    opLen = 1;
                } else if (c == '<') {
                    op = GlobalCompareOp::Less;
                    opLen = 1;
                } else {
                    return std::nullopt;
                }
                break;
            }
        }

        if (opPos == std::string_view::npos) {
            ParsedGlobalTriggerExpr out{};
            out.formKey = std::string(trimmed);
            out.op = GlobalCompareOp::GreaterOrEqual;
            out.threshold = 1.0f;
            return out;
        }

        const std::string_view fkView = Foundation::StringUtils::TrimView(trimmed.substr(0, lastPipe + 1 + opPos));
        const std::string_view numView = Foundation::StringUtils::TrimView(afterPipe.substr(opPos + opLen));
        if (fkView.empty() || numView.empty()) {
            return std::nullopt;
        }

        float threshold = 0.0f;
        const char* begin = numView.data();
        const char* end = begin + numView.size();
        const auto [ptr, ec] = std::from_chars(begin, end, threshold);
        if (ec != std::errc{} || ptr != end || !std::isfinite(threshold)) {
            return std::nullopt;
        }

        ParsedGlobalTriggerExpr out{};
        out.formKey = std::string(fkView);
        out.op = op;
        out.threshold = threshold;
        return out;
    }

    bool EvaluateGlobalCondition(float currentValue, GlobalCompareOp op, float threshold) noexcept {
        if (!std::isfinite(currentValue) || !std::isfinite(threshold)) {
            return false;
        }
        constexpr float kEps = 1e-4f;
        switch (op) {
            case GlobalCompareOp::GreaterOrEqual:
                return currentValue >= (threshold - kEps);
            case GlobalCompareOp::Equal:
                return std::fabs(currentValue - threshold) <= kEps;
            case GlobalCompareOp::NotEqual:
                return std::fabs(currentValue - threshold) > kEps;
            case GlobalCompareOp::Greater:
                return currentValue > (threshold + kEps);
            case GlobalCompareOp::LessOrEqual:
                return currentValue <= (threshold + kEps);
            case GlobalCompareOp::Less:
                return currentValue < (threshold - kEps);
            default:
                return false;
        }
    }

    std::string_view GlobalCompareOpToString(GlobalCompareOp op) noexcept {
        switch (op) {
            case GlobalCompareOp::GreaterOrEqual:
                return ">=";
            case GlobalCompareOp::Equal:
                return "==";
            case GlobalCompareOp::NotEqual:
                return "!=";
            case GlobalCompareOp::Greater:
                return ">";
            case GlobalCompareOp::LessOrEqual:
                return "<=";
            case GlobalCompareOp::Less:
                return "<";
            default:
                return ">=";
        }
    }

    std::optional<ParsedTopicInfoTriggerSpec> ParseTopicInfoTriggerSpec(std::string_view rawSpec) {
        const std::string_view trimmed = Foundation::StringUtils::TrimView(rawSpec);
        if (!Foundation::StringUtils::StartsWith(trimmed, "__formData|", false)) {
            return std::nullopt;
        }
        const auto lastPipe = trimmed.rfind('|');
        if (lastPipe == std::string_view::npos || lastPipe + 1 >= trimmed.size()) {
            return std::nullopt;
        }
        const auto colonPos = trimmed.find(':', lastPipe + 1);
        if (colonPos == std::string_view::npos) {
            return ParsedTopicInfoTriggerSpec{ std::string(trimmed), false };
        }

        const std::string_view fkView = Foundation::StringUtils::TrimView(trimmed.substr(0, colonPos));
        const std::string_view phaseView = Foundation::StringUtils::TrimView(trimmed.substr(colonPos + 1));
        if (fkView.empty()) {
            return std::nullopt;
        }
        if (Foundation::StringUtils::CaseInsensitiveEquals(phaseView, "begin")) {
            return ParsedTopicInfoTriggerSpec{ std::string(fkView), true };
        }
        if (Foundation::StringUtils::CaseInsensitiveEquals(phaseView, "end")) {
            return ParsedTopicInfoTriggerSpec{ std::string(fkView), false };
        }
        return std::nullopt;
    }

}  // namespace MARAS::Domain::Relationships
