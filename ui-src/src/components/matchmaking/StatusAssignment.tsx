import React, { useEffect, useRef, useState } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { useDashboardNoticeStore } from '../../store/useDashboardNoticeStore'
import { RelationshipStatus } from '../../types'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { StatusBadge, StatusIcon } from '../shared/StatusBadge'
import { AppTooltip } from '../shared/AppTooltip'
import { Button } from '../ui/button'
import { ScrollArea } from '@/components/ui/scroll-area'
import { HeartHandshake, AlertCircle, Check, Trash2, EyeOff } from 'lucide-react'
import { useAvailableStatuses, areSameFormId } from '../../utils/statusAvailability'
import { useTranslation } from '../../i18n'

interface StatusAssignmentProps {
  fullHeight?: boolean
}

export const StatusAssignment: React.FC<StatusAssignmentProps> = ({ fullHeight = false }) => {
  const { t } = useTranslation()
  const npcA = useMarasStore((s) => s.matchmakingNpcA)
  const npcB = useMarasStore((s) => s.matchmakingNpcB)
  const relationships = useMarasStore((s) => s.relationships)
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const revealSecretsInUI = useMarasStore((s) => Boolean(s.settings.revealSecretsInUI))
  const assignRelationship = useMarasStore((s) => s.assignRelationshipStatus)
  const removeRelationship = useMarasStore((s) => s.removeRelationship)
  const lastRejectedSeq = useDashboardNoticeStore((s) => s.lastRejectedSeq)

  const [selectedTargetStatus, setSelectedTargetStatus] = useState<RelationshipStatus | null>(null)
  const [successFeedback, setSuccessFeedback] = useState(false)
  const feedbackTimerRef = useRef<ReturnType<typeof setTimeout> | null>(null)

  useEffect(() => {
    if (lastRejectedSeq > 0) {
      if (feedbackTimerRef.current !== null) {
        clearTimeout(feedbackTimerRef.current)
        feedbackTimerRef.current = null
      }
      setSuccessFeedback(false)
    }
  }, [lastRejectedSeq])

  useEffect(() => {
    return () => {
      if (feedbackTimerRef.current !== null) {
        clearTimeout(feedbackTimerRef.current)
      }
    }
  }, [])

  const statusOptions = useAvailableStatuses(npcA, npcB)

  if (!npcA || !npcB) {
    const promptSegments = t('matchmaking.statusAssignment.selectPrompt', {
      npcA: '[[NPCA]]',
      npcB: '[[NPCB]]',
    }).split(/(\[\[NPCA\]\]|\[\[NPCB\]\])/g)

    return (
      <div
        className={`w-full obs-plate flex items-center justify-center p-[1.5rem] text-center text-foreground-muted ${
          fullHeight ? 'flex-1 h-full min-h-0' : 'cq-match-pane'
        }`}
      >
        <div className="flex flex-col items-center gap-[0.75rem] max-w-[16rem]">
          <span className="medallion medallion-glow w-[3.25rem] h-[3.25rem]">
            <HeartHandshake className="w-[1.5rem] h-[1.5rem] text-accent-bright" />
          </span>
          <span className="text-xs leading-relaxed">
            {promptSegments.map((seg, idx) =>
              seg === '[[NPCA]]' ? (
                <strong key={idx} className="text-accent-bright">
                  {t('matchmaking.statusAssignment.npcALabel')}
                </strong>
              ) : seg === '[[NPCB]]' ? (
                <strong key={idx} className="text-accent-bright">
                  {t('matchmaking.statusAssignment.npcBLabel')}
                </strong>
              ) : (
                <React.Fragment key={idx}>{seg}</React.Fragment>
              ),
            )}
          </span>
        </div>
      </div>
    )
  }

  const existingRel = relationships.find(
    (r) =>
      (areSameFormId(r.actorA, npcA) && areSameFormId(r.actorB, npcB)) ||
      (areSameFormId(r.actorA, npcB) && areSameFormId(r.actorB, npcA)),
  )

  const currentStatus = existingRel ? existingRel.status : RelationshipStatus.Candidate

  const getName = (id: string) => {
    if (id === PLAYER_FORM_ID)
      return npcProfiles.get(PLAYER_FORM_ID)?.name || t('shared.playerFallback')
    return npcProfiles.get(id)?.name || t('shared.unknownNpc')
  }

  const selectedOption = statusOptions.find((o) => o.status === selectedTargetStatus)
  const canAssign = selectedTargetStatus !== null && (selectedOption?.enabled ?? false)
  const showIntrigueSecretHint =
    !revealSecretsInUI &&
    selectedTargetStatus === RelationshipStatus.Lover &&
    selectedOption?.enabled === true &&
    selectedOption?.loverType === 'cheating'

  const handleAssign = () => {
    if (canAssign && selectedTargetStatus !== null) {
      assignRelationship(npcA, npcB, selectedTargetStatus)
      if (feedbackTimerRef.current !== null) {
        clearTimeout(feedbackTimerRef.current)
      }
      setSuccessFeedback(true)
      feedbackTimerRef.current = setTimeout(() => {
        feedbackTimerRef.current = null
        setSuccessFeedback(false)
      }, 2000)
    }
  }

  const handleRemove = () => {
    removeRelationship(npcA, npcB)
    setSelectedTargetStatus(null)
  }

  return (
    <div
      className={`w-full min-w-0 obs-plate flex flex-col overflow-hidden p-[0.75rem] gap-[0.625rem] ${
        fullHeight ? 'flex-1 h-full min-h-0' : 'cq-match-pane'
      }`}
    >
      {/* Cinematic Bond Pair Crest */}
      <div className="obs-plate-hero px-[0.625rem] py-[0.625rem] text-center space-y-[0.375rem] shrink-0">
        <div className="flex items-center justify-center gap-[0.5rem]">
          <span className="text-xs font-bold text-foreground-primary truncate max-w-[42%]">
            {getName(npcA)}
          </span>
          <StatusIcon status={currentStatus} size="2rem" glow showTooltip={false} />
          <span className="text-xs font-bold text-foreground-primary truncate max-w-[42%]">
            {getName(npcB)}
          </span>
        </div>
        <div className="text-[0.6875rem] text-foreground-muted flex items-center justify-center gap-[0.375rem] flex-wrap">
          <span>{t('matchmaking.statusAssignment.currentLabel')}</span>
          <StatusBadge status={currentStatus} showLabel />
          {existingRel?.isOpen && (
            <span className="text-[0.5625rem] bg-status-success-soft text-status-success border border-status-success/40 px-[0.3125rem] py-[0.0625rem] rounded-sm font-semibold uppercase tracking-wider">
              {t('matchmaking.statusAssignment.openBadge')}
            </span>
          )}
        </div>
      </div>

      {/* Glowing Status Selection Medallion List */}
      <ScrollArea className={fullHeight ? 'flex-1 min-h-0' : 'cq-match-list'}>
        <div className="space-y-[0.375rem]">
          <div className="rpg-label text-[0.625rem] mb-[0.25rem]">
            {t('matchmaking.statusAssignment.selectNewStatus')}
          </div>

          {statusOptions.map((opt) => {
            const isSelected = selectedTargetStatus === opt.status
            const buttonEl = (
              <button
                type="button"
                disabled={!opt.enabled}
                onClick={() => setSelectedTargetStatus(opt.status)}
                className={`w-full flex items-center justify-between gap-[0.5rem] px-[0.5625rem] py-[0.4375rem] rounded-sm text-xs transition-colors ${
                  !opt.enabled
                    ? 'opacity-40 bg-panel-inset text-foreground-disabled cursor-not-allowed border border-transparent'
                    : isSelected
                      ? 'bg-accent-soft text-accent-bright border border-border-strong font-semibold shadow-glow cursor-pointer'
                      : 'bg-panel-inset/70 text-foreground-primary border border-border-divider hover:border-border-accent hover:bg-accent-faint cursor-pointer'
                }`}
              >
                <span className="flex items-center gap-[0.4375rem] min-w-0">
                  <StatusIcon
                    status={opt.status}
                    size="1.5rem"
                    glow={isSelected}
                    showTooltip={false}
                  />
                  <span className="truncate font-medium">{opt.label}</span>
                  {opt.loverType === 'allowed' && (
                    <span className="px-[0.3rem] py-[0.03125rem] rounded-sm text-[0.5625rem] font-bold uppercase tracking-wider bg-status-success-soft text-status-success border border-status-success/40 shrink-0">
                      {t('matchmaking.statusAssignment.allowedBadge')}
                    </span>
                  )}
                  {opt.loverType === 'cheating' && (
                    <span className="px-[0.3rem] py-[0.03125rem] rounded-sm text-[0.5625rem] font-bold uppercase tracking-wider bg-status-rose-soft text-status-rose border border-status-rose/40 shrink-0">
                      {t('matchmaking.statusAssignment.cheatingBadge')}
                    </span>
                  )}
                </span>
                {!opt.enabled && opt.tooltip && (
                  <AlertCircle className="w-[0.95em] h-[0.95em] text-status-warning shrink-0" />
                )}
              </button>
            )

            return opt.tooltip ? (
              <AppTooltip key={opt.status} content={opt.tooltip} side="right">
                <span className="block w-full">{buttonEl}</span>
              </AppTooltip>
            ) : (
              <React.Fragment key={opt.status}>{buttonEl}</React.Fragment>
            )
          })}
        </div>
      </ScrollArea>

      {/* Action Footer */}
      <div className="space-y-[0.375rem] border-t border-border-divider pt-[0.5rem] shrink-0">
        {showIntrigueSecretHint && (
          <div className="flex items-start gap-[0.375rem] rounded-sm border border-border-accent/60 bg-accent-faint px-[0.5rem] py-[0.375rem] text-[0.6875rem] leading-snug text-foreground-secondary">
            <EyeOff className="w-[0.95em] h-[0.95em] text-accent-bright shrink-0 mt-[0.1rem]" />
            <span>{t('matchmaking.statusAssignment.intrigueSecretHint')}</span>
          </div>
        )}

        <Button
          variant="default"
          size="sm"
          disabled={!canAssign}
          onClick={handleAssign}
          className="w-full flex items-center justify-center gap-[0.375rem]"
        >
          {successFeedback ? (
            <>
              <Check className="w-[1em] h-[1em] text-status-success" />
              <span>{t('matchmaking.statusAssignment.statusAssigned')}</span>
            </>
          ) : (
            <span>{t('matchmaking.statusAssignment.applyStatusChange')}</span>
          )}
        </Button>

        {existingRel && existingRel.status !== RelationshipStatus.Candidate && (
          <Button
            variant="danger"
            size="sm"
            onClick={handleRemove}
            className="w-full flex items-center justify-center gap-[0.375rem] text-xs"
          >
            <Trash2 className="w-[0.95em] h-[0.95em]" />
            <span>{t('matchmaking.statusAssignment.removeRecord')}</span>
          </Button>
        )}
      </div>
    </div>
  )
}
