import React, { useState } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { SearchInput } from '../shared/SearchInput'
import { NpcTraitBadges } from '../shared/TraitIcons'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { VirtualList } from '../shared/VirtualList'
import { Crown, User } from 'lucide-react'
import { useTranslation } from '../../i18n'

interface NpcSelectorListProps {
  fullHeight?: boolean
  onSelectNpc?: (formId: string) => void
}

export const NpcSelectorList: React.FC<NpcSelectorListProps> = ({
  fullHeight = false,
  onSelectNpc,
}) => {
  const { t } = useTranslation()
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const relationships = useMarasStore((s) => s.relationships)
  const selectedId = useMarasStore((s) => s.selectedNpcRelationsId)
  const setSelectedId = useMarasStore((s) => s.setSelectedNpcRelationsId)

  const [search, setSearch] = useState('')

  const getPartnerCount = (formId: string) =>
    relationships.filter((r) => r.actorA === formId || r.actorB === formId).length

  const playerItem = {
    formId: PLAYER_FORM_ID,
    name: npcProfiles.get(PLAYER_FORM_ID)?.name || t('shared.playerFallback'),
    race: npcProfiles.get(PLAYER_FORM_ID)?.race || 'Nord',
    gender: npcProfiles.get(PLAYER_FORM_ID)?.gender || 'female',
    pluginName: 'Skyrim.esm',
  }
  const allNpcs = [
    playerItem,
    ...Array.from(npcProfiles.values()).filter((n) => n.formId !== PLAYER_FORM_ID),
  ]

  const filtered = allNpcs.filter(
    (npc) =>
      npc.name.toLowerCase().includes(search.toLowerCase()) ||
      npc.race.toLowerCase().includes(search.toLowerCase()) ||
      npc.formId.toLowerCase().includes(search.toLowerCase()) ||
      (npc.pluginName && npc.pluginName.toLowerCase().includes(search.toLowerCase())),
  )

  return (
    <div
      className={`flex flex-col gap-[0.5rem] h-full min-h-0 overflow-hidden ${
        fullHeight ? '' : 'pr-[0.5rem] border-r border-border-divider'
      }`}
    >
      <SearchInput
        value={search}
        placeholder={t('npcRelations.selector.searchPlaceholder')}
        onChange={setSearch}
      />

      <VirtualList
        items={filtered}
        estimateSize={60}
        overscan={6}
        className={`${fullHeight ? 'flex-1 min-h-0' : 'cq-master-list'} pr-[0.25rem] overflow-y-auto`}
        emptyMessage={t('npcRelations.selector.empty')}
        renderItem={(npc) => {
          const isSelected = selectedId === npc.formId
          const count = getPartnerCount(npc.formId)
          const isPlayer = npc.formId === PLAYER_FORM_ID
          const profile = !isPlayer ? npcProfiles.get(npc.formId) : null
          const plugin = npc.pluginName || profile?.pluginName

          return (
            <div
              onClick={() => {
                setSelectedId(npc.formId)
                onSelectNpc?.(npc.formId)
              }}
              className={`flex items-center justify-between gap-[0.5rem] p-[0.625rem] cursor-pointer ${
                isSelected ? 'obs-plate-hero' : 'obs-plate obs-plate-interactive'
              }`}
            >
              <div className="flex items-start gap-[0.5rem] min-w-0 flex-1">
                {isPlayer ? (
                  <Crown className="w-[1em] h-[1em] text-accent shrink-0 mt-[0.125rem]" />
                ) : (
                  <User className="w-[1em] h-[1em] text-foreground-muted shrink-0 mt-[0.125rem]" />
                )}
                <div className="min-w-0 flex-1">
                  <div className="flex items-center gap-[0.375rem] flex-wrap">
                    <span
                      className={`text-xs font-bold truncate ${
                        isSelected ? 'text-accent-bright' : 'text-foreground-primary'
                      }`}
                    >
                      {npc.name}
                    </span>
                    <TechnicalBadge formId={npc.formId} pluginName={plugin} />
                  </div>
                  <div className="text-[0.6875rem] text-foreground-muted flex items-center gap-[0.375rem] mt-[0.125rem] flex-wrap">
                    <span>{npc.race}</span>
                    {profile && <NpcTraitBadges npc={profile} size="sm" showIconOnly />}
                  </div>
                </div>
              </div>

              <span className="text-[0.6875rem] rpg-num px-[0.375rem] py-[0.125rem] rounded-sm bg-panel-inset text-accent-bright border border-border-divider shrink-0">
                {count}
              </span>
            </div>
          )
        }}
      />
    </div>
  )
}
