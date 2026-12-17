#pragma once

#include "RE/Skyrim.h"
#include "maras/domain/lineage/ChildQuestProtectionRules.h"
#include "maras/state/WorldState.h"

#include <string>
#include <vector>

namespace MARAS::Engine {

    struct ChildQuestProtectionPolicy {
        bool allowAdoptFjotraAfterQuest{ false };
        bool protectChildrenInModdedQuests{ true };
        const State::LineageTable* lineage{ nullptr };

        [[nodiscard]] static ChildQuestProtectionPolicy FromSnapshot(
            const State::WorldStateSnapshot* snap) noexcept {
            ChildQuestProtectionPolicy policy{};
            if (snap) {
                if (snap->settings) {
                    policy.allowAdoptFjotraAfterQuest = snap->settings->allowAdoptFjotraAfterQuest;
                    policy.protectChildrenInModdedQuests = snap->settings->protectChildrenInModdedQuests;
                }
                if (snap->lineage) {
                    policy.lineage = snap->lineage.get();
                }
            }
            return policy;
        }
    };

    struct ChildQuestProtectionStatus {
        Domain::Lineage::ChildQuestProtectionResult effective{};
        Domain::Lineage::ChildQuestProtectionResult underlying{};
        bool isManuallyUnblocked{ false };
    };

    struct ProtectedChildSummary {
        RE::FormID formId{ 0 };
        std::string name{};
        std::string pluginName{};
        std::string questCode{};
        std::string reason{};
        std::string activeQuestKey{};
        std::string activeQuestLabel{};
        bool isPermanent{ false };
        bool canIgnoreQuest{ false };
    };

    struct UnblockedChildSummary {
        RE::FormID formId{ 0 };
        std::string name{};
        std::string pluginName{};
        std::string underlyingReason{};
        bool isPermanent{ false };
    };

    struct IgnoredModQuestSummary {
        std::string questKey{};
        std::string label{};
    };

    struct ChildQuestProtectionOverview {
        std::vector<ProtectedChildSummary> protectedChildren{};
        std::vector<UnblockedChildSummary> unblockedChildren{};
        std::vector<IgnoredModQuestSummary> ignoredQuests{};
    };

    /**
     * Captures the live completion/running snapshot of cached vanilla child-related quests.
     */
    [[nodiscard]] Domain::Lineage::ChildQuestStateSnapshot CaptureChildQuestStateSnapshot(
        bool allowAdoptFjotraAfterQuest,
        bool protectChildrenInModdedQuests = true);

    /**
     * Evaluates both effective protection (honoring manual per-child unblock, per-quest ignores,
     * and already-adopted player-child exemptions for heuristic mod quests) and the underlying rule.
     */
    [[nodiscard]] ChildQuestProtectionStatus InspectChildQuestProtectionStatus(
        RE::FormID childFormId,
        const ChildQuestProtectionPolicy& policy);

    /**
     * Convenience helper returning the effective protection result for a child FormID.
     */
    [[nodiscard]] Domain::Lineage::ChildQuestProtectionResult InspectChildQuestProtection(
        RE::FormID childFormId,
        const ChildQuestProtectionPolicy& policy);

    /**
     * Formats a localized player-facing reason string for a ChildQuestProtectionResult via LocalizationService.
     */
    [[nodiscard]] std::string LocalizeChildQuestProtectionReason(
        const Domain::Lineage::ChildQuestProtectionResult& result);

    /**
     * Enumerates all living indexed quest-protected children plus manually unblocked children
     * and user-ignored external mod quests for the Dashboard Settings panel.
     */
    [[nodiscard]] ChildQuestProtectionOverview CollectChildQuestProtectionOverview(
        const ChildQuestProtectionPolicy& policy);

}  // namespace MARAS::Engine
