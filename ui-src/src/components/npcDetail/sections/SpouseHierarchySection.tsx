import React from 'react'
import { useTranslation } from '../../../i18n'
import { useMarasStore } from '../../../store/useMarasStore'
import { SectionCard } from '../../shared/SectionCard'
import { Award } from 'lucide-react'

interface SpouseHierarchySectionProps {
  npcId: string
  className?: string
}

export const SpouseHierarchySection: React.FC<SpouseHierarchySectionProps> = ({
  npcId,
  className = '',
}) => {
  const { t } = useTranslation()
  const hierarchyRanks = useMarasStore((s) => s.hierarchyRanks)
  const setHierarchyRank = useMarasStore((s) => s.setHierarchyRank)

  const currentRank = hierarchyRanks.indexOf(npcId)

  const rankTiles: Array<{ value: number; roman: string; label: string }> = [
    { value: 0, roman: 'I', label: t('npcDetail.hierarchy.rank1') },
    { value: 1, roman: 'II', label: t('npcDetail.hierarchy.rank2') },
    { value: 2, roman: 'III', label: t('npcDetail.hierarchy.rank3') },
    { value: -1, roman: '—', label: t('npcDetail.hierarchy.unranked') },
  ]

  const rankSubtitle =
    currentRank === 0
      ? t('npcDetail.hierarchy.rank1')
      : currentRank === 1
        ? t('npcDetail.hierarchy.rank2')
        : currentRank === 2
          ? t('npcDetail.hierarchy.rank3')
          : currentRank > 2
            ? t('npcDetail.hierarchy.rankN', { rank: currentRank + 1 })
            : t('npcDetail.hierarchy.unranked')

  return (
    <SectionCard
      title={t('npcDetail.hierarchy.title')}
      icon={Award}
      subtitle={rankSubtitle}
      className={className}
    >
      <div className="space-y-[0.5625rem] pt-[0.25rem] flex flex-col justify-between h-full">
        {/* Interactive Roman Rank Crest Selector */}
        <div className="grid grid-cols-2 gap-[0.4375rem]">
          {rankTiles.map((tile) => {
            const isActive =
              tile.value === -1 ? currentRank === -1 || currentRank > 2 : currentRank === tile.value
            return (
              <button
                key={tile.value}
                type="button"
                onClick={() => setHierarchyRank(npcId, tile.value)}
                className={`px-[0.625rem] py-[0.4375rem] rounded-sm border flex items-center gap-[0.5rem] transition-colors cursor-pointer text-left ${
                  isActive
                    ? 'bg-accent-soft border-border-strong text-accent-bright shadow-glow'
                    : 'bg-panel-inset/75 border-border-divider text-foreground-secondary hover:border-border-accent hover:text-foreground-primary'
                }`}
              >
                <span
                  className={`medallion w-[1.625rem] h-[1.625rem] text-[0.6875rem] rpg-title ${
                    isActive ? 'medallion-glow text-accent-bright' : 'text-foreground-muted'
                  }`}
                >
                  {tile.roman}
                </span>
                <span className="text-xs font-semibold truncate">{tile.label}</span>
              </button>
            )
          })}
        </div>

        <div className="text-[0.6875rem] text-foreground-muted leading-relaxed">
          {t('npcDetail.hierarchy.description')}
        </div>
      </div>
    </SectionCard>
  )
}
