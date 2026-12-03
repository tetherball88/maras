import React from 'react'
import { useTranslation } from '../../../i18n'
import { useMarasStore } from '../../../store/useMarasStore'
import { SectionCard } from '../../shared/SectionCard'
import { SliderInput } from '../../shared/SliderInput'
import { AffectionBar } from '../../shared/AffectionBar'
import { Heart, Clock, TrendingDown } from 'lucide-react'

interface AffectionRatingSectionProps {
  npcId: string
  className?: string
}

export const AffectionRatingSection: React.FC<AffectionRatingSectionProps> = ({
  npcId,
  className = '',
}) => {
  const { t, tp } = useTranslation()
  const affectionData = useMarasStore((s) => s.affectionData)
  const updateAffection = useMarasStore((s) => s.updateAffection)

  const affectionObj = affectionData.get(npcId)
  const currentAffection = affectionObj?.permanent ?? 0

  const lastInteractionText =
    affectionObj?.daysSinceLastInteraction != null
      ? Math.round(affectionObj.daysSinceLastInteraction) === 0
        ? t('utils.date.today')
        : tp('utils.date.daysAgo', Math.round(affectionObj.daysSinceLastInteraction))
      : t('utils.date.unknown')

  return (
    <SectionCard
      title={t('npcDetail.affection.title')}
      icon={Heart}
      subtitle={`${Math.round(currentAffection)}%`}
      className={className}
    >
      <div className="space-y-[0.625rem] pt-[0.25rem] flex flex-col justify-between h-full">
        <div className="space-y-[0.5rem]">
          <AffectionBar value={currentAffection} size="md" showLabel={false} />
          <SliderInput
            value={currentAffection}
            min={0}
            max={100}
            unit="%"
            onChange={(val) => updateAffection(npcId, val)}
            className="w-full"
          />
        </div>

        <div className="flex items-center justify-between gap-[0.5rem] flex-wrap pt-[0.375rem] border-t border-border-divider text-[0.6875rem] text-foreground-muted">
          <span className="inline-flex items-center gap-[0.25rem] px-[0.4375rem] py-[0.125rem] rounded-sm bg-panel-inset border border-border-divider">
            <TrendingDown className="w-[0.85em] h-[0.85em] text-accent shrink-0" />
            <span>
              {t('npcDetail.affection.decayMult', {
                mult: Number((affectionObj?.decayMultiplier ?? 1.0).toFixed(2)),
              })}
            </span>
          </span>
          <span className="inline-flex items-center gap-[0.25rem] px-[0.4375rem] py-[0.125rem] rounded-sm bg-panel-inset border border-border-divider">
            <Clock className="w-[0.85em] h-[0.85em] text-accent shrink-0" />
            <span>
              {t('npcDetail.affection.lastInteraction', { time: lastInteractionText })}
            </span>
          </span>
        </div>
      </div>
    </SectionCard>
  )
}
