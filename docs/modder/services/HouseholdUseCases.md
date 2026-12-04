# `HouseholdUseCases`, Player Houses & Shared Spouse Assets — Architecture & Behavioral Guide

**Layers**: App (`SKSE_Source/modules/app`), Domain Household (`SKSE_Source/modules/domain_household`), Engine (`SKSE_Source/modules/engine`)  
**Sources**:
- [HouseholdUseCases.h](../../../SKSE_Source/modules/app/include/maras/app/HouseholdUseCases.h) / [HouseholdUseCases.cpp](../../../SKSE_Source/modules/app/src/HouseholdUseCases.cpp)
- [PropertyCoordinator.h](../../../SKSE_Source/modules/app/include/maras/app/PropertyCoordinator.h) / [PropertyCoordinator.cpp](../../../SKSE_Source/modules/app/src/PropertyCoordinator.cpp)
- [SpouseOutingCoordinator.h](../../../SKSE_Source/modules/app/include/maras/app/SpouseOutingCoordinator.h) / [SpouseOutingCoordinator.cpp](../../../SKSE_Source/modules/app/src/SpouseOutingCoordinator.cpp)
- [HouseholdRules.h](../../../SKSE_Source/modules/domain_household/include/maras/domain/household/HouseholdRules.h) / [HouseholdRules.cpp](../../../SKSE_Source/modules/domain_household/src/HouseholdRules.cpp)
- [PropertyRules.h](../../../SKSE_Source/modules/domain_household/include/maras/domain/household/PropertyRules.h) / [PropertyRules.cpp](../../../SKSE_Source/modules/domain_household/src/PropertyRules.cpp)
- [CommuteRules.h](../../../SKSE_Source/modules/domain_household/include/maras/domain/household/CommuteRules.h) / [CommuteRules.cpp](../../../SKSE_Source/modules/domain_household/src/CommuteRules.cpp)
- [SpouseOutingRules.h](../../../SKSE_Source/modules/domain_household/include/maras/domain/household/SpouseOutingRules.h) / [SpouseOutingRules.cpp](../../../SKSE_Source/modules/domain_household/src/SpouseOutingRules.cpp)
- [SpouseAssetRules.h](../../../SKSE_Source/modules/domain_household/include/maras/domain/household/SpouseAssetRules.h) / [SpouseAssetRules.cpp](../../../SKSE_Source/modules/domain_household/src/SpouseAssetRules.cpp)
- [HouseholdEngineOps.h](../../../SKSE_Source/modules/engine/include/maras/engine/HouseholdEngineOps.h) / [HouseholdEngineOps.cpp](../../../SKSE_Source/modules/engine/src/HouseholdEngineOps.cpp)
- [PropertyInspector.h](../../../SKSE_Source/modules/engine/include/maras/engine/PropertyInspector.h) / [PropertyInspector.cpp](../../../SKSE_Source/modules/engine/src/PropertyInspector.cpp)
- [CityPoiIndex.h](../../../SKSE_Source/modules/engine/include/maras/engine/CityPoiIndex.h) / [CityPoiIndex.cpp](../../../SKSE_Source/modules/engine/src/CityPoiIndex.cpp)
- [ChildForcegreetRules.h](../../../SKSE_Source/modules/domain_household/include/maras/domain/household/ChildForcegreetRules.h) / [ChildInteractionCoordinator.h](../../../SKSE_Source/modules/app/include/maras/app/ChildInteractionCoordinator.h)
- [BedOwnershipReconciler.h](../../../SKSE_Source/modules/engine/include/maras/engine/BedOwnershipReconciler.h) / [BedOwnershipReconciler.cpp](../../../SKSE_Source/modules/engine/src/BedOwnershipReconciler.cpp)
- [Architecture Overview](../ARCHITECTURE.md)

---

## 1. Purpose & Responsibility

`HouseholdUseCases` coordinates player houses, spouse/child tenant assignments, family relocation, shared spouse residences/beds/keys (`'SPAS'`), and adult-child travel schedules (see [`TravelRules`](TravelRules.md)). Companion coordinators `PropertyCoordinator` and `SpouseOutingCoordinator` layer on custom/multi-cell property management (`PropertyRules`, `PropertyInspector`, `'PHX1'`), home-city commuter scheduling (`CommuteRules`), city POI discovery (`CityPoiIndex`), daytime spouse outings (`SpouseOutingRules`), and custom child-support markers (`CustomChildMarkers`). Pure residency and sharing mutations execute inside `domain_household` on [`WorldStore`](WorldStoreAndCoSave.md), while Skyrim marker, linked-ref, bed-ownership, and cell public-area changes execute through `HouseholdEngineOps`, `PropertyInspector`, and `BedOwnershipReconciler`. `ChildInteractionCoordinator` pairs with `ChildForcegreetRules` to handle player household welcome-home forcegreet planning, pet race suitability checks, `'PLC1'` transient critters, allowance/`PoorCounter` tracking, tiered child gifts, and bounds-safe child chest refills (resolving both location-keyed and cell-keyed custom houses via `ResolveEffectiveHouseId`).

---

## 2. Houses, Tenants & Family Relocation (`HouseholdRules` + `HouseholdEngineOps`)

- **Player House Registry (`'PHOU'`)**: Tracks registered house `HouseId`s (`BGSLocation` / home forms), anchor marker `RefId`s, `initialMoveDone` flags, ordered tenant rosters (`tenantOrder`), and per-tenant `stayAtHome` flags.
- **Tenant Eligibility (`CanRemoveTenant`, `RegisterTenantInPlayerHouse`)**: Adult tenants may only be registered when `Married` to the Player (or sharing a blocking custodial child), and `RemoveTenantFromPlayerHouse` enforces `CanRemoveTenant` (silently or with manual-dialogue feedback in Papyrus). Child tenants can only be evicted directly when `!guardians.HasGuardian(Player)`; adult spouses are locked from eviction only while co-parenting a living Stage 1–2 (`Infant` / `Child`) child with the Player (`Unborn`, `Training`, and `Adult` children are non-blocking).
- **Family Relocation Rules (`ApplyRelocateFamilyUnit`)**:
  - Groups the custodial unit around the anchor: for a Player-guarded child anchor, relocates non-deceased full-custody siblings (`Adult`/`Unborn` excluded) and an eligible co-guardian (`Married` to the Player or sharing a living Stage 1–2 child with the Player) when `moveParents` is enabled; for an adult anchor, validates adult eligibility first (`ineligibleAdultAnchor` otherwise) and moves that adult plus matching custodial children.
  - Preserves existing `stayAtHome` / `scheduleMode` flags when an adult tenant stays in the same house, automatically resets `CommuteOffWork` back to `StayAtHome` on cross-house relocation (and cancels any active city outing via `SpouseOutingCoordinator::CancelOutingForActor`), and defaults newly housed adults to `OriginalRoutine` when pulled via a child anchor or `StayAtHome` when assigned directly.
  - Tracks both `changedHouseChildren` (teleporting only children whose house changed or who lack a `homeMarkerId`) and `newlyHousedChildren` (running first-time faction snapshots, external faction clearing, non-player parent linked-ref cleanup, and initial order sync when an unhoused step-child transitions into a player house alongside their spouse), while adult tenants update their home marker, factions, and AI packages via marker reconciliation without `MoveTo` teleports.
- **Property Management, Custom Houses & Child-Support Markers (`PropertyCoordinator` + `PropertyInspector`)**:
  - Supports custom house registration at the player's standing spot (`RegisterCurrentLocationAsHouse`, attaching runtime `LocTypePlayerHouse` to dedicated `BGSLocation` mod houses or storing cell-keyed interior custom homes while blocking open `Tamriel` wilderness), inline rename, home-marker relocation, manual interior cell linking/unlinking, empty-house unregistration, bulk family-unit evacuation, teleporting to houses/shared cells, summoning tenants, and binding/clearing custom child markers (`SandboxHome`, `SandboxRoom`, `SandboxOutside`, `PatrolChores1/2`, `DollMarker`) plus nearest non-respawning `ChildChest` containers injected into `TTM_ChildrenSandbox` via `MARAS.FillCustomHouseSandboxAliases`.
- **Home-City Commuter Routine & Daytime City Outings (`CommuteRules` + `SpouseOutingCoordinator` + `CityPoiIndex`)**:
  - Matches house settlement against each spouse's original settlement to unlock `TenantScheduleMode::CommuteOffWork`, and runs hourly daytime (`09:00–19:00`) personality-weighted outings to settlement POIs (`CityPoiIndex`) for eligible `StayAtHome` city spouses via `PackageRole::SpouseCityOuting`.
- **Home Marker Lifecycle (`HouseholdEngineOps`)**:
  - Resolves or creates runtime home sandbox markers (`GetOrCreateHomeMarker`), sets `homeSandboxKeyword` linked refs (`SetLinkedRefForHomeMarker`) / removes stale linked refs (`ClearHomeMarkerLinkedRef`), and preserves strict read-only CQS on house queries (`GetHouseMarkerFormID`, `GetHouseMarkerRef`, `FindHouseByName`).
  - Coordinates with [`PackageReconciler`](PackageReconciler.md) so housed tenants receive `HousedTenant` sandbox packages linked to the house marker.

---

## 3. Shared Spouse Cells, Beds & Keys (`SpouseAssetRules` + `BedOwnershipReconciler`)

When the Player marries an NPC with an indexed original residence (detected by [`HomeCellDetector`](HomeCellDetector.md)):
- **Multi-Spouse Reference Counting (`SharedCellRecord`)**: `ApplyShareCellsWithPlayer` inserts the spouse into `sharingSpouses` for each residential interior cell. `ApplyStopSharingForSpouse` removes the spouse upon divorce, death, or eviction, restoring private status **only** when zero sharing spouses remain in that cell (`!IsCellSharedWithPlayer`).
- **Safe Public-Area Toggling, Factions & Notifications (`BedOwnershipReconciler` + `FactionReconciler`)**: When a spouse has no indexed home cell, `ApplyShareHomeWithPlayer` assigns `NoInitialHouseFaction` (`0x7F`) and queues `$TTM_MSG_SpouseNoHome`. For indexed homes, `ApplyCellSharedPublicState` records `originalPublicRecorded` and `originalPublicState` before setting `cell->SetPublic(true)` so the Player is never flagged for trespassing, `FactionReconciler` syncs `SharedHouseFaction` (`0x7B`), and `BedOwnershipReconciler` emits `$TTM_MSG_SpouseSharedHome` (and reason-specific `$TTM_MSG_SpouseSharedHomeStopped*` notifications for `"divorce"`, `"deceased"`, `"affection"`, or generic stops when `StopShareHouseWithPlayer` runs). When `RestoreUnsharedCells` runs on dissolution/eviction, cells that were originally private revert cleanly via `cell->SetPublic(false)`.
- **Bed Ownership, Lazy Interior Cell Convergence & Door Keys (`HouseholdEngineOps::UnlockAndGrantSpouseHomeAccess`)**: `ApplyShareFurniture` grants Player bed ownership across adult beds indexed in `SpatialWorldIndex::GetNpcBeds()` (resolving direct NPC base owners, house factions, and cell-inherited ownership while skipping `kChildCanUse` beds), `UnlockAndGrantSpouseHomeAccess` unlocks non-keyed lockable cell doors or grants missing door keys to the Player, post-load convergence (`AppLifecycleCoordinator::ConvergePostLoadState` $\rightarrow$ `ReconcileTenantsOnLoad` + `ReapplyAllSharedCellsOnLoad` + `ReassertAllTravelOnLoad`, followed by the single world-wide faction/package pass) reasserts transient engine cell/bed/package states across save loads, and `BedOwnershipReconciler::OnCellFullyLoaded` (`RE::TESCellFullyLoadedEvent` + `SpouseAssetRules::PlanLoadedCellBedReconciliation`) lazily reconciles non-persistent beds when an interior cell streams in—both sharing spouse beds and cleaning up stale `originalBedOwners` entries left behind by unloaded divorces.

---

## 4. Strict CQS Diagnostic Dumps (`DumpHousesJson`, `DumpSharedAssetsJson`)

Both `DumpHousesJson()` and `DumpSharedAssetsJson()` are `const` snapshot readers reading only `WorldStore::Snapshot()` and resolving read-only display names (`GetHouseName`, `BedOwnershipReconciler::GetCellName`), consumed by `UIDataBridge::ProcessDumpData`.
