import React, { useEffect, useState } from 'react'
import {
  Pencil,
  Check,
  X,
  Navigation,
  Users,
  Crosshair,
  RefreshCw,
  Link2,
  ArrowRightLeft,
  Trash2,
  AlertTriangle,
} from 'lucide-react'
import { useTranslation } from '../../i18n'
import { usePropertyStore } from '../../store/usePropertyStore'
import { useWindowLayout } from '../layout/WindowLayoutContext'
import { AppTooltip } from '../shared/AppTooltip'
import { RadialGauge } from '../shared/RadialGauge'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { getChildMarkerReadiness } from '../../utils/propertyMetrics'
import { PropertyCapabilitiesSection } from './PropertyCapabilitiesSection'
import { PropertyShopsSection } from './PropertyShopsSection'
import { PropertyTenantsSection } from './PropertyTenantsSection'
import { CustomChildMarkersSection } from './CustomChildMarkersSection'
import { AssignFamilyModal } from './AssignFamilyModal'
import { EvacuateHouseModal } from './EvacuateHouseModal'
import {
  AssignableFamilyUnit,
  PlayerLocationContext,
  PlayerPropertyItem,
  PropertyFamilyUnit,
} from '../../types/property'

interface PropertyDetailPanelProps {
  house: PlayerPropertyItem
  allHouses: PlayerPropertyItem[]
  currentLocation: PlayerLocationContext
  assignableUnits: AssignableFamilyUnit[]
}

type PropertySubTab = 'residents' | 'markers' | 'cells'

export const PropertyDetailPanel: React.FC<PropertyDetailPanelProps> = ({
  house,
  allHouses,
  currentLocation,
  assignableUnits,
}) => {
  const { t } = useTranslation()
  const { isNarrow } = useWindowLayout()
  const renameHouse = usePropertyStore((s) => s.renameHouse)
  const teleportToHouse = usePropertyStore((s) => s.teleportToHouse)
  const summonHouseTenants = usePropertyStore((s) => s.summonHouseTenants)
  const moveHouseMarkerToPlayer = usePropertyStore((s) => s.moveHouseMarkerToPlayer)
  const rescanHouse = usePropertyStore((s) => s.rescanHouse)
  const linkCurrentCellToHouse = usePropertyStore((s) => s.linkCurrentCellToHouse)
  const unregisterHouse = usePropertyStore((s) => s.unregisterHouse)
  const evacuateHouse = usePropertyStore((s) => s.evacuateHouse)
  const assignTenantToHouse = usePropertyStore((s) => s.assignTenantToHouse)

  const [activeTab, setActiveTab] = useState<PropertySubTab>('residents')
  const [isRenaming, setIsRenaming] = useState(false)
  const [draftName, setDraftName] = useState(house.customName || house.displayName)
  const [showAssignModal, setShowAssignModal] = useState(false)
  const [showEvacuateModal, setShowEvacuateModal] = useState(false)
  const [movingUnit, setMovingUnit] = useState<PropertyFamilyUnit | null>(null)
  const [confirmUnregister, setConfirmUnregister] = useState(false)

  useEffect(() => {
    setIsRenaming(false)
    setDraftName(house.customName || house.displayName)
    setConfirmUnregister(false)
  }, [house.houseId, house.customName, house.displayName])

  const totalTenants = house.capacity.adultTenantCount + house.capacity.childTenantCount
  const canLinkCurrentCell =
    currentLocation.isInterior &&
    Boolean(currentLocation.cellId) &&
    currentLocation.existingRegisteredHouseId !== house.houseId &&
    !house.cells.some((c) => c.cellId === currentLocation.cellId)

  const handleSaveRename = () => {
    renameHouse(house.houseId, draftName.trim())
    setIsRenaming(false)
  }

  const {
    ready: readyMarkers,
    total: totalMarkers,
    percent: markerPercent,
  } = getChildMarkerReadiness(house.childMarkers)

  const readinessLabelMap: Record<PlayerPropertyItem['childReadiness'], string> = {
    full_hearthfire: t('properties.readiness.fullHearthfire'),
    custom_configured: t('properties.readiness.customConfigured'),
    partial_beds_only: t('properties.readiness.partialBedsOnly'),
    basic_sandbox_only: t('properties.readiness.basicSandboxOnly'),
  }

  const readinessTone =
    house.childReadiness === 'full_hearthfire'
      ? 'bg-status-success-soft text-status-success border-status-success/40'
      : house.childReadiness === 'custom_configured'
        ? 'bg-accent-soft text-accent-bright border-border-strong'
        : house.childReadiness === 'partial_beds_only'
          ? 'bg-status-warning-soft text-status-warning border-status-warning/40'
          : 'bg-panel-inset text-foreground-muted border-border-divider'

  const adultPips = Math.min(8, Math.max(house.capacity.adultSleepSlots, house.capacity.adultTenantCount))

  return (
    <div
      className={
        isNarrow
          ? 'min-w-0 flex flex-col gap-[0.75rem] pb-[1rem]'
          : 'flex-1 min-w-0 min-h-0 h-full overflow-y-auto pr-[0.25rem] pb-[1rem] flex flex-col gap-[0.75rem]'
      }
    >
      {/* Stacked 2-Line Header + Visual Infographic Strip + Internal Tabs */}
      <div className="space-y-[0.75rem]">
        {/* Line 1: Full Uncrushed Property Title */}
        <div className="flex items-center justify-between gap-[0.5rem] flex-wrap">
          <div className="flex items-center gap-[0.5rem] flex-wrap min-w-0">
            {isRenaming ? (
              <div className="flex items-center gap-[0.35rem]">
                <input
                  type="text"
                  value={draftName}
                  onChange={(e) => setDraftName(e.target.value)}
                  onKeyDown={(e) => {
                    if (e.key === 'Enter') handleSaveRename()
                    if (e.key === 'Escape') setIsRenaming(false)
                  }}
                  placeholder={house.nativeName}
                  autoFocus
                  className="h-[1.875rem] px-[0.5rem] rounded-sm bg-panel-inset border border-border-accent text-sm font-semibold text-foreground-primary focus:outline-none w-[16rem]"
                />
                <AppTooltip content={t('properties.common.save')}>
                  <button
                    type="button"
                    onClick={handleSaveRename}
                    className="p-[0.3rem] rounded-sm bg-accent-soft text-accent-bright border border-border-accent cursor-pointer"
                    aria-label={t('properties.common.save')}
                  >
                    <Check className="w-[1em] h-[1em]" />
                  </button>
                </AppTooltip>
                <AppTooltip content={t('properties.common.cancel')}>
                  <button
                    type="button"
                    onClick={() => setIsRenaming(false)}
                    className="p-[0.3rem] rounded-sm bg-panel-inset text-foreground-muted border border-border-subtle cursor-pointer"
                    aria-label={t('properties.common.cancel')}
                  >
                    <X className="w-[1em] h-[1em]" />
                  </button>
                </AppTooltip>
              </div>
            ) : (
              <>
                <h2 className="rpg-title text-base text-accent-bright">{house.displayName}</h2>
                <AppTooltip content={t('properties.detail.renameTooltip')}>
                  <button
                    type="button"
                    onClick={() => {
                      setDraftName(house.customName || house.displayName)
                      setIsRenaming(true)
                    }}
                    className="p-[0.2rem] rounded-sm text-foreground-muted hover:text-accent-bright hover:bg-accent-faint cursor-pointer"
                    aria-label={t('properties.detail.renameTooltip')}
                  >
                    <Pencil className="w-[0.875em] h-[0.875em]" />
                  </button>
                </AppTooltip>
                <span className="text-xs text-foreground-secondary">
                  {house.cityContext.settlementName || house.cityContext.holdName}
                </span>
                {house.isCustomRegistered && (
                  <span className="text-[0.625rem] uppercase tracking-wider font-semibold px-[0.375rem] py-[0.0625rem] rounded-sm bg-accent-soft text-accent-bright border border-border-subtle">
                    {house.isCellKeyed
                      ? t('properties.detail.customCellBadge')
                      : t('properties.detail.customLocBadge')}
                  </span>
                )}
                <TechnicalBadge formId={house.houseId} pluginName={house.pluginName} />
              </>
            )}
          </div>

          <span
            className={`text-[0.6875rem] font-semibold uppercase tracking-wider px-[0.5rem] py-[0.125rem] rounded-sm border shrink-0 ${readinessTone}`}
          >
            {readinessLabelMap[house.childReadiness]}
          </span>
        </div>

        {/* Line 2: Clean Wrapping Action Bar */}
        <div className="flex flex-wrap items-center gap-[0.375rem]">
          <button
            type="button"
            disabled={house.isMissingMarker || house.isMissingForm}
            onClick={() => teleportToHouse(house.houseId)}
            className="inline-flex items-center gap-[0.3125rem] px-[0.6875rem] py-[0.3125rem] rounded-sm text-xs font-semibold bg-accent text-foreground-onAccent hover:bg-accent-bright border border-border-accent shadow-glow disabled:opacity-40 disabled:cursor-not-allowed cursor-pointer transition-colors"
          >
            <Navigation className="w-[0.95em] h-[0.95em]" />
            <span>{t('properties.detail.teleport')}</span>
          </button>

          <AppTooltip
            content={t('properties.detail.summonTooltip')}
          >
            <span className="inline-flex">
              <button
                type="button"
                disabled={totalTenants === 0 || house.isMissingMarker}
                onClick={() => summonHouseTenants(house.houseId)}
                className="inline-flex items-center gap-[0.3125rem] px-[0.625rem] py-[0.3125rem] rounded-sm text-xs font-semibold bg-panel hover:bg-accent-faint hover:border-border-accent hover:text-accent-bright text-foreground-primary border border-border-subtle disabled:opacity-40 disabled:cursor-not-allowed cursor-pointer transition-colors"
              >
                <Users className="w-[0.95em] h-[0.95em] text-accent" />
                <span>{t('properties.detail.summonTenants')}</span>
              </button>
            </span>
          </AppTooltip>

          <AppTooltip
            content={t('properties.detail.moveMarkerTooltip')}
          >
            <span className="inline-flex">
              <button
                type="button"
                disabled={!currentLocation.canRegisterHere}
                onClick={() => moveHouseMarkerToPlayer(house.houseId)}
                className="inline-flex items-center gap-[0.3125rem] px-[0.5625rem] py-[0.3125rem] rounded-sm text-xs bg-panel hover:bg-accent-faint hover:border-border-accent hover:text-accent-bright text-foreground-secondary border border-border-subtle disabled:opacity-40 disabled:cursor-not-allowed cursor-pointer transition-colors"
              >
                <Crosshair className="w-[0.95em] h-[0.95em]" />
                <span>{t('properties.detail.moveMarker')}</span>
              </button>
            </span>
          </AppTooltip>

          <AppTooltip
            content={t('properties.banner.rescanTooltip')}
          >
            <button
              type="button"
              onClick={() => rescanHouse(house.houseId)}
              className="inline-flex items-center gap-[0.3125rem] px-[0.5625rem] py-[0.3125rem] rounded-sm text-xs bg-panel hover:bg-accent-faint hover:border-border-accent hover:text-accent-bright text-foreground-secondary border border-border-subtle cursor-pointer transition-colors"
            >
              <RefreshCw className="w-[0.95em] h-[0.95em]" />
              <span>{t('properties.banner.rescan')}</span>
            </button>
          </AppTooltip>

          {canLinkCurrentCell && (
            <AppTooltip
              content={t('properties.detail.linkCellTooltip', { cell: currentLocation.cellName || currentLocation.cellId })}
            >
              <button
                type="button"
                onClick={() => linkCurrentCellToHouse(house.houseId)}
                className="inline-flex items-center gap-[0.3125rem] px-[0.5625rem] py-[0.3125rem] rounded-sm text-xs bg-panel hover:bg-accent-faint hover:border-border-accent text-foreground-primary border border-border-subtle cursor-pointer transition-colors"
              >
                <Link2 className="w-[0.95em] h-[0.95em] text-accent" />
                <span>{t('properties.detail.linkCell')}</span>
              </button>
            </AppTooltip>
          )}

          {totalTenants > 0 && allHouses.length > 1 && (
            <button
              type="button"
              onClick={() => setShowEvacuateModal(true)}
              className="inline-flex items-center gap-[0.3125rem] px-[0.5625rem] py-[0.3125rem] rounded-sm text-xs bg-panel hover:bg-accent-faint hover:border-border-accent text-foreground-primary border border-border-subtle cursor-pointer transition-colors"
            >
              <ArrowRightLeft className="w-[0.95em] h-[0.95em] text-accent" />
              <span>{t('properties.detail.moveAll')}</span>
            </button>
          )}

          {confirmUnregister ? (
            <div className="inline-flex items-center gap-[0.25rem]">
              <button
                type="button"
                onClick={() => {
                  unregisterHouse(house.houseId)
                  setConfirmUnregister(false)
                }}
                className="px-[0.5625rem] py-[0.3125rem] rounded-sm text-xs font-semibold bg-status-danger text-foreground-primary cursor-pointer"
              >
                {t('properties.detail.confirmUnregister')}
              </button>
              <button
                type="button"
                onClick={() => setConfirmUnregister(false)}
                className="px-[0.45rem] py-[0.3125rem] rounded-sm text-xs bg-panel-inset text-foreground-muted border border-border-subtle cursor-pointer"
              >
                {t('properties.common.cancel')}
              </button>
            </div>
          ) : (
            <AppTooltip
              content={
                house.canUnregister
                  ? t('properties.detail.unregisterTooltip')
                  : t('properties.detail.unregisterBlockedTooltip')
              }
            >
              <button
                type="button"
                disabled={!house.canUnregister}
                onClick={() => house.canUnregister && setConfirmUnregister(true)}
                className={`inline-flex items-center gap-[0.3125rem] px-[0.5625rem] py-[0.3125rem] rounded-sm text-xs border transition-colors ${
                  house.canUnregister
                    ? 'bg-status-danger-soft hover:bg-status-danger hover:text-foreground-primary text-status-danger border-status-danger/40 cursor-pointer'
                    : 'bg-panel-inset text-foreground-muted border-border-divider opacity-45 cursor-not-allowed'
                }`}
              >
                <Trash2 className="w-[0.95em] h-[0.95em]" />
                <span>{t('properties.detail.unregister')}</span>
              </button>
            </AppTooltip>
          )}
        </div>

        {(house.isMissingForm || house.isMissingMarker) && (
          <div className="flex items-start gap-[0.5rem] rounded-sm bg-status-warning-soft border border-status-warning/40 px-[0.625rem] py-[0.5rem] text-xs text-status-warning">
            <AlertTriangle className="w-[1.1em] h-[1.1em] shrink-0 mt-[0.1rem]" />
            <div>
              {house.isMissingForm
                ? t('properties.detail.missingModWarning')
                : t('properties.detail.missingMarkerWarning')}
            </div>
          </div>
        )}

        {/* Visual Capacity & Readiness Infographic Row */}
        <div className="cq-prop-gauges">
          <div className="obs-plate p-[0.625rem] flex items-center gap-[0.6875rem]">
            <RadialGauge
              value={markerPercent}
              sizeRem={3.1}
              label={`${readyMarkers}/${totalMarkers}`}
              tone={readyMarkers >= 8 ? 'success' : 'amber'}
            />
            <div className="min-w-0">
              <div className="rpg-label truncate">
                {t('properties.capabilities.childMarkersShort')}
              </div>
              <div className="text-xs font-bold text-foreground-primary mt-[0.125rem]">
                {readyMarkers} / {totalMarkers}
              </div>
              <div className="text-[0.65rem] text-foreground-muted truncate">
                {house.childMarkers.customChestName ||
                  t('properties.markers.sandboxHome')}
              </div>
            </div>
          </div>

          <div className="obs-plate p-[0.625rem] flex flex-col justify-center gap-[0.3125rem]">
            <div className="rpg-label">
              {t('properties.capabilities.bedsAndOccupancy')}
            </div>
            {house.capacity.scanned ? (
              <>
                <div className="flex items-center justify-between text-xs gap-[0.375rem]">
                  <span className="text-foreground-secondary">
                    {t('properties.capabilities.adultsLabel')}
                  </span>
                  <div className="flex items-center gap-[0.2rem]">
                    {Array.from({ length: adultPips }).map((_, idx) => (
                      <span
                        key={idx}
                        className={`w-[0.625rem] h-[0.3125rem] rounded-sm ${
                          idx < house.capacity.adultTenantCount
                            ? house.capacity.adultsOverCapacity
                              ? 'bg-status-warning'
                              : 'bg-accent-bright'
                            : 'bg-panel-inset border border-border-divider'
                        }`}
                      />
                    ))}
                    <strong className="rpg-num ml-[0.25rem] text-foreground-primary">
                      {house.capacity.adultTenantCount}/{house.capacity.adultSleepSlots}
                    </strong>
                  </div>
                </div>
                <div className="flex items-center justify-between text-xs">
                  <span
                    className={
                      house.capacity.childrenOverBedCapacity
                        ? 'text-status-warning'
                        : 'text-foreground-secondary'
                    }
                  >
                    {t('properties.capabilities.childrenLabel')}
                  </span>
                  <strong
                    className={`rpg-num ${
                      house.capacity.childrenOverBedCapacity
                        ? 'text-status-warning'
                        : 'text-foreground-primary'
                    }`}
                  >
                    {house.capacity.childTenantCount}/{house.capacity.childBeds}
                  </strong>
                </div>
              </>
            ) : (
              <div className="text-[0.6875rem] text-foreground-muted italic">
                {t('properties.capabilities.visitToScan')}
              </div>
            )}
          </div>

          <div className="obs-plate p-[0.625rem] flex flex-col justify-center gap-[0.25rem]">
            <div className="rpg-label">
              {t('properties.capabilities.sceneSlotsTitle')}
            </div>
            <div className="text-xs font-bold text-foreground-primary">
              {house.capacity.childTenantCount}{' '}
              <span className="font-normal text-foreground-muted">
                / {house.capacity.childSandboxLimit}
              </span>
            </div>
            <div className="w-full h-[0.3125rem] rounded-full bg-panel-inset overflow-hidden">
              <div
                style={{
                  width: `${Math.min(
                    100,
                    (house.capacity.childTenantCount / Math.max(1, house.capacity.childSandboxLimit)) *
                      100,
                  )}%`,
                }}
                className="h-full bg-status-success"
              />
            </div>
          </div>
        </div>

        {/* Internal 3-Tab Strip */}
        <div className="flex flex-wrap items-center gap-x-[0.5rem] gap-y-[0.125rem] border-b border-border-divider">
          <button
            type="button"
            onClick={() => setActiveTab('residents')}
            className={`rpg-sub-tab ${activeTab === 'residents' ? 'is-active' : ''}`}
          >
            {t('properties.tabs.residentsAndShops')} (
            {totalTenants})
          </button>
          <button
            type="button"
            onClick={() => setActiveTab('markers')}
            className={`rpg-sub-tab ${activeTab === 'markers' ? 'is-active' : ''}`}
          >
            {t('properties.tabs.bedsAndMarkers')} ({readyMarkers}/
            {totalMarkers})
          </button>
          <button
            type="button"
            onClick={() => setActiveTab('cells')}
            className={`rpg-sub-tab ${activeTab === 'cells' ? 'is-active' : ''}`}
          >
            {t('properties.tabs.cellsAndDetails')} (
            {house.cells.length})
          </button>
        </div>
      </div>

      {/* Tab Body */}
      <div className="space-y-[0.75rem]">
        {activeTab === 'residents' && (
          <>
            <PropertyTenantsSection
              house={house}
              allHouses={allHouses}
              onOpenAssignModal={() => setShowAssignModal(true)}
              onMoveFamilyUnit={(unit) => setMovingUnit(unit)}
            />
            <PropertyShopsSection house={house} />
          </>
        )}

        {activeTab === 'markers' && (
          <>
            <PropertyCapabilitiesSection house={house} sectionFilter="markers" />
            <CustomChildMarkersSection house={house} currentLocation={currentLocation} />
          </>
        )}

        {activeTab === 'cells' && (
          <PropertyCapabilitiesSection house={house} sectionFilter="cells" />
        )}
      </div>

      {/* Modals */}
      {showAssignModal && (
        <AssignFamilyModal
          targetHouse={house}
          assignableUnits={assignableUnits}
          onClose={() => setShowAssignModal(false)}
        />
      )}

      {showEvacuateModal && (
        <EvacuateHouseModal
          sourceHouse={house}
          allHouses={allHouses}
          onConfirm={(targetId) => evacuateHouse(house.houseId, targetId)}
          onClose={() => setShowEvacuateModal(false)}
        />
      )}

      {movingUnit && (
        <EvacuateHouseModal
          sourceHouse={house}
          allHouses={allHouses}
          singleFamilyUnit={movingUnit}
          onConfirm={(targetId) => {
            const anchorId = movingUnit.spouseId || movingUnit.children[0]?.childId
            if (anchorId) {
              assignTenantToHouse(anchorId, targetId, 'stay_at_home')
            }
          }}
          onClose={() => setMovingUnit(null)}
        />
      )}
    </div>
  )
}
