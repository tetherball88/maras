#pragma once

#include "maras/foundation/StrongIds.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace MARAS::Domain::Relationships {

    struct AffairChoiceKey {
        Foundation::ActorId primaryActor{};
        Foundation::ActorId secondaryActor{};

        auto operator<=>(const AffairChoiceKey&) const noexcept = default;
    };

    /// Parses a trimmed hex FormID token ("0x000A2C94" or "000A2C94", 1-8 hex digits, non-zero).
    [[nodiscard]] std::optional<std::uint32_t> ParseHexFormIdToken(std::string_view raw) noexcept;

    /// Formats a non-null ActorId as an uppercase 8-digit hex key ("0x000A2C94"), or "" if null.
    [[nodiscard]] std::string FormatActorChoiceKey(Foundation::ActorId actorId);

    /// Parses a SkyrimNet v2 single-actor choice key ("0x000A2C94") into a non-null ActorId.
    [[nodiscard]] std::optional<Foundation::ActorId> ParseActorChoiceKey(std::string_view raw) noexcept;

    /// Formats a coupled two-actor affair choice key ("0x<primary>|0x<secondary>"), or "" if either is null.
    [[nodiscard]] std::string FormatAffairChoiceKey(
        Foundation::ActorId primaryActor,
        Foundation::ActorId secondaryActor);

    /// Parses a coupled two-actor affair choice key ("0x<primary>|0x<secondary>").
    [[nodiscard]] std::optional<AffairChoiceKey> ParseAffairChoiceKey(std::string_view raw) noexcept;

}  // namespace MARAS::Domain::Relationships
