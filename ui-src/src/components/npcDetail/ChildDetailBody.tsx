import React from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { useTranslation } from '../../i18n'
import {
  ChildProfileResidenceSection,
  ChildGuardiansSection,
  AiPackageSection,
} from './sections'

interface ChildDetailBodyProps {
  npcId: string
  displayName: string
  displayRace: string
  isPlayerChild?: boolean
  activeTab?: 'primary' | 'technical'
}

export const ChildDetailBody: React.FC<ChildDetailBodyProps> = ({
  npcId,
  displayName,
  displayRace,
  isPlayerChild,
  activeTab = 'primary',
}) => {
  const { t } = useTranslation()
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const children = useMarasStore((s) => s.children)

  const npc = npcProfiles.get(npcId)
  const childRecord = children.get(npcId)
  const hasRefID = childRecord?.hasRefID ?? npc?.hasRefID ?? !npcId.startsWith('FF7')

  if (activeTab === 'technical') {
    return (
      <div className="space-y-[1rem] pb-[1rem]">
        {hasRefID && <AiPackageSection npcId={npcId} />}
        <div className="obs-plate p-[0.875rem] space-y-[0.5rem]">
          <div className="rpg-label">{t('npcDetail.technical.formInfoTitle')}</div>
          <TechnicalBadge formId={npcId} pluginName={npc?.pluginName} forceShow />
        </div>
      </div>
    )
  }

  return (
    <div className="space-y-[1rem] pb-[1rem]">
      <ChildProfileResidenceSection
        npcId={npcId}
        displayName={displayName}
        displayRace={displayRace}
        isPlayerChild={isPlayerChild}
      />
      <ChildGuardiansSection npcId={npcId} />
    </div>
  )
}
