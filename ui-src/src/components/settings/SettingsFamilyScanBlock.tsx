import React, { useState } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { useTranslation } from '../../i18n'
import { SettingRow } from './SettingRow'
import { FamilyLifecycleResultsList } from '../matchmaking/FamilyLifecycleResultsList'
import { Baby, Check, Loader2 } from 'lucide-react'

export const SettingsFamilyScanBlock: React.FC = () => {
  const { t } = useTranslation()
  const settings = useMarasStore((s) => s.settings)
  const isGeneratingAi = useMarasStore((s) => s.isGeneratingAiSuggestions)
  const matchmakingScanType = useMarasStore((s) => s.matchmakingScanType)
  const familySuggestions = useMarasStore((s) => s.familySuggestions)
  const familyScanCompletedEmpty = useMarasStore((s) => s.familyScanCompletedEmpty)
  const runFamilyLifecycleScan = useMarasStore((s) => s.runFamilyLifecycleScan)
  const toggleFamilySuggestionSelected = useMarasStore((s) => s.toggleFamilySuggestionSelected)
  const applyFamilySuggestions = useMarasStore((s) => s.applyFamilySuggestions)
  const applySingleFamilySuggestion = useMarasStore((s) => s.applySingleFamilySuggestion)
  const setActiveTab = useMarasStore((s) => s.setActiveTab)
  const setActiveSubSection = useMarasStore((s) => s.setActiveSubSection)

  const [requestedInline, setRequestedInline] = useState(false)
  const hasSkyrimNet = Boolean(settings.hasSkyrimNet)
  const isFamilyGenerating = isGeneratingAi && matchmakingScanType === 'family'

  const handleRunScan = () => {
    runFamilyLifecycleScan(false)
    if (hasSkyrimNet) {
      setActiveTab('matchmaking')
      setActiveSubSection('llmMatch')
    } else {
      setRequestedInline(true)
    }
  }

  const showInlinePanel =
    !hasSkyrimNet &&
    (isFamilyGenerating ||
      familySuggestions.length > 0 ||
      (requestedInline && familyScanCompletedEmpty))

  const handleSelectAll = (selected: boolean) => {
    familySuggestions.forEach((s) => {
      if (s.selected !== selected) {
        toggleFamilySuggestionSelected(s.id)
      }
    })
  }

  return (
    <>
      <SettingRow
        label={t('settings.matchmaking.manualFamilyScanLabel')}
        description={
          hasSkyrimNet
            ? t('settings.matchmaking.manualFamilyScanDescAi')
            : t('settings.matchmaking.manualFamilyScanDescDice')
        }
      >
        <button
          type="button"
          onClick={handleRunScan}
          disabled={isGeneratingAi}
          className="px-[0.875rem] py-[0.375rem] bg-accent hover:bg-accent-bright disabled:opacity-50 text-panel font-semibold text-xs rounded transition-colors cursor-pointer flex items-center gap-[0.375rem]"
        >
          {isFamilyGenerating ? (
            <Loader2 className="w-[0.875em] h-[0.875em] animate-spin" />
          ) : (
            <Baby className="w-[0.875em] h-[0.875em]" />
          )}
          <span>{t('settings.matchmaking.runFamilyScanBtn')}</span>
        </button>
      </SettingRow>

      {showInlinePanel && (
        <div className="mx-[0.75rem] mb-[0.75rem] p-[0.75rem] rounded-md bg-panel-inset border border-border-subtle space-y-[0.625rem]">
          {isFamilyGenerating ? (
            <div className="flex items-center justify-center gap-[0.5rem] py-[0.75rem] text-xs text-foreground-secondary">
              <Loader2 className="w-[1rem] h-[1rem] animate-spin text-accent" />
              <span>{t('matchmaking.llm.analyzingContext')}</span>
            </div>
          ) : familySuggestions.length === 0 ? (
            <div className="py-[0.5rem] text-center space-y-[0.1875rem]">
              <div className="text-xs font-semibold text-foreground-primary">
                {t('matchmaking.llm.familyScanEmptyTitle')}
              </div>
              <div className="text-[0.6875rem] text-foreground-muted">
                {t('matchmaking.llm.familyScanEmptyDesc')}
              </div>
            </div>
          ) : (
            <>
              <div className="flex items-center justify-between gap-[0.5rem] pb-[0.5rem] border-b border-border-divider">
                <span className="text-xs font-semibold text-accent-bright">
                  {t('matchmaking.llm.worldFamilyScan')} ({familySuggestions.length})
                </span>
                <div className="flex items-center gap-[0.375rem]">
                  <button
                    type="button"
                    onClick={() => handleSelectAll(familySuggestions.some((s) => !s.selected))}
                    className="px-[0.5rem] py-[0.25rem] bg-panel hover:bg-interactive-hover border border-border-subtle rounded text-xs text-foreground-secondary cursor-pointer transition-colors"
                  >
                    {familySuggestions.every((s) => s.selected)
                      ? t('matchmaking.llm.deselectAll')
                      : t('matchmaking.llm.selectAll')}
                  </button>
                  <button
                    type="button"
                    onClick={() => applyFamilySuggestions()}
                    disabled={!familySuggestions.some((s) => s.selected)}
                    className="px-[0.625rem] py-[0.25rem] bg-accent hover:bg-accent-bright disabled:opacity-50 text-panel font-semibold text-xs rounded transition-colors inline-flex items-center gap-[0.25rem] cursor-pointer"
                  >
                    <Check className="w-[0.875em] h-[0.875em]" />
                    <span>{t('matchmaking.llm.applySelected')}</span>
                  </button>
                </div>
              </div>
              <FamilyLifecycleResultsList
                suggestions={familySuggestions}
                onToggleSelected={toggleFamilySuggestionSelected}
                onApplySingle={applySingleFamilySuggestion}
              />
            </>
          )}
        </div>
      )}
    </>
  )
}

