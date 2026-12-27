import React from 'react'
import { ChildRecord, ChildStage, NPCProfile } from '../../types'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { AppTooltip } from '../shared/AppTooltip'
import { formatGameDay } from '../../utils/dateUtils'
import {
  getChildRelationshipStatus,
  getChildGenderNouns,
  resolveIsFemale,
} from '../../utils/childUtils'
import {
  Baby,
  Calendar,
  ChevronRight,
  Dog,
  GraduationCap,
  Heart,
  Home,
  Navigation,
  Sparkles,
  Swords,
  Trash2,
  UserCheck,
  UserPlus,
  Users,
} from 'lucide-react'
import { useTranslation } from '../../i18n'

export interface EnrichedChild {
  record: ChildRecord
  npc?: NPCProfile
  displayName: string
  race: string
  home: string
  homeGroupKey: string
  stage: ChildStage
  hasRefID: boolean
  canGrowInfant: boolean
  isPlayerCustodian: boolean
  partnerId?: string
  partnerName: string
  trainingLocation?: string
  trainingClassName?: string
  currentPetName?: string
  currentCritterName?: string
  hasBeastblood: boolean
}

interface ChildCardProps {
  item: EnrichedChild
  currentGameDay: number
  viewMode: 'grid' | 'list'
  isSelected: boolean
  onOpenDetail: () => void
  onOpenParent?: (parentId: string) => void
  onGrowInfant?: () => void
  onSpawnChild?: () => void
  canSpawnChildActors?: boolean
  canSpawnAdultActors?: boolean
  onTeleportTo?: () => void
  onSummon?: () => void
  onRemove: () => void
}

const STAGE_SEQUENCE: ChildStage[] = ['unborn', 'infant', 'child', 'training', 'adult']

function getStageIndex(stage: ChildStage): number {
  const idx = STAGE_SEQUENCE.indexOf(stage)
  return idx === -1 ? 2 : idx
}

export const ChildCard: React.FC<ChildCardProps> = React.memo(
  ({
    item,
    currentGameDay,
    viewMode,
    isSelected,
    onOpenDetail,
    onOpenParent,
    onGrowInfant,
    onSpawnChild,
    canSpawnChildActors = true,
    canSpawnAdultActors,
    onTeleportTo,
    onSummon,
    onRemove,
  }) => {
    const { t } = useTranslation()
    const {
      record,
      npc,
      displayName,
      race,
      home,
      stage,
      hasRefID,
      canGrowInfant,
      isPlayerCustodian,
      partnerId,
      partnerName,
      trainingLocation,
      trainingClassName,
      currentPetName,
      currentCritterName,
      hasBeastblood,
    } = item

    const isFemale = resolveIsFemale(record, npc)
    const { sonOrDaughter } = getChildGenderNouns(isFemale)
    const stageIdx = getStageIndex(stage)

    const stageStepLabel = (s: ChildStage): string => {
      switch (s) {
        case 'unborn':
          return t('household.children.stageStepExpecting')
        case 'infant':
          return t('household.children.stageStepInfant')
        case 'training':
          return t('household.children.stageStepTraining')
        case 'adult':
          return t('household.children.stageStepAdult')
        default:
          return t('household.children.stageStepChild')
      }
    }

    const currentStageLabel = stageStepLabel(stage)

    const canGrowAction = stage === 'infant' && canGrowInfant && Boolean(onGrowInfant)
    const canSpawnYoungAction = !hasRefID && stage === 'child' && Boolean(onSpawnChild)
    const canSpawnAdultAction = !hasRefID && stage === 'adult' && Boolean(onSpawnChild)
    const canTeleport = hasRefID && (stage === 'child' || stage === 'adult')
    const isHeroCard =
      stage === 'adult' || stage === 'training' || canGrowAction || canSpawnYoungAction || canSpawnAdultAction

    const renderStageMedallion = (sizeClass: string, iconSizeClass: string) => {
      if (stage === 'unborn') {
        return (
          <span className={`medallion ${sizeClass} border-status-rose/50 shrink-0`}>
            <Heart className={`${iconSizeClass} text-status-rose`} />
          </span>
        )
      }
      if (stage === 'training') {
        return (
          <span className={`medallion medallion-glow ${sizeClass} border-status-rose/45 shrink-0`}>
            <GraduationCap className={`${iconSizeClass} text-status-rose`} />
          </span>
        )
      }
      if (stage === 'adult') {
        return (
          <span className={`medallion medallion-glow ${sizeClass} border-border-accent shrink-0`}>
            <Swords className={`${iconSizeClass} text-accent-bright`} />
          </span>
        )
      }
      return (
        <span className={`medallion medallion-glow ${sizeClass} border-status-rose/40 shrink-0`}>
          <Baby className={`${iconSizeClass} ${stage === 'infant' ? 'text-accent-bright' : 'text-status-rose'}`} />
        </span>
      )
    }

    const renderStatusBadge = () => {
      if (stage === 'unborn') {
        return (
          <span className="text-[0.625rem] font-semibold uppercase tracking-wider px-[0.375rem] py-[0.0625rem] rounded-sm border bg-status-rose-soft text-status-rose border-status-rose/40">
            {t('household.children.stageUnbornBadge', { noun: sonOrDaughter })}
          </span>
        )
      }
      if (stage === 'infant') {
        return (
          <span className="text-[0.625rem] font-semibold uppercase tracking-wider px-[0.375rem] py-[0.0625rem] rounded-sm border bg-accent-soft text-accent-bright border-border-strong inline-flex items-center gap-[0.2rem]">
            <Baby className="w-[0.85em] h-[0.85em]" />
            <span>{t('household.children.stageInfantBadge', { noun: sonOrDaughter })}</span>
          </span>
        )
      }
      if (stage === 'training') {
        return (
          <span className="text-[0.625rem] font-semibold uppercase tracking-wider px-[0.375rem] py-[0.0625rem] rounded-sm border bg-status-rose-soft text-status-rose border-status-rose/40 inline-flex items-center gap-[0.2rem]">
            <GraduationCap className="w-[0.85em] h-[0.85em]" />
            <span>{t('household.children.stageTrainingBadge', { noun: sonOrDaughter })}</span>
          </span>
        )
      }
      if (stage === 'adult') {
        return (
          <span className="text-[0.625rem] font-semibold uppercase tracking-wider px-[0.375rem] py-[0.0625rem] rounded-sm border bg-accent-soft text-accent-bright border-border-strong inline-flex items-center gap-[0.2rem]">
            <Swords className="w-[0.85em] h-[0.85em]" />
            <span>
              {hasRefID
                ? t('household.children.stageAdultFollowerBadge', { noun: sonOrDaughter })
                : t('household.children.stageAdultUnsummonedBadge', { noun: sonOrDaughter })}
            </span>
          </span>
        )
      }
      if (!hasRefID) {
        return (
          <span className="text-[0.625rem] font-semibold uppercase tracking-wider px-[0.375rem] py-[0.0625rem] rounded-sm border bg-status-success-soft text-status-success border-status-success/40">
            {t('household.children.stageUnspawnedBadge', { noun: sonOrDaughter })}
          </span>
        )
      }
      const { badgeLabel, badgeStyle } = getChildRelationshipStatus(record, PLAYER_FORM_ID)
      return (
        <span
          className={`text-[0.625rem] font-semibold uppercase tracking-wider px-[0.375rem] py-[0.0625rem] rounded-sm ${badgeStyle}`}
        >
          {badgeLabel}
        </span>
      )
    }

    const renderPrimaryLocationLine = () => {
      if (stage === 'unborn') {
        return <span className="text-status-rose truncate">{t('household.children.detailGestation')}</span>
      }
      if (stage === 'infant') {
        return (
          <span className="text-accent-bright inline-flex items-center gap-[0.25rem] truncate">
            <Baby className="w-[0.85em] h-[0.85em] shrink-0" />
            <span className="truncate">{t('household.children.detailInfant')}</span>
          </span>
        )
      }
      if (stage === 'training') {
        const loc = trainingLocation || t('household.children.defaultAcademy')
        const label = trainingClassName
          ? t('household.children.trainingWithClass', { className: trainingClassName, location: loc })
          : t('household.children.detailTraining', { location: loc })
        return (
          <AppTooltip content={label}>
            <span className="text-status-rose inline-flex items-center gap-[0.25rem] truncate">
              <GraduationCap className="w-[0.85em] h-[0.85em] shrink-0" />
              <span className="truncate">{label}</span>
            </span>
          </AppTooltip>
        )
      }
      if (stage === 'adult' && !hasRefID) {
        return (
          <span className="text-accent-bright inline-flex items-center gap-[0.25rem] truncate">
            <Swords className="w-[0.85em] h-[0.85em] shrink-0" />
            <span className="truncate">{t('household.children.detailAdultUnsummoned')}</span>
          </span>
        )
      }
      return (
        <AppTooltip content={home}>
          <span className="inline-flex items-center gap-[0.25rem] text-foreground-secondary truncate">
            <Home className="w-[0.85em] h-[0.85em] text-accent shrink-0" />
            <span className="truncate">{home}</span>
          </span>
        </AppTooltip>
      )
    }

    const dateText =
      stage === 'unborn'
        ? record.conceptionTimestamp != null && record.conceptionTimestamp > 0
          ? t('household.children.conceivedDate', {
              date: formatGameDay(record.conceptionTimestamp, currentGameDay),
            })
          : null
        : record.timestamp != null && record.timestamp > 0
          ? formatGameDay(record.timestamp, currentGameDay)
          : null

    const parentText = isPlayerCustodian
      ? partnerName
        ? t('household.children.parentsPlayerAndPartner', { partner: partnerName })
        : t('household.children.guardianSolePlayer')
      : t('household.children.custodyOther', {
          parent: partnerName || t('household.children.otherParentFallback'),
        })

    const renderMilestoneButton = () => {
      if (canGrowAction) {
        return (
          <AppTooltip content={t('npcDetail.shell.growInfantTooltip')}>
            <button
              type="button"
              onClick={(e) => {
                e.stopPropagation()
                onGrowInfant?.()
              }}
              className="inline-flex items-center gap-[0.25rem] px-[0.5rem] py-[0.2rem] rounded-sm text-[0.6875rem] font-semibold text-foreground-onAccent bg-accent hover:bg-accent-bright border border-border-accent shadow-glow transition-colors cursor-pointer"
            >
              <UserPlus className="w-[0.9em] h-[0.9em]" />
              <span>{t('npcDetail.shell.growInfant')}</span>
            </button>
          </AppTooltip>
        )
      }
      if (canSpawnYoungAction) {
        return (
          <AppTooltip
            content={
              canSpawnChildActors
                ? t('npcDetail.shell.spawnChildTooltip')
                : t('npcDetail.shell.spawnChildRequiresModTooltip')
            }
          >
            <span className="inline-flex" onClick={(e) => e.stopPropagation()}>
              <button
                type="button"
                disabled={!canSpawnChildActors}
                onClick={(e) => {
                  e.stopPropagation()
                  if (canSpawnChildActors) onSpawnChild?.()
                }}
                className="inline-flex items-center gap-[0.25rem] px-[0.5rem] py-[0.2rem] rounded-sm text-[0.6875rem] font-semibold text-status-success bg-status-success-soft hover:bg-status-success/25 border border-status-success/45 transition-colors cursor-pointer disabled:opacity-45 disabled:cursor-not-allowed disabled:hover:bg-status-success-soft"
              >
                <UserPlus className="w-[0.9em] h-[0.9em]" />
                <span>{t('npcDetail.shell.spawnChild')}</span>
              </button>
            </span>
          </AppTooltip>
        )
      }
      if (canSpawnAdultAction) {
        const allowAdultSpawn = canSpawnAdultActors ?? canSpawnChildActors
        return (
          <AppTooltip
            content={
              allowAdultSpawn
                ? t('npcDetail.shell.spawnAdultTooltip')
                : t('npcDetail.childResidence.trainingRequiresSpawnerTooltip')
            }
          >
            <span className="inline-flex" onClick={(e) => e.stopPropagation()}>
              <button
                type="button"
                disabled={!allowAdultSpawn}
                onClick={(e) => {
                  e.stopPropagation()
                  if (allowAdultSpawn) onSpawnChild?.()
                }}
                className="inline-flex items-center gap-[0.25rem] px-[0.5rem] py-[0.2rem] rounded-sm text-[0.6875rem] font-semibold text-foreground-onAccent bg-accent hover:bg-accent-bright border border-border-accent shadow-glow transition-colors cursor-pointer disabled:opacity-45 disabled:cursor-not-allowed disabled:hover:bg-accent disabled:shadow-none"
              >
                <Swords className="w-[0.9em] h-[0.9em]" />
                <span>{t('npcDetail.shell.spawnAdult')}</span>
              </button>
            </span>
          </AppTooltip>
        )
      }
      return null
    }

    if (viewMode === 'list') {
      const milestoneBtn = renderMilestoneButton()
      return (
        <div
          onClick={onOpenDetail}
          className={`flex items-center justify-between gap-[0.625rem] px-[0.75rem] py-[0.5625rem] cursor-pointer ${
            isHeroCard
              ? isSelected
                ? 'obs-plate-hero border-border-accent'
                : 'obs-plate-hero'
              : isSelected
                ? 'obs-plate border-border-accent bg-accent-soft'
                : 'obs-plate obs-plate-interactive'
          }`}
        >
          <div className="flex items-center gap-[0.6875rem] flex-1 min-w-0">
            {renderStageMedallion('w-[2.25rem] h-[2.25rem]', 'w-[1rem] h-[1rem]')}

            <div className="flex-1 min-w-0">
              <div className="flex items-center gap-[0.375rem] flex-wrap">
                <span className="text-sm font-bold text-foreground-primary truncate">
                  {displayName}
                </span>
                <span className="text-xs text-foreground-secondary">{race}</span>
                {renderStatusBadge()}
                {hasBeastblood && (
                  <AppTooltip content={t('npcDetail.shell.beastbloodTooltip')}>
                    <span className="text-[0.6rem] font-semibold uppercase tracking-wider px-[0.3125rem] py-[0.0625rem] rounded-sm border bg-status-danger-soft text-status-danger border-status-danger/40">
                      {t('npcDetail.shell.badgeBeastblood')}
                    </span>
                  </AppTooltip>
                )}
                <TechnicalBadge formId={record.childId} pluginName={npc?.pluginName} />
              </div>

              <div className="flex items-center gap-[0.45rem] text-xs text-foreground-muted mt-[0.125rem] flex-wrap">
                {renderPrimaryLocationLine()}
                <span>·</span>
                <span className="truncate">{parentText}</span>
                {currentPetName && (
                  <span className="inline-flex items-center gap-[0.2rem] text-foreground-secondary">
                    <Dog className="w-[0.8em] h-[0.8em] text-accent" />
                    <span>{currentPetName}</span>
                  </span>
                )}
                {currentCritterName && (
                  <span className="inline-flex items-center gap-[0.2rem] text-foreground-secondary">
                    <Sparkles className="w-[0.8em] h-[0.8em] text-status-rose" />
                    <span>{currentCritterName}</span>
                  </span>
                )}
              </div>
            </div>
          </div>

          <div className="flex items-center gap-[0.375rem] shrink-0">
            {milestoneBtn}
            {canTeleport && onTeleportTo && (
              <AppTooltip content={t('npcDetail.shell.teleportPlayerToTooltip')}>
                <button
                  type="button"
                  onClick={(e) => {
                    e.stopPropagation()
                    onTeleportTo()
                  }}
                  aria-label={t('npcDetail.shell.teleportPlayerTo')}
                  className="p-[0.3125rem] rounded-sm text-foreground-muted hover:text-accent-bright hover:bg-accent-faint transition-colors cursor-pointer cq-hide-compact"
                >
                  <Navigation className="w-[0.9em] h-[0.9em]" />
                </button>
              </AppTooltip>
            )}
            {canTeleport && onSummon && (
              <AppTooltip content={t('npcDetail.shell.teleportNpcToPlayerTooltip')}>
                <button
                  type="button"
                  onClick={(e) => {
                    e.stopPropagation()
                    onSummon()
                  }}
                  aria-label={t('npcDetail.shell.teleportNpcToPlayer')}
                  className="p-[0.3125rem] rounded-sm text-foreground-muted hover:text-accent-bright hover:bg-accent-faint transition-colors cursor-pointer cq-hide-compact"
                >
                  <UserCheck className="w-[0.9em] h-[0.9em]" />
                </button>
              </AppTooltip>
            )}
            <AppTooltip content={t('household.children.removeTooltip')}>
              <button
                type="button"
                onClick={(e) => {
                  e.stopPropagation()
                  onRemove()
                }}
                aria-label={t('household.children.removeTooltip')}
                className="p-[0.3125rem] rounded-sm text-foreground-muted hover:text-status-danger hover:bg-status-danger-soft transition-colors cursor-pointer"
              >
                <Trash2 className="w-[0.9em] h-[0.9em]" />
              </button>
            </AppTooltip>
            <ChevronRight className="w-[1em] h-[1em] text-accent" />
          </div>
        </div>
      )
    }

    // Grid Mode: Dynasty Progression Card
    const milestoneBtn = renderMilestoneButton()

    return (
      <div
        onClick={onOpenDetail}
        className={`flex flex-col justify-between gap-[0.625rem] p-[0.875rem] h-full cursor-pointer group ${
          isHeroCard
            ? isSelected
              ? 'obs-plate-hero border-border-accent'
              : 'obs-plate-hero'
            : isSelected
              ? 'obs-plate border-border-accent bg-accent-soft'
              : 'obs-plate obs-plate-interactive'
        }`}
      >
        <div className="space-y-[0.5625rem]">
          {/* Header: Stage Medallion + Name + Gender & Lineage Badges */}
          <div className="flex items-start gap-[0.75rem]">
            {renderStageMedallion('w-[3rem] h-[3rem]', 'w-[1.25rem] h-[1.25rem]')}

            <div className="flex-1 min-w-0">
              <div className="flex items-center gap-[0.375rem] flex-wrap">
                <span className="text-sm font-bold text-foreground-primary truncate group-hover:text-accent-bright transition-colors">
                  {displayName}
                </span>
                <span className="text-xs text-foreground-secondary">{race}</span>
                {isFemale !== undefined && (
                  <AppTooltip
                    content={
                      isFemale
                        ? t('household.children.daughterTitle')
                        : t('household.children.sonTitle')
                    }
                  >
                    <span
                      className={`text-[0.6rem] font-semibold uppercase tracking-wider px-[0.3125rem] py-[0.0625rem] rounded-sm border ${
                        isFemale
                          ? 'bg-status-rose-soft text-status-rose border-status-rose/40'
                          : 'bg-accent-soft text-accent-bright border-border-subtle'
                      }`}
                    >
                      {isFemale
                        ? t('household.children.daughterBadge')
                        : t('household.children.sonBadge')}
                    </span>
                  </AppTooltip>
                )}
              </div>

              <div className="flex items-center gap-[0.3125rem] flex-wrap mt-[0.3125rem]">
                {renderStatusBadge()}
                {hasBeastblood && (
                  <AppTooltip content={t('npcDetail.shell.beastbloodTooltip')}>
                    <span className="text-[0.6rem] font-semibold uppercase tracking-wider px-[0.3125rem] py-[0.0625rem] rounded-sm border bg-status-danger-soft text-status-danger border-status-danger/40">
                      {t('npcDetail.shell.badgeBeastblood')}
                    </span>
                  </AppTooltip>
                )}
                <TechnicalBadge formId={record.childId} pluginName={npc?.pluginName} />
              </div>
            </div>
          </div>

          {/* 5-Stage Dynasty Lifecycle Bar */}
          <AppTooltip
            content={t('household.children.lifecycleTooltip', { stage: currentStageLabel })}
          >
            <div className="flex items-center gap-[0.5rem]">
              <div className="flex-1 grid grid-cols-5 gap-[0.2rem]">
                {STAGE_SEQUENCE.map((st, idx) => {
                  const filled = idx <= stageIdx
                  const isCurrent = idx === stageIdx
                  return (
                    <span
                      key={st}
                      className={`h-[0.25rem] rounded-full transition-colors ${
                        isCurrent
                          ? stage === 'adult'
                            ? 'bg-accent-bright shadow-glow'
                            : stage === 'unborn' || stage === 'training'
                              ? 'bg-status-rose'
                              : 'bg-accent-bright'
                          : filled
                            ? 'bg-accent/55'
                            : 'bg-panel-inset border border-border-divider/60'
                      }`}
                    />
                  )
                })}
              </div>
              <span className="text-[0.625rem] uppercase tracking-wider font-semibold text-foreground-muted shrink-0">
                {currentStageLabel}
              </span>
            </div>
          </AppTooltip>

          {/* Residence / Academy + Co-Parent Details */}
          <div className="space-y-[0.25rem] text-xs">
            <div className="flex items-center min-w-0">{renderPrimaryLocationLine()}</div>

            <div className="flex items-center gap-[0.3125rem] text-foreground-muted min-w-0">
              <Users className="w-[0.8em] h-[0.8em] shrink-0" />
              {partnerId && partnerName && onOpenParent ? (
                <AppTooltip content={t('household.children.openParentTooltip', { name: partnerName })}>
                  <button
                    type="button"
                    onClick={(e) => {
                      e.stopPropagation()
                      onOpenParent(partnerId)
                    }}
                    className="truncate text-left text-foreground-secondary hover:text-accent-bright hover:underline cursor-pointer bg-transparent border-0 p-0"
                  >
                    {parentText}
                  </button>
                </AppTooltip>
              ) : (
                <span className="truncate text-foreground-secondary">{parentText}</span>
              )}
            </div>
          </div>

          {/* Companions & Date Chips */}
          {(currentPetName || currentCritterName || dateText) && (
            <div className="flex items-center flex-wrap gap-[0.3125rem]">
              {currentPetName && (
                <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.125rem] rounded-sm text-[0.65rem] font-medium bg-panel-inset text-foreground-secondary border border-border-divider">
                  <Dog className="w-[0.85em] h-[0.85em] text-accent shrink-0" />
                  <span className="truncate">
                    {t('household.children.petBadge', { name: currentPetName })}
                  </span>
                </span>
              )}
              {currentCritterName && (
                <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.125rem] rounded-sm text-[0.65rem] font-medium bg-panel-inset text-foreground-secondary border border-border-divider">
                  <Sparkles className="w-[0.85em] h-[0.85em] text-status-rose shrink-0" />
                  <span className="truncate">
                    {t('household.children.critterBadge', { name: currentCritterName })}
                  </span>
                </span>
              )}
              {dateText && (
                <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.125rem] rounded-sm text-[0.65rem] text-foreground-muted bg-panel-inset border border-border-divider/80">
                  <Calendar className="w-[0.8em] h-[0.8em] shrink-0" />
                  <span>{dateText}</span>
                </span>
              )}
            </div>
          )}
        </div>

        {/* Footer: Actionable Milestone Button + Quick Actions */}
        <div className="flex items-center justify-between gap-[0.5rem] pt-[0.5rem] border-t border-border-divider/70">
          <div className="min-w-0">
            {milestoneBtn || (
              <span className="text-[0.6875rem] text-foreground-muted group-hover:text-foreground-secondary transition-colors">
                {t('household.children.viewDetailsTooltip')}
              </span>
            )}
          </div>

          <div className="flex items-center gap-[0.1875rem] shrink-0">
            {canTeleport && onTeleportTo && (
              <AppTooltip content={t('npcDetail.shell.teleportPlayerToTooltip')}>
                <button
                  type="button"
                  onClick={(e) => {
                    e.stopPropagation()
                    onTeleportTo()
                  }}
                  aria-label={t('npcDetail.shell.teleportPlayerTo')}
                  className="p-[0.3125rem] rounded-sm text-foreground-muted hover:text-accent-bright hover:bg-accent-faint transition-colors cursor-pointer"
                >
                  <Navigation className="w-[0.9em] h-[0.9em]" />
                </button>
              </AppTooltip>
            )}
            {canTeleport && onSummon && (
              <AppTooltip content={t('npcDetail.shell.teleportNpcToPlayerTooltip')}>
                <button
                  type="button"
                  onClick={(e) => {
                    e.stopPropagation()
                    onSummon()
                  }}
                  aria-label={t('npcDetail.shell.teleportNpcToPlayer')}
                  className="p-[0.3125rem] rounded-sm text-foreground-muted hover:text-accent-bright hover:bg-accent-faint transition-colors cursor-pointer"
                >
                  <UserCheck className="w-[0.9em] h-[0.9em]" />
                </button>
              </AppTooltip>
            )}
            <AppTooltip content={t('household.children.removeTooltip')}>
              <button
                type="button"
                onClick={(e) => {
                  e.stopPropagation()
                  onRemove()
                }}
                aria-label={t('household.children.removeTooltip')}
                className="p-[0.3125rem] rounded-sm text-foreground-muted hover:text-status-danger hover:bg-status-danger-soft transition-colors cursor-pointer"
              >
                <Trash2 className="w-[0.9em] h-[0.9em]" />
              </button>
            </AppTooltip>
            <ChevronRight className="w-[1em] h-[1em] ml-[0.125rem] text-accent transition-transform group-hover:translate-x-[0.125rem]" />
          </div>
        </div>
      </div>
    )
  },
)

ChildCard.displayName = 'ChildCard'
