#pragma once

#include <RE/Skyrim.h>
#include <nlohmann/json.hpp>

#include <string>

namespace MARAS::Bridge::Ui {

    /// Dedicated UI bridge for child quest-protection settings overview, per-child protection metadata,
    /// and manual unblock / ignore-quest actions.
    class ChildQuestProtectionBridge {
    public:
        /// Populates `questProtectedChildren`, `unblockedChildren`, and `ignoredProtectionQuests`
        /// on the Settings payload.
        static void AppendSettingsProtectionFields(nlohmann::json& settingsJson);

        /// Populates `blockedFromAdoptionReason`, `blockedFromAdoptionIsPermanent`,
        /// `blockedFromAdoptionQuestKey`, `blockedFromAdoptionQuestLabel`,
        /// `questProtectionOverridden`, and `questProtectionUnderlyingReason` on a child object.
        static void AppendChildProtectionFields(nlohmann::json& childJson, RE::FormID childId);

        /// Returns true if `actionType` was a child quest-protection override action and was handled.
        static bool HandleAction(
            const std::string& actionType,
            const nlohmann::json& payload,
            RE::FormID activeDetailNpcId);
    };

}  // namespace MARAS::Bridge::Ui
