import React, { useEffect, useRef, useState } from 'react'
import {
  MoreVertical,
  Minus,
  Plus,
  RefreshCw,
  RotateCcw,
  HelpCircle,
  Code2,
} from 'lucide-react'
import { useMarasStore } from '@/store/useMarasStore'
import { useUiPrefsStore } from '@/store/useUiPrefsStore'
import { useOnboardingStore } from '@/store/useOnboardingStore'
import { AppTooltip } from '@/components/shared/AppTooltip'
import { AmberRule } from '@/components/shared/AmberRule'
import { Switch } from '@/components/ui/switch'
import { useTranslation } from '@/i18n'

export const UtilityPopover: React.FC = () => {
  const { t } = useTranslation()
  const [open, setOpen] = useState(false)
  const [isSpinning, setIsSpinning] = useState(false)
  const containerRef = useRef<HTMLDivElement>(null)

  const uiScale = useMarasStore((s) => s.settings.uiScale ?? 1)
  const updateSetting = useMarasStore((s) => s.updateSetting)
  const refreshData = useMarasStore((s) => s.refreshData)
  const isInGame = useMarasStore((s) => s.isInGame)
  const openGuide = useOnboardingStore((s) => s.openGuide)

  const showTechnicalIds = useUiPrefsStore((s) => s.showTechnicalIds)
  const toggleShowTechnicalIds = useUiPrefsStore((s) => s.toggleShowTechnicalIds)
  const resetWindowRect = useUiPrefsStore((s) => s.resetWindowRect)

  useEffect(() => {
    if (!open) return
    const onDocClick = (e: MouseEvent) => {
      if (containerRef.current && !containerRef.current.contains(e.target as Node)) {
        setOpen(false)
      }
    }
    const onKey = (e: KeyboardEvent) => {
      if (e.key === 'Escape') setOpen(false)
    }
    document.addEventListener('mousedown', onDocClick)
    window.addEventListener('keydown', onKey)
    return () => {
      document.removeEventListener('mousedown', onDocClick)
      window.removeEventListener('keydown', onKey)
    }
  }, [open])

  const handleScaleStep = (delta: number) => {
    const next = Math.round(Math.min(1.5, Math.max(0.75, uiScale + delta)) * 100) / 100
    updateSetting('uiScale', next)
  }

  const handleReload = () => {
    setIsSpinning(true)
    refreshData()
    setTimeout(() => setIsSpinning(false), 500)
  }

  return (
    <div ref={containerRef} className="relative" data-no-drag="true">
      <AppTooltip
        side="bottom"
        content={t('layout.header.utilitiesTooltip')}
      >
        <button
          type="button"
          onClick={() => setOpen((v) => !v)}
          className={`w-[2rem] h-[2rem] rounded-sm border transition-colors cursor-pointer inline-flex items-center justify-center ${
            open
              ? 'text-accent-bright bg-accent-soft border-border-strong shadow-glow'
              : 'text-foreground-secondary bg-transparent border-transparent hover:text-accent-bright hover:bg-accent-faint hover:border-border-subtle'
          }`}
          aria-label={t('layout.header.utilitiesLabel')}
        >
          <MoreVertical className="w-[1rem] h-[1rem]" />
        </button>
      </AppTooltip>

      {open && (
        <div
          role="menu"
          className="absolute right-0 top-[2.375rem] w-[16.5rem] rounded-md p-[0.875rem] space-y-[0.75rem] bg-panel-raised border border-border-strong shadow-window z-dropdown"
        >
          {/* UI Scale */}
          <div className="flex items-center justify-between gap-[0.5rem]">
            <span className="rpg-label text-foreground-secondary">
              {t('layout.header.scaleLabel')}
            </span>
            <div className="flex items-center gap-[0.25rem]">
              <AppTooltip content={t('layout.header.scaleDecreaseTooltip')}>
                <span className="inline-flex">
                  <button
                    type="button"
                    onClick={() => handleScaleStep(-0.05)}
                    disabled={uiScale <= 0.75}
                    className="h-[1.625rem] w-[1.625rem] rounded-sm border border-border-subtle bg-panel-inset text-foreground-primary hover:border-border-accent hover:text-accent-bright disabled:opacity-40 cursor-pointer inline-flex items-center justify-center"
                    aria-label={t('layout.header.scaleDecreaseTooltip')}
                  >
                    <Minus className="w-[0.75rem] h-[0.75rem]" />
                  </button>
                </span>
              </AppTooltip>
              <AppTooltip content={t('layout.header.scaleResetTooltip')}>
                <button
                  type="button"
                  onClick={() => updateSetting('uiScale', 1)}
                  className="h-[1.625rem] px-[0.5rem] rounded-sm border border-border-divider bg-panel-inset text-xs rpg-num text-accent-bright hover:border-border-accent cursor-pointer"
                  aria-label={t('layout.header.scaleResetTooltip')}
                >
                  {Math.round(uiScale * 100)}%
                </button>
              </AppTooltip>
              <AppTooltip content={t('layout.header.scaleIncreaseTooltip')}>
                <span className="inline-flex">
                  <button
                    type="button"
                    onClick={() => handleScaleStep(0.05)}
                    disabled={uiScale >= 1.5}
                    className="h-[1.625rem] w-[1.625rem] rounded-sm border border-border-subtle bg-panel-inset text-foreground-primary hover:border-border-accent hover:text-accent-bright disabled:opacity-40 cursor-pointer inline-flex items-center justify-center"
                    aria-label={t('layout.header.scaleIncreaseTooltip')}
                  >
                    <Plus className="w-[0.75rem] h-[0.75rem]" />
                  </button>
                </span>
              </AppTooltip>
            </div>
          </div>

          <AmberRule />

          {/* Show Technical IDs */}
          <div
            onClick={toggleShowTechnicalIds}
            className="flex items-center justify-between gap-[0.5rem] cursor-pointer"
          >
            <div className="min-w-0">
              <div className="text-xs font-semibold text-foreground-primary flex items-center gap-[0.375rem]">
                <Code2 className="w-[0.875rem] h-[0.875rem] text-accent shrink-0" />
                <span>{t('layout.header.showTechIds')}</span>
              </div>
              <div className="text-[0.6875rem] text-foreground-muted">
                {t('layout.header.showTechIdsDesc')}
              </div>
            </div>
            <Switch
              checked={showTechnicalIds}
              onCheckedChange={toggleShowTechnicalIds}
              onClick={(e) => e.stopPropagation()}
            />
          </div>

          <AmberRule />

          {/* Quick Utility Actions */}
          <div className="flex flex-col gap-[0.375rem]">
            <button
              type="button"
              onClick={handleReload}
              className="w-full flex items-center gap-[0.5rem] px-[0.625rem] py-[0.4375rem] rounded-sm border border-border-divider bg-panel text-xs font-semibold text-foreground-primary hover:border-border-strong hover:text-accent-bright hover:bg-accent-faint transition-colors cursor-pointer"
            >
              <RefreshCw
                className={`w-[0.875rem] h-[0.875rem] text-accent transition-transform duration-500 ${
                  isSpinning ? 'rotate-180' : ''
                }`}
              />
              <span>{t('layout.header.reloadButton')}</span>
            </button>

            <button
              type="button"
              onClick={() => {
                updateSetting('uiFullScreen', false)
                resetWindowRect()
                setOpen(false)
              }}
              className="w-full flex items-center gap-[0.5rem] px-[0.625rem] py-[0.4375rem] rounded-sm border border-border-divider bg-panel text-xs font-semibold text-foreground-primary hover:border-border-strong hover:text-accent-bright hover:bg-accent-faint transition-colors cursor-pointer"
            >
              <RotateCcw className="w-[0.875rem] h-[0.875rem] text-accent" />
              <span>{t('layout.header.resetWindowButton')}</span>
            </button>

            <button
              type="button"
              onClick={() => {
                setOpen(false)
                openGuide()
              }}
              className="w-full flex items-center gap-[0.5rem] px-[0.625rem] py-[0.4375rem] rounded-sm border border-border-divider bg-panel text-xs font-semibold text-foreground-primary hover:border-border-strong hover:text-accent-bright hover:bg-accent-faint transition-colors cursor-pointer"
            >
              <HelpCircle className="w-[0.875rem] h-[0.875rem] text-accent" />
              <span>{t('layout.header.guideTooltip')}</span>
            </button>
          </div>

          <AmberRule />

          {/* Subtle Mode & Version Footer */}
          <div className="flex items-center justify-between text-[0.6875rem] text-foreground-muted">
            <span className="inline-flex items-center gap-[0.375rem]">
              <span
                className={`w-[0.4375rem] h-[0.4375rem] rounded-full ${
                  isInGame ? 'bg-status-success' : 'bg-accent'
                }`}
              />
              <span>
                {isInGame
                  ? t('layout.footer.liveSkseMode')
                  : t('layout.footer.standaloneMockMode')}
              </span>
            </span>
            <span className="font-mono">{t('layout.footer.version', { version: '1.0.0' })}</span>
          </div>
        </div>
      )}
    </div>
  )
}
