import React from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { getStatusLabel, StatusIcon } from '../shared/StatusBadge'
import { AmberRule } from '../shared/AmberRule'
import { formatGameDay } from '../../utils/dateUtils'
import { ArrowRight } from 'lucide-react'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { RelationshipStatus } from '../../types'
import { useTranslation } from '../../i18n'

interface ActivityFeedProps {
  limit?: number
}

export const ActivityFeed: React.FC<ActivityFeedProps> = ({ limit = 6 }) => {
  const { t, tp } = useTranslation()
  const relationships = useMarasStore((s) => s.relationships)
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const currentGameDay = useMarasStore((s) => s.currentGameDay)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)
  const setActiveTab = useMarasStore((s) => s.setActiveTab)
  const setActiveSubSection = useMarasStore((s) => s.setActiveSubSection)

  const events: Array<{
    actorA: string
    actorB: string
    fromStatus: number
    toStatus: number
    timestamp: number
    orderIndex: number
  }> = []

  relationships.forEach((r) => {
    r.statusHistory.forEach((h, histIdx) => {
      events.push({
        actorA: r.actorA,
        actorB: r.actorB,
        fromStatus: h.fromStatus,
        toStatus: h.toStatus,
        timestamp: h.timestamp,
        orderIndex: histIdx,
      })
    })
  })

  events.sort((a, b) => {
    if (Math.abs(b.timestamp - a.timestamp) > 0.0001) {
      return b.timestamp - a.timestamp
    }
    return b.orderIndex - a.orderIndex
  })

  const getName = (id: string) => {
    if (id === PLAYER_FORM_ID)
      return npcProfiles.get(PLAYER_FORM_ID)?.name || t('shared.playerFallback')
    return npcProfiles.get(id)?.name || t('shared.unknownNpc')
  }

  const getStatusTextClass = (status: number) => {
    if (
      status === RelationshipStatus.Divorced ||
      status === RelationshipStatus.Jilted ||
      status === RelationshipStatus.ExDating ||
      status === RelationshipStatus.ExLover
    ) {
      return 'text-status-danger'
    }
    if (status === RelationshipStatus.Married) return 'text-accent-bright'
    if (status === RelationshipStatus.Dating) return 'text-status-success'
    if (status === RelationshipStatus.Lover) return 'text-status-rose'
    return 'text-accent'
  }

  const renderActorName = (actorId: string) => (
    <span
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
      className="font-semibold text-foreground-primary hover:text-accent-bright hover:underline cursor-pointer transition-colors"
    >
      {getName(actorId)}
    </span>
  )

  return (
    <section className="space-y-[0.625rem]">
      <div className="flex items-center justify-between gap-[0.5rem]">
        <h3 className="rpg-title text-xs text-accent">{t('overview.activity.title')}</h3>
        <button
          type="button"
          onClick={() => {
            setActiveTab('society')
            setActiveSubSection('activity')
          }}
          className="text-xs font-semibold text-foreground-secondary hover:text-accent-bright inline-flex items-center gap-[0.25rem] cursor-pointer transition-colors"
        >
          <span>
            {t('overview.activity.viewFullFeed')} ({tp('overview.activity.eventsCount', events.length)})
          </span>
          <ArrowRight className="w-[0.875em] h-[0.875em]" />
        </button>
      </div>
      <AmberRule variant="left" />

      {events.length === 0 ? (
        <div className="obs-plate p-[1.5rem] text-xs text-foreground-muted text-center">
          {t('overview.activity.empty')}
        </div>
      ) : (
        <div className="obs-plate max-h-[20.5rem] overflow-y-auto px-[0.75rem] py-[0.5rem]">
          <div className="relative pl-[1.625rem] space-y-[0.375rem]">
            <div
              aria-hidden="true"
              className="absolute left-[0.8125rem] top-[0.625rem] bottom-[0.625rem] w-[0.0625rem] bg-gradient-to-b from-accent/50 to-accent/5"
            />
            {events.slice(0, limit).map((ev, idx) => (
              <div
                key={idx}
                className="relative flex items-center justify-between gap-[0.5rem] py-[0.3125rem] px-[0.5rem] rounded-sm hover:bg-accent-faint transition-colors text-xs"
              >
                <span className="absolute -left-[1.625rem] top-1/2 -translate-y-1/2">
                  <StatusIcon status={ev.toStatus} size="1.5rem" />
                </span>
                <div className="flex-1 min-w-0 pl-[0.375rem] flex items-center gap-[0.3125rem] flex-wrap">
                  {renderActorName(ev.actorA)}
                  <span className="text-foreground-muted">&amp;</span>
                  {renderActorName(ev.actorB)}
                  <span className="text-foreground-muted">→</span>
                  <span className={`font-semibold ${getStatusTextClass(ev.toStatus)}`}>
                    {getStatusLabel(ev.toStatus)}
                  </span>
                </div>
                <span className="text-[0.6875rem] text-foreground-muted shrink-0">
                  {formatGameDay(ev.timestamp, currentGameDay)}
                </span>
              </div>
            ))}
          </div>
        </div>
      )}
    </section>
  )
}
