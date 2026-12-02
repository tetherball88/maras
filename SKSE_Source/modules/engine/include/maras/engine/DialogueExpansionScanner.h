#pragma once

#include <RE/Skyrim.h>

#include <cstdint>
#include <optional>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace MARAS::Engine {

    struct NpcVoiceExpansionInfo {
        RE::FormID baseFormID{ 0 };
        bool isCustomVoice{ false };
        std::string voiceTypeEditorId{};
        std::string voiceTypePlugin{};
        bool hasDialogueExpansion{ false };
        std::string dialogueExpansionPlugin{};
        std::uint32_t dialogueExpansionLineCount{ 0 };
    };

    /// Scans loaded `TESNPC` voice types and `HELL`/`GBYE` dialogue topics once at `kDataLoaded`
    /// to auto-detect custom-voiced NPCs and vanilla-voiced NPCs with NPC-specific dialogue expansions.
    class DialogueExpansionScanner {
    public:
        static DialogueExpansionScanner& GetSingleton();

        static constexpr std::uint32_t kMinDialogueExpansionLines = 3u;

        void ScanAtDataLoaded();

        [[nodiscard]] std::optional<NpcVoiceExpansionInfo> FindByBaseId(RE::FormID baseFormID) const;
        [[nodiscard]] std::vector<RE::FormID> GetAllDetectedBaseIds() const;

        [[nodiscard]] static bool IsBethesdaPlugin(std::string_view pluginName) noexcept;

    private:
        DialogueExpansionScanner() = default;

        mutable std::shared_mutex mutex_;
        std::unordered_map<RE::FormID, NpcVoiceExpansionInfo> byBaseId_;
    };

}  // namespace MARAS::Engine
