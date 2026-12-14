import React, { useEffect, useMemo, useState } from 'react'
import { useTranslation } from '@/i18n'
import { useSettingsPresetsStore } from '@/store/useSettingsPresetsStore'
import { useModalStore } from '@/store/useModalStore'
import { SettingsPresetSummary, SettingsPresetResult } from '@/types/presets'
import { SettingsSectionCard, SearchableSettingBlock } from './SettingsSectionCard'
import { SettingRow } from './SettingRow'
import { AppTooltip } from '../shared/AppTooltip'
import { Button } from '../ui/button'
import { Checkbox } from '../ui/checkbox'
import {
  Bookmark,
  CheckCircle2,
  AlertCircle,
  ClipboardCopy,
  ClipboardPaste,
  Download,
  FolderOpen,
  Pencil,
  RefreshCw,
  RotateCcw,
  Save,
  Star,
  Trash2,
  Upload,
  X,
} from 'lucide-react'

function formatPresetDate(iso: string): string {
  if (!iso) return ''
  try {
    const dt = new Date(iso)
    if (Number.isNaN(dt.getTime())) return iso
    return dt.toLocaleString(undefined, {
      year: 'numeric',
      month: 'short',
      day: 'numeric',
      hour: '2-digit',
      minute: '2-digit',
    })
  } catch {
    return iso
  }
}

interface ParsedClientPreview {
  valid: boolean
  name: string
  description: string
  marasVersion: string
  settingCount: number
  error: string
}

function parseClientJsonPreview(raw: string): ParsedClientPreview | null {
  const trimmed = raw.trim()
  if (!trimmed) return null
  try {
    const doc = JSON.parse(trimmed)
    if (!doc || typeof doc !== 'object' || Array.isArray(doc)) {
      return {
        valid: false,
        name: '',
        description: '',
        marasVersion: '',
        settingCount: 0,
        error: 'Preset root must be a JSON object',
      }
    }
    if (doc.format !== undefined && doc.format !== 'maras-settings-preset') {
      return {
        valid: false,
        name: '',
        description: '',
        marasVersion: '',
        settingCount: 0,
        error: 'Unrecognized preset format identifier',
      }
    }
    if (!doc.settings || typeof doc.settings !== 'object' || Array.isArray(doc.settings)) {
      return {
        valid: false,
        name: '',
        description: '',
        marasVersion: '',
        settingCount: 0,
        error: "Missing or invalid 'settings' object",
      }
    }
    const count = Object.keys(doc.settings).length
    if (count === 0) {
      return {
        valid: false,
        name: '',
        description: '',
        marasVersion: '',
        settingCount: 0,
        error: 'Preset contains no settings',
      }
    }
    return {
      valid: true,
      name: typeof doc.name === 'string' ? doc.name.trim() : '',
      description: typeof doc.description === 'string' ? doc.description.trim() : '',
      marasVersion: typeof doc.marasVersion === 'string' ? doc.marasVersion.trim() : '',
      settingCount: count,
      error: '',
    }
  } catch (err: any) {
    return {
      valid: false,
      name: '',
      description: '',
      marasVersion: '',
      settingCount: 0,
      error: err?.message || 'Invalid JSON syntax',
    }
  }
}

export const SettingsPresetsSection: React.FC = () => {
  const { t } = useTranslation()

  const presets = useSettingsPresetsStore((s) => s.presets)
  const presetsDir = useSettingsPresetsStore((s) => s.presetsDir)
  const isLoading = useSettingsPresetsStore((s) => s.isLoading)
  const isBusy = useSettingsPresetsStore((s) => s.isBusy)
  const lastResult = useSettingsPresetsStore((s) => s.lastResult)
  const clipboardPreview = useSettingsPresetsStore((s) => s.clipboardPreview)
  const clipboardPreviewSeq = useSettingsPresetsStore((s) => s.clipboardPreviewSeq)

  const fetchPresets = useSettingsPresetsStore((s) => s.fetchPresets)
  const exportPreset = useSettingsPresetsStore((s) => s.exportPreset)
  const applyPreset = useSettingsPresetsStore((s) => s.applyPreset)
  const deletePreset = useSettingsPresetsStore((s) => s.deletePreset)
  const setDefaultPreset = useSettingsPresetsStore((s) => s.setDefaultPreset)
  const copyPresetToClipboard = useSettingsPresetsStore((s) => s.copyPresetToClipboard)
  const readClipboardPreview = useSettingsPresetsStore((s) => s.readClipboardPreview)
  const importPresetJson = useSettingsPresetsStore((s) => s.importPresetJson)
  const resetToModDefaults = useSettingsPresetsStore((s) => s.resetToModDefaults)
  const clearLastResult = useSettingsPresetsStore((s) => s.clearLastResult)
  const clearClipboardPreview = useSettingsPresetsStore((s) => s.clearClipboardPreview)

  const [exportName, setExportName] = useState('')
  const [exportDesc, setExportDesc] = useState('')

  const [showImportPanel, setShowImportPanel] = useState(false)
  const [importJsonText, setImportJsonText] = useState('')
  const [importSaveName, setImportSaveName] = useState('')
  const [importDesc, setImportDesc] = useState('')
  const [importSaveToLibrary, setImportSaveToLibrary] = useState(true)
  const [importApplyNow, setImportApplyNow] = useState(true)

  useEffect(() => {
    fetchPresets()
  }, [fetchPresets])

  // Sync pulled Windows clipboard text into the import panel when received
  useEffect(() => {
    if (clipboardPreviewSeq === 0 || !clipboardPreview) return
    setShowImportPanel(true)
    if (clipboardPreview.rawJson) {
      setImportJsonText(clipboardPreview.rawJson)
    }
    if (clipboardPreview.valid) {
      if (clipboardPreview.name) {
        setImportSaveName(clipboardPreview.name)
      }
      if (clipboardPreview.description) {
        setImportDesc(clipboardPreview.description)
      }
    }
  }, [clipboardPreview, clipboardPreviewSeq])

  // Prompt confirmation when backend reports preset name collision (alreadyExists)
  useEffect(() => {
    if (!lastResult || !lastResult.alreadyExists) return
    const targetName = lastResult.presetName || lastResult.presetId
    const op = lastResult.operation
    const pendingExportName = exportName.trim() || targetName
    const pendingExportDesc = exportDesc.trim()
    const pendingImportPayload = {
      rawJson: importJsonText,
      saveAsName: importSaveName.trim() || targetName,
      description: importDesc.trim(),
      saveToLibrary: importSaveToLibrary,
      applyNow: importApplyNow,
      overwrite: true,
    }

    // Consume collision state immediately so unmounts or save switches cannot re-open a stale modal
    clearLastResult()

    useModalStore.getState().showModal(
      {
        modalId: `preset_overwrite_${Date.now()}`,
        title: t('settings.presets.modalOverwriteTitle'),
        message: t('settings.presets.modalOverwriteMessage', { name: targetName }),
        tone: 'warning',
        buttons: [
          { id: 'confirm', label: t('settings.presets.modalOverwriteConfirm'), variant: 'default' },
          { id: 'cancel', label: t('settings.presets.modalCancel'), variant: 'secondary' },
        ],
      },
      (buttonId) => {
        if (buttonId !== 'confirm') {
          return
        }
        if (op === 'export') {
          exportPreset(pendingExportName, pendingExportDesc, true)
        } else if (op === 'import') {
          importPresetJson(pendingImportPayload)
        }
      },
    )
  }, [
    lastResult,
    t,
    clearLastResult,
    exportPreset,
    exportName,
    exportDesc,
    importPresetJson,
    importJsonText,
    importSaveName,
    importDesc,
    importSaveToLibrary,
    importApplyNow,
  ])

  const liveClientPreview = useMemo(() => parseClientJsonPreview(importJsonText), [importJsonText])

  // Auto-fill save name/description when user pastes valid JSON manually and fields are blank
  const handleImportTextareaChange = (nextRaw: string) => {
    setImportJsonText(nextRaw)
    const parsed = parseClientJsonPreview(nextRaw)
    if (parsed?.valid) {
      if (!importSaveName.trim() && parsed.name) {
        setImportSaveName(parsed.name)
      }
      if (!importDesc.trim() && parsed.description) {
        setImportDesc(parsed.description)
      }
    }
  }

  const handleExportSubmit = (e: React.FormEvent) => {
    e.preventDefault()
    const cleanName = exportName.trim()
    if (!cleanName || isBusy) return
    exportPreset(cleanName, exportDesc.trim(), false)
  }

  const handleConfirmLoad = (preset: SettingsPresetSummary) => {
    useModalStore.getState().showModal(
      {
        modalId: `preset_load_${preset.id}`,
        title: t('settings.presets.modalLoadTitle'),
        message: t('settings.presets.modalLoadMessage', {
          name: preset.name,
          count: preset.settingCount,
        }),
        tone: 'default',
        buttons: [
          { id: 'confirm', label: t('settings.presets.modalLoadConfirm'), variant: 'default' },
          { id: 'cancel', label: t('settings.presets.modalCancel'), variant: 'secondary' },
        ],
      },
      (buttonId) => {
        if (buttonId === 'confirm') {
          applyPreset(preset.id)
        }
      },
    )
  }

  const handleConfirmDelete = (preset: SettingsPresetSummary) => {
    useModalStore.getState().showModal(
      {
        modalId: `preset_delete_${preset.id}`,
        title: t('settings.presets.modalDeleteTitle'),
        message: t('settings.presets.modalDeleteMessage', {
          name: preset.name,
          fileName: preset.fileName,
        }),
        tone: 'danger',
        buttons: [
          { id: 'confirm', label: t('settings.presets.modalDeleteConfirm'), variant: 'danger' },
          { id: 'cancel', label: t('settings.presets.modalCancel'), variant: 'secondary' },
        ],
      },
      (buttonId) => {
        if (buttonId === 'confirm') {
          deletePreset(preset.id)
        }
      },
    )
  }

  const handleConfirmResetDefaults = () => {
    useModalStore.getState().showModal(
      {
        modalId: 'preset_reset_defaults',
        title: t('settings.presets.modalResetTitle'),
        message: t('settings.presets.modalResetMessage'),
        tone: 'danger',
        buttons: [
          { id: 'confirm', label: t('settings.presets.modalResetConfirm'), variant: 'danger' },
          { id: 'cancel', label: t('settings.presets.modalCancel'), variant: 'secondary' },
        ],
      },
      (buttonId) => {
        if (buttonId === 'confirm') {
          resetToModDefaults()
        }
      },
    )
  }

  const handleImportConfirm = () => {
    if (!liveClientPreview?.valid || isBusy) return
    if (!importSaveToLibrary && !importApplyNow) return
    const effectiveName = importSaveName.trim() || liveClientPreview.name || 'Imported Preset'
    importPresetJson({
      rawJson: importJsonText,
      saveAsName: effectiveName,
      description: importDesc.trim() || liveClientPreview.description,
      saveToLibrary: importSaveToLibrary,
      applyNow: importApplyNow,
      overwrite: false,
    })
  }

  const formatResultMessage = (res: SettingsPresetResult): string => {
    if (!res.success) {
      return t('settings.presets.resultFailed', { error: res.error || 'Unknown error' })
    }
    const ignoredSuffix =
      res.ignoredKeys > 0
        ? t('settings.presets.resultIgnoredSuffix', { count: res.ignoredKeys })
        : ''
    switch (res.operation) {
      case 'export':
        return t('settings.presets.resultExported', {
          name: res.presetName,
          count: res.appliedCount,
          path: res.filePath || presetsDir,
        })
      case 'apply':
        return (
          t('settings.presets.resultApplied', {
            name: res.presetName,
            count: res.appliedCount,
          }) + ignoredSuffix
        )
      case 'import':
        return (
          t('settings.presets.resultImported', {
            name: res.presetName,
            count: res.appliedCount,
          }) + ignoredSuffix
        )
      case 'delete':
        return t('settings.presets.resultDeleted', { name: res.presetName || res.presetId })
      case 'setDefault':
        return res.presetId
          ? t('settings.presets.resultPinnedDefault', {
              name: presets.find((p) => p.id === res.presetId)?.name || res.presetId,
            })
          : t('settings.presets.resultClearedDefault')
      case 'copy':
        return t('settings.presets.resultCopied', { name: res.presetName })
      case 'reset':
        return t('settings.presets.resultReset')
      default:
        return res.presetName || ''
    }
  }

  const canConfirmImport =
    Boolean(liveClientPreview?.valid) &&
    (importSaveToLibrary || importApplyNow) &&
    (!importSaveToLibrary || Boolean((importSaveName.trim() || liveClientPreview?.name || '').trim())) &&
    !isBusy

  return (
    <>
      <SettingsSectionCard
        title={t('settings.presets.saveShareTitle')}
        subtitle={t('settings.presets.saveShareSubtitle')}
        icon={Bookmark}
        searchKeywords="preset export import share clipboard backup profile mo2 default reset"
      >
        <SearchableSettingBlock
          searchText={`${t('settings.presets.saveFormLabel')} ${t('settings.presets.saveFormDesc')} export save preset`}
        >
          <form
            onSubmit={handleExportSubmit}
            className="px-[0.75rem] py-[0.75rem] border-b border-border-divider space-y-[0.5rem]"
          >
            <div>
              <div className="text-xs font-semibold text-foreground-primary">
                {t('settings.presets.saveFormLabel')}
              </div>
              <p className="text-xs text-foreground-muted mt-[0.125rem]">
                {t('settings.presets.saveFormDesc')}
              </p>
            </div>
            <div className="flex flex-wrap items-center gap-[0.5rem] pt-[0.25rem]">
              <input
                type="text"
                value={exportName}
                onChange={(e) => setExportName(e.target.value)}
                maxLength={80}
                placeholder={t('settings.presets.namePlaceholder')}
                className="flex-1 min-w-[12rem] h-[2rem] px-[0.625rem] rounded-sm bg-panel-inset border border-border-subtle text-xs text-foreground-primary placeholder:text-foreground-muted focus:outline-none focus:border-border-accent"
              />
              <input
                type="text"
                value={exportDesc}
                onChange={(e) => setExportDesc(e.target.value)}
                maxLength={300}
                placeholder={t('settings.presets.descriptionPlaceholder')}
                className="flex-[1.3] min-w-[14rem] h-[2rem] px-[0.625rem] rounded-sm bg-panel-inset border border-border-subtle text-xs text-foreground-primary placeholder:text-foreground-muted focus:outline-none focus:border-border-accent"
              />
              <Button
                type="submit"
                variant="default"
                size="sm"
                disabled={!exportName.trim() || isBusy}
                className="gap-[0.375rem] text-xs"
              >
                <Save className="w-[0.95em] h-[0.95em]" />
                <span>{t('settings.presets.saveBtn')}</span>
              </Button>
            </div>
          </form>
        </SearchableSettingBlock>

        <SettingRow
          label={t('settings.presets.quickTransferLabel')}
          description={t('settings.presets.quickTransferDesc')}
        >
          <div className="flex flex-wrap items-center justify-end gap-[0.375rem]">
            <AppTooltip content={t('settings.presets.copyCurrentTooltip')}>
              <span className="inline-flex">
                <Button
                  type="button"
                  variant="secondary"
                  size="sm"
                  disabled={isBusy}
                  onClick={() => copyPresetToClipboard('')}
                  className="gap-[0.375rem] text-xs"
                >
                  <ClipboardCopy className="w-[0.95em] h-[0.95em]" />
                  <span>{t('settings.presets.copyCurrentBtn')}</span>
                </Button>
              </span>
            </AppTooltip>

            <AppTooltip content={t('settings.presets.importToggleTooltip')}>
              <span className="inline-flex">
                <Button
                  type="button"
                  variant={showImportPanel ? 'default' : 'secondary'}
                  size="sm"
                  disabled={isBusy}
                  onClick={() => setShowImportPanel((prev) => !prev)}
                  className="gap-[0.375rem] text-xs"
                >
                  <Upload className="w-[0.95em] h-[0.95em]" />
                  <span>{t('settings.presets.importToggleBtn')}</span>
                </Button>
              </span>
            </AppTooltip>

            <AppTooltip content={t('settings.presets.resetDefaultsTooltip')}>
              <span className="inline-flex">
                <Button
                  type="button"
                  variant="danger"
                  size="sm"
                  disabled={isBusy}
                  onClick={handleConfirmResetDefaults}
                  className="gap-[0.375rem] text-xs"
                >
                  <RotateCcw className="w-[0.95em] h-[0.95em]" />
                  <span>{t('settings.presets.resetDefaultsBtn')}</span>
                </Button>
              </span>
            </AppTooltip>
          </div>
        </SettingRow>

        {showImportPanel && (
          <SearchableSettingBlock
            searchText={`${t('settings.presets.importPanelTitle')} clipboard paste import json`}
          >
            <div className="mx-[0.75rem] my-[0.75rem] p-[0.75rem] rounded-sm bg-panel-inset border border-border-strong space-y-[0.625rem]">
              <div className="flex flex-wrap items-center justify-between gap-[0.5rem]">
                <div className="text-xs font-semibold text-accent-bright flex items-center gap-[0.375rem]">
                  <ClipboardPaste className="w-[1em] h-[1em]" />
                  <span>{t('settings.presets.importPanelTitle')}</span>
                </div>
                <div className="flex items-center gap-[0.375rem]">
                  <AppTooltip content={t('settings.presets.pullClipboardTooltip')}>
                    <span className="inline-flex">
                      <Button
                        type="button"
                        variant="secondary"
                        size="sm"
                        disabled={isBusy}
                        onClick={() => readClipboardPreview()}
                        className="gap-[0.375rem] text-xs h-[1.75rem]"
                      >
                        <ClipboardPaste className="w-[0.95em] h-[0.95em]" />
                        <span>{t('settings.presets.pullClipboardBtn')}</span>
                      </Button>
                    </span>
                  </AppTooltip>
                  <AppTooltip content={t('shared.close')}>
                    <button
                      type="button"
                      onClick={() => {
                        setShowImportPanel(false)
                        clearClipboardPreview()
                      }}
                      aria-label={t('shared.close')}
                      className="h-[1.75rem] w-[1.75rem] inline-flex items-center justify-center rounded-sm bg-panel-raised border border-border-subtle text-foreground-muted hover:text-accent-bright hover:border-border-accent transition-colors cursor-pointer"
                    >
                      <X className="w-[0.9em] h-[0.9em]" />
                    </button>
                  </AppTooltip>
                </div>
              </div>

              {clipboardPreview && !clipboardPreview.valid && clipboardPreview.error && !importJsonText.trim() && (
                <div className="p-[0.5rem] rounded-sm bg-status-danger-soft border border-status-danger/40 text-status-danger text-xs flex items-center gap-[0.375rem]">
                  <AlertCircle className="w-[1em] h-[1em] shrink-0" />
                  <span>{clipboardPreview.error}</span>
                </div>
              )}

              <textarea
                value={importJsonText}
                onChange={(e) => handleImportTextareaChange(e.target.value)}
                rows={5}
                placeholder={t('settings.presets.pastePlaceholder')}
                className="w-full p-[0.5rem] rounded-sm bg-panel-raised border border-border-subtle text-xs font-mono text-foreground-primary placeholder:text-foreground-muted focus:outline-none focus:border-border-accent resize-y"
              />

              {liveClientPreview && (
                <div
                  className={`px-[0.625rem] py-[0.4375rem] rounded-sm text-xs border flex flex-wrap items-center gap-[0.5rem] ${
                    liveClientPreview.valid
                      ? 'bg-status-success-soft border-status-success text-foreground-primary'
                      : 'bg-status-danger-soft border-status-danger text-status-danger'
                  }`}
                >
                  {liveClientPreview.valid ? (
                    <>
                      <CheckCircle2 className="w-[1em] h-[1em] text-status-success shrink-0" />
                      <span className="font-semibold">
                        {t('settings.presets.previewBadgeValid', {
                          count: liveClientPreview.settingCount,
                        })}
                      </span>
                      {liveClientPreview.marasVersion && (
                        <span className="text-foreground-muted">
                          • {t('settings.presets.previewVersion', { version: liveClientPreview.marasVersion })}
                        </span>
                      )}
                    </>
                  ) : (
                    <>
                      <AlertCircle className="w-[1em] h-[1em] shrink-0" />
                      <span>{liveClientPreview.error}</span>
                    </>
                  )}
                </div>
              )}

              <div className="grid grid-cols-1 sm:grid-cols-2 gap-[0.5rem]">
                <div className="space-y-[0.25rem]">
                  <label className="text-xs text-foreground-secondary font-medium block">
                    {t('settings.presets.importSaveNameLabel')}
                  </label>
                  <input
                    type="text"
                    value={importSaveName}
                    onChange={(e) => setImportSaveName(e.target.value)}
                    maxLength={80}
                    disabled={!importSaveToLibrary}
                    placeholder={t('settings.presets.importSaveNamePlaceholder')}
                    className="w-full h-[2rem] px-[0.625rem] rounded-sm bg-panel-raised border border-border-subtle text-xs text-foreground-primary placeholder:text-foreground-muted focus:outline-none focus:border-border-accent disabled:opacity-50"
                  />
                </div>
                <div className="space-y-[0.25rem]">
                  <label className="text-xs text-foreground-secondary font-medium block">
                    {t('settings.presets.importDescriptionLabel')}
                  </label>
                  <input
                    type="text"
                    value={importDesc}
                    onChange={(e) => setImportDesc(e.target.value)}
                    maxLength={300}
                    disabled={!importSaveToLibrary}
                    placeholder={t('settings.presets.descriptionPlaceholder')}
                    className="w-full h-[2rem] px-[0.625rem] rounded-sm bg-panel-raised border border-border-subtle text-xs text-foreground-primary placeholder:text-foreground-muted focus:outline-none focus:border-border-accent disabled:opacity-50"
                  />
                </div>
              </div>

              <div className="flex flex-wrap items-center justify-between gap-[0.75rem] pt-[0.25rem]">
                <div className="flex flex-wrap items-center gap-[1rem]">
                  <label className="inline-flex items-center gap-[0.5rem] text-xs text-foreground-primary cursor-pointer select-none">
                    <Checkbox
                      size="sm"
                      checked={importSaveToLibrary}
                      onCheckedChange={setImportSaveToLibrary}
                    />
                    <span>{t('settings.presets.importSaveOption')}</span>
                  </label>
                  <label className="inline-flex items-center gap-[0.5rem] text-xs text-foreground-primary cursor-pointer select-none">
                    <Checkbox
                      size="sm"
                      checked={importApplyNow}
                      onCheckedChange={setImportApplyNow}
                    />
                    <span>{t('settings.presets.importApplyOption')}</span>
                  </label>
                </div>

                <div className="flex items-center gap-[0.375rem]">
                  <Button
                    type="button"
                    variant="secondary"
                    size="sm"
                    onClick={() => {
                      setShowImportPanel(false)
                      clearClipboardPreview()
                    }}
                    className="text-xs"
                  >
                    {t('settings.presets.importCancelBtn')}
                  </Button>
                  <Button
                    type="button"
                    variant="default"
                    size="sm"
                    disabled={!canConfirmImport}
                    onClick={handleImportConfirm}
                    className="gap-[0.375rem] text-xs"
                  >
                    <Download className="w-[0.95em] h-[0.95em]" />
                    <span>{t('settings.presets.importConfirmBtn')}</span>
                  </Button>
                </div>
              </div>
            </div>
          </SearchableSettingBlock>
        )}

        {lastResult && !lastResult.alreadyExists && (
          <SearchableSettingBlock searchText="preset status result">
            <div
              className={`mx-[0.75rem] my-[0.625rem] p-[0.625rem] rounded-sm text-xs border flex items-start justify-between gap-[0.5rem] ${
                lastResult.success
                  ? 'bg-status-success-soft border-status-success text-foreground-primary'
                  : 'bg-status-danger-soft border-status-danger text-status-danger'
              }`}
            >
              <div className="flex items-start gap-[0.5rem] min-w-0">
                {lastResult.success ? (
                  <CheckCircle2 className="w-[1.05em] h-[1.05em] text-status-success shrink-0 mt-[0.1rem]" />
                ) : (
                  <AlertCircle className="w-[1.05em] h-[1.05em] shrink-0 mt-[0.1rem]" />
                )}
                <span className="break-words">{formatResultMessage(lastResult)}</span>
              </div>
              <AppTooltip content={t('shared.close')}>
                <button
                  type="button"
                  onClick={clearLastResult}
                  aria-label={t('shared.close')}
                  className="text-foreground-muted hover:text-foreground-primary shrink-0 cursor-pointer"
                >
                  <X className="w-[0.95em] h-[0.95em]" />
                </button>
              </AppTooltip>
            </div>
          </SearchableSettingBlock>
        )}
      </SettingsSectionCard>

      <SettingsSectionCard
        title={t('settings.presets.libraryTitle')}
        subtitle={t('settings.presets.librarySubtitle', { path: presetsDir })}
        icon={FolderOpen}
        searchKeywords="saved presets library list load default new game"
        actionSlot={
          <AppTooltip content={t('settings.presets.refreshTooltip')}>
            <span className="inline-flex">
              <Button
                type="button"
                variant="secondary"
                size="sm"
                disabled={isLoading || isBusy}
                onClick={() => fetchPresets()}
                className="gap-[0.375rem] text-xs h-[1.75rem]"
              >
                <RefreshCw className="w-[0.9em] h-[0.9em]" />
                <span>{t('settings.presets.refreshBtn')}</span>
              </Button>
            </span>
          </AppTooltip>
        }
      >
        <SearchableSettingBlock
          searchText={`${t('settings.presets.libraryTitle')} ${presets.map((p) => `${p.name} ${p.description} ${p.fileName}`).join(' ')}`}
        >
          {presets.length === 0 ? (
            <div className="px-[1rem] py-[1.5rem] text-center space-y-[0.375rem]">
              <div className="text-xs font-semibold text-foreground-secondary">
                {t('settings.presets.emptyTitle')}
              </div>
              <p className="text-xs text-foreground-muted max-w-[34rem] mx-auto">
                {t('settings.presets.emptyDesc', { path: presetsDir })}
              </p>
            </div>
          ) : (
            <div className="divide-y divide-border-divider">
              {presets.map((preset) => {
                const isApplied = Boolean(preset.isApplied)
                const alteredCount = preset.alteredCount ?? 0
                return (
                <div
                  key={preset.id}
                  className={`px-[0.75rem] py-[0.6875rem] flex flex-wrap items-center justify-between gap-[0.625rem] ${
                    isApplied ? 'bg-panel-raised/40' : ''
                  }`}
                >
                  <div className="min-w-0 flex-1 space-y-[0.1875rem]">
                    <div className="flex flex-wrap items-center gap-[0.4375rem]">
                      <span className="text-xs font-semibold text-foreground-primary truncate">
                        {preset.name}
                      </span>
                      {isApplied && alteredCount === 0 && (
                        <AppTooltip content={t('settings.presets.appliedTooltip')}>
                          <span className="inline-flex items-center gap-[0.25rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.6875rem] font-semibold bg-status-success-soft text-status-success border border-status-success/45">
                            <CheckCircle2 className="w-[0.85em] h-[0.85em]" />
                            <span>{t('settings.presets.appliedBadge')}</span>
                          </span>
                        </AppTooltip>
                      )}
                      {isApplied && alteredCount > 0 && (
                        <AppTooltip
                          content={t('settings.presets.appliedModifiedTooltip', {
                            count: alteredCount,
                          })}
                        >
                          <span className="inline-flex items-center gap-[0.25rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.6875rem] font-semibold bg-panel-raised text-accent-bright border border-border-accent">
                            <Pencil className="w-[0.8em] h-[0.8em]" />
                            <span>
                              {t('settings.presets.appliedModifiedBadge', {
                                count: alteredCount,
                              })}
                            </span>
                          </span>
                        </AppTooltip>
                      )}
                      {preset.isDefaultForNewGames && (
                        <span className="inline-flex items-center gap-[0.25rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.6875rem] font-semibold bg-accent-soft text-accent-bright border border-border-strong">
                          <Star className="w-[0.85em] h-[0.85em] fill-current" />
                          <span>{t('settings.presets.defaultBadge')}</span>
                        </span>
                      )}
                      {!preset.valid && (
                        <span className="inline-flex items-center gap-[0.25rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.6875rem] font-semibold bg-status-danger-soft text-status-danger border border-status-danger/45">
                          <AlertCircle className="w-[0.85em] h-[0.85em]" />
                          <span>{t('settings.presets.invalidBadge')}</span>
                        </span>
                      )}
                    </div>

                    {preset.description && (
                      <p className="text-xs text-foreground-secondary line-clamp-2">
                        {preset.description}
                      </p>
                    )}

                    {!preset.valid && preset.error && (
                      <p className="text-xs text-status-danger">{preset.error}</p>
                    )}

                    <div className="flex flex-wrap items-center gap-x-[0.625rem] gap-y-[0.125rem] text-[0.6875rem] text-foreground-muted">
                      <span className="font-mono">{preset.fileName}</span>
                      {preset.valid && (
                        <span>
                          {t('settings.presets.settingCount', { count: preset.settingCount })}
                        </span>
                      )}
                      {preset.marasVersion && (
                        <span>
                          {t('settings.presets.previewVersion', { version: preset.marasVersion })}
                        </span>
                      )}
                      {preset.savedAt && <span>{formatPresetDate(preset.savedAt)}</span>}
                    </div>
                  </div>

                  <div className="flex items-center gap-[0.3125rem] shrink-0">
                    <AppTooltip content={t('settings.presets.loadTooltip')}>
                      <span className="inline-flex">
                        <Button
                          type="button"
                          variant="default"
                          size="sm"
                          disabled={!preset.valid || isBusy}
                          onClick={() => handleConfirmLoad(preset)}
                          className="gap-[0.3125rem] text-xs h-[1.875rem]"
                        >
                          <Download className="w-[0.9em] h-[0.9em]" />
                          <span>{t('settings.presets.loadBtn')}</span>
                        </Button>
                      </span>
                    </AppTooltip>

                    <AppTooltip
                      content={
                        preset.isDefaultForNewGames
                          ? t('settings.presets.unpinDefaultTooltip')
                          : t('settings.presets.pinDefaultTooltip')
                      }
                    >
                      <span className="inline-flex">
                        <Button
                          type="button"
                          variant={preset.isDefaultForNewGames ? 'secondary' : 'outline'}
                          size="sm"
                          disabled={!preset.valid || isBusy}
                          onClick={() =>
                            setDefaultPreset(preset.isDefaultForNewGames ? '' : preset.id)
                          }
                          aria-label={
                            preset.isDefaultForNewGames
                              ? t('settings.presets.unpinDefaultTooltip')
                              : t('settings.presets.pinDefaultTooltip')
                          }
                          className={`h-[1.875rem] px-[0.5rem] ${
                            preset.isDefaultForNewGames
                              ? 'text-accent-bright border-border-strong'
                              : ''
                          }`}
                        >
                          <Star
                            className={`w-[0.95em] h-[0.95em] ${
                              preset.isDefaultForNewGames ? 'fill-current' : ''
                            }`}
                          />
                        </Button>
                      </span>
                    </AppTooltip>

                    <AppTooltip content={t('settings.presets.copyPresetTooltip')}>
                      <span className="inline-flex">
                        <Button
                          type="button"
                          variant="outline"
                          size="sm"
                          disabled={!preset.valid || isBusy}
                          onClick={() => copyPresetToClipboard(preset.id)}
                          aria-label={t('settings.presets.copyPresetTooltip')}
                          className="h-[1.875rem] px-[0.5rem]"
                        >
                          <ClipboardCopy className="w-[0.95em] h-[0.95em]" />
                        </Button>
                      </span>
                    </AppTooltip>

                    <AppTooltip content={t('settings.presets.deleteTooltip')}>
                      <span className="inline-flex">
                        <Button
                          type="button"
                          variant="danger"
                          size="sm"
                          disabled={isBusy}
                          onClick={() => handleConfirmDelete(preset)}
                          aria-label={t('settings.presets.deleteTooltip')}
                          className="h-[1.875rem] px-[0.5rem]"
                        >
                          <Trash2 className="w-[0.95em] h-[0.95em]" />
                        </Button>
                      </span>
                    </AppTooltip>
                  </div>
                </div>
                )
              })}
            </div>
          )}
        </SearchableSettingBlock>
      </SettingsSectionCard>
    </>
  )
}
