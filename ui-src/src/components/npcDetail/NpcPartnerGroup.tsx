import React, { useState } from 'react'
import { useTranslation } from '../../i18n'
import { RelationshipPair, RelationshipStatus, AffairStatus, AffairStage } from '../../types'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { StatusBadge, StatusIcon } from '../shared/StatusBadge'
import { AffectionBar } from '../shared/AffectionBar'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { AppTooltip } from '../shared/AppTooltip'
import { useMarasStore } from '../../store/useMarasStore'
import { confirmRemoveRelationship } from '../../store/useModalStore'
import { CreateChildModal } from './CreateChildModal'
import { getPlayerProfileFallback } from '../../utils/playerUtils'
import { Heart, User, Crown, AlertTriangle, Flame, Trash2, Baby } from 'lucide-react'

interface NpcPartnerGroupProps {
  title: string
  icon?: React.ElementType
  badgeColor?: string
  relationships: RelationshipPair[]
  currentNpcId: string
  onSelectPartner: (partnerId: string) => void
}

export const NpcPartnerGroup: React.FC<NpcPartnerGroupProps> = ({
  title,
  icon: Icon = Heart,
  badgeColor = 'text-accent',
  relationships,
  currentNpcId,
  onSelectPartner,
}) => {
  const { t, tp } = useTranslation()
  void tp
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const affectionData = useMarasStore((s) => s.affectionData)
  const cheatingRecords = useMarasStore((s) => s.cheatingRecords)
  const removeRelationship = useMarasStore((s) => s.removeRelationship)
  const [makeChildPair, setMakeChildPair] = useState<{ parentA: string; parentB: string } | null>(null)
  const currentNpcProfile =
    currentNpcId === PLAYER_FORM_ID ? getPlayerProfileFallback(npcProfiles) : npcProfiles.get(currentNpcId)

  const currentNpcName =
    currentNpcId === PLAYER_FORM_ID
      ? npcProfiles.get(PLAYER_FORM_ID)?.name || t('utils.player.defaultName')
      : npcProfiles.get(currentNpcId)?.name || t('store.fallbackNpcName', { formId: currentNpcId })

  const validRelationships = relationships.filter((r) => {
    const partnerId = r.actorA === currentNpcId ? r.actorB : r.actorA
    return Boolean(partnerId && partnerId !== '' && partnerId !== '00000000' && partnerId !== currentNpcId)
  })

  if (validRelationships.length === 0) return null

  return (
    <div className="space-y-[0.375rem]">
      <div className="text-xs font-semibold text-foreground-secondary flex items-center gap-[0.375rem] border-b border-border-divider pb-[0.25rem]">
        <Icon className={`w-[1em] h-[1em] ${badgeColor}`} />
        <span>{title}</span>
        <span className="text-foreground-muted font-normal">({validRelationships.length})</span>
      </div>

      <div className="grid grid-cols-1 gap-[0.375rem]">
        {validRelationships.map((r, idx) => {
          const partnerId = r.actorA === currentNpcId ? r.actorB : r.actorA
          const isPlayer = partnerId === PLAYER_FORM_ID
          const partnerProfile = isPlayer ? getPlayerProfileFallback(npcProfiles) : npcProfiles.get(partnerId)
          const partnerName = isPlayer
            ? npcProfiles.get(PLAYER_FORM_ID)?.name || t('utils.player.defaultName')
            : partnerProfile?.name || t('store.fallbackNpcName', { formId: partnerId })
          const partnerRace = isPlayer
            ? npcProfiles.get(PLAYER_FORM_ID)?.race || t('store.fallbackRace')
            : partnerProfile?.race || t('store.fallbackRace')
          const partnerPlugin = isPlayer ? (npcProfiles.get(PLAYER_FORM_ID)?.pluginName || 'Skyrim.esm') : partnerProfile?.pluginName
          const isPlayerInvolved = currentNpcId === PLAYER_FORM_ID || partnerId === PLAYER_FORM_ID
          const targetNpcId = currentNpcId === PLAYER_FORM_ID ? partnerId : currentNpcId
          const aff = affectionData.get(targetNpcId)?.permanent ?? 0
          const hasAffection = isPlayerInvolved && (
            r.status === RelationshipStatus.Married ||
            r.status === RelationshipStatus.Engaged ||
            r.status === RelationshipStatus.Dating ||
            r.status === RelationshipStatus.Lover
          )

          const partnerCheatedOnMeRecords = cheatingRecords.filter((cr) => cr.cheaterId === partnerId && cr.victimId === currentNpcId)
          const affairRecords = cheatingRecords.filter(
            (cr) =>
              cr.cheaterId === currentNpcId &&
              cr.affairPartnerId === partnerId &&
              (cr.affairStatus === undefined || cr.affairStatus === AffairStatus.Ongoing)
          )
          const affairIncidents = affairRecords.reduce((sum, cr) => sum + (cr.count || 1), 0)
          const isTalkingAffair = affairRecords.some((cr) => cr.victimId === PLAYER_FORM_ID && cr.affairStage === AffairStage.Talking)
          const isUnofficialAffair = affairRecords.length > 0 && (r.status === RelationshipStatus.Candidate || r.status === RelationshipStatus.Unknown)
          const isActiveRomantic =
            r.status === RelationshipStatus.Married ||
            r.status === RelationshipStatus.Engaged ||
            r.status === RelationshipStatus.Dating ||
            r.status === RelationshipStatus.Lover
          const canMakeChild =
            isActiveRomantic &&
            !isTalkingAffair &&
            !currentNpcProfile?.isChild &&
            !partnerProfile?.isChild &&
            ((currentNpcProfile?.gender === 'female' && partnerProfile?.gender === 'male') ||
              (currentNpcProfile?.gender === 'male' && partnerProfile?.gender === 'female'))

          return (
            <div
              key={idx}
              onClick={() => onSelectPartner(partnerId)}
              className="obs-plate obs-plate-interactive px-[0.625rem] py-[0.5rem] flex items-center justify-between gap-[0.625rem]"
            >
              <div className="flex items-center gap-[0.5625rem] min-w-0 flex-1">
                {r.status !== RelationshipStatus.Unknown && r.status !== RelationshipStatus.Candidate ? (
                  <StatusIcon status={r.status} size="1.875rem" showTooltip={false} />
                ) : (
                  <span className="medallion w-[1.875rem] h-[1.875rem]">
                    {isPlayer ? (
                      <Crown className="w-[0.9rem] h-[0.9rem] text-accent" />
                    ) : (
                      <User className="w-[0.9rem] h-[0.9rem] text-foreground-muted" />
                    )}
                  </span>
                )}
                <div className="min-w-0 flex-1">
                  <div className="text-xs font-bold text-foreground-primary flex items-center gap-[0.375rem] min-w-0">
                    {isPlayer && <Crown className="w-[0.85em] h-[0.85em] text-accent shrink-0" />}
                    <span className="truncate">{partnerName}</span>
                    <TechnicalBadge formId={partnerId} pluginName={partnerPlugin} />
                  </div>
                  <div className="text-[0.6875rem] text-foreground-muted truncate">
                    {partnerRace}
                  </div>
                </div>
              </div>

              {/* Show affection bar if in romantic relationship with player (container-query hidden on narrow) */}
              {hasAffection && (
                <div className="w-[5.75rem] shrink-0 cq-hide-narrow">
                  <AffectionBar value={aff} size="sm" />
                </div>
              )}

              <div className="flex-shrink-0 flex items-center gap-[0.375rem]">
                {partnerCheatedOnMeRecords.length > 0 && (
                  <span className="text-[0.625rem] px-[0.375rem] py-[0.125rem] rounded bg-rose-500/20 text-rose-400 border border-rose-500/30 font-semibold flex items-center gap-[0.25rem]">
                    <AlertTriangle className="w-[0.875em] h-[0.875em]" />
                    <span>
                      {t('npcDetail.partnerGroup.cheatedCount', {
                        count: partnerCheatedOnMeRecords.length,
                      })}
                    </span>
                  </span>
                )}
                {affairRecords.length > 0 && !isUnofficialAffair && (
                  <span className="text-[0.625rem] px-[0.375rem] py-[0.125rem] rounded bg-purple-500/20 text-purple-300 border border-purple-500/30 font-semibold flex items-center gap-[0.25rem]">
                    <Flame className="w-[0.875em] h-[0.875em]" />
                    <span>
                      {isTalkingAffair
                        ? t('npcDetail.partnerGroup.affairTalking')
                        : t('npcDetail.partnerGroup.affairCount', { count: affairIncidents })}
                    </span>
                  </span>
                )}
                {isUnofficialAffair && (
                  <span className="text-[0.625rem] px-[0.375rem] py-[0.125rem] rounded bg-rose-500/20 text-rose-300 border border-rose-500/30 font-semibold flex items-center gap-[0.25rem]">
                    <Flame className="w-[0.875em] h-[0.875em]" />
                    <span>
                      {affairIncidents > 1
                        ? t('npcDetail.partnerGroup.affairPartnerCount', { count: affairIncidents })
                        : t('npcDetail.partnerGroup.affairPartner')}
                    </span>
                  </span>
                )}
                {r.isOpen && (
                  <span className="text-[0.625rem] px-[0.375rem] py-[0.125rem] rounded bg-emerald-500/20 text-emerald-400 border border-emerald-500/30 font-semibold">
                    {t('npcDetail.partnerGroup.openBadge')}
                  </span>
                )}
                {!isUnofficialAffair && <StatusBadge status={r.status} />}
                {canMakeChild && (
                  <AppTooltip content={t('npcDetail.partnerGroup.makeChildTooltip')}>
                    <button
                      type="button"
                      onClick={(e) => {
                        e.stopPropagation()
                        setMakeChildPair({ parentA: currentNpcId, parentB: partnerId })
                      }}
                      className="px-[0.5rem] py-[0.1875rem] rounded-sm border border-border-accent/60 bg-accent-soft text-accent-bright hover:bg-accent/25 text-[0.6875rem] font-semibold inline-flex items-center gap-[0.25rem] transition-colors cursor-pointer whitespace-nowrap"
                    >
                      <Baby className="w-[0.95em] h-[0.95em]" />
                      <span>{t('matchmaking.adoption.makeChildBtn')}</span>
                    </button>
                  </AppTooltip>
                )}
                <AppTooltip content={t('npcDetail.partnerGroup.removeRelationshipTooltip')}>
                  <button
                    onClick={(e) => {
                      e.stopPropagation()
                      confirmRemoveRelationship(currentNpcName, partnerName, () =>
                        removeRelationship(currentNpcId, partnerId),
                      )
                    }}
                    className="p-[0.25rem] rounded text-foreground-muted hover:text-status-danger hover:bg-rose-950/40 transition-colors cursor-pointer"
                  >
                    <Trash2 className="w-[0.95em] h-[0.95em]" />
                  </button>
                </AppTooltip>
              </div>
            </div>
          )
        })}
      </div>
      <CreateChildModal
        isOpen={Boolean(makeChildPair)}
        onClose={() => setMakeChildPair(null)}
        initialParentA={makeChildPair?.parentA ?? null}
        initialParentB={makeChildPair?.parentB ?? null}
      />
    </div>
  )
}

