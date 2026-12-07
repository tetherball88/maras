#pragma once

#include "maras/domain/relationships/NpcCompatibilityRules.h"
#include "maras/engine/NpcCompatibilityService.h"
#include "maras/engine/QuestEventHandler.h"
#include "maras/state/WorldState.h"

#include <RE/Skyrim.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace MARAS::App {

    struct CompletedCustomMarriageCandidate {
        RE::FormID questFormID{ 0 };
        std::uint16_t stage{ 0 };
        bool isGlobalTrigger{ false };
        RE::FormID globalFormID{ 0 };
        RE::FormID npcRefID{ 0 };
        RE::FormID npcBaseID{ 0 };
        std::string npcName{};
        std::string pluginName{};
        std::string questName{};
        std::string ruleKey{};
        QuestCommand command{};
    };

    /// Application-layer coordinator for automated NPC compatibility, global user overrides
    /// (`userNpcCompatibility.json`), live keyword/faction reconciliation, and retroactive custom marriage sync.
    class NpcCompatibilityCoordinator {
    public:
        static NpcCompatibilityCoordinator& GetSingleton();

        /// Returns true if MARAS engagement proposals with Player are currently blocked for `npcId`
        /// (always false once the NPC has reached Engaged/Married/Divorced/Jilted with Player in this save).
        [[nodiscard]] bool IsProposalIgnoredForPlayer(
            RE::FormID npcId,
            const State::WorldStateSnapshot& snap) const;
        [[nodiscard]] bool IsProposalIgnoredForPlayer(RE::FormID npcId) const;

        /// Resolves effective compatibility state + metadata for `npcOrBaseId` against the current save.
        [[nodiscard]] Engine::NpcCompatibilityResolvedView ResolveNpcView(RE::FormID npcOrBaseId) const;

        /// Re-reconciles `0xC0A`/`0xC0B`/`0xC20` keywords across all managed `TESNPC` forms against the loaded save.
        void ReconcileAllKeywordsOnLoad() const;

        /// Updates a global auto-detection toggle, persists `userNpcCompatibility.json`, reconciles keywords, and refreshes UI.
        bool SetAutoSetting(std::string_view key, bool enabled);

        /// Updates a tri-state flag override for `npcOrBaseId`, persists globally, reconciles keywords/factions, and refreshes UI.
        bool SetNpcFlagOverride(
            RE::FormID npcOrBaseId,
            std::string_view flagName,
            Domain::Relationships::TriStateOverride value);

        /// Resets all user overrides for `npcOrBaseId` back to Inherit, persists globally, reconciles, and refreshes UI.
        bool ResetNpcOverrides(RE::FormID npcOrBaseId);

        /// Enables or disables a quest-event rule globally, persists `userNpcCompatibility.json`, and refreshes UI.
        bool SetQuestRuleEnabled(const std::string& ruleKey, bool enabled);

        /// Finds enabled custom-marriage quest rules whose target stage is already completed in the loaded save
        /// and whose target NPC has never been Married/Divorced/Jilted with the Player.
        [[nodiscard]] std::vector<CompletedCustomMarriageCandidate> CollectCompletedCustomMarriages(
            bool includeDisabled = false) const;

        /// Retroactively promotes already-completed custom marriage quests on mid-save load (never re-marries divorced NPCs).
        std::size_t SyncCompletedCustomMarriagesOnLoad();

        /// Live evaluation of `onGlobal` custom marriage triggers (e.g. on dialogue close), without suppressing memories.
        std::size_t SyncTriggeredGlobalMarriagesLive();

        /// Manually syncs a completed quest event stage from the Dashboard Patches tab.
        bool SyncQuestEventNow(RE::FormID questFormID, std::uint16_t stage);

        /// Manually syncs satisfied `onGlobal` triggers for a quest from the Dashboard Patches tab.
        bool SyncGlobalQuestEventNow(RE::FormID questFormID);

    private:
        NpcCompatibilityCoordinator() = default;
    };

}  // namespace MARAS::App
