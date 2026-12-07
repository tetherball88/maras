# QuestEventHandler

**Sources**: [QuestEventHandler.h](../../../SKSE_Source/modules/engine/include/maras/engine/QuestEventHandler.h) · [QuestEventHandler.cpp](../../../SKSE_Source/modules/engine/src/QuestEventHandler.cpp) · [QuestEventConfigLoader.h](../../../SKSE_Source/modules/engine/include/maras/engine/QuestEventConfigLoader.h) · [QuestEventConfigLoader.cpp](../../../SKSE_Source/modules/engine/src/QuestEventConfigLoader.cpp) · [RelationshipUseCases.cpp](../../../SKSE_Source/modules/app/src/RelationshipUseCases.cpp)  
**Cross-References**: [RelationshipUseCases.md](RelationshipUseCases.md) · [WorldStoreAndCoSave.md](WorldStoreAndCoSave.md) · [DeceasedQueries.md](DeceasedQueries.md) · [ARCHITECTURE.md](../ARCHITECTURE.md)

## Overview

`QuestEventManager` and `QuestEventConfigLoader` (`modules/engine`) allow third-party mod patches and quest integrations to react automatically to Skyrim quest start, stop, stage-change, dialogue topic-info (`TESTopicInfoEvent`), and global variable (`TESGlobal`) triggers without writing or recompiling custom Papyrus fragments (replaces legacy `QuestEventManager.md`).

---

## JSON Configuration Loading (`QuestEventConfigLoader`)

`QuestEventManager::LoadConfigFromFolder` reads sorted `*.json` configuration files from `Data/SKSE/Plugins/MARAS/questEvents` at `kDataLoaded`:

- **Root Containers, Plugin Gates & Polygamy Factions**: Supports top-level `"__formData|Plugin.esp|0xLocalID"` quest keys or an explicit `"quests": { ... }` object, optional file-level or quest-level `"requiredPlugins"` (all) and `"requiredAnyPlugins"` (any) load-order gates, and optional root-level `"polygamyBlockedPlayerFactions"` forwarded to `JsonOverrideLoader::RegisterPolygamyBlockedPlayerFactions`. Unresolved quests (missing mods in the active load order) are gracefully skipped and counted in `LoadStatistics`. Each loaded entry retains its canonical `ruleKey` (`Plugin|0xLocalID`), `pluginName`, `sourceFile`, and `comment` metadata for Dashboard inspection and per-rule disable checks against `NpcCompatibilityService` (`userNpcCompatibility.json`).
- **Retroactive, Dialogue-Close & Manual Sync**: `QuestEventManager::IsQuestStageDone` inspects `TESQuest::executedStages` (bit `0x1` done flag, with `currentStage` fallback), and `IsGlobalTriggerMet` evaluates `TESGlobal::value` using pure domain rules (`NpcCompatibilityRules::EvaluateGlobalCondition`). Together these enable `NpcCompatibilityCoordinator` to surface already-completed custom marriage stages and satisfied `onGlobal` triggers in `ScanExistingRelationships`'s initial Player Relationship Audit Modal, auto-sync them on subsequent save loads when `CanRetroactivelySyncQuestMarriage` confirms the NPC has never been `Married`/`Divorced`/`Jilted` with the Player, promote live on dialogue close (`DialogueEventSink` $\rightarrow$ `SyncTriggeredGlobalMarriagesLive`), and execute manual Dashboard **Sync Now** triggers (`SyncQuestEventNow` / `SyncGlobalQuestEventNow`).
- **Event Trigger Keys**:
  - `onStart`: Array of commands run when `TESQuestStartStopEvent` fires with `started == true`.
  - `onStop`: Array of commands run when `TESQuestStartStopEvent` fires with `started == false`.
  - `onStageChange:<stage>` (primary) or nested `"onStageChange": { "<stage>": [...] }` (optional): Arrays of commands mapped to `std::uint16_t` quest stages.
  - `onTopicInfo:__formData|<Plugin>|<0xTopicInfoID>[:begin|:end]` or nested `"onTopicInfo": { "<spec>": [...] }`: Arrays of commands mapped to a `RE::TESTopicInfo` FormID and lifecycle phase (`kTopicBegin` vs `kTopicEnd`, defaulting to `end`), parsed via `NpcCompatibilityRules::ParseTopicInfoTriggerSpec` and indexed in `topicInfoToQuests_` for O(1) sink pre-filtering.
  - `onGlobal:__formData|<Plugin>|<0xGlobalID>[<op><value>]` or nested `"onGlobal": { "<expr>": [...] }`: Arrays of commands conditioned on a `RE::TESGlobal` float comparison (`>=`, `<=`, `==`, `!=`, `>`, `<`; default `>=1`), parsed via `NpcCompatibilityRules::ParseGlobalTriggerExpr`. Sets an atomic `hasGlobalTriggers_` fast-path flag so dialogue close incurs zero overhead when no active mod uses global triggers.
- **Command Schemas**:
  - **Legacy Colon String**: `"<commandType>:<npcSpecifier>:<argument>"` (split on the first two colons so arguments containing colons like `quest:15` stay intact).
  - **Structured Object**: `{ "type" | "action": "...", "npc": "...", "arg": ... }` or `"args": [npc, arg]`.
  - **Safe UTF-8 Argument Normalization**: Non-scalar JSON arguments (`JsonArgToString`) serialize via `arg.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace)` so malformed/non-UTF-8 plugin bytes replace cleanly rather than throwing `nlohmann::json::type_error`.

---

## Event Sinks & Main-Thread Epoch Dispatch

`QuestStartStopEventSink`, `QuestStageEventSink`, and `TopicInfoEventSink` subscribe to Skyrim's quest and topic-info event sources (`RE::ScriptEventSourceHolder`):

1. **Fast Pre-Filter**: Inside `ProcessEvent`, quest sinks check `GetConfigForQuest(event->formID)` and `TopicInfoEventSink` checks `HasTopicInfoTrigger(event->topicInfoFormID, isBegin)` against the reverse index before allocating or queuing any work.
2. **Epoch-Fenced Main-Thread Dispatch**: Captures `GetSessionEpoch()` and enqueues an SKSE task via `AddEpochTask(expectedEpoch, ...)`.
3. **Locked Execution**: On the main thread, the task acquires `GetPapyrusMutex()`, verifies `IsSessionEpochCurrent(expectedEpoch)` and non-deleted `RE::TESQuest*`, checks per-rule disable state in `NpcCompatibilityService`, and executes matched commands sequentially.
4. **Dialogue-Close Global Sweep**: When `HasAnyGlobalTriggers()` is true, `DialogueEventSink` schedules an epoch-fenced `OnDialogueClosed` hook that runs `NpcCompatibilityCoordinator::SyncTriggeredGlobalMarriagesLive()` so dialogue-set marriage globals promote immediately when the conversation closes even if a topic info was skipped or overridden.

---

## NPC Resolution & Supported Commands

### 3-Tier NPC Specifier Resolution (`ResolveNPC`)

| Priority | Specifier Format | Resolution Path |
| :--- | :--- | :--- |
| **1. FormKey** | Starts with `__formData|` | Uses static FormIDs pre-resolved during `LoadConfigFromFolder` (falling back to `ParseAndResolveFormKey`), then upgrades base FormID to placed `RefID` via `SpatialWorldIndex::GetRefID`. |
| **2. Quest Alias** | Alias name string | Walks `quest->aliases`, checks `RE::BGSRefAlias::GetReference()`, and extracts `RE::Actor*`. |
| **3. Name Lookup** | Actor display name | Searches loaded/indexed actors via `SpatialWorldIndex::FindActorByName` -> `FindByName` fallback. |

Read-only UI and compatibility audit inspection (`CompatibilityJsonBuilder`, `NpcCompatibilityCoordinator::CollectCompletedCustomMarriages`) passes `quiet = true` and memoizes specifier lookups per request/quest so inspecting NPC details never spams resolution logs or repeatedly parses the same specifiers.

### Command Routing (`IEngineEventHooks` -> `RelationshipUseCases::ExecuteQuestCommand`)

| `commandType` (Case-Insensitive) | `argument` Behavior | Target Handler |
| :--- | :--- | :--- |
| `onDeath` | Ignored (kills/archives resolved NPC) | `EngineEventHooks::OnActorDeath(npcFormID, 0, false)` |
| `promoteToStatus` | Relationship status string (e.g., `dating`, `lover`, `engaged`, `married`, `divorced`, etc.), or `"deceased"` special case routed to `OnActorDeath`. | `RelationshipUseCases::PromoteToStatus` (`breakLovers = IsMainTier`) or `OnActorDeath` |
| `setAffection` | Integer permanent affection value | `RelationshipUseCases::SetPermanentAffection` |
| `changeAffection` | Signed integer affection delta | `RelationshipUseCases::ChangeAffection` |
| `addDailyAffection` | `"<float>"` (defaults type `"quest"`) or `"<type>:<float>"` | `RelationshipUseCases::AddAffection` |
| `setSocialClass` | Social class name string | `RelationshipUseCases::SetSocialClass` |
| `setSkillType` | Skill archetype name string | `RelationshipUseCases::SetSkillType` |
| `setTemperament` | Temperament name string | `RelationshipUseCases::SetTemperament` |
