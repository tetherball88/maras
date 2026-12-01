#pragma once

#include <cstdint>
#include <string_view>

namespace MARAS::Domain::Lineage {

    // Canonical Skyrim.esm local FormIDs for child identity classification.
    inline constexpr std::uint32_t kImperialRaceChildSkyrimLocalId = 0x02C659u;
    inline constexpr std::uint32_t kRedguardRaceChildSkyrimLocalId = 0x02C65Au;
    inline constexpr std::uint32_t kNordRaceChildSkyrimLocalId = 0x02C65Bu;
    inline constexpr std::uint32_t kBretonRaceChildSkyrimLocalId = 0x02C65Cu;
    inline constexpr std::uint32_t kBretonRaceChildVampireSkyrimLocalId = 0x108272u;

    inline constexpr std::uint32_t kNordAdultRaceSkyrimLocalId = 0x013746u;
    inline constexpr std::uint32_t kMaleChildVoiceSkyrimLocalId = 0x013AE8u;
    inline constexpr std::uint32_t kFemaleChildVoiceSkyrimLocalId = 0x013AE9u;
    inline constexpr std::uint32_t kChildClassSkyrimLocalId = 0x013279u;
    inline constexpr std::uint32_t kSkinNakedChildSkyrimLocalId = 0x02D50Bu;

    inline constexpr float kMinValidRaceHeight = 0.1f;
    inline constexpr float kMaxJuvenileRaceHeight = 0.88f;

    /**
     * Pure engine-free snapshot of a TESRace record for read-only child race detection.
     * Supports Playable-Child / Killable-Child / child overhaul mods that strip RACE_DATA::Flag::kChild.
     */
    struct ChildRaceIdentityProbe {
        bool hasChildFlag{ false };
        std::uint32_t ownSkyrimLocalId{ 0u };
        float maleHeight{ 1.0f };
        float femaleHeight{ 1.0f };
        bool hasDefaultChildVoice{ false };
        bool sharesCanonicalChildSkin{ false };
        bool hasChildArmorParent{ false };
        bool hasChildSkeleton{ false };
        std::string_view editorId{};
    };

    /**
     * Pure engine-free snapshot of an NPC / Actor for read-only child classification.
     * Always excludes the Player (0x14 / 0x07), even when playing a Playable-Child race.
     */
    struct ChildNpcIdentityProbe {
        bool isPlayer{ false };
        bool isEffectiveChildRace{ false };
        bool hasChildVoice{ false };
        bool hasChildClass{ false };
        bool isInAdoptableFaction{ false };
    };

    [[nodiscard]] bool IsCanonicalSkyrimChildRaceLocalId(std::uint32_t skyrimLocalId) noexcept;
    [[nodiscard]] bool HasChildRaceEditorIdMarker(std::string_view editorId) noexcept;
    [[nodiscard]] bool HasChildSkeletonPathMarker(std::string_view skeletonPath) noexcept;
    [[nodiscard]] bool IsEffectiveChildRaceRecord(const ChildRaceIdentityProbe& probe) noexcept;
    [[nodiscard]] bool IsEffectiveChildNpcRecord(const ChildNpcIdentityProbe& probe) noexcept;

}  // namespace MARAS::Domain::Lineage
