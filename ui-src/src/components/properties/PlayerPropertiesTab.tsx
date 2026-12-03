import React, { useMemo, useState } from 'react'
import { Home, Bed, Users, Store, AlertTriangle } from 'lucide-react'
import { useTranslation } from '../../i18n'
import { usePropertyStore } from '../../store/usePropertyStore'
import { SearchInput } from '../shared/SearchInput'
import { RadialGauge } from '../shared/RadialGauge'
import { useWindowLayout } from '../layout/WindowLayoutContext'
import { PropertyDetailPanel } from './PropertyDetailPanel'
import { getChildMarkerReadiness } from '../../utils/propertyMetrics'
import {
  AssignableFamilyUnit,
  PlayerLocationContext,
  PlayerPropertyItem,
} from '../../types/property'

interface PlayerPropertiesTabProps {
  houses: PlayerPropertyItem[]
  currentLocation: PlayerLocationContext
  assignableUnits: AssignableFamilyUnit[]
}

export const PlayerPropertiesTab: React.FC<PlayerPropertiesTabProps> = ({
  houses,
  currentLocation,
  assignableUnits,
}) => {
  const { t } = useTranslation()
  const { isNarrow } = useWindowLayout()
  const selectedHouseId = usePropertyStore((s) => s.selectedHouseId)
  const setSelectedHouseId = usePropertyStore((s) => s.setSelectedHouseId)

  const [search, setSearch] = useState('')
  const [narrowPane, setNarrowPane] = useState<'list' | 'detail'>('list')

  const filteredHouses = useMemo(() => {
    const q = search.trim().toLowerCase()
    if (!q) return houses
    return houses.filter(
      (h) =>
        h.displayName.toLowerCase().includes(q) ||
        h.cityContext.settlementName.toLowerCase().includes(q) ||
        h.cityContext.holdName.toLowerCase().includes(q) ||
        h.pluginName.toLowerCase().includes(q),
    )
  }, [houses, search])

  const selectedHouse =
    houses.find((h) => h.houseId === selectedHouseId) ?? filteredHouses[0] ?? null

  if (houses.length === 0) {
    return (
      <div className="flex-1 flex flex-col items-center justify-center text-center p-[2rem] obs-plate">
        <Home className="w-[2.25rem] h-[2.25rem] text-accent mb-[0.75rem] opacity-70" />
        <h3 className="rpg-title text-sm text-foreground-primary mb-[0.375rem]">
          {t('properties.empty.title')}
        </h3>
        <p className="text-xs text-foreground-muted max-w-[28rem]">
          {t('properties.empty.description')}
        </p>
      </div>
    )
  }

  const rosterPane = (
    <div
      className={
        isNarrow
          ? 'flex flex-col gap-[0.5rem] pb-[1rem]'
          : 'flex flex-col gap-[0.5rem] h-full min-h-0 overflow-hidden pr-[0.5rem] border-r border-border-divider'
      }
    >
      <SearchInput
        value={search}
        onChange={setSearch}
        placeholder={t('properties.list.searchPlaceholder')}
      />

      <div
        className={
          isNarrow
            ? 'space-y-[0.5rem]'
            : 'flex-1 min-h-0 overflow-y-auto space-y-[0.5rem] pr-[0.25rem]'
        }
      >
        {filteredHouses.map((house) => {
          const isSelected = selectedHouse?.houseId === house.houseId
          const hasWarning =
            house.isMissingForm ||
            house.isMissingMarker ||
            house.capacity.adultsOverCapacity ||
            house.capacity.childrenOverBedCapacity ||
            house.capacity.childrenAtSandboxCap
          const { ready, total, percent } = getChildMarkerReadiness(house.childMarkers)

          return (
            <button
              key={house.houseId}
              type="button"
              onClick={() => {
                setSelectedHouseId(house.houseId)
                if (isNarrow) setNarrowPane('detail')
              }}
              className={`w-full text-left p-[0.6875rem] cursor-pointer flex items-center gap-[0.6875rem] ${
                isSelected ? 'obs-plate-hero' : 'obs-plate obs-plate-interactive'
              }`}
            >
              <RadialGauge
                value={percent}
                sizeRem={2.75}
                label={`${ready}/${total}`}
                tone={ready >= 8 ? 'success' : 'amber'}
              />

              <div className="flex-1 min-w-0 space-y-[0.2rem]">
                <div className="flex items-center justify-between gap-[0.35rem]">
                  <span
                    className={`text-xs font-bold truncate ${
                      isSelected ? 'text-accent-bright' : 'text-foreground-primary'
                    }`}
                  >
                    {house.displayName}
                  </span>
                  {hasWarning && (
                    <AlertTriangle className="w-[0.9em] h-[0.9em] text-status-warning shrink-0" />
                  )}
                </div>

                <div className="flex items-center justify-between text-[0.6875rem] text-foreground-muted">
                  <span className="truncate">
                    {house.cityContext.settlementName ||
                      house.cityContext.holdName ||
                      house.pluginName ||
                      '—'}
                  </span>
                  {house.isCustomRegistered && (
                    <span className="text-[0.6rem] uppercase tracking-wider px-[0.3rem] rounded-sm bg-accent-soft text-accent-bright border border-border-subtle shrink-0">
                      {t('properties.list.customTag')}
                    </span>
                  )}
                </div>

                <div className="flex items-center gap-[0.5rem] text-[0.6875rem] text-foreground-secondary pt-[0.0625rem]">
                  <span className="inline-flex items-center gap-[0.2rem]">
                    <Users className="w-[0.85em] h-[0.85em] text-accent" />
                    {t('properties.capacity.occupancyShort', {
                      adults: house.capacity.adultTenantCount,
                      children: house.capacity.childTenantCount,
                    })}
                  </span>
                  {house.capacity.scanned && (
                    <span className="inline-flex items-center gap-[0.2rem] text-foreground-muted">
                      <Bed className="w-[0.85em] h-[0.85em]" />
                      {t('properties.capacity.bedsShort', {
                        adults: house.capacity.adultSleepSlots,
                        children: house.capacity.childBeds,
                      })}
                    </span>
                  )}
                  {house.shops.combined.length > 0 && (
                    <span className="inline-flex items-center gap-[0.15rem] text-accent-bright ml-auto">
                      <Store className="w-[0.85em] h-[0.85em]" />
                      {house.shops.combined.length}
                    </span>
                  )}
                </div>
              </div>
            </button>
          )
        })}
      </div>
    </div>
  )

  const detailPane = selectedHouse ? (
    <PropertyDetailPanel
      house={selectedHouse}
      allHouses={houses}
      currentLocation={currentLocation}
      assignableUnits={assignableUnits}
    />
  ) : (
    <div className="flex-1 flex items-center justify-center text-xs text-foreground-muted obs-plate">
      {t('properties.list.selectPrompt')}
    </div>
  )

  if (isNarrow) {
    return (
      <div className="flex flex-col gap-[0.625rem]">
        <div className="grid grid-cols-2 gap-[0.375rem] shrink-0">
          <button
            type="button"
            onClick={() => setNarrowPane('list')}
            className={`px-[0.625rem] py-[0.4375rem] rounded-sm border text-xs font-semibold inline-flex items-center justify-center gap-[0.375rem] cursor-pointer transition-colors ${
              narrowPane === 'list'
                ? 'bg-accent-soft text-accent-bright border-border-strong shadow-glow'
                : 'bg-panel text-foreground-secondary border-border-divider hover:border-border-accent'
            }`}
          >
            <Home className="w-[0.95em] h-[0.95em] shrink-0" />
            <span className="truncate">
              {t('properties.tabs.myProperties')} ({houses.length})
            </span>
          </button>
          <button
            type="button"
            onClick={() => setNarrowPane('detail')}
            className={`px-[0.625rem] py-[0.4375rem] rounded-sm border text-xs font-semibold inline-flex items-center justify-center gap-[0.375rem] cursor-pointer transition-colors ${
              narrowPane === 'detail'
                ? 'bg-accent-soft text-accent-bright border-border-strong shadow-glow'
                : 'bg-panel text-foreground-secondary border-border-divider hover:border-border-accent'
            }`}
          >
            <span className="truncate">
              {selectedHouse?.displayName || t('shared.detailsLabel')}
            </span>
          </button>
        </div>

        <div className="flex flex-col min-w-0">
          {narrowPane === 'list' ? rosterPane : detailPane}
        </div>
      </div>
    )
  }

  return (
    <div className="cq-master-detail flex-1 min-h-0">
      {rosterPane}
      {detailPane}
    </div>
  )
}
