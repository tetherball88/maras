#pragma once

#include "maras/foundation/StrongIds.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace MARAS::Domain::Lineage {

    enum class PaternityRevealTarget : std::uint8_t {
        Both = 0,
        BioFather = 1,
        PresumedPartner = 2,
    };

    enum class PaternityDiscoveryTarget : std::uint8_t {
        PresumedPartner = 0,
        BioFather = 1,
    };

    struct PaternityRevealChoiceKey {
        Foundation::ChildId childId{};
        PaternityRevealTarget target{ PaternityRevealTarget::Both };

        auto operator<=>(const PaternityRevealChoiceKey&) const noexcept = default;
    };

    struct PaternityDiscoveryChoiceKey {
        Foundation::ChildId childId{};
        PaternityDiscoveryTarget target{ PaternityDiscoveryTarget::PresumedPartner };

        auto operator<=>(const PaternityDiscoveryChoiceKey&) const noexcept = default;
    };

    /// Formats an unannounced-pregnancy choice key ("0xFF700001") for `AnnouncePregnancy`.
    [[nodiscard]] std::string FormatPregnancyAnnouncementKey(Foundation::ChildId childId);

    /// Parses an `AnnouncePregnancy` choice key ("0xFF700001") into a non-null ChildId.
    [[nodiscard]] std::optional<Foundation::ChildId> ParsePregnancyAnnouncementKey(std::string_view raw) noexcept;

    /// Formats a `RevealChildSecret` choice key ("0x<childId>|partner|bio|both").
    [[nodiscard]] std::string FormatPaternityRevealKey(
        Foundation::ChildId childId,
        PaternityRevealTarget target);

    /// Parses a `RevealChildSecret` choice key ("0x<childId>|partner|bio|both").
    [[nodiscard]] std::optional<PaternityRevealChoiceKey> ParsePaternityRevealKey(std::string_view raw) noexcept;

    /// Formats a `DiscoverChildPaternity` choice key ("0x<childId>|partner|bio").
    [[nodiscard]] std::string FormatPaternityDiscoveryKey(
        Foundation::ChildId childId,
        PaternityDiscoveryTarget target);

    /// Parses a `DiscoverChildPaternity` choice key ("0x<childId>|partner|bio").
    [[nodiscard]] std::optional<PaternityDiscoveryChoiceKey> ParsePaternityDiscoveryKey(std::string_view raw) noexcept;

    /// Classifies which secret edge (`PresumedPartner` vs `BioFather`) is resolved when a father discovers paternity.
    [[nodiscard]] PaternityDiscoveryTarget ClassifyPaternityDiscoveryTarget(
        Foundation::ActorId discoveringActorId,
        Foundation::ActorId presumedFatherId,
        Foundation::ActorId bioFatherId,
        bool isSecretForPartner);

}  // namespace MARAS::Domain::Lineage
