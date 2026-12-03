import React, { useEffect } from 'react'
import { Home, KeyRound, RefreshCw } from 'lucide-react'
import { useTranslation } from '../../i18n'
import { usePropertyStore } from '../../store/usePropertyStore'
import { useWindowLayout } from '../layout/WindowLayoutContext'
import { CurrentLocationBanner } from './CurrentLocationBanner'
import { PlayerPropertiesTab } from './PlayerPropertiesTab'
import { SharedPropertiesTab } from './SharedPropertiesTab'

export const PropertiesPage: React.FC = () => {
  const { t } = useTranslation()
  const { isNarrow } = useWindowLayout()
  const data = usePropertyStore((s) => s.data)
  const isLoading = usePropertyStore((s) => s.isLoading)
  const activeSubTab = usePropertyStore((s) => s.activeSubTab)
  const setActiveSubTab = usePropertyStore((s) => s.setActiveSubTab)
  const fetchProperties = usePropertyStore((s) => s.fetchProperties)

  useEffect(() => {
    fetchProperties()
  }, [fetchProperties])

  if (!data) {
    return (
      <div className="flex-1 flex flex-col items-center justify-center gap-[0.5rem] text-xs text-foreground-muted">
        <RefreshCw className={`w-[1.25rem] h-[1.25rem] text-accent ${isLoading ? 'animate-spin' : ''}`} />
        <span>{t('properties.loading')}</span>
      </div>
    )
  }

  return (
    <div
      className={`flex-1 min-w-0 h-full flex flex-col gap-[0.75rem] ${
        isNarrow ? 'overflow-y-auto pr-[0.25rem]' : 'overflow-hidden'
      }`}
    >
      {/* Top Banner: Current Location & Quick Marker Actions */}
      <CurrentLocationBanner currentLocation={data.currentLocation} />

      {/* Sub-Tab Switcher: My Properties | Shared Spouse Homes */}
      <div className="flex flex-wrap items-center justify-between gap-[0.5rem] flex-shrink-0">
        <div className="inline-flex rounded-md bg-panel-raised border border-border-subtle p-[0.2rem] gap-[0.2rem]">
          <button
            onClick={() => setActiveSubTab('player')}
            className={`inline-flex items-center gap-[0.4rem] px-[0.75rem] py-[0.35rem] rounded text-xs font-semibold cursor-pointer transition-colors ${
              activeSubTab === 'player'
                ? 'bg-accent-soft text-accent-bright border border-accent/35'
                : 'text-foreground-secondary hover:text-foreground-primary hover:bg-interactive-hover border border-transparent'
            }`}
          >
            <Home className="w-[0.95em] h-[0.95em]" />
            <span>{t('properties.tabs.myProperties')}</span>
            <span className="text-[0.6875rem] px-[0.35rem] rounded bg-panel-inset text-foreground-muted">
              {data.playerHouses.length}
            </span>
          </button>

          <button
            onClick={() => setActiveSubTab('shared')}
            className={`inline-flex items-center gap-[0.4rem] px-[0.75rem] py-[0.35rem] rounded text-xs font-semibold cursor-pointer transition-colors ${
              activeSubTab === 'shared'
                ? 'bg-accent-soft text-accent-bright border border-accent/35'
                : 'text-foreground-secondary hover:text-foreground-primary hover:bg-interactive-hover border border-transparent'
            }`}
          >
            <KeyRound className="w-[0.95em] h-[0.95em]" />
            <span>{t('properties.tabs.sharedHomes')}</span>
            <span className="text-[0.6875rem] px-[0.35rem] rounded bg-panel-inset text-foreground-muted">
              {data.sharedHomes.length}
            </span>
          </button>
        </div>

        <button
          onClick={() => fetchProperties()}
          className="inline-flex items-center gap-[0.3rem] px-[0.625rem] py-[0.325rem] rounded-md text-xs bg-panel-raised hover:bg-interactive-hover text-foreground-secondary border border-border-subtle cursor-pointer"
        >
          <RefreshCw className={`w-[0.9em] h-[0.9em] ${isLoading ? 'animate-spin' : ''}`} />
          <span>{t('properties.common.refresh')}</span>
        </button>
      </div>

      {/* Active Sub-Tab Body */}
      {activeSubTab === 'player' ? (
        <PlayerPropertiesTab
          houses={data.playerHouses}
          currentLocation={data.currentLocation}
          assignableUnits={data.assignableUnits}
        />
      ) : (
        <SharedPropertiesTab
          sharedHomes={data.sharedHomes}
          unsharedSpouseHomes={data.unsharedSpouseHomes}
        />
      )}
    </div>
  )
}
