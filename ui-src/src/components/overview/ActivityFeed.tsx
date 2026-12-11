import React, { useMemo } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { AmberRule } from '../shared/AmberRule'
import { formatGameDay } from '../../utils/dateUtils'
import { ArrowRight } from 'lucide-react'
import { useTranslation } from '../../i18n'
import { buildChronicleEvents } from './chronicleEvents'
import { ChronicleMedallion, ChronicleSentence } from './ChronicleEventVisuals'

interface ActivityFeedProps {
  limit?: number
}

export const ActivityFeed: React.FC<ActivityFeedProps> = ({ limit = 6 }) => {
  const { t, tp, revision } = useTranslation()
  const relationships = useMarasStore((s) => s.relationships)
  const children = useMarasStore((s) => s.children)
  const cheatingRecords = useMarasStore((s) => s.cheatingRecords)
  const chronicleHistory = useMarasStore((s) => s.chronicleEvents)
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const currentGameDay = useMarasStore((s) => s.currentGameDay)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)
  const setActiveTab = useMarasStore((s) => s.setActiveTab)
  const setActiveSubSection = useMarasStore((s) => s.setActiveSubSection)

  const events = useMemo(() => {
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
            {events.slice(0, limit).map((ev) => (
              <div
                key={ev.id}
                className="relative flex items-center justify-between gap-[0.5rem] py-[0.3125rem] px-[0.5rem] rounded-sm hover:bg-accent-faint transition-colors text-xs"
              >
                <span className="absolute -left-[1.625rem] top-1/2 -translate-y-1/2">
                  <ChronicleMedallion ev={ev} compact />
                </span>
                <div className="flex-1 min-w-0 pl-[0.375rem]">
                  <ChronicleSentence
                    ev={ev}
                    t={t}
                    openNpcDetail={openNpcDetail}
                    className="text-xs text-foreground-secondary leading-snug"
                  />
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
