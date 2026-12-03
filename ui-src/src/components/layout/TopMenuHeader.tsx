import React from 'react'
import {
  Baby,
  Eye,
  EyeOff,
  Pause,
  Play,
  Maximize2,
  Minimize2,
  HelpCircle,
  X,
} from 'lucide-react'
import { useMarasStore } from '@/store/useMarasStore'
import { useOnboardingStore } from '@/store/useOnboardingStore'
import { AppTooltip } from '@/components/shared/AppTooltip'
import { UtilityPopover } from './UtilityPopover'
import { mainNavTabs } from './navConfig'
import { useTranslation } from '@/i18n'

interface TopMenuHeaderProps {
  onMouseDown: (e: React.MouseEvent) => void
  onDoubleClick: (e: React.MouseEvent) => void
  isDragging: boolean
}

export const TopMenuHeader: React.FC<TopMenuHeaderProps> = ({
  onMouseDown,
  onDoubleClick,
  isDragging,
}) => {
  const { t } = useTranslation()
  const activeTab = useMarasStore((s) => s.activeTab)
  const setActiveTab = useMarasStore((s) => s.setActiveTab)
  const npcDetailId = useMarasStore((s) => s.npcDetailId)
  const closeUi = useMarasStore((s) => s.closeUi)
  const fleeChildrenFromCell = useMarasStore((s) => s.fleeChildrenFromCell)
  const hasChildren = useMarasStore((s) => s.children.size > 0)
  const isGamePaused = useMarasStore((s) => s.isGamePaused)
  const toggleGamePaused = useMarasStore((s) => s.toggleGamePaused)
  const revealSecretsInUI = useMarasStore((s) => Boolean(s.settings.revealSecretsInUI))
  const uiFullScreen = useMarasStore((s) => Boolean(s.settings.uiFullScreen))
  const updateSetting = useMarasStore((s) => s.updateSetting)
  const openGuide = useOnboardingStore((s) => s.openGuide)

  const normalizedActiveTab = activeTab === 'partners' ? 'household' : activeTab

  return (
    <header
      onMouseDown={onMouseDown}
      onDoubleClick={onDoubleClick}
      className={`cq-header select-none ${
        uiFullScreen ? 'cursor-default' : isDragging ? 'cursor-grabbing' : 'cursor-grab'
      }`}
    >
      {/* Left: Minimal Glowing Emblem & Wordmark */}
      <div className="flex items-center gap-[0.5rem] py-[0.5rem] shrink-0">
        <span className="inline-flex items-center justify-center w-[1.625rem] h-[1.625rem] rounded-full bg-accent-soft border border-border-strong shadow-glow">
          <svg
            viewBox="0 0 24 24"
            fill="none"
            className="w-[0.95rem] h-[0.95rem] text-accent-bright"
            stroke="currentColor"
            strokeWidth="1.8"
            aria-hidden="true"
          >
            <path
              d="M12 2L14.6 9.4L22 12L14.6 14.6L12 22L9.4 14.6L2 12L9.4 9.4L12 2Z"
              fill="currentColor"
              fillOpacity="0.18"
            />
          </svg>
        </span>
        <span className="rpg-title text-sm text-accent-bright">
          {t('layout.header.brandTitle')}
        </span>
      </div>

      {/* Center (or full-width Row 2 on narrow windows): 5 Skyrim Game-Menu Tabs */}
      <nav
        data-tour="top-nav"
        className="cq-header-nav"
        aria-label={t('layout.sidebar.navigation')}
      >
        {mainNavTabs.map((tab) => {
          const isActive = !npcDetailId && normalizedActiveTab === tab.id
          return (
            <button
              key={tab.id}
              type="button"
              onClick={() => setActiveTab(tab.id)}
              className={`rpg-nav-tab ${isActive ? 'is-active' : ''}`}
            >
              {t(tab.labelKey)}
            </button>
          )
        })}
      </nav>

      {/* Right: Compact Obsidian Icon Utility Strip */}
      <div className="flex items-center gap-[0.125rem] shrink-0" data-tour="header-actions">
        <AppTooltip
          side="bottom"
          content={
            revealSecretsInUI
              ? t('layout.header.secretsRevealedTooltip')
              : t('layout.header.secretsHiddenTooltip')
          }
        >
          <button
            type="button"
            onClick={() => updateSetting('revealSecretsInUI', !revealSecretsInUI)}
            className={`w-[2rem] h-[2rem] rounded-sm border transition-colors cursor-pointer inline-flex items-center justify-center ${
              revealSecretsInUI
                ? 'text-accent-bright bg-accent-soft border-border-strong shadow-glow'
                : 'text-foreground-secondary bg-transparent border-transparent hover:text-accent-bright hover:bg-accent-faint hover:border-border-subtle'
            }`}
            aria-label={t('layout.header.secretsButton')}
          >
            {revealSecretsInUI ? (
              <Eye className="w-[0.95rem] h-[0.95rem]" />
            ) : (
              <EyeOff className="w-[0.95rem] h-[0.95rem]" />
            )}
          </button>
        </AppTooltip>

        <AppTooltip
          side="bottom"
          content={
            hasChildren
              ? t('layout.header.sendKidsTooltip')
              : t('layout.header.sendKidsEmptyTooltip')
          }
        >
          <span className="inline-flex">
            <button
              type="button"
              onClick={fleeChildrenFromCell}
              disabled={!hasChildren}
              className="w-[2rem] h-[2rem] rounded-sm border border-transparent text-foreground-secondary hover:text-accent-bright hover:bg-accent-faint hover:border-border-subtle disabled:opacity-35 disabled:cursor-not-allowed transition-colors cursor-pointer inline-flex items-center justify-center"
              aria-label={t('layout.header.sendKidsButton')}
            >
              <Baby className="w-[0.95rem] h-[0.95rem]" />
            </button>
          </span>
        </AppTooltip>

        <AppTooltip
          side="bottom"
          content={
            isGamePaused
              ? t('layout.header.gamePausedTooltip')
              : t('layout.header.pauseGameTooltip')
          }
        >
          <button
            type="button"
            onClick={toggleGamePaused}
            className={`w-[2rem] h-[2rem] rounded-sm border transition-colors cursor-pointer inline-flex items-center justify-center ${
              isGamePaused
                ? 'text-accent-bright bg-accent-soft border-border-strong shadow-glow'
                : 'text-foreground-secondary bg-transparent border-transparent hover:text-accent-bright hover:bg-accent-faint hover:border-border-subtle'
            }`}
            aria-label={
              isGamePaused ? t('layout.header.pausedButton') : t('layout.header.pauseButton')
            }
          >
            {isGamePaused ? (
              <Pause className="w-[0.9rem] h-[0.9rem]" />
            ) : (
              <Play className="w-[0.9rem] h-[0.9rem]" />
            )}
          </button>
        </AppTooltip>

        <AppTooltip side="bottom" content={t('layout.header.guideTooltip')}>
          <button
            type="button"
            data-tour="header-guide-btn"
            onClick={() => openGuide()}
            className="w-[2rem] h-[2rem] rounded-sm border border-transparent text-foreground-secondary hover:text-accent-bright hover:bg-accent-faint hover:border-border-subtle transition-colors cursor-pointer inline-flex items-center justify-center"
            aria-label={t('layout.header.guideTooltip')}
          >
            <HelpCircle className="w-[0.95rem] h-[0.95rem]" />
          </button>
        </AppTooltip>

        <UtilityPopover />

        <div className="w-[0.0625rem] h-[1rem] bg-border-divider mx-[0.125rem]" />

        <AppTooltip
          side="bottom"
          content={
            uiFullScreen
              ? t('layout.header.windowedModeTooltip')
              : t('layout.header.fullScreenModeTooltip')
          }
        >
          <button
            type="button"
            onClick={() => updateSetting('uiFullScreen', !uiFullScreen)}
            className={`w-[2rem] h-[2rem] rounded-sm border transition-colors cursor-pointer inline-flex items-center justify-center ${
              uiFullScreen
                ? 'text-accent-bright bg-accent-soft border-border-strong'
                : 'text-foreground-secondary bg-transparent border-transparent hover:text-accent-bright hover:bg-accent-faint hover:border-border-subtle'
            }`}
            aria-label={
              uiFullScreen
                ? t('layout.header.windowedModeTooltip')
                : t('layout.header.fullScreenModeTooltip')
            }
          >
            {uiFullScreen ? (
              <Minimize2 className="w-[0.9rem] h-[0.9rem]" />
            ) : (
              <Maximize2 className="w-[0.9rem] h-[0.9rem]" />
            )}
          </button>
        </AppTooltip>

        <AppTooltip side="bottom" content={t('layout.header.closeTooltip')}>
          <button
            type="button"
            onClick={closeUi}
            className="w-[2rem] h-[2rem] rounded-sm border border-transparent text-foreground-secondary hover:text-status-danger hover:bg-status-danger-soft hover:border-status-danger/40 transition-colors cursor-pointer inline-flex items-center justify-center"
            aria-label={t('layout.header.closeTooltip')}
          >
            <X className="w-[1rem] h-[1rem]" />
          </button>
        </AppTooltip>
      </div>
    </header>
  )
}
