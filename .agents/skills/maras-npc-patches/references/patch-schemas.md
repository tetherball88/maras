# M.A.R.A.S Patch JSON Schemas & Templates

Reference for `SKSE/Plugins/MARAS/spousesTypes/*.json` and `SKSE/Plugins/MARAS/questEvents/*.json`.

---

## 1. `spousesTypes/*.json` Schema

### Allowed Enum Values (Case-Insensitive, Strict Validation)
- **`social`** *(or `socialClass`)*: `poverty`, `working`, `middle`, `wealthy`, `religious`, `nobles`, `rulers`, `outcast`
- **`skill`** *(or `skillType`)*: `warrior`, `mage`, `rogue`, `craftsman`, `ranger`, `orator`
- **`temperament`**: `proud`, `humble`, `jealous`, `romantic`, `independent`

### Optional Entry & Root Fields
| Field | Scope | Type | Purpose |
| :--- | :--- | :--- | :--- |
| `__metaInfo` | Root | object / string | Metadata (`description`, optional `author`). Ignored by C++ parser. |
| `requiredPlugins` | Root or Entry | `string[]` | All listed plugins must be active in the load order for the file/entry to load. |
| `requiredAnyPlugins` | Root or Entry | `string[]` | At least one listed plugin must be active in the load order. |
| `polygamyBlockedPlayerFactions` | Root only | `string[]` | Array of `"__formData\|Plugin\|0xLocalID"` `TESFaction` keys blocked/stripped on the Player while `enablePlayerPolygamy` is enabled. |
| `comment` | Entry | string | Human-readable NPC label (ignored by parser). |
| `ignoreInitialDialogue` | Entry | bool | Applies `TTM_IgnoreInitialDialogue` (`0xC0A`) — hides *"(M) Ever think we could be something more?"*. |
| `ignoreProposal` | Entry | bool | Applies `TTM_IgnoreProposal` (`0xC0B`) — blocks M.A.R.A.S proposal topics & SkyrimNet engagement proposals, and keeps vanilla `PotentialMarriageFaction` (`0x19809`) `LeaveUntouched` (safe for mods that add `0x19809` by script). Auto-released once `Engaged`/`Married`/`Divorced`/`Jilted`. |
| `useNpcVoiceInMisc` | Entry | bool | Applies `TTM_UseNpcVoiceInMisc` (`0xC20`) — suppresses MARAS hello/goodbye lines so custom/expanded voices play instead. |

### Template A: Custom Follower with Custom Marriage Quest
```json
{
  "__metaInfo": {
    "description": "Spouse archetype and custom romance compatibility for <FollowerName> (<ModName>)"
  },
  "__formData|MyFollower.esp|0x000D61": {
    "comment": "<FollowerName>",
    "social": "wealthy",
    "skill": "warrior",
    "temperament": "romantic",
    "ignoreProposal": true,
    "useNpcVoiceInMisc": true
  }
}
```

### Template B: Vanilla/DLC NPC Patched by an Expansion Mod
```json
{
  "__metaInfo": {
    "description": "Spouse archetype override for <NpcName> (<ModName>)"
  },
  "__formData|Skyrim.esm|0x0136AC": {
    "comment": "Sinding (Authentic Sinding Follower)",
    "requiredPlugins": [
      "AuthenticSindingFollower.esp"
    ],
    "social": "working",
    "skill": "warrior",
    "temperament": "romantic"
  }
}
```

---

## 2. `questEvents/*.json` Schema

### Trigger Keys (Inside Each `"__formData|<Plugin>|<0xQuestID>"` Entry)
| Trigger Key | When It Fires | Retroactive Mid-Save Sync? |
| :--- | :--- | :--- |
| `onStart` | Quest starts (`TESQuestStartStopEvent`) | No |
| `onStop` | Quest stops (`TESQuestStartStopEvent`) | No |
| `onStageChange:<N>` | Quest advances to stage `<N>` (`TESQuestStageEvent`) | **Yes** (`GetStageDone(N)` on load / audit / Dashboard Sync Now for `promoteToStatus:...:Married`) |
| `onTopicInfo:__formData\|<Plugin>\|<0xTopicInfoID>[:begin\|:end]` | TopicInfo line begins (`:begin`) or finishes (`:end`, default) | No (pair with `onGlobal` if the mod sets a global) |
| `onGlobal:__formData\|<Plugin>\|<0xGlobalID>[op<val>]` | Global float satisfies `>=`, `<=`, `==`, `!=`, `>`, `<` (default `>=1`); checked live on dialogue close, on save load, and via Sync Now | **Yes** |

### Supported Commands
Compact string format: `"<commandType>:<npcSpecifier>:<argument>"`
- `npcSpecifier`: `"__formData|<Plugin>|<0xBaseOrRefID>"` (preferred), quest reference alias name (case-sensitive), or fallback actor name.
- `promoteToStatus:<npc>:<Status>`: `Candidate`, `Dating`, `Lover`, `Engaged`, `Married`, `Divorced`, `Jilted`, `ExDating`, `ExLover`, `Deceased`
- `onDeath:<npc>:true`
- `setAffection:<npc>:<0..100>` / `changeAffection:<npc>:<+/-int>` / `addDailyAffection:<npc>:<+/-float>`
- `setSocialClass:<npc>:<Social>` / `setSkillType:<npc>:<Skill>` / `setTemperament:<npc>:<Temperament>`

### Template C: Standard Custom Marriage Quest (+ Multiple Stages & Polygamy Faction Block)
```json
{
  "__metaInfo": {
    "description": "Integration with <ModName> custom marriage quest"
  },
  "polygamyBlockedPlayerFactions": [
    "__formData|MyFollower.esp|0x012345"
  ],
  "__formData|MyFollower.esp|0x001234": {
    "comment": "<FollowerName>'s Wedding Quest",
    "onStageChange:50": [
      "promoteToStatus:__formData|MyFollower.esp|0x000D61:Married"
    ],
    "onStageChange:130": [
      "promoteToStatus:__formData|MyFollower.esp|0x000D61:Married"
    ]
  }
}
```

### Template D: Dialogue TopicInfo + Global Retroactive Pair (No Wedding Quest Stage)
```json
{
  "__metaInfo": {
    "description": "Integration with <ModName> custom marriage via native dialogue/global triggers"
  },
  "__formData|MyFollower.esm|0x000E83": {
    "comment": "<FollowerName> Marriage (Controller Quest)",
    "onTopicInfo:__formData|MyFollower.esm|0x002481:end": [
      "promoteToStatus:__formData|MyFollower.esm|0x0015F4:Married"
    ],
    "onGlobal:__formData|MyFollower.esm|0x002483>=1": [
      "promoteToStatus:__formData|MyFollower.esm|0x0015F4:Married"
    ]
  }
}
```

### Template E: Dual ESP & ESL Variant Support (Same Plugin Filename, Different FormIDs)
```json
{
  "__metaInfo": {
    "description": "Integration with <ModName> custom romance (ESP & ESL builds)"
  },
  "__formData|MyRomanceMod.esp|0x17230E": {
    "comment": "<QuestName> (ESP)",
    "onStageChange:25": [
      "promoteToStatus:__formData|Dawnguard.esm|0x002B74:Married"
    ]
  },
  "__formData|MyRomanceMod.esp|0x000198": {
    "comment": "<QuestName> (ESL)",
    "onStageChange:25": [
      "promoteToStatus:__formData|Dawnguard.esm|0x002B74:Married"
    ]
  }
}
```
