import React from 'react'
import { useMarasStore } from '@/store/useMarasStore'
import { usePropertyStore } from '@/store/usePropertyStore'
import { PLAYER_FORM_ID } from '@/data/mockData'
import { isActorChild } from '@/utils/childUtils'
import { areSameFormId } from '@/utils/statusAvailability'
import { getChildMarkerReadiness } from '@/utils/propertyMetrics'
import { AmberRule } from '@/components/shared/AmberRule'
import { RadialGauge } from '@/components/shared/RadialGauge'
import { AppTooltip } from '@/components/shared/AppTooltip'
import {
  Home,
  Baby,
  ArrowRight,
  KeyRound,
  Store,
  AlertTriangle,
  Users,
  BedDouble,
} from 'lucide-react'
import { useTranslation } from '@/i18n'

export const HouseholdSnapshot: React.FC = () => {
  const { t, tp } = useTranslation()
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const childrenMap = useMarasStore((s) => s.children)
  const playerHomes = useMarasStore((s) => s.playerHomes)
  const setActiveTab = useMarasStore((s) => s.setActiveTab)
  const setActiveSubSection = useMarasStore((s) => s.setActiveSubSection)
  const propertyData = usePropertyStore((s) => s.data)
  const setSelectedHouseId = usePropertyStore((s) => s.setSelectedHouseId)
  const setPropertySubTab = usePropertyStore((s) => s.setActiveSubTab)

  const allHouseholdChildren = Array.from(childrenMap.values()).filter((c) =>
    isActorChild(c, PLAYER_FORM_ID),
  )

  const hasHouseWarning = (h: NonNullable<typeof propertyData>['playerHouses'][number]) =>
    h.isMissingForm ||
    h.isMissingMarker ||
    h.capacity.adultsOverCapacity ||
    h.capacity.childrenOverBedCapacity

  // Sort: warnings first -> occupied (most residents first) -> vacant (alphabetical)
  const richHouses = [...(propertyData?.playerHouses ?? [])].sort((a, b) => {
    const warnA = hasHouseWarning(a) ? 1 : 0
    const warnB = hasHouseWarning(b) ? 1 : 0
    if (warnA !== warnB) return warnB - warnA

    const occA = a.capacity.adultTenantCount + a.capacity.childTenantCount
    const occB = b.capacity.adultTenantCount + b.capacity.childTenantCount
    if (occA !== occB) return occB - occA

    return a.displayName.localeCompare(b.displayName)
  })

  const sharedHomes = propertyData?.sharedHomes ?? []

  // Aggregate estate metrics across ALL registered houses (O(1) display for 1 or 50 houses)
  let occupiedCount = 0
  let totalAdultTenants = 0
  let totalAdultSlots = 0
  let totalChildTenants = 0
  let totalChildBeds = 0
  let warningCount = 0
  let anyAdultsOver = false
  let anyChildrenOver = false
  const housedChildIds: string[] = []

  for (const house of richHouses) {
    const isOccupied = house.familyUnits.length > 0 || house.visitingAdultChildren.length > 0
    if (isOccupied) occupiedCount++
    totalAdultTenants += house.capacity.adultTenantCount
    totalAdultSlots += house.capacity.adultSleepSlots
    totalChildTenants += house.capacity.childTenantCount
    totalChildBeds += house.capacity.childBeds
    if (house.capacity.adultsOverCapacity) anyAdultsOver = true
    if (house.capacity.childrenOverBedCapacity) anyChildrenOver = true
    if (hasHouseWarning(house)) warningCount++

    for (const unit of house.familyUnits) {
      for (const ch of unit.children) housedChildIds.push(ch.childId)
    }
    for (const vis of house.visitingAdultChildren) {
      housedChildIds.push(vis.childId)
    }
  }

  // Only children truly NOT housed in a registered player property
  const offEstateChildren = allHouseholdChildren.filter(
    (c) => !housedChildIds.some((hid) => areSameFormId(hid, c.childId)),
  )

  const openHouseInProperties = (houseId?: string) => {
    setPropertySubTab('player')
    if (houseId) setSelectedHouseId(houseId)
    setActiveTab('household')
    setActiveSubSection('properties')
  }

  const openSharedHomes = () => {
    setPropertySubTab('shared')
    setActiveTab('household')
    setActiveSubSection('properties')
  }

  const openChildrenPage = () => {
    setActiveTab('household')
    setActiveSubSection('children')
  }

  const resolveChildDisplayName = (childId: string, fallbackName?: string) => {
    const npc = npcProfiles.get(childId)
    if (npc?.name && !npc.name.startsWith('NPC_')) return npc.name
    if (fallbackName && !fallbackName.startsWith('NPC_')) return fallbackName
    return npc?.name || fallbackName || childId
  }

  const formatResidentsSummary = (house: NonNullable<typeof propertyData>['playerHouses'][number]) => {
    const adultNames: string[] = []
    const childNames: string[] = []

    for (const unit of house.familyUnits) {
      if (unit.spouseName) adultNames.push(unit.spouseName)
      for (const ch of unit.children) {
        childNames.push(resolveChildDisplayName(ch.childId, ch.name))
      }
    }
    for (const vis of house.visitingAdultChildren) {
      if (vis.name) childNames.push(vis.name)
    }

    if (adultNames.length === 0 && childNames.length === 0) {
      return { text: t('overview.household.vacant'), isVacant: true, tooltip: '' }
    }

    const parts: string[] = []
    if (adultNames.length > 0) parts.push(adultNames.join(', '))
    if (childNames.length > 0) {
      parts.push(
        childNames.length <= 3
          ? childNames.join(', ')
          : tp('overview.household.childrenShort', childNames.length),
      )
    }

    const fullTooltip = [...adultNames, ...childNames].join(', ')
    return { text: parts.join(' · '), isVacant: false, tooltip: fullTooltip }
  }

  const totalHomesCount = richHouses.length > 0 ? richHouses.length : playerHomes.length

  return (
    <section className="space-y-[0.625rem]">
      <div className="flex items-center justify-between gap-[0.5rem]">
        <h3 className="rpg-title text-xs text-accent">
          {t('layout.nav.household')}
          {totalHomesCount > 0 && (
            <span className="text-foreground-muted font-normal ml-[0.375rem]">
              ({totalHomesCount})
            </span>
          )}
        </h3>
        <button
          type="button"
          onClick={() => openHouseInProperties()}
          className="text-xs font-semibold text-foreground-secondary hover:text-accent-bright inline-flex items-center gap-[0.25rem] cursor-pointer transition-colors"
        >
          <span>{t('layout.subNav.household.properties')}</span>
          <ArrowRight className="w-[0.875em] h-[0.875em]" />
        </button>
      </div>
      <AmberRule variant="left" />

      <div className="obs-plate overflow-hidden flex flex-col">
        {/* Top Aggregate Telemetry Strip (always 1 compact bar whether 1 house or 20+ full houses) */}
        {richHouses.length > 0 && (
          <div className="px-[0.75rem] py-[0.5rem] bg-panel-inset/65 border-b border-border-divider flex items-center justify-between gap-[0.5rem] flex-wrap text-[0.6875rem]">
            <div className="flex items-center gap-[0.75rem] flex-wrap">
              <span className="inline-flex items-center gap-[0.3rem] text-foreground-secondary">
                <Home className="w-[0.9em] h-[0.9em] text-accent shrink-0" />
                <strong className="rpg-num text-foreground-primary">
                  {occupiedCount}/{richHouses.length}
                </strong>
                <span className="text-foreground-muted">
                  {t('overview.household.occupiedLabel')}
                </span>
              </span>

              <span
                className={`inline-flex items-center gap-[0.3rem] ${
                  anyAdultsOver ? 'text-status-warning' : 'text-foreground-secondary'
                }`}
              >
                <Users className="w-[0.9em] h-[0.9em] shrink-0" />
                <strong className="rpg-num text-accent-bright">
                  {totalAdultTenants}/{totalAdultSlots}
                </strong>
                <span className="text-foreground-muted">
                  {t('overview.household.adultsLabel')}
                </span>
              </span>

              <span
                className={`inline-flex items-center gap-[0.3rem] ${
                  anyChildrenOver ? 'text-status-warning' : 'text-foreground-secondary'
                }`}
              >
                <BedDouble className="w-[0.9em] h-[0.9em] shrink-0" />
                <strong className="rpg-num text-foreground-primary">
                  {totalChildTenants}/{totalChildBeds}
                </strong>
                <span className="text-foreground-muted">
                  {t('overview.household.childrenLabel')}
                </span>
              </span>
            </div>

            {warningCount > 0 && (
              <span className="inline-flex items-center gap-[0.25rem] px-[0.4375rem] py-[0.0625rem] rounded-sm bg-status-warning/15 border border-status-warning/40 text-status-warning font-semibold">
                <AlertTriangle className="w-[0.85em] h-[0.85em] shrink-0" />
                <span>{tp('overview.household.alertsCount', warningCount)}</span>
              </span>
            )}
          </div>
        )}

        {/* Bounded Scrollable Estate Ledger (scales identically from 1 to 20+ full houses without blowing up page height) */}
        {richHouses.length > 0 ? (
          <div className="max-h-[14rem] overflow-y-auto divide-y divide-border-divider/70">
            {richHouses.map((house) => {
              const { ready, total, percent } = getChildMarkerReadiness(house.childMarkers)
              const warn = hasHouseWarning(house)
              const residents = formatResidentsSummary(house)
              const location = house.cityContext.settlementName || house.cityContext.holdName

              return (
                <div
                  key={house.houseId}
                  onClick={() => openHouseInProperties(house.houseId)}
                  role="button"
                  tabIndex={0}
                  onKeyDown={(e) => {
                    if (e.key === 'Enter' || e.key === ' ') {
                      e.preventDefault()
                      openHouseInProperties(house.houseId)
                    }
                  }}
                  className="w-full text-left px-[0.75rem] py-[0.5rem] flex items-center gap-[0.6875rem] hover:bg-accent-faint transition-colors cursor-pointer group"
                >
                  <RadialGauge
                    value={percent}
                    sizeRem={2.125}
                    label={`${ready}/${total}`}
                    tone={warn ? 'amber' : ready >= 8 ? 'success' : 'amber'}
                  />

                  <div className="flex-1 min-w-0">
                    <div className="flex items-center gap-[0.375rem] min-w-0">
                      <span className="font-semibold text-xs text-foreground-primary group-hover:text-accent-bright truncate transition-colors">
                        {house.displayName}
                      </span>
                      {location && (
                        <span className="text-[0.6875rem] text-foreground-muted truncate shrink-0">
                          · {location}
                        </span>
                      )}
                      {warn && (
                        <AlertTriangle className="w-[0.8em] h-[0.8em] text-status-warning shrink-0" />
                      )}
                    </div>
                    <AppTooltip content={residents.tooltip || undefined}>
                      <div
                        className={`text-[0.6875rem] truncate mt-[0.1rem] ${
                          residents.isVacant
                            ? 'text-foreground-muted italic'
                            : 'text-foreground-secondary'
                        }`}
                      >
                        {residents.text}
                      </div>
                    </AppTooltip>
                  </div>

                  <div className="shrink-0 flex items-center gap-[0.5rem] text-[0.6875rem]">
                    <div className="text-right leading-tight">
                      <div
                        className={`rpg-num ${
                          house.capacity.adultsOverCapacity
                            ? 'text-status-warning'
                            : 'text-foreground-secondary'
                        }`}
                      >
                        {house.capacity.adultTenantCount}/{house.capacity.adultSleepSlots}
                        <span className="text-foreground-muted font-normal ml-[0.15rem]">
                          {t('properties.capacity.adultShort')}
                        </span>
                      </div>
                      <div
                        className={`rpg-num ${
                          house.capacity.childrenOverBedCapacity
                            ? 'text-status-warning'
                            : 'text-foreground-muted'
                        }`}
                      >
                        {house.capacity.childTenantCount}/{house.capacity.childBeds}
                        <span className="font-normal ml-[0.15rem]">
                          {t('properties.capacity.childShort')}
                        </span>
                      </div>
                    </div>

                    {house.shops.combined.length > 0 && (
                      <AppTooltip content={house.shops.combined.join(', ')}>
                        <span className="inline-flex items-center gap-[0.15rem] text-accent-bright rpg-num">
                          <Store className="w-[0.85em] h-[0.85em]" />
                          <span>{house.shops.combined.length}</span>
                        </span>
                      </AppTooltip>
                    )}
                  </div>
                </div>
              )
            })}
          </div>
        ) : playerHomes.length > 0 ? (
          <div className="max-h-[14rem] overflow-y-auto divide-y divide-border-divider/70">
            {playerHomes.map((home) => (
              <button
                key={home.name}
                type="button"
                onClick={() => openHouseInProperties()}
                className="w-full text-left px-[0.75rem] py-[0.5rem] flex items-center justify-between gap-[0.5rem] hover:bg-accent-faint transition-colors cursor-pointer"
              >
                <span className="inline-flex items-center gap-[0.4375rem] text-xs font-semibold text-foreground-primary truncate">
                  <Home className="w-[0.9em] h-[0.9em] text-accent shrink-0" />
                  <span className="truncate">{home.name}</span>
                </span>
                <ArrowRight className="w-[0.85em] h-[0.85em] text-foreground-muted shrink-0" />
              </button>
            ))}
          </div>
        ) : (
          <button
            type="button"
            onClick={() => openHouseInProperties()}
            className="w-full text-left px-[0.75rem] py-[1rem] text-xs text-foreground-muted hover:bg-accent-faint flex items-center justify-between transition-colors cursor-pointer"
          >
            <span>{t('properties.empty.title')}</span>
            <ArrowRight className="w-[0.9rem] h-[0.9rem] text-accent shrink-0" />
          </button>
        )}

        {/* Compact 1-Line Footer Strips (always O(1) height regardless of count) */}
        {(sharedHomes.length > 0 || offEstateChildren.length > 0) && (
          <div className="border-t border-border-divider bg-panel-inset/50 divide-y divide-border-divider/60">
            {sharedHomes.length > 0 && (
              <button
                type="button"
                onClick={openSharedHomes}
                className="w-full text-left px-[0.75rem] py-[0.4375rem] flex items-center justify-between gap-[0.5rem] hover:bg-accent-faint transition-colors cursor-pointer text-[0.6875rem]"
              >
                <div className="flex items-center gap-[0.375rem] min-w-0">
                  <KeyRound className="w-[0.9em] h-[0.9em] text-accent shrink-0" />
                  <span className="font-semibold text-accent shrink-0">
                    {t('properties.tabs.sharedHomes')} (
                    {sharedHomes.length})
                  </span>
                  <span className="text-foreground-muted truncate">
                    · {sharedHomes.map((sh) => sh.name).join(', ')}
                  </span>
                </div>
                <ArrowRight className="w-[0.85em] h-[0.85em] text-accent shrink-0" />
              </button>
            )}

            {offEstateChildren.length > 0 && (
              <button
                type="button"
                onClick={openChildrenPage}
                className="w-full text-left px-[0.75rem] py-[0.4375rem] flex items-center justify-between gap-[0.5rem] hover:bg-accent-faint transition-colors cursor-pointer text-[0.6875rem]"
              >
                <div className="flex items-center gap-[0.375rem] min-w-0">
                  <Baby className="w-[0.9em] h-[0.9em] text-status-rose shrink-0" />
                  <span className="font-semibold text-foreground-primary shrink-0">
                    {t('household.children.offEstateLabel')} (
                    {offEstateChildren.length})
                  </span>
                  <span className="text-foreground-muted truncate">
                    ·{' '}
                    {offEstateChildren
                      .map((c) => resolveChildDisplayName(c.childId, c.name))
                      .join(', ')}
                  </span>
                </div>
                <ArrowRight className="w-[0.85em] h-[0.85em] text-accent shrink-0" />
              </button>
            )}
          </div>
        )}
      </div>
    </section>
  )
}
