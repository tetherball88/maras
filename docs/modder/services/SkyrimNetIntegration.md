# `SkyrimNetIntegration` (`ApiLoader`, `Decisions`, `Decorators`, `EventService`) — Architecture & Behavioral Guide

**Layer**: Bridge SkyrimNet (`SKSE_Source/modules/bridge_skyrimnet`) & SkyrimNet Bundle (`SKSE/Plugins/SkyrimNet/external/tetherball88.maras`)  
**Sources**:
- [SkyrimNetApiLoader.h](../../../SKSE_Source/modules/bridge_skyrimnet/include/maras/bridge_skyrimnet/SkyrimNetApiLoader.h) / [SkyrimNetApiLoader.cpp](../../../SKSE_Source/modules/bridge_skyrimnet/src/SkyrimNetApiLoader.cpp)
- [SkyrimNetEventPayloads.h](../../../SKSE_Source/modules/bridge_skyrimnet/include/maras/bridge_skyrimnet/SkyrimNetEventPayloads.h) / [SkyrimNetEventPayloads.cpp](../../../SKSE_Source/modules/bridge_skyrimnet/src/SkyrimNetEventPayloads.cpp)
- [SkyrimNetEventService.h](../../../SKSE_Source/modules/bridge_skyrimnet/include/maras/bridge_skyrimnet/SkyrimNetEventService.h) / [SkyrimNetEventService.cpp](../../../SKSE_Source/modules/bridge_skyrimnet/src/SkyrimNetEventService.cpp)
- [EventDispatchPlan.h](../../../SKSE_Source/modules/projection/include/maras/projection/EventDispatchPlan.h) / [EventDispatchPlan.cpp](../../../SKSE_Source/modules/projection/src/EventDispatchPlan.cpp)
- [SkyrimNetDecisions.h](../../../SKSE_Source/modules/bridge_skyrimnet/include/maras/bridge_skyrimnet/SkyrimNetDecisions.h) / [SkyrimNetDecisions.cpp](../../../SKSE_Source/modules/bridge_skyrimnet/src/SkyrimNetDecisions.cpp)
- [SkyrimNetActionChoices.h](../../../SKSE_Source/modules/bridge_skyrimnet/include/maras/bridge_skyrimnet/SkyrimNetActionChoices.h) / [SkyrimNetActionChoices.cpp](../../../SKSE_Source/modules/bridge_skyrimnet/src/SkyrimNetActionChoices.cpp)
- [SkyrimNetDecorators.h](../../../SKSE_Source/modules/bridge_skyrimnet/include/maras/bridge_skyrimnet/SkyrimNetDecorators.h) / [SkyrimNetDecorators.cpp](../../../SKSE_Source/modules/bridge_skyrimnet/src/SkyrimNetDecorators.cpp)
- [Architecture Overview](../ARCHITECTURE.md)

---

## 1. Purpose & Responsibility

The `bridge_skyrimnet` module cleanly isolates optional runtime linking to `SkyrimNet.dll` (`GetProcAddress` / exported plugin C APIs) behind `ISkyrimNetGateway`. M.A.R.A.S. never takes a load-time DLL import on SkyrimNet; all features check `IsSkyrimNetAvailable()` at caller sites before running SkyrimNet-only rolls, prompt construction, or event narration.

---

## 2. Runtime API Loader & Caller-Level Gating

- **Dynamic Discovery (`SkyrimNetApiLoader`)**: Includes SkyrimNet's MIT-licensed SDK header ([PublicAPI.h](../../../SKSE_Source/external/skyrimnet/PublicAPI.h)) privately inside `SkyrimNetApiLoader.cpp` and calls `FindFunctions()` once via `std::call_once` when `SkyrimNet.dll` is loaded, resolving version-checked exports (`PublicRegisterEvent`, `PublicRegisterDecorator`, `PublicSendCustomPromptToLLM`, `PublicSendCustomDecisionToLLM`, `PublicFormIDToUUID`, `PublicRecordActorSuccession` / `PublicRecordActorSuccessionByUUID` [v15+], `PublicAddMemory`, `PublicRequestProfileUpdate` [v14+], `PublicGetBioTemplateName`, `PublicGetSaveUniqueID`, `PublicGetMemoriesForActor`, `PublicGetPluginConfigValue`).
- **Testing Simulation Gate**: `IsSkyrimNetAvailable()` returns false when `SkyrimNet.dll` is missing **or** when `SettingsData::simulateNoSkyrimNet` is enabled—letting developers and players exercise non-SkyrimNet deterministic/dice-roll paths without uninstalling SkyrimNet.
- **UUID Resolution & Dynamic `0xFF` Isolation**: `GetActorUUID(formID)` gates on `IsSkyrimNetAvailable()` and calls `PublicFormIDToUUID(formID)` directly on placed actor `RefId`s (never resolving shared `TESNPC` `BaseId` templates, so dynamically spawned `0xFF` Stage 2/4 children never collide on template bases). `RecordActorSuccession` / `RecordActorSuccessionByUUID` (`IsActorSuccessionAvailable()`) link childhood and adulthood UUIDs on SkyrimNet Public API v15+, while `SkyrimNetDecorators` preserves `ChildRecord::skyrimNetUuid` on despawned Stage 3 (`Training`) children in parent prompts.
- **Decisions API (`SkyrimNetDecisions`)**:
  - Prefers `PublicSendCustomDecisionToLLM` (SkyrimNet API v12+) for structured boolean/categorical judgments (`EvaluateStepIn`, `EvaluatePaternity`, `EvaluatePartnerAgency`, `EvaluateMatchmakingVerify`) when `ShouldUseDecisions()` (`skyrimnetUseDecisions && IsDecisionsAvailable()`) is true.
  - **Automatic Chat Fallback**: If a decision request returns `error == "no_decisions_route"` (`ShouldFallbackToChatOnFailure`), callers automatically fall back to `SendCustomPromptToLLM` on the `maras_evaluations` variant and parse strict JSON objects (`is_object()`, typed getters with defaults).
  - **Prompt Injection Defense**: `SanitizeSingleLine` collapses CR/LF/tabs/repeated spaces and trims bounds, while `SanitizeKey` restricts criterion keys to `[A-Za-z0-9_-]`.
- **Event Planning, Serialization & Suppression (`EventDispatchPlan`, `SkyrimNetEventPayloads`, `SkyrimNetEventService`)**:
  - Domain use cases, fertility hooks, and Papyrus actions route all `ttm_*` events and `direct_narration` through `ISkyrimNetGateway` $\to$ `SkyrimNetEventService` instead of Papyrus JSON string concatenation (`TTM_ServiceSkyrimNet.psc` is retired; `TTM_MainController.psc` retains only startup `SkyrimnetApi.RegisterEventSchema("ttm_event", ...)` registration).
  - `EventDispatchPlan` computes audience isolation (`exactAudience` lists vs. `Nearby`), `DispatchMaskMode` legs, speaker fallback guards (`0x14` Player never selected as speaker for a hidden biological child), and cascade suppression cleanly on immutable snapshots.
  - `SkyrimNetEventPayloads` serializes UTF-8-safe `nlohmann::json` (`error_handler_t::replace`), `SkyrimNetEventService` executes legs with proximity gating and a `std::chrono::steady_clock` action-narration suppression timer (cleared on `Revert()`), and pregnancy/birth events feed [`SkyrimNetMemoryService`](SkyrimNetMemoryService.md) directly in C++.

---

## 3. Epistemic Prompt & Actions v2 Choice Decorators (23 `ttm_*` Exports)

At `kPostLoad`, `RegisterSkyrimNetDecorators()` registers **8 bio/context decorators** in `SkyrimNetDecorators.cpp` and invokes `RegisterSkyrimNetActionChoiceDecorators()` (`SkyrimNetActionChoices.cpp`) to register **15 Actions v2 JSON `choicesFrom` decorators** (`[{value, label, display}]`, `"[]"` when empty)—all evaluated lock-free and read-only via [`PerspectiveView`](PerspectiveView.md):

| Decorator Group | Registered Names (`23` total) | Perspective & Purpose |
| :--- | :--- | :--- |
| **Actor Profile, Context & Warnings (`8`)** | `ttm_is_registered`, `ttm_npc_relationship_profile`, `ttm_get_nearby_actors`, `ttm_get_ex_partner`, `ttm_get_exclusive_main_partners`, `ttm_get_lovers_becoming_ex`, `ttm_get_dating_partner`, `ttm_get_open_main_partners` | `ActorSelf` (or `dialogue_target` public bio) schema-v2 JSON, nearby context, ex-partner backstory, and dynamic side-effect warning strings injected into v2 action summaries/descriptions. |
| **Relationship & Policy Choices (`9`)** | `ttm_propose_dating_choices`, `ttm_propose_lover_choices`, `ttm_propose_engagement_choices`, `ttm_breakup_dating_choices`, `ttm_breakup_lover_choices`, `ttm_breakup_engagement_choices`, `ttm_divorce_choices`, `ttm_open_relationship_choices`, `ttm_close_relationship_choices` | FormID-keyed (`SkyrimNetActionKeys`) JSON choice arrays filtered through `PerspectiveView::ForActor` and `RelationshipUseCases` eligibility rules (off-screen partners included for breakups/divorce). |
| **Affair, Pregnancy & Paternity Choices (`6`)** | `ttm_confess_affair_choices`, `ttm_expose_affair_choices`, `ttm_resolve_affair_choices`, `ttm_announce_pregnancy_choices`, `ttm_reveal_child_secret_choices`, `ttm_discover_child_paternity_choices` | Coupled FormID-pair and child-target (`PaternityActionRules`) JSON choice arrays enforcing secret ownership, `UNANNOUNCED` zero-prior-knowledge guards, and bio-father concealment for unaware fathers. |

- **Self vs. Target Masking (`ttm_npc_relationship_profile`)**: Uses `PerspectiveView::ForActor` (`render_mode != "dialogue_target"`) vs. `PerspectiveView::ForDialogueTarget` (`render_mode == "dialogue_target"`). Dialogue target renders expose public relationships (`siblings_public`, public bio parents) and strip undiscovered affairs, secret paternity flags, secret sibling links, and `has_beastblood`—even if the target NPC personally knows them.

---

## 4. SkyrimNet Bundle Integration (`tetherball88.maras`)

Located under [SKSE/Plugins/SkyrimNet/external/tetherball88.maras](../../../SKSE/Plugins/SkyrimNet/external/tetherball88.maras):
- **Plugin Settings & Custom LLM Variants** (`settings/MARAS.yaml`): Declares two dedicated SkyrimNet **AI > LLMs** model slots—`maras_matchmaking` (scheduled, global, and manual matchmaking batches) and `maras_evaluations` (Chat LLM fallbacks for matchmaking verification, partner agency, paternity secrets, and bio-father step-in when Jev `decisions` is off/unconfigured). Unconfigured slots inherit SkyrimNet's `default` model; episodic memories remain on SkyrimNet's built-in `memory` slot.
- **25 YAML Triggers** (`triggers/*.yaml`): React to MARAS lifecycle and relationship events (proposals, marriage/engagement/lovers, infidelity caught/confessed/exposed/resolved, open relationships & walk-ins, polygamy blessing, pregnancy/labor/birth/loss, child growth/adulthood/training/adoption/inheritance, paternity resolution, affection/hierarchy shifts, and action declines).
- **19 YAML Actions v2** (`actions/*.yaml`, `"action_contract_version": 2`, `category: relationships`): Expose self-contained conversational Actions v2 for proposals, proposal responses, breakups, divorce, estranged-marriage resolution (`ResolveEstrangedMarriage`), opening/closing relationships, confessing/exposing/resolving affairs, announcing hidden pregnancies (`AnnouncePregnancy`), and revealing/discovering child paternity. Thin 1-line `TTM_Actions.psc` trampolines forward FormID-backed opaque choice keys directly to C++ `SkyrimNetActionCoordinator` (`Execute*Action` and `GetDivorceResolutionQuestStage`), which validates keys via `SkyrimNetActionKeys` / `PaternityActionRules` and handles C++ confirmation modals, post-modal state revalidation, delayed NPC–NPC proposal narrations (`TickPendingNarrations`), and `-15.0f` rejection affection penalties. `eventString` is omitted on all 19 actions so `SkyrimNetEventService` stays the single source of truth for events, modal-decline safety, and secrecy isolation.
- **Companion Services**: Memory narration runs through [`SkyrimNetMemoryService`](SkyrimNetMemoryService.md), and placed child bio creation runs through [`SkyrimNetProfileService`](SkyrimNetProfileService.md).
