# `SkyrimNetProfileService` — Architecture & Behavioral Guide

**Layer**: Bridge SkyrimNet (`SKSE_Source/modules/bridge_skyrimnet`)  
**Sources**:
- [SkyrimNetProfileService.h](../../../SKSE_Source/modules/bridge_skyrimnet/include/maras/bridge_skyrimnet/SkyrimNetProfileService.h)
- [SkyrimNetProfileService.cpp](../../../SKSE_Source/modules/bridge_skyrimnet/src/SkyrimNetProfileService.cpp)
- [ChildProfileGuidance.h](../../../SKSE_Source/modules/domain_lineage/include/maras/domain/lineage/ChildProfileGuidance.h)
- [ChildProfileGuidance.cpp](../../../SKSE_Source/modules/domain_lineage/src/ChildProfileGuidance.cpp)
- [Architecture Overview](../ARCHITECTURE.md)

---

## 1. Purpose & Responsibility

`SkyrimNetProfileService` generates and updates dynamic SkyrimNet AI character profiles whenever M.A.R.A.S. spawns a physically placed child actor at **Stage 2 (`Child`)** or graduates/promotes them at **Stage 4 (`Adult`)**. Because newly spawned runtime `0xFF` child NPCs lack pre-authored SkyrimNet static bios, the service builds rich biological heritage, guardian family, trait, milestone-memory, and recent-memory context prompts and routes profile generation asynchronously to SkyrimNet without stalling the game thread. When SkyrimNet Public API v15+ actor succession links the child across Stage 2 $\rightarrow$ Stage 3 $\rightarrow$ Stage 4, the adult actor inherits the childhood bio and long-term memories directly through SkyrimNet (`PublicRequestProfileUpdate` updates the inherited bio in place while `CarryOverChildhoodBioFromDisk` remains the fallback for `< v15`).

---

## 2. Eligibility & Session Deduplication

- **Strict Placed-Actor Gate**: `RequestChildProfileUpdate(childID, stage)` drops calls when SkyrimNet is unavailable, `IsSuppressed()` (or `SkyrimNetMemoryService::IsSuppressed()`) is active (e.g., co-save load replay), `childID` is null/`0x14`/synthetic (`0xFF700000..0xFF7FFFFF`), or `stage` is not `Child` (Stage 2) or `Adult` (Stage 4).
- **Per-Save Stage Deduplication**: `updatedActorStages_` tracks `(actorFormID << 8) | stage` keys under `mutex_` so repeated 3D reloads or world reconciliations never spam duplicate LLM profile rebuilds for the same stage within a save session. `AppLifecycleCoordinator::FinalizeCoSaveLoad` seeds already-placed Stage 2/4 children via `MarkActorStageUpdated`, and `Revert()` clears both `pendingQueue` and `updatedActorStages_`.

---

## 3. Context Rendering, Guidance Isolation & Strict HTTP JSON Validation

Background workers resolve involved adult family members (bio parents, presumed fathers when present, and custodial guardians) safely and build context without leaking unmasked secrets or irrelevant relationship drama into child bios:

- **Pure Guidance & Stage Milestone Memory Rules (`ChildProfileGuidance` in `maras_domain_lineage`)**:
  - **Gameplay Time-Compression Framing**: Explicitly instructs the LLM that short Tamrielic calendar intervals between pregnancy, birth, growing from infancy into a young child, or completing adolescent training are gameplay time-scale abstractions rather than literal 1-day or magical rapid aging, and forbids inventing missing infancy memories or supernatural aging anomalies.
  - **Authoritative Involved-Party Scoping**: Explicitly restricts the child's parental, step-parental, and household relationships to the adults listed under `Involved Parties`, warning the LLM to ignore uninvolved parental ex-spouses/ex-partners (from pre-birth dialogue/events or stale un-regenerated parent prose) and never invent former-stepparent relationships for them.
  - **Inherited Childhood Evolution Framing (`hasInheritedChildhoodIdentity`)**: On Stage 4 adult spawns where `IsActorSuccessionAvailable()` is true and the resolved `bioTemplateName` matches `savedBioTemplateName` (or carries another UUID's suffix rather than `childID & 0xFFF`), `ChildProfileGuidance` adds explicit evolution guidance instructing the LLM to update appearance, occupation, skills, speech style, and aspirations for adulthood while preserving childhood memories and family bonds—and the background worker skips redundant `CarryOverChildhoodBioFromDisk` injection (`CarryOverChildhoodBioFromDisk` runs only on `< v15` or when succession did not inherit the template).
  - **Concise Training Context (`skyrimnetContext`)**: Stage 4 adult guidance, `CarryOverChildhoodBioFromDisk`, and graduation seed memories resolve the training path from `TrainingCatalog` and prefer each location's grounded `skyrimnetContext` phrase over the longer UI card `description` (falling back to `description` / `location` only when a custom YAML override omits `skyrimnetContext`).
  - **M.O.R.W.H.A Mixed-Heritage & Lore-Name Guidance (`MORWHA_GetMortalHeritage`)**: When generating a Stage 2 or Stage 4 bio for a MORWHA child with `isMixedHeritage == true`, `GatherChildProfileContextOnGameThread` queries `MorwhaIntegrationService::QueryHeritage(childID)` and checks child-perspective knowledge via `PerspectiveView::ForActor`. When the child knows their lineage (no undiscovered paternity secret, secret discovered, or secondary ancestry already explained by mother + presumed father), `ChildProfileGuidance` weaves `primaryRace`, `secondaryRace`, `loreName` (e.g., `Ohmes-kin`, `Hist-kin`, `Half-Altmer`), `lineageLabel`, and `chimeraTier` into `appearance`, `background`, and `summary`. When an undiscovered paternity secret hides a different-race biological father, `loreName` is strictly omitted and guidance constrains blended physical traits to `appearance` only without exposing true paternity in `summary`, `interject_summary`, `background`, or `relationships`.
  - **Perspective-Masked Stage Seed Memories (`BuildChildStageSeedMemory` + Off-Thread `AddActorMemory`)**: On the game thread, `GatherChildProfileContextOnGameThread` prepares a stage milestone memory spec (`Stage 2` biological upbringing or `Stage 4` guild training graduation, skipping adopted Stage 2 placements) that excludes hidden biological fathers unless revealed or serving as guardian (`seedMemoryRelatedAdults` likewise filters out unaware secret bio-fathers). The background worker injects this memory off the game thread via `PublicAddMemory` (waiting safely for vector embedding outside the SKSE main thread) **before** queuing `PublicRequestProfileUpdate`, ensuring the profile update sees the newly embedded milestone immediately.
- **Dedicated Parent Bio Render Mode (`ttm_child_parent_bio`)**:
  - **Primary Local Preview Route**: When SkyrimNet's local web server is reachable, the worker issues HTTP `POST /prompts?api=render-template-preview` (5000 ms timeout) embedding `render_character_profile("ttm_child_parent_bio", adult.uuid)` blocks (`9999_ttm_child_parent_bio.prompt`) instead of `ttm_gm`. `ttm_child_parent_bio` renders heritage blocks (`Summary`, `Background`, `Personality`, `Appearance`, `Occupation`, `Skills & Abilities`, and `Memories`) plus a live `Current Family & Household Status` override (active non-secret-affair partnerships, married player co-spouses, and custodial children) while omitting `bio_relationships`, `0040_ex_partners.prompt`, `0050_infidelity.prompt`, and secret parent affairs. The disk-fallback reader (`ReadAdultBioFromDiskFallback`) likewise omits the narrative `relationships` block.
  - **Post-Birth Event Filtering (`recent_events_max_age_seconds` & `child_bio_mode`)**: `ComputeChildRecentEventsMaxAgeSeconds` derives a post-birth (or post-adoption) lookback window in seconds (`(currentGameDays - birthTimestampDays) * 86400 + 120` buffer, or `registeredTimestampDays` for adopted children). `maras_actor_bio_recent_events.prompt` skips events older than that cutoff, suppresses `direct_narration` stage directions, strips literal time-gap banners and clock prefixes in `child_bio_mode`, and emits the `Family & Household Recent Events (Chronological)` heading only when at least one post-birth event remains. Template curly braces in dynamic names are sanitized (`{`/`}` $\rightarrow$ `(`/`)`) before template rendering, and `ttm_npc_relationship_profile` stays strictly perspective-masked.
- **Strict Response Type Checks**: Parses responses non-throwing (`nlohmann::json::parse(..., false)`) and validates `parsed.is_object()`, `parsed["success"].is_boolean() == true`, and `parsed["renderedContent"].is_string()` before accepting rendered output.

---

## 4. Bounded Worker Queue & Safe Teardown

To prevent unbounded thread growth or use-after-free/loader-lock hangs on process exit:

- **Shared Queue State (`WorkerQueueState`)**: Owned via `std::shared_ptr<WorkerQueueState>` shared with `workerThread_` (`std::jthread`), holding `queueMutex`, `pendingQueue`, `workerActive`, and `std::atomic<bool> shuttingDown`.
- **Bounded Queue (`kMaxPendingTasks = 32`)**: If `pendingQueue` reaches `32` pending requests, the oldest entry is evicted cleanly and its `(childID, stage)` deduplication key is removed from `updatedActorStages_` so it remains eligible if triggered later.
- **Stale-Epoch Protection**: Each `ChildProfileContextData` captures `SessionEpoch`; `EnqueueProfileTask` and `WorkerLoop` drop tasks cleanly whenever `!IsSessionEpochCurrent(taskData->sessionEpoch)` or `stopToken.stop_requested()`.
- **Worker Reuse & Destructor Shutdown**:
  - When `workerActive` flips from false back to true, `EnqueueProfileTask` joins the previous finished `std::jthread` outside locks before launching the next worker.
  - `~SkyrimNetProfileService()` sets `shuttingDown.store(true, release)`, clears `pendingQueue`, signals `workerThread_.request_stop()`, and **detaches** a live `workerThread_` rather than blocking inside Windows CRT static destruction (preventing loader-lock deadlock if an HTTP socket call is mid-flight, while `shared_ptr<WorkerQueueState>` keeps all state valid until the thread exits).
