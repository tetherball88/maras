#include "maras/bridge_ui/SettingsPresetBridge.h"

#include "maras/app/SettingsPresetService.h"
#include "maras/bridge_ui/UIDataBridge.h"
#include "maras/bridge_ui/UIManager.h"
#include "maras/engine/EngineLogging.h"

namespace MARAS::Bridge::Ui {

    namespace {

        [[nodiscard]] std::string DumpJsonSafe(const nlohmann::json& j) {
            return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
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

        [[nodiscard]] nlohmann::json SerializePresetResult(const MARAS::App::SettingsPresetResult& res) {
            nlohmann::json j = nlohmann::json::object();
            j["success"] = res.success;
            j["operation"] = res.operation;
            j["presetId"] = res.presetId;
            j["presetName"] = res.presetName;
            j["filePath"] = res.filePath;
            j["appliedCount"] = res.appliedCount;
            j["ignoredKeys"] = res.ignoredKeys;
            j["alreadyExists"] = res.alreadyExists;
            j["error"] = res.error;
            return j;
        }

        void SendResultToUi(const MARAS::App::SettingsPresetResult& res) {
            if (!UIManager::GetSingleton().IsDomReady()) {
                return;
            }
            UIManager::GetSingleton().SendToUI("onSettingsPresetResult", DumpJsonSafe(SerializePresetResult(res)));
        }

        void RefreshUiAfterSettingsApplied(
            const MARAS::App::SettingsPresetResult& res,
            RE::FormID activeDetailNpcId) {
            if (res.autoPauseChanged && UIManager::GetSingleton().IsDashboardOpen()) {
                UIManager::GetSingleton().SetDashboardPaused(res.newAutoPause);
            }
            auto& bridge = UIDataBridge::GetSingleton();
            bridge.SendOverviewData();
            bridge.SendSettingsData();
            bridge.SendMatchmakingSettings();
            bridge.SendNPCList();
            bridge.SendPropertiesData();
            if (activeDetailNpcId != 0) {
                bridge.SendNPCDetail(activeDetailNpcId);
            }
        }

    }  // namespace

    void SettingsPresetBridge::SendPresetsListOnMainThread() {
        if (!UIManager::GetSingleton().IsDomReady()) {
            return;
        }
        auto& svc = MARAS::App::SettingsPresetService::GetSingleton();
        const auto presets = svc.ListPresets();

        nlohmann::json arr = nlohmann::json::array();
        for (const auto& p : presets) {
            nlohmann::json item = nlohmann::json::object();
            item["id"] = p.id;
            item["name"] = p.name;
            item["description"] = p.description;
            item["marasVersion"] = p.marasVersion;
            item["savedAt"] = p.savedAt;
            item["fileName"] = p.fileName;
            item["settingCount"] = p.settingCount;
            item["isDefaultForNewGames"] = p.isDefaultForNewGames;
            item["isApplied"] = p.isApplied;
            item["alteredCount"] = p.alteredCount;
            item["valid"] = p.valid;
            item["error"] = p.error;
            arr.push_back(std::move(item));
        }

        nlohmann::json payload = nlohmann::json::object();
        payload["presets"] = std::move(arr);
        payload["defaultPresetId"] = svc.GetDefaultNewGamePresetId();
        payload["appliedPresetId"] = svc.GetAppliedPresetId();
        payload["presetsDir"] = "Data/SKSE/Plugins/MARAS/presets";

        UIManager::GetSingleton().SendToUI("receiveSettingsPresets", DumpJsonSafe(payload));
    }

    bool SettingsPresetBridge::HandleAction(
        const std::string& actionType,
        const nlohmann::json& payload,
        RE::FormID activeDetailNpcId) {
        auto& svc = MARAS::App::SettingsPresetService::GetSingleton();

        if (actionType == "listSettingsPresets") {
            SendPresetsListOnMainThread();
            return true;
        }

        if (actionType == "exportSettingsPreset") {
            const std::string name = GetJsonString(payload, "name");
            const std::string description = GetJsonString(payload, "description");
            const bool overwrite = GetJsonBool(payload, "overwrite", false);
            const auto res = svc.ExportPreset(name, description, overwrite);
            SendResultToUi(res);
            if (res.success) {
                SendPresetsListOnMainThread();
            }
            return true;
        }

        if (actionType == "applySettingsPreset") {
            const std::string presetId = GetJsonString(payload, "presetId");
            const auto res = svc.ApplyPresetById(presetId);
            if (res.success) {
                RefreshUiAfterSettingsApplied(res, activeDetailNpcId);
                SendPresetsListOnMainThread();
            }
            SendResultToUi(res);
            return true;
        }

        if (actionType == "deleteSettingsPreset") {
            const std::string presetId = GetJsonString(payload, "presetId");
            const auto res = svc.DeletePreset(presetId);
            SendResultToUi(res);
            if (res.success) {
                SendPresetsListOnMainThread();
            }
            return true;
        }

        if (actionType == "setDefaultSettingsPreset") {
            const std::string presetId = GetJsonString(payload, "presetId");
            const auto res = svc.SetDefaultNewGamePreset(presetId);
            SendResultToUi(res);
            if (res.success) {
                SendPresetsListOnMainThread();
            }
            return true;
        }

        if (actionType == "copySettingsPreset") {
            const std::string presetId = GetJsonString(payload, "presetId");
            const auto res = svc.CopyPresetToClipboard(presetId);
            SendResultToUi(res);
            return true;
        }

        if (actionType == "readSettingsClipboard") {
            const auto preview = svc.ReadPresetFromClipboard();
            if (UIManager::GetSingleton().IsDomReady()) {
                nlohmann::json j = nlohmann::json::object();
                j["valid"] = preview.valid;
                j["name"] = preview.name;
                j["description"] = preview.description;
                j["marasVersion"] = preview.marasVersion;
                j["savedAt"] = preview.savedAt;
                j["settingCount"] = preview.settingCount;
                j["ignoredKeys"] = preview.ignoredKeys;
                j["rawJson"] = preview.rawJson;
                j["error"] = preview.error;
                UIManager::GetSingleton().SendToUI("receiveSettingsClipboardPreview", DumpJsonSafe(j));
            }
            return true;
        }

        if (actionType == "importSettingsJson") {
            const std::string rawJson = GetJsonString(payload, "rawJson");
            const std::string saveAsName = GetJsonString(payload, "saveAsName");
            const std::string description = GetJsonString(payload, "description");
            const bool saveToLibrary = GetJsonBool(payload, "saveToLibrary", true);
            const bool applyNow = GetJsonBool(payload, "applyNow", true);
            const bool overwrite = GetJsonBool(payload, "overwrite", false);

            const auto res = svc.ImportPresetFromJson(
                rawJson, saveAsName, description, saveToLibrary, applyNow, overwrite);
            if (res.success && applyNow) {
                RefreshUiAfterSettingsApplied(res, activeDetailNpcId);
            }
            SendResultToUi(res);
            if (res.success && (saveToLibrary || applyNow)) {
                SendPresetsListOnMainThread();
            }
            return true;
        }

        if (actionType == "resetSettingsToDefaults") {
            const auto res = svc.ResetToModDefaults();
            if (res.success) {
                RefreshUiAfterSettingsApplied(res, activeDetailNpcId);
                SendPresetsListOnMainThread();
            }
            SendResultToUi(res);
            return true;
        }

        return false;
    }

}  // namespace MARAS::Bridge::Ui
