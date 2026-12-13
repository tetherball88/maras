import React, { useMemo, useState } from 'react'
import { useTranslation } from '../../i18n'
import { useMarasStore } from '../../store/useMarasStore'
import { confirmRemoveRelationship, confirmRemoveChild } from '../../store/useModalStore'
import {
  RelationshipPair,
  RelationshipStatus,
  AffairType,
  AffairStatus,
  AffairStage,
} from '../../types'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { StatusBadge, StatusIcon, getStatusLabel } from '../shared/StatusBadge'
import { SliderInput } from '../shared/SliderInput'
import { SelectInput } from '../shared/SelectInput'
import { SectionCard } from '../shared/SectionCard'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { useWindowLayout } from '../layout/WindowLayoutContext'
import { ScrollArea } from '@/components/ui/scroll-area'
import { categorizePartners } from '../../utils/partnerCategories'
import {
  X,
  ArrowLeft,
  Heart,
  Shield,
  Users,
  ExternalLink,
  Crown,
  Baby,
  PlusCircle,
  Trash2,
  Flame,
  Lock,
  Unlock,
} from 'lucide-react'
import { AppTooltip } from '../shared/AppTooltip'
import { formatGameDay } from '../../utils/dateUtils'
import { getChildRelationshipStatus } from '../../utils/childUtils'
import { useAvailableStatuses, areSameFormId } from '../../utils/statusAvailability'
import { getPlayerProfileFallback } from '../../utils/playerUtils'
import { CreateChildModal } from './CreateChildModal'

interface NpcDetailPartnerPanelProps {
  docked?: boolean
}

export const NpcDetailPartnerPanel: React.FC<NpcDetailPartnerPanelProps> = ({
  docked = false,
}) => {
  const { t, tp } = useTranslation()
  const { isCompact } = useWindowLayout()
  const currentNpcId = useMarasStore((s) => s.npcDetailId)
  const partnerId = useMarasStore((s) => s.npcDetailPartnerId)
  const setPartnerId = useMarasStore((s) => s.setNpcDetailPartnerId)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)

  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const relationships = useMarasStore((s) => s.relationships)
  const affectionData = useMarasStore((s) => s.affectionData)
  const currentGameDay = useMarasStore((s) => s.currentGameDay)
  const cheatingRecords = useMarasStore((s) => s.cheatingRecords)
  const children = useMarasStore((s) => s.children)
  const settings = useMarasStore((s) => s.settings)

  const updateAffection = useMarasStore((s) => s.updateAffection)
  const assignRelationshipStatus = useMarasStore((s) => s.assignRelationshipStatus)
  const removeRelationship = useMarasStore((s) => s.removeRelationship)
  const removeChild = useMarasStore((s) => s.removeChild)
  const [makeChildOpen, setMakeChildOpen] = useState(false)

  const isOpen = Boolean(partnerId)
  const isPlayerPartner = partnerId === PLAYER_FORM_ID
  const availableStatusOptions = useAvailableStatuses(currentNpcId, partnerId)

  const currentNpcProfile = currentNpcId
    ? currentNpcId === PLAYER_FORM_ID
      ? getPlayerProfileFallback(npcProfiles)
      : npcProfiles.get(currentNpcId)
    : null

  const currentNpcName = currentNpcId
    ? currentNpcId === PLAYER_FORM_ID
      ? getPlayerProfileFallback(npcProfiles).name
      : npcProfiles.get(currentNpcId)?.name || t('store.fallbackNpcName', { formId: currentNpcId })
    : t('npcDetail.partnerPanel.fallbackNpc')

  const partnerProfile = partnerId
    ? isPlayerPartner
      ? getPlayerProfileFallback(npcProfiles)
      : npcProfiles.get(partnerId)
    : null

  // Relationship between current NPC and this partner
  const foundRel = partnerId && currentNpcId
    ? relationships.find(
      (r) =>
        (areSameFormId(r.actorA, currentNpcId) && areSameFormId(r.actorB, partnerId)) ||
        (areSameFormId(r.actorA, partnerId) && areSameFormId(r.actorB, currentNpcId)),
    )
    : undefined

  const currentRel: RelationshipPair | undefined = partnerId && currentNpcId
    ? foundRel || {
      actorA: currentNpcId,
      actorB: partnerId,
      status: RelationshipStatus.Candidate,
      isOpen: false,
      statusHistory: [],
    }
    : undefined

  const sharedChildren = useMemo(() => {
    if (!currentNpcId || !partnerId) return []
    return Array.from(children.values()).filter((c) => {
      const isGuardianPair =
        (areSameFormId(c.guardianAId, currentNpcId) && areSameFormId(c.guardianBId, partnerId)) ||
        (areSameFormId(c.guardianAId, partnerId) && areSameFormId(c.guardianBId, currentNpcId))
      const isBioPair =
        (areSameFormId(c.bioMotherId, currentNpcId) && areSameFormId(c.bioFatherId, partnerId)) ||
        (areSameFormId(c.bioMotherId, partnerId) && areSameFormId(c.bioFatherId, currentNpcId))
      const isSecretPartner = Boolean(c.isSecretForPartner ?? c.isSecret)
      const isPresumedPair =
        isSecretPartner &&
        Boolean(c.presumedFatherId) &&
        ((areSameFormId(c.bioMotherId, currentNpcId) && areSameFormId(c.presumedFatherId, partnerId)) ||
          (areSameFormId(c.bioMotherId, partnerId) && areSameFormId(c.presumedFatherId, currentNpcId)))
      return isGuardianPair || isBioPair || isPresumedPair
    })
  }, [children, currentNpcId, partnerId])

  const targetNpcId = isPlayerPartner ? (currentNpcId !== PLAYER_FORM_ID ? currentNpcId : null) : partnerId
  const isTargetPlayer = !targetNpcId || targetNpcId === PLAYER_FORM_ID

  const affectionObj = targetNpcId ? affectionData.get(targetNpcId) : undefined
  const currentAffection = affectionObj?.permanent ?? 0
  const isMarriedToPlayer = !isTargetPlayer && currentRel?.status === RelationshipStatus.Married
  const isEngagedToPlayer = !isTargetPlayer && currentRel?.status === RelationshipStatus.Engaged
  const isLoverToPlayer = !isTargetPlayer && currentRel?.status === RelationshipStatus.Lover
  const isDatingToPlayer = !isTargetPlayer && currentRel?.status === RelationshipStatus.Dating
  const hasAffectionWithPlayer = !isTargetPlayer && (currentNpcId === PLAYER_FORM_ID || partnerId === PLAYER_FORM_ID) && (
    isMarriedToPlayer || isEngagedToPlayer || isLoverToPlayer || isDatingToPlayer
  )

  // Partner's own categorized partners
  const partnerCategorized = partnerId && partnerProfile
    ? categorizePartners(partnerId, relationships, cheatingRecords, settings.enablePolygamy)
    : null

  const relevantCheatingRecords = useMemo(() => {
    if (!currentNpcId || !partnerId) return []
    const seen = new Set<string>()
    return cheatingRecords.filter((cr) => {
      // 1. Infidelity directly against each other (one is cheater, other is victim)
      const isDirectCheatingOnPartner =
        (areSameFormId(cr.cheaterId, currentNpcId) && areSameFormId(cr.victimId, partnerId)) ||
        (areSameFormId(cr.cheaterId, partnerId) && areSameFormId(cr.victimId, currentNpcId))

      // 2. Unofficial active affair (neither is official partner to each other, but having an ongoing affair)
      const isOfficial =
        currentRel &&
        (currentRel.status === RelationshipStatus.Married ||
          currentRel.status === RelationshipStatus.Engaged ||
          currentRel.status === RelationshipStatus.Dating ||
          currentRel.status === RelationshipStatus.Lover ||
          currentRel.status === RelationshipStatus.Divorced ||
          currentRel.status === RelationshipStatus.Jilted ||
          currentRel.status === RelationshipStatus.ExDating ||
          currentRel.status === RelationshipStatus.ExLover)

      const isOngoingAffairPartner =
        !isOfficial &&
        ((areSameFormId(cr.cheaterId, currentNpcId) && areSameFormId(cr.affairPartnerId, partnerId)) ||
          (areSameFormId(cr.cheaterId, partnerId) && areSameFormId(cr.affairPartnerId, currentNpcId))) &&
        (cr.affairStatus === undefined || cr.affairStatus === AffairStatus.Ongoing)

      if (!isDirectCheatingOnPartner && !isOngoingAffairPartner) {
        return false
      }

      const key = `${cr.cheaterId}:${cr.victimId}:${cr.affairPartnerId}:${cr.lastTimestamp}`
      if (seen.has(key)) return false
      seen.add(key)
      return true
    })
  }, [currentRel, cheatingRecords, currentNpcId, partnerId])

  const isUnofficialAffair = Boolean(
    relevantCheatingRecords.length > 0 &&
    (!currentRel || currentRel.status === RelationshipStatus.Unknown || currentRel.status === RelationshipStatus.Candidate)
  )

  if (!isOpen || !partnerProfile) {
    return null
  }

  const panelInner = (
    <>
      {/* Top Action Bar */}
      <div className="px-[0.875rem] py-[0.5rem] bg-panel-inset/80 border-b border-border-divider flex items-center justify-between gap-[0.5rem] shrink-0">
        {isCompact ? (
          <button
            type="button"
            onClick={() => setPartnerId(null)}
            className="inline-flex items-center gap-[0.3rem] text-xs font-semibold text-foreground-secondary hover:text-accent-bright cursor-pointer transition-colors min-w-0"
          >
            <ArrowLeft className="w-[0.95em] h-[0.95em] shrink-0" />
            <span className="truncate">{currentNpcName}</span>
          </button>
        ) : (
          <span className="rpg-label text-accent">
            {t('npcDetail.partnerPanel.relationshipStatusTitle')}
          </span>
        )}

        <div className="flex items-center gap-[0.375rem] shrink-0">
          <button
            type="button"
            onClick={() => {
              setPartnerId(null)
              openNpcDetail(partnerProfile.formId)
            }}
            className="text-xs text-accent-bright hover:text-accent inline-flex items-center gap-[0.25rem] font-semibold cursor-pointer transition-colors px-[0.4375rem] py-[0.1875rem] rounded-sm bg-accent-soft border border-border-subtle hover:border-border-accent"
          >
            <span>{t('npcDetail.partnerPanel.openFullPage')}</span>
            <ExternalLink className="w-[0.85em] h-[0.85em]" />
          </button>
          <AppTooltip content={t('npcDetail.partnerPanel.closeTooltip')}>
            <button
              type="button"
              onClick={() => setPartnerId(null)}
              className="text-foreground-muted hover:text-accent-bright p-[0.25rem] rounded-sm hover:bg-accent-faint cursor-pointer transition-colors"
              aria-label={t('npcDetail.partnerPanel.closeTooltip')}
            >
              <X className="w-[1em] h-[1em]" />
            </button>
          </AppTooltip>
        </div>
      </div>

      {/* Cinematic Pair Medallion Header */}
      <header className="px-[0.875rem] py-[0.75rem] border-b border-border-divider bg-panel-raised/70 shrink-0">
        <div className="flex items-center gap-[0.75rem] min-w-0">
          {currentRel &&
          currentRel.status !== RelationshipStatus.Unknown &&
          currentRel.status !== RelationshipStatus.Candidate ? (
            <StatusIcon status={currentRel.status} size="2.75rem" glow />
          ) : (
            <span className="medallion w-[2.75rem] h-[2.75rem]">
              <Heart className="w-[1.125rem] h-[1.125rem] text-accent" />
            </span>
          )}

          <div className="min-w-0 flex-1">
            <div className="flex items-center gap-[0.375rem] flex-wrap">
              {isPlayerPartner && <Crown className="w-[0.95em] h-[0.95em] text-accent shrink-0" />}
              <h3 className="rpg-title text-sm text-accent-bright truncate">
                {partnerProfile.name}
              </h3>
              <TechnicalBadge
                formId={partnerProfile.formId}
                pluginName={'pluginName' in partnerProfile ? (partnerProfile as any).pluginName : undefined}
              />
            </div>

            <div className="text-xs text-foreground-secondary flex items-center gap-[0.375rem] mt-[0.2rem] flex-wrap">
              <span>{partnerProfile.race}</span>
              {currentRel &&
                currentRel.status !== RelationshipStatus.Unknown &&
                currentRel.status !== RelationshipStatus.Candidate && (
                  <>
                    <span className="text-foreground-muted">·</span>
                    <StatusBadge status={currentRel.status} showLabel />
                  </>
                )}
              {isUnofficialAffair && (
                <span className="text-[0.625rem] px-[0.375rem] py-[0.0625rem] rounded-sm bg-status-rose-soft text-status-rose border border-status-rose/40 font-semibold inline-flex items-center gap-[0.2rem]">
                  <Flame className="w-[0.85em] h-[0.85em]" />
                  <span>{t('npcDetail.partnerPanel.affairPartner')}</span>
                </span>
              )}
            </div>
          </div>
        </div>
      </header>

      {/* Scrollable Inspector Body */}
      <ScrollArea className="flex-1 min-h-0 px-[0.875rem] py-[0.75rem]">
        <div className="space-y-[0.875rem] pb-[0.75rem]">
          {/* Relationship Status Selector */}
          {currentRel && currentNpcId && partnerId && (
            <SectionCard title={t('npcDetail.partnerPanel.relationshipStatusTitle')} icon={Heart}>
              <div className="pt-[0.25rem] space-y-[0.5rem]">
                <SelectInput
                  value={currentRel.status}
                  options={availableStatusOptions}
                  onChange={(val) =>
                    assignRelationshipStatus(currentNpcId, partnerId, parseInt(val) as RelationshipStatus)
                  }
                  className="w-full text-xs"
                />
                {(Boolean(
                  foundRel &&
                    foundRel.status !== RelationshipStatus.Candidate &&
                    foundRel.status !== RelationshipStatus.Unknown,
                ) ||
                  isUnofficialAffair) && (
                  <AppTooltip content={t('npcDetail.partnerPanel.removeRelationshipTooltip')}>
                    <button
                      type="button"
                      onClick={() =>
                        confirmRemoveRelationship(
                          currentNpcName,
                          partnerProfile.name,
                          () => removeRelationship(currentNpcId, partnerId),
                        )
                      }
                      className="w-full flex items-center justify-center gap-[0.375rem] px-[0.625rem] py-[0.375rem] rounded-sm text-xs font-semibold bg-status-danger-soft text-status-danger hover:bg-status-danger hover:text-foreground-primary border border-status-danger/45 transition-colors cursor-pointer"
                    >
                      <Trash2 className="w-[0.95em] h-[0.95em]" />
                      <span>{t('npcDetail.partnerPanel.removeRelationshipBtn')}</span>
                    </button>
                  </AppTooltip>
                )}
              </div>
            </SectionCard>
          )}

          {/* Affection Rating Block */}
          {hasAffectionWithPlayer && (
            <SectionCard
              title={t('npcDetail.affection.title')}
              icon={Heart}
              subtitle={`${currentAffection}%`}
            >
              <div className="space-y-[0.5rem] pt-[0.25rem]">
                <SliderInput
                  value={currentAffection}
                  min={0}
                  max={100}
                  unit="%"
                  onChange={(val) => targetNpcId && updateAffection(targetNpcId, val)}
                  className="w-full"
                />
                <div className="flex items-center justify-between gap-[0.5rem] flex-wrap text-[0.6875rem] text-foreground-muted">
                  <span>
                    {t('npcDetail.affection.decayMult', {
                      mult: affectionObj?.decayMultiplier ?? 1.0,
                    })}
                  </span>
                  <span>
                    {t('npcDetail.partnerPanel.lastSeen', {
                      time:
                        affectionObj?.daysSinceLastInteraction != null
                          ? Math.round(affectionObj.daysSinceLastInteraction) === 0
                            ? t('utils.date.today')
                            : tp(
                                'utils.date.daysAgo',
                                Math.round(affectionObj.daysSinceLastInteraction),
                              )
                          : t('utils.date.unknown'),
                    })}
                  </span>
                </div>
              </div>
            </SectionCard>
          )}

          {/* Pair Open Relationship Segmented Toggle & Cheating Records */}
          {currentRel && (
            <SectionCard title={t('npcDetail.partnerPanel.relationshipPolicyTitle')} icon={Shield}>
              <div className="text-xs pt-[0.25rem] space-y-[0.625rem]">
                <div className="space-y-[0.375rem]">
                  <span className="text-[0.6875rem] text-foreground-muted font-medium block">
                    {t('npcDetail.partnerPanel.pairOpenStatus')}
                  </span>
                  <div className="grid grid-cols-2 gap-[0.375rem]">
                    <button
                      type="button"
                      onClick={() =>
                        currentRel.isOpen &&
                        useMarasStore.getState().setPairIsOpen(currentRel.actorA, currentRel.actorB, false)
                      }
                      className={`px-[0.5rem] py-[0.375rem] rounded-sm text-[0.6875rem] font-semibold border transition-colors inline-flex items-center justify-center gap-[0.25rem] cursor-pointer ${
                        !currentRel.isOpen
                          ? 'bg-accent-soft text-accent-bright border-border-strong'
                          : 'bg-panel-inset text-foreground-muted border-border-divider hover:text-foreground-primary'
                      }`}
                    >
                      <Lock className="w-[0.85em] h-[0.85em] shrink-0" />
                      <span className="truncate">{t('npcDetail.partnerPanel.closedMonogamous')}</span>
                    </button>
                    <button
                      type="button"
                      onClick={() =>
                        !currentRel.isOpen &&
                        useMarasStore.getState().setPairIsOpen(currentRel.actorA, currentRel.actorB, true)
                      }
                      className={`px-[0.5rem] py-[0.375rem] rounded-sm text-[0.6875rem] font-semibold border transition-colors inline-flex items-center justify-center gap-[0.25rem] cursor-pointer ${
                        currentRel.isOpen
                          ? 'bg-status-success-soft text-status-success border-status-success/45'
                          : 'bg-panel-inset text-foreground-muted border-border-divider hover:text-foreground-primary'
                      }`}
                    >
                      <Unlock className="w-[0.85em] h-[0.85em] shrink-0" />
                      <span className="truncate">{t('npcDetail.partnerPanel.openRelationship')}</span>
                    </button>
                  </div>
                </div>
                {(() => {
                  const records = relevantCheatingRecords
                  if (records.length === 0) return null
                  return (
                    <div className="pt-[0.5rem] border-t border-border-divider space-y-[0.375rem]">
                      <span className="text-status-danger font-semibold block text-[0.6875rem]">
                        {t('npcDetail.partnerPanel.cheatingRecordsHeader')}
                      </span>
                      {records.map((cr, idx) => {
                        const cheaterName =
                          cr.cheaterId === PLAYER_FORM_ID
                            ? npcProfiles.get(PLAYER_FORM_ID)?.name || t('utils.player.defaultName')
                            : npcProfiles.get(cr.cheaterId)?.name ||
                              t('store.fallbackNpcName', { formId: cr.cheaterId })
                        const affairPartner = npcProfiles.get(cr.affairPartnerId)
                        const affairPartnerName =
                          cr.affairPartnerId === PLAYER_FORM_ID
                            ? npcProfiles.get(PLAYER_FORM_ID)?.name || t('utils.player.defaultName')
                            : affairPartner?.name ||
                              t('store.fallbackNpcName', { formId: cr.affairPartnerId })
                        const victimProfile = npcProfiles.get(cr.victimId)
                        const victimName =
                          cr.victimId === PLAYER_FORM_ID
                            ? npcProfiles.get(PLAYER_FORM_ID)?.name || t('utils.player.defaultName')
                            : victimProfile?.name ||
                              t('store.fallbackNpcName', { formId: cr.victimId })
                        const typeLabel =
                          cr.affairType === AffairType.Lover
                            ? t('npcDetail.partnerPanel.affairTypeLover')
                            : cr.affairType === AffairType.Dating
                              ? t('npcDetail.partnerPanel.affairTypeDating')
                              : t('npcDetail.partnerPanel.affairTypeCasual')
                        const statusLabel =
                          cr.affairStatus === AffairStatus.Ongoing
                            ? t('npcDetail.partnerPanel.affairStatusOngoing')
                            : cr.affairStatus === AffairStatus.EndedBreakup
                              ? t('npcDetail.partnerPanel.affairStatusEndedBreakup')
                              : cr.affairStatus === AffairStatus.EndedVictimSplit
                                ? t('npcDetail.partnerPanel.affairStatusEndedVictimSplit')
                                : cr.affairStatus === AffairStatus.Allowed
                                  ? t('npcDetail.partnerPanel.affairStatusAllowed')
                                  : cr.affairStatus === AffairStatus.EndedConfronted
                                    ? t('npcDetail.partnerPanel.affairStatusEndedConfronted')
                                    : t('npcDetail.partnerPanel.affairStatusOngoing')
                        const isOngoing = cr.affairStatus === undefined || cr.affairStatus === AffairStatus.Ongoing
                        const isTalkingStage = cr.victimId === PLAYER_FORM_ID && cr.affairStage === AffairStage.Talking
                        const stageLabel = isTalkingStage
                          ? t('npcDetail.partnerPanel.stageTalking')
                          : t('npcDetail.partnerPanel.stagePhysical')

                        return (
                          <div key={idx} className="bg-status-danger-soft text-status-danger text-[0.6875rem] p-[0.5rem] rounded-sm border border-status-danger/35 flex justify-between items-start gap-[0.5rem]">
                            <div className="space-y-[0.2rem] min-w-0 flex-1">
                              <div>
                                {tp(
                                  'npcDetail.partnerPanel.affairIncidentSummary',
                                  cr.count,
                                  {
                                    cheater: cheaterName,
                                    partner: affairPartnerName,
                                    day: cr.lastTimestamp,
                                  },
                                )}
                              </div>
                              {cr.victimId && cr.victimId !== currentNpcId && cr.victimId !== partnerId && (
                                <div className="text-[0.625rem] text-foreground-muted">
                                  {t('npcDetail.partnerPanel.cheatingOn', { victim: victimName })}
                                </div>
                              )}
                              <div className="flex items-center gap-[0.25rem] flex-wrap">
                                <span className="px-[0.3rem] py-[0.0625rem] rounded-sm bg-panel-inset text-foreground-secondary border border-border-divider text-[0.5625rem] font-semibold">
                                  {typeLabel}
                                </span>
                                <span className={`px-[0.3rem] py-[0.0625rem] rounded-sm text-[0.5625rem] font-semibold border ${isTalkingStage
                                  ? 'bg-accent-soft text-accent-bright border-border-subtle'
                                  : 'bg-status-rose-soft text-status-rose border-status-rose/35'
                                  }`}>
                                  {stageLabel}
                                </span>
                                <span className={`px-[0.3rem] py-[0.0625rem] rounded-sm text-[0.5625rem] font-semibold border ${isOngoing
                                  ? 'bg-status-danger-soft text-status-danger border-status-danger/35'
                                  : 'bg-panel-inset text-foreground-muted border-border-divider'
                                  }`}>
                                  {statusLabel}
                                </span>
                              </div>
                            </div>
                            <span className={`px-[0.375rem] py-[0.125rem] rounded-sm text-[0.625rem] font-bold shrink-0 border ${cr.isSecret
                              ? 'bg-status-warning-soft text-status-warning border-status-warning/40'
                              : 'bg-status-rose-soft text-status-rose border-status-rose/40'
                              }`}>
                              {cr.isSecret
                                ? t('npcDetail.partnerPanel.visibilitySecret')
                                : t('npcDetail.partnerPanel.visibilityPublic')}
                            </span>
                          </div>
                        )
                      })}
                    </div>
                  )
                })()}
              </div>
            </SectionCard>
          )}

          {/* Children & Offspring Section */}
          {currentRel && (() => {
            const isActiveRomantic =
              currentRel.status === RelationshipStatus.Married ||
              currentRel.status === RelationshipStatus.Engaged ||
              currentRel.status === RelationshipStatus.Dating ||
              currentRel.status === RelationshipStatus.Lover
            const isTalkingOnlyAffair = cheatingRecords.some(
              (cr) =>
                ((areSameFormId(cr.cheaterId, currentNpcId) && areSameFormId(cr.affairPartnerId, partnerId)) ||
                  (areSameFormId(cr.cheaterId, partnerId) && areSameFormId(cr.affairPartnerId, currentNpcId))) &&
                (cr.affairStatus === undefined || cr.affairStatus === AffairStatus.Ongoing) &&
                cr.affairStage === AffairStage.Talking,
            )
            const canMakeChildForPair =
              Boolean(currentNpcId && partnerId) &&
              isActiveRomantic &&
              !isTalkingOnlyAffair &&
              !currentNpcProfile?.isChild &&
              !partnerProfile?.isChild &&
              ((currentNpcProfile?.gender === 'female' && partnerProfile?.gender === 'male') ||
                (currentNpcProfile?.gender === 'male' && partnerProfile?.gender === 'female'))

            return (
            <SectionCard
              title={t('npcDetail.partnerPanel.childrenSectionTitle', {
                count: sharedChildren.length,
              })}
              icon={Baby}
              actionSlot={
                canMakeChildForPair ? (
                  <AppTooltip content={t('npcDetail.partnerGroup.makeChildTooltip')}>
                    <button
                      type="button"
                      onClick={() => setMakeChildOpen(true)}
                      className="px-[0.5625rem] py-[0.25rem] rounded-sm border border-border-accent/60 bg-accent-soft text-accent-bright hover:bg-accent/25 text-[0.6875rem] font-semibold inline-flex items-center gap-[0.3125rem] shrink-0 cursor-pointer transition-colors"
                    >
                      <PlusCircle className="w-[0.95em] h-[0.95em]" />
                      <span>{t('matchmaking.adoption.makeChildBtn')}</span>
                    </button>
                  </AppTooltip>
                ) : undefined
              }
            >
              <div className="text-xs pt-[0.25rem] space-y-[0.375rem]">
                {sharedChildren.length > 0 ? (
                  sharedChildren.map((child, idx) => {
                    const childProfile = npcProfiles.get(child.childId)
                    const isPlaceholderName = !childProfile?.name || childProfile.name.startsWith('NPC_')
                    const childName = (isPlaceholderName && child.name && !child.name.startsWith('NPC_'))
                      ? child.name
                      : (childProfile?.name ||
                        child.name ||
                        t('store.fallbackChildName', { childId: child.childId }))
                    const { statusLabel, badgeLabel, badgeStyle } = getChildRelationshipStatus(
                      child,
                      currentNpcId,
                      partnerId,
                    )

                    return (
                      <div
                        key={idx}
                        onClick={() => openNpcDetail(child.childId)}
                        className="p-[0.5rem] bg-panel-inset hover:bg-accent-faint border border-border-divider hover:border-border-accent rounded-sm flex items-center justify-between gap-[0.5rem] transition-colors cursor-pointer"
                      >
                        <div className="flex items-center gap-[0.5rem] min-w-0 flex-1">
                          <span className="medallion w-[1.75rem] h-[1.75rem] border-status-rose/35">
                            <Baby className="w-[0.875rem] h-[0.875rem] text-status-rose" />
                          </span>
                          <div className="min-w-0 flex-1">
                            <div className="font-semibold text-foreground-primary text-xs flex items-center gap-[0.3125rem] min-w-0">
                              <span className="truncate">{childName}</span>
                              <TechnicalBadge formId={child.childId} />
                            </div>
                            <span className="text-[0.6875rem] text-foreground-muted truncate block">
                              {statusLabel}
                              {child.timestamp != null && ` · ${formatGameDay(child.timestamp, currentGameDay)}`}
                            </span>
                          </div>
                        </div>

                        <div className="flex items-center gap-[0.3125rem] shrink-0">
                          <span
                            className={`px-[0.375rem] py-[0.125rem] rounded-sm text-[0.625rem] font-semibold ${badgeStyle}`}
                          >
                            {badgeLabel}
                          </span>
                          <AppTooltip content={t('npcDetail.shell.removeChild')}>
                            <button
                              type="button"
                              onClick={(e) => {
                                e.stopPropagation()
                                confirmRemoveChild(child.childId, childName, () =>
                                  removeChild(child.childId),
                                )
                              }}
                              className="p-[0.25rem] text-foreground-muted hover:text-status-danger hover:bg-status-danger-soft rounded-sm transition-colors cursor-pointer"
                            >
                              <Trash2 className="w-[0.875em] h-[0.875em]" />
                            </button>
                          </AppTooltip>
                        </div>
                      </div>
                    )
                  })
                ) : (
                  <p className="text-[0.6875rem] text-foreground-muted italic">
                    {t('npcDetail.partnerPanel.noChildrenRecorded')}
                  </p>
                )}
              </div>
            </SectionCard>
            )
          })()}

          {/* Partner's Other Relationships Summary */}
          {partnerCategorized && (
            <SectionCard title={t('npcDetail.partnerPanel.otherRelationshipsTitle')} icon={Users}>
              <div className="space-y-[0.375rem] text-xs pt-[0.25rem]">
                {[
                  ...partnerCategorized.primary,
                  ...partnerCategorized.openRelationship,
                  ...partnerCategorized.cheating,
                ]
                  .filter((r) => r.actorA !== currentNpcId && r.actorB !== currentNpcId)
                  .map((r, i) => {
                    const otherId = r.actorA === partnerId ? r.actorB : r.actorA
                    const otherName =
                      otherId === PLAYER_FORM_ID
                        ? npcProfiles.get(PLAYER_FORM_ID)?.name || t('utils.player.defaultName')
                        : npcProfiles.get(otherId)?.name ||
                          t('store.fallbackNpcName', { formId: otherId })
                    return (
                      <button
                        key={i}
                        type="button"
                        onClick={() => openNpcDetail(otherId)}
                        className="w-full text-left flex justify-between items-center gap-[0.5rem] bg-panel-inset hover:bg-accent-faint px-[0.5rem] py-[0.375rem] rounded-sm border border-border-divider hover:border-border-accent transition-colors cursor-pointer"
                      >
                        <span className="text-foreground-primary font-medium truncate">{otherName}</span>
                        <span className="text-accent-bright text-[0.6875rem] font-semibold shrink-0">
                          {getStatusLabel(r.status)}
                        </span>
                      </button>
                    )
                  })}
              </div>
            </SectionCard>
          )}
        </div>
      </ScrollArea>
      <CreateChildModal
        isOpen={makeChildOpen}
        onClose={() => setMakeChildOpen(false)}
        initialParentA={currentNpcId ?? null}
        initialParentB={partnerId ?? null}
      />
    </>
  )

  // Wide mode: Dock cleanly side-by-side beside the Character Dossier
  if (docked) {
    return (
      <aside className="w-[24rem] shrink-0 h-full min-h-0 flex flex-col overflow-hidden rounded-md border border-border-strong maras-drawer-surface">
        {panelInner}
      </aside>
    )
  }

  // Standard / Compact mode: Solid opaque full-height overlay (zero bleed-through, zero left clipping)
  return (
    <div className="absolute inset-0 z-30 flex justify-end">
      {!isCompact && (
        <div
          onClick={() => setPartnerId(null)}
          className="flex-1 bg-black/65 transition-opacity"
          aria-hidden="true"
        />
      )}
      <aside
        className={`h-full min-h-0 flex flex-col overflow-hidden maras-drawer-surface ${
          isCompact
            ? 'w-full rounded-md border border-border-strong'
            : 'w-full max-w-[25rem] border-l border-border-strong'
        }`}
      >
        {panelInner}
      </aside>
    </div>
  )
}
