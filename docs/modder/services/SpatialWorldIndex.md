# SpatialWorldIndex

**Sources**: [SpatialWorldIndex.h](../../../SKSE_Source/modules/engine/include/maras/engine/SpatialWorldIndex.h) · [SpatialWorldIndex.cpp](../../../SKSE_Source/modules/engine/src/SpatialWorldIndex.cpp) · [ChildIdentityClassifier.h](../../../SKSE_Source/modules/engine/include/maras/engine/ChildIdentityClassifier.h) · [ChildIdentityRules.h](../../../SKSE_Source/modules/domain_lineage/include/maras/domain/lineage/ChildIdentityRules.h) · [SpatialActorSnapshot.h](../../../SKSE_Source/modules/state/include/maras/state/SpatialActorSnapshot.h) · [SpatialActorSnapshot.cpp](../../../SKSE_Source/modules/state/src/SpatialActorSnapshot.cpp) · [npc_index_overrides.ini](../../../SKSE/Plugins/MARAS/npc_index_overrides.ini)  
**Cross-References**: [HomeCellDetector.md](HomeCellDetector.md) · [WorldStoreAndCoSave.md](WorldStoreAndCoSave.md) · [PollingService.md](PollingService.md) · [ARCHITECTURE.md](../ARCHITECTURE.md)

## Overview

Spatial awareness in M.A.R.A.S is intentionally split into two complementary structures so static world catalogs never stall high-frequency gameplay polling:

1. **`SpatialWorldIndex` (`modules/engine`, `pch_engine.h`)**: Thread-safe world/NPC/home-cell/inn index built at `kDataLoaded` and updated on save loads (`std::shared_mutex m_mutex`).
2. **`SpatialSnapshotStore` & `SpatialActorSnapshot` (`modules/state`, `pch_core.h`)**: Lock-free, zero-churn immutable actor telemetry published at 2 Hz by `PollingService`.

---

## `SpatialWorldIndex` Static & Session Catalog

### Initialization & Lifecycle

| Event | Method | Behavior |
| :--- | :--- | :--- |
| `kDataLoaded` | `BuildIndex()` | Runs `BuildNpcIndex()`, `BuildHomeCellIndexLocked()` (see [HomeCellDetector.md](HomeCellDetector.md)), and `BuildInnDestinationIndexLocked()`. |
| `kPreLoadGame` | `ClearLoadedActors()` | Drops cached runtime `RE::Actor*` pointers, evicts dynamically spawned `0xFF` session entries (`m_dynamicRuntimeRefs`), resets `observedEnabledInSession`, and reverts any session runtime display-name overrides (`m_runtimeNameOverrides`) back to each static entry's immutable `staticNameDisplay` so renames and dynamic `0xFF` refs never bleed across saves. |
| `kPostLoadGame` / `kNewGame` | `RefreshIndex()` | Probes persistent `RE::Actor` references outside `m_mutex` for runtime display-name overrides (`GetDisplayFullName()`), evicts invalid/dead/deleted loaded actor pointers, and re-sweeps loaded actors via `ProcessUtils::ForEachLoadedActor` (or triggers `BuildNpcIndex()` if not yet built). |
| `TESInitScriptEvent` / `TESObjectLoadedEvent` (Actors) | `RegisterLoadedActors()` | Batch-registers newly loaded `ActorCharacter` forms under a single exclusive `m_mutex` lock (filtering out non-actor 3D objects in `ActorInitLoadedEventSink` before queuing, and refreshing cached `nameDisplay`/`nameLower`/`m_nameToRefMap`/`m_allNames` whenever an actor's runtime `GetDisplayFullName()` differs from its cached name). |
| `2 Hz` Snapshot | `SyncLoadedActorDisplayNames()` | Two-phase (`shared_lock` diff check, main-thread `GetDisplayFullName()` fallback outside `m_mutex` when `LoadedActorSample::IsDisplayNameTruncated()` exceeds 63 UTF-8 bytes, and `unique_lock` only on actual renames) sync of runtime `SetDisplayName` / `ExtraTextDisplayData` overrides from loaded `SpatialActorSnapshot` samples, while `SpatialWorldIndex::GetName`, `ActorSvc::GetName`, and `ResolveActorNameSafe` resolve live names without truncating `>63`-byte UTF-8 names or calling `GetDisplayFullName()` off the main thread. |
| `TESCellFullyLoadedEvent` (Interior) | `RefreshHomeCellBeds()` | Lazily scans newly streamed non-persistent furniture beds inside known interior home cells on the main thread outside `m_mutex`, resolving direct `TESNPC`, house `TESFaction`, and `cell->GetOwner()` inheritance (excluding `kChildCanUse` beds) into deduplicated `m_bedsWithOwners` entries. |
| Save Revert | `Revert()` | Clears NPC entries, loaded actor pointers, home cells, bed owners, and inn destinations cleanly. |

### Base-to-Reference Resolution & INI Overrides

`BuildNpcIndex()` solves Skyrim's base-FormID vs. placed-reference mismatch in three passes:

1. **INI Filtering (`LoadOverridesLocked`)**: Parses [npc_index_overrides.ini](../../../SKSE/Plugins/MARAS/npc_index_overrides.ini) (`Data/SKSE/Plugins/MARAS/npc_index_overrides.ini`), supporting `[Include]`, `[Exclude]`, `[ExcludeNames]`, `[ExcludeEditorIDs]`, and `[ExcludePlugins]` with exact matches and `*`/`?` wildcards. EditorID lookups route through `Utils::GetFormEditorID` / `GetFormEditorIDCStr` (native `GetFormEditorID()` powered by **Native EditorID Fix**, with automatic fallback to `po3_Tweaks.dll`'s `GetFormEditorID` export when absent).
2. **Base Form Scan**: Iterates `TESNPC` records in `TESDataHandler`, validating humanoid `ActorTypeNPC` traits, display names, explicit `[Include]` overrides, ghosts/chargen presets/summonables, `VeryAggressive`/`Frenzied` aggression, built-in race filters (`Utils::IsMannequin`, `InvisibleRace`, conflicting `ActorTypeCreature`/`Ghost`/`Animal`/`Dragon`/`Dwarven` keywords, and races lacking `kAllowPCDialogue` with an exemption for vanilla `ElderRaceVampire`; Daedra races remain allowed), the 15 vanilla Daedric Prince `BGSVoiceType` FormIDs, unique flags (with an exemption for `BYOHRelationshipAdoptableFaction` adoptable children via `ChildIdentityClassifier::IsAdoptableChildCandidate` so non-`Unique` custom/mod child records are still indexed), built-in placeholder/test/ghost/clone/dead filters (`NpcCandidateRules`), and INI exclusions. Records base FormIDs initially with `refFormID = baseID`.
3. **Placed Reference Upgrade**: Walks `TESWorldSpace::persistentCell` and `interiorCells` (skipping developer/holding cells such as `QASmoke`, `WIDeadBodyCleanupCell`, `Warehouse*`, `AAADeleteWhenDone*`, `*HoldingCell*`, `"holding cell"`, and `"*debug room*"`) to upgrade unique (or `[Include]`-promoted / adoptable-child non-unique) base NPCs to their placed `ActorCharacter` / `Reference` `FormID`—preferring enabled references over disabled ones and skipping leveled spawns and non-adoptable dynamic `0xFF` refs (non-synthetic `0xFF` adoptable mod children are allowed once loaded). Any remaining unplaced base-only entries lacking a valid placed reference are pruned at startup (and lazily indexed on load via `IndexLoadedActorLocked`, which also upgrades `entry.isChild` if a mod script dynamically adds `BYOHRelationshipAdoptableFaction`). Disabled actors are never dynamically added during live `IndexLoadedActorLocked` sweeps, static `isInitiallyDisabled` stays immutable while session-scoped `observedEnabledInSession` resets on `ClearLoadedActors()`, and `FindByName` prefers loaded > enabled > initially-disabled references.

When `settings->logLevel <= 1`, `NPCIndexReportWriter::WriteReport` writes the promotions/exclusions diagnostic report **outside** `m_mutex` so disk I/O never blocks index readers.

### Read-Only Effective Child Classification (`ChildIdentityClassifier` & `ChildIdentityRules`)

Some Playable-Child, Killable-Child, and child race overhaul mods strip Skyrim's `RACE_DATA::Flag::kChild` flag from vanilla or custom child `TESRace` records. To keep Child Adoption indexing and adult-only romance/banter/matchmaking/flee guards working without mutating `TESRace::data.flags` in memory (which could break a Playable-Child Player character):

- **Startup Cache (`kDataLoaded`)**: `ChildIdentityClassifier::InitializeAtDataLoaded()` runs right after `FormCache::Initialize()` and before `SpatialWorldIndex::BuildIndex()`, scanning `TESRace` forms once into an immutable lock-free set evaluated by pure `Domain::Lineage::IsEffectiveChildRaceRecord`.
- **Race-Level Signals**: Enforces a humanoid FaceGen gate (`kFaceGenHead`, `faceRelatedData`, `ActorTypeNPC` or character/child rig, excluding creatures, baby animals, automatons, dragons, ghosts, and non-vampire undead even if flagged `kChild`), then recognizes a race as a child race when `Flag::kChild` is set, when it is one of the 5 canonical `Skyrim.esm` child races (`ImperialRaceChild`, `RedguardRaceChild`, `NordRaceChild`, `BretonRaceChild`, `BretonRaceChildVampire`), or—for custom `kChild = 0` races with juvenile male/female heights (`0.40 < height <= 0.86`) not using shared adult skins, Slot 52 / adult `TNG_*` pelvis skins, or adult `kFace` headparts dynamically discovered from loaded adult races—when its default voice is `MaleChild`/`FemaleChild`, when its skin resolves a canonical child body `ARMA` (`NakedTorsoChild` `0x06C5FC` or an `ARMA` directly listing canonical child races and no adult/full-height races) without adult torso addons or matches a dedicated custom skin from any of the 5 canonical child races, when its `armorParentRace` is an effective humanoid child race, when its skeleton path contains `child`, or when its EditorID contains a word/CamelCase-bounded `child`/`children`/`kid`/`kids`/`kidmer` token.
- **NPC-Level Guard**: `IsEffectiveChild` always returns `false` for the Player (`0x14` / `0x07`) and non-humanoid creature/animal races, falls back to `MaleChild`/`FemaleChild` base voice (only when the actor's race does not carry an adult race/skin/head signature) or `BYOHRelationshipAdoptableFaction` membership (matching base `factions` at any rank including `-1`, as used by Hearthfire street urchins and custom adoptable child mods, plus live actor faction membership), and is shared across `SpatialWorldIndex`, `PollingService` (`LoadedActorFlags::IsChild`), `RelationshipUseCases`, `ChildrenFleeService`, `BanterSceneStarter`, `MatchmakingContextBuilder`, and `PaternityWorkflowCoordinator`.
- **Diagnostics**: When any detected child race is missing `Flag::kChild`, startup emits a `WARN` listing each race's EditorID, FormID, and last-winning plugin so users can identify the offending ESP.

### Inn Travel & City POI Indexing (`CityPoiIndex` & `PropertyInspector`)

- **Inn Travel Destinations (`BuildInnDestinationIndexLocked`)**: Scans interior cells flagged with `LocTypeInn`, filtering out player houses/homesteads, dungeons, `kOffLimits`/`kWarnToLeave` cells, holding/dev cells, non-public cells lacking a `LocationCenterMarker`, and non-tavern utility sub-rooms (baths, showers, basements, cellars, storage, guest/private quarters) via `Domain::Household::SelectBestInnTravelDestinations`. Deduplicates multi-cell inns by `LocationId` with priority `LocationCenterMarker` (`specialRefs` or cell `ExtraLocationRefType`) > `kPublicArea` > persistent `XMarker` fallback > generic persistent ref to build the candidate list consumed by [TravelRules.md](TravelRules.md).
- **City Points of Interest (`CityPoiIndex`, `SKSE/Plugins/MARAS/cityPois/*.yaml`)**: Built once at `kDataLoaded` alongside `SpatialWorldIndex`, merging curated outdoor POIs (markets, plazas, piers, docks from `vanilla_skyrim_pois.yaml` and any modder drop-in YAML files) with auto-discovered settlement locations (`LocTypeInn`, `LocTypeStore`, `LocTypeTemple`, `LocTypeGuild`, `LocTypeCastle`/`StewardsDwelling`) keyed by settlement `BGSLocation` FormID. Consumed read-only by `PropertyJsonBuilder` and `SpouseOutingCoordinator`.
- **Multi-Cell House Inspection (`PropertyInspector`)**: Hooks `RE::TESCellFullyLoadedEvent` (`plugin.cpp`) to lazily scan enabled adult/child beds, crafting amenities, Hearthfire child markers, outdoor yard cells, and bounded same-plugin interior door graphs (`depth <= 2`, `max 8` cells) into `'PHX1'` `HouseCapabilityCache`, and emits `maras_player_house_cell_changed` when the Player enters a registered cell-keyed custom house.

### Lookup Discipline & `m_mutex` Invariant

- **Exact + Fuzzy Search**: `FindByName` checks lowercase exact matches first, then performs Levenshtein fuzzy matching (`kMaxFuzzyDist = 3`) over `m_allNames`.
- **Safe Engine Lookup Outside `m_mutex`**: Query entry points such as `GetActorFromFormId` and `FindActorByName` acquire `std::shared_lock lock(m_mutex)` strictly to copy `FormID` sets (`mappedRefID`, `loadedExactCandidates`, `fallbackRefID`), release `m_mutex`, and only then invoke `RE::TESForm::LookupByID` or fallback scans of `SpatialSnapshotStore::Snapshot()`. Never perform heavy engine lookups that can trigger engine locks while holding `m_mutex`.

---

## `SpatialSnapshotStore` & `SpatialActorSnapshot` (2 Hz Telemetry)

To eliminate heap allocations and prevent `WorldStore` copy-on-write churn during 2 Hz polling:

| Component | Design Detail |
| :--- | :--- |
| **`LoadedActorSample`** | Trivially copyable (`static_assert(std::is_trivially_copyable_v<LoadedActorSample>)`) per-actor sample storing `refId`, `baseId`, `parentCellId`, `currentLocationId`, `raceId`, 3D coordinates, `sex`, 16 `LoadedActorFlags` bits, and a fixed inline 64-byte (`kMaxDisplayNameBytes = 63`) UTF-8 `displayName` buffer. |
| **Sample Bitflags (`LoadedActorFlags`)** | `IsPlayer`, `HasCurrentProcess`, `Is3DLoaded`, `IsDead`, `IsDisabled`, `IsDeleted`, `IsChild`, `IsInCombat`, `IsInScene`, `IsMannequin`, `HasActorTypeNpc`, `IsPlayerTeammate`, `IsWerewolf`, `IsTrackedFaction`, `IsRegisteredAdult`, `IsGhost`. |
| **Immutable Sorted Vector** | `SpatialActorSnapshot` sorts samples ascending by `RefId` (`FinalizeSortAndDedupe`), enabling binary search (`Find`), squared-distance checks (`GetDistanceSquared`, `IsWithinRadius`), radius candidate scans (`ForEachNearbyCandidate`), and teammate queries (`GetPlayerTeammates`). |
| **Lock-Free Reader / Pooled Writer** | `SpatialSnapshotStore::Snapshot()` performs a lock-free `std::atomic<std::shared_ptr<const SpatialActorSnapshot>>::load(std::memory_order_acquire)`. `Publish()` runs under `publishMutex_`, scanning a pool (`kInitialPoolSlots = 4`, `kMaxPoolSlots = 16`, `kDefaultSampleReserve = 256`) for any buffer with `use_count() == 1`, issuing `std::atomic_thread_fence(std::memory_order_acquire)` to synchronize with the last reader before clearing and reusing it in-place. |
