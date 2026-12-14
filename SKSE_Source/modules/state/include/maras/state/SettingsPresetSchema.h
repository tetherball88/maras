#pragma once

#include "maras/state/WorldTables.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>

namespace MARAS::State {

    inline constexpr std::string_view kSettingsPresetFormat = "maras-settings-preset";
    inline constexpr std::uint32_t kSettingsPresetSchemaVersion = 1u;
    inline constexpr std::size_t kMaxPresetIdLength = 64u;
    inline constexpr std::size_t kMaxPresetNameLength = 80u;
    inline constexpr std::size_t kMaxPresetDescriptionLength = 300u;

    struct PortableGlobalSettings {
        std::int32_t startDialGender{ 0 };
        std::int32_t minRelRankForDial{ -4 };
        bool preferVanillaAudio{ true };
        bool allowAIDial{ true };

        bool operator==(const PortableGlobalSettings&) const = default;
    };

    struct SettingsApplyDiff {
        bool polygamyChanged{ false };
        bool polygamyBecameTrue{ false };
        bool disablePolygamyQuestBecameTrue{ false };
        bool scenesCooldownChanged{ false };
        bool autoPauseChanged{ false };
        bool revealSecretsChanged{ false };
        std::size_t changedCount{ 0 };

        bool operator==(const SettingsApplyDiff&) const = default;
    };

    /// Returns true for persisted `SettingsData` fields that are save-internal or
    /// diagnostic-only and MUST NEVER be exported into or overwritten by a preset.
    [[nodiscard]] constexpr bool IsExcludedFromSettingsPreset(std::string_view fieldName) noexcept {
        return fieldName == "migratedFromStorageUtil" ||
               fieldName == "initialRelationshipScanDone" ||
               fieldName == "introModalShown" ||
               fieldName == "logLevel" ||
               fieldName == "logDestination" ||
               fieldName == "simulateNoSkyrimNet";
    }

    /// Compile-time checked enum bounds validator for portable `SettingsData` enum fields.
    /// Adding a new enum field to `ForEachPersistedSettingField` without adding a branch here
    /// intentionally triggers a compile-time error so presets never silently skip validation.
    template <typename EnumT>
    [[nodiscard]] constexpr bool IsValidPortableEnumValue(std::int32_t rawValue) noexcept {
        if constexpr (std::is_same_v<EnumT, ChildCustodyGenderPolicy>) {
            return rawValue >= 0 &&
                   rawValue <= static_cast<std::int32_t>(ChildCustodyGenderPolicy::StayWithFather);
        } else if constexpr (std::is_same_v<EnumT, ChildCustodyPlayerPolicy>) {
            return rawValue >= 0 &&
                   rawValue <= static_cast<std::int32_t>(ChildCustodyPlayerPolicy::NeverWithPlayer);
        } else if constexpr (std::is_same_v<EnumT, MatchmakingOrientation>) {
            return rawValue >= 0 &&
                   rawValue <= static_cast<std::int32_t>(MatchmakingOrientation::HeteroAndLesbian);
        } else {
            static_assert(!std::is_same_v<EnumT, EnumT>,
                          "Add enum range validation for new portable SettingsData enum in IsValidPortableEnumValue");
            return false;
        }
    }

    /// Visits every portable `SettingsData` field automatically by wrapping
    /// `ForEachPersistedSettingField` (minus `IsExcludedFromSettingsPreset`) plus
    /// the 4 non-co-save portable fields (`enableConfirmationModal`, `actionsCooldown`,
    /// `actionsDeclineCooldown`, `enablePolygamy`).
    template <typename Visitor>
    void ForEachPortableSettingField(Visitor&& visit) {
        ForEachPersistedSettingField([&](const char* fieldName, auto memberPtr, bool) {
            if (!IsExcludedFromSettingsPreset(fieldName)) {
                visit(fieldName, memberPtr);
            }
        });

        visit("enableConfirmationModal", &SettingsData::enableConfirmationModal);
        visit("actionsCooldown", &SettingsData::actionsCooldown);
        visit("actionsDeclineCooldown", &SettingsData::actionsDeclineCooldown);
        visit("enablePolygamy", &SettingsData::enablePlayerPolygamy);
    }

    /// Converts a human-readable preset display name into a filesystem-safe ASCII slug
    /// (`[a-z0-9_-]`, max 64 chars, never a Windows reserved device name).
    /// Returns an empty string if the input contains no usable ASCII alphanumeric characters.
    [[nodiscard]] std::string SanitizePresetId(std::string_view displayName);

    /// Strict validator for preset IDs received from UI, files, or `MARAS.ini`.
    /// Rejects path traversal, separators, uppercase, spaces, empty strings, and reserved names.
    [[nodiscard]] bool IsValidPresetId(std::string_view presetId) noexcept;

    /// Maps known legacy/UI alias keys to canonical portable field names (returns empty string if not an alias).
    [[nodiscard]] std::string_view ResolvePortableSettingAlias(std::string_view lowerKey) noexcept;

    /// Clamps every portable numeric/enum field in `SettingsData` to valid domain bounds
    /// and replaces non-finite floats with their default values.
    void ClampPortableSettings(SettingsData& s) noexcept;

    /// Clamps ESP global-backed gameplay settings to their valid domain bounds.
    void ClampPortableGlobalSettings(PortableGlobalSettings& g) noexcept;

    /// Copies ONLY portable fields from `source` (after clamping) onto `target`, leaving all
    /// INI-local, save-lifecycle, and diagnostic fields on `target` completely untouched.
    [[nodiscard]] SettingsApplyDiff ApplyPortableSettingsPatch(
        SettingsData& target,
        const SettingsData& source) noexcept;

    /// Resets ONLY portable fields on `target` to `SettingsData{}` defaults, preserving all
    /// INI-local, save-lifecycle, and diagnostic fields.
    [[nodiscard]] SettingsApplyDiff ResetPortableSettingsToDefaults(SettingsData& target) noexcept;

    /// Counts how many portable settings (plus ESP global-backed settings) differ between `a` and `b`.
    /// Uses a 1e-4 float tolerance to match JSON preset float rounding.
    [[nodiscard]] std::size_t CountPortableSettingDifferences(
        const SettingsData& a,
        const SettingsData& b,
        const PortableGlobalSettings& ga = {},
        const PortableGlobalSettings& gb = {}) noexcept;

}  // namespace MARAS::State
