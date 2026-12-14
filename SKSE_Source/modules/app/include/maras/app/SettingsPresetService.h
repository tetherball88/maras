#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace MARAS::App {

    struct SettingsPresetSummary {
        std::string id;
        std::string name;
        std::string description;
        std::string marasVersion;
        std::string savedAt;
        std::string fileName;
        std::size_t settingCount{ 0 };
        bool isDefaultForNewGames{ false };
        bool isApplied{ false };
        std::size_t alteredCount{ 0 };
        bool valid{ true };
        std::string error;
    };

    struct SettingsClipboardPreview {
        bool valid{ false };
        std::string name;
        std::string description;
        std::string marasVersion;
        std::string savedAt;
        std::size_t settingCount{ 0 };
        std::size_t ignoredKeys{ 0 };
        std::string rawJson;
        std::string error;
    };

    struct SettingsPresetResult {
        bool success{ false };
        std::string operation;
        std::string presetId;
        std::string presetName;
        std::string filePath;
        std::size_t appliedCount{ 0 };
        std::size_t ignoredKeys{ 0 };
        bool alreadyExists{ false };
        bool autoPauseChanged{ false };
        bool newAutoPause{ false };
        std::string error;
    };

    /**
     * Layer 4 application coordinator for named portable settings presets.
     * Owns filesystem persistence under Data/SKSE/Plugins/MARAS/presets/,
     * Windows clipboard JSON sharing, MARAS.ini [Presets] DefaultNewGamePreset,
     * and atomic batch settings application with engine side-effect convergence.
     */
    class SettingsPresetService {
    public:
        static SettingsPresetService& GetSingleton();

        SettingsPresetService(const SettingsPresetService&) = delete;
        SettingsPresetService& operator=(const SettingsPresetService&) = delete;
        SettingsPresetService(SettingsPresetService&&) = delete;
        SettingsPresetService& operator=(SettingsPresetService&&) = delete;

        [[nodiscard]] std::filesystem::path GetPresetsDirectory() const;
        [[nodiscard]] std::string GetDefaultNewGamePresetId() const;
        [[nodiscard]] std::string GetAppliedPresetId() const;
        [[nodiscard]] std::vector<SettingsPresetSummary> ListPresets() const;

        [[nodiscard]] SettingsPresetResult ExportPreset(
            std::string_view name,
            std::string_view description,
            bool overwrite);

        [[nodiscard]] SettingsPresetResult ApplyPresetById(std::string_view presetId);

        [[nodiscard]] SettingsPresetResult DeletePreset(std::string_view presetId);

        [[nodiscard]] SettingsPresetResult SetDefaultNewGamePreset(std::string_view presetId);

        [[nodiscard]] SettingsPresetResult CopyPresetToClipboard(std::string_view presetId);

        [[nodiscard]] SettingsClipboardPreview ReadPresetFromClipboard() const;

        [[nodiscard]] SettingsPresetResult ImportPresetFromJson(
            std::string_view rawJson,
            std::string_view saveAsName,
            std::string_view description,
            bool saveToLibrary,
            bool applyNow,
            bool overwrite);

        [[nodiscard]] SettingsPresetResult ResetToModDefaults();

        /// Called during ConvergePostLoadState when no prior co-save exists.
        /// Returns true if a pinned default preset was found and applied cleanly.
        bool ApplyDefaultNewGamePresetIfConfigured();

    private:
        SettingsPresetService() = default;
        ~SettingsPresetService() = default;
    };

}  // namespace MARAS::App
