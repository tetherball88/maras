import React, { useMemo, useState } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { usePropertyStore } from '../../store/usePropertyStore'
import { NPCProfile, RelationshipStatus, SocialClass } from '../../types'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { PartnerListItem } from './PartnerListItem'
import { BUFF_ICON_MAP } from './BuffCard'
import { getStatusLabel, StatusIcon } from '../shared/StatusBadge'
import { parseSocialClass } from '../shared/TraitIcons'
import { AmberRule } from '../shared/AmberRule'
import { SearchInput } from '../shared/SearchInput'
import { SelectInput } from '../shared/SelectInput'
import { AppTooltip } from '../shared/AppTooltip'
import { ScrollArea } from '@/components/ui/scroll-area'
import { areSameFormId } from '../../utils/statusAvailability'
import { isActorChild } from '../../utils/childUtils'
import {
  ChevronDown,
  ChevronRight,
  Home,
  LayoutGrid,
  List,
  Users,
} from 'lucide-react'
import { useTranslation } from '../../i18n'

type PartnerFilterId =
  | 'active'
  | 'married'
  | 'engaged'
  | 'dating'
  | 'lover'
  | 'past'
  | 'candidates'
type PartnerGroupMode = 'status' | 'home'
type PartnerSortMode = 'rank' | 'affectionDesc' | 'affectionAsc' | 'name'

interface EnrichedPartner {
  partnerId: string
  npc: NPCProfile
  status: RelationshipStatus
  isOpen: boolean
  affection: number
  daysSinceLastInteraction?: number
  spouseRank?: 1 | 2 | 3
  sharedChildrenCount: number
  hasExpectingChild: boolean
  hasCheated: boolean
  isAffairPartner: boolean
  scheduleMode?: 'stay_at_home' | 'commute_off_work' | 'original_routine'
  currentOutingPlace?: string
  activeBuffName?: string
  activeBuffIcon?: string
  homeKey: string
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

const STATUS_ORDER: RelationshipStatus[] = [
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

export const PartnerList: React.FC = () => {
  const { t, revision } = useTranslation()
  void revision

  const relationships = useMarasStore((s) => s.relationships)
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const affectionData = useMarasStore((s) => s.affectionData)
  const hierarchyRanks = useMarasStore((s) => s.hierarchyRanks)
  const householdBuffs = useMarasStore((s) => s.householdBuffs)
  const children = useMarasStore((s) => s.children)
  const cheatingRecords = useMarasStore((s) => s.cheatingRecords)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)
  const npcDetailId = useMarasStore((s) => s.npcDetailId)
  const removeRelationship = useMarasStore((s) => s.removeRelationship)
  const teleportPlayerToNpc = useMarasStore((s) => s.teleportPlayerToNpc)
  const teleportNpcToPlayer = useMarasStore((s) => s.teleportNpcToPlayer)
  const propertyData = usePropertyStore((s) => s.data)

  const [searchQuery, setSearchQuery] = useState('')
  const [filter, setFilter] = useState<PartnerFilterId>('active')
  const [groupMode, setGroupMode] = useState<PartnerGroupMode>('status')
  const [sortMode, setSortMode] = useState<PartnerSortMode>('rank')
  const [viewMode, setViewMode] = useState<'grid' | 'list'>('grid')
  const [collapsedGroups, setCollapsedGroups] = useState<Record<string, boolean>>({})

  const toggleGroup = (key: string) => {
    setCollapsedGroups((prev) => ({ ...prev, [key]: !prev[key] }))
  }

  // Build property routine/outing lookup by normalized spouse FormID
  const propertyUnitBySpouse = useMemo(() => {
    const map = new Map<
      string,
      {
        scheduleMode?: 'stay_at_home' | 'commute_off_work' | 'original_routine'
        currentOutingPlace?: string
      }
    >()
    if (!propertyData?.playerHouses) return map
    for (const h of propertyData.playerHouses) {
      for (const u of h.familyUnits) {
        if (!u.spouseId) continue
        map.set(u.spouseId.toUpperCase(), {
          scheduleMode: u.scheduleMode,
          currentOutingPlace: u.activeOutingName || undefined,
        })
      }
    }
    return map
  }, [propertyData])

  // Enrich all player relationships with rank, buff, children, routine, and affair telemetry
  const enrichedPartners = useMemo<EnrichedPartner[]>(() => {
    const allChildren = Array.from(children.values())
    const unassignedLabel = t('partners.unassignedHome')

    const findBuff = (socialClassVal: SocialClass | number | string | undefined) => {
      if (socialClassVal === undefined || !householdBuffs?.permanentBuffs) return null
      const parsed = parseSocialClass(socialClassVal)
      const key = (SocialClass[parsed] || '').toLowerCase()
      const buff = householdBuffs.permanentBuffs.find(
        (b) => b.id.toLowerCase() === key && b.isActive,
      )
      if (!buff) return null
      return {
        name: buff.name,
        icon: BUFF_ICON_MAP[buff.id.toLowerCase()],
      }
    }

    const result: EnrichedPartner[] = []

    for (const r of relationships) {
      const isPlayerA = areSameFormId(r.actorA, PLAYER_FORM_ID)
      const isPlayerB = areSameFormId(r.actorB, PLAYER_FORM_ID)
      if (!isPlayerA && !isPlayerB) continue

      const partnerId = isPlayerA ? r.actorB : r.actorA
      const npc = npcProfiles.get(partnerId)
      if (!npc) continue

      const affRec = affectionData.get(partnerId)
      const affection = affRec?.permanent ?? 0
      const daysSinceLastInteraction = affRec?.daysSinceLastInteraction

      let spouseRank: 1 | 2 | 3 | undefined
      if (r.status === RelationshipStatus.Married) {
        const idx = hierarchyRanks.findIndex((id) => Boolean(id) && areSameFormId(id, partnerId))
        if (idx === 0 || idx === 1 || idx === 2) {
          spouseRank = (idx + 1) as 1 | 2 | 3
        }
      }

      let sharedChildrenCount = 0
      let hasExpectingChild = false
      for (const c of allChildren) {
        if (isActorChild(c, PLAYER_FORM_ID) && isActorChild(c, partnerId)) {
          if (c.stage === 'unborn') {
            hasExpectingChild = true
          } else {
            sharedChildrenCount++
          }
        }
      }

      const hasCheated = cheatingRecords.some(
        (rec) => areSameFormId(rec.cheaterId, partnerId) && areSameFormId(rec.victimId, PLAYER_FORM_ID),
      )
      const isAffairPartner = cheatingRecords.some(
        (rec) =>
          areSameFormId(rec.affairPartnerId, partnerId) &&
          (areSameFormId(rec.cheaterId, PLAYER_FORM_ID) || areSameFormId(rec.victimId, PLAYER_FORM_ID)),
      )

      const propUnit = propertyUnitBySpouse.get(partnerId.toUpperCase())
      const scheduleMode =
        propUnit?.scheduleMode ??
        npc.scheduleMode ??
        (npc.stayAtHome === false ? 'original_routine' : undefined)

      const buff =
        r.status === RelationshipStatus.Married ? findBuff(npc.socialClass) : null

      result.push({
        partnerId,
        npc,
        status: r.status,
        isOpen: Boolean(r.isOpen),
        affection,
        daysSinceLastInteraction,
        spouseRank,
        sharedChildrenCount,
        hasExpectingChild,
        hasCheated,
        isAffairPartner,
        scheduleMode,
        currentOutingPlace: propUnit?.currentOutingPlace,
        activeBuffName: buff?.name,
        activeBuffIcon: buff?.icon,
        homeKey: npc.currentHome || npc.originalHome || unassignedLabel,
      })
    }

    return result
  }, [
    relationships,
    npcProfiles,
    affectionData,
    hierarchyRanks,
    householdBuffs,
    children,
    cheatingRecords,
    propertyUnitBySpouse,
    t,
  ])

  const counts = useMemo(() => {
    let active = 0
    let married = 0
    let engaged = 0
    let dating = 0
    let lover = 0
    let past = 0
    let candidates = 0

    for (const p of enrichedPartners) {
      if (ACTIVE_STATUSES.has(p.status)) active++
      if (p.status === RelationshipStatus.Married) married++
      else if (p.status === RelationshipStatus.Engaged) engaged++
      else if (p.status === RelationshipStatus.Dating) dating++
      else if (p.status === RelationshipStatus.Lover) lover++
      else if (PAST_STATUSES.has(p.status)) past++
      else if (p.status === RelationshipStatus.Candidate) candidates++
    }

    return { active, married, engaged, dating, lover, past, candidates }
  }, [enrichedPartners])

  const filteredAndSorted = useMemo(() => {
    const q = searchQuery.trim().toLowerCase()

    const filtered = enrichedPartners.filter((p) => {
      if (filter === 'active' && !ACTIVE_STATUSES.has(p.status)) return false
      if (filter === 'married' && p.status !== RelationshipStatus.Married) return false
      if (filter === 'engaged' && p.status !== RelationshipStatus.Engaged) return false
      if (filter === 'dating' && p.status !== RelationshipStatus.Dating) return false
      if (filter === 'lover' && p.status !== RelationshipStatus.Lover) return false
      if (filter === 'past' && !PAST_STATUSES.has(p.status)) return false
      if (filter === 'candidates' && p.status !== RelationshipStatus.Candidate) return false

      if (q) {
        const hay = `${p.npc.name} ${p.npc.race} ${p.homeKey} ${p.currentOutingPlace || ''}`.toLowerCase()
        if (!hay.includes(q)) return false
      }
      return true
    })

    const statusRankIndex = (s: RelationshipStatus) => {
      const i = STATUS_ORDER.indexOf(s)
      return i === -1 ? 99 : i
    }

    return [...filtered].sort((a, b) => {
      if (sortMode === 'affectionDesc') {
        if (b.affection !== a.affection) return b.affection - a.affection
        return a.npc.name.localeCompare(b.npc.name)
      }
      if (sortMode === 'affectionAsc') {
        if (a.affection !== b.affection) return a.affection - b.affection
        return a.npc.name.localeCompare(b.npc.name)
      }
      if (sortMode === 'name') {
        return a.npc.name.localeCompare(b.npc.name)
      }
      // Default: Rank & Status -> Spouse Rank -> Affection desc -> Name
      const sDiff = statusRankIndex(a.status) - statusRankIndex(b.status)
      if (sDiff !== 0) return sDiff
      const rA = a.spouseRank ?? 99
      const rB = b.spouseRank ?? 99
      if (rA !== rB) return rA - rB
      if (b.affection !== a.affection) return b.affection - a.affection
      return a.npc.name.localeCompare(b.npc.name)
    })
  }, [enrichedPartners, filter, searchQuery, sortMode])

  const groupedSections = useMemo(() => {
    if (groupMode === 'home') {
      const unassignedLabel = t('partners.unassignedHome')
      const byHome = new Map<string, EnrichedPartner[]>()
      for (const p of filteredAndSorted) {
        const list = byHome.get(p.homeKey) || []
        list.push(p)
        byHome.set(p.homeKey, list)
      }
      return Array.from(byHome.entries())
        .sort(([aKey, aList], [bKey, bList]) => {
          if (aKey === unassignedLabel && bKey !== unassignedLabel) return 1
          if (bKey === unassignedLabel && aKey !== unassignedLabel) return -1
          if (bList.length !== aList.length) return bList.length - aList.length
          return aKey.localeCompare(bKey)
        })
        .map(([homeName, items]) => ({
          key: `home:${homeName}`,
          label: homeName,
          status: undefined as RelationshipStatus | undefined,
          items,
        }))
    }

    // Group by RelationshipStatus
    const byStatus = new Map<RelationshipStatus, EnrichedPartner[]>()
    for (const p of filteredAndSorted) {
      const list = byStatus.get(p.status) || []
      list.push(p)
      byStatus.set(p.status, list)
    }
    return STATUS_ORDER.filter((st) => (byStatus.get(st)?.length ?? 0) > 0).map((st) => ({
      key: `status:${st}`,
      label: getStatusLabel(st),
      status: st,
      items: byStatus.get(st)!,
    }))
  }, [filteredAndSorted, groupMode, t])

  const filterPills: Array<{ id: PartnerFilterId; label: string; count: number; show: boolean }> = [
    { id: 'active', label: t('partners.filterAllActive'), count: counts.active, show: true },
    {
      id: 'married',
      label: getStatusLabel(RelationshipStatus.Married),
      count: counts.married,
      show: counts.married > 0,
    },
    {
      id: 'engaged',
      label: getStatusLabel(RelationshipStatus.Engaged),
      count: counts.engaged,
      show: counts.engaged > 0,
    },
    {
      id: 'dating',
      label: getStatusLabel(RelationshipStatus.Dating),
      count: counts.dating,
      show: counts.dating > 0,
    },
    {
      id: 'lover',
      label: getStatusLabel(RelationshipStatus.Lover),
      count: counts.lover,
      show: counts.lover > 0,
    },
    {
      id: 'past',
      label: t('partners.filterPast'),
      count: counts.past,
      show: counts.past > 0,
    },
    {
      id: 'candidates',
      label: getStatusLabel(RelationshipStatus.Candidate),
      count: counts.candidates,
      show: counts.candidates > 0,
    },
  ]

  const sortOptions = [
    { value: 'rank', label: t('partners.sortRank') },
    { value: 'affectionDesc', label: t('partners.sortAffectionDesc') },
    { value: 'affectionAsc', label: t('partners.sortAffectionAsc') },
    { value: 'name', label: t('partners.sortName') },
  ]

  const showSingleUnheadedGrid = groupedSections.length === 1 && filter !== 'active' && filter !== 'past'

  return (
    <div className="flex-1 flex flex-col min-h-0 h-full gap-[0.6875rem]">
      {/* Row 1: Title + Group / Sort / View Controls */}
      <div className="flex items-center justify-between gap-[0.5rem] flex-wrap shrink-0">
        <div className="flex items-center gap-[0.5rem]">
          <h2 className="rpg-title text-xs text-accent">{t('layout.subNav.household.all')}</h2>
          <span className="text-xs rpg-num text-foreground-muted">
            ({filteredAndSorted.length})
          </span>
        </div>

        <div className="flex items-center gap-[0.375rem] flex-wrap">
          {/* Group By Toggle */}
          <div className="inline-flex rounded-sm border border-border-subtle bg-panel p-[0.125rem]">
            <button
              type="button"
              onClick={() => setGroupMode('status')}
              className={`inline-flex items-center gap-[0.25rem] px-[0.5rem] py-[0.1875rem] rounded-sm text-[0.6875rem] font-semibold transition-colors cursor-pointer ${
                groupMode === 'status'
                  ? 'bg-accent-soft text-accent-bright shadow-glow'
                  : 'text-foreground-secondary hover:text-foreground-primary'
              }`}
            >
              <Users className="w-[0.85em] h-[0.85em]" />
              <span>{t('partners.groupByStatus')}</span>
            </button>
            <button
              type="button"
              onClick={() => setGroupMode('home')}
              className={`inline-flex items-center gap-[0.25rem] px-[0.5rem] py-[0.1875rem] rounded-sm text-[0.6875rem] font-semibold transition-colors cursor-pointer ${
                groupMode === 'home'
                  ? 'bg-accent-soft text-accent-bright shadow-glow'
                  : 'text-foreground-secondary hover:text-foreground-primary'
              }`}
            >
              <Home className="w-[0.85em] h-[0.85em]" />
              <span>{t('partners.groupByHome')}</span>
            </button>
          </div>

          {/* Sort Dropdown */}
          <SelectInput
            value={sortMode}
            options={sortOptions}
            onChange={(v) => setSortMode(v as PartnerSortMode)}
            className="h-[1.875rem] text-xs"
          />

          {/* Grid / List View Switcher */}
          <div className="inline-flex rounded-sm border border-border-subtle bg-panel p-[0.125rem]">
            <AppTooltip content={t('partners.viewGridTooltip')}>
              <button
                type="button"
                onClick={() => setViewMode('grid')}
                aria-label={t('partners.viewGridTooltip')}
                className={`p-[0.25rem] rounded-sm transition-colors cursor-pointer ${
                  viewMode === 'grid'
                    ? 'bg-accent-soft text-accent-bright'
                    : 'text-foreground-muted hover:text-foreground-primary'
                }`}
              >
                <LayoutGrid className="w-[0.95em] h-[0.95em]" />
              </button>
            </AppTooltip>
            <AppTooltip content={t('partners.viewListTooltip')}>
              <button
                type="button"
                onClick={() => setViewMode('list')}
                aria-label={t('partners.viewListTooltip')}
                className={`p-[0.25rem] rounded-sm transition-colors cursor-pointer ${
                  viewMode === 'list'
                    ? 'bg-accent-soft text-accent-bright'
                    : 'text-foreground-muted hover:text-foreground-primary'
                }`}
              >
                <List className="w-[0.95em] h-[0.95em]" />
              </button>
            </AppTooltip>
          </div>
        </div>
      </div>

      {/* Row 2: Search + Status Filter Pills */}
      <div className="flex items-center gap-[0.5rem] flex-wrap shrink-0">
        <SearchInput
          value={searchQuery}
          onChange={setSearchQuery}
          placeholder={t('partners.searchPlaceholder')}
          className="flex-1 min-w-[12rem] max-w-[20rem]"
        />

        <div className="flex items-center gap-[0.3125rem] flex-wrap">
          {filterPills
            .filter((p) => p.show)
            .map((pill) => {
              const isActive = filter === pill.id
              return (
                <button
                  key={pill.id}
                  type="button"
                  onClick={() => setFilter(pill.id)}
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

      {/* Main Scrollable Roster */}
      <ScrollArea className="flex-1 min-h-0 h-full">
        <div className="space-y-[1rem] pb-[1rem]">
          {filteredAndSorted.length === 0 ? (
            <div className="obs-plate p-[1.75rem] text-center text-xs text-foreground-muted">
              {counts.active === 0 && filter === 'active' && !searchQuery
                ? t('overview.affection.empty')
                : t('partners.emptyFiltered')}
            </div>
          ) : showSingleUnheadedGrid ? (
            <div className={viewMode === 'grid' ? 'cq-roster-grid' : 'space-y-[0.4375rem]'}>
              {filteredAndSorted.map((p) => (
                <PartnerListItem
                  key={p.partnerId}
                  npc={p.npc}
                  status={p.status}
                  isOpen={p.isOpen}
                  affection={p.affection}
                  daysSinceLastInteraction={p.daysSinceLastInteraction}
                  spouseRank={p.spouseRank}
                  sharedChildrenCount={p.sharedChildrenCount}
                  hasExpectingChild={p.hasExpectingChild}
                  hasCheated={p.hasCheated}
                  isAffairPartner={p.isAffairPartner}
                  scheduleMode={p.scheduleMode}
                  currentOutingPlace={p.currentOutingPlace}
                  activeBuffName={p.activeBuffName}
                  activeBuffIcon={p.activeBuffIcon}
                  viewMode={viewMode}
                  isSelected={npcDetailId === p.partnerId}
                  onClick={() => openNpcDetail(p.partnerId)}
                  onTeleportTo={() => teleportPlayerToNpc(p.partnerId)}
                  onSummon={() => teleportNpcToPlayer(p.partnerId)}
                  onRemove={
                    p.status !== RelationshipStatus.Candidate
                      ? () => removeRelationship(PLAYER_FORM_ID, p.partnerId)
                      : undefined
                  }
                />
              ))}
            </div>
          ) : (
            groupedSections.map((group) => {
              const isCollapsed = collapsedGroups[group.key] ?? false
              return (
                <section key={group.key} className="space-y-[0.5rem]">
                  <button
                    type="button"
                    onClick={() => toggleGroup(group.key)}
                    className="w-full flex items-center justify-between gap-[0.5rem] bg-transparent border-0 p-0 cursor-pointer group"
                  >
                    <div className="flex items-center gap-[0.5rem]">
                      {isCollapsed ? (
                        <ChevronRight className="w-[0.95rem] h-[0.95rem] text-foreground-muted" />
                      ) : (
                        <ChevronDown className="w-[0.95rem] h-[0.95rem] text-accent" />
                      )}
                      {group.status !== undefined ? (
                        <StatusIcon status={group.status} size="1.5rem" showTooltip={false} />
                      ) : (
                        <Home className="w-[1rem] h-[1rem] text-accent" />
                      )}
                      <span className="rpg-title text-xs text-accent-bright group-hover:text-accent">
                        {group.label}
                      </span>
                      <span className="text-xs rpg-num text-foreground-muted">
                        ({group.items.length})
                      </span>
                    </div>
                  </button>
                  <AmberRule variant="left" />

                  {!isCollapsed && (
                    <div className={viewMode === 'grid' ? 'cq-roster-grid' : 'space-y-[0.4375rem]'}>
                      {group.items.map((p) => (
                        <PartnerListItem
                          key={p.partnerId}
                          npc={p.npc}
                          status={p.status}
                          isOpen={p.isOpen}
                          affection={p.affection}
                          daysSinceLastInteraction={p.daysSinceLastInteraction}
                          spouseRank={p.spouseRank}
                          sharedChildrenCount={p.sharedChildrenCount}
                          hasExpectingChild={p.hasExpectingChild}
                          hasCheated={p.hasCheated}
                          isAffairPartner={p.isAffairPartner}
                          scheduleMode={p.scheduleMode}
                          currentOutingPlace={p.currentOutingPlace}
                          activeBuffName={p.activeBuffName}
                          activeBuffIcon={p.activeBuffIcon}
                          viewMode={viewMode}
                          isSelected={npcDetailId === p.partnerId}
                          onClick={() => openNpcDetail(p.partnerId)}
                          onTeleportTo={() => teleportPlayerToNpc(p.partnerId)}
                          onSummon={() => teleportNpcToPlayer(p.partnerId)}
                          onRemove={
                            p.status !== RelationshipStatus.Candidate
                              ? () => removeRelationship(PLAYER_FORM_ID, p.partnerId)
                              : undefined
                          }
                        />
                      ))}
                    </div>
                  )}
                </section>
              )
            })
          )}
        </div>
      </ScrollArea>
    </div>
  )
}
