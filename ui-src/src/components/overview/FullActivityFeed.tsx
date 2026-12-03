import React, { useMemo, useState } from 'react'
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
  Sparkles,
} from 'lucide-react'
import { AffairStatus, RelationshipStatus } from '../../types'
import { useTranslation } from '../../i18n'
import {
  buildChronicleEvents,
  ChronicleCategory,
  ChronicleEvent,
  groupChronicleByDay,
} from './chronicleEvents'

type FilterCategory = 'all' | ChronicleCategory
type ChronicleScope = 'all' | 'household' | 'npcSociety'

const TOKEN_SPLIT_RE = /(\{[A-Za-z0-9_.-]+\})/g

export const FullActivityFeed: React.FC = () => {
  const { t, tp, revision } = useTranslation()
  const relationships = useMarasStore((s) => s.relationships)
  const children = useMarasStore((s) => s.children)
  const cheatingRecords = useMarasStore((s) => s.cheatingRecords)
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const currentGameDay = useMarasStore((s) => s.currentGameDay)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)

  const [searchTerm, setSearchTerm] = useState('')
  const [selectedCategory, setSelectedCategory] = useState<FilterCategory>('all')
  const [scope, setScope] = useState<ChronicleScope>('all')

  const allEvents = useMemo(() => {
    void revision
    return buildChronicleEvents({
      relationships,
      children,
      cheatingRecords,
      npcProfiles,
      t,
    })
  }, [relationships, children, cheatingRecords, npcProfiles, t, revision])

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

  const chapters = useMemo(
    () => groupChronicleByDay(filteredEvents, currentGameDay, t),
    [filteredEvents, currentGameDay, t],
  )

  const renderActorLink = (actorId: string | undefined, name: string, key: string) => {
    if (!actorId) {
      return (
        <span key={key} className="font-bold text-foreground-primary">
          {name}
        </span>
      )
    }
    return (
      <span
        key={key}
        role="button"
        tabIndex={0}
        onClick={(e) => {
          e.stopPropagation()
          openNpcDetail(actorId)
        }}
        onKeyDown={(e) => {
          if (e.key === 'Enter' || e.key === ' ') {
            e.preventDefault()
            openNpcDetail(actorId)
          }
        }}
        className="font-bold text-foreground-primary hover:text-accent-bright hover:underline cursor-pointer transition-colors"
      >
        {name}
      </span>
    )
  }

  const renderChronicleSentence = (ev: ChronicleEvent) => {
    const rawTemplate = t(ev.templateKey)
    const parts = rawTemplate.split(TOKEN_SPLIT_RE)

    return (
      <div className="text-sm text-foreground-secondary leading-snug">
        {parts.map((part, idx) => {
          if (part.startsWith('{') && part.endsWith('}')) {
            const token = part.slice(1, -1)
            const actorRef = ev.actorTokens[token]
            if (actorRef) {
              return renderActorLink(actorRef.id, actorRef.name, `${ev.id}-tok-${idx}`)
            }
            const textVal = ev.textTokens?.[token]
            if (textVal !== undefined) {
              return (
                <span key={`${ev.id}-tok-${idx}`} className="font-semibold text-accent-bright">
                  {textVal}
                </span>
              )
            }
          }
          return <React.Fragment key={`${ev.id}-txt-${idx}`}>{part}</React.Fragment>
        })}
      </div>
    )
  }

  const renderMedallion = (ev: ChronicleEvent) => {
    if (ev.kind === 'status' && ev.status !== undefined) {
      return <StatusIcon status={ev.status} size="2.125rem" glow />
    }
    if (ev.kind === 'training') {
      return (
        <span className="medallion medallion-glow w-[2.125rem] h-[2.125rem] border-status-rose/50">
          <GraduationCap className="w-[1rem] h-[1rem] text-status-rose" />
        </span>
      )
    }
    if (ev.kind === 'expecting') {
      return (
        <span className="medallion medallion-glow w-[2.125rem] h-[2.125rem] border-status-rose/50">
          <Heart className="w-[0.95rem] h-[0.95rem] text-status-rose" />
        </span>
      )
    }
    if (ev.kind === 'birth' || ev.kind === 'adoption') {
      return (
        <span className="medallion medallion-glow w-[2.125rem] h-[2.125rem] border-border-accent">
          <Baby className="w-[1rem] h-[1rem] text-accent-bright" />
        </span>
      )
    }
    return (
      <span className="medallion medallion-glow w-[2.125rem] h-[2.125rem] border-status-danger/55">
        <Flame className="w-[1rem] h-[1rem] text-status-danger" />
      </span>
    )
  }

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
                        {renderMedallion(ev)}
                      </span>

                      <div className="space-y-[0.3125rem] min-w-0 flex-1">
                        {renderChronicleSentence(ev)}
                        <div>{renderEventBadges(ev)}</div>
                      </div>
                    </div>
                  ))}
                </div>
              </section>
            ))}
          </div>
        )}
      </ScrollArea>
    </div>
  )
}
