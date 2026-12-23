import React from 'react'
import {
  Users,
  Baby,
  ArrowRightLeft,
  LogOut,
  Plus,
  Building2,
  Compass,
  PawPrint,
  UserCheck,
} from 'lucide-react'
import { useTranslation } from '../../i18n'
import { usePropertyStore } from '../../store/usePropertyStore'
import { useMarasStore } from '../../store/useMarasStore'
import { SectionCard } from '../shared/SectionCard'
import { AppTooltip } from '../shared/AppTooltip'
import {
  PlayerPropertyItem,
  PropertyFamilyUnit,
  TenantScheduleMode,
} from '../../types/property'

interface PropertyTenantsSectionProps {
  house: PlayerPropertyItem
  allHouses: PlayerPropertyItem[]
  onOpenAssignModal: () => void
  onMoveFamilyUnit: (unit: PropertyFamilyUnit) => void
}

export const PropertyTenantsSection: React.FC<PropertyTenantsSectionProps> = ({
  house,
  allHouses,
  onOpenAssignModal,
  onMoveFamilyUnit,
}) => {
  const { t } = useTranslation()
  const setTenantScheduleMode = usePropertyStore((s) => s.setTenantScheduleMode)
  const removeTenantFromHouse = usePropertyStore((s) => s.removeTenantFromHouse)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)

  const canMoveElsewhere = allHouses.length > 1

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
    <SectionCard
      title={t('properties.tenants.title')}
      icon={Users}
      actionSlot={
        <button
          onClick={onOpenAssignModal}
          className="inline-flex items-center gap-[0.3rem] px-[0.55rem] py-[0.225rem] rounded text-[0.6875rem] font-semibold bg-accent-soft hover:bg-accent/25 text-accent-bright border border-accent/35 cursor-pointer transition-colors"
        >
          <Plus className="w-[0.95em] h-[0.95em]" />
          <span>{t('properties.tenants.assignBtn')}</span>
        </button>
      }
    >
      <div className="space-y-[0.625rem]">
        {house.familyUnits.length === 0 ? (
          <p className="text-xs text-foreground-muted italic py-[0.25rem]">
            {t('properties.tenants.empty')}
          </p>
        ) : (
          <div className="space-y-[0.5rem]">
            {house.familyUnits.map((unit, idx) => {
              const hasSpouse = Boolean(unit.spouseId)
              const soleChild = !hasSpouse && unit.children.length === 1 ? unit.children[0] : null
              const key = unit.spouseId || soleChild?.childId || `sole-children-${idx}`
              return (
                <div
                  key={key}
                  className="bg-panel-inset border border-border-divider rounded-md p-[0.625rem] space-y-[0.5rem]"
                >
                  {/* Spouse / Group Header Row */}
                  <div className="flex flex-wrap items-center justify-between gap-[0.5rem]">
                    <div className="flex items-center gap-[0.45rem] min-w-0 flex-wrap">
                      {hasSpouse ? (
                        <button
                          onClick={() => openNpcDetail(unit.spouseId)}
                          className="text-xs font-semibold text-foreground-primary hover:text-accent-bright cursor-pointer transition-colors"
                        >
                          {unit.spouseName}
                        </button>
                      ) : soleChild ? (
                        <>
                          <button
                            onClick={() => openNpcDetail(soleChild.childId)}
                            className="inline-flex items-center gap-[0.3rem] text-xs font-semibold text-foreground-primary hover:text-accent-bright cursor-pointer transition-colors"
                          >
                            <Baby className="w-[0.95em] h-[0.95em] text-accent" />
                            <span>{soleChild.name}</span>
                          </button>
                          {(soleChild.petName || soleChild.critterName) && (
                            <span className="inline-flex items-center gap-[0.15rem] text-[0.625rem] text-foreground-muted">
                              <PawPrint className="w-[0.8em] h-[0.8em]" />
                              {[soleChild.petName, soleChild.critterName].filter(Boolean).join(', ')}
                            </span>
                          )}
                        </>
                      ) : (
                        <span className="text-xs font-semibold text-foreground-secondary">
                          {t('properties.tenants.playerChildrenUnit')}
                        </span>
                      )}

                      {hasSpouse && unit.isInHomeCity && (
                        <AppTooltip
                          content={t('properties.tenants.homeCityTooltip')}
                        >
                          <span className="inline-flex items-center gap-[0.2rem] text-[0.625rem] font-semibold px-[0.4rem] py-[0.1rem] rounded bg-emerald-500/15 text-emerald-300 border border-emerald-500/30">
                            <Building2 className="w-[0.85em] h-[0.85em]" />
                            {t('properties.tenants.homeCityBadge')}
                          </span>
                        </AppTooltip>
                      )}

                      {hasSpouse && unit.activeOutingName && (
                        <span className="inline-flex items-center gap-[0.2rem] text-[0.625rem] font-medium px-[0.4rem] py-[0.1rem] rounded bg-sky-500/15 text-sky-300 border border-sky-500/30">
                          <Compass className="w-[0.85em] h-[0.85em]" />
                          {t('properties.tenants.outingBadge', { place: unit.activeOutingName })}
                        </span>
                      )}
                    </div>

                    {/* Controls: Move Family + Send Back */}
                    <div className="flex items-center gap-[0.35rem]">
                      {canMoveElsewhere && (
                        <AppTooltip
                          content={
                            soleChild
                              ? t('properties.moveModal.titleSingle', { name: soleChild.name })
                              : t('properties.tenants.moveFamilyTooltip')
                          }
                        >
                          <button
                            onClick={() => onMoveFamilyUnit(unit)}
                            className="inline-flex items-center gap-[0.25rem] px-[0.45rem] py-[0.2rem] rounded text-[0.6875rem] bg-panel hover:bg-interactive-hover text-foreground-primary border border-border-subtle cursor-pointer transition-colors"
                          >
                            <ArrowRightLeft className="w-[0.9em] h-[0.9em] text-accent" />
                            <span>
                              {!soleChild && unit.children.length > 0
                                ? t('properties.tenants.moveFamily')
                                : t('properties.tenants.move')}
                            </span>
                          </button>
                        </AppTooltip>
                      )}

                      {hasSpouse && (
                        <AppTooltip
                          content={
                            unit.canRemoveSpouse
                              ? t('properties.tenants.sendBackTooltip')
                              : t('properties.tenants.cannotRemoveTooltip')
                          }
                        >
                          <button
                            disabled={!unit.canRemoveSpouse}
                            onClick={() => unit.canRemoveSpouse && removeTenantFromHouse(unit.spouseId)}
                            className={`inline-flex items-center gap-[0.25rem] px-[0.45rem] py-[0.2rem] rounded text-[0.6875rem] border transition-colors ${
                              unit.canRemoveSpouse
                                ? 'bg-status-danger-soft hover:bg-status-danger hover:text-foreground-primary text-status-danger border-status-danger/40 cursor-pointer'
                                : 'bg-panel text-foreground-muted border-border-divider opacity-55 cursor-not-allowed'
                            }`}
                          >
                            <LogOut className="w-[0.9em] h-[0.9em]" />
                            <span>{t('properties.tenants.sendBack')}</span>
                          </button>
                        </AppTooltip>
                      )}
                    </div>
                  </div>

                  {/* 3-Way Schedule Selector for Spouse */}
                  {hasSpouse && (
                    <div className="flex flex-wrap items-center justify-between gap-[0.5rem]">
                      <span className="text-[0.6875rem] text-foreground-muted">
                        {t('properties.schedule.label')}
                      </span>
                      <div className="inline-flex rounded-md border border-border-subtle overflow-hidden bg-panel">
                        {scheduleOptions.map((opt) => {
                          const isActive = unit.scheduleMode === opt.mode
                          const isDisabled = opt.mode === 'commute_off_work' && !unit.isInHomeCity
                          const tip = isDisabled
                            ? t('properties.schedule.commuteDisabledTooltip')
                            : opt.tooltip
                          return (
                            <AppTooltip key={opt.mode} content={tip}>
                              <button
                                disabled={isDisabled}
                                onClick={() =>
                                  !isDisabled && setTenantScheduleMode(unit.spouseId, opt.mode)
                                }
                                className={`px-[0.5rem] py-[0.2rem] text-[0.6875rem] font-medium transition-colors border-r last:border-r-0 border-border-divider ${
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

                  {/* Children attached to this family unit */}
                  {!soleChild && unit.children.length > 0 && (
                    <div className="flex flex-wrap gap-[0.35rem] pt-[0.35rem] border-t border-border-divider">
                      {unit.children.map((child) => (
                        <button
                          key={child.childId}
                          onClick={() => openNpcDetail(child.childId)}
                          className="inline-flex items-center gap-[0.3rem] px-[0.45rem] py-[0.2rem] rounded bg-panel hover:bg-interactive-hover border border-border-subtle text-[0.6875rem] text-foreground-primary cursor-pointer transition-colors"
                        >
                          <Baby className="w-[0.9em] h-[0.9em] text-accent" />
                          <span className="font-medium">{child.name}</span>
                          {(child.petName || child.critterName) && (
                            <span className="inline-flex items-center gap-[0.15rem] text-[0.625rem] text-foreground-muted">
                              <PawPrint className="w-[0.8em] h-[0.8em]" />
                              {[child.petName, child.critterName].filter(Boolean).join(', ')}
                            </span>
                          )}
                        </button>
                      ))}
                    </div>
                  )}
                </div>
              )
            })}
          </div>
        )}

        {/* Visiting Adult Children */}
        {house.visitingAdultChildren.length > 0 && (
          <div className="pt-[0.375rem] border-t border-border-divider space-y-[0.3rem]">
            <div className="flex items-center gap-[0.3rem] text-[0.6875rem] font-semibold uppercase tracking-wider text-foreground-muted">
              <UserCheck className="w-[0.95em] h-[0.95em] text-accent" />
              <span>{t('properties.tenants.visitingAdults')}</span>
            </div>
            <div className="flex flex-wrap gap-[0.35rem]">
              {house.visitingAdultChildren.map((v) => (
                <button
                  key={v.childId}
                  onClick={() => openNpcDetail(v.childId)}
                  className="inline-flex items-center gap-[0.3rem] px-[0.5rem] py-[0.2rem] rounded bg-panel-inset hover:bg-interactive-hover border border-border-subtle text-[0.6875rem] text-foreground-primary cursor-pointer"
                >
                  <span>{v.name}</span>
                  <span className="text-foreground-muted">
                    ({t('properties.tenants.visitingTag')})
                  </span>
                </button>
              ))}
            </div>
          </div>
        )}
      </div>
    </SectionCard>
  )
}
