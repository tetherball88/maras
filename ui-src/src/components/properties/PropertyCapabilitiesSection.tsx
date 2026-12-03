import React from 'react'
import {
  Bed,
  Baby,
  AlertTriangle,
  CheckCircle2,
  Hammer,
  Layers,
  Trees,
  Building2,
  MapPin,
  Unlink,
  Sparkles,
} from 'lucide-react'
import { useTranslation } from '../../i18n'
import { usePropertyStore } from '../../store/usePropertyStore'
import { SectionCard } from '../shared/SectionCard'
import { AppTooltip } from '../shared/AppTooltip'
import { MarkerStatus, PlayerPropertyItem } from '../../types/property'

interface PropertyCapabilitiesSectionProps {
  house: PlayerPropertyItem
  sectionFilter?: 'all' | 'markers' | 'cells'
}

const READINESS_STYLES: Record<PlayerPropertyItem['childReadiness'], string> = {
  full_hearthfire: 'bg-status-success-soft text-status-success border-status-success/40',
  custom_configured: 'bg-accent-soft text-accent-bright border-border-strong',
  partial_beds_only: 'bg-status-warning-soft text-status-warning border-status-warning/40',
  basic_sandbox_only: 'bg-panel-inset text-foreground-muted border-border-divider',
}

const MARKER_BADGE_STYLES: Record<MarkerStatus, string> = {
  native: 'bg-status-success-soft text-status-success border-status-success/40',
  custom: 'bg-accent-soft text-accent-bright border-border-strong',
  missing: 'bg-panel-inset text-foreground-muted border-border-divider opacity-65',
}

export const PropertyCapabilitiesSection: React.FC<PropertyCapabilitiesSectionProps> = ({
  house,
  sectionFilter = 'all',
}) => {
  const { t } = useTranslation()
  const unlinkCellFromHouse = usePropertyStore((s) => s.unlinkCellFromHouse)
  const { capacity, childMarkers, cityContext } = house

  const readinessLabelMap: Record<PlayerPropertyItem['childReadiness'], string> = {
    full_hearthfire: t('properties.readiness.fullHearthfire'),
    custom_configured: t('properties.readiness.customConfigured'),
    partial_beds_only: t('properties.readiness.partialBedsOnly'),
    basic_sandbox_only: t('properties.readiness.basicSandboxOnly'),
  }

  const exteriorLabelMap: Record<PlayerPropertyItem['exteriorKind'], string> = {
    none: t('properties.exterior.none'),
    city_residence: t('properties.exterior.city'),
    private_homestead_yard: t('properties.exterior.homestead'),
    custom_worldspace: t('properties.exterior.customWorldspace'),
  }

  const markerRows: Array<{ key: string; label: string; status: MarkerStatus }> = [
    { key: 'sandboxHome', label: t('properties.markers.sandboxHome'), status: childMarkers.sandboxHome },
    { key: 'sandboxRoom', label: t('properties.markers.sandboxRoom'), status: childMarkers.sandboxRoom },
    { key: 'sandboxOutside', label: t('properties.markers.sandboxOutside'), status: childMarkers.sandboxOutside },
    { key: 'patrolChores', label: t('properties.markers.patrolChores'), status: childMarkers.patrolChores },
    { key: 'childChest', label: t('properties.markers.childChest'), status: childMarkers.childChest },
    { key: 'dollMarker', label: t('properties.markers.dollMarker'), status: childMarkers.dollMarker },
    { key: 'diningTable', label: t('properties.markers.diningTable'), status: childMarkers.diningTable },
    { key: 'practiceDummy', label: t('properties.markers.practiceDummy'), status: childMarkers.practiceDummy },
    { key: 'sceneMarker', label: t('properties.markers.sceneMarker'), status: childMarkers.sceneMarker },
    { key: 'petDoor', label: t('properties.markers.petDoor'), status: childMarkers.petDoor },
  ]

  const poiCategoryLabels: Record<string, string> = {
    market: t('properties.poi.market'),
    tavern: t('properties.poi.tavern'),
    shop: t('properties.poi.shop'),
    temple: t('properties.poi.temple'),
    guild: t('properties.poi.guild'),
    pier: t('properties.poi.pier'),
    plaza: t('properties.poi.plaza'),
    palace: t('properties.poi.palace'),
  }

  const amenityLabels: Record<string, string> = {
    alchemy: t('properties.amenities.alchemy'),
    enchanting: t('properties.amenities.enchanting'),
    forge: t('properties.amenities.forge'),
    grindstone: t('properties.amenities.grindstone'),
    workbench: t('properties.amenities.workbench'),
    tanning: t('properties.amenities.tanning'),
    smelter: t('properties.amenities.smelter'),
    cooking: t('properties.amenities.cooking'),
    shrine: t('properties.amenities.shrine'),
  }

  const showMarkers = sectionFilter === 'all' || sectionFilter === 'markers'
  const showCells = sectionFilter === 'all' || sectionFilter === 'cells'

  return (
    <SectionCard
      title={
        sectionFilter === 'markers'
          ? t('properties.tabs.bedsAndMarkers')
          : sectionFilter === 'cells'
            ? t('properties.tabs.cellsAndDetails')
            : t('properties.capabilities.title')
      }
      icon={Bed}
      actionSlot={
        <span
          className={`text-[0.6875rem] font-semibold px-[0.5rem] py-[0.125rem] rounded-sm border ${READINESS_STYLES[house.childReadiness]}`}
        >
          {readinessLabelMap[house.childReadiness]}
        </span>
      }
    >
      <div className="space-y-[0.75rem]">
        {/* Beds & Occupancy KPIs */}
        {showMarkers && (
        <div className="cq-grid-3">
          {/* Adult Beds */}
          <div className="bg-panel-inset border border-border-divider rounded-md p-[0.5rem]">
            <div className="flex items-center justify-between text-[0.6875rem] text-foreground-muted mb-[0.2rem]">
              <span className="inline-flex items-center gap-[0.25rem]">
                <Bed className="w-[0.95em] h-[0.95em] text-accent" />
                {t('properties.capabilities.adultBeds')}
              </span>
              {capacity.adultsOverCapacity && (
                <AppTooltip content={t('properties.capabilities.adultOverCapHint')}>
                  <AlertTriangle className="w-[1em] h-[1em] text-amber-400" />
                </AppTooltip>
              )}
            </div>
            {capacity.scanned ? (
              <>
                <div className="text-sm font-bold text-foreground-primary">
                  {capacity.adultTenantCount} / {capacity.adultSleepSlots}{' '}
                  <span className="text-[0.6875rem] font-normal text-foreground-muted">
                    {t('properties.capabilities.slots')}
                  </span>
                </div>
                <div className="text-[0.6875rem] text-foreground-muted">
                  {t('properties.capabilities.adultBedBreakdown', { double: capacity.adultDoubleBeds, single: capacity.adultSingleBeds })}
                </div>
              </>
            ) : (
              <div className="text-[0.6875rem] text-foreground-muted italic">
                {t('properties.capabilities.visitToScan')}
              </div>
            )}
          </div>

          {/* Child Beds */}
          <div className="bg-panel-inset border border-border-divider rounded-md p-[0.5rem]">
            <div className="flex items-center justify-between text-[0.6875rem] text-foreground-muted mb-[0.2rem]">
              <span className="inline-flex items-center gap-[0.25rem]">
                <Baby className="w-[0.95em] h-[0.95em] text-accent" />
                {t('properties.capabilities.childBeds')}
              </span>
              {(capacity.childrenOverBedCapacity || capacity.childrenAtSandboxCap) && (
                <AppTooltip
                  content={
                    capacity.childrenAtSandboxCap
                      ? t('properties.capabilities.sandboxCapHint', { limit: capacity.childSandboxLimit })
                      : t('properties.capabilities.childOverCapHint')
                  }
                >
                  <AlertTriangle className="w-[1em] h-[1em] text-amber-400" />
                </AppTooltip>
              )}
            </div>
            {capacity.scanned ? (
              <>
                <div className="text-sm font-bold text-foreground-primary">
                  {capacity.childTenantCount} / {capacity.childBeds}{' '}
                  <span className="text-[0.6875rem] font-normal text-foreground-muted">
                    {t('properties.capabilities.beds')}
                  </span>
                </div>
                <div className="text-[0.6875rem] text-foreground-muted">
                  {t('properties.capabilities.sandboxLimit', { count: capacity.childTenantCount, limit: capacity.childSandboxLimit })}
                </div>
              </>
            ) : (
              <div className="text-[0.6875rem] text-foreground-muted italic">
                {t('properties.capabilities.visitToScan')}
              </div>
            )}
          </div>

          {/* Grounds & Location Context */}
          <div className="bg-panel-inset border border-border-divider rounded-md p-[0.5rem]">
            <div className="flex items-center gap-[0.25rem] text-[0.6875rem] text-foreground-muted mb-[0.2rem]">
              {house.exteriorKind === 'city_residence' ? (
                <Building2 className="w-[0.95em] h-[0.95em] text-accent" />
              ) : (
                <Trees className="w-[0.95em] h-[0.95em] text-accent" />
              )}
              <span>{t('properties.capabilities.grounds')}</span>
            </div>
            <div className="text-xs font-semibold text-foreground-primary truncate">
              {exteriorLabelMap[house.exteriorKind]}
            </div>
            <div className="text-[0.6875rem] text-foreground-muted truncate">
              {cityContext.settlementName
                ? cityContext.holdName && cityContext.holdName !== cityContext.settlementName
                  ? `${cityContext.settlementName} · ${cityContext.holdName}`
                  : cityContext.settlementName
                : cityContext.holdName || house.pluginName || '—'}
            </div>
          </div>
        </div>
        )}

        {/* Child Support Markers Summary */}
        {showMarkers && (
        <div>
          <div className="flex items-center justify-between mb-[0.3rem]">
            <span className="text-[0.6875rem] font-semibold uppercase tracking-wider text-foreground-muted">
              {t('properties.capabilities.childMarkersTitle')}
            </span>
            {childMarkers.customChestName && (
              <span className="text-[0.6875rem] text-accent-bright">
                {t('properties.capabilities.boundChest', { name: childMarkers.customChestName })}
              </span>
            )}
          </div>
          <div className="flex flex-wrap gap-[0.3rem]">
            {markerRows.map((m) => (
              <span
                key={m.key}
                className={`inline-flex items-center gap-[0.25rem] text-[0.6875rem] px-[0.45rem] py-[0.125rem] rounded-sm border ${MARKER_BADGE_STYLES[m.status]}`}
              >
                {m.status !== 'missing' && <CheckCircle2 className="w-[0.85em] h-[0.85em]" />}
                <span>{m.label}</span>
                {m.status === 'custom' && (
                  <span className="text-[0.6rem] uppercase opacity-80">
                    ({t('properties.markers.customTag')})
                  </span>
                )}
              </span>
            ))}
          </div>
        </div>
        )}

        {/* Multi-Cell Wings */}
        {showCells && house.cells.length > 0 && (
          <div>
            <div className="flex items-center gap-[0.3rem] text-[0.6875rem] font-semibold uppercase tracking-wider text-foreground-muted mb-[0.3rem]">
              <Layers className="w-[0.95em] h-[0.95em] text-accent" />
              <span>
                {t('properties.capabilities.cellsTitle', { count: house.cells.length })}
              </span>
            </div>
            <div className="flex flex-wrap gap-[0.35rem]">
              {house.cells.map((cell) => (
                <div
                  key={cell.cellId}
                  className="inline-flex items-center gap-[0.35rem] bg-panel-inset border border-border-divider rounded px-[0.5rem] py-[0.2rem] text-[0.6875rem]"
                >
                  <span className="text-foreground-primary font-medium">{cell.name || cell.cellId}</span>
                  {cell.isAnchor && (
                    <span className="text-[0.625rem] px-[0.3rem] rounded bg-accent-soft text-accent-bright">
                      {t('properties.capabilities.anchorTag')}
                    </span>
                  )}
                  {cell.isLoaded && (cell.adultDoubleBeds > 0 || cell.adultSingleBeds > 0 || cell.childBeds > 0) && (
                    <span className="text-foreground-muted">
                      (
                      {t('properties.capacity.bedsShort', {
                        adults: cell.adultDoubleBeds * 2 + cell.adultSingleBeds,
                        children: cell.childBeds,
                      })}
                      )
                    </span>
                  )}
                  {cell.isManuallyLinked && (
                    <AppTooltip content={t('properties.capabilities.unlinkCellTooltip')}>
                      <button
                        onClick={() => unlinkCellFromHouse(house.houseId, cell.cellId)}
                        className="text-status-danger/80 hover:text-status-danger cursor-pointer"
                      >
                        <Unlink className="w-[0.9em] h-[0.9em]" />
                      </button>
                    </AppTooltip>
                  )}
                </div>
              ))}
            </div>
          </div>
        )}

        {/* Crafting & Amenities */}
        {showCells && house.amenities.length > 0 && (
          <div>
            <div className="flex items-center gap-[0.3rem] text-[0.6875rem] font-semibold uppercase tracking-wider text-foreground-muted mb-[0.3rem]">
              <Hammer className="w-[0.95em] h-[0.95em] text-accent" />
              <span>{t('properties.capabilities.amenitiesTitle')}</span>
            </div>
            <div className="flex flex-wrap gap-[0.3rem]">
              {house.amenities.map((a) => (
                <span
                  key={a}
                  className="text-[0.6875rem] px-[0.45rem] py-[0.125rem] rounded bg-panel-inset border border-border-divider text-foreground-secondary"
                >
                  {amenityLabels[a] ?? a}
                </span>
              ))}
            </div>
          </div>
        )}

        {/* Nearby City POIs (Milestone 3 populates this dynamically; hidden when empty) */}
        {showCells && cityContext.isInCityOrTown && cityContext.pois.length > 0 && (
          <div>
            <div className="flex items-center gap-[0.3rem] text-[0.6875rem] font-semibold uppercase tracking-wider text-foreground-muted mb-[0.3rem]">
              <MapPin className="w-[0.95em] h-[0.95em] text-accent" />
              <span>
                {t('properties.capabilities.cityPoisTitle', { city: cityContext.settlementName })}
              </span>
            </div>
            <div className="flex flex-wrap gap-[0.3rem]">
              {cityContext.pois.map((poi, idx) => (
                <span
                  key={`${poi.markerId}-${idx}`}
                  className="inline-flex items-center gap-[0.25rem] text-[0.6875rem] px-[0.45rem] py-[0.15rem] rounded bg-panel-inset border border-border-divider text-foreground-secondary"
                >
                  {poi.isCurated && <Sparkles className="w-[0.8em] h-[0.8em] text-accent" />}
                  <span className="text-foreground-primary font-medium">{poi.name}</span>
                  <span className="text-[0.625rem] text-foreground-muted">
                    ({poiCategoryLabels[poi.category] ?? poi.category})
                  </span>
                </span>
              ))}
            </div>
          </div>
        )}
      </div>
    </SectionCard>
  )
}
