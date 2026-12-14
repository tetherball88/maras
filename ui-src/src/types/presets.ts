export interface SettingsPresetSummary {
  id: string
  name: string
  description: string
  marasVersion: string
  savedAt: string
  fileName: string
  settingCount: number
  isDefaultForNewGames: boolean
  isApplied?: boolean
  alteredCount?: number
  valid: boolean
  error?: string
}

export interface SettingsPresetsPayload {
  presets: SettingsPresetSummary[]
  defaultPresetId: string
  appliedPresetId?: string
  presetsDir: string
}

export type SettingsPresetOperation =
  | 'export'
  | 'apply'
  | 'import'
  | 'delete'
  | 'setDefault'
  | 'copy'
  | 'reset'

export interface SettingsPresetResult {
  success: boolean
  operation: SettingsPresetOperation | string
  presetId: string
  presetName: string
  filePath: string
  appliedCount: number
  ignoredKeys: number
  alreadyExists: boolean
  error: string
}

export interface SettingsClipboardPreview {
  valid: boolean
  name: string
  description: string
  marasVersion: string
  savedAt: string
  settingCount: number
  ignoredKeys: number
  rawJson: string
  error: string
}
