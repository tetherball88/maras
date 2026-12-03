import React, { useState } from 'react'
import {
  KeyRound,
  Navigation,
  MapPin,
  Bed,
  DoorOpen,
  ShieldCheck,
  XCircle,
  ChevronDown,
  ChevronRight,
  Info,
} from 'lucide-react'
import { useTranslation } from '../../i18n'
import { usePropertyStore } from '../../store/usePropertyStore'
import { useMarasStore } from '../../store/useMarasStore'
import { useWindowLayout } from '../layout/WindowLayoutContext'
import { SectionCard } from '../shared/SectionCard'
import { AppTooltip } from '../shared/AppTooltip'
import { SharedHomeItem, UnsharedSpouseHomeItem } from '../../types/property'

interface SharedPropertiesTabProps {
  sharedHomes: SharedHomeItem[]
  unsharedSpouseHomes: UnsharedSpouseHomeItem[]
}

export const SharedPropertiesTab: React.FC<SharedPropertiesTabProps> = ({
  sharedHomes,
  unsharedSpouseHomes,
}) => {
  const { t } = useTranslation()
  const { isNarrow } = useWindowLayout()
  const teleportToSharedHome = usePropertyStore((s) => s.teleportToSharedHome)
  const trackSharedHomeOnMap = usePropertyStore((s) => s.trackSharedHomeOnMap)
  const stopShareSpouseHome = usePropertyStore((s) => s.stopShareSpouseHome)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)

  const [showUnshared, setShowUnshared] = useState(true)

  return (
    <div
      className={
        isNarrow
          ? 'space-y-[0.75rem] pb-[1rem]'
          : 'flex-1 min-h-0 overflow-y-auto space-y-[0.75rem] pr-[0.25rem]'
      }
    >
      {/* Active Shared Homes */}
      <SectionCard
        title={t('properties.shared.activeTitle')}
        icon={KeyRound}
        subtitle={
          sharedHomes.length > 0
            ? t('properties.shared.count', { count: sharedHomes.length })
            : undefined
        }
      >
        {sharedHomes.length === 0 ? (
          <p className="text-xs text-foreground-muted py-[0.35rem]">
            {t('properties.shared.empty')}
          </p>
        ) : (
          <div className="cq-grid-2-wide">
            {sharedHomes.map((home) => {
              const primarySpouse = home.sharingSpouses[0]
              return (
                <div
                  key={home.cellId}
                  className="bg-panel-inset border border-border-divider rounded-md p-[0.75rem] space-y-[0.55rem]"
                >
                  <div className="flex items-start justify-between gap-[0.5rem]">
                    <div className="min-w-0">
                      <h4 className="text-sm font-semibold text-accent-bright truncate">
                        {home.name}
                      </h4>
                      <div className="text-[0.6875rem] text-foreground-muted">
                        {[home.cityName, home.holdName, home.pluginName].filter(Boolean).join(' · ') || home.cellId}
                      </div>
                    </div>

                    <div className="flex items-center gap-[0.3rem] flex-shrink-0">
                      <button
                        onClick={() => teleportToSharedHome(home.cellId)}
                        className="inline-flex items-center gap-[0.25rem] px-[0.5rem] py-[0.25rem] rounded text-[0.6875rem] font-medium bg-accent-soft hover:bg-accent/25 text-accent-bright border border-accent/35 cursor-pointer"
                      >
                        <Navigation className="w-[0.9em] h-[0.9em]" />
                        <span>{t('properties.detail.teleport')}</span>
                      </button>
                      {primarySpouse && home.hasCenterMarker && (
                        <AppTooltip
                          content={t('properties.shared.markOnMapTooltip')}
                        >
                          <button
                            onClick={() => trackSharedHomeOnMap(primarySpouse.formId)}
                            className="inline-flex items-center gap-[0.25rem] px-[0.5rem] py-[0.25rem] rounded text-[0.6875rem] bg-panel hover:bg-interactive-hover text-foreground-primary border border-border-subtle cursor-pointer"
                          >
                            <MapPin className="w-[0.9em] h-[0.9em] text-accent" />
                            <span>{t('properties.shared.markOnMap')}</span>
                          </button>
                        </AppTooltip>
                      )}
                    </div>
                  </div>

                  {/* Property Access Summary */}
                  <div className="flex flex-wrap items-center gap-[0.45rem] text-[0.6875rem] text-foreground-secondary">
                    <span className="inline-flex items-center gap-[0.2rem] px-[0.4rem] py-[0.1rem] rounded bg-panel border border-border-divider">
                      <Bed className="w-[0.9em] h-[0.9em] text-accent" />
                      {t('properties.shared.beds', { count: home.sharedBedCount })}
                    </span>
                    <span className="inline-flex items-center gap-[0.2rem] px-[0.4rem] py-[0.1rem] rounded bg-panel border border-border-divider">
                      <DoorOpen className="w-[0.9em] h-[0.9em] text-accent" />
                      {t('properties.shared.doors', { count: home.doorCount })}
                    </span>
                    {home.originalWasPrivate && (
                      <span className="inline-flex items-center gap-[0.2rem] px-[0.4rem] py-[0.1rem] rounded bg-emerald-500/15 text-emerald-300 border border-emerald-500/30">
                        <ShieldCheck className="w-[0.9em] h-[0.9em]" />
                        {t('properties.shared.noTrespassing')}
                      </span>
                    )}
                  </div>

                  {/* Sharing Spouses with per-spouse Stop Sharing */}
                  <div className="space-y-[0.3rem] pt-[0.375rem] border-t border-border-divider">
                    {home.sharingSpouses.map((sp) => (
                      <div
                        key={sp.formId}
                        className="flex items-center justify-between gap-[0.5rem] bg-panel rounded px-[0.5rem] py-[0.3rem] border border-border-divider"
                      >
                        <div className="min-w-0">
                          <button
                            onClick={() => openNpcDetail(sp.formId)}
                            className="text-xs font-medium text-foreground-primary hover:text-accent-bright cursor-pointer"
                          >
                            {sp.name}
                          </button>
                          <span className="text-[0.6875rem] text-foreground-muted ml-[0.4rem]">
                            {sp.livesHere
                              ? t('properties.shared.livesHere')
                              : sp.currentPlayerHomeName
                                ? t('properties.shared.movedTo', { home: sp.currentPlayerHomeName })
                                : ''}
                          </span>
                        </div>
                        <button
                          onClick={() => stopShareSpouseHome(sp.formId)}
                          className="inline-flex items-center gap-[0.2rem] px-[0.45rem] py-[0.175rem] rounded-sm text-[0.6875rem] bg-status-danger-soft hover:bg-status-danger hover:text-foreground-primary text-status-danger border border-status-danger/40 cursor-pointer flex-shrink-0"
                        >
                          <XCircle className="w-[0.9em] h-[0.9em]" />
                          <span>{t('properties.shared.stopSharing')}</span>
                        </button>
                      </div>
                    ))}
                  </div>
                </div>
              )
            })}
          </div>
        )}
      </SectionCard>

      {/* Collapsible Read-Only Overview of Other Married Spouses' Homes */}
      {unsharedSpouseHomes.length > 0 && (
        <div className="bg-panel-raised border border-border-subtle rounded-lg overflow-hidden">
          <button
            onClick={() => setShowUnshared((v) => !v)}
            className="w-full flex items-center justify-between px-[0.75rem] py-[0.55rem] text-xs font-semibold text-foreground-secondary hover:text-foreground-primary hover:bg-interactive-hover cursor-pointer transition-colors"
          >
            <span className="inline-flex items-center gap-[0.375rem]">
              {showUnshared ? (
                <ChevronDown className="w-[1em] h-[1em] text-accent" />
              ) : (
                <ChevronRight className="w-[1em] h-[1em] text-accent" />
              )}
              <span>
                {t('properties.shared.otherSpousesTitle', { count: unsharedSpouseHomes.length })}
              </span>
            </span>
            <span className="inline-flex items-center gap-[0.25rem] text-[0.6875rem] font-normal text-foreground-muted">
              <Info className="w-[0.9em] h-[0.9em]" />
              {t('properties.shared.askInDialogueHint')}
            </span>
          </button>

          {showUnshared && (
            <div className="px-[0.75rem] pb-[0.75rem] pt-[0.25rem] border-t border-border-divider space-y-[0.3rem]">
              {unsharedSpouseHomes.map((item) => (
                <div
                  key={item.spouseId}
                  className="flex flex-wrap items-center justify-between gap-[0.5rem] bg-panel-inset rounded px-[0.55rem] py-[0.35rem] border border-border-divider text-xs"
                >
                  <button
                    onClick={() => openNpcDetail(item.spouseId)}
                    className="font-medium text-foreground-primary hover:text-accent-bright cursor-pointer"
                  >
                    {item.spouseName}
                  </button>
                  <div className="text-[0.6875rem] text-foreground-muted">
                    {item.hasOriginalHome ? (
                      <span>
                        {item.homeCellName}
                        {item.cityName ? ` (${item.cityName})` : ''} —{' '}
                        <span className="text-foreground-secondary">
                          {t('properties.shared.notSharedYet')}
                        </span>
                      </span>
                    ) : (
                      <span className="italic">
                        {t('properties.shared.noPrivateHome')}
                      </span>
                    )}
                  </div>
                </div>
              ))}
            </div>
          )}
        </div>
      )}
    </div>
  )
}
