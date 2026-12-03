import React, { useMemo, useState } from 'react'
import { X, Users, Baby } from 'lucide-react'
import { useTranslation } from '../../i18n'
import { usePropertyStore } from '../../store/usePropertyStore'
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

  const handleConfirm = () => {
    if (!selectedAnchorId) return
    assignTenantToHouse(selectedAnchorId, targetHouse.houseId, scheduleMode)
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
                  <label className="text-[0.6875rem] font-semibold uppercase tracking-wider text-foreground-muted block">
                    {t('properties.assignModal.initialSchedule')}
                  </label>
                  <div className="grid grid-cols-2 gap-[0.4rem]">
                    <button
                      onClick={() => setScheduleMode('stay_at_home')}
                      className={`px-[0.5rem] py-[0.35rem] rounded text-xs font-medium border cursor-pointer ${
                        scheduleMode === 'stay_at_home'
                          ? 'bg-accent-soft border-accent/50 text-accent-bright'
                          : 'bg-panel-inset border-border-divider text-foreground-secondary'
                      }`}
                    >
                      {t('properties.schedule.stay')}
                    </button>
                    <button
                      onClick={() => setScheduleMode('original_routine')}
                      className={`px-[0.5rem] py-[0.35rem] rounded text-xs font-medium border cursor-pointer ${
                        scheduleMode === 'original_routine'
                          ? 'bg-accent-soft border-accent/50 text-accent-bright'
                          : 'bg-panel-inset border-border-divider text-foreground-secondary'
                      }`}
                    >
                      {t('properties.schedule.original')}
                    </button>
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
