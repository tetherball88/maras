#pragma once

#include "RE/Skyrim.h"
#include "maras/domain/lineage/ChildQuestProtectionRules.h"

#include <string>
#include <vector>

namespace MARAS::Engine {

    struct ProtectedChildSummary {
        RE::FormID formId{ 0 };
        std::string name{};
        std::string pluginName{};
        std::string questCode{};
        std::string reason{};
        bool isPermanent{ false };
    };

    /**
     * Captures the live completion/running snapshot of cached vanilla child-related quests.
     */
    [[nodiscard]] Domain::Lineage::ChildQuestStateSnapshot CaptureChildQuestStateSnapshot(
        bool allowAdoptFjotraAfterQuest);

    /**
     * Evaluates whether a specific child FormID (placed ref or base NPC, loaded or unloaded)
     * is currently protected by a vanilla quest rule or an active modded quest alias.
     */
    [[nodiscard]] Domain::Lineage::ChildQuestProtectionResult InspectChildQuestProtection(
        RE::FormID childFormId,
        bool allowAdoptFjotraAfterQuest);

    /**
     * Formats a localized player-facing reason string for a ChildQuestProtectionResult via LocalizationService.
     */
    [[nodiscard]] std::string LocalizeChildQuestProtectionReason(
        const Domain::Lineage::ChildQuestProtectionResult& result);

    /**
     * Enumerates all living indexed child NPCs currently protected by vanilla or modded quests
     * (sorted alphabetically by display name, then FormID).
     */
    [[nodiscard]] std::vector<ProtectedChildSummary> CollectAllQuestProtectedChildren(
        bool allowAdoptFjotraAfterQuest);

}  // namespace MARAS::Engine
