---
name: maras-npc-patches
description: >-
  Audit Skyrim NPC/follower plugins (.esp/.esm/.esl, mod folders, or .zip/.7z archives), decompile loose and BSA Papyrus scripts to verify exact FormIDs and romance/marriage triggers, and author or fix M.A.R.A.S compatibility patches in SKSE/Plugins/MARAS/spousesTypes/*.json and questEvents/*.json. Activate whenever adding, auditing, fixing, or verifying a follower/NPC mod patch or checking whether a modded quest is genuinely a marriage quest.
---

# M.A.R.A.S NPC & Follower Patch Runbook

Follow this 4-phase workflow whenever auditing an existing patch or creating a new compatibility patch under `SKSE/Plugins/MARAS/spousesTypes/` and `SKSE/Plugins/MARAS/questEvents/`.

For JSON field schemas, allowed enum values, and copy-paste templates, read [references/patch-schemas.md](./references/patch-schemas.md).

---

## Phase 1: Inspect the Plugin, FOMOD, & Scripts

**Never guess FormIDs, plugin names, or quest stages from mod descriptions or EditorIDs alone.** Always inspect the actual binary plugin and decompile its scripts.

### 1.1 Fast Binary + Script Inspection (Recommended First Step)
Run [inspect-plugin.py](./scripts/inspect-plugin.py) against an `.esp`/`.esm`/`.esl`, extracted mod directory, or archive (`.zip`/`.7z`/`.rar`):

```powershell
# Inspect records (masters, ESL flag, NPC_ Base FormIDs, ACHR Refs, QUST, FACT, GLOB, FOMOD renames)
python ".agents/skills/maras-npc-patches/scripts/inspect-plugin.py" "<Path\To\Plugin_Or_Folder_Or_Archive>"

# Also unpack BSA scripts + decompile all loose/BSA .pex scripts and grep for marriage/romance logic
python ".agents/skills/maras-npc-patches/scripts/inspect-plugin.py" "<Path\To\Plugin_Or_Folder_Or_Archive>" --decompile --out-dir "<ScratchDir>"
```

What this immediately tells you:
- **FOMOD renames (`ModuleConfig.xml`)**: e.g., `AuthenticSindingFollower_Standalone.esp` installs as `AuthenticSindingFollower.esp`. Always use the **installed** filename in `__formData|<Plugin>|...` and `requiredPlugins`.
- **Plugin format (`ESL`/`Small` flag vs standard `.esp`/`.esm`)**: If a mod ships both ESP and ESL (or Backported) variants, inspect **every** variant — local FormIDs often differ (e.g., SDE Romance `0x17230E` ESP vs `0x000198` ESL).
- **Exact Base `TESNPC` vs Placed `ACHR` Ref FormIDs**: Confirms `ACHR.Base == TESNPC` and prints each NPC's `VoiceType` and factions (`019809` `PotentialMarriageFaction`, `05C84D`/`05C84E` follower factions, `0C6472` `PlayerMarriedFaction`).
- **Marriage/romance script hits**: Scans both loose `.psc`/`.pex` and BSA-packed `.pex` scripts (unpacking BSAs with `E:\Skyrim\Tools\SSEEdit\BSArch64.exe` and decompiling with `E:\Skyrim\Tools\Champollion\Champollion.exe`).

### 1.2 Deep Quest/Dialogue Inspection (`skyrim-spriggit` MCP)
Whenever a mod has custom romance/marriage quests, scenes, or TopicInfo fragments, serialize the plugin to YAML with `skyrim-spriggit` (`serialize_plugin`) to read exact quest stage fragment mappings, scene transitions, alias bindings, and TopicInfo FormIDs/conditions:
- Serialize **one plugin at a time** (batching many concurrent `serialize_plugin` calls can hit the 3-minute MCP timeout).
- If `serialize_plugin` times out or fails on an unusual plugin, rely on `inspect-plugin.py` binary output + decompiled `.psc` files.
- For vanilla/DLC NPCs (`Skyrim.esm`, `Dawnguard.esm`, `HearthFires.esm`, `Dragonborn.esm`), verify Base `TESNPC` vs `ACHR` FormIDs via `skyrim-spriggit` `lookup_vanilla_form`.

### 1.3 Mandatory Script Verification Checks
Before writing or approving any `questEvents/*.json` rule, read the decompiled quest/topic/scene fragment `.psc` and verify **all** of the following:
1. **Is the stage/topic genuinely the wedding/marriage completion?** Check what the fragment actually executes (`PlayerMarriedFaction`, marriage ring, wedding ceremony completion, `GetMarried()`, marriage global/variable). Do **not** confuse:
   - An affinity/love-tier stage with marriage (e.g., Mirabelle's affinity stage `40` vs her actual `GetMarried()` TopicInfo).
   - A "becoming a couple / dating" stage with marriage (e.g., Babette stage `71` calls `MakeBabetteLover()` + adds `PotentialMarriageFaction` → map to `Dating`, **not** `Married`).
   - A quest-setup or pre-ceremony stage with wedding completion (e.g., Recorder stage `10` vs stage `20`).
2. **Are there alternate wedding paths or multiple completion stages?** Check *every* stage fragment on the wedding quest and any sibling wedding quests (e.g., Small vs Big wedding, Dark Rose vs Temple wedding, skip-ceremony stage, multiple marriage quests across AIO/addon plugins). Include every completion stage!
3. **Does marriage finalize without a quest stage change?** If a dialogue TopicInfo fragment calls `GetMarried()` or sets a GlobalVariable directly without advancing a quest stage, use `onTopicInfo:__formData|<Plugin>|<0xTopicInfoID>:begin|end` and pair it with `onGlobal:__formData|<Plugin>|<0xGlobalID>>=1` (if a marriage global exists) for both instant live detection and retroactive mid-save sync.
4. **Does the mod add a Player-side marriage-lock faction?** Search scripts for `PlayerRef.AddToFaction(...)` / `Game.GetPlayer().AddToFaction(...)` on custom factions (e.g., `SDA_MarriedToSeranaFaction`). Add any such faction to root `"polygamyBlockedPlayerFactions"` so `enablePlayerPolygamy` works natively without an ESP patch.

---

## Phase 2: Classify the Mod & Choose the Right Patch Files

| Mod Marriage Architecture | Examples | `spousesTypes/*.json` | `questEvents/*.json` |
| :--- | :--- | :--- | :--- |
| **1. Custom marriage quest / ceremony / dialogue** (runs its own wedding quest or TopicInfo/Global marriage) | SDA, SDE Romance, Kaidan, Val Serano, Aniya, Mirai, Vala (Brotherhood of Old), Mirabelle, Othriel, Katria, Recorder, Sa'chil, Bjorn, Thogra, Vilja, Sofia, M'rissi, YCM Astrid | **Yes** — archetype + `"ignoreProposal": true` + `"useNpcVoiceInMisc": true` *(if custom-voiced or dialogue expansion)* | **Yes** — wire every marriage completion trigger (`onStageChange`, `onTopicInfo`, `onGlobal`) + `polygamyBlockedPlayerFactions` if applicable |
| **2. Custom affinity/quest unlocking vanilla `RelationshipMarriage`** (dynamically adds `PotentialMarriageFaction` `0x019809` via script) | Nether's followers (Amaniri, Elana, Jen & Kat, Ninara), Authentic Sinding, FDE, Hidden Gems, Welkynar Knight | **Yes** — archetype; `"ignoreProposal": true` is optional & safe (`LeaveUntouched` never strips mod-granted `0x19809`); add `"useNpcVoiceInMisc": true` if custom voice | **No** *(vanilla `RelationshipMarriage` is tracked natively by M.A.R.A.S)* — **unless** an earlier quest stage explicitly marks `Dating` (e.g., Babette stage `71`) |
| **3. Direct vanilla `RelationshipMarriage`** (`0x019809` already on base `TESNPC`) | Miraak Follower | **Yes** — archetype (plus `"useNpcVoiceInMisc": true` if custom voice) | **No** |
| **4. No native marriage / pure follower** | Melana, Caesia, Remiel, Auri | **Yes** — archetype only (omit `ignoreProposal` so M.A.R.A.S proposal works) | **No** |

> [!IMPORTANT]
> **Verify you have the actual follower/quest plugin — not a visual makeover/replacer!** Replacer archives (e.g., `Miraakle`, `Vala Makeover`) only override appearance or carry secondary patches and lack the real quests and scripts.

---

## Phase 3: Author or Update the JSON Patches

Place files in:
- `SKSE/Plugins/MARAS/spousesTypes/<ModName>TypesOverride.json`
- `SKSE/Plugins/MARAS/questEvents/<ModName>MarriageQuest.json`

Follow these strict rules (exact schemas & templates in [references/patch-schemas.md](./references/patch-schemas.md)):

1. **Canonical Base `TESNPC` FormIDs in `spousesTypes/*.json`**:
   - Always use the NPC's **Base `TESNPC` local FormID** (strip the leading load-order byte: `030036C9` → `0x0036C9`; for ESLs, use the 12-bit local ID `0x000800..0x000FFF`).
   - Do **not** put `ACHR` (`PlacedNpc`) Ref FormIDs in `spousesTypes/*.json` (even though C++ falls back to Ref lookup, Base FormIDs are canonical and resilient to world-placement edits).
   - In `questEvents/*.json` `promoteToStatus`, either Base `TESNPC` or persistent `ACHR` Ref resolves cleanly via `SpatialWorldIndex`; prefer Base `TESNPC` for new patches.
2. **Gate Vanilla/DLC NPC Entries**:
   - Whenever a `spousesTypes/` key targets a vanilla/DLC actor (`Skyrim.esm`, `Dawnguard.esm`, `HearthFires.esm`, `Dragonborn.esm`), add `"requiredPlugins": ["ModPlugin.esp"]` (or `"requiredAnyPlugins": [...]`) so the override activates **only** when that mod is loaded.
3. **Dual ESP / ESL Support**:
   - If a mod distributes separate ESP and ESL builds with the same filename and non-colliding quest FormIDs, list both quest keys in the same `questEvents/*.json` file (unmatched FormIDs are safely skipped at load time).
4. **Archetype Selection**:
   - Choose `social`, `skill`, and `temperament` from the strict allowed enums in [references/patch-schemas.md](./references/patch-schemas.md) based on the NPC's actual lore, class/skills, outfit, and personality. Omit any field you prefer to leave auto-detected.
5. **No Linear Progression Chain**:
   - `Dating`, `Lover`, `Engaged`, and `Married` are independent statuses; `Candidate` is a technical registration state. Only trigger statuses that correspond to real transitions in the mod's story.
6. **Attribution (`__metaInfo`)**:
   - Include `"__metaInfo": { "description": "..." }`.
   - When incorporating or reworking third-party patches, preserve credit via `"author": "<OriginalAuthor>"` (genuine unmodified) or `"author": "TangyTweaks & <OriginalAuthor>"` (reworked/re-engineered).

---

## Phase 4: Validate

Always run the offline config sanity verifier after creating or editing any JSON file:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File "tools/ingame_sanity/verify-maras-sanity.ps1" -Scenario configs
```

Confirm:
- Exit code `0`
- **0 failed, 0 warning(s)** (verifies valid UTF-8 JSON, syntax, and shipped config hygiene across all files in `SKSE/Plugins/MARAS/`).

If you also changed any C++ compatibility logic, run `.agents/skills/maras-build-and-test/scripts/build-and-test.ps1 -Target all`.

---

## Local Toolchain Paths (This Machine)
- **7-Zip:** `C:\Program Files\7-Zip\7z.exe`
- **BSArch64:** `E:\Skyrim\Tools\SSEEdit\BSArch64.exe`
- **Champollion (`.pex` → `.psc`):** `E:\Skyrim\Tools\Champollion\Champollion.exe`
- **Skyrim Spriggit MCP:** `skyrim-spriggit` (`serialize_plugin`, `lookup_vanilla_form`, `search_serialized_records`)
