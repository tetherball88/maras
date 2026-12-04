import React, { useEffect, useMemo, useState } from 'react'
import { X, Users, Baby, Building2 } from 'lucide-react'
import { useTranslation } from '../../i18n'
import { usePropertyStore } from '../../store/usePropertyStore'
import { AppTooltip } from '../shared/AppTooltip'
import { areSameFormId } from '../../utils/statusAvailability'
import {
  AssignableFamilyUnit,
  PlayerPropertyItem,
  TenantScheduleMode,
} from '../../types/property'

interface AssignFamilyModalProps {
  targetHouse: PlayerPropertyItem
  assignableUnits: AssignableFamilyUnit[]
  onClose: () => void
}

export const AssignFamilyModal: React.FC<AssignFamilyModalProps> = ({
  targetHouse,
  assignableUnits,
  onClose,
}) => {
  const { t } = useTranslation()
  const assignTenantToHouse = usePropertyStore((s) => s.assignTenantToHouse)

  const candidates = useMemo(
    () => assignableUnits.filter((u) => u.currentHouseId !== targetHouse.houseId),
    [assignableUnits, targetHouse.houseId],
  )

  const [selectedAnchorId, setSelectedAnchorId] = useState<string>(candidates[0]?.anchorId ?? '')
  const [scheduleMode, setScheduleMode] = useState<TenantScheduleMode>('stay_at_home')

  const selectedUnit = candidates.find((c) => c.anchorId === selectedAnchorId) ?? null
  const isCommuteEligible = Boolean(
    selectedUnit &&
      !selectedUnit.isSoleChild &&
      selectedUnit.commuteEligibleHouseIds?.some((id) => areSameFormId(id, targetHouse.houseId)),
  )

  useEffect(() => {
    if (!isCommuteEligible && scheduleMode === 'commute_off_work') {
      setScheduleMode('stay_at_home')
    }
  }, [isCommuteEligible, scheduleMode])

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

  const handleConfirm = () => {
    if (!selectedAnchorId) return
    const effectiveMode: TenantScheduleMode =
      scheduleMode === 'commute_off_work' && !isCommuteEligible ? 'stay_at_home' : scheduleMode
    assignTenantToHouse(selectedAnchorId, targetHouse.houseId, effectiveMode)
    onClose()
  }

  return (
    <div className="fixed inset-0 z-50 flex items-center justify-center bg-black/70 p-[1rem]">
      <div className="w-full max-w-[28rem] rounded-lg bg-panel-raised border border-border-subtle shadow-xl overflow-hidden">
        <div className="flex items-center justify-between px-[1rem] py-[0.75rem] border-b border-border-divider">
          <div className="flex items-center gap-[0.45rem]">
            <Users className="w-[1.1em] h-[1.1em] text-accent" />
            <h3 className="text-sm font-semibold text-accent-bright">
              {t('properties.assignModal.title', { house: targetHouse.displayName })}
            </h3>
          </div>
          <button
            onClick={onClose}
            className="text-foreground-muted hover:text-foreground-primary cursor-pointer p-[0.2rem]"
          >
            <X className="w-[1.1em] h-[1.1em]" />
          </button>
        </div>

        <div className="p-[1rem] space-y-[0.75rem]">
          {candidates.length === 0 ? (
            <p className="text-xs text-foreground-muted">
              {t('properties.assignModal.noCandidates')}
            </p>
          ) : (
            <>
              <div className="space-y-[0.35rem] max-h-[14rem] overflow-y-auto pr-[0.25rem]">
                {candidates.map((unit) => {
                  const active = unit.anchorId === selectedAnchorId
                  return (
                    <button
                      key={unit.anchorId}
                      onClick={() => setSelectedAnchorId(unit.anchorId)}
                      className={`w-full text-left px-[0.625rem] py-[0.5rem] rounded-md border transition-colors cursor-pointer ${
                        active
                          ? 'bg-accent-soft border-accent/50 text-foreground-primary'
                          : 'bg-panel-inset border-border-divider text-foreground-secondary hover:bg-interactive-hover'
                      }`}
                    >
                      <div className="flex items-center justify-between gap-[0.5rem]">
                        <span className="text-xs font-semibold inline-flex items-center gap-[0.3rem]">
                          {unit.isSoleChild && <Baby className="w-[0.95em] h-[0.95em] text-accent" />}
                          {unit.anchorName}
                        </span>
                        <span className="text-[0.6875rem] text-foreground-muted">
                          {unit.currentHouseName
                            ? t('properties.assignModal.currentlyAt', { home: unit.currentHouseName })
                            : t('properties.assignModal.unassigned')}
                        </span>
                      </div>
                      {unit.childNames.length > 0 && (
                        <div className="text-[0.6875rem] text-foreground-muted mt-[0.15rem]">
                          {t('properties.assignModal.movesWithKids', { kids: unit.childNames.join(', ') })}
                        </div>
                      )}
                    </button>
                  )
                })}
              </div>

              {selectedUnit && !selectedUnit.isSoleChild && (
                <div className="space-y-[0.25rem]">
                  <div className="flex items-center justify-between gap-[0.35rem]">
                    <label className="text-[0.6875rem] font-semibold uppercase tracking-wider text-foreground-muted block">
                      {t('properties.assignModal.initialSchedule')}
                    </label>
                    {isCommuteEligible && (
                      <span className="inline-flex items-center gap-[0.2rem] text-[0.625rem] font-semibold px-[0.35rem] py-[0.05rem] rounded bg-emerald-500/15 text-emerald-300 border border-emerald-500/30">
                        <Building2 className="w-[0.85em] h-[0.85em]" />
                        {t('properties.tenants.homeCityBadge')}
                      </span>
                    )}
                  </div>
                  <div className="grid grid-cols-3 gap-[0.4rem]">
                    {scheduleOptions.map((opt) => {
                      const isActive = scheduleMode === opt.mode
                      const isDisabled = opt.mode === 'commute_off_work' && !isCommuteEligible
                      const tip = isDisabled
                        ? t('properties.schedule.commuteDisabledTooltip')
                        : opt.tooltip
                      return (
                        <AppTooltip key={opt.mode} content={tip}>
                          <span className="inline-flex w-full">
                            <button
                              type="button"
                              disabled={isDisabled}
                              onClick={() => {
                                if (!isDisabled) {
                                  setScheduleMode(opt.mode)
                                }
                              }}
                              className={`w-full px-[0.5rem] py-[0.35rem] rounded text-xs font-medium border transition-colors ${
                                isActive
                                  ? 'bg-accent-soft border-accent/50 text-accent-bright font-semibold'
                                  : isDisabled
                                    ? 'bg-panel-inset border-border-divider text-foreground-muted/45 cursor-not-allowed'
                                    : 'bg-panel-inset border-border-divider text-foreground-secondary hover:bg-interactive-hover cursor-pointer'
                              }`}
                            >
                              {opt.label}
                            </button>
                          </span>
                        </AppTooltip>
                      )
                    })}
                  </div>
                </div>
              )}
            </>
          )}
        </div>

        <div className="flex items-center justify-end gap-[0.5rem] px-[1rem] py-[0.75rem] border-t border-border-divider bg-panel">
          <button
            onClick={onClose}
            className="px-[0.75rem] py-[0.35rem] rounded-md text-xs text-foreground-secondary bg-panel-inset border border-border-subtle hover:bg-interactive-hover cursor-pointer"
          >
            {t('properties.common.cancel')}
          </button>
          {candidates.length > 0 && (
            <button
              disabled={!selectedAnchorId}
              onClick={handleConfirm}
              className="px-[0.875rem] py-[0.35rem] rounded-md text-xs font-semibold bg-accent text-panel hover:opacity-90 disabled:opacity-45 cursor-pointer"
            >
              {t('properties.assignModal.confirm')}
            </button>
          )}
        </div>
      </div>
    </div>
  )
}
