#include "maras/domain/lineage/PaternityActionRules.h"

#include "maras/foundation/StringUtils.h"

#include <charconv>
#include <format>

namespace MARAS::Domain::Lineage {

    namespace {

        namespace StringUtils = Foundation::StringUtils;

        [[nodiscard]] std::optional<Foundation::ChildId> ParseChildIdHex(std::string_view raw) noexcept {
            std::string_view token = StringUtils::TrimView(raw);
            if (token.size() >= 2 && token[0] == '0' && (token[1] == 'x' || token[1] == 'X')) {
                token.remove_prefix(2);
            }
            if (token.empty() || token.size() > 8) {
                return std::nullopt;
            }
            for (const char ch : token) {
                const bool isHex =
                    (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F');
                if (!isHex) {
                    return std::nullopt;
                }
            }

            std::uint32_t parsed = 0;
            const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), parsed, 16);
            if (ec != std::errc{} || ptr != token.data() + token.size() || parsed == 0u ||
                parsed == Foundation::kUnknownFatherRawId) {
                return std::nullopt;
            }
            return Foundation::ChildId{ parsed };
        }

        [[nodiscard]] constexpr std::string_view RevealTargetToken(PaternityRevealTarget target) noexcept {
            switch (target) {
                case PaternityRevealTarget::PresumedPartner: return "partner";
                case PaternityRevealTarget::BioFather:       return "bio";
                case PaternityRevealTarget::Both:
                default:                                     return "both";
            }
        }

        [[nodiscard]] constexpr std::string_view DiscoveryTargetToken(PaternityDiscoveryTarget target) noexcept {
            switch (target) {
                case PaternityDiscoveryTarget::BioFather:       return "bio";
                case PaternityDiscoveryTarget::PresumedPartner:
                default:                                        return "partner";
            }
        }

    }  // namespace

    std::string FormatPregnancyAnnouncementKey(Foundation::ChildId childId) {
        if (childId.IsNull()) {
            return {};
        }
        return std::format("0x{:08X}", childId.raw());
    }

    std::optional<Foundation::ChildId> ParsePregnancyAnnouncementKey(std::string_view raw) noexcept {
        return ParseChildIdHex(raw);
    }

    std::string FormatPaternityRevealKey(Foundation::ChildId childId, PaternityRevealTarget target) {
        if (childId.IsNull()) {
            return {};
        }
        return std::format("0x{:08X}|{}", childId.raw(), RevealTargetToken(target));
    }

    std::optional<PaternityRevealChoiceKey> ParsePaternityRevealKey(std::string_view raw) noexcept {
        const std::string_view trimmed = StringUtils::TrimView(raw);
        const std::size_t sep = trimmed.find('|');
        if (sep == std::string_view::npos || trimmed.find('|', sep + 1) != std::string_view::npos) {
            return std::nullopt;
        }

        const auto childId = ParseChildIdHex(trimmed.substr(0, sep));
        if (!childId.has_value()) {
            return std::nullopt;
        }

        const std::string_view targetToken = StringUtils::TrimView(trimmed.substr(sep + 1));
        if (StringUtils::CaseInsensitiveEquals(targetToken, "partner")) {
            return PaternityRevealChoiceKey{ *childId, PaternityRevealTarget::PresumedPartner };
        }
        if (StringUtils::CaseInsensitiveEquals(targetToken, "bio")) {
            return PaternityRevealChoiceKey{ *childId, PaternityRevealTarget::BioFather };
        }
        if (StringUtils::CaseInsensitiveEquals(targetToken, "both")) {
            return PaternityRevealChoiceKey{ *childId, PaternityRevealTarget::Both };
        }
        return std::nullopt;
    }

    std::string FormatPaternityDiscoveryKey(Foundation::ChildId childId, PaternityDiscoveryTarget target) {
        if (childId.IsNull()) {
            return {};
        }
        return std::format("0x{:08X}|{}", childId.raw(), DiscoveryTargetToken(target));
    }

    std::optional<PaternityDiscoveryChoiceKey> ParsePaternityDiscoveryKey(std::string_view raw) noexcept {
        const std::string_view trimmed = StringUtils::TrimView(raw);
        const std::size_t sep = trimmed.find('|');
        if (sep == std::string_view::npos || trimmed.find('|', sep + 1) != std::string_view::npos) {
            return std::nullopt;
        }

        const auto childId = ParseChildIdHex(trimmed.substr(0, sep));
        if (!childId.has_value()) {
            return std::nullopt;
        }

        const std::string_view targetToken = StringUtils::TrimView(trimmed.substr(sep + 1));
        if (StringUtils::CaseInsensitiveEquals(targetToken, "partner")) {
            return PaternityDiscoveryChoiceKey{ *childId, PaternityDiscoveryTarget::PresumedPartner };
        }
        if (StringUtils::CaseInsensitiveEquals(targetToken, "bio")) {
            return PaternityDiscoveryChoiceKey{ *childId, PaternityDiscoveryTarget::BioFather };
        }
        return std::nullopt;
    }

    PaternityDiscoveryTarget ClassifyPaternityDiscoveryTarget(
        Foundation::ActorId discoveringActorId,
        Foundation::ActorId presumedFatherId,
        Foundation::ActorId bioFatherId,
        bool isSecretForPartner) {
        if ((!presumedFatherId.IsNull() && discoveringActorId == presumedFatherId) ||
            (discoveringActorId != bioFatherId && isSecretForPartner)) {
            return PaternityDiscoveryTarget::PresumedPartner;
        }
        return PaternityDiscoveryTarget::BioFather;
    }

}  // namespace MARAS::Domain::Lineage
