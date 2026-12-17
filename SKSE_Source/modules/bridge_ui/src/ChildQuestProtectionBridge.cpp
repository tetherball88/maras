#include "maras/bridge_ui/ChildQuestProtectionBridge.h"

#include "maras/app/LineageUseCases.h"
#include "maras/bridge_ui/UIDataBridge.h"
#include "maras/engine/ChildQuestProtectionInspector.h"
#include "maras/engine/EngineLogging.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldStore.h"

#include <charconv>
#include <format>

namespace MARAS::Bridge::Ui {

    namespace {

        [[nodiscard]] std::string FormIDToHexString(RE::FormID id) {
            return std::format("{:08X}", id);
        }

        [[nodiscard]] RE::FormID ParseFormIDString(const std::string& str) {
            if (str.empty()) {
                return 0;
            }
            std::string_view sv = str;
            if (sv.size() >= 2 && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X')) {
                sv.remove_prefix(2);
            }
            RE::FormID value = 0;
            const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), value, 16);
            if (ec != std::errc{} || ptr != sv.data() + sv.size()) {
                return 0;
            }
            return value;
        }

        [[nodiscard]] std::string GetJsonString(
            const nlohmann::json& obj,
            const char* key,
            const std::string& fallback = {}) {
            const auto it = obj.find(key);
            if (it != obj.end() && it->is_string()) {
                return it->get<std::string>();
            }
            return fallback;
        }

        [[nodiscard]] bool GetJsonBool(const nlohmann::json& obj, const char* key, bool fallback = false) {
            const auto it = obj.find(key);
            if (it != obj.end() && it->is_boolean()) {
                return it->get<bool>();
            }
            return fallback;
        }

        void RefreshUiAfterProtectionChange(RE::FormID targetChildId, RE::FormID activeDetailNpcId) {
            auto& bridge = UIDataBridge::GetSingleton();
            bridge.SendOverviewData();
            bridge.SendSettingsData();
            if (activeDetailNpcId != 0) {
                bridge.SendNPCDetail(activeDetailNpcId);
            } else if (targetChildId != 0) {
                bridge.SendNPCDetail(targetChildId);
            }
        }

    }  // namespace

    void ChildQuestProtectionBridge::AppendSettingsProtectionFields(nlohmann::json& settingsJson) {
        const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
        const auto policy = MARAS::Engine::ChildQuestProtectionPolicy::FromSnapshot(worldSnap.get());
        const auto overview = MARAS::Engine::CollectChildQuestProtectionOverview(policy);

        nlohmann::json protectedArr = nlohmann::json::array();
        for (const auto& item : overview.protectedChildren) {
            nlohmann::json entry;
            entry["formId"] = FormIDToHexString(item.formId);
            entry["name"] = item.name;
            entry["pluginName"] = item.pluginName;
            entry["questCode"] = item.questCode;
            entry["reason"] = item.reason;
            entry["isPermanent"] = item.isPermanent;
            entry["canIgnoreQuest"] = item.canIgnoreQuest;
            if (!item.activeQuestKey.empty()) {
                entry["activeQuestKey"] = item.activeQuestKey;
            }
            if (!item.activeQuestLabel.empty()) {
                entry["activeQuestLabel"] = item.activeQuestLabel;
            }
            protectedArr.push_back(std::move(entry));
        }
        settingsJson["questProtectedChildren"] = std::move(protectedArr);

        nlohmann::json unblockedArr = nlohmann::json::array();
        for (const auto& item : overview.unblockedChildren) {
            nlohmann::json entry;
            entry["formId"] = FormIDToHexString(item.formId);
            entry["name"] = item.name;
            entry["pluginName"] = item.pluginName;
            entry["underlyingReason"] = item.underlyingReason;
            entry["isPermanent"] = item.isPermanent;
            unblockedArr.push_back(std::move(entry));
        }
        settingsJson["unblockedChildren"] = std::move(unblockedArr);

        nlohmann::json ignoredQuestsArr = nlohmann::json::array();
        for (const auto& item : overview.ignoredQuests) {
            nlohmann::json entry;
            entry["questKey"] = item.questKey;
            entry["label"] = item.label;
            ignoredQuestsArr.push_back(std::move(entry));
        }
        settingsJson["ignoredProtectionQuests"] = std::move(ignoredQuestsArr);
    }

    void ChildQuestProtectionBridge::AppendChildProtectionFields(nlohmann::json& childJson, RE::FormID childId) {
        if (childId == 0 || MARAS::Foundation::IsSyntheticChildRawId(childId)) {
            return;
        }
        const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
        const auto policy = MARAS::Engine::ChildQuestProtectionPolicy::FromSnapshot(worldSnap.get());
        const auto status = MARAS::Engine::InspectChildQuestProtectionStatus(childId, policy);

        if (status.effective.isProtected) {
            childJson["blockedFromAdoptionReason"] =
                MARAS::Engine::LocalizeChildQuestProtectionReason(status.effective);
            childJson["blockedFromAdoptionIsPermanent"] = status.effective.isPermanent;
            if (status.effective.code == MARAS::Domain::Lineage::ChildQuestProtectionReasonCode::ActiveModQuest &&
                !status.effective.activeQuestKey.empty()) {
                childJson["blockedFromAdoptionQuestKey"] = status.effective.activeQuestKey;
                childJson["blockedFromAdoptionQuestLabel"] = status.effective.activeQuestLabel;
            }
        }
        if (status.isManuallyUnblocked) {
            childJson["questProtectionOverridden"] = true;
            if (status.underlying.isProtected) {
                childJson["questProtectionUnderlyingReason"] =
                    MARAS::Engine::LocalizeChildQuestProtectionReason(status.underlying);
            }
        }
    }

    bool ChildQuestProtectionBridge::HandleAction(
        const std::string& actionType,
        const nlohmann::json& payload,
        RE::FormID activeDetailNpcId) {
        if (actionType == "setChildQuestProtectionUnblocked") {
            const RE::FormID childId = ParseFormIDString(GetJsonString(payload, "childId"));
            const bool unblocked = GetJsonBool(payload, "unblocked", false);
            if (childId == 0) {
                MARAS_LOG_WARN("[ChildQuestProtectionBridge] setChildQuestProtectionUnblocked missing valid childId");
                return true;
            }
            (void)MARAS::App::LineageUseCases::GetSingleton().SetChildQuestProtectionUnblocked(childId, unblocked);
            RefreshUiAfterProtectionChange(childId, activeDetailNpcId);
            return true;
        }

        if (actionType == "setModQuestProtectionIgnored") {
            const std::string questKey = GetJsonString(payload, "questKey");
            const std::string questLabel = GetJsonString(payload, "questLabel");
            const bool ignored = GetJsonBool(payload, "ignored", false);
            if (questKey.empty()) {
                MARAS_LOG_WARN("[ChildQuestProtectionBridge] setModQuestProtectionIgnored missing questKey");
                return true;
            }
            (void)MARAS::App::LineageUseCases::GetSingleton().SetModQuestIgnoredForChildProtection(
                questKey, questLabel, ignored);
            RefreshUiAfterProtectionChange(0, activeDetailNpcId);
            return true;
        }

        return false;
    }

}  // namespace MARAS::Bridge::Ui
