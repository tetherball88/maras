# `SkyrimNetMemoryService` — Architecture & Behavioral Guide

**Layer**: Bridge SkyrimNet (`SKSE_Source/modules/bridge_skyrimnet`)  
**Sources**:
- [SkyrimNetMemoryService.h](../../../SKSE_Source/modules/bridge_skyrimnet/include/maras/bridge_skyrimnet/SkyrimNetMemoryService.h)
- [SkyrimNetMemoryService.cpp](../../../SKSE_Source/modules/bridge_skyrimnet/src/SkyrimNetMemoryService.cpp)
- [SkyrimNetApiLoader.cpp](../../../SKSE_Source/modules/bridge_skyrimnet/src/SkyrimNetApiLoader.cpp)
- [Architecture Overview](../ARCHITECTURE.md)

---

## 1. Purpose & Responsibility

`SkyrimNetMemoryService` translates M.A.R.A.S. life events (proposals, marriages, breakups, open-relationship toggles, infidelity discoveries, pregnancies, paternity reveals, child births, and custody changes) into perspective-aware long-term episodic memories inside SkyrimNet's vector memory database (`PublicAddActorMemory`). It batches rapid consecutive events into coherent episodes, enforces strict secret isolation per participant, and also backs the UI dashboard's matchmaking memory preview/generation workflow.

---

## 2. Episodic Batching & Timing Windows

```mermaid
flowchart LR
    EVT["Direct C++ Domain / EventService Notification"] --> SUP{"IsSuppressed() or\n!IsSkyrimNetAvailable()?"}
    SUP -- "Yes" --> DROP["Drop cleanly"]
    SUP -- "No" --> MERGE["Lock mutex_\nMerge into matching MemoryEpisode\nor create new"]
    MERGE --> WIN{"MatchmakingApplyScope?"}
    WIN -- "Active" --> W5["Grace window = 5s\n(kProgrammaticGraceWindow)"]
    WIN -- "Inactive" --> W90["Grace window = 90s\n(kEpisodeGraceWindow)"]
    W5 & W90 --> TICK["AppLifecycleCoordinator::OnPollingUpdate\n-> TickMemories()"]
    TICK -->|"Now >= flushTime"| LLM["DispatchEpisodeToLLM()\n(Fallback: BuildProgrammaticMemories)"]
```

- **Episode Grouping (`CanMergeWithEpisode`)**: Consecutive events sharing overlapping participants merge into an active `MemoryEpisode` under `mutex_`, extending `flushTime`. Live gameplay events use a `90 s` window (`kEpisodeGraceWindow`) so multi-step dialogue/confrontation sequences consolidate into one memory; programmatic dashboard matchmaking batches enter `MatchmakingApplyScope` (`s_matchmakingApplyDepth_`) to flush in `5 s` (`kProgrammaticGraceWindow`).
- **Suppression Guard (`SuppressScope`)**: `AppLifecycleCoordinator::BeginCoSaveLoad()` holds a thread-local suppression scope during co-save deserialization and post-load reconciliation so state restoration never fabricates duplicate historical memories.
- **Direct C++ Integration**: C++ use-case coordinators and `SkyrimNetEventService` feed pregnancy, birth, affair, paternity, and relationship events directly into `SkyrimNetMemoryService`—never smuggling memory metadata inside `ttm_event` JSON payloads.

---

## 3. Epistemic Safety, Strict JSON Parsing & Fallbacks

- **Per-Participant Knowledge Filtering**: Each `MemoryParticipant` carries `perspectiveNote`, `knowledgeRestriction`, `hiddenActorFormIDs`, and `generateMemory`. When an episode compiles LLM prompts or programmatic fallback memories, unaware actors (such as a deceived spouse during a still-secret birth or affair) either have secret participants omitted (`hiddenActorFormIDs`) or `generateMemory = false` so private facts never leak into their SkyrimNet memory store.
- **Strict JSON Validation & Recovery (`ParseGeneratedMemories` + `LlmJsonRepair`)**: LLM responses expecting a `"memories"` array are parsed non-throwing via `JsonService::ParseLLMJson` (which performs fence/chatter stripping, trailing-comma & control-char repair, fallback UTF-8 smart double-quote normalization, and balanced `{...}` partial-object salvage when a leading object is truncated/corrupted). Every entry is checked with `.is_object()`, string/number type checks (`actor`, `actorFormId`, `content`, `location`, `emotion`, `importance_score`, `type`, `tags`), and actor FormID validation against target participants before ingesting via `IngestMemories`. Unparseable responses log a single compact whitespace-collapsed `WARN` preview (full raw response at `TRACE` only).
- **Programmatic Fallback (`BuildProgrammaticMemories`)**: If the LLM request fails/returns empty, returns unparseable JSON, or omits any target participant (e.g., partial salvage recovered one NPC while another object was corrupted), deterministic fallback memories are synthesized for the failed/missing participant(s) so key relationship milestones are never lost.
- **Dashboard Memory Preview (`PreviewRelationshipMemories`)**: Generates draft memories for pending UI matchmaking pairs and delivers results back via `SendGeneratedMemories` (`UIDataBridge`) for player editing/confirmation before applying.
- **Session Reset**: `Revert()` clears `activeEpisodes_` cleanly on `kPreLoadGame` / SKSE revert.
