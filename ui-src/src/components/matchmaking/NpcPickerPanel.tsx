import React, { useState, useEffect } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { SearchInput } from '../shared/SearchInput'
import { getStatusLabel } from '../shared/StatusBadge'
import { NpcTraitBadges } from '../shared/TraitIcons'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { VirtualList } from '../shared/VirtualList'
import { AppTooltip } from '../shared/AppTooltip'
import { Crown, User, Heart, RefreshCw, Check } from 'lucide-react'
import { NPCProfile, CompactNPC } from '../../types'
import { useTranslation } from '../../i18n'

interface NpcPickerPanelProps {
  side: 'a' | 'b'
  title: string
  fullHeight?: boolean
  onSelected?: (formId: string) => void
}

export const NpcPickerPanel: React.FC<NpcPickerPanelProps> = ({
  side,
  title,
  fullHeight = false,
  onSelected,
}) => {
  const { t } = useTranslation()
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const relationships = useMarasStore((s) => s.relationships)
  const allSkyrimNpcs = useMarasStore((s) => s.allSkyrimNpcs)
  const isLoadingAllNpcs = useMarasStore((s) => s.isLoadingAllNpcs)
  const fetchAllSkyrimNpcs = useMarasStore((s) => s.fetchAllSkyrimNpcs)

  const selectedA = useMarasStore((s) => s.matchmakingNpcA)
  const selectedB = useMarasStore((s) => s.matchmakingNpcB)
  const setNpcA = useMarasStore((s) => s.setMatchmakingNpcA)
  const setNpcB = useMarasStore((s) => s.setMatchmakingNpcB)

  const updateNPCProfile = useMarasStore((s) => s.updateNPCProfile)

  const [searchInput, setSearchInput] = useState('')

  const selectedId = side === 'a' ? selectedA : selectedB
  const otherSelectedId = side === 'a' ? selectedB : selectedA
  const setSelected = side === 'a' ? setNpcA : setNpcB

  // Auto-fetch Skyrim NPCs if not loaded
  useEffect(() => {
    if (allSkyrimNpcs.length === 0) {
      fetchAllSkyrimNpcs()
    }
  }, [allSkyrimNpcs.length, fetchAllSkyrimNpcs])

  const playerProfile = npcProfiles.get(PLAYER_FORM_ID)
  const playerName = playerProfile?.name || t('shared.playerFallback')
  const playerRace = playerProfile?.race || 'Nord'
  const playerGender = playerProfile?.gender || 'female'

  const baseCandidates: Array<
    | CompactNPC
    | {
        formId: string
        name: string
        race: string
        gender?: CompactNPC['gender']
        isChild?: boolean
        pluginName?: string
      }
  > = [
    {
      formId: PLAYER_FORM_ID,
      name: playerName,
      race: playerRace,
      gender: playerGender,
      pluginName: 'Skyrim.esm',
    },
    ...allSkyrimNpcs.filter((n) => !n.isChild),
  ]

  const searchLower = searchInput.trim().toLowerCase()
  const displayNpcs =
    searchLower.length === 0
      ? baseCandidates
      : baseCandidates.filter(
          (n) =>
            n.name.toLowerCase().includes(searchLower) ||
            n.race.toLowerCase().includes(searchLower) ||
            n.formId.toLowerCase().includes(searchLower) ||
            (n.pluginName && n.pluginName.toLowerCase().includes(searchLower)),
        )

  const selectedRelSummary = selectedId
    ? relationships
        .filter((r) => r.actorA === selectedId || r.actorB === selectedId)
        .map((r) => {
          const partnerId = r.actorA === selectedId ? r.actorB : r.actorA
          const partnerName =
            partnerId === PLAYER_FORM_ID
              ? playerName
              : npcProfiles.get(partnerId)?.name || t('shared.unknown')
          return t('matchmaking.picker.statusWithPartner', {
            status: getStatusLabel(r.status),
            partner: partnerName,
          })
        })
    : []

  const selectedNpc =
    selectedId === PLAYER_FORM_ID
      ? npcProfiles.get(PLAYER_FORM_ID) || {
          formId: PLAYER_FORM_ID,
          name: playerName,
          race: playerRace,
          gender: playerGender,
          pluginName: 'Skyrim.esm',
        }
      : selectedId
        ? npcProfiles.get(selectedId) || allSkyrimNpcs.find((n) => n.formId === selectedId)
        : null

  const handleSelectNpc = (
    npc:
      | CompactNPC
      | {
          formId: string
          name: string
          race: string
          gender?: CompactNPC['gender']
          pluginName?: string
        },
  ) => {
    if (npc.formId === otherSelectedId) return
    const isSelected = selectedId === npc.formId
    if (isSelected) {
      setSelected(null)
    } else {
      if (npc.formId !== PLAYER_FORM_ID && !npcProfiles.has(npc.formId)) {
        updateNPCProfile(npc.formId, {
          formId: npc.formId,
          name: npc.name,
          race: npc.race,
          pluginName: npc.pluginName,
          gender: npc.gender ?? 'male',
        } as Partial<NPCProfile>)
      }
      setSelected(npc.formId)
      onSelected?.(npc.formId)
    }
  }

  return (
    <div
      className={`w-full min-w-0 obs-plate flex flex-col overflow-hidden ${
        fullHeight ? 'flex-1 h-full min-h-0' : 'cq-match-pane'
      }`}
    >
      {/* Header */}
      <div className="px-[0.75rem] py-[0.625rem] border-b border-border-divider bg-panel-inset/60 flex flex-col gap-[0.5rem] shrink-0">
        <div className="flex items-center justify-between gap-[0.5rem]">
          <span className="rpg-title text-xs text-accent-bright truncate">
            {title}{' '}
            <span className="text-foreground-muted font-normal">({displayNpcs.length})</span>
          </span>
          <AppTooltip content={t('matchmaking.picker.refreshTooltip')}>
            <span className="inline-flex shrink-0">
              <button
                type="button"
                onClick={() => fetchAllSkyrimNpcs()}
                disabled={isLoadingAllNpcs}
                className="flex items-center gap-[0.25rem] text-[0.6875rem] text-foreground-muted hover:text-accent-bright px-[0.375rem] py-[0.125rem] rounded-sm border border-transparent hover:border-border-subtle transition-colors cursor-pointer"
              >
                <RefreshCw
                  className={`w-[0.875em] h-[0.875em] ${
                    isLoadingAllNpcs ? 'animate-spin text-accent' : ''
                  }`}
                />
                <span>
                  {isLoadingAllNpcs
                    ? t('matchmaking.picker.refreshing')
                    : t('matchmaking.picker.refresh')}
                </span>
              </button>
            </span>
          </AppTooltip>
        </div>
        <SearchInput
          value={searchInput}
          placeholder={t('matchmaking.picker.searchPlaceholder')}
          onChange={setSearchInput}
        />
      </div>

      {/* Selected Summary Banner */}
      {selectedNpc && (
        <div className="px-[0.75rem] py-[0.5rem] bg-accent-soft border-b border-border-strong/50 flex flex-col gap-[0.2rem] shrink-0">
          <div className="text-xs font-bold text-accent-bright flex items-center justify-between gap-[0.5rem]">
            <div className="flex items-center gap-[0.375rem] min-w-0 flex-wrap">
              <Heart className="w-[0.875em] h-[0.875em] text-accent shrink-0" />
              <span className="truncate">
                {t('matchmaking.picker.selectedLabel', { name: selectedNpc.name })}
              </span>
              <TechnicalBadge
                formId={'formId' in selectedNpc ? selectedNpc.formId : selectedId || undefined}
                pluginName={selectedNpc.pluginName}
              />
            </div>
            {'socialClass' in selectedNpc && (
              <NpcTraitBadges npc={selectedNpc as NPCProfile} size="sm" showIconOnly />
            )}
          </div>
          <div className="text-[0.6875rem] text-foreground-secondary truncate">
            {selectedRelSummary.length > 0
              ? selectedRelSummary.join(', ')
              : t('matchmaking.picker.noExistingRelationships')}
          </div>
        </div>
      )}

      {/* Virtualized NPC List */}
      <VirtualList
        items={displayNpcs}
        estimateSize={56}
        overscan={8}
        className={`${fullHeight ? 'flex-1 min-h-0' : 'cq-match-list'} overflow-y-auto p-[0.5rem]`}
        emptyMessage={
          isLoadingAllNpcs
            ? t('matchmaking.picker.loadingNpcs')
            : t('matchmaking.picker.emptyNpcs')
        }
        renderItem={(npc) => {
          const isSelected = selectedId === npc.formId
          const isDisabled = otherSelectedId === npc.formId
          const isPlayer = npc.formId === PLAYER_FORM_ID
          const profile = !isPlayer ? npcProfiles.get(npc.formId) : null
          const plugin = npc.pluginName || profile?.pluginName
          const isFemale = npc.gender === 'female'
          const genderLabel = isFemale
            ? t('matchmaking.picker.genderFemale')
            : t('matchmaking.picker.genderMale')

          return (
            <div
              onClick={() => handleSelectNpc(npc)}
              className={`flex items-center justify-between gap-[0.5rem] px-[0.625rem] py-[0.5rem] rounded-sm transition-colors ${
                isDisabled
                  ? 'opacity-35 bg-panel-inset border border-transparent cursor-not-allowed'
                  : isSelected
                    ? 'obs-plate-hero cursor-pointer'
                    : 'obs-plate obs-plate-interactive cursor-pointer'
              }`}
            >
              <div className="flex items-center gap-[0.5625rem] min-w-0 flex-1">
                <span
                  className={`medallion w-[1.875rem] h-[1.875rem] ${
                    isSelected ? 'medallion-glow' : ''
                  }`}
                >
                  {isPlayer ? (
                    <Crown className="w-[0.95rem] h-[0.95rem] text-accent-bright" />
                  ) : (
                    <User
                      className={`w-[0.9rem] h-[0.9rem] ${
                        isSelected ? 'text-accent-bright' : 'text-foreground-muted'
                      }`}
                    />
                  )}
                </span>

                <div className="min-w-0 flex-1">
                  <div className="flex items-center gap-[0.375rem] min-w-0">
                    <span
                      className={`text-xs font-bold truncate ${
                        isSelected ? 'text-accent-bright' : 'text-foreground-primary'
                      }`}
                    >
                      {npc.name}
                    </span>
                    <span
                      className={`px-[0.3125rem] py-[0.03125rem] rounded-sm text-[0.5625rem] font-semibold uppercase tracking-wider border shrink-0 ${
                        isFemale
                          ? 'bg-status-rose-soft text-status-rose border-status-rose/35'
                          : 'bg-panel-inset text-foreground-secondary border-border-divider'
                      }`}
                    >
                      {genderLabel}
                    </span>
                    <TechnicalBadge formId={npc.formId} pluginName={plugin} />
                  </div>
                  <div className="text-[0.6875rem] text-foreground-muted flex items-center gap-[0.375rem] mt-[0.1rem] flex-wrap">
                    <span className="truncate">{npc.race}</span>
                    {profile && <NpcTraitBadges npc={profile} size="sm" showIconOnly />}
                  </div>
                </div>
              </div>

              {isSelected && <Check className="w-[1rem] h-[1rem] text-accent-bright shrink-0" />}
            </div>
          )
        }}
      />
    </div>
  )
}
