import React, { useEffect, useMemo, useState } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { getStatusLabel, StatusBadge, StatusIcon } from '../shared/StatusBadge'
import { SearchInput } from '../shared/SearchInput'
import { ScrollArea } from '@/components/ui/scroll-area'
import {
  Activity,
  Baby,
  Flame,
  GraduationCap,
  Heart,
  HeartCrack,
  Home,
  Lock,
  Shield,
  Skull,
  Sparkles,
  Unlock,
} from 'lucide-react'
import { AffairStatus, RelationshipStatus } from '../../types'
import { useTranslation } from '../../i18n'
import {
  buildChronicleEvents,
  ChronicleCategory,
  ChronicleEvent,
  groupChronicleByDay,
} from './chronicleEvents'
import { ChronicleMedallion, ChronicleSentence } from './ChronicleEventVisuals'

type FilterCategory = 'all' | ChronicleCategory
type ChronicleScope = 'all' | 'household' | 'npcSociety'
const PAGE_SIZE = 50

export const FullActivityFeed: React.FC = () => {
  const { t, tp, revision } = useTranslation()
  const relationships = useMarasStore((s) => s.relationships)
  const children = useMarasStore((s) => s.children)
  const cheatingRecords = useMarasStore((s) => s.cheatingRecords)
  const chronicleHistory = useMarasStore((s) => s.chronicleEvents)
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const currentGameDay = useMarasStore((s) => s.currentGameDay)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)

  const [searchTerm, setSearchTerm] = useState('')
  const [selectedCategory, setSelectedCategory] = useState<FilterCategory>('all')
  const [scope, setScope] = useState<ChronicleScope>('all')
  const [visibleCount, setVisibleCount] = useState(PAGE_SIZE)

  useEffect(() => {
    setVisibleCount(PAGE_SIZE)
  }, [searchTerm, selectedCategory, scope])

  const allEvents = useMemo(() => {
    void revision
    return buildChronicleEvents({
      relationships,
      children,
      cheatingRecords,
      chronicleHistory,
      npcProfiles,
      t,
    })
  }, [relationships, children, cheatingRecords, chronicleHistory, npcProfiles, t, revision])

  const scopedEvents = useMemo(() => {
    if (scope === 'household') return allEvents.filter((e) => e.involvesPlayer)
    if (scope === 'npcSociety') return allEvents.filter((e) => !e.involvesPlayer)
    return allEvents
  }, [allEvents, scope])

  const scopeCounts = useMemo(() => {
    let household = 0
    let npcSociety = 0
    for (const ev of allEvents) {
      if (ev.involvesPlayer) household++
      else npcSociety++
    }
    return { all: allEvents.length, household, npcSociety }
  }, [allEvents])

  const categoryCounts = useMemo(() => {
    const counts: Record<ChronicleCategory, number> = {
      union: 0,
      romance: 0,
      family: 0,
      affair: 0,
      ended: 0,
      loss: 0,
    }
    for (const ev of scopedEvents) {
      counts[ev.category]++
    }
    return counts
  }, [scopedEvents])

  const filteredEvents = useMemo(() => {
    const q = searchTerm.trim().toLowerCase()
    return scopedEvents.filter((ev) => {
      if (selectedCategory !== 'all' && ev.category !== selectedCategory) return false
      if (q && !ev.searchText.includes(q)) return false
      return true
    })
  }, [scopedEvents, selectedCategory, searchTerm])

  const visibleEvents = useMemo(
    () => filteredEvents.slice(0, visibleCount),
    [filteredEvents, visibleCount],
  )
  const remainingCount = Math.max(0, filteredEvents.length - visibleEvents.length)

  const chapters = useMemo(
    () => groupChronicleByDay(visibleEvents, currentGameDay, t),
    [visibleEvents, currentGameDay, t],
  )

  const renderEventBadges = (ev: ChronicleEvent) => {
    if (ev.kind === 'status' && ev.status !== undefined) {
      const showPriorStatus =
        ev.timestamp < 0 ||
        (ev.fromStatus !== undefined &&
          ev.fromStatus !== RelationshipStatus.Candidate &&
          ev.fromStatus !== RelationshipStatus.Unknown &&
          ev.fromStatus !== ev.status)
      const fromLabel =
        ev.timestamp < 0
          ? t('overview.fullActivity.preExisting')
          : ev.fromStatus !== undefined
            ? getStatusLabel(ev.fromStatus)
            : ''

      return (
        <div className="flex items-center gap-[0.375rem] text-xs text-foreground-muted flex-wrap">
          {showPriorStatus && fromLabel && (
            <>
              <span className="bg-panel-inset px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.6875rem] border border-border-divider">
                {fromLabel}
              </span>
              <span>→</span>
            </>
          )}
          <StatusBadge status={ev.status} showLabel showIcon={false} />
        </div>
      )
    }

    if (ev.kind === 'birth') {
      return (
        <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-accent-soft text-accent-bright border border-border-subtle">
          <Baby className="w-[0.85em] h-[0.85em]" />
          <span>{t('overview.fullActivity.badgeBirth')}</span>
        </span>
      )
    }
    if (ev.kind === 'adoption') {
      return (
        <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-success-soft text-status-success border border-status-success/40">
          <Sparkles className="w-[0.85em] h-[0.85em]" />
          <span>{t('overview.fullActivity.badgeAdoption')}</span>
        </span>
      )
    }
    if (ev.kind === 'expecting') {
      return (
        <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-rose-soft text-status-rose border border-status-rose/40">
          <Heart className="w-[0.85em] h-[0.85em]" />
          <span>{t('overview.fullActivity.badgeExpecting')}</span>
        </span>
      )
    }
    if (ev.kind === 'training') {
      return (
        <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-rose-soft text-status-rose border border-status-rose/40">
          <GraduationCap className="w-[0.85em] h-[0.85em]" />
          <span>{t('overview.fullActivity.badgeTraining')}</span>
        </span>
      )
    }
    if (ev.kind === 'growth') {
      return (
        <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-accent-soft text-accent-bright border border-border-subtle">
          <Sparkles className="w-[0.85em] h-[0.85em]" />
          <span>{t('overview.fullActivity.badgeChildGrew')}</span>
        </span>
      )
    }
    if (ev.kind === 'graduation') {
      return (
        <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-accent-soft text-accent-bright border border-border-accent">
          <GraduationCap className="w-[0.85em] h-[0.85em]" />
          <span>{t('overview.fullActivity.badgeGraduated')}</span>
        </span>
      )
    }
    if (ev.kind === 'custody') {
      return (
        <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-accent-soft text-accent border border-border-subtle">
          <Shield className="w-[0.85em] h-[0.85em]" />
          <span>{t('overview.fullActivity.badgeCustody')}</span>
        </span>
      )
    }
    if (ev.kind === 'move') {
      return (
        <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-success-soft text-status-success border border-status-success/40">
          <Home className="w-[0.85em] h-[0.85em]" />
          <span>{t('overview.fullActivity.badgeMovedHome')}</span>
        </span>
      )
    }
    if (ev.kind === 'open_rel') {
      const isOpened = ev.code === 'relationship_opened' || ev.code === 'open_rel_opened'
      return (
        <span
          className={`inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider border ${
            isOpened
              ? 'bg-status-rose-soft text-status-rose border-status-rose/40'
              : 'bg-accent-soft text-accent border-border-subtle'
          }`}
        >
          {isOpened ? (
            <Unlock className="w-[0.85em] h-[0.85em]" />
          ) : (
            <Lock className="w-[0.85em] h-[0.85em]" />
          )}
          <span>
            {isOpened
              ? t('overview.fullActivity.badgeOpenRelOpened')
              : t('overview.fullActivity.badgeOpenRelClosed')}
          </span>
        </span>
      )
    }
    if (ev.kind === 'death') {
      const isWidowed = ev.code === 'widowed'
      return (
        <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-danger-soft text-status-danger border border-status-danger/40">
          <Skull className="w-[0.85em] h-[0.85em]" />
          <span>
            {isWidowed
              ? t('overview.fullActivity.badgeWidowed')
              : t('overview.fullActivity.badgeDeceased')}
          </span>
        </span>
      )
    }
    if (ev.kind === 'pregnancy_lost') {
      return (
        <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-danger-soft text-status-danger border border-status-danger/40">
          <HeartCrack className="w-[0.85em] h-[0.85em]" />
          <span>{t('overview.fullActivity.badgePregnancyLost')}</span>
        </span>
      )
    }

    // Affair badges
    const affairLabel =
      ev.affairStatus === AffairStatus.EndedConfronted
        ? t('overview.fullActivity.badgeAffairConfronted')
        : ev.affairIsSecret
          ? t('overview.fullActivity.badgeAffairSecret')
          : t('overview.fullActivity.badgeAffair')

    return (
      <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-danger-soft text-status-danger border border-status-danger/40">
        <Flame className="w-[0.85em] h-[0.85em]" />
        <span>{affairLabel}</span>
      </span>
    )
  }

  const filterButtons: Array<{
    id: FilterCategory
    label: string
    show: boolean
    icon: React.ReactNode
  }> = [
    {
      id: 'all',
      label: t('overview.fullActivity.filterAll', { count: scopedEvents.length }),
      show: true,
      icon: null,
    },
    {
      id: 'union',
      label: t('overview.fullActivity.filterUnion', { count: categoryCounts.union }),
      show: categoryCounts.union > 0 || selectedCategory === 'union',
      icon: <StatusIcon status={RelationshipStatus.Married} size="1.125rem" showTooltip={false} />,
    },
    {
      id: 'romance',
      label: t('overview.fullActivity.filterRomance', { count: categoryCounts.romance }),
      show: categoryCounts.romance > 0 || selectedCategory === 'romance',
      icon: <StatusIcon status={RelationshipStatus.Lover} size="1.125rem" showTooltip={false} />,
    },
    {
      id: 'family',
      label: t('overview.fullActivity.filterFamily', { count: categoryCounts.family }),
      show: categoryCounts.family > 0 || selectedCategory === 'family',
      icon: <Baby className="w-[0.95em] h-[0.95em]" />,
    },
    {
      id: 'affair',
      label: t('overview.fullActivity.filterAffairs', { count: categoryCounts.affair }),
      show: categoryCounts.affair > 0 || selectedCategory === 'affair',
      icon: <Flame className="w-[0.95em] h-[0.95em]" />,
    },
    {
      id: 'ended',
      label: t('overview.fullActivity.filterEnded', { count: categoryCounts.ended }),
      show: categoryCounts.ended > 0 || selectedCategory === 'ended',
      icon: <StatusIcon status={RelationshipStatus.Divorced} size="1.125rem" showTooltip={false} />,
    },
    {
      id: 'loss',
      label: t('overview.fullActivity.filterLoss', { count: categoryCounts.loss }),
      show: categoryCounts.loss > 0 || selectedCategory === 'loss',
      icon: <Skull className="w-[0.95em] h-[0.95em]" />,
    },
  ]

  return (
    <div className="flex flex-col gap-[0.6875rem] h-full w-full overflow-hidden">
      {/* Row 1: Scope Segmented Control + Count + Search */}
      <div className="flex flex-wrap items-center justify-between gap-[0.5rem] shrink-0">
        <div className="flex items-center gap-[0.5rem] flex-wrap">
          <div className="inline-flex rounded-sm border border-border-subtle bg-panel p-[0.125rem]">
            {(
              [
                { id: 'all', label: t('overview.fullActivity.scopeAll'), count: scopeCounts.all },
                {
                  id: 'household',
                  label: t('overview.fullActivity.scopeHousehold'),
                  count: scopeCounts.household,
                },
                {
                  id: 'npcSociety',
                  label: t('overview.fullActivity.scopeNpcSociety'),
                  count: scopeCounts.npcSociety,
                },
              ] as const
            ).map((sc) => (
              <button
                key={sc.id}
                type="button"
                onClick={() => setScope(sc.id)}
                className={`inline-flex items-center gap-[0.25rem] px-[0.5625rem] py-[0.1875rem] rounded-sm text-[0.6875rem] font-semibold transition-colors cursor-pointer ${
                  scope === sc.id
                    ? 'bg-accent-soft text-accent-bright shadow-glow'
                    : 'text-foreground-secondary hover:text-foreground-primary'
                }`}
              >
                <span>{sc.label}</span>
                <span className="rpg-num opacity-75">({sc.count})</span>
              </button>
            ))}
          </div>

          <span className="text-xs text-foreground-muted cq-hide-narrow">
            {tp('overview.fullActivity.totalEvents', filteredEvents.length)}
          </span>
        </div>

        <SearchInput
          value={searchTerm}
          onChange={setSearchTerm}
          placeholder={t('overview.fullActivity.searchPlaceholder')}
          className="flex-1 min-w-[12rem] max-w-[19rem]"
        />
      </div>

      {/* Row 2: Category Filter Pills */}
      <div className="flex items-center gap-[0.3125rem] flex-wrap pb-[0.5625rem] border-b border-border-divider shrink-0">
        {filterButtons
          .filter((f) => f.show)
          .map((f) => (
            <button
              key={f.id}
              type="button"
              onClick={() => setSelectedCategory(f.id)}
              className={`inline-flex items-center gap-[0.3125rem] px-[0.5625rem] py-[0.25rem] rounded-sm text-xs font-semibold border transition-colors cursor-pointer ${
                selectedCategory === f.id
                  ? 'bg-accent-soft text-accent-bright border-border-accent shadow-glow'
                  : 'bg-panel text-foreground-secondary border-border-subtle hover:border-border-strong hover:text-foreground-primary'
              }`}
            >
              {f.icon}
              <span>{f.label}</span>
            </button>
          ))}
      </div>

      {/* Glowing Day-Grouped Vertical Chronicle Timeline */}
      <ScrollArea className="flex-1 min-h-0">
        {filteredEvents.length === 0 ? (
          <div className="obs-plate flex flex-col items-center justify-center py-[3.5rem] gap-[0.625rem] text-center">
            <Activity className="w-[2rem] h-[2rem] text-foreground-muted opacity-50" />
            <p className="text-xs text-foreground-muted">
              {searchTerm || selectedCategory !== 'all' || scope !== 'all'
                ? t('overview.fullActivity.emptyFiltered')
                : t('overview.fullActivity.emptyAll')}
            </p>
            {(searchTerm || selectedCategory !== 'all' || scope !== 'all') && (
              <button
                type="button"
                onClick={() => {
                  setSearchTerm('')
                  setSelectedCategory('all')
                  setScope('all')
                }}
                className="text-xs text-accent hover:underline cursor-pointer"
              >
                {t('overview.fullActivity.resetFilters')}
              </button>
            )}
          </div>
        ) : (
          <div className="relative pl-[2.875rem] space-y-[1.125rem] pb-[1.25rem] pt-[0.25rem]">
            {/* Continuous vertical amber timeline spine centered at 1.0625rem (matches 2.125rem medallions) */}
            <div
              aria-hidden="true"
              className="absolute left-[1.0625rem] top-[0.625rem] bottom-[1.75rem] w-[0.0625rem] bg-gradient-to-b from-accent/65 via-border-strong/55 to-accent/10"
            />

            {chapters.map((chapter) => (
              <section key={chapter.key} className="space-y-[0.5rem]">
                {/* Day / Era Chapter Marker pinned directly onto the timeline spine */}
                <div className="relative flex items-center gap-[0.5rem] py-[0.125rem]">
                  <span
                    aria-hidden="true"
                    className="absolute -left-[2.03125rem] top-1/2 -translate-y-1/2 w-[0.4375rem] h-[0.4375rem] rotate-45 bg-accent-bright border border-panel shadow-glow"
                  />
                  <span className="rpg-title text-[0.6875rem] text-accent-bright shrink-0">
                    {chapter.label}
                  </span>
                  <span className="text-[0.6875rem] rpg-num text-foreground-muted shrink-0">
                    ({chapter.events.length})
                  </span>
                  <div className="flex-1 h-[0.0625rem] bg-gradient-to-r from-border-strong/70 to-transparent" />
                </div>

                {/* Chapter Event Plates */}
                <div className="space-y-[0.5rem]">
                  {chapter.events.map((ev) => (
                    <div
                      key={ev.id}
                      className="obs-plate relative px-[0.875rem] py-[0.625rem] flex flex-wrap items-center justify-between gap-[0.5rem]"
                    >
                      {/* Glowing medallion centered precisely on the spine */}
                      <span className="absolute -left-[2.875rem] top-1/2 -translate-y-1/2">
                        <ChronicleMedallion ev={ev} />
                      </span>

                      <div className="space-y-[0.3125rem] min-w-0 flex-1">
                        <ChronicleSentence ev={ev} t={t} openNpcDetail={openNpcDetail} />
                        <div>{renderEventBadges(ev)}</div>
                      </div>
                    </div>
                  ))}
                </div>
              </section>
            ))}

            {remainingCount > 0 && (
              <div className="flex justify-center pt-[0.25rem]">
                <button
                  type="button"
                  onClick={() => setVisibleCount((n) => n + PAGE_SIZE)}
                  className="px-[0.875rem] py-[0.375rem] rounded-sm text-xs font-semibold border border-border-subtle bg-panel text-foreground-secondary hover:text-accent-bright hover:border-border-accent cursor-pointer transition-colors"
                >
                  {t('overview.fullActivity.showMore', { remaining: remainingCount })}
                </button>
              </div>
            )}
          </div>
        )}
      </ScrollArea>
    </div>
  )
}
