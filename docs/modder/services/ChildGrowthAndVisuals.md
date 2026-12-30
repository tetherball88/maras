# `ChildGrowthAndVisuals`, `TrainingCatalog` & RaceMenu Genetics — Architecture & Behavioral Guide

**Layers**: Domain Lineage (`SKSE_Source/modules/domain_lineage`) & Engine (`SKSE_Source/modules/engine`)  
**Sources**:
- [ChildGrowthRules.h](../../../SKSE_Source/modules/domain_lineage/include/maras/domain/lineage/ChildGrowthRules.h) / [ChildGrowthRules.cpp](../../../SKSE_Source/modules/domain_lineage/src/ChildGrowthRules.cpp)
- [ChildRpgSpecBuilder.h](../../../SKSE_Source/modules/engine/include/maras/engine/ChildRpgSpecBuilder.h) / [ChildRpgSpecBuilder.cpp](../../../SKSE_Source/modules/engine/src/ChildRpgSpecBuilder.cpp)
- [MorwhaIntegrationService.h](../../../SKSE_Source/modules/engine/include/maras/engine/MorwhaIntegrationService.h) / [MorwhaIntegrationService.cpp](../../../SKSE_Source/modules/engine/src/MorwhaIntegrationService.cpp)
- [ChildVisualReconciler.h](../../../SKSE_Source/modules/engine/include/maras/engine/ChildVisualReconciler.h) / [ChildVisualReconciler.cpp](../../../SKSE_Source/modules/engine/src/ChildVisualReconciler.cpp)
- [TrainingCatalog.h](../../../SKSE_Source/modules/domain_lineage/include/maras/domain/lineage/TrainingCatalog.h)
- [TrainingCatalogLoader.h](../../../SKSE_Source/modules/engine/include/maras/engine/TrainingCatalogLoader.h) / [TrainingCatalogLoader.cpp](../../../SKSE_Source/modules/engine/src/TrainingCatalogLoader.cpp)
- [childTraining.yaml](../../../SKSE/Plugins/MARAS/childTraining.yaml)
- [Architecture Overview](../ARCHITECTURE.md)

---

## 1. Purpose & Responsibility

This subsystem turns biological parentage, custodial upbringing, and adolescent training into visible genetics, RPG stats, combat perks, and Daedric blessings as children grow from **Stage 2 (`Child`)** through **Stage 3 (`Training`)** into **Stage 4 (`Adult`)**. Pure skill/blessing math sits in `ChildGrowthRules` + `TrainingCatalog`, YAML/override parsing lives in `TrainingCatalogLoader`, and Skyrim engine / RaceMenu application lives in `ChildVisualReconciler`.

---

## 2. Training Catalog & Daedric Blessings (`TrainingCatalogLoader`)

At `kDataLoaded` and save load / new game, `TrainingCatalogLoader` loads `SKSE/Plugins/MARAS/childTraining.yaml` and alphabetically sorted `.yaml` drop-in overrides from `SKSE/Plugins/MARAS/childTraining/`:

- **22 Training Paths (`trainingLocations:`)**: Each path defines an `id`, display `name`, `location`, dashboard `image`, UI `description`, concise `skyrimnetContext` (used in `ttm_child_sent_to_training` events and Stage 4 adult biography generation), optional `sandboxMarkers:` (persistent Skyrim guild-hall/sanctuary marker FormKeys across 11 in-world academies used to physically relocate and sandbox Stage 3 trainees when an adult spawner is installed), `costMultiplier` (spanning `1.00x` up to `3.25x` across all 22 locations—e.g., Stormcloak `1.00x` through Shadowblade `3.25x`), `skillType`, Health/Magicka/Stamina weights (`hmsWeights`), AI `morality` (`-1` inherits from custodial guardians) / `minConfidence`, `affiliation` rules, `npcClass`, `combatStyle`, `outfit`, weighted `skills` (`1..5`), `spells`, and `perks`.
- **12 Daedric Blessings (`daedricBlessings:`)**: Defines passive champion lineage blessings (`meridia`, `azura`, `boethiah`, `nocturnal`, `molag_bal`, `mehrunes_dagon`, `sanguine`, `hermaeus_mora`, `hircine`, `malacath`, `mephala`, `peryite`) gated by completed Daedric quest keys.
- **Parent Affiliation Tuition Discounts**: Evaluates custodial parents/guardians via `EngineParentAffiliationPort`—matching `memberFactions`/`memberQuests`/`memberWerewolf` grants a `10%` tuition discount, while matching `leaderFactions`/`leaderFactionRank`/`leaderQuests`/`leaderNpcs` grants a `25%` discount.

---

## 3. Pure RPG Skill & Lineage Math (`ChildGrowthRules`)

Two immutable skill bonus snapshots (`'CHD2'` in `'NPCR'`) lock heritage before runtime mutations can alter parents:
- **Biological Parent Snapshot (`EvaluateChildBioLineageAtBirth`)**: Captured once at birth (`bioLineageEvaluated = true`). Each biological parent contributes `round(2 + 6 * clamp((level - 1) / 49, 0, 1))` (`2..8` pts) across their top `4` signature skills (`ResolveSignatureSkillsFromArray` / `GetSignatureSkillsForSkillType`), capped at `32` per skill.
- **Guardian Mentorship Snapshot (`EvaluateChildGuardianLineageAtGraduation`)**: Captured once at graduation (`guardianLineageEvaluated = true`). Each living guardian contributes `round(2 + 5 * clamp((level - 1) / 49, 0, 1))` (`2..7` pts) across their signature skills, capped at `30` per skill.
- **Deterministic Daedric Blessing**: If the Player is a biological parent or custodial guardian and any configured Daedric quests are completed, selects one blessing deterministically using a seed hashed from `(childId, bioMother, bioFather, name)`.
- **Synthetic & Parked Child Race Fallback (`PlanChildRaceFallback`)**: When a child record has no live direct actor race (e.g., synthetic `Unborn`/`Infant` records or `Training`/`Adult` records parked and re-keyed for graduation), race resolution prioritizes `trainingSourceChildId` → `trainingSourceBaseNpcId` → `savedRaceIndex` (`Skyrim.esm` vanilla race mapping `0..9`) → `bioMother` → `bioFather` (masked to `presumedFather` whenever an undiscovered paternity secret is active) → non-adoptive `guardians`, excluding adoptive guardians whenever `isAdopted` is true.

---

## 4. `ChildRpgSpecBuilder`, `MorwhaIntegrationService` & `ChildVisualReconciler`

- **Shared Pure 3-Pillar RPG Math (`ChildGrowthRules` & `ChildRpgSpecBuilder`)**: Both the primary M.O.R.W.H.A spawn path and the legacy FMR/BF fallback path compute identical level-scaled skills, HMS pools, guardian-blended AI (`aggression`, `confidence`, `assistance`, `morality`), starting gold (`ComputeAdultChildStartingGold`), and condition-evaluated `BGSPerk` chains (`CollectQualifiedAdultPerks`) from `ComputeAdultChildRpgBuild`.
- **M.O.R.W.H.A Native Archetype & Level Sync (`MorwhaIntegrationService`)**: When `MORWHA.dll` Public C ABI v1 is ready, Stage 4 adults receive their real plugin `TESClass`, `TESCombatStyle`, `BGSOutfit` (with `sleepOutfit` cleared), AI (`isProtected = true`, `isEssential = false`), level, HMS, skills, qualified perks, spells (class + Daedric + Beastblood), and base follower/werewolf factions directly at spawn time. For MORWHA-managed children (`isMorwhaManaged`), `ChildVisualReconciler` skips `TESNPC` heap-cloning, outfit stripping, headpart swaps, hair color, and `SetScale`; Stage 4 finalization only creates `ActorProfileRecord`, grants YAML weapons/ammo + starting gold, and pushes exact resolved-race skill boosts and level-up scaling in-place via `MORWHA_UpdateMortal` (`SyncMorwhaAdultStatsAndPerks`).
- **Legacy Visual Genetics (`'CHD1'`) & RaceMenu (FMR / BF Fallback)**: For non-MORWHA children, `ChildVisualReconciler` inherits hair color, eyes/hair/facial-hair headparts, height scale, and deep-clones per-actor adult `RE::TESNPC` bases (filtering null `TESFaction*` entries and clearing template aliasing) on `ApplyChildVisualsOn3DLoad` / `ReassertAllChildVisualsOnLoad`, freeing retired clones in `FlushRetiredForms()` and resetting in `Revert()`.
- **Player-Level Reactive Scaling**: Whenever [`PollingService::CheckPlayerLevelChanged`](PollingService.md) detects a Player level-up, `OnPollingRefreshChildVisuals` recalculates Stage 4 adult children's stats, HMS pools, skill weights (`+5..+25` at Player Lv 10 scaling up to `+16..+80` at Lv 50+), and dynamically unlocks qualified `BGSPerk` ranks (`nextPerk`)—via `MORWHA_UpdateMortal` for MORWHA adults and via cloned `TESNPC` + `ApplyPerksFromBase()` for FMR/BF adults.
