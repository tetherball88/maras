import React, { useState } from 'react'
import {
  Baby,
  ChevronDown,
  ChevronRight,
  Crosshair,
  Package,
  Trash2,
  CheckCircle2,
} from 'lucide-react'
import { useTranslation } from '../../i18n'
import { usePropertyStore } from '../../store/usePropertyStore'
import {
  CustomChildMarkerSlot,
  MarkerStatus,
  PlayerLocationContext,
  PlayerPropertyItem,
} from '../../types/property'

interface CustomChildMarkersSectionProps {
  house: PlayerPropertyItem
  currentLocation: PlayerLocationContext
}

const BADGE_CLASSES: Record<MarkerStatus, string> = {
  native: 'bg-emerald-500/15 text-emerald-300 border-emerald-500/30',
  custom: 'bg-sky-500/15 text-sky-300 border-sky-500/30',
  missing: 'bg-panel text-foreground-muted border-border-divider',
}

export const CustomChildMarkersSection: React.FC<CustomChildMarkersSectionProps> = ({
  house,
  currentLocation,
}) => {
  const { t } = useTranslation()
  const dropCustomChildMarker = usePropertyStore((s) => s.dropCustomChildMarker)
  const bindNearestChildChest = usePropertyStore((s) => s.bindNearestChildChest)
  const clearCustomChildMarker = usePropertyStore((s) => s.clearCustomChildMarker)

  const defaultExpanded = house.childReadiness !== 'full_hearthfire'
  const [expanded, setExpanded] = useState(defaultExpanded)

  const cm = house.childMarkers
  const isPlayerInThisHouse = currentLocation.existingRegisteredHouseId === house.houseId
  const hasNativeChores = (cm.nativeMask & (1 << 3)) !== 0

  const slots: Array<{
    slot: CustomChildMarkerSlot
    label: string
    status: MarkerStatus
    isChest?: boolean
    allowOutside?: boolean
    detail?: string
  }> = [
    {
      slot: 'sandbox_home',
      label: t('properties.customMarkers.slotSandboxHome'),
      status: cm.sandboxHome,
    },
    {
      slot: 'sandbox_room',
      label: t('properties.customMarkers.slotSandboxRoom'),
      status: cm.sandboxRoom,
    },
    {
      slot: 'sandbox_outside',
      label: t('properties.customMarkers.slotSandboxOutside'),
      status: cm.sandboxOutside,
      allowOutside: true,
    },
    {
      slot: 'patrol_chores_1',
      label: t('properties.customMarkers.slotPatrolChores1'),
      status: hasNativeChores ? 'native' : cm.hasCustomPatrolChores1 ? 'custom' : 'missing',
    },
    {
      slot: 'patrol_chores_2',
      label: t('properties.customMarkers.slotPatrolChores2'),
      status: hasNativeChores ? 'native' : cm.hasCustomPatrolChores2 ? 'custom' : 'missing',
    },
    {
      slot: 'doll_marker',
      label: t('properties.customMarkers.slotDollMarker'),
      status: cm.dollMarker,
    },
    {
      slot: 'child_chest',
      label: t('properties.customMarkers.slotChildChest'),
      status: cm.childChest,
      isChest: true,
      detail: cm.customChestName || undefined,
    },
  ]

  const statusLabel: Record<MarkerStatus, string> = {
    native: t('properties.customMarkers.nativeBadge'),
    custom: t('properties.customMarkers.customBadge'),
    missing: t('properties.customMarkers.missingBadge'),
  }

  return (
    <div className="bg-panel-raised border border-border-subtle rounded-lg overflow-hidden">
      <button
        onClick={() => setExpanded((v) => !v)}
        className="w-full flex items-center justify-between px-[0.75rem] py-[0.55rem] text-xs font-semibold text-accent-bright hover:bg-interactive-hover cursor-pointer transition-colors"
      >
        <span className="inline-flex items-center gap-[0.375rem]">
          {expanded ? (
            <ChevronDown className="w-[1em] h-[1em] text-accent" />
          ) : (
            <ChevronRight className="w-[1em] h-[1em] text-accent" />
          )}
          <Baby className="w-[1.05em] h-[1.05em] text-accent" />
          <span>{t('properties.customMarkers.title')}</span>
        </span>
        <span className="text-[0.6875rem] font-normal text-foreground-muted">
          {isPlayerInThisHouse
            ? t('properties.customMarkers.subtitle')
            : t('properties.customMarkers.stepInsideHint')}
        </span>
      </button>

      {expanded && (
        <div className="px-[0.75rem] pb-[0.75rem] pt-[0.35rem] border-t border-border-divider space-y-[0.35rem]">
          {slots.map((row) => {
            const canPlaceHere =
              !house.isMissingForm &&
              (isPlayerInThisHouse || (row.allowOutside && Boolean(currentLocation.cellId)))
            return (
              <div
                key={row.slot}
                className="flex flex-wrap items-center justify-between gap-[0.5rem] bg-panel-inset border border-border-divider rounded px-[0.55rem] py-[0.35rem] text-xs"
              >
                <div className="flex items-center gap-[0.45rem] min-w-0 flex-wrap">
                  <span className="font-medium text-foreground-primary">{row.label}</span>
                  <span
                    className={`inline-flex items-center gap-[0.2rem] text-[0.625rem] font-semibold px-[0.4rem] py-[0.075rem] rounded border ${BADGE_CLASSES[row.status]}`}
                  >
                    {row.status !== 'missing' && <CheckCircle2 className="w-[0.85em] h-[0.85em]" />}
                    {statusLabel[row.status]}
                  </span>
                  {row.detail && (
                    <span className="text-[0.6875rem] text-sky-300 truncate">{row.detail}</span>
                  )}
                </div>

                <div className="flex items-center gap-[0.3rem] flex-shrink-0">
                  {row.status !== 'native' &&
                    (row.isChest ? (
                      <button
                        disabled={!isPlayerInThisHouse || house.isMissingForm}
                        onClick={() => bindNearestChildChest(house.houseId)}
                        className="inline-flex items-center gap-[0.25rem] px-[0.5rem] py-[0.2rem] rounded text-[0.6875rem] font-medium bg-accent-soft hover:bg-accent/25 text-accent-bright border border-accent/35 disabled:opacity-40 disabled:cursor-not-allowed cursor-pointer transition-colors"
                      >
                        <Package className="w-[0.9em] h-[0.9em]" />
                        <span>{t('properties.customMarkers.bindChest')}</span>
                      </button>
                    ) : (
                      <button
                        disabled={!canPlaceHere}
                        onClick={() => dropCustomChildMarker(house.houseId, row.slot)}
                        className="inline-flex items-center gap-[0.25rem] px-[0.5rem] py-[0.2rem] rounded text-[0.6875rem] font-medium bg-panel hover:bg-interactive-hover text-foreground-primary border border-border-subtle disabled:opacity-40 disabled:cursor-not-allowed cursor-pointer transition-colors"
                      >
                        <Crosshair className="w-[0.9em] h-[0.9em] text-accent" />
                        <span>{t('properties.customMarkers.dropHere')}</span>
                      </button>
                    ))}

                  {row.status === 'custom' && (
                    <button
                      onClick={() => clearCustomChildMarker(house.houseId, row.slot)}
                      className="inline-flex items-center gap-[0.2rem] px-[0.45rem] py-[0.2rem] rounded-sm text-[0.6875rem] bg-status-danger-soft hover:bg-status-danger hover:text-foreground-primary text-status-danger border border-status-danger/40 cursor-pointer transition-colors"
                    >
                      <Trash2 className="w-[0.85em] h-[0.85em]" />
                      <span>{t('properties.customMarkers.clear')}</span>
                    </button>
                  )}
                </div>
              </div>
            )
          })}
        </div>
      )}
    </div>
  )
}
