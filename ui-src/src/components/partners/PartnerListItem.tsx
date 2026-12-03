import React from 'react'
import { NPCProfile, RelationshipStatus } from '../../types'
import { AffectionBar } from '../shared/AffectionBar'
import { RadialGauge } from '../shared/RadialGauge'
import { StatusIcon, getStatusIconUrl, getStatusLabel } from '../shared/StatusBadge'
import { NpcTraitBadges } from '../shared/TraitIcons'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { AppTooltip } from '../shared/AppTooltip'
import {
  AlertTriangle,
  Baby,
  ChevronRight,
  Clock,
  Home,
  MapPin,
  Navigation,
  Trash2,
  UserCheck,
} from 'lucide-react'
import { useTranslation } from '../../i18n'

export interface PartnerListItemProps {
  npc: NPCProfile
  status: RelationshipStatus
  isOpen?: boolean
  affection: number
  daysSinceLastInteraction?: number
  spouseRank?: 1 | 2 | 3
  sharedChildrenCount?: number
  hasExpectingChild?: boolean
  hasCheated?: boolean
  isAffairPartner?: boolean
  scheduleMode?: 'stay_at_home' | 'commute_off_work' | 'original_routine'
  currentOutingPlace?: string
  activeBuffName?: string
  activeBuffIcon?: string
  viewMode: 'grid' | 'list'
  isSelected: boolean
  onClick: () => void
  onTeleportTo?: () => void
  onSummon?: () => void
  onRemove?: (e: React.MouseEvent) => void
}

const RANK_ROMAN: Record<1 | 2 | 3, string> = {
  1: 'I',
  2: 'II',
  3: 'III',
}

function getStatusAccentClass(status: RelationshipStatus): string {
  switch (status) {
    case RelationshipStatus.Married:
      return 'text-accent-bright'
    case RelationshipStatus.Engaged:
      return 'text-accent'
    case RelationshipStatus.Dating:
      return 'text-status-success'
    case RelationshipStatus.Lover:
      return 'text-status-rose'
    default:
      return 'text-foreground-muted'
  }
}

export const PartnerListItem: React.FC<PartnerListItemProps> = React.memo(
  ({
    npc,
    status,
    isOpen = false,
    affection,
    daysSinceLastInteraction,
    spouseRank,
    sharedChildrenCount = 0,
    hasExpectingChild = false,
    hasCheated = false,
    isAffairPartner = false,
    scheduleMode,
    currentOutingPlace,
    activeBuffName,
    activeBuffIcon,
    viewMode,
    isSelected,
    onClick,
    onTeleportTo,
    onSummon,
    onRemove,
  }) => {
    const { t, tp } = useTranslation()

    const isActiveRomance =
      status === RelationshipStatus.Married ||
      status === RelationshipStatus.Engaged ||
      status === RelationshipStatus.Dating ||
      status === RelationshipStatus.Lover
    const isHero = status === RelationshipStatus.Married
    const isLowAffection = isActiveRomance && affection < 35

    const homeLabel = npc.currentHome || npc.originalHome || t('shared.noHomeSet')
    const statusLabel = getStatusLabel(status)

    const rankTooltip = spouseRank
      ? t('partners.rankBadgeTooltip', {
          rank: t(
            spouseRank === 1
              ? 'overview.hierarchy.rank1'
              : spouseRank === 2
                ? 'overview.hierarchy.rank2'
                : 'overview.hierarchy.rank3',
          ),
        })
      : undefined

    const scheduleLabel =
      isHero && npc.currentHome && !currentOutingPlace && scheduleMode
        ? scheduleMode === 'commute_off_work'
          ? t('properties.schedule.commute')
          : scheduleMode === 'original_routine'
            ? t('properties.schedule.original')
            : t('properties.schedule.stay')
        : null

    const lastSeenLabel =
      isActiveRomance && daysSinceLastInteraction !== undefined
        ? daysSinceLastInteraction <= 0
          ? t('partners.lastSeenToday')
          : tp('partners.lastSeenDays', Math.floor(daysSinceLastInteraction))
        : null

    const hasContextChips = Boolean(
      currentOutingPlace ||
        scheduleLabel ||
        sharedChildrenCount > 0 ||
        hasExpectingChild ||
        (isOpen && isActiveRomance) ||
        hasCheated ||
        isAffairPartner ||
        isLowAffection ||
        lastSeenLabel,
    )

    if (viewMode === 'list') {
      return (
        <div
          onClick={onClick}
          className={`flex items-center justify-between gap-[0.625rem] px-[0.75rem] py-[0.5625rem] cursor-pointer ${
            isHero
              ? isSelected
                ? 'obs-plate-hero border-border-accent'
                : 'obs-plate-hero'
              : isSelected
                ? 'obs-plate border-border-accent bg-accent-soft'
                : 'obs-plate obs-plate-interactive'
          }`}
        >
          <div className="flex items-center gap-[0.625rem] flex-1 min-w-0">
            <StatusIcon status={status} size="2rem" />

            <div className="flex-1 min-w-0">
              <div className="flex items-center gap-[0.375rem] flex-wrap">
                {spouseRank && rankTooltip && (
                  <AppTooltip content={rankTooltip}>
                    <span className="inline-flex items-center justify-center min-w-[1.35rem] h-[1.25rem] px-[0.25rem] rounded-sm bg-accent-soft border border-border-accent text-accent-bright rpg-title text-[0.625rem] shrink-0">
                      {RANK_ROMAN[spouseRank]}
                    </span>
                  </AppTooltip>
                )}
                <span className="text-sm font-bold text-foreground-primary truncate">
                  {npc.name}
                </span>
                <span className="text-xs text-foreground-secondary">{npc.race}</span>
                {isOpen && isActiveRomance && (
                  <span className="text-[0.6rem] uppercase tracking-wider font-semibold px-[0.3125rem] py-[0.0625rem] rounded-sm bg-accent-soft text-accent-bright border border-border-subtle">
                    {t('npcDetail.partnerGroup.openBadge')}
                  </span>
                )}
                {hasCheated && (
                  <span className="text-[0.6rem] uppercase tracking-wider font-semibold px-[0.3125rem] py-[0.0625rem] rounded-sm bg-status-danger-soft text-status-danger border border-status-danger/40">
                    {t('npcDetail.shell.badgeCheated')}
                  </span>
                )}
                {isAffairPartner && (
                  <span className="text-[0.6rem] uppercase tracking-wider font-semibold px-[0.3125rem] py-[0.0625rem] rounded-sm bg-status-rose-soft text-status-rose border border-status-rose/40">
                    {t('npcDetail.shell.badgeAffairPartner')}
                  </span>
                )}
                <TechnicalBadge formId={npc.formId} pluginName={npc.pluginName} />
              </div>

              <div className="flex items-center gap-[0.5rem] text-xs text-foreground-muted mt-[0.125rem] flex-wrap">
                <span className="inline-flex items-center gap-[0.25rem] truncate max-w-[14rem]">
                  <Home className="w-[0.8em] h-[0.8em] text-accent shrink-0" />
                  <span className="truncate">{homeLabel}</span>
                </span>
                {sharedChildrenCount > 0 && (
                  <span className="inline-flex items-center gap-[0.2rem] text-foreground-secondary">
                    <Baby className="w-[0.8em] h-[0.8em] text-status-rose shrink-0" />
                    <span>{tp('partners.sharedChildren', sharedChildrenCount)}</span>
                  </span>
                )}
                {currentOutingPlace && (
                  <span className="inline-flex items-center gap-[0.2rem] text-accent-bright truncate max-w-[12rem]">
                    <MapPin className="w-[0.8em] h-[0.8em] shrink-0" />
                    <span className="truncate">
                      {t('properties.tenants.outingBadge', { place: currentOutingPlace })}
                    </span>
                  </span>
                )}
                <NpcTraitBadges npc={npc} size="sm" showIconOnly />
              </div>
            </div>
          </div>

          <div className="flex items-center gap-[0.4375rem] shrink-0">
            {activeBuffIcon && activeBuffName && (
              <AppTooltip content={t('partners.blessingTooltip', { name: activeBuffName })}>
                <span className="medallion w-[1.625rem] h-[1.625rem] cq-hide-compact">
                  <img
                    src={activeBuffIcon}
                    alt={activeBuffName}
                    className="w-[1.25rem] h-[1.25rem] object-contain maras-icon-blend"
                  />
                </span>
              </AppTooltip>
            )}

            {isActiveRomance && (
              <div className="w-[5.75rem] cq-hide-compact">
                <AffectionBar value={affection} size="sm" />
              </div>
            )}

            {onTeleportTo && (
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

            {onSummon && (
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

            {onRemove && status !== RelationshipStatus.Candidate && (
              <AppTooltip content={t('partners.removeRecordTooltip')}>
                <button
                  type="button"
                  onClick={(e) => {
                    e.stopPropagation()
                    onRemove(e)
                  }}
                  aria-label={t('partners.removeRecordTooltip')}
                  className="p-[0.3125rem] rounded-sm text-foreground-muted hover:text-status-danger hover:bg-status-danger-soft transition-colors cursor-pointer"
                >
                  <Trash2 className="w-[0.9em] h-[0.9em]" />
                </button>
              </AppTooltip>
            )}

            <ChevronRight
              className={`w-[1em] h-[1em] ${
                isSelected || isHero ? 'text-accent' : 'text-foreground-muted'
              }`}
            />
          </div>
        </div>
      )
    }

    // Grid Mode: Character Roster Card
    return (
      <div
        onClick={onClick}
        className={`flex flex-col justify-between gap-[0.625rem] p-[0.875rem] h-full cursor-pointer group ${
          isHero
            ? isSelected
              ? 'obs-plate-hero border-border-accent'
              : 'obs-plate-hero'
            : isSelected
              ? 'obs-plate border-border-accent bg-accent-soft'
              : 'obs-plate obs-plate-interactive'
        }`}
      >
        <div className="space-y-[0.5625rem]">
          {/* Top Identity Row */}
          <div className="flex items-start gap-[0.75rem]">
            <div className="shrink-0">
              {isActiveRomance ? (
                <RadialGauge
                  value={affection}
                  sizeRem={isHero ? 3.5 : 3.15}
                  iconUrl={getStatusIconUrl(status)}
                  iconAlt={npc.name}
                  tone="affection"
                />
              ) : (
                <span className="medallion w-[3rem] h-[3rem]">
                  <StatusIcon status={status} size="2.125rem" showTooltip={false} />
                </span>
              )}
            </div>

            <div className="flex-1 min-w-0">
              <div className="flex items-start justify-between gap-[0.375rem]">
                <div className="min-w-0">
                  <div className="text-sm font-bold text-foreground-primary truncate group-hover:text-accent-bright transition-colors">
                    {npc.name}
                  </div>
                  <div className="flex items-center gap-[0.3125rem] text-xs mt-[0.0625rem] flex-wrap">
                    <span className="text-foreground-secondary">{npc.race}</span>
                    <span className="text-foreground-muted">·</span>
                    <span className={`font-semibold ${getStatusAccentClass(status)}`}>
                      {statusLabel}
                    </span>
                  </div>
                </div>

                {/* Top-right Crest & Blessing */}
                <div className="flex items-center gap-[0.25rem] shrink-0">
                  {spouseRank && rankTooltip && (
                    <AppTooltip content={rankTooltip}>
                      <span className="inline-flex items-center justify-center min-w-[1.5rem] h-[1.5rem] px-[0.3125rem] rounded-sm bg-accent-soft border border-border-accent text-accent-bright rpg-title text-[0.6875rem] shadow-glow">
                        {RANK_ROMAN[spouseRank]}
                      </span>
                    </AppTooltip>
                  )}
                  {activeBuffIcon && activeBuffName && (
                    <AppTooltip content={t('partners.blessingTooltip', { name: activeBuffName })}>
                      <span className="medallion w-[1.75rem] h-[1.75rem]">
                        <img
                          src={activeBuffIcon}
                          alt={activeBuffName}
                          className="w-[1.35rem] h-[1.35rem] object-contain maras-icon-blend"
                        />
                      </span>
                    </AppTooltip>
                  )}
                </div>
              </div>

              <div className="flex items-center gap-[0.3125rem] text-xs text-foreground-muted mt-[0.3125rem] min-w-0">
                <Home className="w-[0.85em] h-[0.85em] text-accent shrink-0" />
                <AppTooltip content={homeLabel}>
                  <span className="truncate">{homeLabel}</span>
                </AppTooltip>
              </div>

              <TechnicalBadge formId={npc.formId} pluginName={npc.pluginName} className="mt-[0.25rem]" />
            </div>
          </div>

          {/* Live Status & Family Telemetry Chips */}
          {hasContextChips && (
            <div className="flex items-center flex-wrap gap-[0.3125rem]">
              {currentOutingPlace && (
                <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.125rem] rounded-sm text-[0.65rem] font-semibold bg-accent-soft text-accent-bright border border-border-strong max-w-full">
                  <MapPin className="w-[0.85em] h-[0.85em] shrink-0" />
                  <span className="truncate">
                    {t('properties.tenants.outingBadge', { place: currentOutingPlace })}
                  </span>
                </span>
              )}

              {scheduleLabel && (
                <span className="inline-flex items-center px-[0.4375rem] py-[0.125rem] rounded-sm text-[0.65rem] font-medium bg-panel-inset text-foreground-secondary border border-border-divider">
                  {scheduleLabel}
                </span>
              )}

              {sharedChildrenCount > 0 && (
                <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.125rem] rounded-sm text-[0.65rem] font-semibold bg-status-rose-soft text-status-rose border border-status-rose/35">
                  <Baby className="w-[0.85em] h-[0.85em] shrink-0" />
                  <span>{tp('partners.sharedChildren', sharedChildrenCount)}</span>
                </span>
              )}

              {hasExpectingChild && (
                <span className="inline-flex items-center px-[0.4375rem] py-[0.125rem] rounded-sm text-[0.65rem] font-semibold bg-status-rose-soft text-status-rose border border-status-rose/45">
                  {t('partners.expectingBadge')}
                </span>
              )}

              {isOpen && isActiveRomance && (
                <span className="inline-flex items-center px-[0.4375rem] py-[0.125rem] rounded-sm text-[0.65rem] font-semibold bg-accent-soft text-accent-bright border border-border-subtle">
                  {t('npcDetail.partnerGroup.openBadge')}
                </span>
              )}

              {hasCheated && (
                <span className="inline-flex items-center px-[0.4375rem] py-[0.125rem] rounded-sm text-[0.65rem] font-semibold bg-status-danger-soft text-status-danger border border-status-danger/40">
                  {t('npcDetail.shell.badgeCheated')}
                </span>
              )}

              {isAffairPartner && (
                <span className="inline-flex items-center px-[0.4375rem] py-[0.125rem] rounded-sm text-[0.65rem] font-semibold bg-status-rose-soft text-status-rose border border-status-rose/40">
                  {t('npcDetail.shell.badgeAffairPartner')}
                </span>
              )}

              {isLowAffection && (
                <AppTooltip content={t('partners.lowAffectionTooltip')}>
                  <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.125rem] rounded-sm text-[0.65rem] font-semibold bg-status-warning-soft text-status-warning border border-status-warning/40">
                    <AlertTriangle className="w-[0.85em] h-[0.85em] shrink-0" />
                    <span className="rpg-num">{Math.round(affection)}%</span>
                  </span>
                </AppTooltip>
              )}

              {!isLowAffection && lastSeenLabel && (
                <span className="inline-flex items-center gap-[0.2rem] px-[0.4375rem] py-[0.125rem] rounded-sm text-[0.65rem] text-foreground-muted bg-panel-inset border border-border-divider/80">
                  <Clock className="w-[0.8em] h-[0.8em] shrink-0" />
                  <span>{lastSeenLabel}</span>
                </span>
              )}
            </div>
          )}
        </div>

        {/* Bottom Traits & Quick Actions Footer */}
        <div className="flex items-center justify-between gap-[0.5rem] pt-[0.5rem] border-t border-border-divider/70">
          <NpcTraitBadges npc={npc} size="sm" showIconOnly />

          <div className="flex items-center gap-[0.1875rem] shrink-0">
            {onTeleportTo && (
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

            {onSummon && (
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

            {onRemove && status !== RelationshipStatus.Candidate && (
              <AppTooltip content={t('partners.removeRecordTooltip')}>
                <button
                  type="button"
                  onClick={(e) => {
                    e.stopPropagation()
                    onRemove(e)
                  }}
                  aria-label={t('partners.removeRecordTooltip')}
                  className="p-[0.3125rem] rounded-sm text-foreground-muted hover:text-status-danger hover:bg-status-danger-soft transition-colors cursor-pointer"
                >
                  <Trash2 className="w-[0.9em] h-[0.9em]" />
                </button>
              </AppTooltip>
            )}

            <ChevronRight
              className={`w-[1em] h-[1em] ml-[0.125rem] transition-transform group-hover:translate-x-[0.125rem] ${
                isSelected || isHero ? 'text-accent' : 'text-foreground-muted'
              }`}
            />
          </div>
        </div>
      </div>
    )
  },
)

PartnerListItem.displayName = 'PartnerListItem'
