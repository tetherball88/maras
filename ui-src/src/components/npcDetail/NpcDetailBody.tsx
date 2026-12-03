import React from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { categorizePartners } from '../../utils/partnerCategories'
import { isActorChild } from '../../utils/childUtils'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { useTranslation } from '../../i18n'
import {
  ProfileCharacteristicsSection,
  AiPackageSection,
  NpcCompatibilitySection,
  HouseholdChildrenSection,
  TrackedRelationshipsSection,
} from './sections'

interface NpcDetailBodyProps {
  npcId: string
  activeTab?: 'primary' | 'family' | 'technical'
}

export const NpcDetailBody: React.FC<NpcDetailBodyProps> = ({
  npcId,
  activeTab = 'primary',
}) => {
  const { t } = useTranslation()
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const relationships = useMarasStore((s) => s.relationships)
  const cheatingRecords = useMarasStore((s) => s.cheatingRecords)
  const children = useMarasStore((s) => s.children)
  const settings = useMarasStore((s) => s.settings)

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
            <TechnicalBadge formId={npcId} pluginName={npc?.pluginName} forceShow />
          </div>
        </div>
      </div>
    )
  }

  return (
    <div className="space-y-[1rem] pb-[1rem]">
      <ProfileCharacteristicsSection npcId={npcId} />
      {hasRelationships && <TrackedRelationshipsSection npcId={npcId} />}
    </div>
  )
}
