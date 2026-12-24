# `LineageUseCases`, Fertility, Child Spawn & Deceased Dumps — Architecture & Behavioral Guide

**Layers**: App (`SKSE_Source/modules/app`), Domain Lineage (`SKSE_Source/modules/domain_lineage`), Engine (`SKSE_Source/modules/engine`)  
**Sources**:
- [LineageUseCases.h](../../../SKSE_Source/modules/app/include/maras/app/LineageUseCases.h) / [LineageUseCases.cpp](../../../SKSE_Source/modules/app/src/LineageUseCases.cpp)
- [ChildSkyrimNetSuccession.h](../../../SKSE_Source/modules/app/include/maras/app/ChildSkyrimNetSuccession.h) / [ChildSkyrimNetSuccession.cpp](../../../SKSE_Source/modules/app/src/ChildSkyrimNetSuccession.cpp)
- [ChildSpawnCoordinator.h](../../../SKSE_Source/modules/app/include/maras/app/ChildSpawnCoordinator.h) / [ChildSpawnCoordinator.cpp](../../../SKSE_Source/modules/app/src/ChildSpawnCoordinator.cpp)
- [LineageRules.h](../../../SKSE_Source/modules/domain_lineage/include/maras/domain/lineage/LineageRules.h) / [LineageRules.cpp](../../../SKSE_Source/modules/domain_lineage/src/LineageRules.cpp)
- [FertilityRules.h](../../../SKSE_Source/modules/domain_lineage/include/maras/domain/lineage/FertilityRules.h) / [FertilityLifecycleRules.h](../../../SKSE_Source/modules/domain_lineage/include/maras/domain/lineage/FertilityLifecycleRules.h) / [ChildLifecycleRules.h](../../../SKSE_Source/modules/domain_lineage/include/maras/domain/lineage/ChildLifecycleRules.h)
- [FertilityLifecycleCoordinator.h](../../../SKSE_Source/modules/app/include/maras/app/FertilityLifecycleCoordinator.h) / [FamilyLifecycleCoordinator.h](../../../SKSE_Source/modules/app/include/maras/app/FamilyLifecycleCoordinator.h) / [ChildSpawnService.h](../../../SKSE_Source/modules/engine/include/maras/engine/ChildSpawnService.h) / [ChildSpawnService.cpp](../../../SKSE_Source/modules/engine/src/ChildSpawnService.cpp)
- [Architecture Overview](../ARCHITECTURE.md)

---

## 1. Purpose & Responsibility

`LineageUseCases` is the Layer-4 orchestrator for pregnancy tracking, off-map and placed child growth (`Unborn` $\rightarrow$ `Newborn` $\rightarrow$ `Infant` $\rightarrow$ `Toddler` $\rightarrow$ `Child` $\rightarrow$ `Training` $\rightarrow$ `Adult`), household adoption, child pets/critters/orders/chores, child-to-adult promotion, death archival (`DeceasedTable`), and epistemic JSON dumps (`DumpDeceasedJson`, `DumpPlayerChildrenJson`). Paired with `FertilityLifecycleCoordinator` and `FertilityLifecycleRules`, it also consolidates third-party fertility mod handoffs (FMR & Beeing Female NG) and multi-fetus delivery batching (`'FRT1'`) natively in C++.

---

## 2. Core Lineage Rules & Slot Semantics

- **Strict Guardian Slot Neutrality & Married Household Unity**: `GuardianSlots` (`slotA`, `slotB`) represent custodial caretakers interchangeably—never infer mother/father roles or genetic lineage from slot order. Biological parents (`bioMother`, `bioFather`) live in separate genetic fields, and `isAdopted` marks explicit adoption events independently of guardian presence or count. Whenever the Player has at least one living married spouse, custodial birth, polygamy divorce, spouse death, and manual UI/Papyrus child guardian edits avoid leaving the Player as a single parent—linking non-adult children to the Player's highest-ranking surviving spouse (and co-housing an unhoused remaining/surviving spouse at `stayAtHome = false` when needed to keep the child housed).
- **Adoption Guard (`IsChildBlockedFromAdoption`)**: Blocks adopting Aventus Aretino (`RefId`/`BaseId`) while Dark Brotherhood quest `DB01` (*Innocence Lost*) remains active and uncompleted.
- **Beastblood Inheritance (`EvaluateChildBeastbloodInheritance`)**: Evaluates deterministically at birth/lineage sync (`hasBeastblood`, `beastbloodEvaluated`): both biological parents werewolves $\rightarrow$ `100%` inherited; one biological parent werewolf $\rightarrow$ deterministic 64-bit SplitMix hash `50%` roll; zero werewolf parents $\rightarrow$ mortal. Persisted via `'LYC1'` inside `'NPCR'`, and masked by [`PerspectiveView`](PerspectiveView.md) whenever revealing `hasBeastblood` would betray an undiscovered paternity secret. Unspecified (`0` / `None`) biological fathers resolve to `UnknownFather` (`0x00700000`) rather than falling back to the mother's partner so the partner's Beastblood/lineage is never falsely inherited. Changing `bioMother` or `bioFather` (`SetBioMother` / `SetBioFather` via Dashboard edits or Beeing Female NG Baby NTR) resets `bioLineageEvaluated` / `bioSkillBonuses`, force-reevaluates `EvaluateChildBeastbloodInheritance` from the updated biological parents, and refreshes born bio-lineage snapshots.
- **Companion Bans & Cooldowns (`LineageRules`)**: Tracks per-child and global (`bGlobalBanPet` / `bGlobalBanCritter`) bans plus retry timestamps before allowing companion pet/critter adoption.

---

## 3. Child Spawning, Follow Targets & `CFSN` Graduation

- **Synthetic Nursery Pool (`0xFF700000..0xFF7FFFFF`)**: Unborn fetuses, newborns, infants, and toddlers exist purely in `LineageTable` / `'NPCR'` until Stage 2 (`Child`) spawns a real `0xFF` placed NPC via `ChildSpawnService` and promotes pending household/custody state onto the real `RefId`.
- **Native Auto-Aging (`'NAG1'` / `ChildLifecycleRules`)**: Synthetic children created natively by M.A.R.A.S. (via autonomous world family lifecycle or the Dashboard *Make a Child* modal) carry `isNativeAutoAging = true` (persisted via optional `'NAG1'` inside `'NPCR'`). During `ProcessDayChange`, `ProcessNativeChildAutoAging` advances only `isNativeAutoAging` records from `Unborn` $\rightarrow$ `Infant` after `nativePregnancyDays` (running `ApplyBirthCustodyRules` + `EvaluateChildBioLineageAtBirth`) and `Infant` $\rightarrow$ `Child` after `nativeInfancyDays`, leaving FMR/Beeing Female NG records (`isNativeAutoAging == false`) untouched and keeping records synthetic until explicitly spawned.
- **Non-Player Child Follow Resolution (`ChildSpawnService::ResolveNonPlayerChildTarget`)**:
  When a Stage 2 child is not assigned to a housed Player property (so [`PackageReconciler`](PackageReconciler.md) assigns `NonPlayerChildFollow`), target resolution walks a strict living-actor priority chain:
  1. If the Player (`0x14`) is a guardian, prefer the **living NPC co-guardian spouse** first (keeping unhoused Player children with their NPC parent); fall back to Player (`0x14`) if alone.
  2. Guardian slot matching living `bioMother`.
  3. Guardian slot matching living `bioFather`.
  4. Random living guardian if both guardians are alive.
  5. Any single living guardian, followed by living `bioMother` fallback.
- **Faction Preservation (`'CFSN'` `childFactionSnapshots`)**:
  - Before overriding a Stage 2 child's crime/family factions with `TT_MARAS.esp` custody factions, M.A.R.A.S. captures the child's pre-existing `crimeFactionId` and faction ranks into `HouseholdTable::childFactionSnapshots` (persisted in `'CFSN'`).
  - Upon graduation to **Stage 4 (`Adult`)** or explicit custody removal (`RemoveChild` / `OnChildRemovedFromHousehold`), M.A.R.A.S. strips child-only MARAS/Hearthfire custody factions (`ClearChildHouseholdFactions`) and restores authentic native crime/home-city factions from the `'CFSN'` snapshot (`ApplyRemoveChild` returns `removedFactionSnapshot` so engine restoration still succeeds after `WorldStore::Modify` erases the persisted `'CFSN'` entry). Registering or syncing a physical Stage 4 (`Adult`) actor clears young-child household custody state and immediately hands off to `HouseholdUseCases::AssignOrUpdateDestination` (preserving `0x377` destination linked-refs) so `PackageReconciler` (`0xDD3`) applies on spawn, while marrying or divorcing the Player unregisters or restores adult travel accordingly.
  - When a Player-guarded child is synced into household state (`LineageUseCases::SyncChildHouseholdState` $\rightarrow$ `State::ResolveChildHouseholdTargetHouse`) or enters a player home via `OnChildAddedToHousehold` with a resolved house, `LineageUseCases` delegates to `HouseholdUseCases::RelocateFamilyUnit(..., moveParents = true)`: when `groupFamilyUnitHousing` is `true`, unhoused co-guardian spouses (with `stayAtHome = false` default) and full-custody siblings are co-housed alongside the child; when `groupFamilyUnitHousing` is `false`, already-housed children keep their split residence across guardian edits and spouse death/divorce transitions without overwriting the surviving spouse's home marker. If the child is not yet Player-guarded in `LineageTable`, it falls back directly to assigning the child tenant and placing their house marker.
  - Note: Child visual genetics, 22-path training classes, 12 Daedric blessings, and RaceMenu scaling are handled by [`ChildGrowthAndVisuals`](ChildGrowthAndVisuals.md), while SkyrimNet identity linking (`ChildSkyrimNetSuccession`) and dynamic bio creation run around placement and despawn:
    - In `RegisterChildActor`, if replacing a physical child `synthFormID` without a stored `skyrimNetUuid`, M.A.R.A.S. captures the replaced actor's UUID before `ReleaseRuntimeBaseForActor` reverts its cloned base name, runs `InitializeAndApplyChildVisualsAndRPG` first so the placed actor carries its finalized display name and runtime `TESNPC`, then calls `ResolveAndLinkSpawnedChildIdentity` (`PublicFormIDToUUID` + `PublicRecordActorSuccessionByUUID` when transitioning from a prior `skyrimNetUuid`) and persists the updated `skyrimNetUuid` (`'SNU1'`) before calling `SkyrimNetProfileService::RequestChildProfileUpdate`.
    - In `SendChildToTraining`, `CaptureChildIdentityBeforeDespawn` snapshots both `savedBioTemplateName` and `skyrimNetUuid`. When `MORWHA.dll` is ready (`ShouldParkPhysicalChildForTraining`), `SendChildToTraining` records `trainingSourceChildId` and `trainingSourceBaseNpcId` (`'MRW1'` in `'NPCR'`) and calls `ChildSpawnService::DisableActorOnly` instead of `DisableAndDeleteActor` so `ChildSpawnCoordinator::TrySpawnAdultChildWithMorwha` can mature both MORWHA children (in-place DPF upgrade) and external Vanilla/RSC/TKAA/FMR/BF children via `MORWHA_GrowUpMortal(..., replaceChild = true)`. Removing a Stage 3 child (`RemoveChild`) or falling back to FMR/BF (`CleanupParkedTrainingSource`) deletes any dynamic `0xFF` parked ref cleanly.
    - `UpdateChildName` synchronizes renames of physical MORWHA children back to MORWHA (`MORWHA_UpdateMortal`) so live names, `DPF.esp`, and `DynamicNPCRegistry.json` stay aligned across saves.
    - On `kPostLoadGame`, `PostLoad::SyncSpawnedChildrenSkyrimNetUuids` (`SyncSpawnedChildrenOnPostLoad`) re-verifies placed Stage 2/4 children once SkyrimNet's save database is initialized.

---

## 4. Death Archival & Epistemic JSON Dumps (`DumpDeceasedJson`, `DumpPlayerChildrenJson`)

- **Death Snapshot (`RecordActorDeath`)**: Coordinates with [`RelationshipUseCases`](RelationshipUseCases.md) and [`DeceasedQueries`](DeceasedQueries.md) to archive adult and child metadata (including `'DCS1'` secret flags and Stage 4 adult `childInfo`) **before** clearing live household/relationship rows.
- **`DumpDeceasedJson(PerspectiveView)` (Strict CQS)**: Filters every `partnersAtDeath` entry and `childInfo.bioFatherBaseId` through `view`:
  - Unless `view.IsOmniscient()` is true, `p.isSecretAffair` entries substitute `p.publicStatusAtDeath` (or omit the entry entirely if `publicStatusAtDeath` is not romantic/ex).
  - `childInfo.hasUndiscoveredPaternitySecret` substitutes `ci.publicBioFatherBaseId` instead of `ci.bioFatherBaseId`, preventing deceased archives from leaking secret affairs or true paternity when Intrigue Mode is active (`!revealSecretsInUI`).
- **`DumpPlayerChildrenJson()`**: Serializes `childChestIntroduced`, active `ChildHouseholdState` entries, and deterministically sorted `'CFSN'` `childFactionSnapshots`.
