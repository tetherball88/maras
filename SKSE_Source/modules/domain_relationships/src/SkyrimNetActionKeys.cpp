#include "maras/domain/relationships/SkyrimNetActionKeys.h"

#include "maras/foundation/StringUtils.h"

#include <charconv>
#include <format>

namespace MARAS::Domain::Relationships {

    namespace StringUtils = Foundation::StringUtils;

    std::optional<std::uint32_t> ParseHexFormIdToken(std::string_view raw) noexcept {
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
        if (ec != std::errc{} || ptr != token.data() + token.size() || parsed == 0u) {
            return std::nullopt;
        }
        return parsed;
    }

    std::string FormatActorChoiceKey(Foundation::ActorId actorId) {
        if (actorId.IsNull()) {
            return {};
        }
        return std::format("0x{:08X}", actorId.raw());
    }

    std::optional<Foundation::ActorId> ParseActorChoiceKey(std::string_view raw) noexcept {
        const auto parsed = ParseHexFormIdToken(raw);
        if (!parsed.has_value()) {
            return std::nullopt;
        }
        const Foundation::ActorId id{ *parsed };
        if (id.IsNull() || id.IsUnknownFather() || id.IsSyntheticChild()) {
            return std::nullopt;
        }
        return id;
    }

    std::string FormatAffairChoiceKey(
        Foundation::ActorId primaryActor,
        Foundation::ActorId secondaryActor) {
        if (primaryActor.IsNull() || secondaryActor.IsNull()) {
            return {};
        }
        return std::format("0x{:08X}|0x{:08X}", primaryActor.raw(), secondaryActor.raw());
    }

    std::optional<AffairChoiceKey> ParseAffairChoiceKey(std::string_view raw) noexcept {
        const std::string_view trimmed = StringUtils::TrimView(raw);
        const std::size_t sep = trimmed.find('|');
        if (sep == std::string_view::npos || trimmed.find('|', sep + 1) != std::string_view::npos) {
            return std::nullopt;
        }
        const auto first = ParseActorChoiceKey(trimmed.substr(0, sep));
        const auto second = ParseActorChoiceKey(trimmed.substr(sep + 1));
        if (!first.has_value() || !second.has_value() || *first == *second) {
            return std::nullopt;
        }
        return AffairChoiceKey{ *first, *second };
    }

}  // namespace MARAS::Domain::Relationships
