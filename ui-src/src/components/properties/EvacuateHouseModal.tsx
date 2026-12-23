import React, { useMemo, useState } from 'react'
import { X, ArrowRightLeft } from 'lucide-react'
import { useTranslation } from '../../i18n'
import { PlayerPropertyItem, PropertyFamilyUnit } from '../../types/property'

interface EvacuateHouseModalProps {
  sourceHouse: PlayerPropertyItem
  allHouses: PlayerPropertyItem[]
  singleFamilyUnit?: PropertyFamilyUnit | null
  onConfirm: (targetHouseId: string) => void
  onClose: () => void
}

export const EvacuateHouseModal: React.FC<EvacuateHouseModalProps> = ({
  sourceHouse,
  allHouses,
  singleFamilyUnit = null,
  onConfirm,
  onClose,
}) => {
  const { t } = useTranslation()
  const destinationHouses = useMemo(
    () => allHouses.filter((h) => h.houseId !== sourceHouse.houseId && !h.isMissingForm),
    [allHouses, sourceHouse.houseId],
  )
  const [targetId, setTargetId] = useState<string>(destinationHouses[0]?.houseId ?? '')

  const singleUnitLabel = singleFamilyUnit
    ? singleFamilyUnit.spouseName ||
      (singleFamilyUnit.children.length === 1
        ? singleFamilyUnit.children[0].name
        : t('properties.tenants.playerChildrenUnit'))
    : ''

  const title = singleFamilyUnit
    ? t('properties.moveModal.titleSingle', { name: singleUnitLabel })
    : t('properties.moveModal.titleAll', { house: sourceHouse.displayName })

  return (
    <div className="fixed inset-0 z-50 flex items-center justify-center bg-black/70 p-[1rem]">
      <div className="w-full max-w-[26rem] rounded-lg bg-panel-raised border border-border-subtle shadow-xl overflow-hidden">
        <div className="flex items-center justify-between px-[1rem] py-[0.75rem] border-b border-border-divider">
          <div className="flex items-center gap-[0.45rem]">
            <ArrowRightLeft className="w-[1.05em] h-[1.05em] text-accent" />
            <h3 className="text-sm font-semibold text-accent-bright truncate">{title}</h3>
          </div>
          <button
            onClick={onClose}
            className="text-foreground-muted hover:text-foreground-primary cursor-pointer p-[0.2rem]"
          >
            <X className="w-[1.1em] h-[1.1em]" />
          </button>
        </div>

        <div className="p-[1rem] space-y-[0.625rem]">
          {destinationHouses.length === 0 ? (
            <p className="text-xs text-foreground-muted">
              {t('properties.moveModal.noDestinations')}
            </p>
          ) : (
            <>
              <p className="text-xs text-foreground-secondary">
                {t('properties.moveModal.pickDestination')}
              </p>
              <div className="space-y-[0.35rem] max-h-[14rem] overflow-y-auto pr-[0.25rem]">
                {destinationHouses.map((h) => {
                  const selected = h.houseId === targetId
                  return (
                    <button
                      key={h.houseId}
                      onClick={() => setTargetId(h.houseId)}
                      className={`w-full text-left px-[0.625rem] py-[0.45rem] rounded-md border cursor-pointer transition-colors ${
                        selected
                          ? 'bg-accent-soft border-accent/50 text-foreground-primary'
                          : 'bg-panel-inset border-border-divider text-foreground-secondary hover:bg-interactive-hover'
                      }`}
                    >
                      <div className="flex items-center justify-between gap-[0.5rem]">
                        <span className="text-xs font-semibold truncate">{h.displayName}</span>
                        <span className="text-[0.6875rem] text-foreground-muted flex-shrink-0">
                          {t('properties.capacity.occupancyShort', {
                            adults: h.capacity.adultTenantCount,
                            children: h.capacity.childTenantCount,
                          })}
                        </span>
                      </div>
                      {h.cityContext.settlementName && (
                        <div className="text-[0.6875rem] text-foreground-muted">
                          {h.cityContext.settlementName}
                        </div>
                      )}
                    </button>
                  )
                })}
              </div>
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
          {destinationHouses.length > 0 && (
            <button
              disabled={!targetId}
              onClick={() => {
                if (targetId) {
                  onConfirm(targetId)
                  onClose()
                }
              }}
              className="px-[0.875rem] py-[0.35rem] rounded-md text-xs font-semibold bg-accent text-panel hover:opacity-90 disabled:opacity-45 cursor-pointer"
            >
              {t('properties.moveModal.confirm')}
            </button>
          )}
        </div>
      </div>
    </div>
  )
}
