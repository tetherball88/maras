import React, { useState } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { useWindowLayout } from '../layout/WindowLayoutContext'
import { NpcPickerPanel } from '../matchmaking/NpcPickerPanel'
import { StatusAssignment } from '../matchmaking/StatusAssignment'
import { LlmMatchmakingSubPage } from '../matchmaking/LlmMatchmakingSubPage'
import { AdoptionSubPage } from '../matchmaking/AdoptionSubPage'
import { StatusIcon } from '../shared/StatusBadge'
import { areSameFormId } from '../../utils/statusAvailability'
import { RelationshipStatus } from '../../types'
import { HeartHandshake, User, ArrowRightLeft } from 'lucide-react'
import { useTranslation } from '../../i18n'

type NarrowStep = 'a' | 'bond' | 'b'

export const MatchmakingPage: React.FC = () => {
  const { t } = useTranslation()
  const { isMedium } = useWindowLayout()
  const activeSubSection = useMarasStore((s) => s.activeSubSection)
  const settings = useMarasStore((s) => s.settings)
  const npcA = useMarasStore((s) => s.matchmakingNpcA)
  const npcB = useMarasStore((s) => s.matchmakingNpcB)
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const allSkyrimNpcs = useMarasStore((s) => s.allSkyrimNpcs)
  const relationships = useMarasStore((s) => s.relationships)

  const [narrowStep, setNarrowStep] = useState<NarrowStep>('a')

  if (activeSubSection === 'adoption') {
    return <AdoptionSubPage />
  }

  if (activeSubSection === 'llmMatch' && settings.hasSkyrimNet) {
    return <LlmMatchmakingSubPage />
  }

  const getActorName = (id: string | null) => {
    if (!id) return null
    if (id === PLAYER_FORM_ID) {
      return npcProfiles.get(PLAYER_FORM_ID)?.name || t('shared.playerFallback')
    }
    return (
      npcProfiles.get(id)?.name ||
      allSkyrimNpcs.find((n) => n.formId === id)?.name ||
      id
    )
  }

  const nameA = getActorName(npcA)
  const nameB = getActorName(npcB)
  const existingRel =
    npcA && npcB
      ? relationships.find(
          (r) =>
            (areSameFormId(r.actorA, npcA) && areSameFormId(r.actorB, npcB)) ||
            (areSameFormId(r.actorA, npcB) && areSameFormId(r.actorB, npcA)),
        )
      : undefined
  const pairStatus = existingRel?.status ?? RelationshipStatus.Candidate
  const bothSelected = Boolean(npcA && npcB)

  // Compact / Narrow Window (< 56rem): Interactive Pair Bar + Full-Height Step Switcher
  if (isMedium) {
    return (
      <div className="flex flex-col h-full min-h-0 gap-[0.625rem] overflow-hidden">
        {/* Interactive 3-Slot Bond Forge Bar */}
        <div className="grid grid-cols-[minmax(0,1fr)_auto_minmax(0,1fr)] items-stretch gap-[0.375rem] shrink-0">
          <button
            type="button"
            onClick={() => setNarrowStep('a')}
            className={`px-[0.625rem] py-[0.5rem] rounded-sm border text-left transition-colors cursor-pointer flex items-center gap-[0.4375rem] min-w-0 ${
              narrowStep === 'a'
                ? 'bg-accent-soft border-border-strong text-accent-bright shadow-glow'
                : 'bg-panel border-border-divider text-foreground-secondary hover:border-border-accent'
            }`}
          >
            <User className="w-[0.95em] h-[0.95em] shrink-0 text-accent" />
            <div className="min-w-0 flex-1">
              <div className="rpg-label text-[0.5625rem] truncate">
                {t('matchmaking.statusAssignment.npcALabel')}
              </div>
              <div className="text-xs font-bold text-foreground-primary truncate">
                {nameA || t('matchmaking.manual.selectNpcA')}
              </div>
            </div>
          </button>

          <button
            type="button"
            onClick={() => setNarrowStep('bond')}
            className={`px-[0.6875rem] py-[0.375rem] rounded-sm border transition-colors cursor-pointer flex flex-col items-center justify-center gap-[0.125rem] shrink-0 ${
              narrowStep === 'bond'
                ? 'bg-accent-soft border-border-strong text-accent-bright shadow-glow'
                : bothSelected
                  ? 'bg-panel border-border-accent text-accent-bright hover:bg-accent-faint'
                  : 'bg-panel border-border-divider text-foreground-muted hover:border-border-strong'
            }`}
          >
            {bothSelected && pairStatus !== RelationshipStatus.Candidate ? (
              <StatusIcon status={pairStatus} size="1.5rem" showTooltip={false} />
            ) : bothSelected ? (
              <HeartHandshake className="w-[1.125rem] h-[1.125rem] text-accent-bright" />
            ) : (
              <ArrowRightLeft className="w-[1rem] h-[1rem]" />
            )}
            <span className="text-[0.5625rem] uppercase tracking-wider font-semibold">
              {t('matchmaking.manual.bondStepLabel')}
            </span>
          </button>

          <button
            type="button"
            onClick={() => setNarrowStep('b')}
            className={`px-[0.625rem] py-[0.5rem] rounded-sm border text-right transition-colors cursor-pointer flex items-center justify-end gap-[0.4375rem] min-w-0 ${
              narrowStep === 'b'
                ? 'bg-accent-soft border-border-strong text-accent-bright shadow-glow'
                : 'bg-panel border-border-divider text-foreground-secondary hover:border-border-accent'
            }`}
          >
            <div className="min-w-0 flex-1">
              <div className="rpg-label text-[0.5625rem] truncate">
                {t('matchmaking.statusAssignment.npcBLabel')}
              </div>
              <div className="text-xs font-bold text-foreground-primary truncate">
                {nameB || t('matchmaking.manual.selectNpcB')}
              </div>
            </div>
            <User className="w-[0.95em] h-[0.95em] shrink-0 text-accent" />
          </button>
        </div>

        {/* Active Full-Height Panel */}
        <div className="flex-1 min-h-0 flex flex-col overflow-hidden">
          {narrowStep === 'a' && (
            <NpcPickerPanel
              side="a"
              title={t('matchmaking.manual.selectNpcA')}
              fullHeight
              onSelected={() => setNarrowStep(npcB ? 'bond' : 'b')}
            />
          )}
          {narrowStep === 'b' && (
            <NpcPickerPanel
              side="b"
              title={t('matchmaking.manual.selectNpcB')}
              fullHeight
              onSelected={() => setNarrowStep(npcA ? 'bond' : 'a')}
            />
          )}
          {narrowStep === 'bond' && <StatusAssignment fullHeight />}
        </div>
      </div>
    )
  }

  // Wide Window (>= 56rem): Classic 3-Column Bond Forge
  return (
    <div className="cq-match-grid">
      <NpcPickerPanel side="a" title={t('matchmaking.manual.selectNpcA')} />
      <StatusAssignment />
      <NpcPickerPanel side="b" title={t('matchmaking.manual.selectNpcB')} />
    </div>
  )
}
