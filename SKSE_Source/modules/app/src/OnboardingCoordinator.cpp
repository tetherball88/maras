#include "maras/app/OnboardingCoordinator.h"

#include "RE/Skyrim.h"
#include "maras/app/AppContext.h"
#include "maras/app/ModalTypes.h"
#include "maras/app/SettingsCoordinator.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/TaskDispatcher.h"

#include <algorithm>
#include <nlohmann/json.hpp>

namespace MARAS::App {

    namespace {

        // Post-load delay (in seconds of active gameplay) so the intro modal never pops
        // immediately as the black loading screen fades out.
        constexpr float kIntroPostLoadDelaySeconds = 4.5f;

    }  // namespace

    OnboardingCoordinator& OnboardingCoordinator::GetSingleton() {
        static OnboardingCoordinator instance;
        return instance;
    }

    void OnboardingCoordinator::SchedulePostLoadCheck() noexcept {
        std::lock_guard lock(mutex_);
        pendingCheck_ = true;
        pendingDelaySeconds_ = kIntroPostLoadDelaySeconds;
        pendingEpoch_ = State::GetSessionEpoch();
        hasPendingFastPath_.store(true, std::memory_order_release);
    }

    void OnboardingCoordinator::Revert() noexcept {
        std::lock_guard lock(mutex_);
        pendingCheck_ = false;
        pendingDelaySeconds_ = 0.0f;
        pendingEpoch_ = 0;
        hasPendingFastPath_.store(false, std::memory_order_release);
    }

    bool OnboardingCoordinator::IsGameplayReadyForIntroModal() {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || !player->GetParentCell()) {
            return false;
        }
        auto* ui = RE::UI::GetSingleton();
        if (!ui) {
            return false;
        }
        if (ui->IsMenuOpen(RE::MainMenu::MENU_NAME) ||
            ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) ||
            ui->IsMenuOpen(RE::RaceSexMenu::MENU_NAME) ||
            ui->IsMenuOpen(RE::FaderMenu::MENU_NAME) ||
            ui->IsMenuOpen(RE::MessageBoxMenu::MENU_NAME) ||
            ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) ||
            ui->IsMenuOpen(RE::BookMenu::MENU_NAME) ||
            ui->IsMenuOpen(RE::Console::MENU_NAME) ||
            ui->IsMenuOpen(RE::MistMenu::MENU_NAME) ||
            ui->IsMenuOpen(RE::JournalMenu::MENU_NAME) ||
            ui->IsMenuOpen("TextInputMenu")) {
            return false;
        }
        if (GetModalGateway().HasActiveModal() || GetUiBridgeGateway().IsDashboardVisible()) {
            return false;
        }
        return true;
    }

    void OnboardingCoordinator::Tick(float deltaSeconds) {
        if (!hasPendingFastPath_.load(std::memory_order_acquire)) {
            return;
        }

        const float clampedDelta = std::clamp(deltaSeconds, 0.0f, 2.0f);
        bool shouldTrigger = false;

        {
            std::lock_guard lock(mutex_);
            if (!pendingCheck_) {
                hasPendingFastPath_.store(false, std::memory_order_release);
                return;
            }
            if (!State::IsSessionEpochCurrent(pendingEpoch_)) {
                pendingCheck_ = false;
                pendingDelaySeconds_ = 0.0f;
                hasPendingFastPath_.store(false, std::memory_order_release);
                return;
            }

            // Early exit if already shown on this save or globally suppressed.
            const auto settings = SettingsCoordinator::GetSingleton().Snapshot();
            if (!settings || settings->introModalShown || settings->suppressIntroOnNewSaves) {
                pendingCheck_ = false;
                pendingDelaySeconds_ = 0.0f;
                hasPendingFastPath_.store(false, std::memory_order_release);
                return;
            }

            // Pause countdown while in loading screen, chargen, dialogue, or another menu.
            if (!IsGameplayReadyForIntroModal()) {
                return;
            }

            pendingDelaySeconds_ -= clampedDelta;
            if (pendingDelaySeconds_ <= 0.0f) {
                pendingCheck_ = false;
                pendingDelaySeconds_ = 0.0f;
                hasPendingFastPath_.store(false, std::memory_order_release);
                shouldTrigger = true;
            }
        }

        if (shouldTrigger) {
            ShowIntroModal();
        }
    }

    void OnboardingCoordinator::ShowIntroModal() {
        const auto settings = SettingsCoordinator::GetSingleton().Snapshot();
        if (!settings) {
            return;
        }

        auto& cache = FormCache::GetSingleton();
        const bool hasFmr = cache.HasFmr();
        const bool hasLegacyFertilityMode = cache.HasLegacyFertilityMode();
        const bool hasBeeingFemale = cache.HasBeeingFemale();
        const bool hasOStim = cache.HasOStim();
        const bool hasSexLab = cache.HasSexLab();
        const bool hasSkyrimNet = GetSkyrimNetGateway().IsAvailable();

        ModalRequest req{};
        req.modalType = "maras_welcome";
        req.title = "Welcome to M.A.R.A.S";
        req.subtitle = "Marriage, Affairs, Relationships, Ancestry & Society";
        req.tone = ModalTone::Default;
        req.size = ModalSize::Lg;
        req.defaultCancelButtonIndex = 1;

        req.buttons = {
            ModalButton::Make("open_dashboard_tour", "Open Dashboard & Start Tour", ModalButtonVariant::Primary),
            ModalButton::Make("got_it", "Got It", ModalButtonVariant::Secondary),
        };

        req.customData = nlohmann::json{
            { "toggleUIKey", settings->toggleUIKey },
            { "toggleUIModCtrl", settings->toggleUIModCtrl },
            { "toggleUIModShift", settings->toggleUIModShift },
            { "toggleUIModAlt", settings->toggleUIModAlt },
            { "hasSkyrimNet", hasSkyrimNet },
            { "hasFmr", hasFmr },
            { "hasLegacyFertilityMode", hasLegacyFertilityMode },
            { "hasBeeingFemale", hasBeeingFemale },
            { "hasOStim", hasOStim },
            { "hasSexLab", hasSexLab },
            { "suppressIntroDefault", settings->suppressIntroOnNewSaves },
        };

        const State::SessionEpoch expectedEpoch = State::GetSessionEpoch();
        MARAS_LOG_INFO("[OnboardingCoordinator] Showing first-load welcome modal (hasSkyrimNet={}, hasFmr={}, hasLegacyFM={}, hasBeeingFemale={})",
                       hasSkyrimNet, hasFmr, hasLegacyFertilityMode, hasBeeingFemale);

        GetModalGateway().ShowModal(
            std::move(req),
            [expectedEpoch](const ModalResponse& resp) {
                if (!State::IsSessionEpochCurrent(expectedEpoch) || resp.aborted) {
                    return;
                }

                auto& settingsCoord = SettingsCoordinator::GetSingleton();
                settingsCoord.SetIntroModalShownOnSave(true);

                if (resp.GetBool("suppressIntroOnNewSaves", false)) {
                    settingsCoord.SetSuppressIntroOnNewSaves(true);
                }

                MARAS_LOG_INFO("[OnboardingCoordinator] Welcome modal dismissed (button='{}', suppressOnNewSaves={})",
                               resp.buttonId, resp.GetBool("suppressIntroOnNewSaves", false));

                if (resp.buttonId == "open_dashboard_tour") {
                    settingsCoord.SetDashboardTourCompleted(false);
                    GetUiBridgeGateway().RunAfterFocusReleased([expectedEpoch]() {
                        if (!State::IsSessionEpochCurrent(expectedEpoch)) {
                            return;
                        }
                        GetUiBridgeGateway().ShowDashboard();
                    });
                }
            });
    }

}  // namespace MARAS::App
