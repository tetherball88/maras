import React from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import {
  AffectionRatingSection,
  SpouseHierarchySection,
  SpouseHousingSection,
  ProfileCharacteristicsSection,
  AiPackageSection,
  NpcCompatibilitySection,
  HouseholdChildrenSection,
  TrackedRelationshipsSection,
} from './sections'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { areSameFormId } from '../../utils/statusAvailability'
import { isActorChild } from '../../utils/childUtils'
import { RelationshipStatus } from '../../types'
import { categorizePartners } from '../../utils/partnerCategories'
import { useTranslation } from '../../i18n'

interface SpouseDetailBodyProps {
  npcId: string
  activeTab?: 'primary' | 'family' | 'technical'
}

export const SpouseDetailBody: React.FC<SpouseDetailBodyProps> = ({
  npcId,
  activeTab = 'primary',
}) => {
  const { t } = useTranslation()
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const relationships = useMarasStore((s) => s.relationships)
  const cheatingRecords = useMarasStore((s) => s.cheatingRecords)
  const children = useMarasStore((s) => s.children)
  const settings = useMarasStore((s) => s.settings)

  const relWithPlayer = relationships.find(
    (r) =>
      (areSameFormId(r.actorA, PLAYER_FORM_ID) && areSameFormId(r.actorB, npcId)) ||
      (areSameFormId(r.actorB, PLAYER_FORM_ID) && areSameFormId(r.actorA, npcId)),
  )
  const isMarried = relWithPlayer?.status === RelationshipStatus.Married

  const npc = npcProfiles.get(npcId)
  const categorized = npc
    ? categorizePartners(npcId, relationships, cheatingRecords, settings.enablePolygamy)
    : null

  const hasChildren = Array.from(children.values()).some((c) => isActorChild(c, npcId))
  const hasRelationships = Boolean(
    categorized &&
      (categorized.primary.length > 0 ||
        categorized.openRelationship.length > 0 ||
        categorized.lovers.length > 0 ||
        categorized.cheating.length > 0 ||
        categorized.candidate.length > 0 ||
        categorized.former.length > 0),
  )

  if (activeTab === 'family') {
    return (
      <div className="space-y-[1rem] pb-[1rem]">
        {isMarried && <SpouseHousingSection npcId={npcId} />}
        {hasChildren && hasRelationships ? (
          <div className="cq-grid-2-wide items-start">
            <HouseholdChildrenSection npcId={npcId} className="h-full" />
            <TrackedRelationshipsSection npcId={npcId} className="h-full" />
          </div>
        ) : (
          <>
            {hasChildren && <HouseholdChildrenSection npcId={npcId} />}
            {hasRelationships && <TrackedRelationshipsSection npcId={npcId} />}
          </>
        )}
      </div>
    )
  }

  if (activeTab === 'technical') {
    return (
      <div className="space-y-[1rem] pb-[1rem]">
        <NpcCompatibilitySection npcId={npcId} />
        <div className="cq-grid-2 items-stretch">
          <AiPackageSection npcId={npcId} className="h-full" />
          <div className="obs-plate p-[0.875rem] space-y-[0.5rem]">
            <div className="rpg-label">{t('npcDetail.technical.formInfoTitle')}</div>
            <div className="flex flex-wrap gap-[0.5rem] items-center">
              <TechnicalBadge formId={npcId} pluginName={npc?.pluginName} forceShow />
            </div>
          </div>
        </div>
      </div>
    )
  }

  return (
    <div className="space-y-[1rem] pb-[1rem]">
      <ProfileCharacteristicsSection npcId={npcId} />
      <div className={isMarried ? 'cq-grid-2 items-stretch' : 'space-y-[1rem]'}>
        <AffectionRatingSection npcId={npcId} className="h-full" />
        {isMarried && <SpouseHierarchySection npcId={npcId} className="h-full" />}
      </div>
    </div>
  )
}
