import React, { useMemo, useState } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { confirmRemoveChild } from '../../store/useModalStore'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { ScrollArea } from '@/components/ui/scroll-area'
import { AmberRule } from '../shared/AmberRule'
import { SearchInput } from '../shared/SearchInput'
import { AppTooltip } from '../shared/AppTooltip'
import { ChildCard, EnrichedChild } from './ChildCard'
import {
  Baby,
  ChevronDown,
  ChevronRight,
  GraduationCap,
  Heart,
  HeartHandshake,
  Home,
  Layers,
  LayoutGrid,
  List,
  Sparkles,
  Swords,
} from 'lucide-react'
import { isActorChild } from '../../utils/childUtils'
import { areSameFormId } from '../../utils/statusAvailability'
import { ChildStage } from '../../types'
import { useTranslation } from '../../i18n'

type ChildFilterId = 'all' | ChildStage
type ChildGroupMode = 'stage' | 'home'

const STAGE_ORDER: ChildStage[] = ['unborn', 'infant', 'child', 'training', 'adult']

export const ChildrenList: React.FC = () => {
  const { t } = useTranslation()

  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)
  const childrenStore = useMarasStore((s) => s.children)
  const npcDetailId = useMarasStore((s) => s.npcDetailId)
  const setActiveTab = useMarasStore((s) => s.setActiveTab)
  const setActiveSubSection = useMarasStore((s) => s.setActiveSubSection)
  const currentGameDay = useMarasStore((s) => s.currentGameDay)
  const removeChild = useMarasStore((s) => s.removeChild)
  const fleeChildrenFromCell = useMarasStore((s) => s.fleeChildrenFromCell)
  const growInfant = useMarasStore((s) => s.growInfant)
  const spawnChild = useMarasStore((s) => s.spawnChild)
  const canSpawnChildActors = useMarasStore((s) =>
    Boolean(s.settings.hasMorwha || s.settings.hasFmr || s.settings.hasBeeingFemale),
  )
  const canSpawnAdultActors = useMarasStore(
    (s) =>
      s.settings.hasAdultChildSpawner ??
      Boolean(s.settings.hasMorwha || s.settings.hasFmr || s.settings.hasBeeingFemale),
  )
  const groupFamilyUnitHousing = useMarasStore((s) => s.settings.groupFamilyUnitHousing ?? true)
  const teleportPlayerToNpc = useMarasStore((s) => s.teleportPlayerToNpc)
  const teleportNpcToPlayer = useMarasStore((s) => s.teleportNpcToPlayer)

  const [searchQuery, setSearchQuery] = useState('')
  const [stageFilter, setStageFilter] = useState<ChildFilterId>('all')
  const [groupMode, setGroupMode] = useState<ChildGroupMode>('stage')
  const [viewMode, setViewMode] = useState<'grid' | 'list'>('grid')
  const [collapsedGroups, setCollapsedGroups] = useState<Record<string, boolean>>({})

  const toggleGroup = (key: string) => {
    setCollapsedGroups((prev) => ({ ...prev, [key]: !prev[key] }))
  }

  const enrichedChildren = useMemo<EnrichedChild[]>(() => {
    const cleanId = (id?: string) =>
      id && id !== '00000000' && id !== '00700000' ? id : undefined

    const fallbackRace = t('store.fallbackRace')
    const defaultHomePlayer = t('household.children.defaultHomePlayer')
    const withCustodialParent = t('household.children.withCustodialParent')
    const unassignedHome = t('household.children.unassignedHome')

    return Array.from(childrenStore.values())
      .filter((c) => isActorChild(c, PLAYER_FORM_ID))
      .map((c) => {
        const npc = npcProfiles.get(c.childId)
        const gA = cleanId(c.guardianAId)
        const gB = cleanId(c.guardianBId)
        const isPlayerA = Boolean(gA && areSameFormId(gA, PLAYER_FORM_ID))
        const isPlayerB = Boolean(gB && areSameFormId(gB, PLAYER_FORM_ID))
        const isPlayerCustodian = isPlayerA || isPlayerB || (!gA && !gB)

        const bioMother = cleanId(c.bioMotherId)
        const bioFather = cleanId(c.bioFatherId)
        const partnerId = isPlayerCustodian
          ? isPlayerA
            ? gB
            : gA
          : gA ||
            gB ||
            (bioMother && areSameFormId(bioMother, PLAYER_FORM_ID) ? bioFather : bioMother)

        const partnerNpc = partnerId ? npcProfiles.get(partnerId) : undefined
        const partnerName =
          partnerNpc?.name ||
          (partnerId && gA && areSameFormId(partnerId, gA)
            ? c.guardianAName
            : partnerId && gB && areSameFormId(partnerId, gB)
              ? c.guardianBName
              : '') ||
          ''

        const isPlaceholderName = !npc?.name || npc.name.startsWith('NPC_')
        const displayName =
          isPlaceholderName && c.name && !c.name.startsWith('NPC_')
            ? c.name
            : npc?.name ||
              c.name ||
              t('household.children.childFallbackName', { id: c.childId })

        const stage: ChildStage = c.stage || npc?.stage || 'child'
        const hasRefID = c.hasRefID ?? npc?.hasRefID ?? !c.childId.startsWith('FF7')
        const canGrowInfant = Boolean(c.canGrowInfant ?? npc?.canGrowInfant)

        const canInheritPartnerHome = !isPlayerCustodian || groupFamilyUnitHousing
        const resolvedHome =
          npc?.currentHome ||
          npc?.originalHome ||
          (canInheritPartnerHome ? partnerNpc?.currentHome || partnerNpc?.originalHome : undefined)

        const home =
          resolvedHome || (isPlayerCustodian ? defaultHomePlayer : withCustodialParent)

        const homeGroupKey =
          stage === 'training'
            ? c.trainingLocation || npc?.trainingLocation || t('household.children.defaultAcademy')
            : stage === 'unborn' || stage === 'infant'
              ? resolvedHome || unassignedHome
              : resolvedHome || unassignedHome

        return {
          record: { ...c, isAdopted: c.isAdopted ?? true },
          npc,
          displayName,
          race: npc?.race || fallbackRace,
          home,
          homeGroupKey,
          stage,
          hasRefID,
          canGrowInfant,
          isPlayerCustodian,
          partnerId: partnerNpc ? partnerId : undefined,
          partnerName,
          trainingLocation: c.trainingLocation || npc?.trainingLocation,
          trainingClassName: c.trainingClassName || npc?.trainingClassName,
          currentPetName: npc?.currentPet?.name,
          currentCritterName: npc?.currentCritter?.name,
          hasBeastblood: Boolean(c.hasBeastblood ?? npc?.hasBeastblood),
        }
      })
  }, [childrenStore, groupFamilyUnitHousing, npcProfiles, t])

  const stageCounts = useMemo(() => {
    const map: Record<ChildStage, number> = {
      unborn: 0,
      infant: 0,
      child: 0,
      training: 0,
      adult: 0,
    }
    for (const item of enrichedChildren) {
      map[item.stage] = (map[item.stage] || 0) + 1
    }
    return map
  }, [enrichedChildren])

  const filteredChildren = useMemo(() => {
    const q = searchQuery.trim().toLowerCase()
    return enrichedChildren
      .filter((item) => {
        if (stageFilter !== 'all' && item.stage !== stageFilter) return false
        if (q) {
          const hay = `${item.displayName} ${item.race} ${item.home} ${item.partnerName} ${item.trainingLocation || ''} ${item.trainingClassName || ''}`.toLowerCase()
          if (!hay.includes(q)) return false
        }
        return true
      })
      .sort((a, b) => {
        const sDiff = STAGE_ORDER.indexOf(a.stage) - STAGE_ORDER.indexOf(b.stage)
        if (sDiff !== 0) return sDiff
        return a.displayName.localeCompare(b.displayName)
      })
  }, [enrichedChildren, stageFilter, searchQuery])

  const stageGroupMeta = (stage: ChildStage) => {
    switch (stage) {
      case 'unborn':
        return { label: t('household.children.groupExpecting'), icon: Heart, accent: 'text-status-rose' }
      case 'infant':
        return { label: t('household.children.groupInfants'), icon: Baby, accent: 'text-accent-bright' }
      case 'training':
        return { label: t('household.children.groupTraining'), icon: GraduationCap, accent: 'text-status-rose' }
      case 'adult':
        return { label: t('household.children.groupAdults'), icon: Swords, accent: 'text-accent-bright' }
      default:
        return { label: t('household.children.groupYoung'), icon: Baby, accent: 'text-accent' }
    }
  }

  const groupedSections = useMemo(() => {
    if (groupMode === 'home') {
      const unassignedLabel = t('household.children.unassignedHome')
      const byHome = new Map<string, EnrichedChild[]>()
      for (const item of filteredChildren) {
        const list = byHome.get(item.homeGroupKey) || []
        list.push(item)
        byHome.set(item.homeGroupKey, list)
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
          stage: undefined as ChildStage | undefined,
          items,
        }))
    }

    const byStage = new Map<ChildStage, EnrichedChild[]>()
    for (const item of filteredChildren) {
      const list = byStage.get(item.stage) || []
      list.push(item)
      byStage.set(item.stage, list)
    }
    return STAGE_ORDER.filter((st) => (byStage.get(st)?.length ?? 0) > 0).map((st) => ({
      key: `stage:${st}`,
      label: stageGroupMeta(st).label,
      stage: st,
      items: byStage.get(st)!,
    }))
  }, [filteredChildren, groupMode, t])

  if (enrichedChildren.length === 0) {
    return (
      <div className="flex-1 flex flex-col items-center justify-center p-[2rem] text-center obs-plate">
        <span className="medallion medallion-glow w-[4rem] h-[4rem] mb-[0.875rem] text-accent-bright">
          <Baby className="w-[1.85rem] h-[1.85rem]" />
        </span>
        <h3 className="rpg-title text-sm text-foreground-primary">
          {t('household.children.emptyTitle')}
        </h3>
        <p className="text-xs text-foreground-secondary max-w-[24rem] mt-[0.375rem] mb-[1.25rem]">
          {t('household.children.emptyDescription')}
        </p>
        <button
          type="button"
          onClick={() => {
            setActiveTab('matchmaking')
            setActiveSubSection('adoption')
          }}
          className="flex items-center gap-[0.5rem] px-[1rem] py-[0.5rem] bg-accent text-foreground-onAccent hover:bg-accent-bright rounded-sm text-xs font-semibold shadow-glow transition-colors cursor-pointer"
        >
          <HeartHandshake className="w-[1.125em] h-[1.125em]" />
          <span>{t('household.children.openAdoption')}</span>
        </button>
      </div>
    )
  }

  const stageFilterPills: Array<{ id: ChildFilterId; label: string; count: number; show: boolean }> = [
    { id: 'all', label: t('household.children.filterAll'), count: enrichedChildren.length, show: true },
    { id: 'unborn', label: t('household.children.filterExpecting'), count: stageCounts.unborn, show: stageCounts.unborn > 0 },
    { id: 'infant', label: t('household.children.filterInfants'), count: stageCounts.infant, show: stageCounts.infant > 0 },
    { id: 'child', label: t('household.children.filterYoung'), count: stageCounts.child, show: stageCounts.child > 0 },
    { id: 'training', label: t('household.children.filterTraining'), count: stageCounts.training, show: stageCounts.training > 0 },
    { id: 'adult', label: t('household.children.filterAdults'), count: stageCounts.adult, show: stageCounts.adult > 0 },
  ]

  const renderCard = (item: EnrichedChild) => (
    <ChildCard
      key={item.record.childId}
      item={item}
      currentGameDay={currentGameDay}
      viewMode={viewMode}
      isSelected={npcDetailId === item.record.childId}
      onOpenDetail={() => openNpcDetail(item.record.childId)}
      onOpenParent={(parentId) => openNpcDetail(parentId)}
      onGrowInfant={() => growInfant(item.record.childId)}
      onSpawnChild={() => spawnChild(item.record.childId)}
      canSpawnChildActors={canSpawnChildActors}
      canSpawnAdultActors={canSpawnAdultActors}
      onTeleportTo={() => teleportPlayerToNpc(item.record.childId)}
      onSummon={() => teleportNpcToPlayer(item.record.childId)}
      onRemove={() =>
        confirmRemoveChild(item.record.childId, item.displayName, () =>
          removeChild(item.record.childId),
        )
      }
    />
  )

  const showSingleUnheadedGrid = groupedSections.length === 1 && stageFilter !== 'all'

  return (
    <div className="flex-1 flex flex-col min-h-0 h-full gap-[0.6875rem]">
      {/* Row 1: Title + Group / View / Household Actions */}
      <div className="flex items-center justify-between gap-[0.5rem] flex-wrap shrink-0">
        <div className="flex items-center gap-[0.5rem]">
          <h2 className="rpg-title text-xs text-accent">{t('household.children.headerTitle')}</h2>
          <span className="text-xs rpg-num text-foreground-muted">
            ({filteredChildren.length})
          </span>
        </div>

        <div className="flex items-center gap-[0.375rem] flex-wrap">
          {/* Group By Toggle */}
          <div className="inline-flex rounded-sm border border-border-subtle bg-panel p-[0.125rem]">
            <button
              type="button"
              onClick={() => setGroupMode('stage')}
              className={`inline-flex items-center gap-[0.25rem] px-[0.5rem] py-[0.1875rem] rounded-sm text-[0.6875rem] font-semibold transition-colors cursor-pointer ${
                groupMode === 'stage'
                  ? 'bg-accent-soft text-accent-bright shadow-glow'
                  : 'text-foreground-secondary hover:text-foreground-primary'
              }`}
            >
              <Layers className="w-[0.85em] h-[0.85em]" />
              <span>{t('household.children.groupByStage')}</span>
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
              <span>{t('household.children.groupByHome')}</span>
            </button>
          </div>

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

          <AppTooltip content={t('layout.header.sendKidsTooltip')}>
            <button
              type="button"
              onClick={fleeChildrenFromCell}
              className="inline-flex items-center gap-[0.375rem] px-[0.625rem] py-[0.25rem] rounded-sm border border-border-subtle bg-panel text-xs font-semibold text-foreground-primary hover:border-border-accent hover:text-accent-bright transition-colors cursor-pointer"
            >
              <Home className="w-[0.9em] h-[0.9em] text-accent" />
              <span>{t('layout.header.sendKidsButton')}</span>
            </button>
          </AppTooltip>

          <button
            type="button"
            onClick={() => {
              setActiveTab('matchmaking')
              setActiveSubSection('adoption')
            }}
            className="inline-flex items-center gap-[0.375rem] px-[0.75rem] py-[0.25rem] rounded-sm bg-accent text-foreground-onAccent hover:bg-accent-bright text-xs font-semibold shadow-glow transition-colors cursor-pointer"
          >
            <Sparkles className="w-[0.875em] h-[0.875em]" />
            <span>{t('household.children.adoptMore')}</span>
          </button>
        </div>
      </div>

      {/* Row 2: Search + Stage Filter Pills */}
      <div className="flex items-center gap-[0.5rem] flex-wrap shrink-0">
        <SearchInput
          value={searchQuery}
          onChange={setSearchQuery}
          placeholder={t('household.children.searchPlaceholder')}
          className="flex-1 min-w-[12rem] max-w-[20rem]"
        />

        <div className="flex items-center gap-[0.3125rem] flex-wrap">
          {stageFilterPills
            .filter((p) => p.show)
            .map((pill) => {
              const isActive = stageFilter === pill.id
              return (
                <button
                  key={pill.id}
                  type="button"
                  onClick={() => setStageFilter(pill.id)}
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

      {/* Main Scrollable Dynasty Roster */}
      <ScrollArea className="flex-1 min-h-0 h-full">
        <div className="space-y-[1rem] pb-[1rem]">
          {filteredChildren.length === 0 ? (
            <div className="obs-plate p-[1.75rem] text-center text-xs text-foreground-muted">
              {t('household.children.emptyFiltered')}
            </div>
          ) : showSingleUnheadedGrid ? (
            <div className={viewMode === 'grid' ? 'cq-roster-grid' : 'space-y-[0.4375rem]'}>
              {filteredChildren.map(renderCard)}
            </div>
          ) : (
            groupedSections.map((group) => {
              const isCollapsed = collapsedGroups[group.key] ?? false
              const stageMeta = group.stage ? stageGroupMeta(group.stage) : null
              const GroupIcon = stageMeta ? stageMeta.icon : Home
              const iconAccent = stageMeta ? stageMeta.accent : 'text-accent'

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
                      <GroupIcon className={`w-[1rem] h-[1rem] ${iconAccent}`} />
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
                      {group.items.map(renderCard)}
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
