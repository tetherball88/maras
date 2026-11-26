#pragma once

#include "maras/state/SessionEpoch.h"

#include <atomic>
#include <mutex>

namespace MARAS::App {

    /**
     * Layer 4 coordinator managing first-load welcome intro modal scheduling and dismissal.
     * Waits a short post-load delay once the player has normal gameplay control (outside
     * loading/chargen/menus) before showing the welcome modal via IModalGateway.
     */
    class OnboardingCoordinator {
    public:
        static OnboardingCoordinator& GetSingleton();

        OnboardingCoordinator(const OnboardingCoordinator&) = delete;
        OnboardingCoordinator& operator=(const OnboardingCoordinator&) = delete;
        OnboardingCoordinator(OnboardingCoordinator&&) = delete;
        OnboardingCoordinator& operator=(OnboardingCoordinator&&) = delete;

        void SchedulePostLoadCheck() noexcept;
        void Revert() noexcept;

        /// Called on the main thread from AppLifecycleCoordinator::OnPollingFastTick.
        void Tick(float deltaSeconds);

        /// Displays the welcome intro modal immediately (main thread).
        void ShowIntroModal();

    private:
        OnboardingCoordinator() = default;
        ~OnboardingCoordinator() = default;

        [[nodiscard]] static bool IsGameplayReadyForIntroModal();

        std::mutex mutex_{};
        bool pendingCheck_{ false };
        float pendingDelaySeconds_{ 0.0f };
        State::SessionEpoch pendingEpoch_{ 0 };
        std::atomic<bool> hasPendingFastPath_{ false };
    };

}  // namespace MARAS::App
