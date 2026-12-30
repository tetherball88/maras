# Changelog

## 2.12.1-actionsv2 - 2026-12-29

### Added
- **SkyrimNet Actions v2.0 Support (`action_contract_version: 2`, SkyrimNet v1.4.2+)**: Migrated all 19 M.A.R.A.S custom dialogue actions (`ProposeLover`, `ProposeDating`, `ProposeEngagement`, `ConsiderLoverProposal`, `ConsiderDatingProposal`, `ConsiderEngagementProposal`, `BreakupLover`, `BreakupDating`, `CallOffEngagement`, `Divorce`, `ResolveEstrangedMarriage`, `OpenRelationship`, `CloseRelationship`, `ConfessAffair`, `ExposeAffair`, `ResolveAffair`, `AnnouncePregnancy`, `RevealChildSecret`, and `DiscoverChildPaternity`) to the **SkyrimNet Actions v2.0** contract (`version: 2`) with `category: relationships`, structured `group`/`exclusive`/`risk` commitment metadata, inline Jinja descriptions, and native C++ `choicesFrom` decorators in `MARAS.dll` honoring SkyrimNet `perception.respectStealth` (`game.yaml`) stealth-detection gating—retiring the legacy v1 `ManageRelationships` category wrapper and `maras_action_*.prompt` files.

### Changed
- **Rebased onto M.A.R.A.S v2.12.1**: Incorporates all features and fixes through `v2.12.1`, including visitable guild-hall academy training across 11 Skyrim locations, **Risa's All In One Menu** (`v7.2.7+`) integration, *Fertility Mode Reloaded* & *Beeing Female NG* lifecycle reconciliation, the **Move Spouse & Assigned Children Together** housing toggle, the Skyrim VR pointer-handle lookup crash fix, and adopted/parked/secret-paternity child race resolution.

## 2.12.1 - 2026-12-29

### Fixed
- **Adopted, Parked & Secret-Paternity Child Race Resolution**: Fixed adopted and off-map/graduating children falling back to an adoptive guardian's race (and unloaded placed children falling back to a parent's race) by resolving direct actor/base races first, prioritizing parked training child/base forms and saved birth races ahead of biological parents, excluding adoptive guardians for adopted children, masking hidden biological fathers behind active paternity secrets, and removing a stale `"Nord"` fallback override in the Dashboard NPC list that could overwrite a Nord child's race with their non-Nord mother's race.

## 2.12.0 - 2026-12-29

### Added
- **Visitable Guild-Hall Academy Training in Skyrim**: Children enrolled at Skyrim's 11 safe local academies (*College of Winterhold*, *Jorrvaskr*, *Thieves Guild Cistern*, *Dark Brotherhood Sanctuary* — relocating automatically to Dawnstar after *Death Incarnate* — *Bards College*, *Palace of the Kings*, *Castle Dour*, *Sky Haven Temple*, *Fort Dawnguard*, *Temple of Kynareth*, and *Nightingale Hall*) now stay physically present and sandboxing on-site instead of disappearing off-map. Visit them in person during training (highlighted with **Visitable in Skyrim** badges in the Dashboard and training modal) while keeping trainees cleanly isolated from player-house tenant assignments, family relocations, and house-chore factions—and preserving adopted family ties and SkyrimNet childhood-to-adulthood profile guidance on graduation.
- **Risa's All In One Menu Integration**: Added native C++ integration for **Risa's All In One Menu** (`v7.2.7+`), registering the M.A.R.A.S Dashboard directly inside Risa's unified menu (supporting both standalone and Journal/TweenMenu launches) and automatically freeing your native `Alt + B` hotkey when Risa suppresses individual mod hotkeys.
- **Dashboard Action Rejection Banners & Intrigue Mode Matchmaking Feedback**: Added dismissible Dashboard notice banners surfacing localized reasons whenever a UI action or training request is rejected, along with clearer Intrigue Mode feedback when hidden relationships affect matchmaking choices.
- **Translations Sync**: Updated all 9 translation packs (`de`, `es`, `fr`, `ja`, `ko`, `pl`, `tr`, `uk`, `zh-CN`) to 100% coverage across all new physical guild-hall training, spawner-guard, and Dashboard feedback strings.

### Changed
- **Adolescent Training Adult-Spawner Guard**: Split child-spawner detection from adult-offspring spawner detection (including probing *Beeing Female NG* AddOn INIs for valid adult actor forms) and locked adolescent training in the Dashboard and autonomous world family scans with clear tooltips whenever no compatible adult child spawner (*M.O.R.W.H.A*, *Fertility Mode Reloaded*, or a *Beeing Female NG* adult add-on) is installed.

### Fixed
- **Fertility Mode Reloaded & Beeing Female NG Lifecycle Reconciliation**: Fixed *Beeing Female NG* postpartum unborn reconciliation (including `BabySpawn == 0` birth tracking and actor-spawn infant matching), handled *Fertility Mode Reloaded* baby death, wanderer infant recovery, and Dashboard infant growth milestones, and isolated built-in native auto-aging infants from external fertility spawn and death hooks.
- **Intimate Walk-In Confrontations, Witness Exposure & Banter Proximity Checks**: Fixed a Phase 6 deadlock in caught-cheating confrontations, paused active OStim/SexLab threads during non-SkyrimNet caught confrontations, honored the **Cheating Walk-In Confrontations** toggle for non-SkyrimNet player-affair walk-ins, and unified same-worldspace/interior and omnidirectional line-of-sight checks across witness exposure and NPC banter proximity interrupts.
- **Follower Teleport Suppression During Cell Unload**: Fixed an AI package hook edge case that could suppress follower teleportation while cells were unloading.
- **Dynamic Child Display Names & Scoped Child Factions**: Fixed off-thread display-name resolution for dynamic (`0xFF`) spawned children and scoped custom-follower-framework child faction handling cleanly to their source plugins.

## 2.11.6 - 2026-12-24

### Added
- **Independent Spouse & Child Housing Toggle & Sole-Parent Child Relocation**: Sole-custody children (adopted or raised without a married spouse) now relocate between player houses independently rather than moving together as a single group, and a new **Move Spouse & Assigned Children Together** toggle under **Settings -> Children & Pets** (enabled by default) lets you opt out of grouped family-unit moves so married spouses and assigned children can live in and relocate between separate player homes independently (preserving existing split homes across guardian edits, marriage, divorce, bereavement, and re-enabling the toggle until their next move).

### Fixed
- **Skyrim VR Pointer-Handle Lookup Crash**: Fixed a Skyrim VR crash (and unintended handle clearing on invalid references) by switching remaining SKSE object and actor handle lookups across dialogue, property inspection, door locks, and actor polling to read-only `const` handle resolution.

## 2.11.5 - 2026-12-20

### Added
- **Built-In Compatibility Patch — *FDE Karliah***: Added `FDE Karliah.esp` (**Karliah**) archetype overrides to `FollowerDialogueExpansionTypesOverride.json` and romance quest synchronization (`FDEKarliahRomanceQuest.json`), automatically syncing her romance completion to `Dating` and post-romance breakup to `ExDating` while letting M.A.R.A.S handle proposals and marriage.

### Fixed
- **Skyrim VR *Fertility Mode Reloaded* Child-Naming Freeze & Grow-Up Recovery**: Fixed a Skyrim VR freeze during *Fertility Mode Reloaded* baby-naming caused by unbounded Papyrus array spin-locking on vanilla VMs, and added automatic newborn recovery during FMR child grow-up (promoting unpromoted unborn records or creating a fallback record with accurate biological/affair father lineage when a newborn entry is missing).
- **Runtime NPC Display-Name Sync**: Propagated runtime actor display-name renames cleanly across M.A.R.A.S caches and the Dashboard, with proper handling for long (>63-byte) UTF-8 names, off-main-thread lookups, and dynamic (`0xFF`) actor cleanup on load.
- **OStimNet Timeout Fallback Hardening**: Hardened the 10-second OStimNet intent-resolution fallback timer with a non-zero sentinel and clean timer resets on scene start and save load.

## 2.11.4 - 2026-12-19

### Added
- **Intimate Scene Cheating Toggle & Non-Consensual Victim Exemption**: Added a **Detect Cheating in Intimate Scenes** toggle under **Settings -> NPC Scenes** to disable infidelity detection for OStim/SexLab scenes while preserving intimacy affection and open-relationship walk-ins. Non-consensual victims in **SexLab** / **SexLab P+** and **OStimNet** scenes are now automatically exempted from cheating penalties, with a 10-second fallback if OStimNet intent resolution does not arrive.

### Fixed
- **Open Papyrus Compatibility Hardening**: Hardened latent SKSE callbacks, *Fertility Mode Reloaded* baby-naming menu handling, and quest-stop waits for reliable compatibility with **Open Papyrus**.

## 2.11.3 - 2026-12-17

### Added
- **Manual Child Quest-Protection Overrides & Modded-Quest Protection Toggle**: Added one-click **Unblock** (per-child) and **Ignore Quest** (across all children, persisted independently of load order) controls with risk confirmation dialogs and anytime **Restore** across **Settings -> Children & Pets**, child profile cards, and **Matchmaking -> Child Adoption**, alongside a **Protect Children in Modded Quests** toggle in **Settings -> Children & Pets**.
- **Translations Sync**: Updated all 9 translation packs (`de`, `es`, `fr`, `ja`, `ko`, `pl`, `tr`, `uk`, `zh-CN`) to 100% coverage across all v2.11+ Autonomous Family Lifecycle, Settings Presets, partner walk-in, and child quest-protection strings.

### Changed
- **Smarter Modded-Quest Child Protection Filtering**: Refined active modded-quest child protection so only genuinely enabled, running, uncompleted external quests with journal objectives, reserved/quest-object aliases, or AI package overrides protect a child—automatically skipping passive follower banter, ambient commentary, always-on dialogue utility quests, and stopped/disabled quests (including on Skyrim VR), and never retroactively locking house moves or training for already-adopted children.

### Fixed
- **Missing In-World Adoption Dialogue on Custom Adoptable Child Mods**: Gated Hearthfire's pre-adoption blocking dialogue branch when you own at least one M.A.R.A.S-registered home so it no longer suppresses *"I could adopt you, if you want."* on custom adoptable child mods (such as *Realistic Elven Children* / *Aymar and Friends*).
- **Adult Romance Dialogue Showing on Custom Non-`Child`-Race Children**: Added a `VoicesChild` voice-type guard alongside `IsChild` on M.A.R.A.S's adult relationship dialogue quests so modded elven and beast children whose custom races omit the `Child` race flag never receive adult romance dialogue prompts.

## 2.11.2 - 2026-12-17

### Added
- **Partner Scene Walk-In Toggles & SkyrimNet Watch Mode**: Added **Open-Relationship Walk-In Interruptions** and **Cheating Walk-In Confrontations** toggles under **Settings -> NPC Scenes**. With **SkyrimNet** installed, walking-in partners now move nearby under a watch package to talk through the moment via AI (coordinating with optional scene spectators to avoid duplicate reactions) instead of forcing vanilla dialogue, while non-SkyrimNet setups keep classic dialogue and caught infidelity continues to be recorded when disabled.
- **Directly Editable Dashboard Slider Values**: Slider numeric readouts across **Settings** are now clickable text inputs supporting direct number entry, `Enter`/`Escape`, and `Up`/`Down` arrow adjustments (`Shift` for 10x steps) with automatic clamping and snapping.

### Changed
- **Extended Child & Family Lifecycle Duration Caps**: Raised the maximum day limits for **Autonomous Family Lifecycle Scan Interval** (`3–365` days, up from `90`), **Native Pregnancy Days** and **Native Infancy Days** (`1–365` days each, up from `60`), and **Minimum Child Days Before Autonomous Training** and **Child Training Duration** (`1–730` days each, up from `120`) across Settings, presets, and runtime clamps.
- **Child Spawn Provider Guards**: Disabled the Dashboard **Spawn Child** and **Spawn Adult** buttons with clear tooltips (and added runtime guards) when no compatible physical child spawner (**M.O.R.W.H.A**, **Fertility Mode Reloaded**, or **Beeing Female NG**) is installed.

### Fixed
- **Beeing Female Children & Banter Couples Permanently Silenced in SkyrimNet**: Purged stale negative `SkyrimNet_ActorBlacklistFaction` entries left behind in actor faction changes after unmuting *Beeing Female NG* Stage 1 infants promoted to Stage 2 children and NPC banter scene participants, and automatically healed previously affected children and adults on save load so they can converse normally via **SkyrimNet**.
- **Optional Intimate Scene Integration Compatibility & Tracking**: Fixed scene startup, event tracking (affection, infidelity detection, and children leaving the room), dual-framework load orders, and multi-actor join fallbacks across optional intimate scene integrations (including OStim Standalone without OStim Hot Swap, Classic SexLab 1.63–1.66b, and SexLab P+ v2+).
- **Partner Scene Dialogue Timing & Stuck Walk-Ins**: Fixed partner intimate dialogue triggering before conversation closed, removed an unintended 12-hour global lockout between partners, and added missing alias cleanup on walk-in dialogue responses and scene end so partners never get stuck after walk-in encounters.

## 2.11.1 - 2026-12-14

### Changed
- **Simplified, Deterministic Child Detection**: Replaced the layered heuristic checks introduced in v2.11.0 with straightforward Skyrim record checks (the standard Child race flag, vanilla child races, child voice or character-creation presets on child-sized races such as *RS Elven and Beast Children*, Hearthfire adoption faction membership, and child NPC class/voice on non-vanilla-adult races). Trying to maintain guesswork heuristics to compensate for every misconfigured third-party plugin creates unnecessary fragility and collateral bugs; it is not M.A.R.A.S's job to work around broken mods—if a third-party mod strips child flags and authors a child NPC to look indistinguishable from an adult across its flags and properties, that mod needs to fix its own records.

### Added
- **Built-In Compatibility Patch — *FDE Aela***: Added `FDE Aela.esp` (*Aela the Huntress*) proposal gating to `FollowerDialogueExpansionTypesOverride.json`.

### Fixed
- **Startup Freeze with Malformed Third-Party Race Plugins**: Fixed an infinite freeze before the main menu on load orders containing malformed third-party plugins with circular race armor inheritance (for example, broken summon race tweaks).
- **Vanilla Adult Hroki Recognition**: Fixed vanilla adult **Hroki** in Markarth being misidentified as a child on load orders without USSEP or where a visual replacer restores her vanilla `Child` class record.

## 2.11.0 - 2026-12-13

### Added
- **Autonomous World Family Lifecycle (NPC Births & Academy Apprenticeships)**: NPC couples across Skyrim can now organically conceive biological children and enroll grown children (including safe non-quest vanilla children by default, with a toggle in **Settings -> Children & Pets**) in fitting guild, college, temple, shrine, or werewolf-pack training academies on a configurable schedule—powered by **SkyrimNet** AI evaluation when installed (using parent disciplines, social standing, hometowns, guild ties, and a weighted couple shortlist) or **weighted dice-roll selection** in Classic Mode (weighted by relationship commitment, existing child count, inherited Beastblood, and parent skill/guild affinity)—with configurable scan intervals, per-couple child caps, optional player-partner side-relationship births, and training toggles.
- **Vanilla & Active-Quest Child Protection Rules + Post-*Heart of Dibella* Fjotra Setting**: Automatically protects quest-involved vanilla and modded children from adoption, player-house sandbox relocation (including step-child moves when marrying an NPC parent), and guild training until their associated quests are safe—covering **Aventus Aretino** (`DB01` *Innocence Lost*, including pre-start Stage `0`), **Nelkir, Frothar & Dagny** (`DA08` *The Whispering Door*), **Haming** (`MQ101` *Unbound*), **Svari** (`SolitudeFreeform03` *Return to Grace*), **Braith & Lars Battle-Born** (while `FreeformWhiterunQuest01` *Bullying Braith* is actively running), permanent protections for **Babette** and **Helgi** (`MS14`), and loaded modded children participating in active non-completed quest aliases—with clear protection hints/tooltips on **Child Adoption**, child profiles, and a live **Quest-Protected Children** list in **Settings -> Children & Pets**. **Fjotra** remains protected in Markarth's Temple of Dibella as the Sybil after `T01` (*The Heart of Dibella*) by default, with an optional **Unlock Fjotra After *"The Heart of Dibella"*** toggle in **Settings -> Children & Pets**.
- **Built-In Native Child Auto-Aging (`Expecting` -> `Infant` -> `Child`)**: Biological children created through M.A.R.A.S (via the Dashboard or autonomous world family births) now automatically progress from pregnancy through infancy to childhood on configurable in-game day timers (**Native Pregnancy Days** and **Native Infancy Days**)—even without *Fertility Mode Reloaded* or *Beeing Female NG* installed—preserving racial phenotype inheritance, inherited Werewolf Beastblood, Personal History milestones, and two-edge secret paternity drama. *(Note: M.A.R.A.S's built-in child creation is purely background lineage/record logic—it does **not** replace fertility mods and adds no pregnancy body/belly morphs, delivery animations, fertility cycles, or physical baby items; install **Fertility Mode Reloaded** or **Beeing Female NG** if you want full in-world pregnancy visuals, labor animations, and organic cycle mechanics.)*
- **Dashboard *"Make a Child"* & On-Demand *"Scan World Families"***: Added **Make a Child** buttons directly on the Household Children card, NPC Partner panels and rows, and the Matchmaking Children sub-page (allowing biological child creation at the Expecting, Infant, or Child stage with chosen gender, custom or lore-generated names, and optional paternity secrecy), plus **Scan World Families Now** in both the AI Matchmaking tab and **Settings** (with inline suggestion review and one-click apply in both SkyrimNet and Classic non-SkyrimNet modes).
- **Dedicated SkyrimNet LLM Variants for Matchmaking & Evaluations**: Added dedicated `matchmaking` and `evaluations` LLM variant slots in SkyrimNet's M.A.R.A.S settings (`MARAS.yaml`), allowing background world matchmaking/family scans and relationship/paternity evaluations to use separate models or providers independently of live conversation.
- **Named Settings Presets, Sharing & New-Game Default**: Save, apply, rename, and delete named Dashboard settings presets, export/import preset JSON files or share presets via clipboard, and designate any preset as your **New-Game Default** directly from **Settings**.
- **Single Untracked Skyrim NPC Child Adoption**: Any eligible single adult Skyrim NPC (not just tracked NPCs or married couples) can now adopt children directly from **Matchmaking -> Child Adoption**.

### Fixed
- **Fertility Mode Reloaded Detection & Legacy Fertility Mode v3 Warning**: Tightened FMR detection so legacy *Fertility Mode v3* is no longer misdetected as *Fertility Mode Reloaded*, gated FMR MCM/naming hooks accordingly, and added clear Dashboard, Welcome modal, and Fertility Settings warnings when unsupported legacy *Fertility Mode v3* is installed.
- **Safe Non-`0xFF` Placed Child Despawn for Guild Training**: Fixed sending non-`0xFF` vanilla or mod-placed child references to guild training without M.O.R.W.H.A calling `SetDelete(true)` on persistent plugin references; placed `0x00..0xFE` references now always disable cleanly via `DisableActorOnly`.
- ***"Partner Away"* Quest Stuck in Journal**: Fixed `TTM_PartnerAway` remaining listed in Active Quests after completion.
- **SkyrimNet Custom Evaluation Prompt Guard**: Fixed a `render_mode` template guard in `0501_relationship_statuses.prompt` when rendered inside custom background evaluation prompts.
- **Child Detection Hardening (Baby Animals, Creatures, Custom Races & Petite Followers)**: Refined read-only child classification so modded baby animals and creatures are no longer treated as children (preventing wildlife from fleeing or teleporting away during intimate scenes) and custom playable adult or petite custom-race followers (including when installed alongside playable-child overhauls such as *RS Elven and Beast Children*) are never misclassified as children, while preserving support for Playable-Child / stripped-flag child overhauls and skipping hostile combat actors during child-flee checks.

## 2.10.0 - 2026-12-11

### Added
- **Per-NPC & Player Personal History Timelines (`History` Tab)**: Added a dedicated **History** tab on every NPC and Player detail sheet (persisted per save in a bounded 50-entry log) tracking chronological relationship transitions, daily and permanent affection changes (with a live *"Today's Affection"* breakdown), child milestones (expecting, births, adoptions, custody transfers, growth, academy training, Daedric blessings, pets, critters, and bereavements), **OStim / SexLab / AWWW!** intimate moments, spouse hierarchy promotions and demotions (including automatic shifts on divorce or death), house moves, open/closed relationship agreements, declined proposals, and M.A.R.A.S-generated memories—with optional on-demand chronological **SkyrimNet** memories, category filters, and spoiler-free **Intrigue Mode** masking (automatically clearing `"Secret"` badges once an affair or paternity secret is revealed).
- **Expanded Province Chronicle & Activity Feed**: Expanded the Overview **Activity Feed** (and home widget) to surface deduplicated world-wide life events including house moves, child custody transfers, open/closed relationship agreements, child growth and academy graduations, pregnancy losses, and widowhood/bereavements.
- **Built-In Compatibility Patch — *Ashe - Crystal Heart***: Added bundled archetype overrides and romance-quest synchronization (`Ashe - Fire and Blood.esp`) for **Ashe**, automatically transitioning to `Dating` when her romance path completes while protecting her personal questline from premature generic proposals.
- **Biological Parent Assignment for Unadopted Children**: Assigning a Biological Mother or Biological Father in the Dashboard to an unregistered child NPC now automatically creates a biological-only child record without forcing guardianship or marking them adopted.

### Fixed
- **Skyrim VR SKSE Task Deadlock & Modal Focus Hardening**: Replaced blocking main-thread SKSE task queuing on Skyrim VR with a lock-free ring queue to prevent deadlocks during `Main::Update`, and hardened standalone modal DOM and blocking-menu guards.
- **Child Clothing Gifts, Allowances & Single-Parent Move-Home Dialogue**: Fixed Hearthfire clothing gifts given via *"I have something for you"* equipping immediately (persisting across sleep and save reloads while moving old outfits and non-gift items to the child chest), fixed child allowance gold condition checks, and fixed single-parent *"Time to move to a new home"* dialogue failing due to an invalid `QuestAlias 0` condition.
- **Child Pets, Existing-Save Critter Prompts & Spouse Hellos**: Fixed stray pet rehire dialogue after dismissing a pet, pet ForceGreet ordering and bailout cleanup, missing critter name prompts (`"A rabbit?"`, `"A fox?"`, etc.) on existing saves, and spouse hello dialogue conditions.
- **Custom Follower Teammate Tracking**: Fixed custom-framework followers (such as Serana) repeatedly toggling teammate status, follower buffs, and package overrides whenever they temporarily switched from following to sandboxing or idle packages.

## 2.9.2 - 2026-12-10

### Added
- **In-World Adoption Dialogue for Custom & M.A.R.A.S Homes**: Added a vanilla-voiced adoption dialogue branch (reusing vanilla Hearthfire SharedInfo audio for vanilla-voiced children, with subtitle fallbacks for unique/custom-voiced children) so both vanilla and custom modded children can be adopted directly through conversation into any M.A.R.A.S-registered custom home—without needing a vanilla Hearthfire house first—while keeping vanilla Hearthfire adoption active whenever no M.A.R.A.S home is registered.
- **Translations Sync**: Updated the `TT_MARAS.esp` DSD template and all 9 language packs (`de`, `es`, `fr`, `ja`, `ko`, `pl`, `tr`, `uk`, `zh-CN`) with the new adoption dialogue prompts and fallback lines.

### Fixed
- **Vanilla Street Urchins Losing Intro & Adoption Dialogue**: Stopped initial Hearthfire migration from resetting `BYOHRelationshipAdoptable` prematurely or overwriting unadopted street urchins' (`Sofie`, `Alesan`, `Lucia`, `Blaise`) faction ranks, preserving their opening scenes, donation options, adoption lines, and vanilla/Hearthfire house bedroom flags—plus added an automatic one-time repair on load for existing saves affected by earlier versions.
- **Custom / Modded Child Recognition in Dashboard UI**: Expanded child indexing and classification to recognize adoptable modded children regardless of custom race flags, non-`Child` classes, or non-`Unique` NPC flags so they appear for adoption in the Dashboard UI without first buying a vanilla house.
- **Lover's Ledger Dialogue Intimacy Bonuses**: Fixed `TT_LoversLedger.esp` plugin detection and corrected the `exclusiveSex` and `partOfSameGroupSex` key lookups used for dialogue intimacy bonuses.

## 2.9.1 - 2026-12-09

### Added
- **Unique & Custom-Voiced Child Compatibility (`Adopt Aventus Aretino` & Modded Children)**: Replaced legacy Hearthfire voice-type locks (`MaleChild`/`FemaleChild`/`BYOHVoicesAdoptedChildren`) on child household dialogues and ForceGreets with `TTM_PlayerChild` faction and gender checks, so unique-voiced vanilla children (such as **Aventus Aretino**) and custom-voiced modded children can participate in all M.A.R.A.S child interactions without getting stuck in ForceGreet stalking loops.
- **Vanilla-Voiced Child Priority for Welcome-Home ForceGreets**: In mixed households containing both vanilla-voiced and unique/custom-voiced children, M.A.R.A.S now prioritizes vanilla-voiced children for welcome-home ForceGreets and two-child name-calling intros, while falling back cleanly to unique-voiced children whenever no vanilla-voiced child is eligible.
- **Built-In Compatibility Patch — *FDE Faralda***: Added `FDE Faralda.esp` (`Faralda`) support to `FollowerDialogueExpansionTypesOverride.json`.

### Fixed
- **Skyrim AE Gold Check CTD**: Replaced unsafe `RE::Actor::GetGoldAmount` calls with direct `Gold001` inventory counting across child training tuition, spouse income/divorce settlements, and player misc stats tracking, preventing crashes on Skyrim AE.

## 2.9.0 - 2026-12-08

> **Native Patch-ESP-Free Integration with *FAMILY LIFE - Immersive Dialogue Expansion - Hearthfire*:** Brings full, zero-patch-ESP support for **IDE Hearthfire** directly into M.A.R.A.S's C++ runtime—extending child personalities, welcome-home storytelling/questioning/tattling/banter events, spouse child-check-in dialogue across 3+ children, and Serana's Hearthfire scenes to all adopted, biological, and custom-home children—alongside major stability fixes for temporary household actors, child follow packages, and welcome-home pacing.

### Added
- **Full Native, Patch-ESP-Free *FAMILY LIFE - Immersive Dialogue Expansion - Hearthfire* Integration**:
  - **Automatic In-Memory Runtime Patcher (Zero Compatibility `.esp` Required)**: Automatically detects `IDE Hearthfire.esp` at startup and bridges it directly onto M.A.R.A.S's unlimited-child household engine without modifying either plugin or requiring a separate compatibility patch:
    - Syncs IDE's child-count dialogue conditions (including Serana's child dialogue) directly to your live M.A.R.A.S household child count across all homes.
    - Re-parents spouse/follower *"How's `<Child>` doing?"* dialogue branches (Aela, Aranea, Rayya, etc.) onto M.A.R.A.S's 20-slot household sandbox while preserving all voice paths, rendering real child display names directly in dialogue prompts (no raw `<Alias...>` tags), and automatically rotating across **3+ children** after each conversation—even across quickloads and save reloads.
    - Extends walled-city IDE child/spouse banter quests to fire in Hearthfire manors and custom modded player homes too.
    - Deterministically assigns IDE personality archetypes (*Rowdy, Pensive, Curious, Bossy, Charming*) to every household child—including **Fertility Mode Reloaded**, **Beeing Female NG**, **M.O.R.W.H.A**, and custom children—and mirrors the cross-mod *Pensive* signal (`IvarsteadKlimmekHouseFaction`) so standalone FDE modules detect them cleanly.
  - **Balanced Child Greetings & Serana Critter Scene**: Integrates IDE's 4 child welcome-home events (*Storytelling, Questioning, Tattling,* and *Two-Child Banter*) alongside classic Hearthfire greetings with balanced weights, Questioning cooldowns, and same-personality Tattling guards, syncs IDE's `Spouse` alias to your active house spouse, and triggers Serana's critter adoption scene when married to her.
  - **Future-Update Health Audit & Dashboard Warning Banner**: Continuously verifies IDE integration points (rolling back any individual branch cleanly if a future IDE update changes its audio layout) and displays a dismissible Dashboard warning banner + HUD notice (and `maras debug` report entry) if an upstream mod update ever degrades an integration point.
- **Per-House Welcome-Home Greeting Cooldown**: Added a 1 in-game day per-house cooldown on normal child Welcome-Home forcegreets (matching vanilla Hearthfire's `WelcomeHomeDelay`) plus back-to-back anti-repetition across vanilla and IDE greetings so stepping out and back through your front door no longer spams greetings.
- **Temporary Household Actor Persistence**: Automatically persists non-persistent (`0xFF` / dynamically spawned) player-household children, partners/tenants, ex-partners, and dynamic non-player child follow-parents through a prioritized Papyrus persistence list (excluding ordinary town NPCs and pure Candidates) so dynamically spawned family members stay valid and never lose AI/package tracking when cells unload.

### Fixed
- **Dangling `ExtraLinkedRef` CTD on Non-Player Child Follow Packages**: Hardened non-player child follow-parent linking (`0x377`) so M.A.R.A.S never attaches a raw `ExtraLinkedRef` to a non-persistent actor (preventing crashes in `BGSAIWorldLocationRefRadius` when a temporary parent's cell unloads), automatically re-converging dynamic children once their parent is persisted and keeping unhoused vanilla town/step-children on their native schedules.
- **Player-Born Children & Adoption Greeting Repeats**: Excluded children born or presumed born to the player from one-time *"thank you for adopting me"* welcome-home greetings, prevented newly adopted greetings from repeating on subsequent visits, and fixed the vanilla adoption activation lock on adopted children.
- **Post-Load Sandbox & IDE Convergence**: Fixed IDE dialogue condition patching and child prompt bindings after save loads and quickloads so primary and sibling alias conditions stay cleanly separated across all household children, and removed obsolete `SkyMessage` script remnants.

## 2.8.0 - 2026-12-06

> **First Stable v2 Release:** Graduates the `2.x` alpha series into a full stable release, uniting the C++23 SKSE relationship & family engine, the **Hearthlight Obsidian** **Magelight UI** Dashboard (`Alt + B`), deep **SkyrimNet**, **Fertility Mode Reloaded / Beeing Female NG**, **AWWW!**, **OStim / SexLab**, and **M.O.R.W.H.A** integrations, built-in custom follower compatibility, and full localization support.

### Highlights (Stable v2 Release)
- **Hearthlight Obsidian Magelight UI Dashboard (`Alt + B`) & Standalone Modals**: Full in-game household, NPC directory, couples, chronicle, matchmaking, and searchable settings dashboard with 4K/ultrawide scaling, auto-pause, interactive first-load welcome tour and help guide, spoiler-free **Intrigue (Secrets) Mode**, and standalone pop-up modals replacing legacy MCM and UIExtensions menus.
- **Relationships, Partner Agency & Living Society**: Independent commitment paths (`Lover`, `Dating`, `Engaged`, `Married`), dynamic affection (`0–100`), estrangement ultimatums and divorce settlements, spouse hierarchy with 14 household and follower buffs, two-stage player partner affairs (`Talking Stage` -> `Physical Affair`), home-arrival confrontations and tavern notes, ambient NPC couple banter scenes (including player walk-in interruptions), and autonomous world matchmaking.
- **Property Management, Custom Player Homes & Living Spouse Routines**: Dedicated Properties manager with custom modded home registration and Hearthfire child-marker placement, shared spouse homes, 9 specialized home shops, and configurable **Stay** (with daytime city outings), **Commute**, and **Original** spouse routines.
- **Unlimited Adoptions, Biological Fertility, 22 Training Academies & Adult Offspring**: Full **Fertility Mode Reloaded (v1.0.7+)** and **Beeing Female NG (v3.6.4+)** lifecycle from expecting (including two-stage hidden affair pregnancies, inherited Werewolf Beastblood, and secret paternity drama) through interactive child naming, 22 guilds/colleges/temples/shrines/werewolf-pack training academies, and independent grown adult adventurer children with optional **M.O.R.W.H.A** genetic spawning.
- **Integrations, Localization, Diagnostics & Cross-Runtime Support**: SkyrimNet **Decisions (Jev)** + Chat LLM evaluations, 18 conversational AI actions, real-time TTS voicing, perspective-isolated shared episode memories (carrying childhood memories into adulthood), built-in custom follower compatibility patches, **AWWW!** affectionate-touch hooks, built-in **OStim / SexLab** intimacy affection, **Native EditorID Fix** support, multi-language support (with full **Ukrainian** translation pack), `maras debug` diagnostic bundles, save-upgrade protection, and MIT-licensed `FatelessAI/CommonLibVR` + Address Library v5 support (Skyrim SE `1.5.97`, AE `1.6.x` / `1.7.x`, and VR).

### Changed
- **Natural SkyrimNet Action-Decline Narration**: Updated **Decline (Explain)** modal events sent to SkyrimNet to use the player's actual character name and natural action-specific phrasing (across proposals, engagements, breakups, open-relationship agreements, confessions, and matchmaking) instead of generic `"The player declined ..."` text.

## 2.7.3.alpha - 2026-12-05

### Changed
- **SKSE Runtime & Compatibility**: Rebuilt `MARAS.dll` against MIT-licensed `FatelessAI/CommonLibVR` with Address Library v5 support (covering Skyrim SE `1.5.97`, AE `1.6.x` / `1.7.x`, and VR).

### Fixed
- **SkyrimNet Decline Trigger Audience**: Fixed the `ttm_action_decline` SkyrimNet trigger to target the valid `originator` audience so declined relationship actions narrate reliably.

## 2.7.2.alpha - 2026-12-05

### Added
- **Walking In on Partner NPC Banter Scenes (SkyrimNet)**: Approaching your partner mid-conversation during an ambient NPC banter scene now interrupts the scene and triggers an immediate in-character reaction—exposing secret affairs on the spot (properly attributed as caught-in-the-act rather than paramour-exposed) and letting open-relationship or faithful partners react naturally, while sneaking keeps you unnoticed unless you bump right into them.
- **Native EditorID Fix Support**: Added direct support for **Native EditorID Fix** (with automatic fallback to `powerofthree's Tweaks`) for more reliable NPC, package, faction, and furniture lookups.

### Changed
- **Smarter Affection Events & Cheating Penalty Balance (SkyrimNet)**: Spouse affection change events sent to SkyrimNet now include directional reason cues (clearly distinguishing who cheated or why affection shifted) with cleaner event formatting, and affection penalties when a partner cheats on you now floor at **Troubled (25)** instead of dropping straight to estranged.
- **Cleaner NPC Indexing & Matchmaking Rosters**: Hardened world indexing and matchmaking candidate filtering to exclude placeholder/test/ghost/clone actors, disabled, summonable, or feral/hostile NPCs, non-dialogue races, Daedric voices, feral bosses, and holding-cell actors, and deduplicated same-name NPCs in AI matchmaking rosters.
- **Cleaner Adult-Child Inn Travel Destinations**: Filtered out bath/shower/utility sub-rooms, dungeons, player houses, and off-limits holding cells from grown adult children's independent inn travels, and automatically rotated saved travel assignments pointing to invalid rooms on load.

### Fixed
- **Dashboard Card Rendering on macOS CrossOver / Wine (DXMT)**: Reworked Dashboard card plates to use radial-gradient + solid theme token fills (`--panel-bg` / `--panel-raised-bg`) and uniform borders with top inset highlights instead of vertical `linear-gradient` + per-side `border-top-color` on rounded containers—fixing solid white/gray card corruption on CrossOver/DXMT setups while preserving the exact Hearthlight Obsidian look on Windows.
- **Property Assignment Commute Guardrails**: Fixed property/family assignment pop-ups so the **Commute** routine option is dynamically disabled when a spouse does not live in the selected player home's city.
- **SkyrimNet Prompts, Action Descriptions & Malformed Memory JSON**: Stopped internal M.A.R.A.S status tokens from leaking into SkyrimNet relationship memory prompts, cleaned up unrendered Jinja expressions in SkyrimNet action parameter descriptions, and added automatic JSON repair with a programmatic fallback so malformed LLM memory responses are recovered instead of dropped.
- **Banter Scene Lifecycle & Infidelity Checks**: Hardened ambient banter scene start-failure rollbacks, end cleanup, and directional infidelity checks so failed scenes do not strand cooldowns or state.
- **Save-Load Buff Preservation & Startup Log Hygiene**: Consolidated post-load convergence to stop spouse buff perks from being briefly wiped on load, skipped adult faction syncing for unregistered child actors while preserving initially-disabled actor state across save reloads, eliminated optional-mod startup error log spam when optional followers or integrations are absent, quieted read-only Dashboard compatibility lookups, and updated diagnostics to probe `Magelight.dll` cleanly.

## 2.7.1.alpha - 2026-12-03

### Fixed
- **Startup Crash with Alias-Based Dialogue Conditions**: Fixed a crash to desktop during game startup when scanning dialogue mods whose `GetIsReference` or `GetIsID` conditions target quest aliases or package data (such as *SexLab Dialogues*), and ensured read-only alias inspection never clears forced quest-alias reference handles.
- **Per-Save Settings & INI Baseline Preservation**: Fixed updating INI baseline defaults accidentally overwriting active per-save settings in memory, lowered the priority of the `(M) Ever think we could be something more?` courtship opener so it no longer crowds the top of NPC dialogue menus, and removed the forced walking speed restriction during spouse city outings.
- **No-AI Courtship & Proposal Dialogue Chances**: Fixed dating, lover, and marriage dialogue success chances not refreshing when opening dialogue with registered NPCs who do not yet have an active relationship with you.
- **Dashboard Settings Search**: Fixed the Settings page search filter properly filtering sections and matching individual setting rows across tabs.

## 2.7.0.alpha - 2026-12-03

### Added
- **Property Management, Custom Player Homes & Living Spouse Routines**:
  - Added a dedicated **Household -> Properties** view showing every player home's detected beds, linked rooms/wings, crafting amenities, nearby city places, resident family units, spouse shops, and **Shared Spouse Homes**.
  - **Custom House Registration & Child Markers**: Register any modded interior or private estate as a custom M.A.R.A.S player home where you stand, link extra rooms or wings, relocate home markers, and drop custom Hearthfire child-support markers (room/outside play, chores, toy play, gift chest) so non-Hearthfire modded homes can fully support children.
  - **Spouse Daily Routines & Daytime City Outings**: Set each housed spouse's routine to **Stay** (live at home with optional daytime outings to nearby markets, taverns, shops, or temples), **Commute** (keep their daytime job in their home city and return home off-work), or **Original** (keep their vanilla schedule), alongside quick **Move Family**, **Move All**, and **Summon Tenants** actions.
- **Built-In Custom Follower Compatibility & Dashboard Editor**:
  - Bundled out-of-the-box custom follower trait overrides and marriage-quest integrations directly into the main mod (replacing the separate Patches FOMOD) for **Serana (SDA / SDE)**, **Kaidan (2 / KRCE)**, **Sofia**, **Vilja**, **Mirai**, **M'rissi**, **Auri**, **Aniya**, **Remiel**, **Val Serano**, **Astrid**, **Livia**, **Lyssia**, **Neiva**, and **Dawnguard Royal Family**, keeping custom follower romance quests intact without premature generic proposal prompts.
  - Added an interactive **Settings -> Compatibility & Debug** rule manager and per-NPC **Rules & Technical** view to inspect and adjust compatibility overrides directly in-game.
- **Optional AWWW! Integration**:
  - Added native integration with **AWWW!**: affectionate hugs, kisses, and touches build partner affection scaled by temperament; rough handling lowers affection; estranged or troubled partners and close family members properly refuse romantic actions; and witnessed secret affairs trigger caught-in-the-act interruptions.
- **Optional MORWHA Integration**:
  - Added native integration with **MORWHA** for biological child and grown adult adventurer spawning—inheriting parental genetics, equipping academy outfits, spells, perks, and combat styles, and scaling dynamically as you level up—while preserving the standard built-in child spawning pipeline when MORWHA is not installed.
- **One-Command Diagnostic Support Bundle (`maras debug` & `maras status`)**:
  - Added the `maras debug` console command (works even from the Main Menu, and includes a selected NPC when clicked) to automatically pack relevant logs, load order, safe configs, live diagnostics, and state dumps into `SKSE\MARAS_Debug\MARAS_Debug_<timestamp>.zip` and copy the file path to your clipboard, plus `maras status` for quick runtime status checks.

### Changed
- **Complete Hearthlight Obsidian Dashboard Revamp & 4K Scaling**:
  - Redesigned the `Alt + B` **Magelight UI** Dashboard with a dark obsidian and warm amber visual style, resizable windowing, proportional 4K and ultrawide scaling, container-adaptive layouts across narrow and fullscreen windows, tabbed NPC dossiers with a full-height **Bond Inspector Drawer**, and a consolidated searchable **Settings** page.
  - Rebuilt **Household -> Partners** and **Household -> Children** into filterable, groupable, sortable character and dynasty card grids (with an optional compact list toggle) showcasing spouse hierarchy crests, active household blessings, live routines/outings, 5-stage child lifecycle bars, pets and critters, and one-click milestone or teleport actions.
  - Upgraded **Society -> Couples** (added `All` / `NPC-NPC` / `With Player` scope filtering, sorting, inline `Open` / `Affair` / `Children` tags, and click-to-inspect bond medallions) and **Society -> Chronicle** (day-grouped timeline chapters, readable entries with clickable actors, plus family births/adoptions/training and affair events honoring **Secrets** mode).
  - Updated the **Ukrainian (`uk`)** translation pack to **100%** coverage across all new UI, property management, compatibility, and integration strings.

## 2.6.4.alpha - 2026-11-30

### Added
- **First-Load Welcome Modal, Interactive Dashboard Tour & In-Game Guide**:
  - Added a first-load **Welcome to M.A.R.A.S** pop-up showing your configured Dashboard hotkey, detected integrations (**SkyrimNet**, **Fertility Mode Reloaded**, **Beeing Female NG**, **OStim**, and **SexLab**), a quick reminder to manage biological children through the M.A.R.A.S Dashboard instead of fertility-mod MCM menus, and a persistent option to skip the intro on future saves.
  - Added a guided interactive **Dashboard Tour** walking through the main panels and controls, plus a searchable-style tabbed **Help & Guide** modal (`?` button in the Dashboard header) covering Getting Started, Relationships, Households & Buffs, Children & Fertility, Intrigue & Secrets, OStim / SexLab, and SkyrimNet AI.

### Fixed
- **Playable-Child & Killable-Child Mod Compatibility (Child Adoption & Adult Guards)**:
  - Added read-only fallback child recognition so Skyrim orphans and modded children still appear on **Matchmaking -> Child Adoption** and remain excluded from adult-only romance, matchmaking, banter, and paternity flows—and protected by child cell evacuation—even when a Playable-Child, Killable-Child, or child-overhaul mod strips Skyrim's `Child` flag from child races, without modifying race flags in memory or interfering with Playable-Child player characters.
  - Added a startup warning in `MARAS.log` identifying any child races missing the `Child` flag along with the plugin overwriting them.

## 2.6.3.alpha - 2026-11-24

### Fixed
- **Engagement & Temple of Mara Wedding Reliability**: Fixed engaging NPCs with a low vanilla relationship rank (such as NPCs promoted directly from the Dashboard) accidentally triggering Skyrim's wedding-breakup quest instead of advancing to the Temple of Mara ceremony, and eliminated a spurious marriage-quest warning when non-spouse NPCs die.
- **NPC Matchmaking & Partner Agency (Automatic & Manual)**:
  - Fixed automatic scheduled matchmaking, manual per-NPC **Suggest Matches**, and **Global Matchmaking** failing to trigger or render prompts cleanly in SkyrimNet, and fixed manual/global suggestions auto-applying instead of opening the review preview when confirmation is enabled.
  - Fixed Partner Agency evaluations (SkyrimNet Decisions & Chat LLM) properly respecting the chosen candidate, forming full side-lover relationships, keeping undiscovered player affairs hidden from unaware partners, honoring **Secrets** mode in review modals, and gating home-arrival events to the partner's actual home location with valid side lovers.
  - Fixed background banter cooldowns being consumed prematurely at midnight before location-change scenes could run.
- **Relationships, Infidelity, Open Couples & Hierarchy**:
  - Fixed walk-in / caught-in-the-act cheating encounters properly marking the affair as discovered so confrontation dialogue, **Secrets** mode visibility, and faction states stay in sync.
  - Fixed closing an open relationship properly running full cleanup on ended side-lover relationships and resetting exclusive-partner status cleanly, and prevented double affection penalties when re-opening an already-open pair.
  - Fixed spouse hierarchy promotions (rank-up notifications, affection updates, and faction sync) after divorce, bereavement, or unregistering a spouse, and prevented invalid or dead actors from corrupting relationship records.
- **Children, Fertility & Household Management**:
  - Restored daily household child welcome-home greetings (`Forcegreet`) and excluded physical **Beeing Female NG** infants from young-child greeting rolls.
  - Fixed removing sole-player, divorced-parent, or widowed-parent children from a player house, restored family-unit relocation and training-academy metadata/stage guards, fixed mixed live/stillbirth **Beeing Female NG** delivery handling, and fixed a duplicate child-custody event when a tracked parent dies.
  - Fixed **Fertility Mode Reloaded** / **Beeing Female NG** child naming pop-ups freezing or blocking subsequent births if cancelled or aborted.
- **Magelight UI, Pop-Ups, Hotkeys & Save-Switching Stability**:
  - Fixed pop-up dialogs and latent actions hanging if Magelight UI is unavailable, reloaded, or loses UI focus, and eliminated focus/pause thrashing across queued back-to-back modals.
  - Fixed Dashboard loading spinners locking out when closed mid-fetch, prevented debounced Dashboard edits from leaking across save reloads, and restored custom `MARAS.ini` hotkey scancodes, left/right modifiers, disabling the hotkey with `0` / `none`, and legacy Papyrus setting keys.

## 2.6.2.alpha - 2026-11-20

### Fixed
- **Temple of Mara & Modded Wedding Completion**: Fixed marriage ceremonies reverting the spouse's status back to **Engaged** after a wedding at the Temple of Mara (or a custom follower wedding quest) completed instead of advancing to **Married**.
- **Non-Vanilla NPC Weddings & Candidate Registration**: Fixed NPCs outside Skyrim's default marriage pool (such as Carlotta Valentia and other town NPCs) properly entering the marriage candidate pool and starting the Temple of Mara wedding ceremony whether registered through courtship dialogue or promoted directly in the Dashboard.
- **Custom Follower Proposal Compatibility**: Fixed custom-voiced followers with their own marriage systems keeping their custom proposal handling intact during early courtship stages instead of unlocking generic M.A.R.A.S proposal dialogue prematurely before engagement or marriage.
- **Romance Dialogue Gender Filter on Candidates**: Fixed the non-marriage relationship management dialogue respecting your **Start Romance Dialogue Gender** setting when speaking with **Candidate** NPCs, while keeping management options available for existing partners.
- **SkyrimNet Bundle Registration**: Fixed the SkyrimNet external bundle manifest version format so SkyrimNet properly recognizes and registers M.A.R.A.S.

## 2.6.1.alpha - 2026-11-19

### Fixed
- **Adult Children & Close Family Romance Guardrails**: Added strict family-relation safeguards preventing grown adult children and other close family members from entering romantic relationships, marriage proposals, courtship/potential-marriage dialogue, romantic gift/intimacy affection, or walk-in intimacy joins with you or their parents and close relatives.

## 2.6.0.alpha - 2026-11-18

> **Important — UI Requirement Change:** M.A.R.A.S now uses **[Magelight UI](https://github.com/Severause/MagelightUI)** instead of **Prisma UI** to power the in-game Dashboard (`Alt + B`) and pop-up menus. Please install **Magelight UI** when updating (Prisma UI is no longer required by M.A.R.A.S).

### Added
- **Child Training Academies & Growing Into Adult Adventurers**:
  - **22 Training Schools, Guilds, Temples & Shrines**: Once a biological child grows into a young child (whether unspawned or already living in your home), you can send them off to train at **22 locations across Skyrim and Tamriel**—including the *College of Winterhold*, *Jorrvaskr*, *Thieves Guild*, *Dark Brotherhood*, *Bards College*, *Stormcloaks*, *Imperial Legion*, *Sky Haven Temple*, *Fort Dawnguard*, *Stendarr's Beacon*, *Temple of Kynareth*, *House Telvanni*, *College of Whispers*, *The Synod*, *School of Julianos*, *Fighters Guild*, **4 Daedric Shrines** (*Meridia*, *Boethiah*, *Nocturnal*, *Molag Bal*), and **2 Werewolf Packs** (*Frostmoon Crag* and *The Underforge* for children with Beastblood).
  - **Parent Guild Discounts & Custom Settings**: Tuition varies by academy prestige, and if a parent or guardian is a member or leader of that faction, you automatically receive a **10% member** or **25% leader** discount. You can adjust training duration (default `14` days), base tuition cost (default `2,000` gold), and guild membership rules in **Settings -> Children & Pets**, or finish training early from the child's profile.
  - **Grown Adult Children (`Spawn Adult`)**: Graduated children can be spawned into Skyrim as full-grown adult adventurers and recruitable followers! They inherit their look (hair color, eye color, skin tone, and height) and natural talents from their biological parents, guidance and starting gold from the guardians who raised them, class gear/spells/perks from their academy (growing stronger alongside you as you level up), and even a **Daedric Champion Blessing** if you have completed Daedric quests.
  - **Independent Traveling Life**: When grown adult children aren't assigned to live in one of your homes or married to you, they travel across Skyrim on their own—staying at inns and taverns for a few days at a time and occasionally coming home to visit family.
  - **Inherited Werewolf Beastblood**: Biological children have a **50% chance** to inherit Beastblood when one biological parent is a werewolf (or **100%** when both are werewolves), unlocking Werewolf Pack training paths. While **Secrets** mode is hidden, Beastblood inherited from an undiscovered secret father stays hidden until the truth comes out.
  - **Continuous Childhood-to-Adulthood AI Memories (SkyrimNet)**: When a spawned young child leaves for training and later returns as an adult, they keep all of their childhood memories, conversations, diaries, and evolving character biography—along with new memories of their training—so they remember growing up with you.
- **Multi-Language Support & Ukrainian Translation**:
  - **Full Translation Support**: Every Dashboard screen, pop-up window, notification, spouse buff, child training path, letter, quest, and dialogue line can now be translated cleanly without editing the main mod plugin, with any untranslated text falling back smoothly to English instead of broken placeholders.
  - **In-Game Language Selector**: Added a **Language** selector in **Settings -> General** with automatic Skyrim language detection and an instant **Reload** button that applies language updates without restarting the game.
  - **Ukrainian Language Pack**: Added a complete Ukrainian translation covering the Dashboard, pop-ups, quests, letters, and dialogue (available in the separate Translations FOMOD installer).
- **Safer & Friendlier Fertility Mod Integration (FMR & Beeing Female NG)**:
  - **Child Naming Window**: When a newborn in **Fertility Mode Reloaded** grows into a young child, M.A.R.A.S now opens an interactive **Name Your Son / Daughter** window where you can type any custom name, pick from suggested lore-friendly racial names, or roll a random lore name.
  - **Old MCM Button Protection**: Clicking child spawn, training, orphanage, grow-up, or adult summon/dismiss buttons inside the **Fertility Mode Reloaded** or **Beeing Female NG** SkyUI MCM menus is now safely blocked *before* any gold is spent or child data gets out of sync, showing a helpful prompt with a one-click **Open M.A.R.A.S. Dashboard** button instead.
  - **Existing Child & Pregnancy Import Checklist**: Loading M.A.R.A.S for the first time on a save that already has adopted children or fertility-mod pregnancies/babies now shows a checklist so you can choose which ones to import and uncheck any old or unwanted entries.
- **Save Upgrade Protection**:
  - Added automatic safety checks when loading saves from older versions of M.A.R.A.S. If anything ever fails to upgrade cleanly, a warning screen alerts you immediately before you save over your game and writes a support report.

### Changed
- **Switched Dashboard UI to Magelight UI**: Migrated the in-game Dashboard (`Alt + B`) and all interactive pop-up windows from Prisma UI to **Magelight UI** for smoother responsiveness and reliability.
- **Smarter Family Moves & Child Spawning**:
  - Moving a child to a player house brings along their siblings and eligible co-parent without forcing an unhoused spouse or follower to stay indoors all day unless you move that spouse directly or enable **Stay at Home**, and already-housed spouses update their home smoothly without abrupt teleports.
  - Clicking **Spawn Child** or **Spawn Adult** in the Dashboard now automatically closes the menu so your newly arrived child can walk up and greet you right away.
- **Faster & Smoother Background Performance**: Rebuilt M.A.R.A.S's relationship, affection, household, buff, and marriage systems behind the scenes to reduce script lag, speed up Dashboard updates, and keep large households running smoothly.
- **Richer SkyrimNet AI Awareness**: Improved AI biography and relationship guidance so NPCs better understand relationship commitment levels during inner thoughts and background scenes, and remember specific details about where their children trained.

### Fixed
- **Loading Screen Freezes & Black Screens**: Fixed rare freezes and black screens that could occur when loading a save, starting a new game, or reloading during a session.
- **Long-Playthrough & Large-Modlist Save Stability**: Fixed save-loading issues on long playthroughs with many tracked relationships, children, or large modlists so family ties and house assignments stay intact across reloads and load-order changes.
- **Secrets Mode Spoilers**: Closed several places in the Dashboard and SkyrimNet AI conversations where undiscovered affairs, hidden pregnancies, secret biological fathers, or deceased partners' and children's secrets could be spoiled while **Secrets** mode was hidden.
- **Shared Spouse Homes After Breakups or Loss**: Fixed shared spouse homes not properly restoring private ownership and trespassing rules after a divorce, a spouse's death, or low affection.
- **Step-Children Moving Into Player Homes**: Fixed step-children brought into a marriage properly clearing their old town home ties and settling into your player house alongside their parent.
- **Children Greeting Loops**: Fixed household children getting stuck repeating or failing to finish their welcome-home greeting when you returned home.
- **Divorce, Bereavement & Matchmaking Edge Cases**: Fixed several edge cases around divorce cleanup, deceased spouse/parent handling (including lingering buffs and orphan custody transfers), and background matchmaking respecting your orientation and partner rules.

## 2.5.1.alpha - 2026-11-12

### Fixed
- **SkyrimNet Decisions Prompts (`prompts/decisions/*.prompt`)**: Added missing question prompt lines inside `[ question ... ]` blocks across all four SkyrimNet Decisions evaluation templates (`maras_matchmaking_verify`, `maras_paternity_evaluation`, `maras_player_partner_cheating`, and `maras_step_in_evaluation`) so SkyrimNet's Jev parser properly parses and evaluates every decision block.

## 2.5.0.alpha - 2026-11-06

### Added
- **SkyrimNet Decisions Model Integration (Jev Decision Engine)**:
  - **Structured Single-Pass AI Decisions**: Integrated SkyrimNet's **Decisions API** (`prompts/decisions/`) for M.A.R.A.S background evaluations. Instead of asking a chat model to write freeform JSON, evaluations now use SkyrimNet's dedicated **Decisions** model slot for fast, single-pass probability and choice scoring—eliminating broken/unreadable JSON errors and recording AI confidence scores:
    - **Matchmaking Verification**: Evaluates each character's willingness independently—requiring mutual consent from both NPCs to start, advance, open, or close a relationship, while allowing unilateral breakups or divorces when either partner wants out.
    - **Player Partner Agency**: Evaluates whether a tempted or open-relationship partner stays faithful or picks a specific candidate from their shortlist, whether they end an ongoing affair (and whether they confess when you return home), whether they end an open-relationship fling, and whether they ask to open or close your relationship.
    - **Paternity Secret Evaluations**: Evaluates whether a paternity secret stays hidden, is confessed by the mother, or is discovered by the presumed or biological father, along with whether the deceived partner stays or ends the relationship.
    - **Biological Father Step-In**: Evaluates whether a child's true biological father steps forward to claim his child and marry the mother after a paternity-driven divorce.
  - **Automatic Chat LLM Fallback**: If no **Decisions** model route is configured in SkyrimNet (or if you turn the feature off), M.A.R.A.S automatically falls back to the standard **GameMaster** Chat LLM evaluation prompts without interrupting your game.
  - **"Use SkyrimNet Decisions (Jev)" Setting**: Added a toggle in **Settings -> SkyrimNet** (enabled by default) to switch between SkyrimNet's Decisions engine and legacy Chat LLM evaluation prompts.

### Changed
- **Smarter AI Evaluation Guidelines (Decisions & Chat Prompts)**:
  - **Off-Screen NPC Life Awareness**: Clarified in matchmaking verification and partner agency prompts that an empty recent-events log simply means you haven't been nearby recently, preventing the AI from treating a lack of player-witnessed dialogue as proof that an NPC is content or unwilling to act.
  - **Unilateral Breakups vs. Mutual Commitments**: Updated matchmaking verification rules in both Decisions and Chat prompts so breakups and divorces only require one unhappy partner, while new relationships, advancements, and open/close transitions require both characters to be compatible and willing.
  - **Explicit Temptation Drivers & Confession Motives**: Partner agency and paternity prompts now pass active temptation pressures directly into the evaluation context and recognize broader motives for confessing an affair or paternity secret (such as pressure, exhaustion from hiding it, pragmatism, or confrontation—not only guilt).
  - **Model-Aware Retry Guidance**: LLM failure/retry modals now indicate whether an evaluation failed on the **Decisions** or **GameMaster** model slot.
- **Cleaned Up Legacy Evaluation Hook**: Removed the unused `EvaluateRelationshipStatusChange` Papyrus function and its legacy `maras_evaluate_relationship_change.prompt` template.

## 2.4.0.alpha - 2026-11-05

### Added
- **Two-Stage Affair Pregnancy Secrecy (Hidden Early Pregnancy -> Visible Belly)**:
  - **Hidden Early Pregnancy**: When a partnered woman gets pregnant by someone other than her partner, neither her partner nor the biological father initially knows she is pregnant yet, and the usual pregnancy affection boost is held back until her partner actually finds out.
  - **Announcing vs. Confessing in Dialogue**: With SkyrimNet, a pregnant mother can keep the pregnancy quiet while she decides what to do, tell the biological father in private, confess the affair to her partner, or **announce the pregnancy to her partner while letting him believe the baby is his**.
  - **Visible 2nd-Trimester Belly**: Once her pregnancy begins to show in the **2nd trimester** (in both Fertility Mode Reloaded and Beeing Female NG) and she still hasn't told her partner, her partner automatically notices she is pregnant and naturally assumes the baby is his—while the biological father remains in the dark unless someone tells him.
  - **Dashboard Pregnancy Secret Controls**: Added an **Unaware of Pregnancy** badge and a secret toggle on unborn child profiles so you can see or change whether the mother's partner knows about the pregnancy yet.
- **Quality Time with Kids Boosts Partner Affection**:
  - Spending time with your household children—playing games, giving gifts or allowance, adopting pets or critters, receiving a gift from a child, or asking them to do chores—while your co-parent partner is in the same room or area now awards daily **Family Affection** (`+1` to `+3` per interaction based on their personality, up to `+6`/day) and resets their loneliness timer.
- **Automatic SkyrimNet Biographies for Grown Children**:
  - When a baby born in your playthrough grows up and appears in the world as a **Young Child** or **Adult Child**, M.A.R.A.S now automatically generates a personalized SkyrimNet character profile for them shaped by their parents' appearance, personality, skills, and hidden heritage (such as vampirism or magic), their family history, where they trained, and who they believe their parents are.
- **Connected SkyrimNet Episode Memories & Non-LLM Memory Option**:
  - **Shared Scene Memories**: Major life events—proposals, marriages, breakups, divorces, open/close relationship agreements, affair discoveries and confessions, pregnancy announcements, paternity reveals, child births, adoptions, and custody changes—now group connected moments that unfold within 90 seconds into a **single shared memory episode**. Every participant remembers the same scene from their own point of view without leaking secrets they weren't there for or don't know about.
  - **Instant Non-AI Memory Toggle**: Added an **LLM-Generated Memories** toggle in **Settings -> SkyrimNet** (and updated **Settings -> Matchmaking**). Turn it off if you prefer M.A.R.A.S to build clean, instant first-person memories without sending extra requests to your AI model.
- **Fertility Mode Reloaded Miscarriage Support**:
  - Added support for Fertility Mode Reloaded miscarriage events, automatically clearing the unborn pregnancy record, applying the emotional affection impact on the parents, and notifying SkyrimNet when nearby.

### Changed
- **Smarter SkyrimNet Event Narration (No More Off-Screen Interruptions)**:
  - SkyrimNet NPCs now only react aloud to relationship, pregnancy, child, and affair events when the people involved are **actually nearby in the same area as you**. Background matchmaking, distant births or breakups in other cities, daily affection changes, and dashboard edits are still saved to character history and memories, but will no longer make nearby NPCs around you react to events happening across Skyrim.
  - Removed duplicate back-to-back AI reactions when an NPC initiates a proposal, breakup, affair confession, or paternity reveal in dialogue, or when one event triggers several family updates at once (such as a divorce also transferring child custody).
- **One-Sided Breakups & Paternity Realizations**:
  - You and NPCs can now end a relationship, call off an engagement, or divorce through SkyrimNet even when the other partner is not standing nearby, and fathers can piece together a child's paternity when either the mother or the child is present.
- **Built-In OStim & SexLab Intimacy Affection**:
  - Intimate scenes with your partners in **OStim** and **SexLab** now award intimacy affection directly when the scene finishes (`+8` for non-sexual intimacy, `+15` for sexual scenes) without relying on external tracking scripts.

### Fixed
- **Sleeping Near Partners Anywhere**: Sleeping in the same room or area as any active partner (**Dating**, **Lover**, **Engaged**, or **Married**) now properly grants daily **Sleeping Nearby** affection and resets their loneliness timer, even when sleeping at an inn, camp, or unowned home rather than an assigned player house.
- **Follower Partner Loneliness & Adventuring Bonus**: Partners traveling with you as an active follower now receive their daily `+6` adventuring affection bonus every day and keep their loneliness timer at zero, instead of waiting until after the loneliness day threshold had passed.
- **New Relationship Loneliness Reset**: Starting or advancing an active relationship with a partner (**Dating**, **Lover**, **Engaged**, or **Married**) now immediately resets their last-interaction timer so new partners don't carry over old neglect days.
- **Partner-Only "Talking Stage" Affairs**: Fixed NPC-to-NPC affairs showing a **Talking Stage** badge; the two-stage affair progression (`Talking Stage` -> `Physical Affair`) now applies strictly to your own partners, while NPC-to-NPC affairs start directly as a regular affair.
- **Multi-Partner Affair Confessions & Exposures**: Confessing, exposing, or resolving an affair in dialogue when someone has multiple partners now only reveals or resolves the affair for the specific partner involved in the conversation instead of all of their partners at once.
- **Child Guardians & Family Relocation**: Fixed cases where the order of Guardian A and Guardian B slots could prevent shared children from relocating to a new home together with their parents, or trigger adoption affection bonuses and achievements when a biological child grew up.

## 2.3.0.alpha - 2026-10-27

### Added
- **Player Partner Agency & Infidelity Engine**: Added a dedicated background agency system for your active partners (**Dating**, **Engaged**, and **Married**), operating independently from generic NPC world matchmaking:
  - **Two-Stage Secret Affairs (`Talking Stage` -> `Physical Affair`)**: Closed-relationship partners who give in to temptation now start in a **Talking Stage** (secret letters, lingering conversations, flirtatious closeness) before escalating to a **Physical Affair** if left unresolved. Affair stages are tracked and badged in the Dashboard.
  - **Dynamic Temptation & Loyalty Drivers**: Partner temptation is calculated from affection tier (**Happy**, **Content**, **Troubled**, **Estranged**), days of player neglect, **Revenge** (if they caught you cheating), **Spouse Hierarchy** rank in polygamous households, **Shared Children** (which anchor loyalty, plus full immunity during pregnancy), and personality temperament.
  - **Realistic Local Paramours**: Tempted or open-relationship partners choose from people in their actual daily life and history—old flames, housemates under the same roof, guildmates, town neighbors, or people in the same hold—with anti-repeat rules so they don't keep getting back together with past failed flings or lovers you already confronted.
  - **Open-Relationship Side Lovers & Autonomous Breakups**: Partners in an **Open Relationship** can independently pursue consensual side lovers, and both cheating and open partners can break off their side relationships on their own when guilt sets in, when you reconnect and spend time with them, or when the novelty wears off.
- **Partner Force-Greet Conversations**: Your partners can now approach you when you return home to:
  - **Propose Opening the Relationship** (with options to agree, promise to spend more time together, scold, persuade, or intimidate).
  - **Ask to Close an Open Relationship** and become exclusive again.
  - **Confess Guilt** after breaking off a secret Talking or Physical affair on their own.
  - Ignoring a partner's pending conversation for too long carries consequences (an ignored request to open the relationship can push them into a secret Talking affair, an ignored request to close lowers affection, and an unconfessed Talking affair escalates to Physical).
- **Home-Arrival Encounters, Handwritten Notes & Tavern Rendezvous**: Returning to a partner's home can now trigger live arrival events—walking in on a Talking-Stage conversation, catching a Physical affair in the act, walking in on an open-relationship partner with their lover, or discovering a **handwritten note** left behind (a note from an open partner having dinner at a local inn, or a suspicious unsigned letter from a secret lover) that starts a quest leading you to the nearby tavern.
- **New "Partner Agency" Settings Tab & Loneliness Threshold Slider**:
  - Added a dedicated **Partner Agency** sub-page in **Settings** with toggles and sliders for closed-relationship cheating agency, open-relationship agency, SkyrimNet AI evaluation, result review modals, force-greets, home-arrival events, temptation/breakup multipliers, loyalty anchors, and day-threshold multipliers.
  - Added a master **Loneliness Threshold (Days)** slider (`1`–`14` days, default `2`) in **Settings -> General** and **Partner Agency** that controls both how many days you can be away before daily affection decay begins and the base time unit for all Partner Agency timers.
- **SkyrimNet Partner Agency Integration**: Added AI evaluation for partner affairs, open-relationship lovers, side breakups, guilt confessions, and open/close relationship proposals, along with dual first-person memory generation and expanded character prompt context (affection tier, days since last player interaction, affair stage, and pending conversation intents).

### Changed
- **Co-Spouse Intimacy in Polygamous Households**: When two or more of your active partners become intimate or form a `Lover` bond with each other, it is now treated as a consensual co-spouse bond rather than cheating on you.
- **Unconditional Partner Separation from World Matchmaking**: Your active partners (**Dating**, **Engaged**, **Married**) are now always excluded from generic NPC-to-NPC world matchmaking and ambient location banter so their relationships are governed exclusively by the Partner Agency system.
- **OStim Bed Detection Radius**: Increased the bed search radius for OStim intimate scenes so scenes reliably find beds in larger player homes and taverns.

### Fixed
- **Secrets Mode Masking**:
  - Consensual open-relationship side lovers (`Allowed`) are no longer hidden when **Secrets** mode is enabled.
  - NPC pairs who were **Divorced** or **Jilted** before starting a secret affair now display their prior Divorced/Jilted status while secrets are hidden instead of disappearing from the relationship list.
- **Walk-In Cheating Discovery**: Confronting a cheating partner or persuading/joining them when walking in on an affair now properly marks the secret affair as discovered.
- **Parent & Guardian Auto-Registration**: Biological parents, presumed fathers, and guardians assigned to a child or pregnancy are now automatically registered as tracked NPCs so their profiles always appear in the Dashboard.

## 2.2.0.alpha - 2026-10-26

### Added
- **Secrets / Intrigue Mode**: Added a **Secrets** toggle in the dashboard header and General Settings (hidden by default). When secrets are hidden, undiscovered affairs and paternity secrets are masked across the UI so you aren't spoiled on secrets your character hasn't uncovered yet (for example, showing the presumed father as the biological father until the truth comes out).
- **UI Scale & Full Screen Controls**: Added quick **UI & Font Scale** (`75%`–`150%`) and **Full Screen Mode** buttons in the dashboard header (and General Settings) to resize text and UI elements or expand the dashboard to fill the screen.
- **Pause Game While Browsing**: Added a **Pause** button in the dashboard header and an **Auto-Pause on Open** setting to pause the game world and AI while using the dashboard.
- **Interactive Parents & Guardians Editor**: You can now click any parent or guardian slot (**Guardian A**, **Guardian B**, **Biological Mother**, **Biological Father**, or **Presumed Father**) on a child's detail page to search and assign, swap, or clear parents from any adult NPC in Skyrim.
- **Dedicated Presumed Father Tracking**: Added a separate **Presumed Father** slot for children with paternity secrets, allowing unmarried partners (dating or engaged) to be tracked as the presumed father without automatically making them a household guardian.
- **Header Quick Actions**: Added a **Reload** button to the dashboard header, updated the child-flee button with a clear **Send Kids** label, and added a **Remove Child Record** button directly on a child's detail page.

### Changed
- **Unmarried Birth Custody**: Children born to unmarried parents no longer automatically assign both parents as shared guardians. Custody is now awarded to a single parent at birth based on your Child Custody settings, while married couples continue to share custody.
- **Child Custody on Marriage & Breakups**:
  - Marrying an NPC who has a child (or marrying the other biological parent of a child in your household) now properly brings the child into your shared household and resolves any paternity secret between the biological parents.
  - Breaking up a dating relationship or calling off an engagement now evaluates child custody and resolves pregnancy/paternity secrets involving the former partner, matching divorce behavior.
- **Unhoused Child Behavior**: Children in the player's household who have not yet been assigned to a home now follow and stay near their parent instead of wandering off, and newly spawned NPC children now appear beside their mother or guardian instead of at the player's location.
- **Beeing Female NG Parity**: Updated Beeing Female NG birth and child-spawning support to match Fertility Mode Reloaded's custody and co-spouse rules.
- **SkyrimNet Prompts**:
  - Added a note to character bio prompts instructing the AI that M.A.R.A.S relationship, family, pregnancy, and infidelity sections take priority over older or conflicting relationship descriptions in the character bio.
  - Improved pregnancy and paternity secret prompts so a pregnant mother hiding an affair baby no longer assumes her partner already knows about the pregnancy or already believes the baby is his.

### Fixed
- Fixed the player's name appearing with a `"(Player)"` suffix in UI views, notifications, and prompts instead of just the character's name.
- Fixed the dashboard not refreshing automatically after background or AI matchmaking updates finish applying.
- Fixed child adoption home selection opening a legacy message box instead of the new Prisma UI home selector modal.
- Fixed existing saves where an unmarried NPC's biological child with the player had their custody overwritten by the player, automatically restoring custody to the appropriate parent on load.

## 2.1.1.alpha - 2026-10-24
- Fixed Fertility Mode Reloaded (FMR 1.0.7+) newborn children remaining stuck at the `Infant` ("Newborn") stage in Prisma UI when growing up into a young child and being registered as an unrelated adopted orphan when spawned (`TTM_MainController` now subscribes to `FMR_ChildGrewUpWithMother` so `akMother` is received and matched to the mother's synthetic child record).
- Removed leftover hardcoded `sceneIdx = 4` override in `TTM_NpcsScenes` (`SetupSceneOnLocationChange`) so NPC-NPC ambient banter scenes play all randomized dialogue variants instead of repeating index 4.

## 2.1.0.alpha - 2026-10-22
- Added standalone Prisma UI modal system (`PrismaModalManager` and `<PrismaModalHost />`) replacing all native `RE::MessageBoxMenu`, `BGSMessage.Show()`, and `UIExtensions` (`UIListMenu`) popups across C++ and Papyrus — supports thread-safe FIFO modal queuing, checklists with per-row status dropdowns, checkboxes, selects, info boxes, and full keyboard/mouse navigation (`WASD`, Arrow keys, `Tab`, `Enter`/`Space`/`E`) while pausing the game independently of the main dashboard.
- Migrated all relationship and open-relationship confirmation popups (`ConfirmationModal`), wedding skip prompts (`ShowSkipWeddingModal` with "remember my choice" option), itemized divorce settlement notices (`ShowDivorceSettlementModal` with direct gold payment vs. hold bounty choice), single-step spouse/child residence & schedule selectors (`ShowChooseHomeModal`), co-parent adoption selectors (`ShowChooseAdoptionSpouseModal`), and the debug status spell menu (`ShowDebugStatusModal`) to Prisma UI modals.
- Added interactive first-time Player-NPC Relationship Audit modal (`ScanExistingRelationships`) — when plugin-baked or existing Player-NPC romantic `BGSRelationship` records (`Dating`, `Lover`, `Married`) are detected on first load (both new games and existing saves, including unspawned base NPCs), presents a checklist with source `.esp` names and per-row status selectors so players choose which relationships to import while NPC-NPC relationships import automatically in the background.
- Added interactive Matchmaking Suggestions review modal (`matchmakingConfirmResults` setting) — presents proposed scheduled, dice-roll, and global auto-apply matchmaking transitions in a checklist with per-row target status overrides prior to LLM memory generation and status application.
- Expanded SkyrimNet LLM failure retry modals (`ShowLLMRetryModal` and `ShowInGameFailedLLMModal`) to cover paternity secret evaluations, bio-father step-in evaluations (with retry, dice-roll fallback, and skip options), manual/global matchmaking scans, and single-pair memory generation — added plain-English **"What Does This Mean?"** guidance boxes explaining broken/unreadable JSON responses (and which SkyrimNet model slot to upgrade if frequent) vs. HTTP/connection and local server failures.
- Wired up the `confirmDivorceDuringLowAffectionQuest` setting (`low_affection_divorce` confirmation modal) before finalizing Stage 200 of the estranged spouse divorce quest (`TTM_QuestAffectionEstrangedDivorce`), allowing declined divorces to recover at Stage 150.
- Added destructive action confirmation modals in the Prisma UI dashboard before removing relationship records or child records.
- Removed the technical `Candidates` counter card from the Prisma UI Overview stats bar.
- Fixed `RegisterTenantInPlayerHouse` ignoring the `stayAtHome` schedule parameter when relocating a spouse from Papyrus, and guarded synthetic child FormIDs against engine faction/package calls during child removal.

## 2.0.2.alpha - 2026-10-18
- Added ability to completely remove/clean relationship records in the Prisma UI dashboard (available in My Household -> Partners, Overview -> All Pairs, NPC Detail -> Tracked Relationships / Partner Panel, and Matchmaking -> Manual Match) — wipes the pair's relationship record, status history, open-relationship state, affair/cheating records, and associated marriage/courting factions while keeping NPCs registered as Candidates (Rank 0) and leaving vanilla Skyrim engine relationship ranks untouched. Added automatic child custody and lineage cleanup when removing a relationship record — resolves shared children and unborn pregnancies via the Divorce Custody rules and strips auto-inferred co-parent links for vanilla single-parent children.
- Removed the "Bypass Status Rules" toggle from the Prisma UI Manual Match panel.

## 2.0.1 - 2026-10-17
- Fixed new game initialization importing plugin-baked Player-NPC `BGSRelationship` records (e.g., custom followers with pre-set Lover rank 4) — on a fresh new game, the player now starts with a clean relationship slate while NPC-NPC relationships are still scanned normally.
- Fixed floating-point numbers displaying excessive decimal places (e.g., `1.7000000476837158x` for Affection Decay Multiplier) across Prisma UI sliders, number inputs, and settings descriptions.

## 2.0 - 2026-10-16
Major release. See [CHANGELOG_v2.0.md](CHANGELOG_v2.0.md) for the full detailed changelog.
- Added Prisma UI dashboard — in-game web UI replacing MCM as the primary interface for relationship management, matchmaking, adoption, NPC detail views, and all mod settings. MCM is deprecated.
- Added Dating and Lover relationship statuses between Candidate and Engaged, with corresponding Ex-Dating and Ex-Lover statuses for ended relationships.
- Added full NPC-NPC relationship support across all statuses. Polygamy remains player-exclusive; NPC-NPC pairs are tracked on paper and integrated into SkyrimNet biography context.
- Added cheating and affairs system with affair types (Casual, Dating, Lover), affair statuses (Ongoing, Ended breakup/confronted/victim split, Allowed), secrecy tracking, and open relationship flags with auto-propagation.
- Added unlimited adoption system mirroring vanilla Hearthfire: polygamy-aware child-to-spouse assignment, vanilla NPC children adoption on marriage, force greeting, home sandbox, pets and critters, child orders, gift system, and configurable child custody policy on divorce.
- Added relationship status history tracking per pair (initiator, previous status, timestamp), viewable in Prisma UI.
- Added confirmation modals for relationship actions with configurable cooldowns; SkyrimNet adds a "Decline (Explain)" AI narration option.
- Added vanilla relationship scanning on first load — existing marriages and parent-child bonds are automatically imported into MARAS tracking.
- Added matchmaking tools in Prisma UI with LLM-assisted evaluation via SkyrimNet.
- Reworked SkyrimNet integration: migrated from Papyrus to native C++ decorators and event registration. Added relationship context decorators (household, co-spouses, infidelity, ex-partners, polygamy), structured event dispatching, and LLM-based relationship status evaluation with retry/ignore modals.
- Improved home sandbox: reworked package override logic to avoid follower framework conflicts, added quest whitelist, improved merchant spouse schedule handling.
- Fixed PlayerMarriedFaction being re-added by third-party mods when polygamy is enabled; added periodic faction sanitizer.
- Migrated major subsystems (relationship tracking, affection, children, package overrides, SkyrimNet dispatching) from Papyrus to native SKSE C++ for improved performance.
- Migrated SkyrimNet assets to Beta 25+ external plugin bundle format (`tetherball88.maras`) with `manifest.json`, standardized action filenames matching in-file names, and modular prompt directory structure.

## 0.0.4.dev - 2025-12-22
- Added MCM setting to adjust daily affection decay multiplier (0.0 = disabled, 1.0 = default, 2.0 = double decay). Set to 0 to disable decay entirely, or increase to make relationship maintenance more challenging.
- Added follower-aware home sandboxing: spouses assigned to player houses who become followers will temporarily drop their house sandboxing package and join you. When released from following, they return to their assigned house (15-second polling cycle for performance).
- Added merchant services for housed spouses: spouses assigned to player houses now become merchants like in vanilla, with support for specialized merchant types (Apothecary, Blacksmith, Fletcher, Jeweler, Hunter, Innkeeper, Misc, Spells, Tailor). Each merchant type shares the same merchant chest with other spouses of that type.
- Fixed PO3 Papyrus Extender linked reference persistence bug: replaced PO3's SetLinkedRef with native SKSE ExtraLinkedRef management to ensure home sandbox markers persist correctly across game loads.

## 0.0.3.dev - 2025-10-12
- Rebuilt proposal acceptance logic with the new `marriageComplexityVariables.json` tuning file, expanded `TTM_ServiceMarriageDifficulty` scoring, and extra MCM switches so candidates must finish social/skill tagging before engagements proceed.
- Broadened SkyrimNet integration by renaming proposal decorators, tightening action eligibility checks, surfacing co-spouse/ex-partner context, and emitting spouse promotion/demotion events for AI awareness.
- Introduced spouse hierarchy tracking that syncs faction ranks, exposes rank menus in the MCM, and applies demotion cooldown spells plus SkyrimNet alerts when positions shift.
- Added a documentation pass across README and new guides (`docs/JSON-CONFIG.md`, `docs/MCM.md`, `docs/SKYRIMNET.md`, `docs/USER-GUIDE.md`) to explain configuration knobs and AI workflows.
- Consolidated cooldown handling into `TTM_CooldownSpell` and refreshed data (initialData.json, prompts, quests) to support the new hierarchy and marriage flow hooks.

## 0.0.2.dev - 2025-10-09
- Added JSON-driven spouse type overrides and maintenance routines so social class/skill assignments can be patched (includes Volkihar family defaults and clothing-based wealth detection).
- Expanded the spouse MCM page with status-aware displays, configurable social/skill classes, home sharing toggles, and marriage chance readouts for candidates.
- Hooked additional mod events for SkyrimNet and OStim to keep sandbox packages in sync after AI-driven scenes and ensure housing packages are restored.
- Authored a comprehensive README covering requirements, features, and optional integrations.
- Recompiled Papyrus artifacts to align with the updated sources and new quest script rename.

## 0.0.1.dev - 2025-10-07
- Initial development release providing the core marry-anyone quest flow, JSON-backed data services, MCM configuration menus, and baseline SkyrimNet integration scaffolding.
