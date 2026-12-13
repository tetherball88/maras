---
name: maras-add-setting
description: >-
  End-to-end cross-layer synchronization checklist for adding, renaming, or removing a configuration setting in M.A.R.A.S. Activate whenever modifying SettingsCoordinator, SettingsData, or UI / Papyrus settings endpoints.
---

# Cross-Layer Settings Synchronization Checklist

Whenever adding, removing, or renaming a configuration setting, update **all** applicable layers in the same change:

1. **Pure State & Co-Save Codec (`SKSE_Source/modules/state/`):**
   - [WorldTables.h](../../../SKSE_Source/modules/state/include/maras/state/WorldTables.h) (`MARAS::State::SettingsData` field + default value + `operator==`, and register the field in `ForEachPersistedSettingField` if it is co-save persisted).
   - **Settings Presets ([SettingsPresetSchema.h](../../../SKSE_Source/modules/state/include/maras/state/SettingsPresetSchema.h) / [SettingsPresetSchema.cpp](../../../SKSE_Source/modules/state/src/SettingsPresetSchema.cpp))**: Any `bool`/`int32_t`/`float` field added to `ForEachPersistedSettingField` is **automatically** exported and imported by Named Settings Presets. Only edit `SettingsPresetSchema` if you add (a) a numeric clamping bound in `ClampPortableSettings`, (b) a new `enum` type (`IsValidPortableEnumValue` enforces this via `static_assert`), (c) a save-internal/debug field that must be excluded (`IsExcludedFromSettingsPreset`), or (d) a new ESP `TESGlobal`-backed setting (`PortableGlobalSettings` + `SettingsPresetService.cpp`).
   - [CoSaveStream.h](../../../SKSE_Source/modules/state/include/maras/state/CoSaveStream.h) & [CoSaveCodec.cpp](../../../SKSE_Source/modules/state/src/CoSaveCodec.cpp): **MANDATORY whenever adding, removing, or changing any field in `ForEachPersistedSettingField`** — bump `CoSaveConstants::kSettingsSubVersion` and gate the new/removed field on `subVersion` inside `LoadChunkCNFG`. Because real saves append a trailing `'VER1'` metadata trailer (`kExtSaveMetadataVER1`) right after the settings fields, appending an un-versioned optional field will misread `'VER1'` bytes and fail `'CNFG'` decode on existing saves!
   - [test_cosave_migrations.cpp](../../../SKSE_Source/tests/test_cosave_migrations.cpp): update the frozen `'CNFG'` byte-size guardrail, assert non-default value round-trips losslessly through `'CNFG'` **with `savedModVersion` (`'VER1'` present)**, assert the previous `subVersion` **with `'VER1'`** migrates cleanly, and assert `Revert()` resets cleanly.

2. **Application Settings Coordinator & Engine Globals (`SKSE_Source/modules/app/` & `engine/`):**
   - [SettingsCoordinator.h](../../../SKSE_Source/modules/app/include/maras/app/SettingsCoordinator.h) & [SettingsCoordinator.cpp](../../../SKSE_Source/modules/app/src/SettingsCoordinator.cpp): expose read/write accessors backed by `MARAS::State::WorldStore` (`Snapshot()` for lock-free reads; `Modify(...)` for writes + engine reconciler calls).
   - Update `SettingsCoordinator.cpp`: INI `Load` (updates `WorldStore::SetIniBaselineSettings` + live state), `ApplyPostLoadEngineSideEffects`, `DumpJson` (if non-persisted or custom formatted), and key-lookup maps (`GetBoolSettingMap` / `GetIntSettingMap` / `GetFloatSettingMap` using `State::SettingsData::*` member pointers).
   - If mirrored to an `ESP` Global or `EngineSyncPlan`, also update [EngineSyncPlan.h](../../../SKSE_Source/modules/state/include/maras/state/EngineSyncPlan.h) / [EngineSyncPlan.cpp](../../../SKSE_Source/modules/state/src/EngineSyncPlan.cpp) and [GlobalVarReconciler.cpp](../../../SKSE_Source/modules/engine/src/GlobalVarReconciler.cpp).

3. **UI C++ Bridge ([UIDataBridge.cpp](../../../SKSE_Source/modules/bridge_ui/src/UIDataBridge.cpp)):**
   - Include in outgoing payloads (`SendOverviewData` and/or `SendMatchmakingSettings`).
   - Handle incoming updates (`ProcessUpdateSetting` and/or `ProcessUpdateMatchmakingSettings`, ensuring `SettingsCoordinator` updates `WorldStore` cleanly and checking `.is_boolean()` / `.is_number()` / `.is_string()` before extracting from `nlohmann::json`).

4. **UI Dashboard React Frontend & Localization (`ui-src/` & `SKSE/Plugins/MARAS/localization/en/`):**
   - Update TypeScript interfaces (`ui-src/src/types.ts`), Zustand store defaults/handlers (`ui-src/src/store/useMarasStore.ts`), browser mock defaults (`ui-src/src/store/uiBridge.ts`), settings tab UI controls (`useTranslation()`), and English localization entries in `SKSE/Plugins/MARAS/localization/en/ui_settings.json`.
   - Note: Legacy MCM (`TTM_MCM_*.psc`) is **retired**—never add new settings to MCM.

5. **Papyrus Native API (if exposed to `.psc` scripts):**
   - [PapyrusInterface.h](../../../SKSE_Source/modules/bridge_papyrus/include/maras/bridge_papyrus/PapyrusInterface.h), [PapyrusSettings.cpp](../../../SKSE_Source/modules/bridge_papyrus/src/PapyrusSettings.cpp), [PapyrusInterface.cpp](../../../SKSE_Source/modules/bridge_papyrus/src/PapyrusInterface.cpp) (`RegisterPapyrusFunctions`), and [MARAS.psc](../../../Scripts/Source/MARAS.psc) (exact signature parity).

6. **Verification:**
   - Run `.agents/skills/maras-build-and-test/scripts/build-and-test.ps1 -Target all` and `npm run build` in `ui-src/` (if UI changed).
