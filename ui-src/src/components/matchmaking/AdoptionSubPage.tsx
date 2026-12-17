import React, { useState, useMemo, useEffect } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { RelationshipStatus } from '../../types'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { SearchInput } from '../shared/SearchInput'
import { AppTooltip } from '../shared/AppTooltip'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { VirtualList } from '../shared/VirtualList'
import { useWindowLayout } from '../layout/WindowLayoutContext'
import { HouseSelectionModal, HouseOccupantInfo } from './HouseSelectionModal'
import { CreateChildModal } from '../npcDetail/CreateChildModal'
import { ScrollArea } from '@/components/ui/scroll-area'
import {
  Baby,
  Ban,
  User,
  Home,
  Users,
  ShieldCheck,
  ShieldOff,
  Heart,
  ExternalLink,
  PlusCircle,
  AlertCircle,
} from 'lucide-react'

import { formatGameDay } from '../../utils/dateUtils'
import { resolveIsFemale, getChildGenderNouns } from '../../utils/childUtils'
import {
  confirmIgnoreModQuestProtection,
  confirmUnblockChildProtection,
} from '../../utils/childProtectionModals'
import { useTranslation } from '../../i18n'

export const AdoptionSubPage: React.FC = () => {
  const { t, revision } = useTranslation()
  const { isNarrow } = useWindowLayout()
  const [narrowPane, setNarrowPane] = useState<'children' | 'parents'>('children')
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const allSkyrimNpcs = useMarasStore((s) => s.allSkyrimNpcs)
  const isLoadingAllNpcs = useMarasStore((s) => s.isLoadingAllNpcs)
  const fetchAllSkyrimNpcs = useMarasStore((s) => s.fetchAllSkyrimNpcs)
  const childrenStore = useMarasStore((s) => s.children)
  const relationships = useMarasStore((s) => s.relationships)
  const playerHomes = useMarasStore((s) => s.playerHomes)
  const addChild = useMarasStore((s) => s.addChild)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)
  const setChildQuestProtectionUnblocked = useMarasStore((s) => s.setChildQuestProtectionUnblocked)
  const setModQuestProtectionIgnored = useMarasStore((s) => s.setModQuestProtectionIgnored)
  const currentGameDay = useMarasStore((s) => s.currentGameDay)

  useEffect(() => {
    if (allSkyrimNpcs.length === 0 && !isLoadingAllNpcs) {
      fetchAllSkyrimNpcs()
    }
  }, [allSkyrimNpcs.length, isLoadingAllNpcs, fetchAllSkyrimNpcs])

  const [searchChildQuery, setSearchChildQuery] = useState('')
  const [filterStatus, setFilterStatus] = useState<'all' | 'available' | 'adopted' | 'biological'>('all')
  const [searchParentQuery, setSearchParentQuery] = useState('')
  const [createChildOpen, setCreateChildOpen] = useState(false)

  const [houseModalState, setHouseModalState] = useState<{
    isOpen: boolean
    childId: string
    childName: string
    actorA: string
    actorB: string | null
    spouseName: string | null
    assignSpouseHome: boolean
  } | null>(null)

  // Combine all children from npcProfiles and childrenStore
  const childMap = new Map<string, any>()
  npcProfiles.forEach((npc) => {
    if (npc.isChild) childMap.set(npc.formId, npc)
  })
  childrenStore.forEach((c) => {
    if (!childMap.has(c.childId)) {
      const profileFromMap = npcProfiles.get(c.childId)
      childMap.set(c.childId, profileFromMap || {
        formId: c.childId,
        name: c.name || t('household.children.childFallbackName', { id: c.childId }),
        race: 'Nord',
        isChild: true,
      })
    }
  })
  const allChildren = Array.from(childMap.values())

  const compactNpcNameById = useMemo(() => {
    const map = new Map<string, string>()
    for (const npc of allSkyrimNpcs) {
      if (npc.formId && npc.name) {
        map.set(npc.formId, npc.name)
      }
    }
    return map
  }, [allSkyrimNpcs])

  const getActorName = (formId?: string | null): string | null => {
    if (!formId || formId === '00000000') return null
    if (formId === PLAYER_FORM_ID) return npcProfiles.get(PLAYER_FORM_ID)?.name || t('shared.playerFallback')
    return npcProfiles.get(formId)?.name || compactNpcNameById.get(formId) || null
  }

  // Map each child to their current adoption status
  const childrenWithAdoptionInfo = allChildren.map((child) => {
    const childRecord = childrenStore.get(child.formId)
    const parentAId = childRecord?.guardianAId || childRecord?.bioMotherId
    const parentBId = childRecord?.guardianBId || childRecord?.bioFatherId
    const parentAName =
      getActorName(parentAId) ||
      (parentAId && parentAId === childRecord?.guardianAId ? childRecord?.guardianAName || null : null) ||
      (parentAId && parentAId === childRecord?.bioMotherId ? childRecord?.bioMotherName || null : null)
    const parentBName =
      getActorName(parentBId) ||
      (parentBId && parentBId === childRecord?.guardianBId ? childRecord?.guardianBName || null : null) ||
      (parentBId && parentBId === childRecord?.bioFatherId ? childRecord?.bioFatherName || null : null)

    const hasAssignedParentId = Boolean(
      (parentAId && parentAId !== '00000000') || (parentBId && parentBId !== '00000000'),
    )
    const isAssigned = Boolean(childRecord && (hasAssignedParentId || parentAName || parentBName))
    const isAdopted = isAssigned && childRecord?.isAdopted !== false
    const isBiological = isAssigned && childRecord?.isAdopted === false
    const isUnassigned = !isAssigned
    const blockedReason =
      child.blockedFromAdoptionReason || childRecord?.blockedFromAdoptionReason || null
    const blockedIsPermanent = Boolean(
      child.blockedFromAdoptionIsPermanent ?? childRecord?.blockedFromAdoptionIsPermanent,
    )
    const blockedQuestKey =
      child.blockedFromAdoptionQuestKey || childRecord?.blockedFromAdoptionQuestKey || null
    const blockedQuestLabel =
      child.blockedFromAdoptionQuestLabel || childRecord?.blockedFromAdoptionQuestLabel || null
    const isBlocked = Boolean(blockedReason)

    const bioParentName =
      childRecord?.bioMotherName ||
      getActorName(childRecord?.bioMotherId) ||
      childRecord?.bioFatherName ||
      getActorName(childRecord?.bioFatherId) ||
      null

    return {
      profile: child,
      isAssigned,
      isAdopted,
      isBiological,
      isUnassigned,
      isBlocked,
      blockedReason,
      blockedIsPermanent,
      blockedQuestKey,
      blockedQuestLabel,
      childRecord,
      parentAName,
      parentBName,
      bioParentName,
    }
  })

  // Filter children based on status and search query
  const filteredChildren = childrenWithAdoptionInfo.filter((item) => {
    if (filterStatus === 'available' && (!item.isUnassigned || item.isBlocked)) return false
    if (filterStatus === 'adopted' && !item.isAdopted) return false
    if (filterStatus === 'biological' && !item.isBiological) return false

    if (searchChildQuery.trim()) {
      const q = searchChildQuery.toLowerCase()
      const nameMatch = item.profile.name.toLowerCase().includes(q)
      const formIdMatch = item.profile.formId.toLowerCase().includes(q)
      const raceMatch = item.profile.race.toLowerCase().includes(q)
      const homeMatch = (item.profile.currentHome || '').toLowerCase().includes(q)
      const parentMatch =
        (item.parentAName || '').toLowerCase().includes(q) ||
        (item.parentBName || '').toLowerCase().includes(q)
      const bioMatch = (item.bioParentName || '').toLowerCase().includes(q)
      return nameMatch || formIdMatch || raceMatch || homeMatch || parentMatch || bioMatch
    }

    return true
  })

  // Currently selected child ID
  const defaultSelectedChildId = filteredChildren.length > 0 ? filteredChildren[0].profile.formId : (allChildren[0]?.formId || '00003B8E')
  const [selectedChildId, setSelectedChildId] = useState<string>(defaultSelectedChildId)

  // Selected child object info
  const selectedChildInfo = childrenWithAdoptionInfo.find((item) => item.profile.formId === selectedChildId) || filteredChildren[0] || childrenWithAdoptionInfo[0]

  // Find all spouses of the player (RelationshipStatus.Married)
  const playerSpouses = useMemo(() => {
    void revision
    return relationships
      .filter(
        (r) =>
          r.status === RelationshipStatus.Married &&
          (r.actorA === PLAYER_FORM_ID || r.actorB === PLAYER_FORM_ID)
      )
      .map((r) => {
        const spouseId = r.actorA === PLAYER_FORM_ID ? r.actorB : r.actorA
        const prof = npcProfiles.get(spouseId)
        return {
          formId: spouseId,
          name: prof?.name || getActorName(spouseId),
          race: prof?.race || 'Nord',
          pluginName: prof?.pluginName,
          currentHome: prof?.currentHome,
          stayAtHome: prof?.stayAtHome,
        }
      })
  }, [relationships, npcProfiles, revision])

  // Compute occupant counters for each player house
  const housesWithOccupants: HouseOccupantInfo[] = useMemo(() => {
    return playerHomes.map((house) => {
      let childrenCount = 0
      let spousesCount = 0

      npcProfiles.forEach((npc) => {
        if (!npc.currentHome) return
        const matches =
          npc.currentHome === house.name ||
          npc.currentHome.toLowerCase() === house.name.toLowerCase() ||
          npc.currentHome === house.formId

        if (matches) {
          if (npc.isChild) {
            childrenCount++
          } else {
            const isPlayerSpouse = playerSpouses.some((sp) => sp.formId === npc.formId)
            if (isPlayerSpouse) {
              spousesCount++
            }
          }
        }
      })

      return {
        ...house,
        childrenCount,
        spousesCount,
      }
    })
  }, [playerHomes, npcProfiles, playerSpouses])

  interface AdoptiveCandidateItem {
    key: string
    formId: string
    name: string
    race: string
    pluginName?: string
    partnerId: string | null
    partnerName: string | null
    spouseHome?: string
    isPlayer: boolean
    isTracked: boolean
    badgeLabel?: string
  }

  const allAdultCandidates = useMemo<AdoptiveCandidateItem[]>(() => {
    void revision
    // Gather other adult candidate NPCs (excluding player, who is handled with combinations)
    const otherAdultMap = new Map<string, { formId: string; name: string; race: string; pluginName?: string; isTracked: boolean }>()

    npcProfiles.forEach((npc) => {
      if (!npc.isChild && npc.formId !== PLAYER_FORM_ID) {
        otherAdultMap.set(npc.formId, {
          formId: npc.formId,
          name: npc.name || t('shared.npcWithId', { id: npc.formId }),
          race: npc.race || 'Nord',
          pluginName: npc.pluginName,
          isTracked: true,
        })
      }
    })

    relationships.forEach((r) => {
      if (r.actorA && r.actorA !== PLAYER_FORM_ID && !otherAdultMap.has(r.actorA) && !npcProfiles.get(r.actorA)?.isChild) {
        const prof = npcProfiles.get(r.actorA)
        otherAdultMap.set(r.actorA, {
          formId: r.actorA,
          name: getActorName(r.actorA) || r.actorA,
          race: prof?.race || 'Nord',
          pluginName: prof?.pluginName,
          isTracked: true,
        })
      }
      if (r.actorB && r.actorB !== PLAYER_FORM_ID && !otherAdultMap.has(r.actorB) && !npcProfiles.get(r.actorB)?.isChild) {
        const prof = npcProfiles.get(r.actorB)
        otherAdultMap.set(r.actorB, {
          formId: r.actorB,
          name: getActorName(r.actorB) || r.actorB,
          race: prof?.race || 'Nord',
          pluginName: prof?.pluginName,
          isTracked: true,
        })
      }
    })

    for (const npc of allSkyrimNpcs) {
      if (!npc.isChild && npc.formId !== PLAYER_FORM_ID && !otherAdultMap.has(npc.formId)) {
        otherAdultMap.set(npc.formId, {
          formId: npc.formId,
          name: npc.name || t('shared.npcWithId', { id: npc.formId }),
          race: npc.race || 'Nord',
          pluginName: npc.pluginName,
          isTracked: false,
        })
      }
    }

    const candidates: AdoptiveCandidateItem[] = []

    const playerDisplayName = npcProfiles.get(PLAYER_FORM_ID)?.name || t('shared.playerFallback')
    const playerRace = npcProfiles.get(PLAYER_FORM_ID)?.race || 'Nord'

    // 1. Add Player options
    if (playerSpouses.length === 0) {
      candidates.push({
        key: PLAYER_FORM_ID,
        formId: PLAYER_FORM_ID,
        name: playerDisplayName,
        race: playerRace,
        pluginName: 'Skyrim.esm',
        partnerId: null,
        partnerName: null,
        isPlayer: true,
        isTracked: true,
        badgeLabel: t('matchmaking.adoption.singleParentBadge'),
      })
    } else {
      // Player with each spouse
      playerSpouses.forEach((sp) => {
        candidates.push({
          key: `${PLAYER_FORM_ID}_${sp.formId}`,
          formId: PLAYER_FORM_ID,
          name: `${playerDisplayName} & ${sp.name}`,
          race: sp.race,
          pluginName: sp.pluginName,
          partnerId: sp.formId,
          partnerName: sp.name,
          spouseHome: sp.currentHome,
          isPlayer: true,
          isTracked: true,
        })
      })
    }

    const playerSpouseIds = new Set(playerSpouses.map((ps) => ps.formId))
    const marriedPartnerMap = new Map<string, string>()
    for (const r of relationships) {
      if (r.status === RelationshipStatus.Married) {
        if (r.actorA && r.actorB) {
          if (!marriedPartnerMap.has(r.actorA)) marriedPartnerMap.set(r.actorA, r.actorB)
          if (!marriedPartnerMap.has(r.actorB)) marriedPartnerMap.set(r.actorB, r.actorA)
        }
      }
    }

    // 2. Add other adult candidates
    otherAdultMap.forEach((adult) => {
      if (playerSpouseIds.has(adult.formId)) {
        return
      }
      const partnerId = marriedPartnerMap.get(adult.formId) ?? null
      const partnerName = partnerId ? getActorName(partnerId) : null
      candidates.push({
        key: adult.formId,
        formId: adult.formId,
        name: adult.name,
        race: adult.race,
        pluginName: adult.pluginName,
        partnerId,
        partnerName,
        isPlayer: false,
        isTracked: adult.isTracked,
        badgeLabel: partnerName
          ? t('matchmaking.adoption.spouseBadge', { name: partnerName })
          : t('matchmaking.adoption.singleBadge'),
      })
    })

    return candidates
  }, [npcProfiles, relationships, allSkyrimNpcs, playerSpouses, revision])

  // Helper to determine if an adult candidate is a current legal guardian of the currently selected child
  const isGuardianCandidate = (adult: AdoptiveCandidateItem) => {
    if (!selectedChildInfo) return 0
    const childRec = selectedChildInfo.childRecord
    if (!childRec) return 0

    const gA = childRec.guardianAId
    const gB = childRec.guardianBId

    // For a couple candidate (adult + partner), BOTH must match the child's guardians
    if (adult.partnerId) {
      if (gA && gB && ((gA === adult.formId && gB === adult.partnerId) || (gB === adult.formId && gA === adult.partnerId))) {
        return 2
      }
      return 0
    }

    // For a single candidate, they must match guardianA or guardianB
    if (gA && adult.formId === gA) {
      return !gB ? 2 : 1
    }
    if (gB && adult.formId === gB) {
      return !gA ? 2 : 1
    }

    return 0
  }

  // Helper to determine if an adult candidate is a biological parent of the currently selected child
  const getBioParentInfo = (adult: AdoptiveCandidateItem): { isBio: boolean; score: number; label: string } | null => {
    if (!selectedChildInfo) return null
    const childRec = selectedChildInfo.childRecord
    if (!childRec) return null

    const bioM = childRec.bioMotherId
    const bioF = childRec.bioFatherId

    if (!bioM && !bioF) return null

    const adultMatchesM = Boolean(bioM && adult.formId === bioM)
    const adultMatchesF = Boolean(bioF && adult.formId === bioF)
    const partnerMatchesM = Boolean(bioM && adult.partnerId && adult.partnerId === bioM)
    const partnerMatchesF = Boolean(bioF && adult.partnerId && adult.partnerId === bioF)

    // Couple matches both biological parents
    if ((adultMatchesM && partnerMatchesF) || (adultMatchesF && partnerMatchesM)) {
      return {
        isBio: true,
        score: 2,
        label: t('matchmaking.adoption.bioParents'),
      }
    }

    // Adult is biological mother
    if (adultMatchesM) {
      return {
        isBio: true,
        score: 1,
        label: t('matchmaking.adoption.bioMother'),
      }
    }

    // Adult is biological father
    if (adultMatchesF) {
      return {
        isBio: true,
        score: 1,
        label: t('matchmaking.adoption.bioFather'),
      }
    }

    // Partner is biological mother
    if (partnerMatchesM) {
      return {
        isBio: true,
        score: 1,
        label: adult.partnerName
          ? t('matchmaking.adoption.spouseIsBioMotherNamed', { name: adult.partnerName })
          : t('matchmaking.adoption.spouseIsBioMother'),
      }
    }

    // Partner is biological father
    if (partnerMatchesF) {
      return {
        isBio: true,
        score: 1,
        label: adult.partnerName
          ? t('matchmaking.adoption.spouseIsBioFatherNamed', { name: adult.partnerName })
          : t('matchmaking.adoption.spouseIsBioFather'),
      }
    }

    return null
  }

  // Priority score for sorting candidates (bio parents and guardians to the top)
  const getCandidatePriority = (adult: AdoptiveCandidateItem) => {
    const guardianScore = isGuardianCandidate(adult)
    const bioInfo = getBioParentInfo(adult)
    const bioScore = bioInfo ? bioInfo.score : 0

    // Highest priority: candidate who is both guardian and biological parent
    if (guardianScore > 0 && bioScore > 0) {
      return 100 + guardianScore * 10 + bioScore
    }
    // Biological parents sorted to the top
    if (bioScore > 0) {
      return 80 + bioScore * 10
    }
    // Current guardians
    if (guardianScore > 0) {
      return 60 + guardianScore * 10
    }
    if (adult.isPlayer) {
      return 40
    }
    if (adult.isTracked) {
      return 20
    }
    return 0
  }

  // Filter and sort adult candidates (bringing selected child's bio parents and guardians to the top)
  const filteredAdults = useMemo(() => {
    void revision
    const list = allAdultCandidates.filter((adult) => {
      if (!searchParentQuery.trim()) return true
      const q = searchParentQuery.toLowerCase()
      const nameMatch = adult.name.toLowerCase().includes(q)
      const formIdMatch = adult.formId.toLowerCase().includes(q)
      const raceMatch = adult.race.toLowerCase().includes(q)
      const pluginMatch = (adult.pluginName || '').toLowerCase().includes(q)
      const partnerMatch = (adult.partnerName || '').toLowerCase().includes(q)
      const bioInfo = getBioParentInfo(adult)
      const bioMatch = Boolean(bioInfo && (bioInfo.label.toLowerCase().includes(q) || 'biological'.includes(q) || 'bio parent'.includes(q)))
      return nameMatch || formIdMatch || raceMatch || pluginMatch || partnerMatch || bioMatch
    })

    return [...list].sort((a, b) => {
      const aPriority = getCandidatePriority(a)
      const bPriority = getCandidatePriority(b)
      if (aPriority !== bPriority) {
        return bPriority - aPriority
      }
      return 0
    })
  }, [allAdultCandidates, searchParentQuery, selectedChildInfo, revision])

  const availableUnassignedCount = childrenWithAdoptionInfo.filter((item) => item.isUnassigned && !item.isBlocked).length
  const adoptedChildrenCount = childrenWithAdoptionInfo.filter((item) => item.isAdopted).length
  const biologicalChildrenCount = childrenWithAdoptionInfo.filter((item) => item.isBiological).length

  // Adopt Child Handler
  const handleAdopt = (candidate: AdoptiveCandidateItem) => {
    if (!selectedChildInfo || selectedChildInfo.isBlocked) return

    const childId = selectedChildInfo.profile.formId
    const childName = selectedChildInfo.profile.name

    if (candidate.isPlayer) {
      // Rule 1: If player doesn't have house - don't allow to adopt
      if (playerHomes.length === 0) return

      // Rule 2: If player single and doesn't have spouse co-adopter
      if (!candidate.partnerId) {
        if (playerHomes.length === 1) {
          // single house - choose it as residence to newly adopted child immediately
          addChild({
            childId,
            guardianAId: PLAYER_FORM_ID,
            houseId: playerHomes[0].formId,
            assignSpouseHome: false,
          })
        } else {
          // multiple houses - show list of player houses
          setHouseModalState({
            isOpen: true,
            childId,
            childName,
            actorA: PLAYER_FORM_ID,
            actorB: null,
            spouseName: null,
            assignSpouseHome: false,
          })
        }
        return
      }

      // Rule 3: If player adopt with their spouse
      const spouseProfile = npcProfiles.get(candidate.partnerId)
      const spouseHomeStr = spouseProfile?.currentHome || candidate.spouseHome
      const assignedHouse = spouseHomeStr
        ? playerHomes.find(
          (h) =>
            h.name === spouseHomeStr ||
            h.name.toLowerCase() === spouseHomeStr.toLowerCase() ||
            h.formId === spouseHomeStr
        )
        : null

      if (assignedHouse) {
        // Spouse already assigned to house, assign newly adopted child there
        addChild({
          childId,
          guardianAId: PLAYER_FORM_ID,
          guardianBId: candidate.partnerId,
          houseId: assignedHouse.formId,
          assignSpouseHome: false,
        })
      } else {
        // Spouse doesn't have assigned house
        if (playerHomes.length === 1) {
          // single house - assign spouse there (with disable maras spouse sandbox package) and assign child
          addChild({
            childId,
            guardianAId: PLAYER_FORM_ID,
            guardianBId: candidate.partnerId,
            houseId: playerHomes[0].formId,
            assignSpouseHome: true,
          })
        } else {
          // multiple houses - show house selections list
          setHouseModalState({
            isOpen: true,
            childId,
            childName,
            actorA: PLAYER_FORM_ID,
            actorB: candidate.partnerId,
            spouseName: candidate.partnerName || getActorName(candidate.partnerId),
            assignSpouseHome: true,
          })
        }
      }
      return
    }

    // Non-player NPC adoption fallback
    addChild({
      childId,
      guardianAId: candidate.formId,
      guardianBId: candidate.partnerId || undefined,
    })
  }

  const childrenPane = (
    <div className="w-full h-full min-h-0 flex flex-col gap-[0.625rem] obs-plate p-[0.875rem] overflow-hidden">
        {/* Header */}
        <div className="flex items-center justify-between gap-[0.5rem] pb-[0.5rem] border-b border-border-divider shrink-0">
          <div className="flex items-center gap-[0.5rem] min-w-0">
            <span className="medallion w-[2rem] h-[2rem] border-status-rose/40 shrink-0">
              <Baby className="w-[1rem] h-[1rem] text-status-rose" />
            </span>
            <div className="min-w-0">
              <h2 className="rpg-title text-xs text-accent-bright truncate">{t('matchmaking.adoption.childrenHeader')}</h2>
              <p className="text-[0.6875rem] text-foreground-muted truncate">{t('matchmaking.adoption.childrenSubheader')}</p>
            </div>
          </div>
          <AppTooltip content={t('matchmaking.adoption.makeChildTooltip')}>
            <button
              type="button"
              onClick={() => setCreateChildOpen(true)}
              className="px-[0.5625rem] py-[0.3125rem] rounded-sm border border-border-accent/60 bg-accent-soft text-accent-bright hover:bg-accent/25 text-[0.6875rem] font-semibold inline-flex items-center gap-[0.3125rem] shrink-0 cursor-pointer transition-colors"
            >
              <PlusCircle className="w-[0.95em] h-[0.95em]" />
              <span>{t('matchmaking.adoption.makeChildBtn')}</span>
            </button>
          </AppTooltip>
        </div>

        {/* Search + Compact Wrapping Filter Pills */}
        <div className="space-y-[0.5rem] shrink-0">
          <SearchInput
            value={searchChildQuery}
            placeholder={t('matchmaking.adoption.searchChildPlaceholder')}
            onChange={setSearchChildQuery}
          />

          <div className="flex flex-wrap gap-[0.3125rem] text-[0.6875rem]">
            {(
              [
                { id: 'all' as const, label: t('matchmaking.adoption.filterAll'), count: childrenWithAdoptionInfo.length },
                { id: 'available' as const, label: t('matchmaking.adoption.filterAvailable'), count: availableUnassignedCount },
                { id: 'adopted' as const, label: t('matchmaking.adoption.filterAdopted'), count: adoptedChildrenCount },
                { id: 'biological' as const, label: t('matchmaking.adoption.filterBiological'), count: biologicalChildrenCount },
              ]
            ).map((f) => {
              const active = filterStatus === f.id
              return (
                <button
                  key={f.id}
                  type="button"
                  onClick={() => setFilterStatus(f.id)}
                  className={`px-[0.5rem] py-[0.2rem] rounded-sm border font-semibold transition-colors cursor-pointer inline-flex items-center gap-[0.3rem] ${
                    active
                      ? 'bg-accent-soft text-accent-bright border-border-strong'
                      : 'bg-panel-inset text-foreground-secondary border-border-divider hover:border-border-accent hover:text-foreground-primary'
                  }`}
                >
                  <span>{f.label}</span>
                  <span className="rpg-num text-[0.625rem] opacity-80">{f.count}</span>
                </button>
              )
            })}
          </div>
        </div>

        {/* Children Scroll List */}
        <ScrollArea className="flex-1 min-h-0 border border-border-divider rounded-sm p-[0.375rem] bg-panel-inset/50">
          <div className="space-y-[0.375rem]">
            {filteredChildren.map((item) => {
              const child = item.profile
              const isSelected = selectedChildId === child.formId
              const isFemale = resolveIsFemale(item.childRecord, child)
              const { sonOrDaughter } = getChildGenderNouns(isFemale)
              const genderSymbol = isFemale ? '♀' : '♂'

              return (
                <div
                  key={child.formId}
                  onClick={() => {
                    setSelectedChildId(child.formId)
                    if (isNarrow) setNarrowPane('parents')
                  }}
                  className={`p-[0.625rem] rounded-sm border space-y-[0.3125rem] text-xs cursor-pointer transition-colors min-w-0 ${isSelected
                    ? 'obs-plate-hero font-semibold'
                    : 'obs-plate obs-plate-interactive'
                    }`}
                >
                  {/* Row 1: Icon + Child Name (left) & Status Badge (right, never clipped) */}
                  <div className="flex items-center justify-between gap-[0.375rem] min-w-0">
                    <div className="flex items-center gap-[0.375rem] min-w-0 flex-1">
                      <Baby className={`w-[1.05em] h-[1.05em] shrink-0 ${isSelected ? 'text-accent-bright' : 'text-status-rose'}`} />
                      <span className="text-xs font-bold truncate">{child.name}</span>
                    </div>

                    <div className="shrink-0 whitespace-nowrap flex items-center gap-[0.25rem]">
                      {item.isBlocked && (item.isAdopted || item.isBiological) && (
                        <AppTooltip content={item.blockedReason || t('matchmaking.adoption.blockedTitleFallback')}>
                          <span className="px-[0.3125rem] py-[0.125rem] rounded-sm text-[0.625rem] font-semibold bg-status-warning-soft text-status-warning border border-status-warning/40 whitespace-nowrap">
                            {t('matchmaking.adoption.questProtectedBadge')}
                          </span>
                        </AppTooltip>
                      )}
                      {item.isAdopted ? (
                        <span className="px-[0.375rem] py-[0.125rem] rounded-sm text-[0.625rem] font-semibold bg-accent-soft text-accent-bright border border-border-strong whitespace-nowrap">
                          {t('matchmaking.adoption.adoptedNounBadge', { noun: sonOrDaughter, symbol: genderSymbol })}
                        </span>
                      ) : item.isBiological ? (
                        <span className="px-[0.375rem] py-[0.125rem] rounded-sm text-[0.625rem] font-semibold bg-status-success-soft text-status-success border border-status-success/40 whitespace-nowrap">
                          {t('matchmaking.adoption.biologicalNounBadge', { noun: sonOrDaughter, symbol: genderSymbol })}
                        </span>
                      ) : item.isBlocked ? (
                        <AppTooltip content={item.blockedReason || t('matchmaking.adoption.blockedTitleFallback')}>
                          <span className="px-[0.375rem] py-[0.125rem] rounded-sm text-[0.625rem] font-semibold bg-status-warning-soft text-status-warning border border-status-warning/40 whitespace-nowrap">
                            {t('matchmaking.adoption.blockedBadge', { symbol: genderSymbol })}
                          </span>
                        </AppTooltip>
                      ) : (
                        <span className="px-[0.375rem] py-[0.125rem] rounded-sm text-[0.625rem] font-semibold bg-status-success-soft text-status-success border border-status-success/40 whitespace-nowrap">
                          {t('matchmaking.adoption.availableBadge', { symbol: genderSymbol })}
                        </span>
                      )}
                    </div>
                  </div>

                  {/* Row 2: Location, TechnicalBadge, Adoption Date */}
                  <div className="text-[0.6875rem] text-foreground-muted flex items-center gap-[0.3125rem] flex-wrap pl-[1.425rem] min-w-0">
                    <span className="truncate">{child.currentHome || child.race}</span>
                    <TechnicalBadge formId={child.formId} pluginName={child.pluginName} />
                    {item.isAdopted && item.childRecord?.timestamp != null && item.childRecord.timestamp > 0 && (
                      <span>
                        · {formatGameDay(item.childRecord.timestamp, currentGameDay)}
                      </span>
                    )}
                  </div>

                  {/* Row 3: Biological Parents or Blocked Reason */}
                  {item.isBiological && (item.parentAName || item.parentBName) && (() => {
                    const parentsLabel =
                      item.parentAName && item.parentBName
                        ? t('matchmaking.adoption.parentsPair', {
                            parentA: item.parentAName,
                            parentB: item.parentBName,
                          })
                        : t('matchmaking.adoption.parentSingle', {
                            parent: item.parentAName || item.parentBName || '',
                          })
                    return (
                      <AppTooltip content={parentsLabel}>
                        <div className="text-[0.6875rem] text-status-success truncate pl-[1.425rem]">
                          · {parentsLabel}
                        </div>
                      </AppTooltip>
                    )
                  })()}
                  {item.isBlocked && item.blockedReason && (
                    <AppTooltip content={item.blockedReason}>
                      <div className="text-[0.6875rem] text-status-warning truncate pl-[1.425rem]">
                        · {item.blockedReason}
                      </div>
                    </AppTooltip>
                  )}
                </div>
              )
            })}

            {filteredChildren.length === 0 && (
              <div className="p-[1rem] text-center text-xs text-foreground-muted">
                {t('matchmaking.adoption.emptyChildren')}
              </div>
            )}
          </div>
        </ScrollArea>
      </div>
  )

  const parentsPane = (
    <div className="w-full h-full min-w-0 min-h-0 flex flex-col gap-[0.75rem] obs-plate p-[0.875rem] overflow-hidden">
        {selectedChildInfo ? (
          <>
            {/* Header / Selected Child Banner */}
            <div className="p-[0.875rem] rounded-lg bg-panel-raised border border-border-accent flex flex-wrap items-center justify-between gap-[0.75rem] shadow-sm">
              <div className="flex items-center gap-[0.75rem] min-w-0 flex-1">
                <div className="p-[0.625rem] rounded-full bg-accent-soft text-accent border border-border-accent">
                  <Baby className="w-[1.75em] h-[1.75em]" />
                </div>
                <div>
                  <div className="flex items-center gap-[0.5rem] flex-wrap">
                    <h2 className="text-base font-bold text-accent-bright">{selectedChildInfo.profile.name}</h2>
                    <AppTooltip content={t('matchmaking.adoption.inspectChildTooltip')}>
                      <button
                        onClick={() => openNpcDetail(selectedChildInfo.profile.formId)}
                        className="text-foreground-muted hover:text-accent p-[0.125rem] rounded cursor-pointer transition-colors"
                        aria-label={t('matchmaking.adoption.inspectChildTooltip')}
                      >
                        <ExternalLink className="w-[0.875em] h-[0.875em]" />
                      </button>
                    </AppTooltip>

                    {(() => {
                      const isF = resolveIsFemale(selectedChildInfo.childRecord, selectedChildInfo.profile)
                      if (isF === undefined) return null
                      return (
                        <AppTooltip content={isF ? t('household.children.daughterTitle') : t('household.children.sonTitle')}>
                          <span
                            className={`text-[0.625rem] font-bold px-[0.3125rem] py-[0.0625rem] rounded-sm border ${isF ? 'bg-status-rose-soft text-status-rose border-status-rose/40' : 'bg-accent-soft text-accent-bright border-border-subtle'}`}
                          >
                            {isF ? t('household.children.daughterBadge') : t('household.children.sonBadge')}
                          </span>
                        </AppTooltip>
                      )
                    })()}
                  </div>
                  <div className="flex items-center gap-[0.5rem] flex-wrap">
                    <span className="text-xs text-foreground-muted font-mono">({selectedChildInfo.profile.formId})</span>
                    {selectedChildInfo.profile.pluginName && (
                      <AppTooltip content={t('shared.pluginTooltip', { plugin: selectedChildInfo.profile.pluginName })}>
                        <span className="text-[0.625rem] font-mono text-foreground-muted bg-panel-inset px-[0.25rem] py-[0.0625rem] rounded border border-border-subtle">
                          {selectedChildInfo.profile.pluginName}
                        </span>
                      </AppTooltip>
                    )}
                  </div>

                  <div className="text-xs text-foreground-secondary flex items-center gap-[0.625rem] mt-[0.125rem] flex-wrap">
                    <span>
                      {t('matchmaking.adoption.raceLabel')}{' '}
                      <strong className="text-foreground-primary">{selectedChildInfo.profile.race}</strong>
                    </span>
                    <span>•</span>
                    <span>
                      {t('matchmaking.adoption.residenceLabel')}{' '}
                      <strong className="text-foreground-primary">
                        {selectedChildInfo.profile.currentHome || t('matchmaking.adoption.defaultResidence')}
                      </strong>
                    </span>
                    {selectedChildInfo.isAdopted && selectedChildInfo.bioParentName && (
                      <>
                        <span>•</span>
                        <span>
                          {t('matchmaking.adoption.originalBioParentLabel')}{' '}
                          <strong className="text-foreground-primary">{selectedChildInfo.bioParentName}</strong>
                        </span>
                      </>
                    )}
                  </div>
                </div>
              </div>

              {/* Status Pill */}
              <div className="shrink-0 whitespace-nowrap">
                {selectedChildInfo.isBlocked ? (
                  <AppTooltip content={selectedChildInfo.blockedReason || t('matchmaking.adoption.cannotAdoptTooltipFallback')}>
                    <span className="px-[0.75rem] py-[0.375rem] rounded text-xs font-semibold bg-amber-500/20 text-amber-300 border border-amber-500/30 flex items-center gap-[0.375rem]">
                      <AlertCircle className="w-[1em] h-[1em] text-amber-400" />
                      <span>{t('matchmaking.adoption.adoptionBlockedStatus')}</span>
                    </span>
                  </AppTooltip>
                ) : selectedChildInfo.isAdopted || selectedChildInfo.isBiological ? (
                  <span className="px-[0.75rem] py-[0.375rem] rounded text-xs font-semibold bg-accent-soft text-accent-bright border border-border-accent flex items-center gap-[0.375rem]">
                    <Heart className="w-[1em] h-[1em] text-accent" />
                    <span>{t('matchmaking.adoption.hasFamilyStatus')}</span>
                  </span>
                ) : (
                  <span className="px-[0.75rem] py-[0.375rem] rounded text-xs font-semibold bg-status-success-soft text-status-success border border-status-success flex items-center gap-[0.375rem]">
                    <ShieldCheck className="w-[1em] h-[1em]" />
                    <span>{t('matchmaking.adoption.eligibleStatus')}</span>
                  </span>
                )}
              </div>
            </div>

            {/* Sub-Header & Search Parent Filter */}
            <div className="flex flex-wrap items-center justify-between gap-[0.5rem] pt-[0.25rem]">
              <div className="flex items-center gap-[0.375rem]">
                <User className="w-[1.125em] h-[1.125em] text-accent" />
                <h3 className="text-xs font-bold text-foreground-primary uppercase tracking-wider">
                  {t('matchmaking.adoption.selectAdoptiveParentHeader')}
                </h3>
              </div>

              <SearchInput
                value={searchParentQuery}
                placeholder={t('matchmaking.adoption.searchParentPlaceholder')}
                onChange={setSearchParentQuery}
                className="w-[14rem] max-w-full"
              />
            </div>

            {/* Blocked Child Warning Banner */}
            {selectedChildInfo.isBlocked && (
              <div className="p-[0.75rem] rounded-lg bg-amber-500/10 border border-amber-500/30 text-amber-300 text-xs flex flex-wrap items-center justify-between gap-[0.625rem] shadow-sm">
                <div className="flex items-center gap-[0.625rem] min-w-0 flex-1">
                  <AlertCircle className="w-[1.25rem] h-[1.25rem] flex-shrink-0 text-amber-400" />
                  <div className="min-w-0">
                    <span className="font-semibold block">
                      {t('matchmaking.adoption.cannotAdoptTitle', { name: selectedChildInfo.profile.name })}
                    </span>
                    <span className="text-[0.6875rem] text-foreground-muted">
                      {selectedChildInfo.blockedReason || t('matchmaking.adoption.cannotAdoptFallback')}
                    </span>
                  </div>
                </div>
                <div className="flex items-center gap-[0.375rem] shrink-0 flex-wrap">
                  <AppTooltip content={t('settings.children.unblockChildTooltip')}>
                    <button
                      type="button"
                      onClick={() =>
                        confirmUnblockChildProtection({
                          childId: selectedChildInfo.profile.formId,
                          childName: selectedChildInfo.profile.name,
                          reason: selectedChildInfo.blockedReason,
                          isPermanent: selectedChildInfo.blockedIsPermanent,
                          t,
                          onConfirm: () =>
                            setChildQuestProtectionUnblocked(selectedChildInfo.profile.formId, true),
                        })
                      }
                      className="inline-flex items-center gap-[0.25rem] px-[0.5rem] py-[0.25rem] rounded-sm text-[0.6875rem] font-semibold border border-amber-500/50 bg-panel text-amber-300 hover:bg-amber-500/20 transition-colors cursor-pointer"
                    >
                      <ShieldOff className="w-[0.9em] h-[0.9em]" />
                      <span>{t('settings.children.unblockChildButton')}</span>
                    </button>
                  </AppTooltip>
                  {selectedChildInfo.blockedQuestKey && (
                    <AppTooltip content={t('settings.children.ignoreQuestTooltip')}>
                      <button
                        type="button"
                        onClick={() =>
                          confirmIgnoreModQuestProtection({
                            questKey: selectedChildInfo.blockedQuestKey!,
                            questLabel:
                              selectedChildInfo.blockedQuestLabel || selectedChildInfo.blockedQuestKey!,
                            t,
                            onConfirm: () =>
                              setModQuestProtectionIgnored(
                                selectedChildInfo.blockedQuestKey!,
                                selectedChildInfo.blockedQuestLabel || selectedChildInfo.blockedQuestKey!,
                                true,
                              ),
                          })
                        }
                        className="inline-flex items-center gap-[0.25rem] px-[0.5rem] py-[0.25rem] rounded-sm text-[0.6875rem] font-semibold border border-border-subtle bg-panel text-foreground-secondary hover:text-amber-300 hover:border-amber-500/40 transition-colors cursor-pointer"
                      >
                        <Ban className="w-[0.9em] h-[0.9em]" />
                        <span>{t('settings.children.ignoreQuestButton')}</span>
                      </button>
                    </AppTooltip>
                  )}
                </div>
              </div>
            )}

            {/* Zero-Houses Warning Banner */}
            {playerHomes.length === 0 && (
              <div className="p-[0.75rem] rounded-lg bg-amber-500/10 border border-amber-500/30 text-amber-300 text-xs flex items-center gap-[0.625rem] shadow-sm">
                <AlertCircle className="w-[1.25rem] h-[1.25rem] flex-shrink-0 text-amber-400" />
                <div>
                  <span className="font-semibold block">{t('matchmaking.adoption.noHomesWarningTitle')}</span>
                  <span className="text-[0.6875rem] text-foreground-muted">
                    {t('matchmaking.adoption.noHomesWarningDesc')}
                  </span>
                </div>
              </div>
            )}

            {/* List of Adult Candidate NPCs for Adoption */}
            <VirtualList
              key={selectedChildId}
              items={filteredAdults}
              estimateSize={74}
              overscan={8}
              getItemKey={(adult) => adult.key}
              className="flex-1 min-h-0 overflow-y-auto pr-[0.25rem]"
              itemClassName="pb-[0.625rem]"
              renderEmpty={() => (
                <div className="p-[2rem] text-center text-xs text-foreground-muted bg-panel-inset border border-border-subtle rounded-lg space-y-[0.25rem]">
                  <Users className="w-[2em] h-[2em] text-accent/50 mx-auto" />
                  <div className="font-semibold text-foreground-primary">
                    {isLoadingAllNpcs ? t('matchmaking.picker.loadingNpcs') : t('matchmaking.adoption.noAdultsTitle')}
                  </div>
                  {!isLoadingAllNpcs && <div>{t('matchmaking.adoption.noAdultsSubtitle')}</div>}
                </div>
              )}
              renderItem={(adult) => {
                const guardianScore = isGuardianCandidate(adult)
                const isCurrentGuardian = guardianScore > 0
                const bioInfo = getBioParentInfo(adult)
                const isBioParent = Boolean(bioInfo)

                return (
                  <div
                    className={`p-[0.875rem] rounded-md border flex flex-wrap items-center justify-between gap-[0.625rem] transition-all ${
                      isCurrentGuardian
                        ? isBioParent
                          ? 'bg-status-success-soft border-status-success/40'
                          : 'bg-accent-soft/40 border-border-accent'
                        : isBioParent
                        ? 'bg-status-success-soft border-status-success/35 hover:border-status-success/55'
                        : 'obs-plate obs-plate-interactive'
                    }`}
                  >
                    {/* Adult NPC Info */}
                    <div className="flex items-center gap-[0.75rem] min-w-0 flex-1">
                      <div
                        className={`p-[0.5rem] rounded-full border shrink-0 ${
                          isBioParent
                            ? 'bg-status-success-soft text-status-success border-status-success/40'
                            : isCurrentGuardian
                            ? 'bg-accent-soft text-accent border-border-accent'
                            : 'bg-panel-raised text-accent border border-border-subtle'
                        }`}
                      >
                        {isBioParent ? (
                          <Heart className="w-[1.25em] h-[1.25em] text-status-success" />
                        ) : (
                          <User className="w-[1.25em] h-[1.25em]" />
                        )}
                      </div>

                      <div className="min-w-0 flex-1">
                        <div className="text-sm font-bold text-foreground-primary flex items-center gap-[0.375rem] flex-wrap">
                          <span>{adult.name}</span>
                          {adult.badgeLabel && (
                            <span className="text-xs text-foreground-muted font-normal">
                              ({adult.badgeLabel})
                            </span>
                          )}
                          {bioInfo && (
                            <span className="px-[0.375rem] py-[0.0625rem] rounded-sm text-[0.6875rem] font-semibold bg-status-success-soft text-status-success border border-status-success/40 flex items-center gap-[0.25rem] whitespace-nowrap">
                              <Heart className="w-[0.75rem] h-[0.75rem] text-status-success shrink-0" />
                              <span>{bioInfo.label}</span>
                            </span>
                          )}
                        </div>

                        <div className="text-[0.6875rem] text-foreground-muted flex items-center gap-[0.5rem] mt-[0.125rem] flex-wrap">
                          <span className="font-mono">{adult.formId}</span>
                          <span>•</span>
                          <span>
                            {t('matchmaking.adoption.raceLabel')}{' '}
                            <strong className="text-foreground-secondary">{adult.race}</strong>
                          </span>
                          {adult.pluginName && (
                            <>
                              <span>•</span>
                              <AppTooltip content={t('shared.pluginTooltip', { plugin: adult.pluginName })}>
                                <span className="font-mono text-[0.625rem] text-foreground-muted bg-panel-inset px-[0.25rem] py-[0.0625rem] rounded border border-border-subtle">
                                  {adult.pluginName}
                                </span>
                              </AppTooltip>
                            </>
                          )}
                        </div>
                      </div>
                    </div>

                    {/* Adoption Trigger Action */}
                    <div className="shrink-0 whitespace-nowrap">
                      {isCurrentGuardian ? (
                        <span
                          className={`px-[0.75rem] py-[0.375rem] rounded text-xs font-semibold flex items-center gap-[0.25rem] whitespace-nowrap ${
                            isBioParent
                              ? 'bg-status-success-soft text-status-success border border-status-success/40'
                              : 'bg-accent-soft text-accent-bright border border-border-accent'
                          }`}
                        >
                          <ShieldCheck className="w-[1em] h-[1em]" />
                          <span className="whitespace-nowrap">
                            {isBioParent
                              ? t('matchmaking.adoption.bioParentAndGuardian')
                              : t('matchmaking.adoption.currentGuardian')}
                          </span>
                        </span>
                      ) : selectedChildInfo.isBlocked ? (
                        <AppTooltip content={selectedChildInfo.blockedReason || t('matchmaking.adoption.cannotAdoptTooltipFallback')}>
                          <span className="inline-flex">
                            <button
                              disabled
                              className="px-[0.875rem] py-[0.375rem] bg-panel-inset text-foreground-muted font-semibold text-xs rounded border border-border-divider flex items-center gap-[0.375rem] cursor-not-allowed opacity-60 whitespace-nowrap"
                            >
                              <AlertCircle className="w-[1em] h-[1em] text-amber-400" />
                              <span className="whitespace-nowrap">{t('matchmaking.adoption.adoptionBlockedStatus')}</span>
                            </button>
                          </span>
                        </AppTooltip>
                      ) : adult.isPlayer && playerHomes.length === 0 ? (
                        <AppTooltip content={t('matchmaking.adoption.requiresOwnedHomeTooltip')}>
                          <span className="inline-flex">
                            <button
                              disabled
                              className="px-[0.875rem] py-[0.375rem] bg-panel-inset text-foreground-muted font-semibold text-xs rounded border border-border-divider flex items-center gap-[0.375rem] cursor-not-allowed opacity-60 whitespace-nowrap"
                            >
                              <Home className="w-[1em] h-[1em]" />
                              <span className="whitespace-nowrap">{t('matchmaking.adoption.noHomeOwnedButton')}</span>
                            </button>
                          </span>
                        </AppTooltip>
                      ) : (
                        <button
                          onClick={() => handleAdopt(adult)}
                          className={`px-[0.875rem] py-[0.375rem] font-semibold text-xs rounded transition-colors cursor-pointer flex items-center gap-[0.375rem] shadow-sm shrink-0 whitespace-nowrap ${
                            isBioParent
                              ? 'bg-status-success text-foreground-onAccent hover:opacity-90'
                              : 'bg-accent hover:bg-accent-bright text-panel'
                          }`}
                        >
                          <PlusCircle className="w-[1em] h-[1em] shrink-0" />
                          <span className="whitespace-nowrap">
                            {t('matchmaking.adoption.adoptChildButton', { name: selectedChildInfo.profile.name })}
                          </span>
                        </button>
                      )}
                    </div>
                  </div>
                )
              }}
            />
          </>
        ) : (
          <div className="flex-1 flex flex-col items-center justify-center text-center p-[2rem] text-foreground-muted gap-[0.5rem]">
            <Baby className="w-[2.5em] h-[2.5em] text-accent/50" />
            <div className="text-sm font-semibold text-foreground-primary">{t('matchmaking.adoption.noChildSelectedTitle')}</div>
            <div className="text-xs">{t('matchmaking.adoption.noChildSelectedSubtitle')}</div>
          </div>
        )}
      </div>
  )

  const houseModal = houseModalState ? (
    <HouseSelectionModal
      isOpen={houseModalState.isOpen}
      onClose={() => setHouseModalState(null)}
      onSelectHouse={(house) => {
        addChild({
          childId: houseModalState.childId,
          guardianAId: houseModalState.actorA,
          guardianBId: houseModalState.actorB || undefined,
          houseId: house.formId,
          assignSpouseHome: houseModalState.assignSpouseHome,
        })
        setHouseModalState(null)
      }}
      childName={houseModalState.childName}
      spouseName={houseModalState.spouseName}
      houses={housesWithOccupants}
    />
  ) : null

  if (isNarrow) {
    return (
      <div className="flex flex-col h-full min-h-0 gap-[0.625rem] select-none font-ui overflow-hidden">
        <div className="grid grid-cols-2 gap-[0.375rem] shrink-0">
          <button
            type="button"
            onClick={() => setNarrowPane('children')}
            className={`px-[0.625rem] py-[0.4375rem] rounded-sm border text-xs font-semibold inline-flex items-center justify-center gap-[0.375rem] cursor-pointer transition-colors ${
              narrowPane === 'children'
                ? 'bg-accent-soft text-accent-bright border-border-strong shadow-glow'
                : 'bg-panel text-foreground-secondary border-border-divider hover:border-border-accent'
            }`}
          >
            <Baby className="w-[0.95em] h-[0.95em] shrink-0" />
            <span className="truncate">
              {t('matchmaking.adoption.childrenHeader')} ({filteredChildren.length})
            </span>
          </button>
          <button
            type="button"
            onClick={() => setNarrowPane('parents')}
            className={`px-[0.625rem] py-[0.4375rem] rounded-sm border text-xs font-semibold inline-flex items-center justify-center gap-[0.375rem] cursor-pointer transition-colors ${
              narrowPane === 'parents'
                ? 'bg-accent-soft text-accent-bright border-border-strong shadow-glow'
                : 'bg-panel text-foreground-secondary border-border-divider hover:border-border-accent'
            }`}
          >
            <Users className="w-[0.95em] h-[0.95em] shrink-0" />
            <span className="truncate">
              {selectedChildInfo?.profile.name || t('matchmaking.adoption.selectAdoptiveParentHeader')}
            </span>
          </button>
        </div>

        <div className="flex-1 min-h-0 overflow-hidden">
          {narrowPane === 'children' ? childrenPane : parentsPane}
        </div>
        {houseModal}
        <CreateChildModal isOpen={createChildOpen} onClose={() => setCreateChildOpen(false)} />
      </div>
    )
  }

  return (
    <div className="cq-master-detail w-full select-none font-ui">
      {childrenPane}
      {parentsPane}
      {houseModal}
      <CreateChildModal isOpen={createChildOpen} onClose={() => setCreateChildOpen(false)} />
    </div>
  )
}
