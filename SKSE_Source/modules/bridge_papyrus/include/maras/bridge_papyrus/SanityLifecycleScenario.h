#pragma once

#include <string>

namespace MARAS::PapyrusInterface {

    struct Scenario6Result {
        std::string gateDumpPath{};
        std::string lifecycleDumpPath{};
        bool ok{ false };
    };

    /**
     * Runs native C++ Scenario 6 lifecycle regression checks on the main thread:
     *  1. Pre-scan matchmaking startup gate (`initialRelationshipScanDone == false`, `lastMatchmakingDay == -1.0`):
     *     verifies `TryScheduledMatchmaking` does not fire before initial scan completes (`s6_matchmaking_gate`).
     *  2. Vanilla parent-child scan import (`ScanExistingRelationships` -> `SetVanillaChildScanHandler` ->
     *     `ImportVanillaScannedChildren` -> `SyncAllMarriedCouplesChildCustody`): verifies Carlotta <-> Mila
     *     (single biological mother) and Amren + Saffir <-> Braith (married parents, sex-based bio assignment).
     *  3. Daily auto-marriage on day rollover (`EngineEventHooks::OnPollingDayChanged`): verifies a backdated
     *     Engaged NPC pair (`Mikael` <-> `Ysolda`, 6 days elapsed) auto-marries via `OnPollingDayChanged`.
     *  4. Post-seed matchmaking startup gate (`OnPollingFastTick` after seeding `lastMatchmakingDay == simDay`):
     *     verifies scheduled matchmaking does not fire immediately on Day 0 (`s6_lifecycle`).
     *
     * Restores modified settings, cooldowns, and temporary engagement pair cleanly before returning.
     */
    Scenario6Result RunScenario6LifecycleChecks();

}  // namespace MARAS::PapyrusInterface
