import React from 'react'
import { ChildDetailBody } from './ChildDetailBody'
import { ChildCritterPetSection } from './sections/ChildCritterPetSection'

interface PlayerChildDetailBodyProps {
  npcId: string
  displayName: string
  displayRace: string
  activeTab?: 'primary' | 'pets' | 'technical'
}

export const PlayerChildDetailBody: React.FC<PlayerChildDetailBodyProps> = ({
  npcId,
  displayName,
  displayRace,
  activeTab = 'primary',
}) => {
  if (activeTab === 'pets') {
    return (
      <div className="space-y-[1rem] pb-[1rem]">
        <ChildCritterPetSection npcId={npcId} />
      </div>
    )
  }

  return (
    <ChildDetailBody
      npcId={npcId}
      displayName={displayName}
      displayRace={displayRace}
      isPlayerChild={true}
      activeTab={activeTab === 'technical' ? 'technical' : 'primary'}
    />
  )
}
