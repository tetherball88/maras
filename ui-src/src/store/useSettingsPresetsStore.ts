import { create } from 'zustand'
import {
  SettingsClipboardPreview,
  SettingsPresetResult,
  SettingsPresetsPayload,
  SettingsPresetSummary,
} from '../types/presets'
import { sendMarasAction } from './uiBridge'
import { useMarasStore } from './useMarasStore'
import { isInGame } from '../lib/utils'

const MOCK_STORAGE_KEY = 'maras_dev_settings_presets_v1'
const MOCK_DEFAULT_KEY = 'maras_dev_default_preset_v1'

interface MockPresetEntry {
  summary: SettingsPresetSummary
  rawJson: string
}

function sanitizeMockSlug(name: string): string {
  return name
    .trim()
    .toLowerCase()
    .replace(/[^a-z0-9_-]+/g, '_')
    .replace(/^[_-]+|[_-]+$/g, '')
    .slice(0, 64)
}

function loadMockPresets(): MockPresetEntry[] {
  if (typeof window === 'undefined') return []
  try {
    const raw = window.localStorage.getItem(MOCK_STORAGE_KEY)
    if (!raw) return []
    const parsed = JSON.parse(raw)
    return Array.isArray(parsed) ? parsed : []
  } catch {
    return []
  }
}

function saveMockPresets(entries: MockPresetEntry[]) {
  if (typeof window === 'undefined') return
  try {
    window.localStorage.setItem(MOCK_STORAGE_KEY, JSON.stringify(entries))
  } catch {
    // Ignore storage quota errors in dev mode
  }
}

function loadMockDefaultId(): string {
  if (typeof window === 'undefined') return ''
  try {
    return window.localStorage.getItem(MOCK_DEFAULT_KEY) || ''
  } catch {
    return ''
  }
}

function saveMockDefaultId(id: string) {
  if (typeof window === 'undefined') return
  try {
    if (id) {
      window.localStorage.setItem(MOCK_DEFAULT_KEY, id)
    } else {
      window.localStorage.removeItem(MOCK_DEFAULT_KEY)
    }
  } catch {
    // Ignore storage errors in dev mode
  }
}

function buildMockPresetJson(name: string, description: string): { rawJson: string; count: number } {
  const { settings, matchmakingSettings } = useMarasStore.getState()
  const merged = {
    ...settings,
    ...matchmakingSettings,
  }
  const doc = {
    format: 'maras-settings-preset',
    schemaVersion: 1,
    name: name.trim(),
    description: description.trim(),
    marasVersion: '2.11.0',
    savedAt: new Date().toISOString().replace(/\.\d{3}Z$/, 'Z'),
    settings: merged,
  }
  return { rawJson: JSON.stringify(doc, null, 2), count: Object.keys(merged).length }
}

function parseMockPresetJson(rawJson: string): SettingsClipboardPreview {
  try {
    const doc = JSON.parse(rawJson)
    if (!doc || typeof doc !== 'object' || !doc.settings || typeof doc.settings !== 'object') {
      return {
        valid: false,
        name: '',
        description: '',
        marasVersion: '',
        savedAt: '',
        settingCount: 0,
        ignoredKeys: 0,
        rawJson,
        error: "Missing or invalid 'settings' object",
      }
    }
    const keys = Object.keys(doc.settings)
    return {
      valid: keys.length > 0,
      name: typeof doc.name === 'string' ? doc.name : '',
      description: typeof doc.description === 'string' ? doc.description : '',
      marasVersion: typeof doc.marasVersion === 'string' ? doc.marasVersion : '',
      savedAt: typeof doc.savedAt === 'string' ? doc.savedAt : '',
      settingCount: keys.length,
      ignoredKeys: 0,
      rawJson,
      error: keys.length > 0 ? '' : 'Preset contains no recognized M.A.R.A.S settings',
    }
  } catch (e: any) {
    return {
      valid: false,
      name: '',
      description: '',
      marasVersion: '',
      savedAt: '',
      settingCount: 0,
      ignoredKeys: 0,
      rawJson,
      error: `Invalid JSON syntax: ${e?.message || 'parse error'}`,
    }
  }
}

interface SettingsPresetsState {
  presets: SettingsPresetSummary[]
  defaultPresetId: string
  appliedPresetId: string
  presetsDir: string
  isLoading: boolean
  isBusy: boolean
  lastResult: SettingsPresetResult | null
  clipboardPreview: SettingsClipboardPreview | null
  clipboardPreviewSeq: number

  applyPresetsPayload: (payload: SettingsPresetsPayload) => void
  applyPresetResult: (result: SettingsPresetResult) => void
  applyClipboardPreview: (preview: SettingsClipboardPreview) => void
  clearLastResult: () => void
  clearClipboardPreview: () => void
  resetSessionState: () => void

  fetchPresets: () => void
  exportPreset: (name: string, description: string, overwrite?: boolean) => void
  applyPreset: (presetId: string) => void
  deletePreset: (presetId: string) => void
  setDefaultPreset: (presetId: string) => void
  copyPresetToClipboard: (presetId?: string) => void
  readClipboardPreview: () => void
  importPresetJson: (params: {
    rawJson: string
    saveAsName: string
    description: string
    saveToLibrary: boolean
    applyNow: boolean
    overwrite?: boolean
  }) => void
  resetToModDefaults: () => void
}

export const useSettingsPresetsStore = create<SettingsPresetsState>((set, get) => ({
  presets: [],
  defaultPresetId: '',
  appliedPresetId: '',
  presetsDir: 'Data/SKSE/Plugins/MARAS/presets',
  isLoading: false,
  isBusy: false,
  lastResult: null,
  clipboardPreview: null,
  clipboardPreviewSeq: 0,

  applyPresetsPayload: (payload) =>
    set({
      presets: Array.isArray(payload.presets) ? payload.presets : [],
      defaultPresetId: payload.defaultPresetId || '',
      appliedPresetId: payload.appliedPresetId || '',
      presetsDir: payload.presetsDir || 'Data/SKSE/Plugins/MARAS/presets',
      isLoading: false,
    }),

  applyPresetResult: (result) =>
    set({
      lastResult: result,
      isBusy: false,
    }),

  applyClipboardPreview: (preview) =>
    set((state) => ({
      clipboardPreview: preview,
      clipboardPreviewSeq: state.clipboardPreviewSeq + 1,
      isBusy: false,
    })),

  clearLastResult: () => set({ lastResult: null }),

  clearClipboardPreview: () => set({ clipboardPreview: null }),

  resetSessionState: () =>
    set({
      isLoading: false,
      isBusy: false,
      lastResult: null,
      clipboardPreview: null,
    }),

  fetchPresets: () => {
    set({ isLoading: true })
    if (isInGame()) {
      sendMarasAction('listSettingsPresets')
      return
    }
    const defaultId = loadMockDefaultId()
    const entries = loadMockPresets().map((e) => ({
      ...e.summary,
      isDefaultForNewGames: Boolean(defaultId && e.summary.id === defaultId),
    }))
    entries.sort((a, b) => {
      const aDefault = a.id === 'default'
      const bDefault = b.id === 'default'
      if (aDefault !== bDefault) {
        return aDefault ? -1 : 1
      }
      if (a.isDefaultForNewGames !== b.isDefaultForNewGames) {
        return a.isDefaultForNewGames ? -1 : 1
      }
      return a.name.toLowerCase().localeCompare(b.name.toLowerCase())
    })
    get().applyPresetsPayload({
      presets: entries,
      defaultPresetId: defaultId,
      presetsDir: 'Data/SKSE/Plugins/MARAS/presets',
    })
  },

  exportPreset: (name, description, overwrite = false) => {
    set({ isBusy: true })
    if (isInGame()) {
      sendMarasAction('exportSettingsPreset', { name, description, overwrite })
      return
    }
    const id = sanitizeMockSlug(name)
    if (!id) {
      get().applyPresetResult({
        success: false,
        operation: 'export',
        presetId: '',
        presetName: name,
        filePath: '',
        appliedCount: 0,
        ignoredKeys: 0,
        alreadyExists: false,
        error: 'Preset name must contain at least one letter or number',
      })
      return
    }
    const existing = loadMockPresets()
    const idx = existing.findIndex((e) => e.summary.id === id)
    if (idx >= 0 && !overwrite) {
      get().applyPresetResult({
        success: false,
        operation: 'export',
        presetId: id,
        presetName: name.trim(),
        filePath: '',
        appliedCount: 0,
        ignoredKeys: 0,
        alreadyExists: true,
        error: 'A preset with this name already exists',
      })
      return
    }
    const { rawJson, count } = buildMockPresetJson(name, description)
    const entry: MockPresetEntry = {
      rawJson,
      summary: {
        id,
        name: name.trim(),
        description: description.trim(),
        marasVersion: '2.11.0',
        savedAt: new Date().toISOString().replace(/\.\d{3}Z$/, 'Z'),
        fileName: `${id}.json`,
        settingCount: count,
        isDefaultForNewGames: loadMockDefaultId() === id,
        valid: true,
      },
    }
    if (idx >= 0) existing[idx] = entry
    else existing.push(entry)
    saveMockPresets(existing)
    get().applyPresetResult({
      success: true,
      operation: 'export',
      presetId: id,
      presetName: entry.summary.name,
      filePath: `Data/SKSE/Plugins/MARAS/presets/${id}.json`,
      appliedCount: count,
      ignoredKeys: 0,
      alreadyExists: false,
      error: '',
    })
    get().fetchPresets()
  },

  applyPreset: (presetId) => {
    set({ isBusy: true })
    if (isInGame()) {
      sendMarasAction('applySettingsPreset', { presetId })
      return
    }
    const entry = loadMockPresets().find((e) => e.summary.id === presetId)
    if (!entry) {
      get().applyPresetResult({
        success: false,
        operation: 'apply',
        presetId,
        presetName: presetId,
        filePath: '',
        appliedCount: 0,
        ignoredKeys: 0,
        alreadyExists: false,
        error: 'Preset file not found',
      })
      return
    }
    get().applyPresetResult({
      success: true,
      operation: 'apply',
      presetId,
      presetName: entry.summary.name,
      filePath: `Data/SKSE/Plugins/MARAS/presets/${presetId}.json`,
      appliedCount: entry.summary.settingCount,
      ignoredKeys: 0,
      alreadyExists: false,
      error: '',
    })
  },

  deletePreset: (presetId) => {
    set({ isBusy: true })
    if (isInGame()) {
      sendMarasAction('deleteSettingsPreset', { presetId })
      return
    }
    const next = loadMockPresets().filter((e) => e.summary.id !== presetId)
    saveMockPresets(next)
    if (loadMockDefaultId() === presetId) {
      saveMockDefaultId('')
    }
    get().applyPresetResult({
      success: true,
      operation: 'delete',
      presetId,
      presetName: presetId,
      filePath: `Data/SKSE/Plugins/MARAS/presets/${presetId}.json`,
      appliedCount: 0,
      ignoredKeys: 0,
      alreadyExists: false,
      error: '',
    })
    get().fetchPresets()
  },

  setDefaultPreset: (presetId) => {
    set({ isBusy: true })
    if (isInGame()) {
      sendMarasAction('setDefaultSettingsPreset', { presetId })
      return
    }
    saveMockDefaultId(presetId)
    get().applyPresetResult({
      success: true,
      operation: 'setDefault',
      presetId,
      presetName: presetId,
      filePath: '',
      appliedCount: 0,
      ignoredKeys: 0,
      alreadyExists: false,
      error: '',
    })
    get().fetchPresets()
  },

  copyPresetToClipboard: (presetId = '') => {
    set({ isBusy: true })
    if (isInGame()) {
      sendMarasAction('copySettingsPreset', { presetId })
      return
    }
    const entry = presetId ? loadMockPresets().find((e) => e.summary.id === presetId) : null
    const text = entry ? entry.rawJson : buildMockPresetJson('Current Settings', '').rawJson
    const label = entry ? entry.summary.name : 'Current Settings'
    if (typeof navigator !== 'undefined' && navigator.clipboard?.writeText) {
      void navigator.clipboard.writeText(text)
    }
    get().applyPresetResult({
      success: true,
      operation: 'copy',
      presetId,
      presetName: label,
      filePath: '',
      appliedCount: entry?.summary.settingCount ?? 0,
      ignoredKeys: 0,
      alreadyExists: false,
      error: '',
    })
  },

  readClipboardPreview: () => {
    set({ isBusy: true })
    if (isInGame()) {
      sendMarasAction('readSettingsClipboard')
      return
    }
    if (typeof navigator !== 'undefined' && navigator.clipboard?.readText) {
      void navigator.clipboard
        .readText()
        .then((text) => {
          get().applyClipboardPreview(parseMockPresetJson(text))
        })
        .catch(() => {
          get().applyClipboardPreview({
            valid: false,
            name: '',
            description: '',
            marasVersion: '',
            savedAt: '',
            settingCount: 0,
            ignoredKeys: 0,
            rawJson: '',
            error: 'Browser clipboard read blocked; paste JSON directly below.',
          })
        })
    } else {
      get().applyClipboardPreview({
        valid: false,
        name: '',
        description: '',
        marasVersion: '',
        savedAt: '',
        settingCount: 0,
        ignoredKeys: 0,
        rawJson: '',
        error: 'Clipboard unavailable; paste JSON directly below.',
      })
    }
  },

  importPresetJson: ({ rawJson, saveAsName, description, saveToLibrary, applyNow, overwrite = false }) => {
    set({ isBusy: true })
    if (isInGame()) {
      sendMarasAction('importSettingsJson', {
        rawJson,
        saveAsName,
        description,
        saveToLibrary,
        applyNow,
        overwrite,
      })
      return
    }
    const parsed = parseMockPresetJson(rawJson)
    if (!parsed.valid) {
      get().applyPresetResult({
        success: false,
        operation: 'import',
        presetId: '',
        presetName: saveAsName,
        filePath: '',
        appliedCount: 0,
        ignoredKeys: 0,
        alreadyExists: false,
        error: parsed.error,
      })
      return
    }
    const finalName = (saveAsName || parsed.name || 'Imported Preset').trim()
    const id = sanitizeMockSlug(finalName)
    if (saveToLibrary) {
      const existing = loadMockPresets()
      const idx = existing.findIndex((e) => e.summary.id === id)
      if (idx >= 0 && !overwrite) {
        get().applyPresetResult({
          success: false,
          operation: 'import',
          presetId: id,
          presetName: finalName,
          filePath: '',
          appliedCount: 0,
          ignoredKeys: 0,
          alreadyExists: true,
          error: 'A preset with this name already exists',
        })
        return
      }
      const entry: MockPresetEntry = {
        rawJson,
        summary: {
          id,
          name: finalName,
          description: (description || parsed.description || '').trim(),
          marasVersion: parsed.marasVersion || '2.11.0',
          savedAt: new Date().toISOString().replace(/\.\d{3}Z$/, 'Z'),
          fileName: `${id}.json`,
          settingCount: parsed.settingCount,
          isDefaultForNewGames: loadMockDefaultId() === id,
          valid: true,
        },
      }
      if (idx >= 0) existing[idx] = entry
      else existing.push(entry)
      saveMockPresets(existing)
    }
    get().applyPresetResult({
      success: true,
      operation: 'import',
      presetId: id,
      presetName: finalName,
      filePath: saveToLibrary ? `Data/SKSE/Plugins/MARAS/presets/${id}.json` : '',
      appliedCount: parsed.settingCount,
      ignoredKeys: parsed.ignoredKeys,
      alreadyExists: false,
      error: '',
    })
    if (saveToLibrary) {
      get().fetchPresets()
    }
  },

  resetToModDefaults: () => {
    set({ isBusy: true })
    if (isInGame()) {
      sendMarasAction('resetSettingsToDefaults')
      return
    }
    get().applyPresetResult({
      success: true,
      operation: 'reset',
      presetId: '',
      presetName: 'Mod Defaults',
      filePath: '',
      appliedCount: 0,
      ignoredKeys: 0,
      alreadyExists: false,
      error: '',
    })
  },
}))
