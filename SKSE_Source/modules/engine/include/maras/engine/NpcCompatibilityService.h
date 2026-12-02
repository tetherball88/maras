#pragma once

#include "maras/domain/relationships/NpcCompatibilityRules.h"
#include "maras/engine/DialogueExpansionScanner.h"
#include "maras/engine/JsonOverrideLoader.h"

#include <RE/Skyrim.h>

#include <filesystem>
#include <functional>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace MARAS::Engine {

    struct CompatibilityAutoSettings {
        bool autoCustomVoiceGreetings{ false };
        bool autoDialogueExpansionGreetings{ true };
    };

    struct UserNpcCompatibilityEntry {
        std::string canonicalFormKey{};
        std::string displayNameHint{};
        Domain::Relationships::TriStateOverride ignoreInitialDialogue{ Domain::Relationships::TriStateOverride::Inherit };
        Domain::Relationships::TriStateOverride ignoreProposal{ Domain::Relationships::TriStateOverride::Inherit };
        Domain::Relationships::TriStateOverride useNpcVoiceInMisc{ Domain::Relationships::TriStateOverride::Inherit };

        [[nodiscard]] bool IsAllInherit() const noexcept {
            return ignoreInitialDialogue == Domain::Relationships::TriStateOverride::Inherit &&
                   ignoreProposal == Domain::Relationships::TriStateOverride::Inherit &&
                   useNpcVoiceInMisc == Domain::Relationships::TriStateOverride::Inherit;
        }
    };

    struct NpcCompatibilityResolvedView {
        RE::FormID refFormID{ 0 };
        RE::FormID baseFormID{ 0 };
        std::string canonicalFormKey{};
        std::string displayName{};
        std::string originPlugin{};
        std::string voiceTypeEditorId{};
        std::string voiceTypePlugin{};
        bool isCustomVoice{ false };
        bool hasDialogueExpansion{ false };
        std::string dialogueExpansionPlugin{};
        std::uint32_t dialogueExpansionLineCount{ 0 };
        std::string patchSourceFile{};
        bool hasExternalSpidBaseline{ false };
        Domain::Relationships::EffectiveNpcCompatibility effective{};
    };

    /// Manages global NPC compatibility rules (`userNpcCompatibility.json`), SPID/ESP keyword baselines,
    /// `spousesTypes/*.json` compatibility flags, auto-detection integration, and live `RE::TESNPC` keyword sync.
    class NpcCompatibilityService {
    public:
        static NpcCompatibilityService& GetSingleton();

        static constexpr std::string_view kUserConfigRelativePath =
            "Data/SKSE/Plugins/MARAS/userNpcCompatibility.json";

        /// Captures external SPID/ESP keyword baselines, ingests `spousesTypes` compatibility flags,
        /// and loads `userNpcCompatibility.json`. Called once at `kDataLoaded` after `DialogueExpansionScanner`.
        void InitializeAtDataLoaded(const OverrideMap& spouseTypeOverrides);

        /// Resolves canonical `"__formData|<Plugin>|0x<LocalHexID>"` for a base `TESNPC` form.
        [[nodiscard]] static std::string BuildCanonicalBaseFormKey(RE::FormID baseFormID);

        /// Resolves `npcOrBaseId` (placed Actor RefID or TESNPC BaseID) to its `TESNPC` BaseFormID.
        [[nodiscard]] static RE::FormID ResolveBaseFormID(RE::FormID npcOrBaseId);

        [[nodiscard]] CompatibilityAutoSettings GetAutoSettings() const;
        bool SetAutoSetting(std::string_view key, bool enabled);

        [[nodiscard]] bool IsQuestRuleDisabled(std::string_view ruleKey) const;
        bool SetQuestRuleEnabled(const std::string& ruleKey, bool enabled);

        bool SetNpcFlagOverride(
            RE::FormID npcOrBaseId,
            std::string_view flagName,
            Domain::Relationships::TriStateOverride value);
        bool ResetNpcOverrides(RE::FormID npcOrBaseId);

        /// Resolves effective compatibility state for `npcOrBaseId` given whether this save has reached
        /// Player <-> NPC marriage lifecycle (`Engaged`/`Married`/`Divorced`/`Jilted`).
        [[nodiscard]] NpcCompatibilityResolvedView ResolveNpcView(
            RE::FormID npcOrBaseId,
            bool hasReachedPlayerMarriageLifecycle) const;

        [[nodiscard]] bool IsProposalIgnored(
            RE::FormID npcOrBaseId,
            bool hasReachedPlayerMarriageLifecycle) const;

        /// Returns all BaseFormIDs currently managed by auto-detection, SPID, patches, or user overrides.
        [[nodiscard]] std::vector<RE::FormID> GetAllManagedBaseIds() const;

        /// Applies `0xC0A`, `0xC0B`, `0xC20` onto a single `TESNPC` base form on the main thread.
        void ApplyKeywordsOnMainThread(
            RE::FormID baseFormID,
            const Domain::Relationships::EffectiveNpcCompatibility& effective) const;

        /// Re-reconciles all managed `TESNPC` keywords on `kPostLoadGame`/`kNewGame` so save switching
        /// never leaks stripped `TTM_IgnoreProposal` keywords across saves.
        void ReconcileAllKeywordsOnLoad(
            const std::function<bool(RE::FormID /*baseId*/, RE::FormID /*refId*/)>& hasReachedMarriageFn) const;

        bool SaveUserConfig() const;

    private:
        NpcCompatibilityService() = default;

        struct ExternalKeywordBaseline {
            bool ignoreInitialDialogue{ false };
            bool ignoreProposal{ false };
            bool useNpcVoiceInMisc{ false };

            [[nodiscard]] bool Any() const noexcept {
                return ignoreInitialDialogue || ignoreProposal || useNpcVoiceInMisc;
            }
        };

        struct PatchCompatibilityEntry {
            std::optional<bool> ignoreInitialDialogue{};
            std::optional<bool> ignoreProposal{};
            std::optional<bool> useNpcVoiceInMisc{};
            std::string sourceFile{};
        };

        void LoadUserConfigLocked();
        [[nodiscard]] Domain::Relationships::NpcCompatibilityInputs BuildInputsLocked(
            RE::FormID baseFormID,
            bool hasReachedPlayerMarriageLifecycle) const;
        [[nodiscard]] bool SaveUserConfigLocked() const;

        mutable std::shared_mutex mutex_;
        bool initialized_{ false };
        CompatibilityAutoSettings autoSettings_{};
        std::unordered_map<RE::FormID, ExternalKeywordBaseline> externalBaseline_;
        std::unordered_map<RE::FormID, PatchCompatibilityEntry> patchEntries_;
        // Keyed by canonical "__formData|Plugin|0xLocalHex" so rules for unloaded plugins survive intact on save
        std::unordered_map<std::string, UserNpcCompatibilityEntry> userOverridesByKey_;
        std::unordered_map<RE::FormID, std::string> baseIdToUserKey_;
        std::unordered_set<std::string> disabledQuestRules_;
    };

}  // namespace MARAS::Engine
