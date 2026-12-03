import React, { useState } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { AffectionBar } from '../shared/AffectionBar'
import { StatusBadge, getStatusIconUrl } from '../shared/StatusBadge'
import { NpcTraitBadges, parseSocialClass } from '../shared/TraitIcons'
import { RadialGauge } from '../shared/RadialGauge'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { BUFF_ICON_MAP } from '../partners/BuffCard'
import { RelationshipStatus, SocialClass } from '../../types'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { useTranslation } from '../../i18n'
import { ArrowRight, ArrowUpDown, AlertTriangle, Heart } from 'lucide-react'

export const HierarchyDisplay: React.FC = () => {
  const { t, tp } = useTranslation()
  const hierarchyRanks = useMarasStore((s) => s.hierarchyRanks)
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const relationships = useMarasStore((s) => s.relationships)
  const affectionData = useMarasStore((s) => s.affectionData)
  const householdBuffs = useMarasStore((s) => s.householdBuffs)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)
  const setActiveTab = useMarasStore((s) => s.setActiveTab)
  const setActiveSubSection = useMarasStore((s) => s.setActiveSubSection)

  const [sortAsc, setSortAsc] = useState(false)

  const rankSlots = [
    { roman: 'I', label: t('overview.hierarchy.rank1') },
    { roman: 'II', label: t('overview.hierarchy.rank2') },
    { roman: 'III', label: t('overview.hierarchy.rank3') },
  ]

  const rankedSet = new Set(hierarchyRanks.filter(Boolean))

  // All active romantic partners (for accurate overall affection health stats)
  const allActivePartners = relationships
    .filter(
      (r) =>
        (r.actorA === PLAYER_FORM_ID || r.actorB === PLAYER_FORM_ID) &&
        (r.status === RelationshipStatus.Married ||
          r.status === RelationshipStatus.Engaged ||
          r.status === RelationshipStatus.Dating ||
          r.status === RelationshipStatus.Lover),
    )
    .map((r) => {
      const partnerId = r.actorA === PLAYER_FORM_ID ? r.actorB : r.actorA
      return {
        partnerId,
        npc: npcProfiles.get(partnerId),
        status: r.status,
        affection: affectionData.get(partnerId)?.permanent ?? 0,
      }
    })
    .filter((p) => Boolean(p.npc))

  const avgAffection =
    allActivePartners.length > 0
      ? Math.round(
          allActivePartners.reduce((sum, p) => sum + p.affection, 0) / allActivePartners.length,
        )
      : 0
  const lowAffectionCount = allActivePartners.filter((p) => p.affection < 35).length

  // Non-ranked active romantic partners (Dating, Lovers, Engaged, 4th+ spouses)
  const otherActivePartners = allActivePartners
    .filter((p) => !rankedSet.has(p.partnerId))
    .sort((a, b) => (sortAsc ? a.affection - b.affection : b.affection - a.affection))

  const getSpouseBuff = (socialClassVal: SocialClass | number | string | undefined) => {
    if (socialClassVal === undefined || !householdBuffs?.permanentBuffs) return null
    const parsed = parseSocialClass(socialClassVal)
    const key = (SocialClass[parsed] || '').toLowerCase()
    return (
      householdBuffs.permanentBuffs.find((b) => b.id.toLowerCase() === key && b.isActive) || null
    )
  }

  return (
    <section className="space-y-[0.75rem]">
      <div className="flex items-center justify-between gap-[0.5rem]">
        <h3 className="rpg-title text-xs text-accent">
          {t('overview.hierarchy.title')}
        </h3>
        <span className="text-xs text-foreground-muted">{t('overview.hierarchy.subtitle')}</span>
      </div>

      <div className="cq-hero-row">
        {rankSlots.map((slot, idx) => {
          const formId = hierarchyRanks[idx]
          const npc = formId ? npcProfiles.get(formId) : null
          const affection = formId ? affectionData.get(formId)?.permanent ?? 0 : 0
          const activeBuff = npc ? getSpouseBuff(npc.socialClass) : null
          const buffIcon = activeBuff
            ? BUFF_ICON_MAP[activeBuff.id.toLowerCase()]
            : undefined

          if (!npc) {
            return (
              <div
                key={idx}
                className="obs-plate p-[1rem] flex flex-col items-center justify-center text-center gap-[0.5rem] opacity-60"
              >
                <span className="medallion w-[2.75rem] h-[2.75rem]">
                  <span className="rpg-title text-xs text-foreground-muted">{slot.roman}</span>
                </span>
                <div className="rpg-label">{slot.label}</div>
                <div className="text-[0.6875rem] text-foreground-muted italic">
                  {t('overview.hierarchy.unassignedSlot')}
                </div>
              </div>
            )
          }

          const isLead = idx === 0
          return (
            <div
              key={idx}
              onClick={() => openNpcDetail(formId)}
              className={`${
                isLead ? 'obs-plate-hero' : 'obs-plate obs-plate-interactive'
              } p-[1rem] cursor-pointer flex items-center gap-[0.875rem]`}
            >
              <RadialGauge
                value={affection}
                sizeRem={isLead ? 5 : 4}
                iconUrl={getStatusIconUrl(RelationshipStatus.Married)}
                iconAlt={npc.name}
                tone="affection"
              />

              <div className="flex-1 min-w-0 space-y-[0.4375rem]">
                <div className="flex items-start justify-between gap-[0.5rem] flex-wrap">
                  <div className="min-w-0">
                    <div className="flex items-center gap-[0.375rem] flex-wrap">
                      <span className="px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-accent-soft text-accent-bright border border-border-strong">
                        {slot.label}
                      </span>
                      <TechnicalBadge formId={npc.formId} pluginName={npc.pluginName} />
                    </div>
                    <div className="text-base font-bold text-foreground-primary tracking-wide truncate mt-[0.2rem]">
                      {npc.name}
                    </div>
                    <div className="text-xs text-foreground-secondary truncate">
                      {npc.race} · {npc.currentHome || t('shared.noHomeSet')}
                    </div>
                  </div>

                  {isLead && activeBuff && (
                    <div className="flex items-center gap-[0.4375rem] px-[0.55rem] py-[0.3125rem] rounded-sm bg-panel-inset border border-border-subtle shrink-0">
                      {buffIcon && (
                        <img
                          src={buffIcon}
                          alt={activeBuff.name}
                          className="maras-icon-blend w-[1.5rem] h-[1.5rem]"
                        />
                      )}
                      <div className="leading-tight">
                        <div className="text-xs rpg-num text-accent-bright">
                          +{Math.round(Math.abs(activeBuff.effectiveValue))}
                          {activeBuff.unit === '%' ? '%' : ` ${activeBuff.unit}`}
                        </div>
                        <div className="text-[0.625rem] text-foreground-muted truncate max-w-[7.5rem]">
                          {activeBuff.name}
                        </div>
                      </div>
                    </div>
                  )}
                </div>

                <div className="flex items-center justify-between gap-[0.5rem] flex-wrap">
                  <NpcTraitBadges npc={npc} size="sm" showIconOnly={!isLead} />
                  <span className="text-[0.6875rem] font-semibold text-accent">→</span>
                </div>
              </div>
            </div>
          )
        })}
      </div>

      {/* Non-ranked active romantic partners — bounded scrollable ledger (scales identically for 3 or 30+ spouses) */}
      {otherActivePartners.length > 0 && (
        <div className="space-y-[0.5rem] pt-[0.25rem]">
          <div className="flex items-center justify-between gap-[0.5rem]">
            <div className="rpg-label flex items-center gap-[0.375rem]">
              <span>{t('overview.affection.title')}</span>
              <span className="text-foreground-muted font-normal">
                ({otherActivePartners.length})
              </span>
            </div>
            <button
              type="button"
              onClick={() => {
                setActiveTab('household')
                setActiveSubSection('all')
              }}
              className="text-xs font-semibold text-foreground-secondary hover:text-accent-bright inline-flex items-center gap-[0.25rem] cursor-pointer transition-colors"
            >
              <span>{t('layout.subNav.household.all')}</span>
              <ArrowRight className="w-[0.875em] h-[0.875em]" />
            </button>
          </div>

          <div className="obs-plate overflow-hidden">
            {/* Compact Aggregate Pulse Strip + Sort Toggle */}
            <div className="px-[0.75rem] py-[0.4375rem] bg-panel-inset/65 border-b border-border-divider flex items-center justify-between gap-[0.5rem] flex-wrap text-[0.6875rem]">
              <div className="flex items-center gap-[0.75rem] flex-wrap">
                <span className="inline-flex items-center gap-[0.3rem] text-foreground-secondary">
                  <Heart className="w-[0.85em] h-[0.85em] text-accent shrink-0" />
                  <strong className="rpg-num text-accent-bright">
                    {t('overview.affection.average', { value: avgAffection })}
                  </strong>
                </span>
                <span className="text-foreground-muted">
                  {tp('overview.affection.partnersTracked', allActivePartners.length)}
                </span>
                {lowAffectionCount > 0 && (
                  <span className="inline-flex items-center gap-[0.25rem] px-[0.4375rem] py-[0.0625rem] rounded-sm bg-status-warning/15 border border-status-warning/40 text-status-warning font-semibold">
                    <AlertTriangle className="w-[0.85em] h-[0.85em] shrink-0" />
                    <span>
                      {tp('overview.affection.lowCount', lowAffectionCount)}
                    </span>
                  </span>
                )}
              </div>

              <button
                type="button"
                onClick={() => setSortAsc((v) => !v)}
                className="inline-flex items-center gap-[0.25rem] px-[0.4375rem] py-[0.125rem] rounded-sm bg-panel border border-border-divider hover:border-border-accent text-[0.6875rem] text-foreground-secondary hover:text-accent-bright transition-colors cursor-pointer"
              >
                <ArrowUpDown className="w-[0.8em] h-[0.8em]" />
                <span>
                  {sortAsc
                    ? t('overview.affection.sortLowest')
                    : t('overview.affection.sortHighest')}
                </span>
              </button>
            </div>

            {/* Adaptive Multi-Column Bounded Scroll Grid (max 3 visible rows, scrolls smoothly for 30+ spouses) */}
            <div className="max-h-[10.5rem] overflow-y-auto p-[0.5rem]">
              <div className="grid grid-cols-[repeat(auto-fill,minmax(15.5rem,1fr))] gap-[0.4375rem]">
                {otherActivePartners.map(({ partnerId, npc, status, affection }) => (
                  <button
                    key={partnerId}
                    type="button"
                    onClick={() => openNpcDetail(partnerId)}
                    className="w-full text-left px-[0.625rem] py-[0.4375rem] rounded-sm bg-panel-inset/60 border border-border-divider hover:border-border-accent hover:bg-accent-faint transition-colors cursor-pointer flex items-center gap-[0.5625rem]"
                  >
                    <StatusBadge status={status} size="1.625rem" />
                    <div className="min-w-0 flex-1">
                      <div className="flex items-center gap-[0.3125rem] min-w-0">
                        <span className="text-xs font-semibold text-foreground-primary truncate">
                          {npc?.name}
                        </span>
                        <TechnicalBadge formId={npc?.formId} pluginName={npc?.pluginName} />
                      </div>
                      <div className="text-[0.6875rem] text-foreground-muted truncate">
                        {npc?.race} · {npc?.currentHome || t('shared.noHomeSet')}
                      </div>
                    </div>
                    <div className="w-[5.75rem] shrink-0">
                      <AffectionBar value={affection} size="sm" />
                    </div>
                  </button>
                ))}
              </div>
            </div>
          </div>
        </div>
      )}
    </section>
  )
}
