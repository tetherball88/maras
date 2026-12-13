#pragma once

#include "RE/Skyrim.h"
#include "maras/app/ModalTypes.h"
#include "maras/domain/agency/FamilyLifecycleRules.h"
#include "maras/foundation/DomainEnums.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace MARAS::App {

    struct ManualChildCreationRequest {
        RE::FormID parentA{ 0 };
        RE::FormID parentB{ 0 };
        std::uint8_t gender{ 2 };  // 0 = Male, 1 = Female, 2 = Random
        Foundation::ChildStage stage{ Foundation::ChildStage::Unborn };
        std::string customName{};
        std::optional<bool> secretFromPartner{};
    };

    struct ManualChildCreationResult {
        bool success{ false };
        RE::FormID childId{ 0 };
        std::string childName{};
        std::string errorMessage{};
    };

    /**
     * Application-layer coordinator for:
     * 1. MARAS-native child auto-aging (Unborn -> Infant -> Child) when FMR/BF is not driving a child.
     * 2. Autonomous world family lifecycle scans (NPC couples conceiving & sending Stage 2 synthetic children
     *    to guild training, with SkyrimNet LLM prompt + deterministic non-SkyrimNet fallback).
     * 3. Manual biological child creation from the Dashboard UI ("Make a Child").
     */
    class FamilyLifecycleCoordinator {
    public:
        [[nodiscard]] static FamilyLifecycleCoordinator& GetSingleton();

        FamilyLifecycleCoordinator(const FamilyLifecycleCoordinator&) = delete;
        FamilyLifecycleCoordinator& operator=(const FamilyLifecycleCoordinator&) = delete;
        FamilyLifecycleCoordinator(FamilyLifecycleCoordinator&&) = delete;
        FamilyLifecycleCoordinator& operator=(FamilyLifecycleCoordinator&&) = delete;

        void ProcessNativeChildAutoAging(float currentGameDay);
        void TryScheduledFamilyLifecycle(float currentGameDay);
        bool RunManualFamilyLifecycleScan(bool autoApply = false);
        bool ApplyManualFamilySuggestionById(std::string_view suggestionId);
        bool ApplyManualFamilyBirth(
            RE::FormID motherId,
            RE::FormID fatherId,
            const std::string& reason = {});
        bool ApplyManualFamilyTraining(
            RE::FormID childId,
            std::int32_t trainingClassIndex,
            const std::string& reason = {});
        [[nodiscard]] ManualChildCreationResult CreateChildFromDashboard(const ManualChildCreationRequest& req);
        void Revert();

    private:
        FamilyLifecycleCoordinator() = default;
        ~FamilyLifecycleCoordinator() = default;

        void RunFamilyLifecycleScanImpl(float currentGameDay, bool autoApply, bool updateScheduleCooldown);
        void ClearScanRunning() noexcept { runningScan_.store(false, std::memory_order_release); }
        void SetLastFamilyLifecycleDay(float currentGameDay);
        void StoreAndPublishManualSuggestions(std::vector<FamilyLifecycleSuggestion> suggestions, bool usedLlm);

        ManualChildCreationResult CommitNativeChildCreation(
            State::ActorId bioMother,
            State::ActorId bioFather,
            Foundation::ChildStage stage,
            std::uint8_t requestedGender,
            std::string_view customName,
            std::optional<bool> secretFromPartnerOverride,
            bool requireNoActiveUnbornOrInfant,
            float currentGameDay);

        bool ApplyAutonomousBirth(const Domain::Agency::AutonomousBirthProposal& proposal, float currentGameDay);
        bool ApplyAutonomousTraining(const Domain::Agency::AutonomousTrainingProposal& proposal);

        std::atomic<bool> runningScan_{ false };
        mutable std::mutex manualSuggestionsMutex_;
        std::vector<FamilyLifecycleSuggestion> lastManualSuggestions_;
    };

}  // namespace MARAS::App
