#pragma once

#include <RE/Skyrim.h>
#include <nlohmann/json.hpp>

#include <string>

namespace MARAS::Bridge::Ui {

    /// Dedicated UI bridge handler for named Settings Presets actions.
    /// Keeps preset JSON marshalling and clipboard/file workflows cleanly decoupled from UIDataBridge.cpp.
    class SettingsPresetBridge {
    public:
        /// Returns true if `actionType` was a settings preset action and was handled.
        static bool HandleAction(
            const std::string& actionType,
            const nlohmann::json& payload,
            RE::FormID activeDetailNpcId);

        /// Pushes the current presets list (`receiveSettingsPresets`) to the UI on the main thread.
        static void SendPresetsListOnMainThread();
    };

}  // namespace MARAS::Bridge::Ui
