import React, { useEffect, useState } from 'react'
import { useTranslation } from '../../i18n'
import { useMarasStore } from '../../store/useMarasStore'
import { confirmRemoveChild } from '../../store/useModalStore'
import { RelationshipStatus, AffairStatus } from '../../types'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { StatusBadge, getStatusIconUrl } from '../shared/StatusBadge'
import { NpcTraitBadges } from '../shared/TraitIcons'
import { RadialGauge } from '../shared/RadialGauge'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { useWindowLayout } from '../layout/WindowLayoutContext'
import { ScrollArea } from '@/components/ui/scroll-area'
import { NpcDetailPartnerPanel } from './NpcDetailPartnerPanel'
import { MatchmakingModal } from './MatchmakingModal'
import { PlayerDetailBody } from './PlayerDetailBody'
import { NpcDetailBody } from './NpcDetailBody'
import { SpouseDetailBody } from './SpouseDetailBody'
import { ChildDetailBody } from './ChildDetailBody'
import { PlayerChildDetailBody } from './PlayerChildDetailBody'
import { NpcHistoryTab } from './NpcHistoryTab'
import {
  ArrowLeft,
  Baby,
  Crown,
  HeartHandshake,
  Navigation,
  UserCheck,
  UserPlus,
  Sparkles,
  RefreshCw,
  Flame,
  AlertTriangle,
  Trash2,
  Swords,
  User,
} from 'lucide-react'
import { AppTooltip } from '../shared/AppTooltip'
import { areSameFormId } from '../../utils/statusAvailability'
import { getPlayerProfileFallback } from '../../utils/playerUtils'

export const NpcDetailShell: React.FC = () => {
  const { t } = useTranslation()
  const { isCompact, isWide } = useWindowLayout()
  const npcId = useMarasStore((s) => s.npcDetailId)
  const partnerPanelId = useMarasStore((s) => s.npcDetailPartnerId)
  const closeNpcDetail = useMarasStore((s) => s.closeNpcDetail)

  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const relationships = useMarasStore((s) => s.relationships)
  const cheatingRecords = useMarasStore((s) => s.cheatingRecords)
  const children = useMarasStore((s) => s.children)
  const affectionData = useMarasStore((s) => s.affectionData)
  const settings = useMarasStore((s) => s.settings)

  const teleportPlayerToNpc = useMarasStore((s) => s.teleportPlayerToNpc)
  const teleportNpcToPlayer = useMarasStore((s) => s.teleportNpcToPlayer)
  const spawnChild = useMarasStore((s) => s.spawnChild)
  const growInfant = useMarasStore((s) => s.growInfant)
  const removeChild = useMarasStore((s) => s.removeChild)
  const setMatchmakingModalOpen = useMarasStore((s) => s.setMatchmakingModalOpen)
  const evaluateChildSecret = useMarasStore((s) => s.evaluateChildSecret)
  const evaluatingChildId = useMarasStore((s) => s.evaluatingChildId)

  const [detailTab, setDetailTab] = useState<string>('primary')

  useEffect(() => {
    setDetailTab('primary')
  }, [npcId])

  if (!npcId) return null

  const isPlayer = npcId === PLAYER_FORM_ID
  const npc = isPlayer ? getPlayerProfileFallback(npcProfiles) : npcProfiles.get(npcId)

  const relWithPlayer = !isPlayer
    ? relationships.find(
        (r) =>
          (areSameFormId(r.actorA, PLAYER_FORM_ID) && areSameFormId(r.actorB, npcId)) ||
          (areSameFormId(r.actorA, npcId) && areSameFormId(r.actorB, PLAYER_FORM_ID)),
      )
    : undefined

  const isAffairPartnerWithPlayer =
    !isPlayer &&
    cheatingRecords.some(
      (cr) =>
        ((areSameFormId(cr.cheaterId, PLAYER_FORM_ID) &&
          areSameFormId(cr.affairPartnerId, npcId)) ||
          (areSameFormId(cr.cheaterId, npcId) &&
            areSameFormId(cr.affairPartnerId, PLAYER_FORM_ID))) &&
        (cr.affairStatus === undefined || cr.affairStatus === AffairStatus.Ongoing),
    )

  const hasCheatedOnPlayer =
    !isPlayer &&
    cheatingRecords.some(
      (cr) =>
        areSameFormId(cr.cheaterId, npcId) &&
        areSameFormId(cr.victimId, PLAYER_FORM_ID) &&
        (cr.affairStatus === undefined || cr.affairStatus === AffairStatus.Ongoing),
    )

  const isRomanticPartnerToPlayer =
    !isPlayer &&
    relWithPlayer &&
    (relWithPlayer.status === RelationshipStatus.Married ||
      relWithPlayer.status === RelationshipStatus.Engaged ||
      relWithPlayer.status === RelationshipStatus.Dating ||
      relWithPlayer.status === RelationshipStatus.Lover)

  const affection = affectionData.get(npcId)?.permanent ?? 0

  const childRecord = children.get(npcId)
  const isChild = !!(npc?.isChild || childRecord)
  const stage = childRecord?.stage || npc?.stage || (isChild ? 'child' : undefined)
  const hasRefID = childRecord?.hasRefID ?? npc?.hasRefID ?? !npcId.startsWith('FF7')
  const canGrowInfant = Boolean(childRecord?.canGrowInfant ?? npc?.canGrowInfant)
  const isPlayerChild =
    isChild &&
    !!(
      childRecord &&
      (areSameFormId(childRecord.guardianAId, PLAYER_FORM_ID) ||
        areSameFormId(childRecord.guardianBId, PLAYER_FORM_ID) ||
        ((!childRecord.guardianAId || childRecord.guardianAId === '00000000') &&
          (!childRecord.guardianBId || childRecord.guardianBId === '00000000') &&
          (areSameFormId(childRecord.bioMotherId, PLAYER_FORM_ID) ||
            areSameFormId(childRecord.bioFatherId, PLAYER_FORM_ID))))
    )

  const hasSecret = Boolean(
    childRecord &&
      (childRecord.isSecret ||
        childRecord.isSecretForPartner ||
        childRecord.isSecretForBioFather),
  )
  const hasBeastblood = Boolean(childRecord?.hasBeastblood || npc?.hasBeastblood)
  const isEvaluatingSecret = Boolean(
    childRecord && evaluatingChildId && areSameFormId(evaluatingChildId, childRecord.childId),
  )

  const isPlaceholderName = !npc?.name || npc.name.startsWith('NPC_')
  const resolvedChildName =
    childRecord?.name && !childRecord.name.startsWith('NPC_') ? childRecord.name : undefined
  const displayName =
    isPlaceholderName && resolvedChildName
      ? resolvedChildName
      : npc?.name || childRecord?.name || t('store.fallbackNpcName', { formId: npcId })
  const displayRace = npc?.race || t('store.fallbackRace')

  const sheetTabs: Array<{ id: string; label: string }> = isPlayer
    ? [
        { id: 'primary', label: t('npcDetail.tabs.profileBond') },
        { id: 'history', label: t('npcDetail.tabs.history') },
      ]
    : isChild
      ? isPlayerChild
        ? [
            { id: 'primary', label: t('npcDetail.tabs.overviewLineage') },
            { id: 'pets', label: t('npcDetail.tabs.petsAndCompanions') },
            { id: 'history', label: t('npcDetail.tabs.history') },
            { id: 'technical', label: t('npcDetail.tabs.technical') },
          ]
        : [
            { id: 'primary', label: t('npcDetail.tabs.overviewLineage') },
            { id: 'history', label: t('npcDetail.tabs.history') },
            { id: 'technical', label: t('npcDetail.tabs.technical') },
          ]
      : [
          { id: 'primary', label: t('npcDetail.tabs.profileBond') },
          { id: 'family', label: t('npcDetail.tabs.housingFamily') },
          { id: 'history', label: t('npcDetail.tabs.history') },
          { id: 'technical', label: t('npcDetail.tabs.rulesTechnical') },
        ]

  const renderBody = () => {
    if (detailTab === 'history') {
      return <NpcHistoryTab npcId={npcId} />
    }
    if (isPlayer) {
      return <PlayerDetailBody />
    }
    if (isChild) {
      if (isPlayerChild) {
        return (
          <PlayerChildDetailBody
            npcId={npcId}
            displayName={displayName}
            displayRace={displayRace}
            activeTab={detailTab as 'primary' | 'pets' | 'technical'}
          />
        )
      }
      return (
        <ChildDetailBody
          npcId={npcId}
          displayName={displayName}
          displayRace={displayRace}
          isPlayerChild={false}
          activeTab={detailTab === 'technical' ? 'technical' : 'primary'}
        />
      )
    }
    if (isRomanticPartnerToPlayer) {
      return (
        <SpouseDetailBody
          npcId={npcId}
          activeTab={detailTab as 'primary' | 'family' | 'technical'}
        />
      )
    }
    return (
      <NpcDetailBody
        npcId={npcId}
        activeTab={detailTab as 'primary' | 'family' | 'technical'}
      />
    )
  }

  const isDockedPartnerPanel = isWide && Boolean(partnerPanelId)

  return (
    <div className="flex-1 flex h-full min-h-0 overflow-hidden relative gap-[0.875rem]">
      {/* Primary Character Dossier Column */}
      <div className="flex-1 flex flex-col min-w-0 min-h-0 overflow-hidden">
        {/* Compact 2-Row Dossier Header */}
        <header className="shrink-0 space-y-[0.5625rem]">
          {/* Row 1: Navigation & Quick Actions Toolbar (stays compact 1-line even on narrow windows) */}
          <div className="flex items-center justify-between gap-[0.5rem] flex-wrap">
            <AppTooltip content={t('npcDetail.shell.backTooltip')}>
              <button
                type="button"
                onClick={closeNpcDetail}
                className="inline-flex items-center gap-[0.3rem] px-[0.5625rem] py-[0.3125rem] rounded-sm border border-border-subtle bg-panel text-xs font-semibold text-foreground-secondary hover:text-accent-bright hover:border-border-accent cursor-pointer transition-colors shrink-0"
              >
                <ArrowLeft className="w-[0.95em] h-[0.95em]" />
                <span>{t('npcDetail.shell.backButton')}</span>
              </button>
            </AppTooltip>

            <div className="flex items-center gap-[0.3125rem] flex-wrap justify-end">
              {!isPlayer && hasRefID && (
                <>
                  <AppTooltip content={t('npcDetail.shell.teleportPlayerToTooltip')}>
                    <button
                      type="button"
                      onClick={() => teleportPlayerToNpc(npcId)}
                      className="text-xs text-foreground-primary bg-panel hover:bg-accent-faint hover:border-border-accent hover:text-accent-bright px-[0.5rem] py-[0.3125rem] rounded-sm border border-border-subtle transition-colors inline-flex items-center gap-[0.25rem] cursor-pointer"
                      aria-label={t('npcDetail.shell.teleportPlayerTo')}
                    >
                      <Navigation className="w-[0.9em] h-[0.9em] text-accent shrink-0" />
                      {!isCompact && <span>{t('npcDetail.shell.teleportPlayerTo')}</span>}
                    </button>
                  </AppTooltip>

                  <AppTooltip content={t('npcDetail.shell.teleportNpcToPlayerTooltip')}>
                    <button
                      type="button"
                      onClick={() => teleportNpcToPlayer(npcId)}
                      className="text-xs text-foreground-primary bg-panel hover:bg-accent-faint hover:border-border-accent hover:text-accent-bright px-[0.5rem] py-[0.3125rem] rounded-sm border border-border-subtle transition-colors inline-flex items-center gap-[0.25rem] cursor-pointer"
                      aria-label={t('npcDetail.shell.teleportNpcToPlayer')}
                    >
                      <UserCheck className="w-[0.9em] h-[0.9em] text-accent shrink-0" />
                      {!isCompact && <span>{t('npcDetail.shell.teleportNpcToPlayer')}</span>}
                    </button>
                  </AppTooltip>
                </>
              )}

              {isChild && stage === 'infant' && canGrowInfant && (
                <AppTooltip content={t('npcDetail.shell.growInfantTooltip')}>
                  <button
                    type="button"
                    onClick={() => growInfant(npcId)}
                    className="text-xs font-semibold text-foreground-onAccent bg-accent hover:bg-accent-bright border border-border-accent px-[0.625rem] py-[0.3125rem] rounded-sm transition-colors inline-flex items-center gap-[0.25rem] cursor-pointer shadow-glow"
                  >
                    <UserPlus className="w-[0.95em] h-[0.95em]" />
                    <span>{t('npcDetail.shell.growInfant')}</span>
                  </button>
                </AppTooltip>
              )}

              {isChild && !hasRefID && stage === 'child' && (
                <AppTooltip
                  content={
                    settings.hasMorwha || settings.hasFmr || settings.hasBeeingFemale
                      ? t('npcDetail.shell.spawnChildTooltip')
                      : t('npcDetail.shell.spawnChildRequiresModTooltip')
                  }
                >
                  <span className="inline-flex">
                    <button
                      type="button"
                      disabled={!(settings.hasMorwha || settings.hasFmr || settings.hasBeeingFemale)}
                      onClick={() => spawnChild(npcId)}
                      className="text-xs font-semibold text-status-success bg-status-success-soft hover:bg-status-success/25 border border-status-success/45 px-[0.625rem] py-[0.3125rem] rounded-sm transition-colors inline-flex items-center gap-[0.25rem] cursor-pointer disabled:opacity-45 disabled:cursor-not-allowed disabled:hover:bg-status-success-soft"
                    >
                      <UserPlus className="w-[0.95em] h-[0.95em]" />
                      <span>{t('npcDetail.shell.spawnChild')}</span>
                    </button>
                  </span>
                </AppTooltip>
              )}

              {isChild && !hasRefID && stage === 'adult' && (() => {
                const canSpawnAdult =
                  settings.hasAdultChildSpawner ??
                  Boolean(settings.hasMorwha || settings.hasFmr || settings.hasBeeingFemale)
                return (
                  <AppTooltip
                    content={
                      canSpawnAdult
                        ? t('npcDetail.shell.spawnAdultTooltip')
                        : t('npcDetail.childResidence.trainingRequiresSpawnerTooltip')
                    }
                  >
                    <span className="inline-flex">
                      <button
                        type="button"
                        disabled={!canSpawnAdult}
                        onClick={() => spawnChild(npcId)}
                        className="text-xs font-semibold text-foreground-onAccent bg-accent hover:bg-accent-bright border border-border-accent px-[0.625rem] py-[0.3125rem] rounded-sm transition-colors inline-flex items-center gap-[0.25rem] cursor-pointer shadow-glow disabled:opacity-45 disabled:cursor-not-allowed disabled:hover:bg-accent disabled:shadow-none"
                      >
                        <Swords className="w-[0.95em] h-[0.95em]" />
                        <span>{t('npcDetail.shell.spawnAdult')}</span>
                      </button>
                    </span>
                  </AppTooltip>
                )
              })()}

              {settings.hasSkyrimNet && isChild && hasSecret && (
                <AppTooltip
                  content={
                    isEvaluatingSecret
                      ? t('npcDetail.shell.evaluatingSecretTooltip')
                      : t('npcDetail.shell.evaluateSecretTooltip')
                  }
                >
                  <span className="inline-flex">
                    <button
                      type="button"
                      onClick={() => childRecord && evaluateChildSecret(childRecord.childId)}
                      disabled={isEvaluatingSecret}
                      className="text-xs font-semibold px-[0.625rem] py-[0.3125rem] rounded-sm border border-status-rose/45 bg-status-rose-soft text-status-rose hover:bg-status-rose/25 disabled:opacity-50 transition-colors inline-flex items-center gap-[0.25rem] cursor-pointer"
                    >
                      {isEvaluatingSecret ? (
                        <RefreshCw className="w-[0.95em] h-[0.95em] animate-spin" />
                      ) : (
                        <Sparkles className="w-[0.95em] h-[0.95em]" />
                      )}
                      <span>
                        {isEvaluatingSecret
                          ? t('npcDetail.shell.evaluatingSecret')
                          : t('npcDetail.shell.evaluateSecret')}
                      </span>
                    </button>
                  </span>
                </AppTooltip>
              )}

              {childRecord && (
                <AppTooltip content={t('npcDetail.shell.removeChildTooltip')}>
                  <button
                    type="button"
                    onClick={() =>
                      confirmRemoveChild(npcId, displayName, () => {
                        removeChild(npcId)
                        closeNpcDetail()
                      })
                    }
                    className="text-xs font-semibold bg-status-danger-soft text-status-danger hover:bg-status-danger hover:text-foreground-primary border border-status-danger/45 px-[0.5rem] py-[0.3125rem] rounded-sm transition-colors inline-flex items-center gap-[0.25rem] cursor-pointer"
                    aria-label={t('npcDetail.shell.removeChild')}
                  >
                    <Trash2 className="w-[0.9em] h-[0.9em]" />
                    {!isCompact && <span>{t('npcDetail.shell.removeChild')}</span>}
                  </button>
                </AppTooltip>
              )}

              {!isChild && (
                <AppTooltip content={t('npcDetail.shell.matchmakingTooltip')}>
                  <button
                    type="button"
                    onClick={() => setMatchmakingModalOpen(true, npcId)}
                    className="text-xs font-semibold text-foreground-onAccent bg-accent hover:bg-accent-bright px-[0.6875rem] py-[0.3125rem] rounded-sm border border-border-accent shadow-glow transition-colors inline-flex items-center gap-[0.25rem] cursor-pointer"
                  >
                    <HeartHandshake className="w-[0.95em] h-[0.95em]" />
                    <span>{t('npcDetail.shell.matchmaking')}</span>
                  </button>
                </AppTooltip>
              )}
            </div>
          </div>

          {/* Row 2: Hero Character Plate */}
          <div className="obs-plate-hero px-[0.875rem] py-[0.625rem] flex items-center gap-[0.875rem]">
            {isRomanticPartnerToPlayer && relWithPlayer ? (
              <RadialGauge
                value={affection}
                sizeRem={isCompact ? 3.25 : 4}
                iconUrl={getStatusIconUrl(relWithPlayer.status)}
                iconAlt={displayName}
                tone="affection"
              />
            ) : (
              <span className="medallion medallion-glow w-[3rem] h-[3rem] shrink-0">
                {isPlayer ? (
                  <Crown className="w-[1.25rem] h-[1.25rem] text-accent-bright" />
                ) : isChild ? (
                  <Baby className="w-[1.25rem] h-[1.25rem] text-status-rose" />
                ) : (
                  <User className="w-[1.25rem] h-[1.25rem] text-accent" />
                )}
              </span>
            )}

            <div className="min-w-0 flex-1">
              <div className="flex items-center gap-[0.4375rem] flex-wrap">
                <h2 className="rpg-title text-base text-accent-bright truncate">{displayName}</h2>
                {relWithPlayer &&
                  relWithPlayer.status !== RelationshipStatus.Unknown &&
                  relWithPlayer.status !== RelationshipStatus.Candidate && (
                    <StatusBadge status={relWithPlayer.status} showLabel />
                  )}
                {isPlayer && (
                  <span
                    className={`px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider border ${
                      settings.enablePolygamy
                        ? 'bg-accent-soft text-accent-bright border-border-strong'
                        : 'bg-panel-inset text-foreground-muted border-border-divider'
                    }`}
                  >
                    {settings.enablePolygamy
                      ? t('npcDetail.shell.polygamyEnabled')
                      : t('npcDetail.shell.polygamyDisabled')}
                  </span>
                )}
                {hasCheatedOnPlayer && (
                  <span className="text-[0.65rem] uppercase tracking-wider px-[0.4375rem] py-[0.0625rem] rounded-sm bg-status-danger-soft text-status-danger border border-status-danger/40 font-semibold inline-flex items-center gap-[0.25rem]">
                    <AlertTriangle className="w-[0.875em] h-[0.875em]" />
                    <span>{t('npcDetail.shell.badgeCheated')}</span>
                  </span>
                )}
                {isAffairPartnerWithPlayer && (
                  <span className="text-[0.65rem] uppercase tracking-wider px-[0.4375rem] py-[0.0625rem] rounded-sm bg-status-rose-soft text-status-rose border border-status-rose/40 font-semibold inline-flex items-center gap-[0.25rem]">
                    <Flame className="w-[0.875em] h-[0.875em]" />
                    <span>{t('npcDetail.shell.badgeAffairPartner')}</span>
                  </span>
                )}
                {isChild && (
                  <>
                    <span className="px-[0.4375rem] py-[0.0625rem] rounded-sm text-[0.65rem] font-semibold uppercase tracking-wider border bg-status-rose-soft text-status-rose border-status-rose/40">
                      {stage === 'unborn'
                        ? t('npcDetail.shell.stageExpecting')
                        : stage === 'infant'
                          ? t('npcDetail.shell.stageInfant')
                          : stage === 'training'
                            ? t('npcDetail.shell.stageInTraining')
                            : stage === 'adult'
                              ? t('npcDetail.shell.stageAdultOffspring')
                              : !hasRefID
                                ? t('npcDetail.shell.stageChildUnspawned')
                                : t('npcDetail.shell.stageChild')}
                    </span>
                    {hasBeastblood && (
                      <AppTooltip content={t('npcDetail.shell.beastbloodTooltip')}>
                        <span className="px-[0.4375rem] py-[0.0625rem] bg-status-warning-soft text-status-warning border border-status-warning/40 rounded-sm text-[0.65rem] uppercase tracking-wider font-semibold">
                          {t('npcDetail.shell.badgeBeastblood')}
                        </span>
                      </AppTooltip>
                    )}
                  </>
                )}
                <TechnicalBadge formId={npcId} pluginName={npc?.pluginName} />
              </div>

              <div className="text-xs text-foreground-secondary flex items-center gap-[0.4375rem] mt-[0.2rem] flex-wrap">
                <span>{displayRace}</span>
                {npc?.currentHome && (
                  <>
                    <span className="text-foreground-muted">·</span>
                    <span>{npc.currentHome}</span>
                  </>
                )}
                {npc && !isPlayer && !isChild && (
                  <>
                    <span className="text-foreground-muted">·</span>
                    <NpcTraitBadges npc={npc} size="sm" showIconOnly={isCompact} />
                  </>
                )}
              </div>
            </div>
          </div>

          {/* Row 3: Sheet Internal Sub-Tabs (cleanly wraps on narrow windows — zero right-edge clipping) */}
          {sheetTabs.length > 0 && (
            <div className="flex items-center flex-wrap gap-x-[0.375rem] gap-y-[0.125rem] border-b border-border-divider">
              {sheetTabs.map((st) => (
                <button
                  key={st.id}
                  type="button"
                  onClick={() => setDetailTab(st.id)}
                  className={`rpg-sub-tab ${detailTab === st.id ? 'is-active' : ''}`}
                >
                  {st.label}
                </button>
              ))}
            </div>
          )}
        </header>

        {/* Scrollable Dossier Body */}
        <ScrollArea className="flex-1 min-h-0 pt-[0.625rem] pb-[1rem]">
          {renderBody()}
        </ScrollArea>
      </div>

      {/* Bond Inspector Drawer — Docks side-by-side when wide, solid full-height overlay on medium/compact */}
      <NpcDetailPartnerPanel docked={isDockedPartnerPanel} />

      <MatchmakingModal />
    </div>
  )
}
