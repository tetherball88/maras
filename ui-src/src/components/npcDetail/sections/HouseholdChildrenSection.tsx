import React from 'react'
import { useTranslation } from '../../../i18n'
import { useMarasStore } from '../../../store/useMarasStore'
import { confirmRemoveChild } from '../../../store/useModalStore'
import { SectionCard } from '../../shared/SectionCard'
import { TechnicalBadge } from '../../shared/TechnicalBadge'
import { AppTooltip } from '../../shared/AppTooltip'
import { Baby, Trash2 } from 'lucide-react'
import { formatGameDay } from '../../../utils/dateUtils'
import { getChildRelationshipStatus, isActorChild } from '../../../utils/childUtils'

interface HouseholdChildrenSectionProps {
  npcId: string
  className?: string
}

export const HouseholdChildrenSection: React.FC<HouseholdChildrenSectionProps> = ({
  npcId,
  className = '',
}) => {
  const { t, tp } = useTranslation()
  void tp
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const children = useMarasStore((s) => s.children)
  const currentGameDay = useMarasStore((s) => s.currentGameDay)
  const removeChild = useMarasStore((s) => s.removeChild)

  const allChildren = Array.from(children.values()).filter((c) => isActorChild(c, npcId))

  if (allChildren.length === 0) return null

  return (
    <SectionCard
      title={t('npcDetail.householdChildren.title', { count: allChildren.length })}
      icon={Baby}
      className={className}
    >
      <div className="pt-[0.25rem] space-y-[0.5rem] text-xs">
        <div className="space-y-[0.375rem] max-h-[22rem] overflow-y-auto pr-[0.25rem]">
          {allChildren.map((child, idx) => {
            const childProfile = npcProfiles.get(child.childId)
            const isPlaceholderName = !childProfile?.name || childProfile.name.startsWith('NPC_')
            const childName = (isPlaceholderName && child.name && !child.name.startsWith('NPC_'))
              ? child.name
              : (childProfile?.name ||
                child.name ||
                t('store.fallbackChildName', { childId: child.childId }))
            const { statusLabel, badgeLabel, badgeStyle } = getChildRelationshipStatus(
              child,
              npcId,
            )

            return (
              <div
                key={idx}
                onClick={() => openNpcDetail(child.childId)}
                className="obs-plate obs-plate-interactive px-[0.625rem] py-[0.5rem] flex items-center justify-between gap-[0.5rem]"
              >
                <div className="flex items-center gap-[0.5rem] min-w-0 flex-1">
                  <span className="medallion w-[1.875rem] h-[1.875rem] border-status-rose/35">
                    <Baby className="w-[0.95rem] h-[0.95rem] text-status-rose" />
                  </span>
                  <div className="min-w-0 flex-1">
                    <div className="font-semibold text-foreground-primary text-xs flex items-center gap-[0.375rem] min-w-0">
                      <span className="truncate">{childName}</span>
                      <TechnicalBadge formId={child.childId} />
                    </div>
                    <span className="text-[0.6875rem] text-foreground-muted truncate block">
                      {statusLabel}
                      {child.timestamp != null &&
                        ` · ${formatGameDay(child.timestamp, currentGameDay)}`}
                    </span>
                  </div>
                </div>

                <div className="flex items-center gap-[0.375rem] shrink-0">
                  <span
                    className={`px-[0.375rem] py-[0.125rem] rounded-sm text-[0.625rem] font-semibold ${badgeStyle}`}
                  >
                    {badgeLabel}
                  </span>
                  <AppTooltip content={t('npcDetail.shell.removeChild')}>
                    <button
                      type="button"
                      onClick={(e) => {
                        e.stopPropagation()
                        confirmRemoveChild(child.childId, childName, () =>
                          removeChild(child.childId),
                        )
                      }}
                      className="p-[0.25rem] rounded-sm text-foreground-muted hover:text-status-danger hover:bg-status-danger-soft transition-colors cursor-pointer"
                    >
                      <Trash2 className="w-[0.875em] h-[0.875em]" />
                    </button>
                  </AppTooltip>
                </div>
              </div>
            )
          })}
        </div>
      </div>
    </SectionCard>
  )
}

