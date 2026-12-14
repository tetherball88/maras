#pragma once

#include <cstdint>

namespace MARAS::Domain::Lineage {

    // Canonical Skyrim.esm local FormIDs for child identity classification.
    inline constexpr std::uint32_t kImperialRaceChildSkyrimLocalId = 0x02C659u;
    inline constexpr std::uint32_t kRedguardRaceChildSkyrimLocalId = 0x02C65Au;
    inline constexpr std::uint32_t kNordRaceChildSkyrimLocalId = 0x02C65Bu;
    inline constexpr std::uint32_t kBretonRaceChildSkyrimLocalId = 0x02C65Cu;
    inline constexpr std::uint32_t kBretonRaceChildVampireSkyrimLocalId = 0x108272u;

    inline constexpr std::uint32_t kNordAdultRaceSkyrimLocalId = 0x013746u;
    inline constexpr std::uint32_t kElderAdultRaceSkyrimLocalId = 0x067CD8u;
    inline constexpr std::uint32_t kChildClassSkyrimLocalId = 0x013279u;
    inline constexpr std::uint32_t kMaleChildVoiceSkyrimLocalId = 0x013AE8u;
    inline constexpr std::uint32_t kFemaleChildVoiceSkyrimLocalId = 0x013AE9u;

    inline constexpr float kMinValidRaceHeight = 0.40f;
    inline constexpr float kMaxJuvenileRaceHeight = 0.86f;

    /**
     * Pure engine-free snapshot of a TESRace record for deterministic read-only child detection.
     * Supports Playable-Child / Killable-Child mods that strip RACE_DATA::Flag::kChild using
     * direct Skyrim engine facts only (no skin/headpart/ARMA/EditorID heuristics).
     */
    struct ChildRaceIdentityProbe {
        bool hasChildFlag{ false };
        bool hasFaceGenHead{ true };
        bool hasFaceRelatedData{ true };
        bool hasHumanoidRigOrNpcKeyword{ true };
        bool isNonHumanoidCreatureOrAnimal{ false };
        std::uint32_t ownSkyrimLocalId{ 0u };
        float maleHeight{ 1.0f };
        float femaleHeight{ 1.0f };
        bool hasDefaultChildVoice{ false };
        bool hasChargenPresetChildVoice{ false };
    };

    /**
     * Pure engine-free snapshot of an NPC / Actor for deterministic read-only child classification.
     * Always excludes the Player (0x14 / 0x07) and non-humanoid creature/animal races.
     */
    struct ChildNpcIdentityProbe {
        bool isPlayer{ false };
        bool isHumanoidRace{ true };
        bool isEffectiveChildRace{ false };
        bool isCanonicalAdultRace{ false };
        bool hasChildClass{ false };
        bool hasChildVoice{ false };
        bool isInAdoptableFaction{ false };
    };

    [[nodiscard]] bool IsCanonicalSkyrimChildRaceLocalId(std::uint32_t skyrimLocalId) noexcept;
    [[nodiscard]] bool IsCanonicalSkyrimAdultRaceLocalId(std::uint32_t skyrimLocalId) noexcept;
    [[nodiscard]] bool IsEffectiveChildRaceRecord(const ChildRaceIdentityProbe& probe) noexcept;
    [[nodiscard]] bool IsEffectiveChildNpcRecord(const ChildNpcIdentityProbe& probe) noexcept;

}  // namespace MARAS::Domain::Lineage
