#pragma once

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"
#include "maras/domain/relationships/AwwwRules.h"
#include "maras/state/WorldState.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace AwwwApi {
    struct InterfaceV1;
}

namespace MARAS {

    /**
     * AwwwIntegrationService
     * ----------------------
     * Optional soft-dependency integration with the Awww! SKSE plugin (2.2.1+ API / 2.2.2+ faction).
     *
     * - Registers an SKSE messaging listener for "Awww" at kPostLoad to receive AwwwApi::InterfaceV1.
     * - Subscribes to SKSE ModCallbackEvents ("Awww_SceneStarted", "Awww_TouchStarted", "Awww_SceneEnded")
     *   at kDataLoaded only when Awww.esp or AwwwApi::InterfaceV1 is detected.
     * - Converges Refuse/Allow states (blocked player family, estranged/troubled partners) idempotently.
     * - Marshals ModCallbackEvents onto the SKSE main thread with SessionEpoch guards.
     */
    class AwwwIntegrationService final : public RE::BSTEventSink<SKSE::ModCallbackEvent> {
    public:
        static AwwwIntegrationService& GetSingleton();

        AwwwIntegrationService(const AwwwIntegrationService&) = delete;
        AwwwIntegrationService& operator=(const AwwwIntegrationService&) = delete;
        AwwwIntegrationService(AwwwIntegrationService&&) = delete;
        AwwwIntegrationService& operator=(AwwwIntegrationService&&) = delete;

        /// Registers the SKSE messaging listener for "Awww" if present (call at kPostLoad).
        void RegisterSkseMessagingListener(const SKSE::LoadInterface* skse = nullptr);

        /// Registers the ModCallbackEvent sink if Awww.esp or Awww API is present (call at kDataLoaded).
        void RegisterModCallbackSink();

        [[nodiscard]] bool HasApi() const noexcept {
            return api_.load(std::memory_order_acquire) != nullptr;
        }

        /// Idempotently synchronizes AwwwApi::Refuse/Allow for one actor from current snapshot state.
        void SyncActorRefusal(
            RE::FormID actorId,
            const State::WorldStateSnapshot& snap,
            bool isBlockedPlayerFamily);

        /// Lifts any MARAS-applied Awww refusal for an unregistered/cleared actor.
        void ClearActorRefusal(RE::FormID actorId);

        /// Re-applies all active refusals for loaded relevant actors after save load/new game
        /// (Awww clears indefinite refusals on save load).
        void ReapplyAllRefusalsOnPostLoad();

        /// Re-evaluates already-applied refusals after a live localization reload.
        void RefreshAppliedRefusals();

        /// Clears session tracking on kPreLoadGame / co-save revert.
        void Revert() noexcept;

        RE::BSEventNotifyControl ProcessEvent(
            const SKSE::ModCallbackEvent* a_event,
            RE::BSTEventSource<SKSE::ModCallbackEvent>* a_source) override;

    private:
        AwwwIntegrationService() = default;
        ~AwwwIntegrationService() override = default;

        struct AppliedRefusal {
            Domain::Relationships::AwwwRefusalMode mode{ Domain::Relationships::AwwwRefusalMode::None };
            std::string reason{};
        };

        struct CaughtKey {
            RE::FormID cheaterId{ 0 };
            RE::FormID victimId{ 0 };
            RE::FormID partnerId{ 0 };

            bool operator==(const CaughtKey&) const noexcept = default;
        };

        struct CaughtKeyHash {
            std::size_t operator()(const CaughtKey& k) const noexcept {
                const std::size_t h1 = std::hash<std::uint32_t>{}(k.cheaterId);
                const std::size_t h2 = std::hash<std::uint32_t>{}(k.victimId);
                const std::size_t h3 = std::hash<std::uint32_t>{}(k.partnerId);
                return h1 ^ (h2 << 1) ^ (h3 << 2);
            }
        };

        void HandleTouchStartedOnMainThread(RE::FormID targetId, const std::string& strArg, float numArg);
        void HandleSceneEndedOnMainThread(RE::FormID targetId, const std::string& strArg, float numArg);

        std::atomic<const AwwwApi::InterfaceV1*> api_{ nullptr };
        std::atomic<bool> messagingRegistered_{ false };
        std::atomic<bool> sinkRegistered_{ false };

        mutable std::mutex mutex_{};
        std::unordered_map<RE::FormID, AppliedRefusal> appliedRefusals_{};
        std::unordered_set<CaughtKey, CaughtKeyHash> activeSceneCaughtKeys_{};
    };

}  // namespace MARAS
