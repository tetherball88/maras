import React from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { RelationshipStatus } from '../../types'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { StatusIcon } from '../shared/StatusBadge'
import { isActorChild } from '../../utils/childUtils'
import { useTranslation } from '../../i18n'

export const StatCards: React.FC = () => {
  const { t } = useTranslation()
  const relationships = useMarasStore((s) => s.relationships)
  const childrenMap = useMarasStore((s) => s.children)
  const playerHomes = useMarasStore((s) => s.playerHomes)
  const householdBuffs = useMarasStore((s) => s.householdBuffs)
  const setActiveTab = useMarasStore((s) => s.setActiveTab)
  const setActiveSubSection = useMarasStore((s) => s.setActiveSubSection)

  const getCount = (status: RelationshipStatus) =>
    relationships.filter(
      (r) =>
        r.status === status && (r.actorA === PLAYER_FORM_ID || r.actorB === PLAYER_FORM_ID),
    ).length

  const marriedCount = getCount(RelationshipStatus.Married)
  const datingCount = getCount(RelationshipStatus.Dating)
  const loverCount = getCount(RelationshipStatus.Lover)
  const engagedCount = getCount(RelationshipStatus.Engaged)
  const divorcedCount = getCount(RelationshipStatus.Divorced)

  const totalBonds = marriedCount + datingCount + loverCount + engagedCount + divorcedCount
  const childCount = Array.from(childrenMap.values()).filter((c) =>
    isActorChild(c, PLAYER_FORM_ID),
  ).length
  const homeCount = playerHomes.length
  const permTotal = householdBuffs?.permanentBuffs?.length ?? 8
  const permActive =
    householdBuffs?.activePermanentCount ??
    householdBuffs?.permanentBuffs?.filter((b) => b.isActive).length ??
    0
  const firstActiveBuff = householdBuffs?.permanentBuffs?.find((b) => b.isActive)

  const jump = (tab: string, sub?: string) => {
    setActiveTab(tab)
    if (sub) setActiveSubSection(sub)
  }

  const bondItems = [
    {
      status: RelationshipStatus.Married,
      label: t('overview.stats.married'),
      count: marriedCount,
      colorClass: 'text-accent-bright',
    },
    {
      status: RelationshipStatus.Dating,
      label: t('overview.stats.dating'),
      count: datingCount,
      colorClass: 'text-status-success',
    },
    {
      status: RelationshipStatus.Lover,
      label: t('overview.stats.lovers'),
      count: loverCount,
      colorClass: 'text-status-rose',
    },
    {
      status: RelationshipStatus.Engaged,
      label: t('overview.stats.engaged'),
      count: engagedCount,
      colorClass: 'text-status-warning',
    },
    {
      status: RelationshipStatus.Divorced,
      label: t('overview.stats.divorced'),
      count: divorcedCount,
      colorClass: 'text-status-danger',
    },
  ]

  return (
    <div className="flex flex-wrap items-center justify-between gap-[1rem] pb-[0.875rem] border-b border-border-divider">
      {/* Left: Icon-Driven Bond Counters + Visual Ratio Bar */}
      <div className="space-y-[0.5rem]">
        <div className="flex flex-wrap items-center gap-[1rem]">
          {bondItems.map((item) => (
            <button
              key={item.status}
              type="button"
              onClick={() => jump('household', 'all')}
              className="flex items-center gap-[0.5rem] bg-transparent border-0 p-0 cursor-pointer group"
            >
              <StatusIcon
                status={item.status}
                size="2rem"
                glow={item.count > 0}
                showTooltip={false}
                className={item.count === 0 ? 'opacity-50' : ''}
              />
              <div className="text-left leading-tight">
                <div
                  className={`rpg-num text-base ${
                    item.count > 0 ? item.colorClass : 'text-foreground-muted'
                  }`}
                >
                  {item.count}
                </div>
                <div className="rpg-label text-[0.625rem] group-hover:text-foreground-secondary transition-colors">
                  {item.label}
                </div>
              </div>
            </button>
          ))}
        </div>

        {/* Segmented Bond Spectrum Ratio Bar */}
        <div className="flex items-center gap-[0.125rem] h-[0.25rem] w-[16rem] max-w-full rounded-full overflow-hidden bg-panel-inset">
          {totalBonds > 0 ? (
            <>
              {marriedCount > 0 && (
                <div
                  style={{ width: `${(marriedCount / totalBonds) * 100}%` }}
                  className="h-full bg-gradient-to-r from-accent-deep to-accent-bright"
                />
              )}
              {datingCount > 0 && (
                <div
                  style={{ width: `${(datingCount / totalBonds) * 100}%` }}
                  className="h-full bg-status-success"
                />
              )}
              {loverCount > 0 && (
                <div
                  style={{ width: `${(loverCount / totalBonds) * 100}%` }}
                  className="h-full bg-status-rose"
                />
              )}
              {engagedCount > 0 && (
                <div
                  style={{ width: `${(engagedCount / totalBonds) * 100}%` }}
                  className="h-full bg-status-warning"
                />
              )}
              {divorcedCount > 0 && (
                <div
                  style={{ width: `${(divorcedCount / totalBonds) * 100}%` }}
                  className="h-full bg-status-danger"
                />
              )}
            </>
          ) : (
            <div className="w-full h-full bg-border-divider opacity-40" />
          )}
        </div>
      </div>

      {/* Right: Hearth Vitals */}
      <div className="flex items-center gap-[1.125rem] flex-wrap">
        <button
          type="button"
          onClick={() => jump('household', 'children')}
          className="text-right bg-transparent border-0 p-0 cursor-pointer group"
        >
          <div className="rpg-label group-hover:text-foreground-secondary transition-colors">
            {t('layout.subNav.household.children')}
          </div>
          <div className="rpg-num text-lg text-foreground-primary">{childCount}</div>
        </button>

        <div className="w-[0.0625rem] h-[2rem] bg-border-divider" />

        <button
          type="button"
          onClick={() => jump('household', 'properties')}
          className="text-right bg-transparent border-0 p-0 cursor-pointer group"
        >
          <div className="rpg-label group-hover:text-foreground-secondary transition-colors">
            {t('layout.subNav.household.properties')}
          </div>
          <div className="rpg-num text-lg text-foreground-primary">{homeCount}</div>
        </button>

        <div className="w-[0.0625rem] h-[2rem] bg-border-divider" />

        <button
          type="button"
          onClick={() => jump('household', 'buffs')}
          className="flex items-center gap-[0.5rem] bg-transparent border-0 p-0 cursor-pointer group"
        >
          <div className="text-right">
            <div className="rpg-label group-hover:text-foreground-secondary transition-colors">
              {t('layout.subNav.household.buffs')}
            </div>
            <div className="rpg-num text-lg text-status-success">
              {permActive} / {permTotal}
            </div>
          </div>
          {firstActiveBuff && (
            <span className="medallion medallion-glow w-[2.25rem] h-[2.25rem]">
              <img
                src={`./assets/icons/buffs/${
                  firstActiveBuff.id.toLowerCase() === 'middle'
                    ? 'steady_kinship'
                    : firstActiveBuff.id.toLowerCase() === 'nobles'
                      ? 'aristocratic_favor'
                      : firstActiveBuff.id.toLowerCase() === 'religious'
                        ? 'blessing_of_the_union'
                        : firstActiveBuff.id.toLowerCase() === 'poverty'
                          ? 'enduring_hearts'
                          : firstActiveBuff.id.toLowerCase() === 'wealthy'
                            ? 'merchants_dowry'
                            : firstActiveBuff.id.toLowerCase() === 'working'
                              ? 'labors_legacy'
                              : firstActiveBuff.id.toLowerCase() === 'rulers'
                                ? 'speech_of_sovereigns'
                                : 'kiss_of_the_knife'
                }.png`}
                alt={firstActiveBuff.name}
                className="maras-icon-blend w-[72%] h-[72%]"
              />
            </span>
          )}
        </button>
      </div>
    </div>
  )
}
