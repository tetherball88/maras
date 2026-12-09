#pragma once

#include "maras/state/WorldState.h"

#include <RE/Skyrim.h>
#include <span>
#include <vector>

namespace MARAS::Engine {

    /**
     * Checks whether a live physical actor requires Papyrus array persistence
     * (either non-persistent, temporarily promoted by a quest alias, or already retained).
     */
    [[nodiscard]] bool NeedsTemporaryPersistence(
        const RE::Actor* actor,
        bool alreadyPersisted = false) noexcept;

    /**
     * Strictly read-only CQS query returning the exact set of tracked, living, non-deleted
     * physical actors that require Papyrus array persistence in TTM_MainController.
     *
     * Pass TTM_MainController's current `persistedTempActors` array so already-persisted actors
     * remain retained as long as they are still tracked in WorldStore, while unregistered,
     * unadopted, deleted, or deceased actors are automatically omitted and released.
     */
    [[nodiscard]] std::vector<RE::Actor*> CollectTrackedTemporaryActors(
        const State::WorldStateSnapshot& snap,
        std::span<RE::Actor* const> currentPersisted);

    /**
     * Emits `maras_sync_persisted_actors` if `actorId` resolves to a live actor requiring
     * temporary persistence. No-op (zero events) for natively persistent actors.
     */
    void NotifyActorTrackedForPersistence(RE::FormID actorId);

    /**
     * Emits `maras_sync_persisted_actors` so TTM_MainController drops any actors that were
     * unregistered, removed, died, or finished training.
     */
    void NotifyTrackedActorSetShrank();

    /**
     * Clears session-cached synced temporary-actor IDs on save load / revert.
     */
    void RevertTemporaryActorPersistence() noexcept;

}  // namespace MARAS::Engine
