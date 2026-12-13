# `AgencyWorkflowCoordinator` & Autonomous NPC Agency — Architecture & Behavioral Guide

**Layers**: App (`SKSE_Source/modules/app`), Domain Agency (`SKSE_Source/modules/domain_agency`), Engine (`SKSE_Source/modules/engine`)  
**Sources**:
- [AgencyWorkflowCoordinator.h](../../../SKSE_Source/modules/app/include/maras/app/AgencyWorkflowCoordinator.h) / [AgencyWorkflowCoordinator.cpp](../../../SKSE_Source/modules/app/src/AgencyWorkflowCoordinator.cpp)
- [FamilyLifecycleCoordinator.h](../../../SKSE_Source/modules/app/include/maras/app/FamilyLifecycleCoordinator.h) / [FamilyLifecycleCoordinator.cpp](../../../SKSE_Source/modules/app/src/FamilyLifecycleCoordinator.cpp)
- [FamilyLifecycleRules.h](../../../SKSE_Source/modules/domain_agency/include/maras/domain/agency/FamilyLifecycleRules.h) / [FamilyLifecycleRules.cpp](../../../SKSE_Source/modules/domain_agency/src/FamilyLifecycleRules.cpp)
- [BanterSceneCoordinator.h](../../../SKSE_Source/modules/app/include/maras/app/BanterSceneCoordinator.h) / [BanterSceneCoordinator.cpp](../../../SKSE_Source/modules/app/src/BanterSceneCoordinator.cpp)
- [AsyncLlmBatchRunner.h](../../../SKSE_Source/modules/app/include/maras/app/AsyncLlmBatchRunner.h) / [AsyncLlmBatchRunner.cpp](../../../SKSE_Source/modules/app/src/AsyncLlmBatchRunner.cpp)
- [PartnerAgencyEvaluator.h](../../../SKSE_Source/modules/domain_agency/include/maras/domain/agency/PartnerAgencyEvaluator.h) / [MatchmakingRules.h](../../../SKSE_Source/modules/domain_agency/include/maras/domain/agency/MatchmakingRules.h) / [NpcMatchmaker.h](../../../SKSE_Source/modules/domain_agency/include/maras/domain/agency/NpcMatchmaker.h)
- [BanterPlanner.h](../../../SKSE_Source/modules/domain_agency/include/maras/domain/agency/BanterPlanner.h) / [BanterSceneStarter.h](../../../SKSE_Source/modules/engine/include/maras/engine/BanterSceneStarter.h)
- [EncounterTemplate.h](../../../SKSE_Source/modules/domain_agency/include/maras/domain/agency/EncounterTemplate.h) / [EncounterConfigLoader.h](../../../SKSE_Source/modules/engine/include/maras/engine/EncounterConfigLoader.h)
- [Architecture Overview](../ARCHITECTURE.md)

---

## 1. Purpose & Responsibility

`AgencyWorkflowCoordinator` orchestrates M.A.R.A.S.'s autonomous living-world systems on top of four pure domain evaluators and three engine helpers:
1. **NPC-to-NPC Matchmaking (`MatchmakingRules` + `NpcMatchmaker`)**: Periodic relationship formation, progression, open/close toggles, and breakups between autonomous Skyrim NPCs, plus UI dashboard match suggestions.
2. **Player Partner Agency (`PartnerAgencyEvaluator` + `EncounterTemplate`)**: Autonomous partner temptations, secret vs. open affairs, confession/open-suggestion home-arrival intents, and immersive tavern/letter encounters (`encounters/*.json`).
3. **Ambient Couple Banter (`BanterPlanner` + `BanterSceneStarter`)**: Location-filtered, cooldown-gated ambient dialogue scenes triggered between nearby romantic couples.
4. **Resilient Batch Execution (`AsyncLlmBatchRunner`)**: Shared epoch-safe LLM batch orchestration with standalone retry modals on request/JSON failures.

---

## 2. Subsystems & Decision Flows

### 2.1 Autonomous & UI Matchmaking
- **Scheduled Startup & Interval Gate (`EvaluateScheduledMatchmakingGate`)**: Blocks autonomous scheduled matchmaking while `initialRelationshipScanDone` is false (new-game chargen deferral), seeds `lastMatchmakingDay` on initial scan completion and on unseeded/backwards-clock saves instead of firing on Day 0/1, and enforces `matchmakingIntervalDays` before dispatching a scheduled batch.
- **Eligibility & Orientation (`MatchmakingRules`)**: Filters out dead, synthetic child, Player-committed (`IsMainTierStatus`), and per-NPC cooldown actors (`matchmakingNpcCooldownDays`), enforcing all seven configured `MatchmakingOrientation` pairings (`Any`, `Heterosexual`, `Homosexual`, `Gay`, `Lesbian`, `HeteroAndGay`, `HeteroAndLesbian`).
- **Dual Mode Execution (`NpcMatchmaker` & SkyrimNet)**:
  - When `IsSkyrimNetAvailable()` is true (caller-level gate), runs SkyrimNet LLM matchmaking or SkyrimNet Decisions API verification (`EvaluateMatchmakingVerify`) and optional memory previewing via [`SkyrimNetMemoryService`](SkyrimNetMemoryService.md).
  - When SkyrimNet is unavailable (or `simulateNoSkyrimNet`), executes deterministic weighted slot rolls (`RollActionSlots` bounded by configurable `diceRollChance*` weights, capped at 3 slots per action kind per cycle) against eligible pairs (`FindEligiblePairForSlot`).

### 2.2 Player Partner Agency & Letter Encounters
- **Immunity Gates (`IsPartnerAgencyCheatingAllowedByImmunities`)**: Evaluates deceased status, minimum relationship age, open/polygamy guards, shared-children stability, affection thresholds, and active follower protection before rolling partner agency.
- **Pending Partner Intents & Home Arrival**: Scheduled checks can assign `PartnerIntentType` (`ConfessTalking`, `ConfessPhysical`, `SuggestOpen`) or send the partner to a nearby inn/tavern for a letter scenario. On arrival in a Player home cell (`ProcessPartnerHomeArrival`), `AgencyWorkflowCoordinator` reads an immutable catalog snapshot (`std::shared_ptr<const EncounterTemplateCatalog>`) from `EncounterConfigLoader`:
  - `EncounterConfigLoader` parses `Data/SKSE/Plugins/MARAS/encounters/*.json` (`cheating_physical_letter.json`, `cheating_talking_letter.json`, `open_date_away.json`) along with sorted drop-in patches in `Data/SKSE/Plugins/MARAS/encounters/overrides/*.json`, and atomically publishes a `shared_ptr<const EncounterTemplateCatalog>`.
  - `RenderEncounterTemplate` selects temperament-specific copy (`salutation`, `premise`, `clue`, `signOff`) and substitutes `{partner}`, `{player}`, `{location}`, and `{lover}` (hiding `{lover}` behind `"someone"` unless `allowLoverNameToken` is set), rendering a standalone modal via [`ModalManager`](ModalManager.md) and emitting `maras_partner_home_arrival_event`.

### 2.3 Ambient Couple Banter (`BanterPlanner`, `BanterSceneStarter` & `BanterSceneCoordinator`)
- Scans loaded actors around the Player using `SpatialActorSnapshot::ForEachNearbyCandidate` (excluding children, teammates, ghosts, dead/deleted/disabled actors, actors in combat or active scenes, and deceased records).
- Validates qualifying pair statuses (`Dating`, `Lover`, `Engaged`, `Married`), `SettingsData::enableScenes_LocType*` cell location keyword toggles, and couple cooldowns (`(scenesCooldownHours * 2.0) / 24.0` days in `CooldownTable::banterCoupleCooldowns`).
- `BanterSceneStarter` uses a thread-local PRNG (`ThreadLocalEngineRng`) and starts the engine `TESScene` cleanly on eligible nearby pairs.
- When `TTM_NpcsScenes` runs a banter or forced cheating/open-date scenario, `BanterSceneCoordinator` plans the scene/variant, relocates off-cell actors via XMarkers tracked in `'BNT1'` (`movedSceneActors`) and returns them on location change, exposes discovered affairs, computes intimate fallback and caught-cheating scene indices, and manages `SkyrimNet_Filter` (`0x12DB`) mutes + stale-mute recovery on save load (`skyrimNetMutedActors` in `'BNT1'`).
- **Player-Partner Vanilla Scene Proximity Interruption & SkyrimNet Reaction**: When a 2-person vanilla `TTM_NpcsScenes` dialogue scene involves an active Player romantic partner (`ResolvePlayerPartnerInBanterScene`, excluding 3-person NPC-victim `CheatingDiscovered`/`CheatingCaught` scenes), `PrepareBanterScene` defers Player-victim affair exposure (`deferExposureNpc1`/`deferExposureNpc2`) until the Player actually catches or witnesses the scene (preventing premature cell-entry affection drops and competing narrations). After `selectedScene.Start()` (with a `0.2s` settle re-check; rolling back mutes/aliases and committing forced/nearby catch state via `CommitDeferredBanterExposureOnStartFailure` if `IsPlaying()` stays false), `TTM_NpcsScenes` registers the active scene via `MARAS.NotifyBanterSceneStarted(...)` (and reasserts it on reload via `ReassertActiveSceneOnLoad`). `BanterSceneCoordinator::TickActiveScene` polls at ~2 Hz (O(1) atomic no-op when idle) using pure `EvaluateBanterScenePlayerInterrupt`: after a `2.0s` grace window, if the Player is in the same cell (outside dialogue/combat) within `400u` with LOS (`180u` without LOS; or `150u` bump distance while sneaking to preserve eavesdropping), C++ emits `maras_interrupt_banter_scene` so `TTM_NpcsScenes.InterruptActiveScene()` calls `targetScene.Stop()`. `TTM_NpcsScenesEnd.Fragment_0()` skips post-scene narration suppression when interrupted, unmutes participants, clears aliases, calls `EvaluatePackage()`, and notifies `MARAS.NotifyBanterSceneEnded(true, self)`. C++ then commits any deferred catch via `SetCheatingDiscovered(..., "caught", victimId)` + `AffectionEventCoordinator::OnCheatingCaught` under temporary `SuppressNextActionNarration` (emitting a suppressed `ttm_cheating_caught` event and a `"caught_rendezvous"` infidelity memory rather than the third-party snitching `"exposed"` event), and schedules a `0.4s` post-unmute `EmitDirectNarration` (spouse $\rightarrow$ Player) using `promptStrings.json` templates selected directionally by `IsPartnerCheatingOnPlayerWith` + `SelectBanterInterruptPromptKey` (`maras_banter_interrupt_cheating`, `maras_banter_interrupt_open`, `maras_banter_interrupt_partner`). When SkyrimNet is unavailable, the scene still stops cleanly and deferred affair discovery commits so vanilla confrontation dialogue unlocks immediately.

---

## 3. `AsyncLlmBatchRunner` — Cycle-Free Async Orchestration & Retries

Because SkyrimNet LLM calls execute asynchronously across multiple NPC pairs, `AsyncLlmBatchRunner` prevents `std::shared_ptr` reference cycles and session-boundary races:

- **Acyclic Ownership**: Mutable per-item completion status lives inside `LlmBatchState<PayloadT>` (`std::mutex`, `std::atomic<size_t> remaining`, zero `std::function` members), while `submitTask`, `formatFailureLine`, and `onAllResolved` live separately in stateless `LlmBatchCallbacks<PayloadT>`.
- **Completion & Epoch Fence (`DispatchLlmBatchCompletion`)**: When `remaining` hits zero, `AddCurrentEpochTask` marshals completion back to the game thread, validates `IsSessionEpochCurrent(expectedEpoch)` before locking `GetPapyrusMutex()`, and either commits results (`onProceed`) or pops a standalone `ShowInGameFailedLLMModal` retry/ignore prompt via [`ModalManager`](ModalManager.md) (carrying `llmVariant` guidance from [`SkyrimNetIntegration`](SkyrimNetIntegration.md)).

### 2.4 Autonomous World Family Lifecycle (`FamilyLifecycleCoordinator` + `FamilyLifecycleRules`)
- Staggered as Step 3 on midnight agency ticks (after Partner Agency and Matchmaking) when `enableAutonomousFamilyLifecycle` is enabled and `familyLifecycleIntervalDays` have elapsed (`CooldownTable::lastFamilyLifecycleDay`, persisted in `'FAM1'` inside `'MKMK'`).
- **Birth Eligibility & Player-Partner Side Rules**: Collects opposite-sex adult NPC pairs with relationship tenure $\ge 7$ days, respecting `maxChildrenPerNpcCouple` (inclusive of existing living children), per-mother cap (`maxChildrenPerNpcCouple + 1`), active `Unborn`/`Infant` guard, and `npcLastConceptionDay` cooldown (`max(familyLifecycleIntervalDays, nativePregnancyDays + nativeInfancyDays)`). Direct Player relationships (`0x14`) are always excluded; Player partners are eligible *only* when `autonomousFamilyAllowPlayerPartnerSideChildren` is enabled and the side relationship is an open-relationship lover or an ongoing `AffairStage::Physical` affair (never `AffairStage::Talking`).
- **Training Eligibility**: When `autonomousFamilyAllowTraining` is enabled, selects synthetic/MARAS-born Stage 2 NPC children (never player-custody/household or vanilla named town kids) after `minChildDaysBeforeAutonomousTraining` days and delegates to `LineageUseCases::SendChildToTraining`, leaving graduates synthetic until the player spawns them.
- **Dual Mode Execution**: Calls SkyrimNet `maras_evaluations/maras_family_lifecycle.prompt` on `maras_matchmaking` (at most 1 birth + 1 training per scan) when SkyrimNet is available, or falls back to deterministic `RollAutonomousFamilyEvents` when unavailable.
