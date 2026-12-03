import React, { useMemo } from 'react'
import { useTranslation } from '../../../i18n'
import { useMarasStore } from '../../../store/useMarasStore'
import { usePropertyStore } from '../../../store/usePropertyStore'
import { SectionCard } from '../../shared/SectionCard'
import { SelectInput } from '../../shared/SelectInput'
import { AppTooltip } from '../../shared/AppTooltip'
import { Building2, Home } from 'lucide-react'
import { PLAYER_FORM_ID } from '../../../data/mockData'
import { areSameFormId } from '../../../utils/statusAvailability'
import { TenantScheduleMode } from '../../../types/property'

interface SpouseHousingSectionProps {
  npcId: string
  className?: string
}

export const SpouseHousingSection: React.FC<SpouseHousingSectionProps> = ({
  npcId,
  className = '',
}) => {
  const { t, tp } = useTranslation()
  void tp
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const playerHomes = useMarasStore((s) => s.playerHomes)
  const children = useMarasStore((s) => s.children)
  const updateNPCProfile = useMarasStore((s) => s.updateNPCProfile)
  const propertyData = usePropertyStore((s) => s.data)
  const setTenantScheduleMode = usePropertyStore((s) => s.setTenantScheduleMode)

  const npc = npcProfiles.get(npcId)

  const hasChildrenWithPlayer = Array.from(children.values()).some((c) => {
    if (c.stage === 'unborn' || c.stage === 'training' || c.stage === 'adult') {
      return false
    }
    return (
      (areSameFormId(c.guardianAId, PLAYER_FORM_ID) && areSameFormId(c.guardianBId, npcId)) ||
      (areSameFormId(c.guardianBId, PLAYER_FORM_ID) && areSameFormId(c.guardianAId, npcId))
    )
  })

  const availableHomes = [
    ...(hasChildrenWithPlayer
      ? []
      : [{ value: 'Unset', label: t('npcDetail.spouseHousing.unsetNoHouse') }]),
    ...playerHomes.map((h) => ({
      value: h.name,
      label: h.locationName ? `${h.name} (${h.locationName})` : h.name,
    })),
  ]

  const hasAssignedHome = Boolean(npc?.currentHome && npc.currentHome !== 'Unset')
  const hasOriginalHome = Boolean(npc?.originalHome)

  const propertyUnit = useMemo(() => {
    if (!propertyData) return null
    for (const h of propertyData.playerHouses) {
      const unit = h.familyUnits.find((u) => areSameFormId(u.spouseId, npcId))
      if (unit) return unit
    }
    return null
  }, [propertyData, npcId])

  const isInHomeCity = Boolean(propertyUnit?.isInHomeCity)
  const effectiveScheduleMode: TenantScheduleMode =
    propertyUnit?.scheduleMode ??
    npc?.scheduleMode ??
    (npc?.stayAtHome === false ? 'original_routine' : 'stay_at_home')

  const scheduleOptions: Array<{
    mode: TenantScheduleMode
    label: string
    tooltip: string
  }> = [
    {
      mode: 'stay_at_home',
      label: t('properties.schedule.stay'),
      tooltip: t('properties.schedule.stayTooltip'),
    },
    {
      mode: 'commute_off_work',
      label: t('properties.schedule.commute'),
      tooltip: t('properties.schedule.commuteTooltip'),
    },
    {
      mode: 'original_routine',
      label: t('properties.schedule.original'),
      tooltip: t('properties.schedule.originalTooltip'),
    },
  ]

  return (
    <SectionCard title={t('npcDetail.spouseHousing.title')} icon={Home} className={className}>
      <div className="pt-[0.25rem] space-y-[0.5rem] text-xs">
        <div className="cq-flex-row">
          {/* 1. Assigned Player House Dropdown */}
          <div className="flex-1 min-w-0 space-y-[0.25rem]">
            <label className="text-foreground-muted block text-xs font-medium">
              {t('npcDetail.spouseHousing.assignedPlayerHome')}
            </label>
            <SelectInput
              value={npc?.currentHome || 'Unset'}
              options={availableHomes}
              onChange={(val) =>
                updateNPCProfile(npcId, {
                  currentHome: val === 'Unset' ? undefined : val,
                })
              }
              className="w-full text-xs h-8"
            />
          </div>

          {/* 2. Daily Routine 3-Way Selector (present when home is assigned) */}
          {hasAssignedHome && (
            <div className="flex-1 min-w-0 space-y-[0.25rem]">
              <div className="flex items-center justify-between gap-[0.35rem]">
                <label className="text-foreground-muted block text-xs font-medium">
                  {t('properties.schedule.label')}
                </label>
                {isInHomeCity && (
                  <span className="inline-flex items-center gap-[0.2rem] text-[0.625rem] font-semibold px-[0.35rem] py-[0.05rem] rounded bg-emerald-500/15 text-emerald-300 border border-emerald-500/30">
                    <Building2 className="w-[0.85em] h-[0.85em]" />
                    {t('properties.tenants.homeCityBadge')}
                  </span>
                )}
              </div>
              <div className="flex h-8 w-full items-stretch rounded-md border border-border-subtle bg-panel-inset overflow-hidden">
                {scheduleOptions.map((opt) => {
                  const isActive = effectiveScheduleMode === opt.mode
                  const isDisabled = opt.mode === 'commute_off_work' && !isInHomeCity
                  const tip = isDisabled
                    ? t('properties.schedule.commuteDisabledTooltip')
                    : opt.tooltip
                  return (
                    <AppTooltip key={opt.mode} content={tip}>
                      <button
                        disabled={isDisabled}
                        onClick={() => {
                          if (isDisabled) return
                          setTenantScheduleMode(npcId, opt.mode)
                          updateNPCProfile(
                            npcId,
                            {
                              scheduleMode: opt.mode,
                              stayAtHome: opt.mode !== 'original_routine',
                            },
                            true,
                          )
                        }}
                        className={`flex-1 px-[0.4rem] text-[0.6875rem] font-medium transition-colors border-r last:border-r-0 border-border-divider ${
                          isActive
                            ? 'bg-accent-soft text-accent-bright font-semibold'
                            : isDisabled
                              ? 'text-foreground-muted/45 cursor-not-allowed'
                              : 'text-foreground-secondary hover:bg-interactive-hover cursor-pointer'
                        }`}
                      >
                        {opt.label}
                      </button>
                    </AppTooltip>
                  )
                })}
              </div>
            </div>
          )}

          {/* 3. Original Home (present when original home exists) */}
          {hasOriginalHome && (
            <div className="flex-1 min-w-0 space-y-[0.25rem]">
              <label className="text-foreground-muted block text-xs font-medium">
                {t('npcDetail.spouseHousing.originalHome')}
              </label>
              <div className="flex h-8 w-full items-center justify-between rounded-md border border-border-subtle bg-panel-inset px-3 py-1 text-xs">
                <AppTooltip content={npc?.originalHome}>
                  <span className="text-xs text-foreground-secondary font-medium truncate">
                    {npc?.originalHome}
                  </span>
                </AppTooltip>
                {hasAssignedHome && (
                  <AppTooltip
                    content={
                      hasChildrenWithPlayer
                        ? t('npcDetail.spouseHousing.cannotReturnWithChildrenTooltip')
                        : t('npcDetail.spouseHousing.returnToOriginalTooltip')
                    }
                  >
                    <span className="inline-flex flex-shrink-0 ml-2">
                      <button
                        disabled={hasChildrenWithPlayer}
                        onClick={() =>
                          !hasChildrenWithPlayer &&
                          updateNPCProfile(npcId, { currentHome: undefined })
                        }
                        className={`text-[0.625rem] font-semibold px-[0.375rem] py-[0.125rem] rounded border transition-colors ${
                          hasChildrenWithPlayer
                            ? 'bg-panel-inset text-foreground-muted border-border-divider cursor-not-allowed opacity-60'
                            : 'bg-status-danger-soft hover:bg-status-danger hover:text-foreground-primary text-status-danger border-status-danger/40 cursor-pointer'
                        }`}
                      >
                        {hasChildrenWithPlayer
                          ? t('npcDetail.spouseHousing.locked')
                          : t('npcDetail.spouseHousing.returnBtn')}
                      </button>
                    </span>
                  </AppTooltip>
                )}
              </div>
            </div>
          )}
        </div>

        {/* Warning note if spouse has children and cannot be returned */}
        {hasChildrenWithPlayer &&
          (hasAssignedHome ? (
            <p className="text-[0.6875rem] text-amber-500/90 italic pt-[0.125rem]">
              {t('npcDetail.spouseHousing.cannotReturnWarning')}
            </p>
          ) : (
            <p className="text-[0.6875rem] text-amber-500/90 italic pt-[0.125rem]">
              {t('npcDetail.spouseHousing.unassignedChildrenWarning')}
            </p>
          ))}
      </div>
    </SectionCard>
  )
}
