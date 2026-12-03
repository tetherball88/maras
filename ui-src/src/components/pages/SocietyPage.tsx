import React, { useState } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { useWindowLayout } from '../layout/WindowLayoutContext'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { FullActivityFeed } from '../overview/FullActivityFeed'
import { NpcAllPairsList } from '../npcRelations/NpcAllPairsList'
import { NpcSelectorList } from '../npcRelations/NpcSelectorList'
import { NpcRelationshipDetails } from '../npcRelations/NpcRelationshipDetails'
import { Users, GitFork } from 'lucide-react'
import { useTranslation } from '../../i18n'

export const SocietyPage: React.FC = () => {
  const { t } = useTranslation()
  const { isNarrow } = useWindowLayout()
  const activeSubSection = useMarasStore((s) => s.activeSubSection)
  const selectedNpcId = useMarasStore((s) => s.selectedNpcRelationsId)
  const npcProfiles = useMarasStore((s) => s.npcProfiles)

  const [narrowPane, setNarrowPane] = useState<'list' | 'detail'>('list')

  if (activeSubSection === 'activity') {
    return <FullActivityFeed />
  }

  if (activeSubSection === 'browse') {
    const selectedName =
      selectedNpcId === PLAYER_FORM_ID
        ? npcProfiles.get(PLAYER_FORM_ID)?.name || t('shared.playerFallback')
        : selectedNpcId
          ? npcProfiles.get(selectedNpcId)?.name || selectedNpcId
          : t('shared.detailsLabel')

    if (isNarrow) {
      return (
        <div className="flex flex-col h-full min-h-0 gap-[0.625rem] overflow-hidden">
          <div className="grid grid-cols-2 gap-[0.375rem] shrink-0">
            <button
              type="button"
              onClick={() => setNarrowPane('list')}
              className={`px-[0.625rem] py-[0.4375rem] rounded-sm border text-xs font-semibold inline-flex items-center justify-center gap-[0.375rem] cursor-pointer transition-colors ${
                narrowPane === 'list'
                  ? 'bg-accent-soft text-accent-bright border-border-strong shadow-glow'
                  : 'bg-panel text-foreground-secondary border-border-divider hover:border-border-accent'
              }`}
            >
              <Users className="w-[0.95em] h-[0.95em] shrink-0" />
              <span className="truncate">{t('layout.subNav.society.people')}</span>
            </button>
            <button
              type="button"
              onClick={() => setNarrowPane('detail')}
              className={`px-[0.625rem] py-[0.4375rem] rounded-sm border text-xs font-semibold inline-flex items-center justify-center gap-[0.375rem] cursor-pointer transition-colors ${
                narrowPane === 'detail'
                  ? 'bg-accent-soft text-accent-bright border-border-strong shadow-glow'
                  : 'bg-panel text-foreground-secondary border-border-divider hover:border-border-accent'
              }`}
            >
              <GitFork className="w-[0.95em] h-[0.95em] shrink-0" />
              <span className="truncate">{selectedName}</span>
            </button>
          </div>

          <div className="flex-1 min-h-0 flex flex-col overflow-hidden">
            {narrowPane === 'list' ? (
              <NpcSelectorList fullHeight onSelectNpc={() => setNarrowPane('detail')} />
            ) : (
              <NpcRelationshipDetails />
            )}
          </div>
        </div>
      )
    }

    return (
      <div className="cq-master-detail">
        <NpcSelectorList />
        <NpcRelationshipDetails />
      </div>
    )
  }

  return <NpcAllPairsList />
}
