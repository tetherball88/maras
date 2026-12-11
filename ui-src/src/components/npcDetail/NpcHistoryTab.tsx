import React, { useEffect, useMemo, useState } from 'react'
import { useTranslation } from '../../i18n'
import { useMarasStore } from '../../store/useMarasStore'
import { useNpcHistoryStore } from '../../store/useNpcHistoryStore'
import { AffairStatus, RelationshipStatus } from '../../types'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { areSameFormId } from '../../utils/statusAvailability'
import { formatGameDay } from '../../utils/dateUtils'
import { SearchInput } from '../shared/SearchInput'
import { AppTooltip } from '../shared/AppTooltip'
import { getStatusLabel, StatusBadge, StatusIcon } from '../shared/StatusBadge'
import {
  Activity,
  Baby,
  Brain,
  Compass,
  Crown,
  EyeOff,
  Flame,
  GraduationCap,
  Heart,
  Home,
  Lock,
  MapPin,
  PawPrint,
  RefreshCw,
  Sparkles,
  TrendingDown,
  TrendingUp,
  Unlock,
} from 'lucide-react'
import {
  buildPersonalHistoryTimeline,
  getAffectionReasonLabel,
  groupPersonalHistoryByDay,
  PersonalHistoryCategory,
  PersonalHistoryTimelineItem,
} from './personalHistoryEvents'

type FilterCategory = 'all' | PersonalHistoryCategory
const TOKEN_SPLIT_RE = /(\{[A-Za-z0-9_.-]+\})/g

function normalizeId(formId: string): string {
  return formId.replace(/^0x/i, '').toUpperCase().padStart(8, '0')
}

function formatSignedDelta(delta: number): string {
  const rounded = Math.round(delta * 10) / 10
  const text = Number.isInteger(rounded) ? `${rounded}` : rounded.toFixed(1)
  return rounded > 0 ? `+${text}` : text
}

function formatTimeOfDay(gameDay: number): string | null {
  if (!Number.isFinite(gameDay) || gameDay <= 0) return null
  const frac = gameDay - Math.floor(gameDay)
  if (frac < 0.005) return null
  const totalMinutes = Math.floor(frac * 24 * 60)
  const hours = Math.floor(totalMinutes / 60) % 24
  const mins = totalMinutes % 60
  return `${String(hours).padStart(2, '0')}:${String(mins).padStart(2, '0')}`
}

interface NpcHistoryTabProps {
  npcId: string
}

export const NpcHistoryTab: React.FC<NpcHistoryTabProps> = ({ npcId }) => {
  const { t, tp, revision } = useTranslation()
  const relationships = useMarasStore((s) => s.relationships)
  const children = useMarasStore((s) => s.children)
  const cheatingRecords = useMarasStore((s) => s.cheatingRecords)
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const currentGameDay = useMarasStore((s) => s.currentGameDay)
  const settings = useMarasStore((s) => s.settings)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)

  const normId = normalizeId(npcId)
  const historyPayload = useNpcHistoryStore((s) => s.byFormId[normId])
  const loadingFormId = useNpcHistoryStore((s) => s.loadingFormId)
  const fetchNpcHistory = useNpcHistoryStore((s) => s.fetchNpcHistory)

  const [searchTerm, setSearchTerm] = useState('')
  const [selectedCategory, setSelectedCategory] = useState<FilterCategory>('all')
  const [includeSkyrimNet, setIncludeSkyrimNet] = useState(true)

  const isPlayer = areSameFormId(npcId, PLAYER_FORM_ID)
  const isSyntheticChild = normId.startsWith('FF7')
  const isLoading = loadingFormId === normId
  const canQuerySkyrimNet = Boolean(settings.hasSkyrimNet && !isPlayer && !isSyntheticChild)
  const effectiveIncludeSkyrimNet = canQuerySkyrimNet && includeSkyrimNet

  // Auto-load personal history + general SkyrimNet memories when opening the tab or toggling Intrigue Mode
  useEffect(() => {
    fetchNpcHistory(npcId, effectiveIncludeSkyrimNet)
  }, [npcId, settings.revealSecretsInUI, effectiveIncludeSkyrimNet, fetchNpcHistory])

  const allItems = useMemo(() => {
    void revision
    return buildPersonalHistoryTimeline({
      npcId,
      persistedEntries: historyPayload?.entries ?? [],
      skyrimNetMemories: effectiveIncludeSkyrimNet ? (historyPayload?.skyrimNetMemories ?? []) : [],
      relationships,
      children,
      cheatingRecords,
      npcProfiles,
      t,
    })
  }, [
    npcId,
    historyPayload?.entries,
    historyPayload?.skyrimNetMemories,
    effectiveIncludeSkyrimNet,
    relationships,
    children,
    cheatingRecords,
    npcProfiles,
    t,
    revision,
  ])

  const categoryCounts = useMemo(() => {
    const counts: Record<PersonalHistoryCategory, number> = {
      affection: 0,
      relationship: 0,
      family: 0,
      intimacy: 0,
      memory: 0,
    }
    for (const item of allItems) {
      counts[item.category]++
    }
    return counts
  }, [allItems])

  const filteredItems = useMemo(() => {
    const q = searchTerm.trim().toLowerCase()
    return allItems.filter((item) => {
      if (selectedCategory !== 'all' && item.category !== selectedCategory) return false
      if (q && !item.searchText.includes(q)) return false
      return true
    })
  }, [allItems, selectedCategory, searchTerm])

  const chapters = useMemo(
    () => groupPersonalHistoryByDay(filteredItems, currentGameDay, t),
    [filteredItems, currentGameDay, t],
  )

  const todayDailyEntries = useMemo(() => {
    const raw = historyPayload?.todayDailyAffection ?? {}
    return Object.entries(raw).filter(([, val]) => Math.abs(val) >= 0.01)
  }, [historyPayload?.todayDailyAffection])

  const renderActorLink = (actorId: string | undefined, name: string, key: string) => {
    if (!actorId || areSameFormId(actorId, npcId)) {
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

  const renderTemplateSentence = (item: PersonalHistoryTimelineItem) => {
    if (!item.templateKey) return null
    const rawTemplate = t(item.templateKey)
    const parts = rawTemplate.split(TOKEN_SPLIT_RE)

    return (
      <div className="text-sm text-foreground-secondary leading-snug">
        {parts.map((part, idx) => {
          if (part.startsWith('{') && part.endsWith('}')) {
            const token = part.slice(1, -1)
            const actorRef = item.actorTokens?.[token]
            if (actorRef) {
              return renderActorLink(actorRef.id, actorRef.name, `${item.id}-tok-${idx}`)
            }
            const textVal = item.textTokens?.[token]
            if (textVal !== undefined) {
              return (
                <span key={`${item.id}-tok-${idx}`} className="font-semibold text-accent-bright">
                  {textVal}
                </span>
              )
            }
          }
          return <React.Fragment key={`${item.id}-txt-${idx}`}>{part}</React.Fragment>
        })}
      </div>
    )
  }

  const renderMedallion = (item: PersonalHistoryTimelineItem) => {
    if (item.kind === 'status' && item.status !== undefined) {
      return <StatusIcon status={item.status} size="2.125rem" glow />
    }
    if (item.kind === 'affection') {
      const positive = (item.delta ?? 0) >= 0
      return (
        <span
          className={`medallion medallion-glow w-[2.125rem] h-[2.125rem] ${
            positive ? 'border-status-success/55' : 'border-status-danger/55'
          }`}
        >
          {positive ? (
            <TrendingUp className="w-[1rem] h-[1rem] text-status-success" />
          ) : (
            <TrendingDown className="w-[1rem] h-[1rem] text-status-danger" />
          )}
        </span>
      )
    }
    if (item.kind === 'maras_memory' || item.kind === 'skyrimnet_memory') {
      return (
        <span
          className={`medallion medallion-glow w-[2.125rem] h-[2.125rem] ${
            item.kind === 'maras_memory' ? 'border-accent/60' : 'border-border-strong'
          }`}
        >
          <Brain
            className={`w-[1rem] h-[1rem] ${
              item.kind === 'maras_memory' ? 'text-accent-bright' : 'text-foreground-secondary'
            }`}
          />
        </span>
      )
    }
    if (item.kind === 'intimate_scene') {
      const isAwww = item.code === 'awww'
      return (
        <span
          className={`medallion medallion-glow w-[2.125rem] h-[2.125rem] ${
            isAwww ? 'border-accent/60' : 'border-status-rose/60'
          }`}
        >
          {isAwww ? (
            <Sparkles className="w-[0.95rem] h-[0.95rem] text-accent-bright" />
          ) : (
            <Heart className="w-[0.95rem] h-[0.95rem] text-status-rose" />
          )}
        </span>
      )
    }
    if (item.kind === 'life_event') {
      if (item.code === 'hierarchy_promoted' || item.code === 'hierarchy_demoted') {
        return (
          <span className="medallion medallion-glow w-[2.125rem] h-[2.125rem] border-border-accent">
            <Crown className="w-[0.95rem] h-[0.95rem] text-accent-bright" />
          </span>
        )
      }
      if (item.code === 'moved_home') {
        return (
          <span className="medallion medallion-glow w-[2.125rem] h-[2.125rem] border-accent/55">
            <Home className="w-[0.95rem] h-[0.95rem] text-accent-bright" />
          </span>
        )
      }
      if (item.code === 'relationship_opened') {
        return (
          <span className="medallion medallion-glow w-[2.125rem] h-[2.125rem] border-status-success/55">
            <Unlock className="w-[0.95rem] h-[0.95rem] text-status-success" />
          </span>
        )
      }
      if (item.code === 'relationship_closed') {
        return (
          <span className="medallion medallion-glow w-[2.125rem] h-[2.125rem] border-border-strong">
            <Lock className="w-[0.95rem] h-[0.95rem] text-accent" />
          </span>
        )
      }
      return (
        <span className="medallion medallion-glow w-[2.125rem] h-[2.125rem] border-status-danger/55">
          <Flame className="w-[0.95rem] h-[0.95rem] text-status-danger" />
        </span>
      )
    }
    if (item.code === 'child_adopted_pet' || item.code === 'child_adopted_critter') {
      return (
        <span className="medallion medallion-glow w-[2.125rem] h-[2.125rem] border-status-success/55">
          <PawPrint className="w-[0.95rem] h-[0.95rem] text-status-success" />
        </span>
      )
    }
    if (item.code === 'child_moved_home') {
      return (
        <span className="medallion medallion-glow w-[2.125rem] h-[2.125rem] border-accent/55">
          <Home className="w-[0.95rem] h-[0.95rem] text-accent-bright" />
        </span>
      )
    }
    if (item.code === 'child_daedric_blessing') {
      return (
        <span className="medallion medallion-glow w-[2.125rem] h-[2.125rem] border-accent/60">
          <Sparkles className="w-[0.95rem] h-[0.95rem] text-accent-bright" />
        </span>
      )
    }
    if (item.code === 'child_beastblood') {
      return (
        <span className="medallion medallion-glow w-[2.125rem] h-[2.125rem] border-status-warning/60">
          <Flame className="w-[0.95rem] h-[0.95rem] text-status-warning" />
        </span>
      )
    }
    if (
      item.kind === 'training' ||
      item.code === 'sent_to_training' ||
      item.code === 'became_adult'
    ) {
      return (
        <span className="medallion medallion-glow w-[2.125rem] h-[2.125rem] border-status-rose/50">
          <GraduationCap className="w-[1rem] h-[1rem] text-status-rose" />
        </span>
      )
    }
    if (item.code === 'travel_started' || item.code === 'family_visit') {
      return (
        <span className="medallion medallion-glow w-[2.125rem] h-[2.125rem] border-accent/55">
          <Compass className="w-[1rem] h-[1rem] text-accent-bright" />
        </span>
      )
    }
    if (item.kind === 'expecting' || item.code === 'expecting') {
      return (
        <span className="medallion medallion-glow w-[2.125rem] h-[2.125rem] border-status-rose/50">
          <Heart className="w-[0.95rem] h-[0.95rem] text-status-rose" />
        </span>
      )
    }
    if (item.category === 'family') {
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

  const renderItemContent = (item: PersonalHistoryTimelineItem) => {
    if (item.kind === 'affection') {
      const delta = item.delta ?? 0
      const positive = delta >= 0
      const hasResultingScore = item.resultingScore !== undefined && item.resultingScore >= 0
      return (
        <div className="space-y-[0.3125rem] min-w-0 flex-1">
          <div className="flex items-center gap-[0.4375rem] flex-wrap">
            <span
              className={`inline-flex items-center px-[0.4375rem] py-[0.0625rem] rounded-sm text-xs font-bold rpg-num border ${
                positive
                  ? 'bg-status-success-soft text-status-success border-status-success/40'
                  : 'bg-status-danger-soft text-status-danger border-status-danger/40'
              }`}
            >
              {formatSignedDelta(delta)}
            </span>
            <span className="text-sm font-semibold text-foreground-primary">
              {item.bodyText}
            </span>
            {item.detailText && (
              <span className="text-xs text-accent-bright font-medium">
                · {item.detailText}
              </span>
            )}
            {hasResultingScore ? (
              <span className="text-xs text-foreground-muted rpg-num">
                ({t('npcDetail.history.resultingScore', { score: item.resultingScore })})
              </span>
            ) : (
              <span className="px-[0.375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-panel-inset text-foreground-muted border border-border-divider">
                {t('npcDetail.history.badgeDailyAffection')}
              </span>
            )}
          </div>
          {item.isSecret && (
            <div>
              <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-warning-soft text-status-warning border border-status-warning/40">
                <EyeOff className="w-[0.85em] h-[0.85em]" />
                <span>{t('npcDetail.history.badgeSecret')}</span>
              </span>
            </div>
          )}
        </div>
      )
    }

    if (item.kind === 'maras_memory' || item.kind === 'skyrimnet_memory') {
      const isSkyrimNetGeneral = item.kind === 'skyrimnet_memory'
      const timeStr = formatTimeOfDay(item.timestamp)
      const dateLabel =
        item.timestamp > 0
          ? `${t('utils.date.dayNumber', { day: Math.floor(item.timestamp) })}${
              timeStr ? ` · ${timeStr}` : ''
            } (${formatGameDay(item.timestamp, currentGameDay)})`
          : item.timestampLabel || undefined

      return (
        <div className="space-y-[0.375rem] min-w-0 flex-1">
          <p className="text-sm text-foreground-primary italic leading-relaxed">
            &ldquo;{item.bodyText}&rdquo;
          </p>
          <div className="flex items-center gap-[0.375rem] flex-wrap">
            {isSkyrimNetGeneral ? (
              <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-panel-inset text-foreground-secondary border border-border-subtle">
                <Brain className="w-[0.85em] h-[0.85em]" />
                <span>{t('npcDetail.history.badgeSkyrimNetMemory')}</span>
              </span>
            ) : (
              <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-accent-soft text-accent-bright border border-border-subtle">
                <Brain className="w-[0.85em] h-[0.85em]" />
                <span>{t('npcDetail.history.badgeMarasMemory')}</span>
              </span>
            )}
            {isSkyrimNetGeneral && item.code && (
              <span className="px-[0.375rem] py-[0.0625rem] rounded-sm text-[0.625rem] font-semibold uppercase tracking-wider bg-panel border border-border-divider text-foreground-muted">
                {item.code}
              </span>
            )}
            {item.emotion && (
              <span className="px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-rose-soft text-status-rose border border-status-rose/40">
                {item.emotion}
              </span>
            )}
            {item.location && (
              <span className="inline-flex items-center gap-[0.2rem] text-[0.6875rem] text-foreground-muted">
                <MapPin className="w-[0.85em] h-[0.85em]" />
                <span>{item.location}</span>
              </span>
            )}
            {isSkyrimNetGeneral && !settings.revealSecretsInUI && (
              <AppTooltip content={t('npcDetail.history.skyrimNetSpoilerTooltip')}>
                <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-warning-soft text-status-warning border border-status-warning/40">
                  <EyeOff className="w-[0.85em] h-[0.85em]" />
                  <span>{t('npcDetail.history.skyrimNetSpoilerBadge')}</span>
                </span>
              </AppTooltip>
            )}
            {item.isSecret && (
              <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-warning-soft text-status-warning border border-status-warning/40">
                <EyeOff className="w-[0.85em] h-[0.85em]" />
                <span>{t('npcDetail.history.badgeSecret')}</span>
              </span>
            )}
            {dateLabel && (
              <span className="ml-auto text-[0.6875rem] text-foreground-muted rpg-num shrink-0">
                {dateLabel}
              </span>
            )}
          </div>
        </div>
      )
    }

    if (item.kind === 'intimate_scene') {
      return (
        <div className="space-y-[0.3125rem] min-w-0 flex-1">
          {renderTemplateSentence(item)}
          <div className="flex items-center gap-[0.375rem] flex-wrap">
            <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-rose-soft text-status-rose border border-status-rose/40">
              <Heart className="w-[0.85em] h-[0.85em]" />
              <span>{item.frameworkLabel || t('npcDetail.history.badgeIntimacy')}</span>
            </span>
            {item.isSecret && (
              <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-danger-soft text-status-danger border border-status-danger/40">
                <EyeOff className="w-[0.85em] h-[0.85em]" />
                <span>{t('npcDetail.history.badgeSecretAffair')}</span>
              </span>
            )}
          </div>
        </div>
      )
    }

    if (item.kind === 'status' && item.status !== undefined) {
      const showPriorStatus =
        item.timestamp < 0 ||
        (item.fromStatus !== undefined &&
          item.fromStatus !== RelationshipStatus.Candidate &&
          item.fromStatus !== RelationshipStatus.Unknown &&
          item.fromStatus !== item.status)
      const fromLabel =
        item.timestamp < 0
          ? t('overview.fullActivity.preExisting')
          : item.fromStatus !== undefined
            ? getStatusLabel(item.fromStatus)
            : ''

      return (
        <div className="space-y-[0.3125rem] min-w-0 flex-1">
          {renderTemplateSentence(item)}
          <div className="flex items-center gap-[0.375rem] text-xs text-foreground-muted flex-wrap">
            {showPriorStatus && fromLabel && (
              <>
                <span className="bg-panel-inset px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.6875rem] border border-border-divider">
                  {fromLabel}
                </span>
                <span>→</span>
              </>
            )}
            <StatusBadge status={item.status} showLabel showIcon={false} />
          </div>
        </div>
      )
    }

    if (item.kind === 'affair') {
      const affairLabel =
        item.affairStatus === AffairStatus.EndedConfronted
          ? t('overview.fullActivity.badgeAffairConfronted')
          : item.affairIsSecret
            ? t('overview.fullActivity.badgeAffairSecret')
            : t('overview.fullActivity.badgeAffair')

      return (
        <div className="space-y-[0.3125rem] min-w-0 flex-1">
          {renderTemplateSentence(item)}
          <div>
            <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-danger-soft text-status-danger border border-status-danger/40">
              <Flame className="w-[0.85em] h-[0.85em]" />
              <span>{affairLabel}</span>
            </span>
          </div>
        </div>
      )
    }

    if (item.kind === 'life_event') {
      const isPositive =
        item.code === 'hierarchy_promoted' || item.code === 'relationship_opened'
      const isNegative =
        item.code === 'widowed' ||
        item.code === 'partner_deceased' ||
        item.code === 'proposal_declined' ||
        item.code === 'proposal_rejected' ||
        item.code === 'hierarchy_demoted' ||
        item.code === 'pregnancy_lost'
      const badgeLabel =
        item.code === 'hierarchy_promoted' || item.code === 'hierarchy_demoted'
          ? t('npcDetail.history.badgeHierarchy')
          : item.code === 'moved_home'
            ? t('npcDetail.history.badgeHousing')
            : item.code === 'relationship_opened' || item.code === 'relationship_closed'
              ? t('npcDetail.history.badgeRelationship')
              : item.code === 'widowed' || item.code === 'partner_deceased'
                ? t('npcDetail.history.badgeBereavement')
                : item.code === 'pregnancy_lost'
                  ? t('npcDetail.history.badgeFamily')
                  : t('npcDetail.history.badgeProposal')

      return (
        <div className="space-y-[0.3125rem] min-w-0 flex-1">
          {renderTemplateSentence(item)}
          <div className="flex items-center gap-[0.375rem] flex-wrap">
            <span
              className={`inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider border ${
                isPositive
                  ? 'bg-status-success-soft text-status-success border-status-success/40'
                  : isNegative
                    ? 'bg-status-danger-soft text-status-danger border-status-danger/40'
                    : 'bg-accent-soft text-accent-bright border-border-subtle'
              }`}
            >
              <span>{badgeLabel}</span>
            </span>
            {item.isSecret && (
              <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-warning-soft text-status-warning border border-status-warning/40">
                <EyeOff className="w-[0.85em] h-[0.85em]" />
                <span>{t('npcDetail.history.badgeSecret')}</span>
              </span>
            )}
          </div>
        </div>
      )
    }

    // Family / child milestone badges
    const isTrainingBadge =
      item.kind === 'training' ||
      item.code === 'sent_to_training' ||
      item.code === 'became_adult'
    const isAdoptionBadge = item.kind === 'adoption' || item.code === 'adopted'
    const isTravelBadge = item.code === 'travel_started' || item.code === 'family_visit'
    const isCustodyLostBadge =
      item.code === 'custody_lost' ||
      item.code === 'custody_lost_divorce' ||
      item.code === 'child_orphaned'
    const isCustodyGainedBadge =
      item.code === 'custody_gained' ||
      item.code === 'custody_inherited' ||
      item.code === 'custody_retained_divorce'

    return (
      <div className="space-y-[0.3125rem] min-w-0 flex-1">
        {renderTemplateSentence(item)}
        <div className="flex items-center gap-[0.375rem] flex-wrap">
          {isTrainingBadge ? (
            <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-rose-soft text-status-rose border border-status-rose/40">
              <GraduationCap className="w-[0.85em] h-[0.85em]" />
              <span>
                {item.code === 'became_adult'
                  ? t('npcDetail.history.badgeGraduated')
                  : t('overview.fullActivity.badgeTraining')}
              </span>
            </span>
          ) : isAdoptionBadge ? (
            <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-success-soft text-status-success border border-status-success/40">
              <Sparkles className="w-[0.85em] h-[0.85em]" />
              <span>{t('overview.fullActivity.badgeAdoption')}</span>
            </span>
          ) : isCustodyLostBadge ? (
            <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-danger-soft text-status-danger border border-status-danger/40">
              <Baby className="w-[0.85em] h-[0.85em]" />
              <span>{t('npcDetail.history.badgeCustodyLost')}</span>
            </span>
          ) : isCustodyGainedBadge ? (
            <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-success-soft text-status-success border border-status-success/40">
              <Baby className="w-[0.85em] h-[0.85em]" />
              <span>{t('npcDetail.history.badgeCustodyGained')}</span>
            </span>
          ) : isTravelBadge ? (
            <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-accent-soft text-accent-bright border border-border-subtle">
              <Compass className="w-[0.85em] h-[0.85em]" />
              <span>{t('npcDetail.history.badgeTravel')}</span>
            </span>
          ) : (
            <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-accent-soft text-accent-bright border border-border-subtle">
              <Baby className="w-[0.85em] h-[0.85em]" />
              <span>{t('npcDetail.history.badgeFamily')}</span>
            </span>
          )}
          {item.isSecret && (
            <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider bg-status-warning-soft text-status-warning border border-status-warning/40">
              <EyeOff className="w-[0.85em] h-[0.85em]" />
              <span>{t('npcDetail.history.badgeSecret')}</span>
            </span>
          )}
        </div>
      </div>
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
      label: t('overview.fullActivity.filterAll', { count: allItems.length }),
      show: true,
      icon: null,
    },
    {
      id: 'affection',
      label: t('npcDetail.history.filterAffection', { count: categoryCounts.affection }),
      show: categoryCounts.affection > 0 || selectedCategory === 'affection',
      icon: <TrendingUp className="w-[0.95em] h-[0.95em]" />,
    },
    {
      id: 'relationship',
      label: t('npcDetail.history.filterRelationships', { count: categoryCounts.relationship }),
      show: categoryCounts.relationship > 0 || selectedCategory === 'relationship',
      icon: <StatusIcon status={RelationshipStatus.Married} size="1.125rem" showTooltip={false} />,
    },
    {
      id: 'family',
      label: t('npcDetail.history.filterFamily', { count: categoryCounts.family }),
      show: categoryCounts.family > 0 || selectedCategory === 'family',
      icon: <Baby className="w-[0.95em] h-[0.95em]" />,
    },
    {
      id: 'intimacy',
      label: t('npcDetail.history.filterIntimacy', { count: categoryCounts.intimacy }),
      show: categoryCounts.intimacy > 0 || selectedCategory === 'intimacy',
      icon: <Heart className="w-[0.95em] h-[0.95em]" />,
    },
    {
      id: 'memory',
      label: t('npcDetail.history.filterMemories', { count: categoryCounts.memory }),
      show: categoryCounts.memory > 0 || selectedCategory === 'memory',
      icon: <Brain className="w-[0.95em] h-[0.95em]" />,
    },
  ]

  return (
    <div className="space-y-[0.875rem] pb-[1.25rem]">
      {/* Header Controls: Search + Count + Refresh */}
      <div className="flex flex-wrap items-center justify-between gap-[0.5rem]">
        <div className="flex items-center gap-[0.5rem] flex-wrap">
          <span className="text-xs text-foreground-muted">
            {tp('overview.fullActivity.totalEvents', filteredItems.length)}
          </span>
          <AppTooltip content={t('npcDetail.history.refreshTooltip')}>
            <button
              type="button"
              onClick={() => fetchNpcHistory(npcId, effectiveIncludeSkyrimNet)}
              disabled={isLoading}
              className="inline-flex items-center gap-[0.25rem] px-[0.5rem] py-[0.25rem] rounded-sm text-xs font-semibold border border-border-subtle bg-panel text-foreground-secondary hover:text-accent-bright hover:border-border-accent disabled:opacity-50 cursor-pointer transition-colors"
            >
              <RefreshCw className={`w-[0.875em] h-[0.875em] ${isLoading ? 'animate-spin' : ''}`} />
              <span>{t('npcDetail.history.refreshButton')}</span>
            </button>
          </AppTooltip>
          {canQuerySkyrimNet && (
            <AppTooltip content={t('npcDetail.history.skyrimNetToggleTooltip')}>
              <button
                type="button"
                onClick={() => setIncludeSkyrimNet((v) => !v)}
                className={`inline-flex items-center gap-[0.25rem] px-[0.5rem] py-[0.25rem] rounded-sm text-xs font-semibold border cursor-pointer transition-colors ${
                  includeSkyrimNet
                    ? 'bg-accent-soft text-accent-bright border-border-accent'
                    : 'bg-panel text-foreground-muted border-border-subtle hover:text-foreground-primary'
                }`}
              >
                <Brain className="w-[0.875em] h-[0.875em]" />
                <span>
                  {includeSkyrimNet
                    ? t('npcDetail.history.skyrimNetToggleOn')
                    : t('npcDetail.history.skyrimNetToggleOff')}
                </span>
              </button>
            </AppTooltip>
          )}
        </div>

        <SearchInput
          value={searchTerm}
          onChange={setSearchTerm}
          placeholder={t('npcDetail.history.searchPlaceholder')}
          className="flex-1 min-w-[12rem] max-w-[19rem]"
        />
      </div>

      {/* Category Filter Pills */}
      <div className="flex items-center gap-[0.3125rem] flex-wrap pb-[0.5625rem] border-b border-border-divider">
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

      {/* Today's Pending Daily Affection Strip */}
      {todayDailyEntries.length > 0 && !isPlayer && (
        <div className="obs-plate px-[0.75rem] py-[0.5rem] flex items-center gap-[0.5rem] flex-wrap text-xs">
          <span className="rpg-label shrink-0">{t('npcDetail.history.todayPendingLabel')}</span>
          <div className="flex items-center gap-[0.375rem] flex-wrap">
            {todayDailyEntries.map(([reasonKey, val]) => {
              const pos = val >= 0
              return (
                <span
                  key={reasonKey}
                  className={`inline-flex items-center gap-[0.25rem] px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.6875rem] font-semibold border ${
                    pos
                      ? 'bg-status-success-soft text-status-success border-status-success/35'
                      : 'bg-status-danger-soft text-status-danger border-status-danger/35'
                  }`}
                >
                  <span className="rpg-num">{formatSignedDelta(val)}</span>
                  <span>{getAffectionReasonLabel(reasonKey, t)}</span>
                </span>
              )
            })}
          </div>
        </div>
      )}

      {/* Personal Day-Grouped Timeline */}
      {filteredItems.length === 0 ? (
        <div className="obs-plate flex flex-col items-center justify-center py-[2.5rem] gap-[0.5rem] text-center">
          <Activity className="w-[1.75rem] h-[1.75rem] text-foreground-muted opacity-50" />
          <p className="text-xs text-foreground-muted">
            {searchTerm || selectedCategory !== 'all'
              ? t('overview.fullActivity.emptyFiltered')
              : t('npcDetail.history.emptyAll')}
          </p>
          {(searchTerm || selectedCategory !== 'all') && (
            <button
              type="button"
              onClick={() => {
                setSearchTerm('')
                setSelectedCategory('all')
              }}
              className="text-xs text-accent hover:underline cursor-pointer"
            >
              {t('overview.fullActivity.resetFilters')}
            </button>
          )}
        </div>
      ) : (
        <div className="relative pl-[2.875rem] space-y-[1rem] pt-[0.25rem]">
          <div
            aria-hidden="true"
            className="absolute left-[1.0625rem] top-[0.625rem] bottom-[1.25rem] w-[0.0625rem] bg-gradient-to-b from-accent/65 via-border-strong/55 to-accent/10"
          />

          {chapters.map((chapter) => (
            <section key={chapter.key} className="space-y-[0.5rem]">
              <div className="relative flex items-center gap-[0.5rem] py-[0.125rem]">
                <span
                  aria-hidden="true"
                  className="absolute -left-[2.03125rem] top-1/2 -translate-y-1/2 w-[0.4375rem] h-[0.4375rem] rotate-45 bg-accent-bright border border-panel shadow-glow"
                />
                <span className="rpg-title text-[0.6875rem] text-accent-bright shrink-0">
                  {chapter.label}
                </span>
                <span className="text-[0.6875rem] rpg-num text-foreground-muted shrink-0">
                  ({chapter.items.length})
                </span>
                <div className="flex-1 h-[0.0625rem] bg-gradient-to-r from-border-strong/70 to-transparent" />
              </div>

              <div className="space-y-[0.5rem]">
                {chapter.items.map((item) => (
                  <div
                    key={item.id}
                    className="obs-plate relative px-[0.875rem] py-[0.625rem] flex flex-wrap items-center justify-between gap-[0.5rem]"
                  >
                    <span className="absolute -left-[2.875rem] top-1/2 -translate-y-1/2">
                      {renderMedallion(item)}
                    </span>
                    {renderItemContent(item)}
                  </div>
                ))}
              </div>
            </section>
          ))}
        </div>
      )}
    </div>
  )
}
