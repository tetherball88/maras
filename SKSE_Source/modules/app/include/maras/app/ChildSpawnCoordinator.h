#pragma once

#include "RE/Skyrim.h"

#include <string_view>

namespace MARAS {

    /**
     * ChildSpawnCoordinator
     * ---------------------
     * Application-layer orchestrator for primary M.O.R.W.H.A child & adult spawning
     * (with FMR/BF left as fallback in Papyrus when MORWHA is absent or fails closed).
     *
     * Handles:
     * - Stage 2 young child synthesis (`TrySpawnYoungChildWithMorwha`)
     * - Stage 4 graduated adult synthesis / `GrowUpMortal` from parked Stage 2 child
     *   (`TrySpawnAdultChildWithMorwha`) with full 3-pillar RPG specs & follower readiness
     * - Beeing Female NG full-scale Stage 2 child auto-swap (`TrySwapBeeingFemaleChildWithMorwha`)
     * - Parked Stage 3 training child cleanup when fallback spawning runs (`CleanupParkedTrainingSource`)
     */
    class ChildSpawnCoordinator {
    public:
        static ChildSpawnCoordinator& GetSingleton();

        ChildSpawnCoordinator(const ChildSpawnCoordinator&) = delete;
        ChildSpawnCoordinator& operator=(const ChildSpawnCoordinator&) = delete;

        [[nodiscard]] bool IsMorwhaAvailable() const;

        [[nodiscard]] bool HasChildSpawner() const;

        [[nodiscard]] bool HasAdultChildSpawner() const;

        [[nodiscard]] RE::Actor* TrySpawnYoungChildWithMorwha(RE::FormID syntheticId, RE::Actor* anchor);

        [[nodiscard]] RE::Actor* TrySpawnAdultChildWithMorwha(RE::FormID syntheticId, RE::Actor* anchor);

        [[nodiscard]] RE::Actor* TrySwapBeeingFemaleChildWithMorwha(
            RE::Actor* bfChildActor,
            RE::Actor* bioMother,
            RE::Actor* bioFather,
            RE::FormID syntheticId,
            std::string_view childName);

        void CleanupParkedTrainingSource(RE::FormID syntheticId);

    private:
        ChildSpawnCoordinator() = default;
        ~ChildSpawnCoordinator() = default;
    };

}  // namespace MARAS
