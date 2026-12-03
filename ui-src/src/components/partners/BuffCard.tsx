import React, { useState } from 'react'
import { BuffItem } from '../../types'
import { Badge } from '@/components/ui/badge'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { ChevronDown, ChevronRight, User, ShieldAlert, Sparkles, UserPlus } from 'lucide-react'
import { t as tImperative, useTranslation } from '../../i18n'

export function getBuffCategoryLabel(category: string): string {
  const lower = (category || '').trim().toLowerCase()
  switch (lower) {
    case 'outcast':
      return tImperative('enums.socialClass.outcast')
    case 'poverty':
      return tImperative('enums.socialClass.poverty')
    case 'working':
      return tImperative('enums.socialClass.working')
    case 'middle':
      return tImperative('enums.socialClass.middle')
    case 'wealthy':
      return tImperative('enums.socialClass.wealthy')
    case 'religious':
      return tImperative('enums.socialClass.religious')
    case 'nobles':
    case 'noble':
      return tImperative('enums.socialClass.nobles')
    case 'rulers':
    case 'ruler':
      return tImperative('enums.socialClass.rulers')
    case 'warrior':
      return tImperative('enums.skillType.warrior')
    case 'mage':
      return tImperative('enums.skillType.mage')
    case 'rogue':
      return tImperative('enums.skillType.rogue')
    case 'craftsman':
      return tImperative('enums.skillType.craftsman')
    case 'ranger':
      return tImperative('enums.skillType.ranger')
    case 'orator':
      return tImperative('enums.skillType.orator')
    case 'spouses':
      return tImperative('household.buffs.categories.spouses')
    case 'children':
      return tImperative('household.buffs.categories.children')
    case 'followers':
      return tImperative('household.buffs.categories.followers')
    case 'houses':
      return tImperative('household.buffs.categories.houses')
    case 'synergy':
      return tImperative('household.buffs.categories.synergy')
    case 'permanent':
      return tImperative('household.buffs.categories.permanent')
    case 'follower':
      return tImperative('household.buffs.categories.follower')
    default:
      return category
  }
}

export const BUFF_ICON_MAP: Record<string, string> = {
  craftsman: './assets/icons/buffs/tailored_defence.png',
  mage: './assets/icons/buffs/arcane_union.png',
  orator: './assets/icons/buffs/echoed_voice.png',
  ranger: './assets/icons/buffs/wildsightbond.png',
  rogue: './assets/icons/buffs/shared_shadows.png',
  warrior: './assets/icons/buffs/bond_of_steel.png',

  middle: './assets/icons/buffs/steady_kinship.png',
  nobles: './assets/icons/buffs/aristocratic_favor.png',
  outcast: './assets/icons/buffs/kiss_of_the_knife.png',
  poverty: './assets/icons/buffs/enduring_hearts.png',
  religious: './assets/icons/buffs/blessing_of_the_union.png',
  rulers: './assets/icons/buffs/speech_of_sovereigns.png',
  wealthy: './assets/icons/buffs/merchants_dowry.png',
  working: './assets/icons/buffs/labors_legacy.png',
}

interface BuffCardProps {
  buff: BuffItem
  onNpcClick?: (formId: string) => void
}

export const BuffCard: React.FC<BuffCardProps> = ({ buff, onNpcClick }) => {
  const { t } = useTranslation()
  const [isExpanded, setIsExpanded] = useState<boolean>(false)

  const iconSrc = BUFF_ICON_MAP[buff.id.toLowerCase()] || './assets/icons/buffs/bond_of_steel.png'

  const absEffectiveValue = Math.abs(buff.effectiveValue)
  const formattedEffectiveNum = Number.isInteger(absEffectiveValue)
    ? absEffectiveValue.toString()
    : absEffectiveValue.toFixed(1)

  const absBaseValue = Math.abs(buff.baseValue)
  const formattedBaseNum = Number.isInteger(absBaseValue)
    ? absBaseValue.toString()
    : absBaseValue.toFixed(1)

  const formatBuffValue = (formattedNum: string) => {
    if (buff.unit === '%') return `${formattedNum}%`
    if (buff.unit === 'points') return t('household.buffs.unitPoints', { value: formattedNum })
    return `${formattedNum} ${buff.unit}`
  }
  const valueDisplay = formatBuffValue(formattedEffectiveNum)
  const baseValueDisplay = formatBuffValue(formattedBaseNum)
  const categoryLabel = getBuffCategoryLabel(buff.category)

  const hasContributors = buff.contributors && buff.contributors.length > 0
  const hasPotentialSpouses = buff.potentialSpouses && buff.potentialSpouses.length > 0
  const canExpand = hasContributors || hasPotentialSpouses

  const getRankName = (rank?: number) => {
    if (rank === undefined || rank === null) return ''
    if (rank === 0) return t('household.buffs.rankLead')
    if (rank === 1) return t('household.buffs.rank2nd')
    if (rank === 2) return t('household.buffs.rank3rd')
    return t('household.buffs.rankN', { rank: rank + 1 })
  }

  return (
    <div
      className={`overflow-hidden flex flex-col justify-between ${
        buff.isActive ? 'obs-plate-hero' : 'obs-plate opacity-65 hover:opacity-90'
      }`}
    >
      <div className="p-[0.9375rem] flex flex-col flex-1 justify-between gap-[0.625rem]">
        {/* Top Row: Large Luminous Emblem + Name + Magnitude */}
        <div className="flex items-start gap-[0.875rem]">
          <span
            className={`medallion w-[3.75rem] h-[3.75rem] shrink-0 ${
              buff.isActive ? 'medallion-glow' : 'opacity-65 grayscale'
            }`}
          >
            <img
              src={iconSrc}
              alt={buff.name}
              className="maras-icon-blend w-[78%] h-[78%]"
              onError={(e) => {
                ;(e.target as HTMLElement).style.display = 'none'
              }}
            />
          </span>

          <div className="flex-1 min-w-0">
            <div className="flex items-start justify-between gap-[0.5rem]">
              <div className="min-w-0">
                <h3 className="text-sm font-bold text-foreground-primary tracking-wide truncate">
                  {buff.name}
                </h3>
                <div className="flex items-center gap-[0.3125rem] mt-[0.25rem] flex-wrap">
                  <Badge variant={buff.categoryType === 'permanent' ? 'default' : 'secondary'}>
                    {categoryLabel}
                  </Badge>
                  {buff.isActive && (
                    <Badge variant="success">{t('household.buffs.activeBadge')}</Badge>
                  )}
                </div>
              </div>

              <div className="text-right shrink-0">
                <div
                  className={`rpg-num text-lg leading-none ${
                    buff.isActive ? 'text-accent-bright' : 'text-foreground-muted'
                  }`}
                >
                  {buff.isActive ? valueDisplay : '0%'}
                </div>
                <div className="font-mono text-[0.65rem] text-foreground-muted mt-[0.1875rem]">
                  {buff.isActive ? `×${buff.multiplier.toFixed(2)}` : '0.00×'} ·{' '}
                  {t('household.buffs.baseValue', { value: baseValueDisplay })}
                </div>
              </div>
            </div>

            <p className="text-xs text-foreground-secondary leading-relaxed mt-[0.5rem]">
              {buff.description}{' '}
              <strong className={buff.isActive ? 'text-accent-bright' : 'text-foreground-primary'}>
                {buff.isActive ? valueDisplay : baseValueDisplay}
              </strong>
              {!buff.isActive && (
                <span className="text-foreground-muted italic ml-[0.25rem]">
                  {t('household.buffs.inactiveInline')}
                </span>
              )}
            </p>
          </div>
        </div>

        {/* Footer / Contributing Spouses Toggle */}
        {canExpand ? (
          <div className="pt-[0.4375rem] border-t border-border-divider flex items-center justify-between gap-[0.5rem]">
            <button
              type="button"
              onClick={() => setIsExpanded(!isExpanded)}
              className="flex items-center gap-[0.3125rem] text-xs font-semibold text-accent hover:text-accent-bright transition-colors cursor-pointer"
            >
              {isExpanded ? (
                <ChevronDown className="w-[1em] h-[1em]" />
              ) : (
                <ChevronRight className="w-[1em] h-[1em]" />
              )}
              <span>
                {hasContributors
                  ? t('household.buffs.contributingSpouses', { count: buff.contributors.length })
                  : t('household.buffs.spousesOverview')}
                {hasPotentialSpouses &&
                  !hasContributors &&
                  t('household.buffs.availableAtHomeSuffix', {
                    count: buff.potentialSpouses?.length ?? 0,
                  })}
              </span>
            </button>

            <span className="text-[0.6875rem] text-foreground-muted">
              {buff.categoryType === 'permanent'
                ? t('household.buffs.scaleRankAffection')
                : t('household.buffs.scaleAffection')}
            </span>
          </div>
        ) : (
          <div className="pt-[0.4375rem] border-t border-border-divider text-[0.6875rem] text-foreground-muted flex items-center gap-[0.375rem]">
            <ShieldAlert className="w-[0.9em] h-[0.9em]" />
            <span>{t('household.buffs.noMarriedSpouses')}</span>
          </div>
        )}
      </div>

      {/* Expanded Contributors Drawer */}
      {isExpanded && canExpand && (
        <div className="bg-panel-inset border-t border-border-divider p-[0.75rem] space-y-[0.5rem]">
          {hasContributors && (
            <div className="space-y-[0.375rem]">
              <div className="rpg-label flex items-center gap-[0.375rem]">
                <Sparkles className="w-[0.9em] h-[0.9em] text-accent" />
                <span>{t('household.buffs.activeContributorsHeader')}</span>
              </div>

              <div className="flex flex-col gap-[0.375rem]">
                {buff.contributors.map((c) => (
                  <div
                    key={c.formId}
                    onClick={() => onNpcClick?.(c.formId)}
                    className="obs-plate obs-plate-interactive p-[0.5rem] flex flex-col gap-[0.3125rem]"
                  >
                    <div className="flex items-center justify-between gap-[0.5rem]">
                      <div className="flex items-center gap-[0.375rem] min-w-0">
                        <User className="w-[1em] h-[1em] text-accent shrink-0" />
                        <span className="text-xs font-semibold text-foreground-primary truncate">
                          {c.name}
                        </span>
                        <TechnicalBadge formId={c.formId} />
                      </div>
                      <span className="text-xs font-mono font-bold text-accent-bright bg-accent-soft px-[0.375rem] py-[0.0625rem] rounded-sm border border-border-strong shrink-0">
                        +{c.multiplier.toFixed(2)}×
                      </span>
                    </div>

                    <div className="flex items-center justify-between gap-[0.5rem] text-[0.6875rem]">
                      <div className="flex items-center gap-[0.375rem] flex-wrap">
                        {c.rank !== undefined && (
                          <span className="text-foreground-muted">
                            {t('household.buffs.rankLabel')}{' '}
                            <strong className="text-accent font-mono">
                              {getRankName(c.rank)} (×{c.rankMultiplier?.toFixed(2)})
                            </strong>
                          </span>
                        )}
                        <span className="text-foreground-muted">
                          {t('household.buffs.affectionLabel')}{' '}
                          <strong className="text-foreground-primary font-mono">
                            {Math.round(c.affection)}/100 (×{c.affectionMultiplier.toFixed(2)})
                          </strong>
                        </span>
                      </div>

                      {c.isFollower && (
                        <Badge variant="success">
                          {t('household.buffs.activeFollowerBadge')}
                        </Badge>
                      )}
                    </div>
                  </div>
                ))}
              </div>
            </div>
          )}

          {hasPotentialSpouses && (
            <div className="space-y-[0.375rem] pt-[0.25rem]">
              <div className="rpg-label flex items-center gap-[0.375rem]">
                <UserPlus className="w-[0.9em] h-[0.9em] text-foreground-secondary" />
                <span>{t('household.buffs.availableAtHomeHeader')}</span>
              </div>

              <div className="flex flex-col gap-[0.375rem]">
                {buff.potentialSpouses?.map((p) => (
                  <div
                    key={p.formId}
                    onClick={() => onNpcClick?.(p.formId)}
                    className="obs-plate obs-plate-interactive p-[0.5rem] flex flex-col gap-[0.25rem] opacity-85"
                  >
                    <div className="flex items-center justify-between gap-[0.5rem]">
                      <div className="flex items-center gap-[0.375rem] min-w-0">
                        <User className="w-[1em] h-[1em] text-foreground-muted shrink-0" />
                        <span className="text-xs font-semibold text-foreground-secondary truncate">
                          {p.name}
                        </span>
                        <TechnicalBadge formId={p.formId} />
                      </div>
                      <span className="text-[0.625rem] text-foreground-muted shrink-0">
                        {t('household.buffs.atHomeNotFollowing')}
                      </span>
                    </div>
                    <div className="flex items-center gap-[0.5rem] text-[0.6875rem] flex-wrap">
                      <span className="text-foreground-muted">
                        {t('household.buffs.affectionLabel')}{' '}
                        <strong className="text-foreground-primary font-mono">
                          {Math.round(p.affection)}/100
                        </strong>
                      </span>
                      <span className="text-accent-bright font-mono">
                        {t('household.buffs.potentialMultiplier', {
                          multiplier: p.affectionMultiplier.toFixed(2),
                        })}
                      </span>
                      <span className="text-foreground-muted italic">
                        {t('household.buffs.recruitHint')}
                      </span>
                    </div>
                  </div>
                ))}
              </div>
            </div>
          )}
        </div>
      )}
    </div>
  )
}
