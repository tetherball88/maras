import React from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { confirmRemoveRelationship } from '../../store/useModalStore'
import { RelationshipStatus } from '../../types'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { StatusBadge, getStatusLabel, StatusIcon } from '../shared/StatusBadge'
import { AmberRule } from '../shared/AmberRule'
import { RadialGauge } from '../shared/RadialGauge'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { formatRelationshipDate, getLatestStatusRecord } from '../../utils/dateUtils'
import { AppTooltip } from '../shared/AppTooltip'
import { ScrollArea } from '@/components/ui/scroll-area'
import { GitFork, Calendar, Baby, Trash2 } from 'lucide-react'
import { resolveIsFemale, getChildGenderNouns } from '../../utils/childUtils'
import { useTranslation } from '../../i18n'

export const NpcRelationshipDetails: React.FC = () => {
  const { t, tp } = useTranslation()
  const selectedId = useMarasStore((s) => s.selectedNpcRelationsId)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)
  const relationships = useMarasStore((s) => s.relationships)
  const children = useMarasStore((s) => s.children)
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const affectionData = useMarasStore((s) => s.affectionData)
  const currentGameDay = useMarasStore((s) => s.currentGameDay)
  const removeRelationship = useMarasStore((s) => s.removeRelationship)

  if (!selectedId) {
    return (
      <div className="flex-1 obs-plate flex items-center justify-center p-[2rem] text-center text-foreground-muted">
        <div className="flex flex-col items-center gap-[0.625rem]">
          <span className="medallion w-[3rem] h-[3rem]">
            <GitFork className="w-[1.25rem] h-[1.25rem] text-accent" />
          </span>
          <span className="text-xs">{t('npcRelations.details.emptyPrompt')}</span>
        </div>
      </div>
    )
  }

  const playerDisplayName = npcProfiles.get(PLAYER_FORM_ID)?.name || t('shared.playerFallback')
  const selectedNpc =
    selectedId === PLAYER_FORM_ID
      ? npcProfiles.get(PLAYER_FORM_ID) || {
          formId: PLAYER_FORM_ID,
          name: playerDisplayName,
          race: npcProfiles.get(PLAYER_FORM_ID)?.race || 'Nord',
          gender: npcProfiles.get(PLAYER_FORM_ID)?.gender || 'female',
          isChild: false,
        }
      : npcProfiles.get(selectedId)

  const childRel = children.get(selectedId)
  const isChild = !!(selectedNpc?.isChild || childRel)
  const isFemale = resolveIsFemale(childRel, selectedNpc)
  const { sonOrDaughter } = getChildGenderNouns(isFemale)

  const rels = relationships.filter((r) => r.actorA === selectedId || r.actorB === selectedId)

  const getName = (id: string) => {
    if (id === PLAYER_FORM_ID) return playerDisplayName
    return npcProfiles.get(id)?.name || t('shared.unknownNpc')
  }

  const getRace = (id: string) => {
    if (id === PLAYER_FORM_ID) return npcProfiles.get(PLAYER_FORM_ID)?.race || 'Nord'
    return npcProfiles.get(id)?.race || t('shared.unknown')
  }

  const statusOrder = [
    RelationshipStatus.Married,
    RelationshipStatus.Lover,
    RelationshipStatus.Dating,
    RelationshipStatus.Engaged,
    RelationshipStatus.Divorced,
    RelationshipStatus.Jilted,
    RelationshipStatus.ExDating,
    RelationshipStatus.ExLover,
    RelationshipStatus.Candidate,
  ]

  return (
    <div className="flex-1 flex flex-col h-full min-h-0 overflow-hidden">
      {/* Header */}
      <header className="pb-[0.75rem] border-b border-border-divider flex items-center justify-between gap-[0.75rem] shrink-0">
        <div className="min-w-0">
          <div className="flex items-center gap-[0.5rem] flex-wrap">
            <h2 className="rpg-title text-base text-accent-bright truncate">{selectedNpc?.name}</h2>
            <TechnicalBadge
              formId={selectedNpc?.formId}
              pluginName={'pluginName' in (selectedNpc || {}) ? (selectedNpc as any).pluginName : undefined}
            />
          </div>
          <div className="text-xs text-foreground-secondary mt-[0.125rem]">
            {selectedNpc?.race} ·{' '}
            {isChild
              ? t('npcRelations.details.householdDependent', { noun: sonOrDaughter })
              : tp('npcRelations.details.trackedPairs', rels.length)}
          </div>
        </div>

        <AppTooltip
          content={t('npcRelations.details.viewFullPageTooltip', {
            name: selectedNpc?.name || selectedId,
          })}
        >
          <button
            type="button"
            onClick={() => openNpcDetail(selectedId)}
            className="px-[0.75rem] py-[0.375rem] rounded-sm text-xs font-semibold bg-accent text-foreground-onAccent hover:bg-accent-bright border border-border-accent shadow-glow transition-colors cursor-pointer shrink-0"
          >
            {t('npcRelations.details.viewFullPage')}
          </button>
        </AppTooltip>
      </header>

      {/* Relationship Grouped List */}
      <ScrollArea className="flex-1 min-h-0 pt-[0.875rem] pr-[0.375rem]">
        <div className="space-y-[1rem] pb-[1rem]">
          {isChild ? (
            <div className="obs-plate flex flex-col items-center justify-center py-[3rem] px-[1.5rem] text-center space-y-[0.75rem]">
              <span className="medallion medallion-glow w-[3.5rem] h-[3.5rem] border-status-rose/45">
                <Baby className="w-[1.5rem] h-[1.5rem] text-status-rose" />
              </span>
              <div className="text-sm font-bold text-foreground-primary">
                {t('npcRelations.details.householdDependent', { noun: sonOrDaughter })}
              </div>
              <div className="text-xs text-foreground-secondary max-w-[26rem]">
                {t('npcRelations.details.childDependentDesc', {
                  name: selectedNpc?.name || t('shared.npcWithId', { id: selectedId }),
                  nounLower: sonOrDaughter.toLowerCase(),
                })}
              </div>
              <button
                type="button"
                onClick={() => openNpcDetail(selectedId)}
                className="px-[0.875rem] py-[0.4375rem] text-xs font-semibold bg-accent text-foreground-onAccent hover:bg-accent-bright rounded-sm shadow-glow transition-colors cursor-pointer"
              >
                {t('npcRelations.details.viewChildProfile', { noun: sonOrDaughter })}
              </button>
            </div>
          ) : rels.length === 0 ? (
            <div className="obs-plate text-center py-[3rem] text-foreground-muted text-xs italic">
              {t('npcRelations.details.noRelationshipsForNpc', {
                name: selectedNpc?.name || t('shared.npcWithId', { id: selectedId }),
              })}
            </div>
          ) : (
            statusOrder.map((status) => {
              const groupRels = rels.filter((r) => r.status === status)
              if (groupRels.length === 0) return null

              return (
                <section key={status} className="space-y-[0.5rem]">
                  <div className="flex items-center gap-[0.4375rem]">
                    <StatusIcon status={status} size="1.375rem" showTooltip={false} />
                    <span className="rpg-title text-xs text-accent-bright">
                      {getStatusLabel(status)} ({groupRels.length})
                    </span>
                  </div>
                  <AmberRule variant="left" />

                  <div className="space-y-[0.5rem]">
                    {groupRels.map((r, idx) => {
                      const otherId = r.actorA === selectedId ? r.actorB : r.actorA
                      const otherName = getName(otherId)
                      const otherRace = getRace(otherId)
                      const isPlayerInvolved =
                        selectedId === PLAYER_FORM_ID || otherId === PLAYER_FORM_ID
                      const npcTargetId = selectedId === PLAYER_FORM_ID ? otherId : selectedId
                      const affection = affectionData.get(npcTargetId)?.permanent ?? 0
                      const hasAffectionStatus =
                        isPlayerInvolved &&
                        (r.status === RelationshipStatus.Married ||
                          r.status === RelationshipStatus.Engaged ||
                          r.status === RelationshipStatus.Dating ||
                          r.status === RelationshipStatus.Lover)
                      const lastRec = getLatestStatusRecord(r)

                      return (
                        <AppTooltip
                          key={idx}
                          content={t('npcRelations.details.clickToViewTooltip', { name: otherName })}
                        >
                          <div
                            onClick={() => openNpcDetail(otherId)}
                            className="obs-plate obs-plate-interactive p-[0.75rem] flex items-center justify-between gap-[0.75rem]"
                          >
                          <div className="flex items-center gap-[0.75rem] min-w-0 flex-1">
                            <StatusIcon status={r.status} size="2.25rem" />
                            <div className="min-w-0">
                              <div className="text-sm font-bold text-foreground-primary truncate">
                                {otherName}
                              </div>
                              <div className="text-xs text-foreground-muted flex items-center gap-[0.375rem] flex-wrap">
                                <span>{otherRace}</span>
                                {lastRec && (
                                  <>
                                    <span>·</span>
                                    <span className="inline-flex items-center gap-[0.2rem]">
                                      <Calendar className="w-[0.85em] h-[0.85em]" />
                                      {formatRelationshipDate(
                                        lastRec.timestamp,
                                        getStatusLabel(lastRec.toStatus),
                                        currentGameDay,
                                      )}
                                    </span>
                                  </>
                                )}
                              </div>
                            </div>
                          </div>

                          <div className="flex items-center gap-[0.5rem] shrink-0">
                            {hasAffectionStatus ? (
                              <RadialGauge value={affection} sizeRem={2.75} tone="affection" />
                            ) : (
                              <StatusBadge status={r.status} showLabel />
                            )}
                            <AppTooltip content={t('npcRelations.details.removeTooltip')}>
                              <button
                                type="button"
                                onClick={(e) => {
                                  e.stopPropagation()
                                  confirmRemoveRelationship(
                                    selectedNpc?.name ||
                                      t('shared.npcWithId', { id: selectedId }),
                                    otherName,
                                    () => removeRelationship(selectedId, otherId),
                                  )
                                }}
                                className="p-[0.3125rem] rounded-sm text-foreground-muted hover:text-status-danger hover:bg-status-danger-soft transition-colors cursor-pointer"
                              >
                                <Trash2 className="w-[0.95em] h-[0.95em]" />
                              </button>
                            </AppTooltip>
                          </div>
                        </div>
                        </AppTooltip>
                      )
                    })}
                  </div>
                </section>
              )
            })
          )}
        </div>
      </ScrollArea>
    </div>
  )
}
