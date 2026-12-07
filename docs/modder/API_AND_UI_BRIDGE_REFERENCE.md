# M.A.R.A.S — Public APIs & UI Bridge Reference

This document provides the complete technical reference for external modders and developers integrating with M.A.R.A.S across three interfaces:
1. **C++ Public DLL API** ([MARAS_PublicAPI.h](../../SKSE_Source/modules/bridge_c_api/include/MARAS_PublicAPI.h)) for companion SKSE plugins.
2. **Papyrus Native API & ModEvents** ([MARAS.psc](../../Scripts/Source/MARAS.psc)) for Papyrus scripts.
3. **Magelight UI C++ $\leftrightarrow$ JS Bridge Protocol** ([UIDataBridge.h](../../SKSE_Source/modules/bridge_ui/include/maras/bridge_ui/UIDataBridge.h) & [uiBridge.ts](../../ui-src/src/store/uiBridge.ts)).

For in-game end-to-end verification using `MARAS.DumpStoredData` and console batch scenarios, see [INGAME_SANITY_TEST_SUITE.md](INGAME_SANITY_TEST_SUITE.md).

---

## 1. C++ Public DLL API (`MARAS_PublicAPI.h`)

Companion SKSE plugins (such as `MARASUnleashed.dll`) can query M.A.R.A.S state at native speed without going through the Papyrus VM by resolving exported `extern "C"` functions from `MARAS.dll` via `GetProcAddress` from `kDataLoaded` onwards.

### 1.1 Resolving Exported Functions
```cpp
#include "MARAS_PublicAPI.h"

using GetPermanentAffectionFn = int (*)(std::uint32_t);
GetPermanentAffectionFn g_getPermanentAffection = nullptr;

void ConnectToMARAS() {
    if (auto handle = GetModuleHandleW(L"MARAS.dll")) {
        g_getPermanentAffection = reinterpret_cast<GetPermanentAffectionFn>(
            GetProcAddress(handle, "MARAS_GetPermanentAffection"));
    }
}
```

### 1.2 Exported C Functions Summary
All exported queries are strictly read-only (`WorldStore::Snapshot()`, `SpatialSnapshotStore::Snapshot()`, `PerspectiveView::ForDashboard`), executing lock-free with uniform Intrigue Mode secrecy (`!revealSecretsInUI`):

| Exported Symbol | Signature | Description |
| :--- | :--- | :--- |
| `MARAS_GetPermanentAffection` | `int (uint32_t npcFormID)` | Returns permanent affection `[0..100]` for `npcFormID`, or `50` if not found. |
| `MARAS_GetDaysSinceLastAffection` | `float (uint32_t npcFormID)` | Returns game days since `npcFormID` last received an affection interaction, or `-1.0f` if never. |
| `MARAS_GetAllMarried` | `uint32_t (uint32_t* buf, uint32_t maxCount)` | Fills `buf` with up to `maxCount` married player spouse FormIDs and returns the total married count. |
| `MARAS_GetAllEngaged` | `uint32_t (uint32_t* buf, uint32_t maxCount)` | Fills `buf` with up to `maxCount` engaged player partner FormIDs and returns the total engaged count. |
| `MARAS_GetTemperament` | `MARAS_Temperament (uint32_t npcFormID)` | Returns `MARAS_Temperament` (`Proud = 0`, `Humble = 1`, `Jealous = 2`, `Romantic = 3`, `Independent = 4`), falling back to `DeceasedTable` or `Proud (0)` if unregistered. |
| `MARAS_GetStatusHistoryCount` | `uint32_t (uint32_t npcFormID, uint32_t targetFormID)` | Returns status history entry count for `(npcFormID, targetFormID)` (`0x14` for player), masked via `PerspectiveView::ForDashboard` when Intrigue Mode is active. |
| `MARAS_GetStatusHistoryEntry` | `bool (uint32_t npcFormID, uint32_t targetFormID, uint32_t index, uint8_t* outFromStatus, uint8_t* outToStatus, float* outTimestamp, uint32_t* outInitiatorFormID)` | Copies status transition entry at `index` (masked via `PerspectiveView::ForDashboard`; `outTimestamp` is fractional game days passed, or `-1.0f` for pre-existing relationships). Returns `false` if `index` is out of range. |
| `MARAS_GetTenantHouseFormID` | `uint32_t (uint32_t tenantFormID)` | Returns the FormID of the player home `tenantFormID` is assigned to, or `0`. |
| `MARAS_GetPlayerHouseTenants` | `uint32_t (uint32_t houseFormID, uint32_t* buf, uint32_t maxCount)` | Fills `buf` with up to `maxCount` tenant FormIDs for `houseFormID` and returns the total tenant count. |
| `MARAS_GetCurrentTeammates` | `uint32_t (uint32_t* buf, uint32_t maxCount)` | Fills `buf` with up to `maxCount` current player teammate FormIDs from `SpatialSnapshotStore::Snapshot()` (`PollingService`) and returns total count. |

---

## 2. Papyrus Native API (`MARAS.psc`)

All native functions are global methods on `Scriptname MARAS` declared in [PapyrusInterface.h](../../SKSE_Source/modules/bridge_papyrus/include/maras/bridge_papyrus/PapyrusInterface.h), registered in `MARAS::PapyrusInterface::RegisterPapyrusFunctions` ([PapyrusInterface.cpp](../../SKSE_Source/modules/bridge_papyrus/src/PapyrusInterface.cpp)), and implemented across seven translation units in `SKSE_Source/modules/bridge_papyrus/src/`: `PapyrusInterface.cpp`, `PapyrusRelationship.cpp`, `PapyrusHousehold.cpp`, `PapyrusChildren.cpp`, `PapyrusChildInteractions.cpp`, `PapyrusSettings.cpp`, and `PapyrusSkyrimNet.cpp`.

> [!IMPORTANT]
> **Strict CQS Read-Only Semantics**: Query natives (including `GetTrackedNpcHomeMarker`, `GetChildHomeMarker`, `GetNpcStatusName*`, `GetPermanentAffection`, `GetGuardians`, `IsSecretForBioFather`, `IsSecretForPartner`, and status/hierarchy queries) read `WorldStore::Snapshot()` / `SpatialSnapshotStore::Snapshot()` / `PerspectiveView` purely read-only without mutating persistent tables, syncing custody, lazy-registering actors, or placing missing markers. Mutating natives serialize writes through `GetPapyrusMutex()`.

### 2.1 Functional Sections in `MARAS.psc`

| Section | C++ Translation Unit | Key Global Functions | Description |
| :--- | :--- | :--- | :--- |
| **1. Core Registration & Queries** | `PapyrusInterface.cpp`, `PapyrusRelationship.cpp` | `RegisterCandidate`, `UnregisterNPC`, `IsNPCCandidate`, `GetTrackedNPCs`, `GetNPCsByStatus`, `IsNPCStatus` | Manages the tracked NPC roster and queries player-partner status (`IsNPCStatus` also accepts `"any"` / `"all"` wildcards). |
| **2. Pair-Keyed Relationships** | `PapyrusRelationship.cpp` | `PromoteNPCToStatus`, `PromoteNPCToStatusWith`, `IsNPCStatusWith`, `GetAllPartners`, `GetPartnersByStatus`, `GetRelationshipPartners`, `HasAnyPartner`, `MakeNpcDeceased`, `WasMarriedTo`, `WasEngagedTo`, `WasExOf` | Queries (`IsNPCStatusWith` accepts `"any"` / `"all"` wildcards) and mutates both Player-NPC and NPC-NPC relationships, plus deceased snapshots (`DeceasedTable`). |
| **3. Cheating, Affairs & Open Rel** | `PapyrusRelationship.cpp` | `IsRelationshipCheating`, `RecordCheating`, `SetCheatingDiscovered`, `HasCheatedOn`, `GetPairIsOpen`, `SetPairIsOpen`, `GetCheatingAffairStatus`, `SetCheatingAffairStatus`, `GetAffairStage`, `SetAffairStage`, `GetPartnerPendingIntent`, `ClearPartnerIntent`, `EvaluatePartnerHomeArrival` | Full infidelity lifecycle, 2-stage affair tracking (`talking` vs `physical`), partner force-greet intents, home-arrival agency evaluation, and directional open-relationship consent flags. |
| **4. Archetypes & Overrides** | `PapyrusRelationship.cpp` | `GetNpcCurrentTypeName`, `GetNpcCurrentTypeEnum`, `GetNpcTypes`, `SetNpcType`, `DetermineAllTypes` | Queries or overrides `socialClass`, `skillType`, and `temperament`. |
| **5. Spouse Hierarchy, Difficulty, Settlements & Buffs** | `PapyrusRelationship.cpp`, `PapyrusInterface.cpp` | `GetHierarchyRank`, `SetHierarchyRank`, `CalculateMarriageSuccessChance`, `ApplyDialogueLoversLedgerBonus`, `ShareSpouseIncome`, `ProcessDivorceSettlement`, `GetBrokeupTime`, `GetPlayerKiller`, `SetPlayerKiller`, `GetPlayerHadWedding`, `SetPlayerHadWedding`, `ShouldPromptSkipWedding`, `SetDontShowSkipWeddingMessage`, `NotifyEngagementCeremonyStarted`, `GetSpouseMultiplier`, `GetFollowersMultipliers`, `GetPermanentMultipliers`, `GetBonusCount`, `GetBonusPerk`, `GetBonusPerkValue` | Controls polygamy hierarchy (`0..2` + `3+`), marriage complexity probability, optional `TT_LoversLedger` dialogue chance refresh, daily spouse income share, divorce settlement modal/bounty execution, relationship cooldown/wedding flags, and `SpouseBuffRules` / `bonuses.json` multipliers. |
| **6. Affection System** | `PapyrusRelationship.cpp` | `GetAffection`, `GetPermanentAffection`, `SetPermanentAffection`, `AddAffection`, `ApplyDailyAffection`, `SetAffectionMinMax`, `SetAffectionDecayMultiplier`, `GetAffectionDecayMultiplier` | Reads/modifies affection (`0..100`), evaluates daily decay/growth, and exposes affection decay multipliers (`AffectionEventCoordinator`). Gift, sleep, intimate-thread, and fertility conception/birth/loss/growth affection updates execute directly in C++ (`GiftMenuEventSink`, `SleepEventSink`, `IntimateThreadService`, and `FertilityLifecycleCoordinator`). |
| **7. Player Housing, Markers & Assets** | `PapyrusHousehold.cpp` | `RegisterPlayerHouseCell`, `GetAllPlayerHouses`, `GetCurrentPlayerHouseFormID`, `RegisterTenantInPlayerHouse`, `RemoveTenantFromPlayerHouse`, `GetTrackedNpcHomeMarker`, `SetTrackedNpcHomeMarker`, `GetChildHomeMarker`, `GetTrackedTemporaryActors`, `GetChildrenAssignedToHouseById`, `FillCustomHouseSandboxAliases`, `ShareHouseWithPlayer`, `StopShareHouseWithPlayer`, `IsHouseSharedWithPlayer`, `GetNpcOriginalHouseCenterMarker`, `GetNpcBeds` | Multi-home tenant registry (supporting location-keyed and cell-keyed custom houses), read-only CQS marker and temporary-actor persistence queries (`GetTrackedNpcHomeMarker`, `GetChildHomeMarker`, `GetTrackedTemporaryActors`), custom child-marker alias backfilling onto `TTM_ChildrenSandbox`, and shared spouse cell management (including native `0x7B`/`0x7F` faction updates, door unlocking, key granting, and stop-reason HUD notifications). |
| **8. Children, Paternity Secrets, Fertility Lifecycle & Names** | `PapyrusChildren.cpp` | `RegisterChildActor`, `GetGuardians`, `SetChildGuardian`, `GetBioMother`, `GetBioFather`, `SetBioMother`, `SetBioFather`, `GetChildTrainingClass`, `GetChildSavedRaceIndex`, `ResolvePaternitySecret`, `ResolvePaternitySecretForPartner`, `ResolvePaternitySecretForBioFather`, `RevealPregnancyToPartner`, `SetPaternitySecretEdges`, `IsSecretForBioFather`, `IsSecretForPartner`, `IsPregnancySecretForPartner`, `GenerateRandomChildName`, `GenerateRandomCritterName`, `OnFertilityConception`, `OnFertilityProgressStatus`, `OnFertilityLaborStarted`, `OnFertilityBirth`, `OnFertilityPregnancyLoss`, `OnFertilityChildGrewUp`, `OnFertilityChildGrewUpActor`, `OnFertilityChildSentToTraining`, `OnFertilityChildFinishedTraining`, `OnFertilityAdultChildSpawned`, `ReconcileBeeingFemaleUnbornState`, `ReconcileFmrUnbornState`, `GetExternalFertilityUnbornMothers`, `GetExternalFertilityNewbornMothers`, `PromoteFmrWandererInfantForSpawn`, `CheckPhysicalInfantsGrowth`, `GrowInfantToChildFromDashboard`, `FindFertilityInfantForSpawn`, `ResolveFertilitySpawnSyntheticId`, `RegisterNpcFertilityChildSpawn`, `GetFertilitySpawnCoSpouse`, `MigrateCompletedFmrNpcChild`, `IsMorwhaAvailable`, `TrySpawnMorwhaChild`, `TrySpawnMorwhaAdultChild`, `TrySwapBeeingFemaleChildWithMorwha`, `CleanupParkedTrainingSource` | Global child lineage, slot-neutral guardian slots (`guardianA/B`), synthetic ID migration, Stage 2–4 training metadata, two-phase pregnancy/paternity secret state machine, race/species name pools, unified C++ fertility mod (FMR / Beeing Female NG) lifecycle, missed-birth/wanderer reconciliation & `'FRT1'` multi-fetus birth-batch orchestration (`FertilityLifecycleCoordinator` / `FertilityLifecycleRules`), and primary M.O.R.W.H.A child/adult spawning & BF Stage 2 auto-swap (`ChildSpawnCoordinator`). |
| **9. Household Children** | `PapyrusChildren.cpp`, `PapyrusChildInteractions.cpp` | `AssignChildToHouse`, `IssueChildOrder`, `ResetChildForceGreeting`, `AssignChildPet`, `AssignChildCritter`, `SetChildPetBanned`, `SetChildCritterBanned`, `IsChildBlockedFromAdoption`, `GetChildAdoptionBlockReason`, `GetAllPlayerChildren`, `GetChildrenAssignedToHouse`, `SelectChildForcegreetEvent`, `CommitNameCallingForcegreet`, `SelectGenericChildForcegreetFallback`, `EvaluateChildPetSuitability`, `SpawnChildTransientCritter`, `AdoptChildTransientCritter`, `DismissChildTransientCritter`, `GetChildPoorCounter`, `ProcessChildAllowance`, `ProcessChildPoorGift`, `ProcessChildRegularGift`, `RefillChildChestFromLists`, `GetPendingChildGiftItems`, `ConsumePendingChildGiftCounts` | Household child residence, timed orders (`Variable06`), force-greets (`Variable07`), independent per-child pets/critters, read-only CQS quest-protection queries (`IsChildBlockedFromAdoption`, `GetChildAdoptionBlockReason`), welcome-home forcegreet selection, pet suitability evaluation, `'PLC1'` transient critters, allowance/`PoorCounter`, tiered gift math, synchronous `GiftMenuEventSink` child gift buffering (`GetPendingChildGiftItems` / `ConsumePendingChildGiftCounts`), and child chest refills (`ChildForcegreetRules`, `ChildInteractionCoordinator`). |
| **10. Matchmaking, Banter, OStim, Flee & Modals** | `PapyrusInterface.cpp` | `FindBanterCoupleCandidates`, `RegisterIntimateThread`, `ReportIntimateInteraction`, `IsIntimateThreadTracked`, `HasIntimateThreadPlayerParticipants`, `MarkIntimateThreadSexual`, `ClearIntimateThread`, `FleeChildrenFromPlayerCell`, `StopChildrenFleeing`, `ShouldTriggerSkyrimNetNarration`, `RegisterSkyrimNetEvent`, `ShowConfirmationModal`, `ShowSkipWeddingModal`, `ShowDivorceSettlementModal`, `ShowChooseHomeModal`, `ShowChooseAdoptionSpouseModal`, `ShowDebugStatusModal`, `ShowChildMigrationAuditModal` | Banter candidate discovery, main-thread OStim/SexLab walk-in detection with native `0x5C4` faction and end-of-thread affection tracking, intimate-scene child fleeing (`ChildrenFleeService`), SkyrimNet narration proximity check & raw event bridge (`PublicRegisterEvent`), and latent UI modals. |
| **11. Settings, Localization, Diagnostics & Magelight UI** | `PapyrusSettings.cpp`, `PapyrusInterface.cpp` | `ShowUI`, `HideUI`, `IsUIVisible`, `DumpStoredData`, `ReportMigrationIssue`, `Log`, `NotifyLocalized`, `TranslateKey`, `GetSettingBool`, `GetSettingInt`, `GetSettingFloat`, `SetSettingBool`, `SetSettingInt`, `SetSettingFloat`, `IsSettingsMigrated`, `MarkSettingsMigrated`, `SetIsMigrating`, `IsMigrating`, `GetEnablePolygamy`, `SetEnablePolygamy`, `GetDisablePolygamyQuest`, `SetDisablePolygamyQuest`, `GetShouldUseSkyrimNetDecisions` | Controls the Magelight UI web view, localized HUD notifications and string resolution (`LocalizationService`), tagged JSON diagnostics (`MARAS.DumpStoredData(tag)`), persistent save-migration error reporting (`MARAS.ReportMigrationIssue`), severity-mapped Papyrus logging (`0=trace..4=error`), polygamy toggles, legacy migration flags, and reads/writes C++ `SettingsData` (`'CNFG'`). |
| **12. Dialogue Prompts & SkyrimNet Action/Event Bridge** | `PapyrusInterface.cpp`, `PapyrusSkyrimNet.cpp` | `GetDialoguePrompt`, `ApplyDialoguePromptBegin`, `ApplyDialoguePromptEnd`, `GetDivorceResolutionQuestStage`, `ExecuteProposeRelationshipAction`, `ExecuteConsiderRelationshipAction`, `ExecuteBreakupRelationshipAction`, `ExecuteSetOpenRelationshipAction`, `ExecuteAnnouncePregnancyAction`, `ExecuteRevealChildSecretAction`, `ExecuteDiscoverChildPaternityAction`, `ExecuteConfessAffairAction`, `ExecuteExposeAffairAction`, `ExecuteResolveAffairAction`, `PrepareBanterScene`, `PlanBanterCheatingFallback`, `PlanCaughtCheatingSceneIndex`, `MuteBanterSceneParticipants`, `UnMuteBanterSceneParticipants`, `RestoreMovedBanterSceneNpcs`, `NotifyBanterSceneStarted`, `NotifyBanterSceneEnded`, `CommitDeferredBanterExposureOnStartFailure`, `SuppressNextActionNarration`, `DirectNarration`, `RegisterPolygamyBlessing`, `RegisterProposalDecision` | Resolves canonical English prompt templates from `SKSE/Plugins/MARAS/promptStrings.json` (`PromptStringsLoader`, replacing `JsonUtil`), evaluates `TTM_DialogueManagerMisc` begin/end transitions (`DialogueOutcomeCoordinator` / `DialogueAndActionRules`), executes the `4` latent + `6` synced Actions v2 `TTM_Actions.psc` handlers natively via `SkyrimNetActionCoordinator` (FormID-backed choice keys), orchestrates couple banter preparation, player-partner scene proximity interruption + post-unmute spouse $\rightarrow$ Player reaction, start-failure rollback/exposure recovery, fallbacks, XMarker relocation, and filter-faction mutes via `BanterSceneCoordinator`, and routes `ttm_*` events (`EventDispatchPlan` + `SkyrimNetEventPayloads` + `steady_clock` suppression). |

### 2.2 SKSE ModEvents Emitted by C++

When C++ state changes (via UI Dashboard actions, `PollingService` / `IntimateThreadService`, or workflow coordinators), `MARAS.dll` dispatches lowercase SKSE `ModCallbackEvent` notifications via `EmitModCallbackEvent` for Papyrus quests, scenes, and third-party Papyrus scripts (internal SkyrimNet `ttm_*` event emission now executes directly in C++ via `SkyrimNetEventService` instead of Papyrus relay handlers):

| ModEvent Name | Arguments (`strArg`, `numArg`, `sender`) | Primary Emitter / Purpose |
| :--- | :--- | :--- |
| `maras_status_changed` | `strArg = lowerStatus`, `numArg = statusEnum`, `sender = partnerActor` | `RelationshipUseCases` — notifies external Papyrus quests/mods of Player $\leftrightarrow$ NPC relationship changes (`TTM_MainController` subscribes to `maras_status_changed_full`). |
| `maras_status_changed_full` | `strArg = jsonPayload` (`initiator`, `acceptor`, `initiatorName`, `acceptorName`, `status`), `numArg = statusEnum`, `sender = actor` | `RelationshipUseCases` — rich NPC-NPC / Player relationship change notification. |
| `maras_change_affection` | `strArg = tierOrThreshold`, `numArg = delta`, `sender = npcActor` | `RelationshipUseCases` — notifies affection threshold/score changes. |
| `maras_hierarchy_changed` | `strArg = action` (`"promote"`, `"demote"`, etc.), `numArg = rankDelta`, `sender = npcActor` | `RelationshipUseCases` — syncs spouse hierarchy changes (`C++ BuffReconciler` runs automatically). |
| `maras_open_relationship_changed` | `strArg = jsonPayload`, `numArg = isOpen ? 1 : 0`, `sender = partnerActor` | `RelationshipUseCases` — notifies open/closed pair policy changes for external Papyrus listeners. |
| `maras_affair_exposed` / `maras_affair_resolved` | `strArg = jsonPayload`, `numArg`, `sender = partnerActor` | `RelationshipUseCases` — affair confession/exposure and resolution notifications for external Papyrus listeners. |
| `maras_cheating_caught` | `strArg = jsonPayload`, `numArg = threadID`, `sender = victimActor` | `IntimateThreadService` — walk-in cheating interruption during OStim/SexLab scenes. |
| `maras_open_relationship_walkin` | `strArg = jsonPayload`, `numArg = threadID`, `sender = witnessActor` | `IntimateThreadService` — permissive walk-in quest/notification trigger for consented open pairs. |
| `maras_partner_intent_changed` | `strArg = intentName` (`"none"`, `"suggest_open"`, `"suggest_close"`, `"confess_talking"`, `"confess_physical"`), `numArg = PartnerIntentType`, `sender = PartnerActor` | `AgencyWorkflowCoordinator` / `IntimateThreadService` — partner force-greet & intent package triggers. |
| `maras_partner_home_arrival_event` | `strArg = jsonPayload` (`partnerFormId`, `loverFormId`, `scenario`, `affairStage`, `isOpenRelationship`, `targetLocationFormId`, `targetMarkerFormId`, `targetLocationName`), `numArg = isPriorityIntent`, `sender = PartnerActor` | `AgencyWorkflowCoordinator` — Home-Arrival Scenes, `TTM_PartnerAway` quest, and force-greets. |
| `maras_banter_scene_trigger` | `strArg = jsonPayload` (`actorA`, `actorB`, `partnerPresent`), `numArg = partnerPresent`, `sender = actorA` | `AgencyWorkflowCoordinator` — initiates CK couple banter scenes (`TTM_NpcsScenes`). |
| `maras_interrupt_banter_scene` | `strArg = ""`, `numArg = sceneKind`, `sender = None` | `BanterSceneCoordinator` — stops an active player-partner vanilla banter scene (`TTM_NpcsScenes.InterruptActiveScene`) when the Player approaches closely so participants unmute and the spouse can react immediately. |
| `maras_actor_died` / `maras_child_died` / `maras_child_pet_died` | `strArg = ""`, `numArg = isPlayerKiller ? 1 : 0`, `sender = victimActor` | `LineageUseCases` (`OnActorDeath`) — death/bereavement & inheritance workflows. |
| `maras_child_event` / `maras_child_chest_event` / `maras_spawn_synthetic_child` | `strArg = jsonOrAction` (`maras_child_event` includes `eventType` and integer `childId` alongside `event`/`child`), `numArg = childIdOrFlag`, `sender = guardianOrChild` | `LineageUseCases` / `PlayerChildrenEngineOps` / `UIDataBridge` — child chest state, UI child spawning, and public child lifecycle notifications. |
| `maras_paternity_secret_resolved` | `strArg = outcome`, `numArg = childID`, `sender = None` | `PaternityWorkflowCoordinator` / `LineageUseCases` / `SkyrimNetDecorators` — external ModEvent notification for paternity discovery/reveal. |
| `maras_dialogue_opened` / `maras_day_changed` / `maras_teammate_*` | `strArg = ""`, `numArg = newDay` (`maras_day_changed`), `sender = npcOrNone` | `DialogueEventSink` / `PollingService` — dialogue globals refresh, midnight ticks, and follower deltas (`maras_teammate_change`, `maras_teammate_added`, `maras_teammate_removed`). |
| `maras_stop_polygamy_quest` / `maras_verify_intimate_thread` | `strArg`, `numArg`, `sender` | `SettingsCoordinator` (`disablePolygamyQuest`) & `IntimateThreadService`. |
| `maras_track_shared_home` / `maras_player_house_cell_changed` | `strArg = ""`, `numArg = houseFormId` (`maras_player_house_cell_changed`), `sender = spouseActorOrNone` | `PropertyCoordinator` (starts `TTM_CheckSpouseHome` quest marker on a shared spouse home) & `PropertyInspector` (triggers `TTM_ServiceChildrenLogic.OnPlayerCustomHouseCellChanged` on entering a cell-keyed custom house). |
| `maras_sync_persisted_actors` | `strArg = ""`, `numArg = 0.0`, `sender = None` | `TemporaryActorPersistence` — prompts `TTM_MainController` to declaratively rebuild its `persistedTempActors` Papyrus array via `MARAS.GetTrackedTemporaryActors` so tracked non-persistent (`Temporary`) NPCs/children stay loaded across cell unloads and are released when unregistered, removed, deceased, or done training. |

---

## 3. UI C++ $\leftrightarrow$ JS Bridge Architecture (Magelight UI)

The React/Vite dashboard (`ui-src/`, compiled into `Magelight/MARAS/views/MARAS/index.html`) communicates asynchronously with `UIManager` and `UIDataBridge` ([UIDataBridge.h](../../SKSE_Source/modules/bridge_ui/include/maras/bridge_ui/UIDataBridge.h) & [uiBridge.ts](../../ui-src/src/store/uiBridge.ts)).

```mermaid
sequenceDiagram
    participant React as React Component (ui-src/src/pages/*)
    participant Store as Zustand Store (useMarasStore.ts)
    participant BridgeJS as uiBridge.ts (window.marasAction)
    participant UIMgr as UIManager (C++)
    participant DataBr as UIDataBridge (C++)
    participant GameThread as Game Thread (PostGameTask / ScopedMainThreadTask)

    React->>Store: User triggers Action (e.g. Assign Relationship, Relocate Family)
    Store->>BridgeJS: sendMarasAction("assignRelationship", { formId, ... })
    BridgeJS->>UIMgr: window.marasAction(JSON string)
    UIMgr->>GameThread: PostToGameThread (SessionEpoch-guarded)
    GameThread->>DataBr: HandleAction("assignRelationship", payload)
    DataBr->>DataBr: Mutate WorldStore via App UseCases & Project via PerspectiveView::ForDashboard
    DataBr->>UIMgr: SendToUI("receiveMARASOverview" / "onStatusChanged", jsonStr)
    UIMgr->>Store: Update Zustand state slices via window.* handlers
    Store->>React: Re-render UI
```

### 3.1 C++ $\leftrightarrow$ JS Callbacks & Inbound Actions (`UIDataBridge`)
Before invoking any JavaScript function, `UIManager` verifies `IsInitialized()`, `IsDomReady()`, and `IsViewValid()` (queuing pre-DOM-ready calls until `ViewDomReady`). All dashboard payloads project secrets through `PerspectiveView::ForDashboard` (uniform world-wide Intrigue Mode masking when `!revealSecretsInUI`, with no `0x14` Player exemption):
- **Outbound C++ $\rightarrow$ JS Handlers (`window.*` in `uiBridge.ts`)**:
  - Snapshots, Localization & Searches: `receiveMARASLocale` (active & available language metadata, optional `fontFamily` override, and merged `ui_*` dictionary strings), `receiveMARASOverview` (overview summary, household, children, affairs, deduplicated `chronicleEvents`, settings), `receiveMARASBuffs`, `receiveMARASProperties` (current player location status, player-owned properties with capabilities/linked cells/multi-spouse shops/family units/city POIs/custom child markers, and shared spouse properties), `receiveMARASCompatibility` (auto-detection toggles, active quest event patches with live stage completion, and managed NPC compatibility rules), `receiveMARASNpcHistory` (per-actor masked personal history entries, `todayDailyAffection`, and optional chronological SkyrimNet memories), `receiveNPCList`, `receiveAllSkyrimNPCs`, `receiveNPCDetail` (including per-NPC `compatibility` metadata and bound quest hooks), `receiveNPCSearchResults`, `receiveMatchmakingResults`, `receiveMatchmakingSettings`, `receiveGeneratedMemories`, `receiveSettingsPresets`, `receiveSettingsClipboardPreview`.
  - Real-time Mutations & Lifecycle: `onAffectionChanged`, `onStatusChanged`, `onHierarchyChanged`, `onChildUpdated`, `onChildRemoved`, `onChildPromoted`, `onActionRejected`, `onDataDumpCompleted`, `onNPCIndexDumpCompleted`, `onSettingsPresetResult`, `openMARAS`, `closeMARASView`, `onGamePausedChanged`, `onNativeHotkeyEnabledChanged`, `showMARASModal`, `clearMARASModal`.
- **Inbound JS $\rightarrow$ C++ Actions (`window.marasAction`)**:
  - Lifecycle, Localization & Queries: `uiReady`, `reloadLocalization`, `modalResponse`, `fetchOverview`, `fetchHouseholdBuffs`, `fetchProperties`, `fetchCompatibilityData`, `fetchNPCList`, `fetchAllSkyrimNpcs`, `fetchNPCDetail`, `fetchNPCHistory`, `fetchMatchmakingData`, `closeUi`, `setGamePaused`, `searchNPCs`.
  - Property & Shared Home Management: `registerCurrentLocationAsHouse`, `moveHouseMarkerToPlayer`, `renameHouse`, `linkCurrentCellToHouse`, `unlinkCellFromHouse`, `unregisterHouse`, `rescanHouse`, `evacuateHouse`, `assignFamilyToHouse`, `setTenantScheduleMode`, `teleportPlayerToHouse`, `teleportPlayerToSharedCell`, `summonTenantsToHouse`, `stopShareHouseWithPlayer`, `markSharedHouseOnMap`, `placeCustomChildMarker`, `bindNearestChildChest`, `clearCustomChildMarker`.
  - Compatibility & Patch Controls: `setCompatibilityAutoSetting`, `setNpcCompatibilityFlag`, `resetNpcCompatibilityOverrides`, `setQuestEventEnabled`, `syncQuestEventNow`.
  - Relationship & Archetype Mutations: `setAffection`, `setSocialClass`, `setSkillType`, `setTemperament`, `setPairIsOpen`, `setHierarchyRank`, `assignRelationship`, `removeRelationship`, `updateSetting`.
  - Household, Children, Teleports & Dumps: `teleportPlayerToNpc`, `teleportNpcToPlayer`, `fleeChildrenFromCell`, `setChildCritterBanned`, `setChildPetBanned`, `dismissChildCritter`, `dismissChildPet`, `addChild`, `removeChild`, `updateChild`, `spawnChild`, `sendChildToTraining`, `completeChildTraining`, `relocateFamilyUnit`, `setPaternitySecretEdges`, `evaluateChildSecret`, `setChildQuestProtectionUnblocked`, `setModQuestProtectionIgnored`, `setNPCCurrentHome`, `setNPCStayAtHome`, `dumpData` (optional `{ tag }` payload forwarded to `DumpStoredData`), `dumpNPCIndex`.
  - SkyrimNet Matchmaking Actions: `skyrimNetMatchSuggest`, `skyrimNetGlobalMatchSuggest`, `generateMatchMemories`, `updateMatchmakingSettings`.
  - Named Settings Presets (`SettingsPresetBridge` $\leftrightarrow$ `SettingsPresetService`): `listSettingsPresets`, `exportSettingsPreset`, `applySettingsPreset`, `deleteSettingsPreset`, `setDefaultSettingsPreset`, `copySettingsPreset`, `readSettingsClipboard`, `importSettingsJson`, `resetSettingsToDefaults`.

### 3.2 Frontend Gating Rule (`ui-src/`)
All SkyrimNet-specific controls in `ui-src/` inspect `useMarasStore(s => s.settings.hasSkyrimNet)`:
- **Navigation tabs / settings sections** exclusive to SkyrimNet are hidden when `!hasSkyrimNet`.
- **Action buttons / toggles** that require SkyrimNet LLM evaluation are disabled with a tooltip explaining that `SkyrimNet.dll` is required.

### 3.3 Standalone UI Modal Protocol (`ModalManager` $\leftrightarrow$ `useModalStore`)
`ModalManager` ([ModalManager.h](../../SKSE_Source/modules/bridge_ui/include/maras/bridge_ui/ModalManager.h)) provides a generic FIFO-queued modal system rendered inside the shared `MARAS/views/MARAS/index.html` view (`<ModalHost />`) independently of `<DashboardLayout>`:
- **Independent Mounting & Locked Focus**: When a modal is queued while the dashboard is closed, only `<ModalHost />` mounts in the web view. `UIManager::SyncViewVisibilityAndFocus()` calls `ShowView(view_, true)`, raises the view, captures Escape (`SetEscapeCapture(view_, true)`), and calls `RequestUIMode(view_, flags)` with `kUIModeFlagPause` so the game pauses cleanly and the modal remains resolvable only via its control buttons rather than closing unexpectedly via `Esc` or the dashboard toggle hotkey.
- **Outbound Modal Dispatch (`C++ -> JS`)**: `ModalManager::SendActiveModalToUI()` invokes `window.showMARASModal(modalJson)` with a declarative schema (`modalId`, `modalType`, `title`, `subtitle`, `message`, `tone`, `size`, `controls` (`checkbox`, `select`, `text`, `checklist`, `infobox`), `buttons`, and optional `customData`), and `window.clearMARASModal()` when the modal queue empties.
- **Inbound Modal Resolution (`JS -> C++`)**: Selecting a control button dispatches `sendMarasAction("modalResponse", { modalId, buttonId, buttonIndex, values })`, which `UIDataBridge` routes via `UIManager::PostToGameThread` to `ModalManager::HandleModalResponse` on the SKSE main game thread to advance the queue, restore focus/pause state, and invoke the `SessionEpoch`-guarded `ModalCallback`.


