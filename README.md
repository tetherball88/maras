# 💍🐉 M.A.R.A.S — Marriage, Affairs, Relationships, Ancestry & Society

![M.A.R.A.S Showcase](docs/images/hero_banner.png)

## 1. General Overview ✨🏰

Ever looked at a Jarl, a grumpy blacksmith, a chaotic necromancer, or that one shopkeeper who keeps ripping you off and thought: *"Yeah, I can fix them"*?

**M.A.R.A.S** is a full-scale, **SKSE-powered** and **ESL-flagged** romance, marriage, family, and social simulation overhaul for Skyrim. It doesn't just let you **romance and marry literally any adult NPC in the province**—it turns all of Skyrim into a living, breathing soap opera where **both you and NPCs** can date, hook up, propose, marry, build a polygamous dynasty, share houses, adopt unlimited kids, have biological babies, cheat Behind Closed Doors™, get caught red-handed, and suffer financially ruinous divorces. 😇🔥

Whether you want a wholesome monogamous life with a doubled spouse buff, a carefully ranked harem of twelve spouses funding your adventures, or to play Cupid (or homewrecker) for the townsfolk of Whiterun from an in-game **Magelight UI Dashboard (`Alt + B`)**, M.A.R.A.S hands you the rings and lets you live with the consequences.

> [!NOTE]
> **SFW Core with Optional Adult & AI Hooks:** M.A.R.A.S itself is completely **SFW** out of the box, and its `TT_MARAS.esp` plugin is **ESL-flagged** (so it takes zero full load-order slots). If you *choose* to pair it with **SkyrimNet**, **Fertility Mode Reloaded / Beeing Female**, or intimacy frameworks (**OStim / SexLab**), M.A.R.A.S seamlessly hooks into them for AI-voiced romance, pregnancies, and intimacy tracking!

### ⚙️ Requirements & Integrations

**Hard Requirements**
- [SKSE64](https://skse.silverlock.org/)
- [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444)
- [Magelight UI](https://github.com/Severause/MagelightUI) *(powers the interactive in-game `Alt + B` Dashboard)*
- [PapyrusUtil SE](https://www.nexusmods.com/skyrimspecialedition/mods/13048)
- [powerofthree's Papyrus Extender](https://www.nexusmods.com/skyrimspecialedition/mods/22854)
- [Native EditorID Fix](https://www.nexusmods.com/skyrimspecialedition/mods/85260) *(enables native EditorID lookups across NPCs, packages, factions, and furniture; falls back to powerofthree's Tweaks EditorID cache if absent)*

**Optional Integrations (Highly Recommended, Totally Optional)**
- 🤖 **[SkyrimNet](https://github.com/MinLL/SkyrimNet-GamePlugin/tree/main)** — Turns romance into real AI-powered conversations! Flirt, propose, negotiate open relationships, confess affairs, or let the AI play matchmaker for the entire province with custom voice acting.
- 🤰 **Fertility Mode Reloaded (FMR) / Beeing Female NG** — Provides full physical in-world pregnancy & fertility gameplay (belly/body morphs, fertility cycles, labor & delivery animations, physical infants, and twins/triplets) hooked directly into M.A.R.A.S's biological lineage, racial phenotype inheritance, and secret paternity drama. *(Note: M.A.R.A.S's built-in **Make a Child** and autonomous NPC family births are purely background record/timer logic without pregnancy body changes, delivery animations, or cycle mechanics—they do **not** replace fertility mods!)*
  - ⚠️ **Fertility Mode Reloaded**: **v1.0.7+ (CRITICAL)** *(legacy Fertility Mode v3 is not supported)*
  - ⚠️ **Beeing Female NG**: **v3.6.4+ (CRITICAL)**
- 💋 **OStim Standalone / SexLab** — Automatically rewards affection for intimate moments with partners, sends awake children out of the room, and triggers cheating or open-relationship walk-in encounters (configurable under **Settings → NPC Scenes → Player Intimate Scene Walk-Ins**).
  - 🔄 **OStim Hot Swap** *(Optional, Recommended for OStim)* — Enables seamless mid-scene actor joining when inviting a partner to join an active OStim scene. Without it, M.A.R.A.S automatically falls back to restarting the OStim scene with the added partner (requires compatible multi-actor animations).
- 🤗 **AWWW!** — Hooks affectionate touches, hugs, and kisses into partner affection, estrangement/family refusals, and caught-in-the-act affair interruptions.
- 🧬 **[M.O.R.W.H.A](https://www.nexusmods.com/skyrimspecialedition/mods/200726)** — Optional native child/adult mortal spawning pipeline with inherited parental genetics and reactive level scaling for grown biological children.
- 👨‍👩‍👧‍👦 **[FAMILY LIFE - Immersive Dialogue Expansion - Hearthfire](https://www.nexusmods.com/skyrimspecialedition/mods/179647)** — **Full native, patch-ESP-free integration**: automatically bridges IDE Hearthfire in memory to M.A.R.A.S's unlimited-child household system—assigning child personality archetypes to adopted and biological kids, rotating spouse *"How's `<Child>` doing?"* prompts across 3+ children with real display names, unlocking Hearthfire/custom-home child banter and Serana's critter scene, and weaving IDE's storytelling/questioning/tattling/banter greetings alongside classic Hearthfire greetings.
- 🗂️ **[Risa's All In One Menu](https://www.nexusmods.com/skyrimspecialedition/mods/183829)** *(v7.2.7+)* — Automatically registers the M.A.R.A.S Dashboard inside Risa's unified menu (supporting standalone and Journal/TweenMenu launches) and frees up `Alt + B` when Risa suppresses individual mod hotkeys.
- 🌐 **[Dynamic String Distributor (DSD)](https://www.nexusmods.com/skyrimspecialedition/mods/107676)** — Optional *(required only if installing a non-English Translations Pack)* so `TT_MARAS.esp` dialogue, quests, courier letters, perks, and spells translate cleanly without touching the main plugin.

> [!WARNING]
> **CRITICAL FERTILITY FRAMEWORK VERSION REQUIREMENTS:**
> If you choose to use an optional fertility framework with M.A.R.A.S, you **MUST** ensure you are running the latest versions:
> - **Fertility Mode Reloaded (FMR)**: **v1.0.7 or higher** is strictly required *(legacy Fertility Mode v3 is not supported)*.
> - **Beeing Female NG**: **v3.6.4 or higher** is strictly required.
> 
> Older versions of either mod lack necessary lifecycle ModEvents, pass incomplete parameters, or contain incompatible data structures, which will break pregnancy detection, birth progression, and child actor spawning!

### 🧩 Compatibility at a Glance
- **Non-Destructive by Design**: M.A.R.A.S does **not** edit vanilla NPC records or overwrite vanilla marriage quests. It layers its C++ relationship engine and AI package overrides cleanly at runtime.
- **Freedom to Make Questionable Choices**: The game still runs its original quests! If you marry **Vittoria Vici**, the Dark Brotherhood still has a contract on her. If you move a Jarl into Breezehome and forget to uncheck *"Stay at Home"*, don't be surprised when they're sipping mead in your kitchen instead of sitting on their throne. 😉

---

## 2. Player-Friendly Features & Gameplay Guide 🎉💘

Want the complete shortcut cheat sheet and step-by-step walkthrough? Start here:
👉 **[The Ultimate M.A.R.A.S Player Guide](docs/player/PLAYER_GUIDE.md)**

---

### 🖥️ The In-Game Dashboard (`Alt + B`)
Forget digging through ten layers of slow menus! Press **`Alt + B`** anytime during gameplay to pause the world and open the **M.A.R.A.S Dashboard**:
- Inspect your **Household**, **Spouse Hierarchy**, **Homes**, **Children**, and live **Household Buffs**.
- Browse a searchable directory of **every NPC in Skyrim**, view their relationship tree, inspect their personal history timeline, check their mood, or teleport straight to a lost spouse or kid.
- Play Cupid in the **Matchmaking** tab—pair up any two NPCs manually or let the AI suggest matches!
- Save, share (JSON or clipboard), and apply **Named Settings Presets**, or set any preset as your **New-Game Default**.
- 📖 **Read more:** **[UI Dashboard Guide](docs/player/UI_DASHBOARD_GUIDE.md)**

---

### 💞 Romance Anyone, Any Way You Want (Plus NPC-to-NPC Couples!)
If they're an adult NPC in Skyrim and not a sabre cat, they're fair game:
- **Start with a Spark**: No NPC is cluttered with romance menus until you break the ice with:
  > `(M) Ever think we could be something more?`
- **Flexible Relationship Ladder**: Take things at your own pace! From **Candidate**, you can hook up as **Casual Lovers** *(friends with benefits!)*, go steady with **Exclusive Dating**, or skip the courtship and propose straight from **Candidate** $\rightarrow$ **Engaged** $\rightarrow$ **Married**—or crash and burn into **Ex-Lover**, **Ex-Dating**, **Jilted** *(left at the altar!)*, or **Divorced**.
- **Proposals That Actually Care Who You Are**: Gone are the days of "wear amulet, get spouse." NPCs evaluate your **Affection**, **Speech**, **Wealth**, **Owned Homes**, **Quest Fame**, and **Guild Alignment** against their own social standing before saying yes.
- **A Living World of NPC Couples**: Existing vanilla couples are automatically imported, and background **Matchmaking** lets single NPCs across Skyrim date, get engaged, and marry each other on their own!
- 📖 **Read more:** **[Relationship Overview & Matchmaking Guide](docs/player/RELATIONSHIP_OVERVIEW.md)**

---

### ❤️ Affection, Open Relationships, Cheating & Alimony Drama
Getting the ring is only half the battle—keeping it is where the fun begins:
- **Affection & Daily Moods (`0–100`)**: Earn love by talking daily, giving gifts tailored to their tastes, traveling together as followers, or sharing a bed. Ignore your spouse for weeks while dungeon-delving, and their mood will slide from *Happy* to *Unhappy* to *Estranged*.
- **"Marriage: The Last Word" & Divorce Settlements**: Let a spouse's affection drop below `25` and you have **3 in-game days** to save your marriage before they serve you divorce papers—complete with a **Divorce Settlement bill** based on your gold, houses, horses, and cleared dungeons (backed by Hold guards if you refuse to pay!). 🚓💸
- **Open Relationships & Secret Affairs**: Negotiate an **Open Relationship** if your partner's temperament allows it—or risk a **Secret Affair**! Just watch out: if your partner walks into the room mid-act, or if your side lover exposes you, you'll face a full confrontation.
- 📖 **Read more:** **[Affection System Guide](docs/player/AFFECTION_SYSTEM.md)**

---

### 👑 Polygamy, Spouse Hierarchy & 14 Unique Buffs
Why stop at one spouse when Mara herself can bless your ambition?
- **"The Flame Divides Not"**: Unlock **Polygamy** through an immersive mini-quest (be married, absorb a Dragon Soul, and sleep) or with a single click in the Dashboard settings.
- **Rank Your Household (`1st` to `4th+`)**: Promote your favorite spouses to the top of your **Spouse Hierarchy** for maximum buff power and store income—or stay **Monogamous** with a single spouse to enjoy a massive **`2.0x` Permanent Buff bonus**!
- **Personality Archetypes That Matter**: Every NPC has a **Social Class** (*Outcast* to *Rulers*), **Skill Type** (*Warrior, Mage, Rogue, Craftsman, Ranger, Orator*), and **Temperament** (*Proud, Humble, Jealous, Romantic, Independent*). Together, they grant **8 Permanent Household Buffs** and **6 Follower Combat Buffs**!
- 📖 **Read more:** **[Archetypes, Hierarchy & Buffs Guide](docs/player/ARCHETYPES_AND_BUFFS.md)**

---

### 🏡 Homes, Spouse Stores & "I Married Into the Blue Palace"
- **Move Spouses Into Your Homes**: Assign spouses to any vanilla or modded player home. Toggle **"Stay at Home"** off anytime for Jarls, merchants, or quest NPCs so they keep their daytime jobs without breaking quests!
- **9 Specialized Home Merchants**: Housed spouses open their own shop right at home—acting as an **Apothecary, Blacksmith, Fletcher, Hunter, Innkeeper, Jeweler, Tailor, Spell Merchant,** or **Misc Merchant** while generating daily passive gold based on their Social Class.
- **Live in *Their* House Legally**: Ask a happy spouse (`Affection > 50`) to share their home and gain legal ownership access to their bed, doors, and containers—yes, even if they live in a palace! 👑

---

### 👶 Unlimited Adoptions, Pregnancies & Secret Paternity
Build a true Skyrim dynasty—or a daytime talk-show scandal:
- **Unlimited Child Adoptions**: Bypass the vanilla 2-child cap! Adopt orphans into your household—or assign orphans to **NPC couples or single NPCs** across Skyrim via the Dashboard.
- **Kids, Critters, Pets & Native IDE Hearthfire Support**: Manage your children's allowances, chores, pets, and wild critters right from the Dashboard—and if you install **[FAMILY LIFE - Immersive Dialogue Expansion - Hearthfire](https://www.nexusmods.com/skyrimspecialedition/mods/179647)**, M.A.R.A.S integrates it **natively in memory with zero compatibility patch `.esp`**, bringing child personality archetypes, rotating 3+ child spouse dialogue, custom-home banter, and balanced welcome-home events to all adopted and biological kids!
- **Fertility Mode Reloaded (FMR) & Beeing Female Integration + Built-In Background Child Creation**: Pair M.A.R.A.S with **Fertility Mode Reloaded (FMR)** or **Beeing Female NG** for full physical pregnancies (body/belly scaling, fertility cycles, labor & delivery animations, twins/triplets), or use M.A.R.A.S's built-in **Make a Child** and **Autonomous World Family Lifecycle** for lightweight background lineage & day-timer auto-aging *(pure background logic without body morphs or delivery animations—does not replace fertility mods)*. Watch children grow from **Expecting $\rightarrow$ Infant $\rightarrow$ Child $\rightarrow$ Youth Training $\rightarrow$ Adult Follower**, and navigate **Secret Paternity** drama when an affair baby's racial phenotype doesn't match the presumed father!
- 📖 **Read more:** **[Kids, Adoption & Fertility Guide](docs/player/FERTILITY_MODE_RELOADED_INTEGRATION_USER_GUIDE.md)**

---

### 🤖 SkyrimNet AI Integration: Voice, Memory & Autonomous Drama
Pair M.A.R.A.S with **SkyrimNet** to bring every conversation to life:
- **Real-Time TTS Voice Acting for All Unvoiced Dialogue**: With SkyrimNet installed, every unvoiced M.A.R.A.S dialogue line is **voiced in-game in real time** using your selected TTS engine! *(Even if you don't want AI chat or autonomous LLM behavior, you can disable all other SkyrimNet functionality and keep **only TTS** enabled just to have every NPC fully voiced!)* 🎙️🗣️
- **Natural AI Proposals & Breakups**: Charm, persuade, or argue with NPCs in real time. NPCs can accept proposals, demand an open relationship, confess to cheating, or dump you mid-conversation!
- **Rich Relationship Memory**: NPCs remember who they're dating, who their step-kids are, who cheated on whom, and which secrets they *aren't* supposed to know yet.
- 📖 **Read more:** **[SkyrimNet AI Integration Guide](docs/player/SKYRIMNET_INTEGRATION_GUIDE.md)**

---

## 3. Modder & Advanced User Reference 🛠️📐

This section provides technical documentation for mod authors, patch creators, and advanced users who wish to customize M.A.R.A.S via JSON configurations, Papyrus scripts, native C++ APIs, or SkyrimNet prompt decorators.

### 3.1 Configuration & Modding Guides
- **[Advanced Configuration & Modding](docs/modder/ADVANCED_CONFIGURATION_AND_MODDING.md)** — Overview of JSON configuration files (`SKSE/Plugins/MARAS/`), NPC archetype overrides, and external mod integration points.
- **[Marriage Difficulty Configuration](docs/modder/MarriageDifficultyConfig.md)** — Technical specification for `marriageDifficultyConfig.json` formulas, weights, social class multipliers, and acceptance probability curves.
- **[Archetypes & Buffs Technical Reference](docs/modder/ARCHETYPES_AND_BUFFS.md)** — Deterministic archetype classification rules, `BuffsConfig.json` schema, and spell/perk effect magnitudes.
- **[AI Package Override System](docs/modder/PACKAGE_OVERRIDE.md)** — JSON schema and condition evaluation rules for dynamic AI package injection (`PackageOverrideService`).
- **[Quest Event Tracker Configuration](docs/modder/QUEST_TRACKER.md)** — Declarative JSON quest stage hooks (`QuestEventHandler`) for triggering relationship transitions or affection changes on quest events.

### 3.2 System Architecture & Cross-Layer References
- **[System Architecture Overview](docs/modder/ARCHITECTURE.md)** — High-level architecture across the SKSE C++23 plugin (`MARAS.dll`), `TT_MARAS.esp` engine mirrors, Papyrus event layer, and Magelight UI frontend, including `'MARS'` v7 SKSE co-save serialization.
- **[Public API & UI Bridge Reference](docs/modder/API_AND_UI_BRIDGE_REFERENCE.md)** — Complete reference for the `MARAS.psc` Papyrus native interface, `MARAS_PublicAPI.h` C/C++ interop header, SKSE `ModCallbackEvent` payloads, and UI JS-to-C++ bridge endpoints.
- **[Relationship Dynamics Technical Guide](docs/modder/RELATIONSHIP_DYNAMICS_GUIDE.md)** — Canonical `PairKey` state machine, exclusivity/polygamy rules, directional `CheatingRecord` tracking, and autonomous NPC matchmaking pipelines.
- **[Household & Children Architecture](docs/modder/HOUSEHOLD_AND_CHILDREN_ARCHITECTURE.md)** — Player house registration, tenant sandboxing, guardian vs. biological lineage slot neutrality, and marriage/divorce/death custody resolution.
- **[Fertility Mode Reloaded Integration Architecture](docs/modder/FERTILITY_MODE_RELOADED_INTEGRATION.md)** — FMR StorageUtil polling, synthetic child ID lifecycle (`0xFF700001+`), racial phenotype tier classification, and dual-edge paternity secrecy (`isSecretForPartner` / `isSecretForBioFather`).
- **[SkyrimNet & AI Integration Reference](docs/modder/SKYRIMNET_AND_AI_INTEGRATION.md)** — Registered prompt decorators (`ttm_*`), perspective-bound secret masking rules, YAML custom actions, and event triggers.

### 3.3 C++ Core Services Reference (`docs/modder/services/`)
- **[NPCRelationshipManager](docs/modder/services/NPCRelationshipManager.md)** — Pair-keyed relationship state machine, profile/candidate registration, vanilla `BGSRelationship` scanning, infidelity records, and child registry.
- **[AffectionService](docs/modder/services/AffectionService.md)** — Permanent affection storage (`0–100`), daily interaction caps, status-scaled decay, and estrangement thresholds.
- **[MatchmakingService](docs/modder/services/MatchmakingService.md)** — Autonomous background NPC-to-NPC pairing, compatibility scoring, 5-day engagement auto-marriage, and SkyrimNet LLM batch matchmaking.
- **[MarriageDifficulty](docs/modder/services/MarriageDifficulty.md)** — Proposal acceptance probability engine and modifier breakdown calculation.
- **[SpouseHierarchyManager](docs/modder/services/SpouseHierarchyManager.md)** — Polygamous spouse ranking (`1st`–`4th+`), rank multiplier calculation, and promotion/demotion affection adjustments.
- **[SpouseBuffService](docs/modder/services/SpouseBuffService.md)** — Calculation and application of permanent Social Class buffs and follower Skill Type buffs.
- **[BonusesService](docs/modder/services/BonusesService.md)** — Low-level effect and ActorValue modifier definitions loaded from `BuffsConfig.json`.
- **[PlayerHouseService](docs/modder/services/PlayerHouseService.md)** — Player home discovery, cell registration, and spouse tenant assignment.
- **[SpouseAssetsService](docs/modder/services/SpouseAssetsService.md)** — Spouse home sharing, cell/door ownership unlocking, and bed ownership transfer.
- **[PlayerChildrenService](docs/modder/services/PlayerChildrenService.md)** — Child home assignments, pet/critter management, and adult child follower transitions.
- **[DeceasedRegistry](docs/modder/services/DeceasedRegistry.md)** — Archival of deceased partners and children, widower/orphan resolution, and inheritance eligibility.
- **[FactionService](docs/modder/services/FactionService.md)** — Engine faction synchronization and external faction-change interception.
- **[PackageOverrideService](docs/modder/services/PackageOverrideService.md)** — Runtime AI package override evaluation and injection for housed spouses and children.
- **[PollingService](docs/modder/services/PollingService.md)** — Periodic background tick coordinator for follower state, FMR pregnancy diffs, and daily maintenance.
- **[QuestEventHandler](docs/modder/services/QuestEventHandler.md)** — Quest start/stop/stage listener and declarative command executor.
- **[SkyrimNetIntegration](docs/modder/services/SkyrimNetIntegration.md)** — SkyrimNet C++ decorator registration, perspective-masked JSON profile builders, and AI action handlers.
- **[NPCIndex](docs/modder/services/NPCIndex.md)** — Fast lookup index mapping `TESNPC` Base FormIDs to placed `Actor` Reference FormIDs.
- **[NPCTypeDeterminer](docs/modder/services/NPCTypeDeterminer.md)** — Heuristic classifier for Social Class, Skill Type, and Temperament.

---

## 4. License & Permissions 📜⚖️

**Copyright © 2025–2026 tetherball88. All Rights Reserved** *(Source-Available — see [LICENSE](LICENSE) for full terms).*

- ✅ **Contributions Welcome:** You are welcome and encouraged to fork this repository on GitHub, inspect the code, and submit **Pull Requests** or bug reports.
- ✅ **Patches & Third-Party Integrations:** You may freely create and publish compatibility patches, JSON configs, SkyrimNet extensions, and add-on mods that require the official M.A.R.A.S release as a dependency. The public interop files (`SKSE_Source/modules/bridge_c_api/include/MARAS_PublicAPI.h` and `Scripts/Source/MARAS.psc`) are explicitly provided under the **MIT License** so third-party mods can compile against them freely.
- ✅ **Translations:** Community translations may be published as standalone translation patches that require the original M.A.R.A.S mod and credit the original page.
- ❌ **No Standalone Redistribution or Re-uploading:** You may **not** copy, repackage, re-upload, or publish M.A.R.A.S (or modified standalone forks of its DLL, ESP, scripts, or Magelight UI views) as your own mod on Nexus Mods or any other platform without explicit written permission from the author.

