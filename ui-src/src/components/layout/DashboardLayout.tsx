import React, { useEffect, useRef } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { useOnboardingStore } from '../../store/useOnboardingStore'
import { DashboardGuideModal } from '../onboarding/DashboardGuideModal'
import { DashboardTourOverlay } from '../onboarding/DashboardTourOverlay'
import { WindowFrame } from './WindowFrame'
import { TopMenuHeader } from './TopMenuHeader'
import { IntegrationWarningsBanner } from './IntegrationWarningsBanner'
import { DashboardNoticeBanner } from './DashboardNoticeBanner'
import { subNavConfig } from './navConfig'
import { AmberRule } from '../shared/AmberRule'
import { useTranslation } from '../../i18n'

interface DashboardLayoutProps {
  children: React.ReactNode
  style?: React.CSSProperties
}

export const DashboardLayout: React.FC<DashboardLayoutProps> = ({ children, style }) => {
  const { t } = useTranslation()
  const isInGame = useMarasStore((s) => s.isInGame)
  const activeTab = useMarasStore((s) => s.activeTab)
  const activeSubSection = useMarasStore((s) => s.activeSubSection)
  const setActiveSubSection = useMarasStore((s) => s.setActiveSubSection)
  const npcDetailId = useMarasStore((s) => s.npcDetailId)
  const uiFullScreen = useMarasStore((s) => Boolean(s.settings.uiFullScreen))
  const hasSkyrimNet = useMarasStore((s) => Boolean(s.settings.hasSkyrimNet))
  const dashboardTourCompleted = useMarasStore((s) => s.settings.dashboardTourCompleted)
  const updateSetting = useMarasStore((s) => s.updateSetting)
  const startTour = useOnboardingStore((s) => s.startTour)

  const autoTourTriggeredRef = useRef(false)

  useEffect(() => {
    if (isInGame && dashboardTourCompleted === false && !autoTourTriggeredRef.current) {
      autoTourTriggeredRef.current = true
      startTour()
    }
  }, [isInGame, dashboardTourCompleted, startTour])

  const normalizedTab = activeTab === 'partners' ? 'household' : activeTab
  const rawSubTabs = subNavConfig[normalizedTab] || []
  const subTabs = rawSubTabs.filter((item) => !item.requiresSkyrimNet || hasSkyrimNet)
  const showSubBar = !npcDetailId && subTabs.length > 0

  return (
    <div
      className="ui-container h-full w-full relative bg-overlay select-none font-ui bg-cover bg-center bg-no-repeat overflow-hidden"
      style={style}
    >
      <WindowFrame
        isFullScreen={uiFullScreen}
        onToggleFullScreen={() => updateSetting('uiFullScreen', !uiFullScreen)}
      >
        {({ onHeaderMouseDown, onHeaderDoubleClick, isDragging }) => (
          <>
            <TopMenuHeader
              onMouseDown={onHeaderMouseDown}
              onDoubleClick={onHeaderDoubleClick}
              isDragging={isDragging}
            />

            <AmberRule />

            {showSubBar && (
              <div className="flex items-center justify-between px-[1.25rem] pt-[0.25rem] bg-panel/45 border-b border-border-divider shrink-0">
                <div className="flex items-center flex-wrap gap-x-[0.5rem] gap-y-[0.125rem]">
                  {subTabs.map((sub) => {
                    const isSubActive =
                      activeSubSection === sub.id ||
                      (!activeSubSection && sub.id === subTabs[0]?.id)
                    return (
                      <button
                        key={sub.id}
                        type="button"
                        onClick={() => setActiveSubSection(sub.id)}
                        className={`rpg-sub-tab ${isSubActive ? 'is-active' : ''}`}
                      >
                        {t(sub.labelKey)}
                      </button>
                    )
                  })}
                </div>
              </div>
            )}

            <IntegrationWarningsBanner />
            <DashboardNoticeBanner />

            <main
              data-tour="main-content"
              className="flex-1 relative h-full min-h-0 overflow-hidden px-[1.25rem] py-[1rem]"
            >
              {children}
            </main>
          </>
        )}
      </WindowFrame>

      <DashboardGuideModal />
      <DashboardTourOverlay />
    </div>
  )
}
