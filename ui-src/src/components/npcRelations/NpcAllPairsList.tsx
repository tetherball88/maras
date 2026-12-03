import React, { useMemo, useState } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { AffairStatus, RelationshipPair, RelationshipStatus } from '../../types'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { StatusIcon, getStatusLabel } from '../shared/StatusBadge'
import { NpcTraitBadges } from '../shared/TraitIcons'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { SearchInput } from '../shared/SearchInput'
import { SelectInput } from '../shared/SelectInput'
import { VirtualList } from '../shared/VirtualList'
import { formatGameDay } from '../../utils/dateUtils'
import { areSameFormId } from '../../utils/statusAvailability'
import { isActorChild } from '../../utils/childUtils'
import { AppTooltip } from '../shared/AppTooltip'
import { Baby, Clock, Crown, Flame, Trash2, Users } from 'lucide-react'
import { useTranslation } from '../../i18n'

type PairScopeFilter = 'all' | 'npcOnly' | 'player'
type PairStatusFilter =
  | 'active'
  | 'married'
  | 'engaged'
  | 'dating'
  | 'lover'
  | 'past'
  | 'candidates'
type PairSortMode = 'recent' | 'status' | 'name'

interface EnrichedPair {
  pair: RelationshipPair
  nameA: string
  nameB: string
  homeA: string
  homeB: string
  involvesPlayer: boolean
  lastTimestamp: number | null
  sharedChildrenCount: number
  hasExpectingChild: boolean
  isAffairPair: boolean
}

const ACTIVE_STATUSES = new Set<RelationshipStatus>([
  RelationshipStatus.Married,
  RelationshipStatus.Engaged,
  RelationshipStatus.Dating,
  RelationshipStatus.Lover,
])

const PAST_STATUSES = new Set<RelationshipStatus>([
  RelationshipStatus.Divorced,
  RelationshipStatus.Jilted,
  RelationshipStatus.ExDating,
  RelationshipStatus.ExLover,
])

const STATUS_RANK: RelationshipStatus[] = [
  RelationshipStatus.Married,
  RelationshipStatus.Engaged,
  RelationshipStatus.Dating,
  RelationshipStatus.Lover,
  RelationshipStatus.Divorced,
  RelationshipStatus.Jilted,
  RelationshipStatus.ExDating,
  RelationshipStatus.ExLover,
  RelationshipStatus.Candidate,
]

export const NpcAllPairsList: React.FC = () => {
  const { t, tp, revision } = useTranslation()
  void revision

  const relationships = useMarasStore((s) => s.relationships)
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const children = useMarasStore((s) => s.children)
  const cheatingRecords = useMarasStore((s) => s.cheatingRecords)
  const currentGameDay = useMarasStore((s) => s.currentGameDay)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)
  const setNpcDetailPartnerId = useMarasStore((s) => s.setNpcDetailPartnerId)
  const removeRelationship = useMarasStore((s) => s.removeRelationship)

  const [search, setSearch] = useState('')
  const [scopeFilter, setScopeFilter] = useState<PairScopeFilter>('all')
  const [statusFilter, setStatusFilter] = useState<PairStatusFilter>('active')
  const [sortMode, setSortMode] = useState<PairSortMode>('recent')

  const getActorName = (id: string) => {
    if (areSameFormId(id, PLAYER_FORM_ID)) {
      return npcProfiles.get(PLAYER_FORM_ID)?.name || t('shared.playerFallback')
    }
    return (
      npcProfiles.get(id)?.name || t('npcRelations.allPairs.npcShortFallback', { id: id.slice(-6) })
    )
  }

  const enrichedPairs = useMemo<EnrichedPair[]>(() => {
    const allChildren = Array.from(children.values())

    return relationships
      .filter((rel) => rel.status !== RelationshipStatus.Unknown)
      .map((pair) => {
        const isAPlayer = areSameFormId(pair.actorA, PLAYER_FORM_ID)
        const isBPlayer = areSameFormId(pair.actorB, PLAYER_FORM_ID)
        const profileA = !isAPlayer ? npcProfiles.get(pair.actorA) : undefined
        const profileB = !isBPlayer ? npcProfiles.get(pair.actorB) : undefined

        const lastTimestamp =
          pair.statusHistory && pair.statusHistory.length > 0
            ? pair.statusHistory[pair.statusHistory.length - 1].timestamp
            : null

        let sharedChildrenCount = 0
        let hasExpectingChild = false
        for (const c of allChildren) {
          if (isActorChild(c, pair.actorA) && isActorChild(c, pair.actorB)) {
            if (c.stage === 'unborn') {
              hasExpectingChild = true
            } else {
              sharedChildrenCount++
            }
          }
        }

        const isAffairPair = cheatingRecords.some((rec) => {
          if (rec.affairStatus === AffairStatus.Allowed) return false
          return (
            (areSameFormId(rec.cheaterId, pair.actorA) &&
              areSameFormId(rec.affairPartnerId, pair.actorB)) ||
            (areSameFormId(rec.cheaterId, pair.actorB) &&
              areSameFormId(rec.affairPartnerId, pair.actorA))
          )
        })

        return {
          pair,
          nameA: getActorName(pair.actorA),
          nameB: getActorName(pair.actorB),
          homeA: profileA?.currentHome || profileA?.originalHome || '',
          homeB: profileB?.currentHome || profileB?.originalHome || '',
          involvesPlayer: isAPlayer || isBPlayer,
          lastTimestamp,
          sharedChildrenCount,
          hasExpectingChild,
          isAffairPair,
        }
      })
  }, [relationships, npcProfiles, children, cheatingRecords, t])

  // Scope counts (based on current statusFilter or all non-candidates)
  const scopeCounts = useMemo(() => {
    let all = 0
    let npcOnly = 0
    let player = 0
    for (const item of enrichedPairs) {
      if (item.pair.status === RelationshipStatus.Candidate && statusFilter !== 'candidates') {
        continue
      }
      all++
      if (item.involvesPlayer) player++
      else npcOnly++
    }
    return { all, npcOnly, player }
  }, [enrichedPairs, statusFilter])

  // Status counts within active scope
  const statusCounts = useMemo(() => {
    let active = 0
    let married = 0
    let engaged = 0
    let dating = 0
    let lover = 0
    let past = 0
    let candidates = 0

    for (const item of enrichedPairs) {
      if (scopeFilter === 'npcOnly' && item.involvesPlayer) continue
      if (scopeFilter === 'player' && !item.involvesPlayer) continue

      const st = item.pair.status
      if (ACTIVE_STATUSES.has(st)) active++
      if (st === RelationshipStatus.Married) married++
      else if (st === RelationshipStatus.Engaged) engaged++
      else if (st === RelationshipStatus.Dating) dating++
      else if (st === RelationshipStatus.Lover) lover++
      else if (PAST_STATUSES.has(st)) past++
      else if (st === RelationshipStatus.Candidate) candidates++
    }

    return { active, married, engaged, dating, lover, past, candidates }
  }, [enrichedPairs, scopeFilter])

  const filteredAndSorted = useMemo(() => {
    const q = search.trim().toLowerCase()

    const filtered = enrichedPairs.filter((item) => {
      if (scopeFilter === 'npcOnly' && item.involvesPlayer) return false
      if (scopeFilter === 'player' && !item.involvesPlayer) return false

      const st = item.pair.status
      if (statusFilter === 'active' && !ACTIVE_STATUSES.has(st)) return false
      if (statusFilter === 'married' && st !== RelationshipStatus.Married) return false
      if (statusFilter === 'engaged' && st !== RelationshipStatus.Engaged) return false
      if (statusFilter === 'dating' && st !== RelationshipStatus.Dating) return false
      if (statusFilter === 'lover' && st !== RelationshipStatus.Lover) return false
      if (statusFilter === 'past' && !PAST_STATUSES.has(st)) return false
      if (statusFilter === 'candidates' && st !== RelationshipStatus.Candidate) return false

      if (q) {
        const hay = `${item.nameA} ${item.nameB} ${item.pair.actorA} ${item.pair.actorB} ${item.homeA} ${item.homeB}`.toLowerCase()
        if (!hay.includes(q)) return false
      }
      return true
    })

    const rankOf = (s: RelationshipStatus) => {
      const idx = STATUS_RANK.indexOf(s)
      return idx === -1 ? 99 : idx
    }

    return [...filtered].sort((a, b) => {
      if (sortMode === 'status') {
        const rDiff = rankOf(a.pair.status) - rankOf(b.pair.status)
        if (rDiff !== 0) return rDiff
        return (b.lastTimestamp ?? -999999) - (a.lastTimestamp ?? -999999)
      }
      if (sortMode === 'name') {
        const nDiff = a.nameA.localeCompare(b.nameA)
        return nDiff !== 0 ? nDiff : a.nameB.localeCompare(b.nameB)
      }
      // Default: Most Recent first
      const tDiff = (b.lastTimestamp ?? -999999) - (a.lastTimestamp ?? -999999)
      if (Math.abs(tDiff) > 0.0001) return tDiff
      return rankOf(a.pair.status) - rankOf(b.pair.status)
    })
  }, [enrichedPairs, scopeFilter, statusFilter, search, sortMode])

  const getStatusTextTone = (status: RelationshipStatus) => {
    if (status === RelationshipStatus.Married) return 'text-accent-bright'
    if (status === RelationshipStatus.Dating) return 'text-status-success'
    if (status === RelationshipStatus.Lover) return 'text-status-rose'
    if (status === RelationshipStatus.Engaged) return 'text-status-warning'
    if (PAST_STATUSES.has(status)) return 'text-status-danger'
    return 'text-foreground-muted'
  }

  const inspectPairBond = (pair: RelationshipPair) => {
    const isAPlayer = areSameFormId(pair.actorA, PLAYER_FORM_ID)
    const primary = isAPlayer ? pair.actorB : pair.actorA
    const secondary = isAPlayer ? pair.actorA : pair.actorB
    openNpcDetail(primary)
    setNpcDetailPartnerId(secondary)
  }

  const statusPills: Array<{ id: PairStatusFilter; label: string; count: number; show: boolean }> = [
    { id: 'active', label: t('npcRelations.allPairs.filterActive'), count: statusCounts.active, show: true },
    {
      id: 'married',
      label: getStatusLabel(RelationshipStatus.Married),
      count: statusCounts.married,
      show: statusCounts.married > 0,
    },
    {
      id: 'engaged',
      label: getStatusLabel(RelationshipStatus.Engaged),
      count: statusCounts.engaged,
      show: statusCounts.engaged > 0,
    },
    {
      id: 'dating',
      label: getStatusLabel(RelationshipStatus.Dating),
      count: statusCounts.dating,
      show: statusCounts.dating > 0,
    },
    {
      id: 'lover',
      label: getStatusLabel(RelationshipStatus.Lover),
      count: statusCounts.lover,
      show: statusCounts.lover > 0,
    },
    {
      id: 'past',
      label: t('npcRelations.allPairs.filterPast'),
      count: statusCounts.past,
      show: statusCounts.past > 0,
    },
    {
      id: 'candidates',
      label: getStatusLabel(RelationshipStatus.Candidate),
      count: statusCounts.candidates,
      show: statusCounts.candidates > 0,
    },
  ]

  const sortOptions = [
    { value: 'recent', label: t('npcRelations.allPairs.sortRecent') },
    { value: 'status', label: t('npcRelations.allPairs.sortStatus') },
    { value: 'name', label: t('npcRelations.allPairs.sortName') },
  ]

  return (
    <div className="flex-1 flex flex-col h-full overflow-hidden gap-[0.6875rem]">
      {/* Row 1: Title + Scope Segmented Control + Sort */}
      <div className="flex flex-wrap items-center justify-between gap-[0.5rem] shrink-0">
        <div className="flex items-center gap-[0.5rem] flex-wrap">
          <h2 className="rpg-title text-xs text-accent">{t('npcRelations.allPairs.title')}</h2>
          <span className="text-xs rpg-num text-foreground-muted">
            {t('npcRelations.allPairs.pairsCount', {
              filtered: filteredAndSorted.length,
              total: enrichedPairs.length,
            })}
          </span>
        </div>

        <div className="flex items-center gap-[0.4375rem] flex-wrap">
          {/* Scope Segmented Toggle: All | NPC–NPC | With Player */}
          <div className="inline-flex rounded-sm border border-border-subtle bg-panel p-[0.125rem]">
            {(
              [
                { id: 'all', label: t('npcRelations.allPairs.scopeAll'), count: scopeCounts.all },
                {
                  id: 'npcOnly',
                  label: t('npcRelations.allPairs.scopeNpcOnly'),
                  count: scopeCounts.npcOnly,
                },
                {
                  id: 'player',
                  label: t('npcRelations.allPairs.scopePlayer'),
                  count: scopeCounts.player,
                },
              ] as const
            ).map((sc) => (
              <button
                key={sc.id}
                type="button"
                onClick={() => setScopeFilter(sc.id)}
                className={`inline-flex items-center gap-[0.25rem] px-[0.5rem] py-[0.1875rem] rounded-sm text-[0.6875rem] font-semibold transition-colors cursor-pointer ${
                  scopeFilter === sc.id
                    ? 'bg-accent-soft text-accent-bright shadow-glow'
                    : 'text-foreground-secondary hover:text-foreground-primary'
                }`}
              >
                <span>{sc.label}</span>
                <span className="rpg-num opacity-75">({sc.count})</span>
              </button>
            ))}
          </div>

          <SelectInput
            value={sortMode}
            options={sortOptions}
            onChange={(v) => setSortMode(v as PairSortMode)}
            className="h-[1.875rem] text-xs"
          />
        </div>
      </div>

      {/* Row 2: Search + Status Filter Pills */}
      <div className="flex flex-wrap items-center gap-[0.5rem] pb-[0.5625rem] border-b border-border-divider shrink-0">
        <SearchInput
          value={search}
          placeholder={t('npcRelations.allPairs.searchPlaceholder')}
          onChange={setSearch}
          className="flex-1 min-w-[12rem] max-w-[19rem]"
        />

        <div className="flex items-center gap-[0.3125rem] flex-wrap">
          {statusPills
            .filter((p) => p.show)
            .map((pill) => {
              const isActive = statusFilter === pill.id
              return (
                <button
                  key={pill.id}
                  type="button"
                  onClick={() => setStatusFilter(pill.id)}
                  className={`inline-flex items-center gap-[0.3125rem] px-[0.5625rem] py-[0.25rem] rounded-sm border text-xs font-semibold transition-colors cursor-pointer ${
                    isActive
                      ? 'bg-accent-soft text-accent-bright border-border-accent shadow-glow'
                      : 'bg-panel text-foreground-secondary border-border-subtle hover:border-border-strong hover:text-foreground-primary'
                  }`}
                >
                  <span>{pill.label}</span>
                  <span className="rpg-num text-[0.6875rem] opacity-80">({pill.count})</span>
                </button>
              )
            })}
        </div>
      </div>

      {/* Virtualized Visual Relationship Bond Plates */}
      {filteredAndSorted.length === 0 ? (
        <div className="flex-1 obs-plate flex flex-col items-center justify-center py-[3rem] text-center gap-[0.5rem]">
          <Users className="w-[2em] h-[2em] text-foreground-muted" />
          <div className="text-sm font-semibold text-foreground-secondary">
            {t('npcRelations.allPairs.emptyTitle')}
          </div>
          <div className="text-xs text-foreground-muted">
            {t('npcRelations.allPairs.emptySubtitle')}
          </div>
        </div>
      ) : (
        <VirtualList
          items={filteredAndSorted}
          estimateSize={82}
          overscan={8}
          className="flex-1 min-h-0 pr-[0.5rem] overflow-y-auto"
          renderItem={(item) => {
            const {
              pair,
              nameA,
              nameB,
              lastTimestamp,
              sharedChildrenCount,
              hasExpectingChild,
              isAffairPair,
            } = item
            const isAPlayer = areSameFormId(pair.actorA, PLAYER_FORM_ID)
            const isBPlayer = areSameFormId(pair.actorB, PLAYER_FORM_ID)
            const profileA = !isAPlayer ? npcProfiles.get(pair.actorA) : null
            const profileB = !isBPlayer ? npcProfiles.get(pair.actorB) : null
            const isActiveBond = ACTIVE_STATUSES.has(pair.status)
            const hasPairMeta = Boolean(
              (pair.isOpen && isActiveBond) ||
                isAffairPair ||
                sharedChildrenCount > 0 ||
                hasExpectingChild,
            )

            return (
              <div className="obs-plate obs-plate-interactive px-[0.875rem] py-[0.625rem] cq-pair-row">
                {/* Actor A */}
                <button
                  type="button"
                  onClick={() => openNpcDetail(pair.actorA)}
                  className="min-w-0 text-left bg-transparent border-0 p-0 cursor-pointer group"
                >
                  <div className="flex items-center gap-[0.375rem] min-w-0">
                    {isAPlayer && (
                      <Crown className="w-[0.875em] h-[0.875em] text-accent shrink-0" />
                    )}
                    <span className="text-sm font-bold text-foreground-primary group-hover:text-accent-bright truncate">
                      {nameA}
                    </span>
                    <TechnicalBadge formId={pair.actorA} pluginName={profileA?.pluginName} />
                  </div>
                  <div className="flex items-center gap-[0.375rem] mt-[0.125rem] text-[0.6875rem] text-foreground-muted">
                    <span className="truncate">
                      {profileA
                        ? `${profileA.race}${profileA.currentHome ? ` · ${profileA.currentHome}` : ''}`
                        : isAPlayer
                          ? t('npcRelations.allPairs.protagonist')
                          : t('npcRelations.allPairs.npcProfile')}
                    </span>
                    {profileA && (
                      <span className="cq-hide-narrow">
                        <NpcTraitBadges npc={profileA} size="sm" showIconOnly />
                      </span>
                    )}
                  </div>
                </button>

                {/* Center Interactive Bond Medallion + Inline Pair Meta Badges */}
                <div className="flex items-center justify-center gap-[0.4375rem] w-full">
                  <div className="w-[1.25rem] h-[0.0625rem] bg-gradient-to-r from-transparent to-border-strong shrink-0 cq-hide-narrow" />
                  <AppTooltip content={t('npcRelations.allPairs.inspectBondTooltip')}>
                    <button
                      type="button"
                      onClick={() => inspectPairBond(pair)}
                      className="flex flex-col items-center gap-[0.125rem] min-w-[5.25rem] px-[0.25rem] py-[0.125rem] rounded-sm bg-transparent border border-transparent hover:border-border-accent hover:bg-accent-faint/60 transition-colors cursor-pointer text-center"
                    >
                      <StatusIcon status={pair.status} size="2rem" showTooltip={false} />
                      <span
                        className={`text-[0.625rem] uppercase tracking-wider font-semibold whitespace-nowrap ${getStatusTextTone(
                          pair.status,
                        )}`}
                      >
                        {getStatusLabel(pair.status)}
                      </span>
                      {hasPairMeta && (
                        <div className="flex items-center justify-center gap-[0.2rem] flex-wrap mt-[0.0625rem]">
                          {pair.isOpen && isActiveBond && (
                            <span className="px-[0.25rem] rounded-sm text-[0.5625rem] uppercase tracking-wider font-semibold bg-accent-soft text-accent-bright border border-border-subtle">
                              {t('npcRelations.allPairs.openBadge')}
                            </span>
                          )}
                          {isAffairPair && (
                            <span className="inline-flex items-center gap-[0.125rem] px-[0.25rem] rounded-sm text-[0.5625rem] uppercase tracking-wider font-semibold bg-status-danger-soft text-status-danger border border-status-danger/40">
                              <Flame className="w-[0.8em] h-[0.8em]" />
                              <span>{t('npcRelations.allPairs.affairBadge')}</span>
                            </span>
                          )}
                          {sharedChildrenCount > 0 && (
                            <span className="inline-flex items-center gap-[0.125rem] px-[0.25rem] rounded-sm text-[0.5625rem] font-semibold bg-status-rose-soft text-status-rose border border-status-rose/35">
                              <Baby className="w-[0.8em] h-[0.8em]" />
                              <span>{tp('npcRelations.allPairs.sharedChildren', sharedChildrenCount)}</span>
                            </span>
                          )}
                          {hasExpectingChild && (
                            <span className="px-[0.25rem] rounded-sm text-[0.5625rem] font-semibold bg-status-rose-soft text-status-rose border border-status-rose/45">
                              {t('npcRelations.allPairs.expectingBadge')}
                            </span>
                          )}
                        </div>
                      )}
                    </button>
                  </AppTooltip>
                  <div className="w-[1.25rem] h-[0.0625rem] bg-gradient-to-l from-transparent to-border-strong shrink-0 cq-hide-narrow" />
                </div>

                {/* Actor B */}
                <button
                  type="button"
                  onClick={() => openNpcDetail(pair.actorB)}
                  className="min-w-0 text-right bg-transparent border-0 p-0 cursor-pointer group"
                >
                  <div className="flex items-center justify-end gap-[0.375rem] min-w-0">
                    <TechnicalBadge formId={pair.actorB} pluginName={profileB?.pluginName} />
                    <span className="text-sm font-bold text-foreground-primary group-hover:text-accent-bright truncate">
                      {nameB}
                    </span>
                    {isBPlayer && (
                      <Crown className="w-[0.875em] h-[0.875em] text-accent shrink-0" />
                    )}
                  </div>
                  <div className="flex items-center justify-end gap-[0.375rem] mt-[0.125rem] text-[0.6875rem] text-foreground-muted">
                    {profileB && (
                      <span className="cq-hide-narrow">
                        <NpcTraitBadges npc={profileB} size="sm" showIconOnly />
                      </span>
                    )}
                    <span className="truncate">
                      {profileB
                        ? `${profileB.race}${profileB.currentHome ? ` · ${profileB.currentHome}` : ''}`
                        : isBPlayer
                          ? t('npcRelations.allPairs.protagonist')
                          : t('npcRelations.allPairs.npcProfile')}
                    </span>
                  </div>
                </button>

                {/* Date & Remove (fixed right track so timestamps never shift the center axis) */}
                <div className="flex items-center justify-end gap-[0.375rem] w-full pl-[0.25rem]">
                  {lastTimestamp != null && (
                    <span className="cq-hide-narrow items-center gap-[0.2rem] text-[0.6875rem] text-foreground-muted whitespace-nowrap">
                      <Clock className="w-[0.85em] h-[0.85em] shrink-0" />
                      <span>{formatGameDay(lastTimestamp, currentGameDay)}</span>
                    </span>
                  )}
                  <AppTooltip content={t('npcRelations.allPairs.removeTooltip')}>
                    <button
                      type="button"
                      onClick={(e) => {
                        e.stopPropagation()
                        removeRelationship(pair.actorA, pair.actorB)
                      }}
                      aria-label={t('npcRelations.allPairs.removeTooltip')}
                      className="p-[0.25rem] rounded-sm text-foreground-muted hover:text-status-danger hover:bg-status-danger-soft transition-colors cursor-pointer"
                    >
                      <Trash2 className="w-[0.95em] h-[0.95em]" />
                    </button>
                  </AppTooltip>
                </div>
              </div>
            )
          }}
        />
      )}
    </div>
  )
}
