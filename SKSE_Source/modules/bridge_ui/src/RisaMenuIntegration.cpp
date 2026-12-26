#include "maras/bridge_ui/RisaMenuIntegration.h"

#include "maras/app/SettingsCoordinator.h"
#include "maras/bridge_ui/UIManager.h"
#include "maras/engine/EngineLogging.h"
#include "maras/state/SettingsKeyParser.h"

#include <Windows.h>
#include <RisaMenuIntegrationAPI.h>

#include <atomic>
#include <cstdint>
#include <string>

namespace MARAS::Bridge::Ui {

    namespace {

        constexpr const char* kRisaMenuId = "tetherball88.MARAS.Dashboard";
        constexpr const char* kRisaDisplayName = "M.A.R.A.S.";
        constexpr std::uint32_t kRisaIconCodepoint = 0xE4E1u;

        [[nodiscard]] const char* RegistrationResultToString(
            RisaMenuIntegrationAPI::RegistrationResult result) noexcept {
            switch (result) {
                case RisaMenuIntegrationAPI::Registration_Success:
                    return "Success";
                case RisaMenuIntegrationAPI::Registration_InvalidArgument:
                    return "InvalidArgument";
                case RisaMenuIntegrationAPI::Registration_IncompatibleVersion:
                    return "IncompatibleVersion";
                case RisaMenuIntegrationAPI::Registration_MissingRequiredCallback:
                    return "MissingRequiredCallback";
                case RisaMenuIntegrationAPI::Registration_InvalidId:
                    return "InvalidId";
                case RisaMenuIntegrationAPI::Registration_DuplicateId:
                    return "DuplicateId";
                case RisaMenuIntegrationAPI::Registration_CapacityReached:
                    return "CapacityReached";
                case RisaMenuIntegrationAPI::Registration_NotFound:
                    return "NotFound";
                default:
                    return "Unknown";
            }
        }

        std::atomic<bool> g_risaRegistrationAttempted{ false };

    }  // namespace

    void RegisterWithRisaMenu() {
        if (g_risaRegistrationAttempted.exchange(true, std::memory_order_acq_rel)) {
            return;
        }

        const HMODULE risaModule = ::GetModuleHandleW(L"RisaAllInOneMenu.dll");
        if (!risaModule) {
            return;
        }

        if (!::GetModuleHandleW(L"Magelight.dll")) {
            MARAS_LOG_INFO(
                "[RisaMenuIntegration] RisaAllInOneMenu.dll detected, but Magelight.dll is absent; skipping menu registration");
            return;
        }

        const auto getApi = reinterpret_cast<RisaMenuIntegrationAPI::GetInterfaceFn>(
            ::GetProcAddress(risaModule, "RisaAllInOneMenu_GetIntegrationAPI"));
        if (!getApi) {
            MARAS_LOG_WARN(
                "[RisaMenuIntegration] RisaAllInOneMenu_GetIntegrationAPI export missing from RisaAllInOneMenu.dll");
            return;
        }

        std::uint32_t apiVersion = RisaMenuIntegrationAPI::kTypedInterfaceVersion;
        const RisaMenuIntegrationAPI::InterfaceV1* api = getApi(apiVersion);
        if (!api) {
            apiVersion = RisaMenuIntegrationAPI::kInterfaceVersion;
            api = getApi(apiVersion);
        }
        if (!api || !api->RegisterMenu) {
            MARAS_LOG_WARN("[RisaMenuIntegration] Risa integration API unavailable (v5/v1 returned null)");
            return;
        }

        std::string nativeHotkeyLabel = "Alt + B";
        if (const auto settingsSnap = App::SettingsCoordinator::GetSingleton().Snapshot()) {
            nativeHotkeyLabel = State::FormatKeyCombo(*settingsSnap);
        }

        RisaMenuIntegrationAPI::MenuRegistrationV1 menu{};
        menu.menuId = kRisaMenuId;
        menu.displayName = kRisaDisplayName;
        menu.iconCodepoint = kRisaIconCodepoint;
        menu.nativeHotkeyLabel = nativeHotkeyLabel.c_str();
        menu.context = nullptr;
        menu.OpenMenu = [](void*) -> bool {
            return UIManager::GetSingleton().TryOpenFromExternalMenu();
        };
        menu.CloseMenu = [](void*) {
            UIManager::GetSingleton().RequestHideFromExternalMenu();
        };
        menu.IsMenuOpen = [](void*) -> bool {
            const auto& ui = UIManager::GetSingleton();
            return ui.IsVisible() && !ui.IsRenderDead();
        };
        menu.SetHotkeyEnabled = [](void*, bool enabled) {
            UIManager::GetSingleton().SetNativeHotkeyEnabled(enabled);
        };

        const auto result = api->RegisterMenu(&menu);
        if (result == RisaMenuIntegrationAPI::Registration_Success) {
            MARAS_LOG_INFO(
                "[RisaMenuIntegration] Registered '{}' (id='{}', apiV={}, icon=0x{:04X}, nativeHotkey='{}')",
                kRisaDisplayName,
                kRisaMenuId,
                apiVersion,
                kRisaIconCodepoint,
                nativeHotkeyLabel);
        } else {
            MARAS_LOG_WARN(
                "[RisaMenuIntegration] RegisterMenu failed for '{}' (result={} [{}])",
                kRisaMenuId,
                RegistrationResultToString(result),
                static_cast<std::uint32_t>(result));
        }
    }

}  // namespace MARAS::Bridge::Ui
