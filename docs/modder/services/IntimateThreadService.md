# `IntimateThreadService` — Architecture & Behavioral Guide

**Layer**: Engine (`SKSE_Source/modules/engine`)  
**Sources**:
- [IntimateThreadService.h](../../../SKSE_Source/modules/engine/include/maras/engine/IntimateThreadService.h)
- [IntimateThreadService.cpp](../../../SKSE_Source/modules/engine/src/IntimateThreadService.cpp)
- [AppLifecycleCoordinator.cpp](../../../SKSE_Source/modules/app/src/AppLifecycleCoordinator.cpp)
- [Architecture Overview](../ARCHITECTURE.md)

---

## 1. Purpose & Responsibility

`IntimateThreadService` bridges third-party intimacy frameworks (e.g., OStim, SexLab) and M.A.R.A.S.'s infidelity, open-relationship, child-flee, and SkyrimNet narration systems. It tracks running scene threads, identifies potential cheaters and open-relationship participants against [`WorldStore`](WorldStoreAndCoSave.md), detects bystander walk-ins by cheated or open partners, records cheating incidents, and supplies active threat coordinates to [`ChildrenFleeService`](ChildrenFleeService.md).

---

## 2. Participant Evaluation & Exemptions

When `RegisterIntimateThread(framework, threadID, actors)` deduplicates valid participant `FormID`s, `EvaluateParticipants` reads an atomic `WorldStore::Snapshot()` (read-only CQS) and inspects every main-tier relationship (`Dating`, `Lover`, `Engaged`, `Married`) held by each participant:

1. **Group Scene Exemption**: If the committed partner is already a participant in the same thread, it is neither cheating nor an uninvolved bystander scenario.
2. **Co-Spouse Intimacy Exemption**: If the absent partner is the Player (`0x14`) and **every** other adult participant in the thread is also an active Player main-tier partner (no third-party outsider present), intimacy between co-partners does not constitute cheating on the Player.
3. **Open Relationship (`isOpen`)**: Absent partners whose edge has `isOpen = true` are routed into `OpenRelationshipWatcher` lists instead of `PotentialCheater` victims whenever `SettingsData::enableIntimateWalkIn_OpenRelationship` is enabled (default `true`). When disabled, open-relationship walk-in watching and events are suppressed.
4. **Player Polygamy Exemption**: When `SettingsData::enablePlayerPolygamy` is enabled, the Player (`0x14`) is never flagged as cheating during participant evaluation.
5. **Absent Closed Partners**: Remaining absent main-tier partners become cheating victims (`PotentialCheater`).

---

## 3. Walk-In Bystander Detection & Polling

- On registration, any thread with cheating or open-relationship potential starts a `Tick()` monitor (`kPollInterval = 1000 ms` driven by [`PollingService`](PollingService.md)).
- Each tick inspects active threads under `mutex_` and checks loaded nearby actors (line-of-sight / distance / cell proximity) for absent victims or open partners walking in:
  - **Victim Walk-In**: Triggers immediate cheating discovery (`AppLifecycleCoordinator::OnIntimateCheatingCaught`), which acquires `GetPapyrusMutex()`, invokes [`RelationshipUseCases`](RelationshipUseCases.md) to expose/record the incident, emits [`SkyrimNetMemoryService`](SkyrimNetMemoryService.md) infidelity memories + `ttm_cheating_caught` trigger (`SkyrimNet` availability gated at caller level), and pushes refreshes to [`UIDataBridge`](UIDataBridge.md) if the dashboard is open. On the Papyrus side (`TTM_MainController.OnMarasCheatingCaught`), assigning the player's partner to the mid-scene walk-in alias (`PlayersPartnerWalkInCheating` — ForceGreet `0x56C` without SkyrimNet, or watch package `0xDE8` with SkyrimNet while an OStim/SexLab scene is active on the player) is gated by `SettingsData::enableIntimateWalkIn_Cheating` (default `true`), so players can disable mid-scene interruptions without disabling cheating detection/recording.
  - **Open Partner Walk-In**: When `SettingsData::enableIntimateWalkIn_OpenRelationship` is enabled (default `true`), fires the open-relationship walk-in notification without punishing the couple as cheaters (`maras_open_relationship_walkin`, plus `ttm_open_relationship_walkin` when SkyrimNet is available), assigning `PlayersPartnerWalkInOpenRelationship` only while the player is still in an active OStim/SexLab scene. Choosing either reply in `TTM_DialoguesSexWalkInOpenRelationship` (`Join` or `Later` via `maras_sex_walkin_or_later`), joining the scene, ending the player's intimate thread (`CleanupOStimThread`/`CleanupSexLabThread`), or loading a save with no active player scene (`TTM_NpcsScenes.ReassertActiveSceneOnLoad`) clears active walk-in aliases and releases any `"maras_walkin"` OStimNet spectator suppression.
  - **External Spectator Suppression (`ostimnet_suppress_spectator` / `ostimnet_release_spectator`)**: On both initial OStim thread registration and subsequent thread updates (`RegisterIntimateThread` / `MarkIntimateThreadSexual`), `IntimateThreadService` suppresses eligible player walk-in partners (`"maras_thread"`) before `hadSex` flips `true` (so external spectator managers do not claim nearby partners during non-sexual intro poses) and overlap-safely releases them when the actor joins the thread or all suppressing threads end (`ClearIntimateThread`).
  - **Mid-Scene Joining (`TTM_AdultUtilsOStim::AddParticipant`)**: Checks `SKSE.GetPluginVersion("OStimHotSwap") != -1` first and uses `OStimHotSwap.AddActorToThread` when available. When **OStim Hot Swap** is not installed (or declines migration), falls back to verifying scene compatibility via `OLibrary.GetRandomFurnitureScene`/`GetRandomScene` before stopping the active thread and restarting it via `OThreadBuilder` with the expanded sorted actor array, preserving compatible furniture and auto-mode state.
- **Direct Infidelity Recording & Pending Intent Upgrade**: When a thread finishes or direct recording runs outside walk-in confrontation (`RecordCheatingIncidentDirect`), `WorldStore::Modify` appends the `AffairRecord` (`AffairType::Casual`, `AffairStatus::Ongoing`, `AffairStage::Physical`). If the cheater previously held a `ConfessTalking` pending partner intent, `WorldState::RecordCheatingIncident` upgrades it to `ConfessPhysical` and emits `maras_partner_intent_changed`, followed by [`FactionReconciler`](FactionReconciler.md) updates if the Player was the victim.

---

## 4. Integration & Lifecycle Invariants

- **Child Protection Hook**: `IntimateThreadService::Initialize()` registers `CollectSceneThreats` as [`ChildrenFleeService`](ChildrenFleeService.md)'s threat provider so active threads automatically push children out of the scene cell.
- **Shared Witness Exposure Check (`IsActorExposedToWitness`) & Optional Awww! Events**: `IntimateThreadService::IsActorExposedToWitness` is shared with `AwwwIntegrationService` (`Awww_TouchStarted` / `Awww_SceneEnded` SKSE mod events, registered at `kDataLoaded` only when `Awww.esp` or `AwwwApi::InterfaceV1` is detected):
  - **Caught-Kissing Witness Check**: On romantic Awww touches (`kiss`, `french`, `peck`, `lap`), `EvaluateAwwwRomanticTouchCheating` checks absent closed main-tier partners of the Player (exempt when `enablePlayerPolygamy` is enabled) and of the target NPC. If any closed partner is exposed nearby, MARAS records/exposes the cheating incident once per scene (emits `maras_cheating_caught` with `framework = "Awww"` and triggers `OnIntimateCheatingCaught` without adding child-flee threats) and calls `AwwwApi::Interrupt(..., endScene = true)` with a localized witness note (`hud.awww_interrupt_caught`).
  - **Scene-End Daily Affection**: `Awww_SceneEnded` runs `EvaluateAwwwSceneEndedAffection` (excluding family, exes, and asleep positive farming) and routes modest daily intimacy gains (clamped `[0.5, 6.0]` base per scene, `+1.0` for passive non-rough scenes `>= 3 s`) or penalties (`-5.0` on `end=fight`, `-2.0` on predominantly rough scenes) into `AffectionEventCoordinator::AddIntimacyAffection` under the existing `[-22, 22]` daily `"intimacy"` cap.
- **Player Intimacy & End-of-Thread Affection (`GiftAndIntimacyRules`)**: `RegisterIntimateThread` invokes pure `EvaluateIntimateThreadParticipants` to record deduplicated tracked non-player participants when the Player is present, excluding MARAS and vanilla `BGSRelationship` family members of the Player from both `playerIntimacyPartners` and end-of-thread affection. OStim scene changes and SexLab stage events call `HasIntimateThreadPlayerParticipants` and `MarkIntimateThreadSexual` when sexual actions occur. When `ClearIntimateThread` completes the thread, `AppLifecycleCoordinator::OnIntimateThreadEnded` runs `EvaluateIntimateThreadCompletion` (with the same family exclusion) and awards `15.0` base intimacy affection if sexual actions occurred (or `8.0` for non-sexual/foreplay threads).
- **Mid-Act Confronted Faction (`0x5C4`) Tracking**: For active threads with cheating/open potential (or upon in-scene exposure), `IntimateThreadService` manages `CheatingNpcCaughtFaction` (`0x5C4`) additions and overlap-safe removals directly on the main thread when all threads involving that actor end.
- **Session Reset**: `ClearAll()` clears active threads under `mutex_` on `kPreLoadGame` / revert and notifies [`ChildrenFleeService`](ChildrenFleeService.md).
- **Locking Discipline**: Thread maps are protected by an internal `std::mutex`; callers copy snapshots out before invoking Papyrus/SKSE mod events, `WorldStore::Modify`, faction changes, or `ChildrenFleeService::QueueRefresh()`.
