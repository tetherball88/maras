import { create } from 'zustand'
import { t } from '../i18n'
import {
  NPCProfile,
  RelationshipPair,
  AffectionData,
  MarasSettings,
  RelationshipStatus,
  PlayerHouse,
  SocialClass,
  SkillType,
  Temperament,
  CompactNPC,
  DataDumpResult,
  AiMatchSuggestion,
  FamilyLifecycleSuggestion,
  MatchmakingSettings,
  MatchmakingOrientation,
  NpcMemoryEntry,
  HouseholdBuffsData,
  ChildRecord,
  CheatingRecord,
  IntegrationWarning,
  WorldChronicleEventPayload,
} from '../types'
import {
  mockNpcProfiles,
  mockRelationships,
  mockChildren,
  mockCheatingRecords,
  mockAffectionData,
  mockHierarchyRanks,
  mockSettings,
  mockPlayerHomes,
  mockAllSkyrimNpcs,
  mockHouseholdBuffs,
  PLAYER_FORM_ID,
} from '../data/mockData'
import { sendMarasAction } from './uiBridge'
import { useNpcHistoryStore } from './useNpcHistoryStore'
import { useDashboardNoticeStore } from './useDashboardNoticeStore'
import { isInGame as checkIsInGame } from '../lib/utils'
import {
  areSameFormId,
  checkRelationshipStatusAvailability,
  getActorDisplayName,
} from '../utils/statusAvailability'
import { maskChildrenMap, maskCheatingAndRelationships } from '../utils/childUtils'

export type { AiMatchSuggestion }

interface MarasState {
  isOpen: boolean
  isInGame: boolean
  isGamePaused: boolean
  nativeHotkeyEnabled: boolean
  statusMsg: string
  activeTab: string
  activeSubSection: string | null

  // NPC Detail Screen State
  npcDetailId: string | null
  npcDetailPreviousContext: { tab: string; subSection: string | null } | null
  npcDetailPartnerId: string | null

  // Matchmaking Modal State
  matchmakingModalOpen: boolean
  matchmakingTargetNpcId: string | null
  matchmakingScanType: 'target' | 'global' | 'family'
  aiSuggestions: AiMatchSuggestion[]
  familySuggestions: FamilyLifecycleSuggestion[]
  familyScanCompletedEmpty: boolean
  isGeneratingAiSuggestions: boolean

  // Legacy Selection & UI states (retained for compatibility)
  selectedNpcId: string | null
  selectedNpcRelationsId: string | null
  matchmakingNpcA: string | null
  matchmakingNpcB: string | null

  // Search state (Matchmaking Tab & Modal round trip to SKSE)
  searchQueryA: string
  searchQueryB: string
  searchQueryModal: string
  searchResultsA: NPCProfile[]
  searchResultsB: NPCProfile[]
  searchResultsModal: NPCProfile[]
  isSearchingA: boolean
  isSearchingB: boolean
  isSearchingModal: boolean

  // All Skyrim NPCs Client Index
  allSkyrimNpcs: CompactNPC[]
  isLoadingAllNpcs: boolean
  setAllSkyrimNpcs: (npcs: CompactNPC[]) => void
  fetchAllSkyrimNpcs: () => void

  // Core Data
  currentGameDay: number
  npcProfiles: Map<string, NPCProfile>
  rawRelationships: RelationshipPair[]
  rawChildren: Map<string, ChildRecord>
  rawCheatingRecords: CheatingRecord[]
  relationships: RelationshipPair[]
  children: Map<string, ChildRecord>
  cheatingRecords: CheatingRecord[]
  chronicleEvents: WorldChronicleEventPayload[]
  affectionData: Map<string, AffectionData>
  hierarchyRanks: [string, string, string]
  playerHomes: PlayerHouse[]
  settings: MarasSettings
  matchmakingSettings: MatchmakingSettings
  householdBuffs: HouseholdBuffsData | null
  isLoadingBuffs: boolean
  setHouseholdBuffs: (buffs: HouseholdBuffsData | null) => void
  fetchHouseholdBuffs: () => void

  // NPC Detail Actions
  openNpcDetail: (npcId: string) => void
  closeNpcDetail: () => void
  setNpcDetailPartnerId: (partnerId: string | null) => void

  // Matchmaking Modal & AI Suggestions Actions
  setMatchmakingModalOpen: (open: boolean, targetNpcId?: string | null) => void
  setMatchmakingScanType: (type: 'target' | 'global' | 'family') => void
  setAiSuggestions: (suggestions: AiMatchSuggestion[]) => void
  setFamilySuggestions: (suggestions: FamilyLifecycleSuggestion[]) => void
  generateAiSuggestions: (npcId: string) => void
  generateGlobalAiSuggestions: (autoApply?: boolean) => void
  runFamilyLifecycleScan: (autoApply?: boolean) => void
  toggleFamilySuggestionSelected: (id: string) => void
  applyFamilySuggestions: () => void
  applySingleFamilySuggestion: (id: string) => void
  generateMatchMemories: (targetFormId: string, partnerFormId: string, targetStatus: string, action?: string) => void
  receiveGeneratedMemories: (data: { partnerFormId: string; memories: NpcMemoryEntry[] }) => void
  toggleAiSuggestionSelected: (formId: string) => void
  updateAiSuggestionStatus: (formId: string, status: RelationshipStatus) => void
  applyAiSuggestions: (npcId: string) => void
  setMatchmakingSettings: (settings: Partial<MatchmakingSettings>) => void
  updateMatchmakingSettings: (settings: Partial<MatchmakingSettings>) => void

  // Teleport & Child Companion Actions
  teleportPlayerToNpc: (npcId: string) => void
  teleportNpcToPlayer: (npcId: string) => void
  fleeChildrenFromCell: () => void
  dismissChildCritter: (npcId: string) => void
  dismissChildPet: (npcId: string) => void
  spawnChild: (childId: string) => void
  growInfant: (childId: string) => void
  sendChildToTraining: (childId: string, trainingClassIndex: number) => void
  completeChildTraining: (childId: string) => void
  handleChildPromoted: (oldId: string, newId: string) => void
  evaluatingChildId: string | null
  evaluateChildSecret: (childId: string) => void

  // General Actions
  setStatusMsg: (msg: string) => void
  setIsOpen: (isOpen: boolean) => void
  setGamePaused: (paused: boolean, skipBridge?: boolean) => void
  toggleGamePaused: () => void
  setNativeHotkeyEnabled: (enabled: boolean) => void
  setActiveTab: (tab: string) => void
  setActiveSubSection: (subSection: string | null) => void
  setSelectedNpcId: (id: string | null) => void
  setSelectedNpcRelationsId: (id: string | null) => void
  setMatchmakingNpcA: (id: string | null) => void
  setMatchmakingNpcB: (id: string | null) => void
  detailPanelOpen: boolean
  setDetailPanelOpen: (open: boolean) => void
  integrationWarnings: IntegrationWarning[]
  dismissedIntegrationWarningIds: string[]
  dismissIntegrationWarning: (id: string) => void
  setPlayerHomes: (homes: PlayerHouse[]) => void
  setSearchQuery: (side: 'a' | 'b' | 'modal', query: string) => void
  setSearchResults: (side: 'a' | 'b' | 'modal', results: any[]) => void

  // Data Mutators
  setLiveGameData: (data: {
    currentGameDay?: number
    npcProfiles?: NPCProfile[]
    relationships?: RelationshipPair[]
    children?: ChildRecord[]
    cheatingRecords?: CheatingRecord[]
    chronicleEvents?: WorldChronicleEventPayload[]
    affectionData?: AffectionData[]
    hierarchyRanks?: [string, string, string]
    playerHomes?: PlayerHouse[]
    integrationWarnings?: IntegrationWarning[]
    settings?: Partial<MarasSettings>
    isGamePaused?: boolean
  }) => void
  updateAffection: (formId: string, value: number, skipBridge?: boolean) => void
  updateNPCProfile: (formId: string, updates: Partial<NPCProfile>, skipBridge?: boolean) => void
  setPairIsOpen: (actorA: string, actorB: string, isOpen: boolean, fromMatchmaking?: boolean) => void
  setHierarchyRank: (formId: string, rankIndex: number) => void
  assignRelationshipStatus: (actorA: string, actorB: string, status: RelationshipStatus, dualMemories?: NpcMemoryEntry[], fromMatchmaking?: boolean) => void
  handleRealtimeStatusChanged: (
    actorA: string,
    actorB: string,
    status: RelationshipStatus,
    isOpen?: boolean,
    actorAProfile?: NPCProfile,
    actorBProfile?: NPCProfile,
  ) => void
  removeRelationship: (actorA: string, actorB: string, fromMatchmaking?: boolean) => void
  addChild: (
    child: {
      childId: string
      guardianAId: string
      guardianBId?: string
      houseId?: string
      assignSpouseHome?: boolean
    },
    skipBridge?: boolean
  ) => void
  createChild: (payload: {
    parentA: string
    parentB: string
    gender: 0 | 1 | 2
    stage: 0 | 1 | 2
    name?: string
    secretFromPartner?: boolean
  }) => void
  removeChild: (childId: string, skipBridge?: boolean) => void
  updateChild: (childId: string, updates: Partial<ChildRecord>, skipBridge?: boolean) => void
  relocateFamilyUnit: (params: { childId: string; home: string; coParentId?: string; siblingIds?: string[] }) => void
  setPaternitySecretEdges: (childId: string, isSecretForBioFather: boolean, isSecretForPartner: boolean, isPregnancySecretForPartner?: boolean) => void
  setChildQuestProtectionUnblocked: (childId: string, unblocked: boolean) => void
  setModQuestProtectionIgnored: (questKey: string, questLabel: string, ignored: boolean) => void
  updateSetting: <K extends keyof MarasSettings>(key: K, value: MarasSettings[K]) => void

  // Diagnostics & Data Export
  isDumpingData: boolean
  lastDumpResult: DataDumpResult | null
  dumpData: () => void
  setIsDumpingData: (isDumping: boolean) => void
  setLastDumpResult: (result: DataDumpResult | null) => void

  isDumpingNPCIndex: boolean
  lastNPCIndexDumpResult: DataDumpResult | null
  dumpNPCIndex: () => void
  setIsDumpingNPCIndex: (isDumping: boolean) => void
  setLastNPCIndexDumpResult: (result: DataDumpResult | null) => void

  closeUi: () => void
  resetSessionState: () => void
  refreshData: () => void
  logTestSignal: () => void
}

const isGameBuild = checkIsInGame()

if (!isGameBuild && typeof window !== 'undefined' && typeof fetch === 'function') {
  fetch('./__dev/trainingCatalog.json')
    .then((r) => (r.ok ? r.json() : null))
    .then((catalog) => {
      if (Array.isArray(catalog)) {
        useMarasStore.setState((state) => ({
          settings: { ...state.settings, trainingCatalog: catalog },
        }))
      }
    })
    .catch(() => {})
}

const initialNpcMap = new Map<string, NPCProfile>()
if (!isGameBuild) {
  mockNpcProfiles.forEach((npc) => initialNpcMap.set(npc.formId, npc))
}

const initialAffectionMap = new Map<string, AffectionData>()
if (!isGameBuild) {
  mockAffectionData.forEach((aff) => initialAffectionMap.set(aff.formId, aff))
}

const initialChildMap = new Map<string, ChildRecord>()
if (!isGameBuild) {
  mockChildren.forEach((c) => initialChildMap.set(c.childId, c))
}

function computeVisibleSecretsState(
  rawRelationships: RelationshipPair[],
  rawChildren: Map<string, ChildRecord>,
  rawCheatingRecords: CheatingRecord[],
  revealSecrets: boolean,
  npcProfiles: Map<string, NPCProfile>,
) {
  const { relationships, cheatingRecords } = maskCheatingAndRelationships(
    rawRelationships,
    rawCheatingRecords,
    revealSecrets,
  )
  const children = maskChildrenMap(rawChildren, revealSecrets, npcProfiles)
  return {
    rawRelationships,
    rawChildren,
    rawCheatingRecords,
    relationships,
    children,
    cheatingRecords,
  }
}

const initialVisibleSecretsState = computeVisibleSecretsState(
  isGameBuild ? [] : mockRelationships,
  initialChildMap,
  isGameBuild ? [] : mockCheatingRecords,
  Boolean(mockSettings.revealSecretsInUI),
  initialNpcMap,
)

// Timers and pending state for debounced bridge updates
const setAffectionDebounceTimers = new Map<string, ReturnType<typeof setTimeout>>()
const pendingAffectionUpdates = new Map<string, number>()

let matchmakingSettingsDebounceTimer: ReturnType<typeof setTimeout> | null = null
let pendingMatchmakingSettingsUpdates: Partial<MatchmakingSettings> = {}

const updateSettingDebounceTimers = new Map<string, ReturnType<typeof setTimeout>>()
const pendingSettingUpdates = new Map<string, any>()

let allNpcsLoadSafetyTimer: ReturnType<typeof setTimeout> | null = null

export function discardPendingDebouncedActions() {
  if (matchmakingSettingsDebounceTimer) {
    clearTimeout(matchmakingSettingsDebounceTimer)
    matchmakingSettingsDebounceTimer = null
  }
  pendingMatchmakingSettingsUpdates = {}

  for (const [, timer] of updateSettingDebounceTimers.entries()) {
    clearTimeout(timer)
  }
  updateSettingDebounceTimers.clear()
  pendingSettingUpdates.clear()

  for (const [, timer] of setAffectionDebounceTimers.entries()) {
    clearTimeout(timer)
  }
  setAffectionDebounceTimers.clear()
  pendingAffectionUpdates.clear()

  if (allNpcsLoadSafetyTimer) {
    clearTimeout(allNpcsLoadSafetyTimer)
    allNpcsLoadSafetyTimer = null
  }
}

export function flushAllPendingDebouncedActions() {
  // 1. Flush pending Matchmaking Settings
  if (matchmakingSettingsDebounceTimer) {
    clearTimeout(matchmakingSettingsDebounceTimer)
    matchmakingSettingsDebounceTimer = null
  }
  if (Object.keys(pendingMatchmakingSettingsUpdates).length > 0) {
    const updates = { ...pendingMatchmakingSettingsUpdates }
    pendingMatchmakingSettingsUpdates = {}
    sendMarasAction('updateMatchmakingSettings', updates)
  }

  // 2. Flush pending General Settings
  for (const [, timer] of updateSettingDebounceTimers.entries()) {
    clearTimeout(timer)
  }
  updateSettingDebounceTimers.clear()
  for (const [key, value] of pendingSettingUpdates.entries()) {
    sendMarasAction('updateSetting', { key, value })
  }
  pendingSettingUpdates.clear()

  // 3. Flush pending Affection changes
  for (const [, timer] of setAffectionDebounceTimers.entries()) {
    clearTimeout(timer)
  }
  setAffectionDebounceTimers.clear()
  for (const [formId, value] of pendingAffectionUpdates.entries()) {
    sendMarasAction('setAffection', { formId, value })
  }
  pendingAffectionUpdates.clear()
}

export const useMarasStore = create<MarasState>((set, get) => ({
  isOpen: !isGameBuild,
  isInGame: isGameBuild,
  isGamePaused: !isGameBuild && Boolean(mockSettings.autoPauseOnOpen),
  nativeHotkeyEnabled: true,
  statusMsg: isGameBuild ? t('store.status.coreActive') : t('store.status.devMode'),
  activeTab: 'overview',
  activeSubSection: 'dashboard',
  integrationWarnings: [],
  dismissedIntegrationWarningIds: [],

  // NPC Detail Screen State
  npcDetailId: null,
  npcDetailPreviousContext: null,
  npcDetailPartnerId: null,
  evaluatingChildId: null,

  // Matchmaking Modal State
  matchmakingModalOpen: false,
  matchmakingTargetNpcId: null,
  matchmakingScanType: 'target',
  aiSuggestions: [],
  familySuggestions: [],
  familyScanCompletedEmpty: false,
  isGeneratingAiSuggestions: false,

  selectedNpcId: null,
  selectedNpcRelationsId: PLAYER_FORM_ID,
  matchmakingNpcA: null,
  matchmakingNpcB: null,
  detailPanelOpen: false,

  searchQueryA: '',
  searchQueryB: '',
  searchQueryModal: '',
  searchResultsA: [],
  searchResultsB: [],
  searchResultsModal: [],
  isSearchingA: false,
  isSearchingB: false,
  isSearchingModal: false,

  allSkyrimNpcs: isGameBuild ? [] : mockAllSkyrimNpcs,
  isLoadingAllNpcs: false,

  currentGameDay: isGameBuild ? 0 : 60.5,
  npcProfiles: initialNpcMap,
  ...initialVisibleSecretsState,
  chronicleEvents: [],
  affectionData: initialAffectionMap,
  hierarchyRanks: isGameBuild ? ['', '', ''] : mockHierarchyRanks,
  playerHomes: isGameBuild ? [] : mockPlayerHomes,
  settings: mockSettings,
  matchmakingSettings: {
    enabled: mockSettings.matchmakingEnabled ?? true,
    intervalDays: mockSettings.matchmakingIntervalDays ?? 5,
    maxSuggestions: mockSettings.matchmakingMaxSuggestions ?? 5,
    npcCooldownDays: mockSettings.matchmakingNpcCooldownDays ?? 14,
    allowBreakups: mockSettings.matchmakingAllowBreakups ?? true,
    allowOpenClose: mockSettings.matchmakingAllowOpenClose ?? true,
    allowCheating: mockSettings.matchmakingAllowCheating ?? true,
    orientation: (mockSettings.matchmakingOrientation as MatchmakingOrientation) ?? MatchmakingOrientation.Heterosexual,
    useLLM: true,
    generateMemories: true,
    evaluationStep: true,
    confirmResults: mockSettings.matchmakingConfirmResults ?? false,
    diceRollChanceNewDating: 22,
    diceRollChanceNewEngaged: 17,
    diceRollChanceNewLoverAllowed: 17,
    diceRollChanceNewLoverCheating: 6,
    diceRollChanceAdvance: 22,
    diceRollChanceBreakup: 11,
    diceRollChanceOpenClose: 5,
    playerPartnerCheatingAgencyEnabled: mockSettings.playerPartnerCheatingAgencyEnabled ?? true,
    playerPartnerOpenRelAgencyEnabled: mockSettings.playerPartnerOpenRelAgencyEnabled ?? true,
    playerPartnerCheatingChanceMultiplier: mockSettings.playerPartnerCheatingChanceMultiplier ?? 1.0,
    playerPartnerCheatingMaxRollCap: mockSettings.playerPartnerCheatingMaxRollCap ?? 65,
    playerPartnerCheatingMaxSecretLovers: mockSettings.playerPartnerCheatingMaxSecretLovers ?? 1,
    playerPartnerCheatingAllowWhenHappy: mockSettings.playerPartnerCheatingAllowWhenHappy ?? false,
    playerPartnerCheatingEnableNeglect: mockSettings.playerPartnerCheatingEnableNeglect ?? true,
    playerPartnerCheatingEnableRevenge: mockSettings.playerPartnerCheatingEnableRevenge ?? true,
    playerPartnerCheatingEnableHierarchy: mockSettings.playerPartnerCheatingEnableHierarchy ?? true,
    playerPartnerCheatingEnableChildrenAnchor: mockSettings.playerPartnerCheatingEnableChildrenAnchor ?? true,
    playerPartnerCheatingUseLLM: mockSettings.playerPartnerCheatingUseLLM ?? true,
    playerPartnerCheatingConfirmResults: mockSettings.playerPartnerCheatingConfirmResults ?? false,
    lonelinessThresholdDays: mockSettings.lonelinessThresholdDays ?? 2,
    playerPartnerAgencyOpenLoverChanceMultiplier: mockSettings.playerPartnerAgencyOpenLoverChanceMultiplier ?? 1.0,
    playerPartnerAgencyBreakupChanceMultiplier: mockSettings.playerPartnerAgencyBreakupChanceMultiplier ?? 1.0,
    playerPartnerAgencyEnableForceGreets: mockSettings.playerPartnerAgencyEnableForceGreets ?? true,
    playerPartnerAgencyEnableHomeArrivalEvents: mockSettings.playerPartnerAgencyEnableHomeArrivalEvents ?? true,
    multLonelinessDecayStart: mockSettings.multLonelinessDecayStart ?? 1.0,
    multPartnerAgencyScanInterval: mockSettings.multPartnerAgencyScanInterval ?? 1.5,
    multRecentAttentionWindow: mockSettings.multRecentAttentionWindow ?? 1.0,
    multVeryRecentVisitWindow: mockSettings.multVeryRecentVisitWindow ?? 0.5,
    multNeglectGrowthStart: mockSettings.multNeglectGrowthStart ?? 1.0,
    multContentNeglectStart: mockSettings.multContentNeglectStart ?? 2.0,
    multProlongedAbsencePenalty: mockSettings.multProlongedAbsencePenalty ?? 2.0,
    multAffairTalkingEscalation: mockSettings.multAffairTalkingEscalation ?? 2.0,
    multMinSideFlingAgeForBreakup: mockSettings.multMinSideFlingAgeForBreakup ?? 1.5,
    multPartnerIntentTTL: mockSettings.multPartnerIntentTTL ?? 2.0,
    multHomeArrivalCooldown: mockSettings.multHomeArrivalCooldown ?? 1.0,
    multAffairFatigueStart: mockSettings.multAffairFatigueStart ?? 5.0,
    multRomanticAttendedBreakup: mockSettings.multRomanticAttendedBreakup ?? 1.5,
    multSuggestOpenNeglectMin: mockSettings.multSuggestOpenNeglectMin ?? 2.0,
  },

  householdBuffs: isGameBuild ? null : mockHouseholdBuffs,
  isLoadingBuffs: false,
  setHouseholdBuffs: (buffs: HouseholdBuffsData | null) => set({ householdBuffs: buffs, isLoadingBuffs: false }),
  fetchHouseholdBuffs: () => {
    if (checkIsInGame()) {
      set({ isLoadingBuffs: true })
      sendMarasAction('fetchHouseholdBuffs')
    } else {
      set({ householdBuffs: mockHouseholdBuffs, isLoadingBuffs: false })
    }
  },

  isDumpingData: false,
  lastDumpResult: null,
  isDumpingNPCIndex: false,
  lastNPCIndexDumpResult: null,

  // NPC Detail Navigation
  openNpcDetail: (npcId: string) => {
    const { activeTab, activeSubSection, npcDetailId } = get()
    if (!npcDetailId) {
      set({
        npcDetailPreviousContext: { tab: activeTab, subSection: activeSubSection },
      })
    }
    sendMarasAction('fetchNPCDetail', { formId: npcId })
    set({
      npcDetailId: npcId,
      npcDetailPartnerId: null,
      selectedNpcId: npcId,
    })
  },

  closeNpcDetail: () => {
    const { npcDetailPreviousContext } = get()
    if (npcDetailPreviousContext) {
      set({
        activeTab: npcDetailPreviousContext.tab,
        activeSubSection: npcDetailPreviousContext.subSection,
      })
    }
    set({
      npcDetailId: null,
      npcDetailPartnerId: null,
      npcDetailPreviousContext: null,
      selectedNpcId: null,
    })
  },

  setNpcDetailPartnerId: (partnerId: string | null) => {
    if (partnerId) {
      sendMarasAction('fetchNPCDetail', { formId: partnerId })
    }
    set({ npcDetailPartnerId: partnerId })
  },

  // Matchmaking Modal & AI Suggestions Actions
  setMatchmakingModalOpen: (open: boolean, targetNpcId = null) => {
    set({
      matchmakingModalOpen: open,
      matchmakingTargetNpcId: targetNpcId || get().npcDetailId,
      matchmakingScanType: 'target',
      aiSuggestions: open ? get().aiSuggestions : [],
      searchResultsModal: [],
      isSearchingModal: false,
      searchQueryModal: '',
    })
  },

  setMatchmakingScanType: (type: 'target' | 'global' | 'family') => {
    set({ matchmakingScanType: type })
  },

  setAiSuggestions: (suggestions: AiMatchSuggestion[]) => {
    set({ aiSuggestions: suggestions, isGeneratingAiSuggestions: false })
  },

  setFamilySuggestions: (suggestions: FamilyLifecycleSuggestion[]) => {
    set({
      familySuggestions: suggestions,
      familyScanCompletedEmpty: suggestions.length === 0,
      isGeneratingAiSuggestions: false,
    })
  },

  setMatchmakingSettings: (settings: Partial<MatchmakingSettings>) => {
    set((state) => ({
      matchmakingSettings: { ...state.matchmakingSettings, ...settings },
    }))
  },

  updateMatchmakingSettings: (settings: Partial<MatchmakingSettings>) => {
    // 1. Update React state immediately for responsive, fluid UI interaction
    set((state) => ({
      matchmakingSettings: { ...state.matchmakingSettings, ...settings },
    }))

    // 2. Accumulate pending updates
    pendingMatchmakingSettingsUpdates = {
      ...pendingMatchmakingSettingsUpdates,
      ...settings,
    }

    // 3. Debounce dispatching action to C++ bridge (300ms)
    if (matchmakingSettingsDebounceTimer) {
      clearTimeout(matchmakingSettingsDebounceTimer)
    }

    matchmakingSettingsDebounceTimer = setTimeout(() => {
      if (matchmakingSettingsDebounceTimer) {
        matchmakingSettingsDebounceTimer = null
      }
      if (Object.keys(pendingMatchmakingSettingsUpdates).length > 0) {
        const updates = { ...pendingMatchmakingSettingsUpdates }
        pendingMatchmakingSettingsUpdates = {}
        sendMarasAction('updateMatchmakingSettings', updates)
      }
    }, 300)
  },

  generateAiSuggestions: (npcId: string) => {
    const { settings, isInGame } = get()
    // Explicitly check SkyrimNet availability
    if (!settings.hasSkyrimNet) return

    // Ensure latest settings are pushed to backend before scan starts
    flushAllPendingDebouncedActions()

    set({ isGeneratingAiSuggestions: true, aiSuggestions: [], matchmakingScanType: 'target', matchmakingTargetNpcId: npcId })
    sendMarasAction('skyrimNetMatchSuggest', { formId: npcId })

    if (!isInGame) {
      // Mock AI suggestions for dev standalone mode
      setTimeout(() => {
        const { npcProfiles, matchmakingSettings } = get()
        const targetProfile = npcProfiles.get(npcId)
        const targetGender = targetProfile?.gender ?? 'male'
        const orientation = matchmakingSettings.orientation ?? MatchmakingOrientation.Heterosexual

        let available = Array.from(npcProfiles.values()).filter(
          (n) => n.formId !== npcId && n.formId !== PLAYER_FORM_ID,
        )

        if (orientation === MatchmakingOrientation.Heterosexual) {
          available = available.filter((n) => (n.gender ?? 'male') !== targetGender)
        } else if (orientation === MatchmakingOrientation.Homosexual) {
          available = available.filter((n) => (n.gender ?? 'male') === targetGender)
        } else if (orientation === MatchmakingOrientation.Gay) {
          available = targetGender === 'male' ? available.filter((n) => (n.gender ?? 'male') === 'male') : []
        } else if (orientation === MatchmakingOrientation.Lesbian) {
          available = targetGender === 'female' ? available.filter((n) => (n.gender ?? 'male') === 'female') : []
        } else if (orientation === MatchmakingOrientation.HeteroAndGay) {
          if (targetGender === 'female') {
            available = available.filter((n) => (n.gender ?? 'male') === 'male')
          }
        } else if (orientation === MatchmakingOrientation.HeteroAndLesbian) {
          if (targetGender === 'male') {
            available = available.filter((n) => (n.gender ?? 'male') === 'female')
          }
        }
        const mockReasonings = [
          'SkyrimNet AI context reveals exceptional personality harmony & shared social values. High romantic potential.',
          'Strong alignment in skill specialization and faction lore. High affection growth multiplier.',
          'Favorable temperament compatibility. Shared background provides solid relationship foundation.',
        ]
        const mockMemories = [
          'They shared stories over mead at the local tavern, discovering a mutual passion for adventuring.',
          'After fighting side by side against bandits, a deep bond of trust and affection began to blossom.',
          'A quiet moment in the temple of Mara sparked conversations about the future and shared dreams.',
        ]
        const mockTags = [
          ['#RomanticSynergy', '#SharedValues', '#HighAffection'],
          ['#SkillHarmony', '#LoreCompatible', '#HighLoyalty'],
          ['#TemperamentMatch', '#GrowingAffinity', '#StablePair'],
        ]
        const mockScores = [96, 88, 79]

        const mockResults: AiMatchSuggestion[] = available.slice(0, 3).map((npc, idx) => ({
          formId: npc.formId,
          name: npc.name,
          action: idx === 0 ? 'new' : 'advance',
          targetStatus: idx === 0 ? 'dating' : 'lover',
          suggestedStatus: idx === 0 ? RelationshipStatus.Dating : RelationshipStatus.Lover,
          selected: true,
          compatibilityScore: mockScores[idx % mockScores.length],
          reasoning: mockReasonings[idx % mockReasonings.length],
          memory: mockMemories[idx % mockMemories.length],
          synergyTags: mockTags[idx % mockTags.length],
        }))
        set({ aiSuggestions: mockResults, isGeneratingAiSuggestions: false })
      }, 800)
    } else {
      // Safety timeout: clear spinner if SkyrimNet fails to respond within 30s
      setTimeout(() => {
        if (get().isGeneratingAiSuggestions) {
          console.warn('[MarasStore] Matchmaking request timed out after 30s')
          set({ isGeneratingAiSuggestions: false })
          get().setStatusMsg(t('store.status.matchmakingTimeout'))
        }
      }, 30000)
    }
  },

  generateGlobalAiSuggestions: (autoApply = false) => {
    const { settings, isInGame } = get()
    if (!settings.hasSkyrimNet) {
      set({ isGeneratingAiSuggestions: false })
      get().setStatusMsg(t('store.status.skyrimNetUnavailable'))
      return
    }

    // Ensure latest settings are pushed to backend before scan starts
    flushAllPendingDebouncedActions()

    set({ isGeneratingAiSuggestions: true, aiSuggestions: [], matchmakingScanType: 'global' })
    sendMarasAction('skyrimNetGlobalMatchSuggest', { autoApply })

    if (isInGame) {
      setTimeout(() => {
        if (get().isGeneratingAiSuggestions) {
          console.warn('[MarasStore] Global matchmaking scan timed out after 45s')
          set({ isGeneratingAiSuggestions: false })
          get().setStatusMsg(t('store.status.globalMatchmakingTimeout'))
        }
      }, 45000)
    } else {
      setTimeout(() => {
        const { allSkyrimNpcs } = get()
        const eligible = allSkyrimNpcs.filter((n) => !n.isChild && n.formId !== PLAYER_FORM_ID)
        const mockResults: AiMatchSuggestion[] = []
        if (eligible.length >= 2) {
          mockResults.push({
            formId: eligible[1].formId,
            name: eligible[1].name,
            actorAFormId: eligible[0].formId,
            actorAName: eligible[0].name,
            action: 'new',
            targetStatus: 'dating',
            suggestedStatus: RelationshipStatus.Dating,
            selected: true,
            compatibilityScore: 92,
            reasoning: 'Both frequent the market and have compatible trade backgrounds in Skyrim.',
            memory: 'Met during a festival in the town square and bonded over shared stories.',
            synergyTags: ['#WorldScan', '#RomanticSynergy'],
          })
        }
        set({ aiSuggestions: mockResults, isGeneratingAiSuggestions: false })
      }, 800)
    }
  },

  runFamilyLifecycleScan: (autoApply = false) => {
    const { isInGame } = get()
    flushAllPendingDebouncedActions()
    set({
      isGeneratingAiSuggestions: true,
      familySuggestions: [],
      familyScanCompletedEmpty: false,
      matchmakingScanType: 'family',
    })
    sendMarasAction('runFamilyLifecycleScan', { autoApply })

    if (isInGame) {
      setTimeout(() => {
        if (get().isGeneratingAiSuggestions && get().matchmakingScanType === 'family') {
          console.warn('[MarasStore] World family lifecycle scan timed out after 45s')
          set({ isGeneratingAiSuggestions: false })
          get().setStatusMsg(t('store.status.familyLifecycleTimeout'))
        }
      }, 45000)
    } else {
      setTimeout(() => {
        const { allSkyrimNpcs } = get()
        const females = allSkyrimNpcs.filter((n) => !n.isChild && n.formId !== PLAYER_FORM_ID && n.gender === 'female')
        const males = allSkyrimNpcs.filter((n) => !n.isChild && n.formId !== PLAYER_FORM_ID && n.gender === 'male')
        const mockResults: FamilyLifecycleSuggestion[] = []
        if (females.length > 0 && males.length > 0) {
          mockResults.push({
            id: 'birth_0',
            kind: 'birth',
            selected: true,
            motherFormId: females[0].formId,
            motherName: females[0].name,
            fatherFormId: males[0].formId,
            fatherName: males[0].name,
            relationshipStatus: 'married',
            reason: 'Settled couple ready to welcome their first child together.',
          })
        }
        set({
          familySuggestions: mockResults,
          familyScanCompletedEmpty: mockResults.length === 0,
          isGeneratingAiSuggestions: false,
        })
      }, 600)
    }
  },

  toggleFamilySuggestionSelected: (id: string) => {
    set((state) => ({
      familySuggestions: state.familySuggestions.map((s) =>
        s.id === id ? { ...s, selected: !s.selected } : s,
      ),
    }))
  },

  applyFamilySuggestions: () => {
    const { familySuggestions } = get()
    const selected = familySuggestions.filter((s) => s.selected)
    if (selected.length === 0) return
    selected.forEach((s) => {
      sendMarasAction('applyFamilyLifecycleSuggestion', {
        id: s.id,
        kind: s.kind,
        motherFormId: s.motherFormId,
        fatherFormId: s.fatherFormId,
        childFormId: s.childFormId,
        trainingClassIndex: s.trainingClassIndex,
        reason: s.reason,
      })
    })
    const remaining = familySuggestions.filter((s) => !s.selected)
    set({
      familySuggestions: remaining,
      familyScanCompletedEmpty: false,
      statusMsg: t('store.status.familyLifecycleApplied', { count: selected.length }),
    })
  },

  applySingleFamilySuggestion: (id: string) => {
    const { familySuggestions } = get()
    const item = familySuggestions.find((s) => s.id === id)
    if (!item) return
    sendMarasAction('applyFamilyLifecycleSuggestion', {
      id: item.id,
      kind: item.kind,
      motherFormId: item.motherFormId,
      fatherFormId: item.fatherFormId,
      childFormId: item.childFormId,
      trainingClassIndex: item.trainingClassIndex,
      reason: item.reason,
    })
    set({
      familySuggestions: familySuggestions.filter((s) => s.id !== id),
      familyScanCompletedEmpty: false,
      statusMsg: t('store.status.familyLifecycleApplied', { count: 1 }),
    })
  },

  generateMatchMemories: (targetFormId: string, partnerFormId: string, targetStatus: string, action?: string) => {
    const { settings, isInGame } = get()
    if (!settings.hasSkyrimNet) return

    set((state) => ({
      aiSuggestions: state.aiSuggestions.map((s) =>
        s.formId === partnerFormId ? { ...s, isGeneratingMemory: true } : s,
      ),
    }))

    sendMarasAction('generateMatchMemories', {
      targetFormId,
      partnerFormId,
      targetStatus,
      action: action || 'new',
    })

    if (isInGame) {
      // Safety timeout: clear memory spinner if response is not received within 30s
      setTimeout(() => {
        set((state) => ({
          aiSuggestions: state.aiSuggestions.map((s) =>
            s.formId === partnerFormId && s.isGeneratingMemory
              ? { ...s, isGeneratingMemory: false }
              : s,
          ),
        }))
      }, 30000)
    }

    if (!isInGame) {
      setTimeout(() => {
        const { npcProfiles } = get()
        const nameA = npcProfiles.get(targetFormId)?.name || 'Target'
        const nameB = npcProfiles.get(partnerFormId)?.name || 'Partner'
        const mockDual: NpcMemoryEntry[] = [
          {
            actor: nameA,
            actorFormId: targetFormId,
            content: `I spoke with ${nameB} at length in Skyrim. A mutual understanding and deep affection began taking root between us.`,
            location: 'The Bannered Mare in Whiterun',
            emotion: 'joyful',
            importance_score: 0.75,
            tags: [nameA.toLowerCase(), nameB.toLowerCase(), 'romance', targetStatus.toLowerCase()],
            type: 'RELATIONSHIP',
          },
          {
            actor: nameB,
            actorFormId: partnerFormId,
            content: `Had a memorable encounter with ${nameA} in Whiterun. Their presence brought warmth and the promise of a shared future.`,
            location: 'The Bannered Mare in Whiterun',
            emotion: 'content',
            importance_score: 0.75,
            tags: [nameA.toLowerCase(), nameB.toLowerCase(), 'romance', targetStatus.toLowerCase()],
            type: 'RELATIONSHIP',
          },
        ]
        get().receiveGeneratedMemories({ partnerFormId, memories: mockDual })
      }, 800)
    }
  },

  receiveGeneratedMemories: (data: { partnerFormId: string; memories: NpcMemoryEntry[] }) => {
    set((state) => ({
      aiSuggestions: state.aiSuggestions.map((s) =>
        s.formId === data.partnerFormId
          ? { ...s, dualMemories: data.memories, isGeneratingMemory: false }
          : s,
      ),
    }))
  },

  toggleAiSuggestionSelected: (formId: string) => {
    set((state) => ({
      aiSuggestions: state.aiSuggestions.map((s) =>
        s.formId === formId ? { ...s, selected: !s.selected } : s,
      ),
    }))
  },

  updateAiSuggestionStatus: (formId: string, status: RelationshipStatus) => {
    set((state) => ({
      aiSuggestions: state.aiSuggestions.map((s) =>
        s.formId === formId ? { ...s, suggestedStatus: status } : s,
      ),
    }))
  },

  applyAiSuggestions: (npcId?: string) => {
    const { aiSuggestions, assignRelationshipStatus, setPairIsOpen } = get()
    const selected = aiSuggestions.filter((s) => s.selected)
    selected.forEach((s) => {
      const primaryActor = s.actorAFormId || npcId
      if (!primaryActor || !s.formId) return
      if (s.action === 'open') {
        setPairIsOpen(primaryActor, s.formId, true, true)
      } else if (s.action === 'close') {
        setPairIsOpen(primaryActor, s.formId, false, true)
      } else {
        assignRelationshipStatus(primaryActor, s.formId, s.suggestedStatus, s.dualMemories, true)
      }
    })
    set({ matchmakingModalOpen: false, aiSuggestions: [] })
  },

  // Teleport & Child Companion Actions
  teleportPlayerToNpc: (npcId: string) => {
    sendMarasAction('teleportPlayerToNpc', { formId: npcId })
    set({ statusMsg: t('store.status.teleportingPlayerToNpc', { formId: npcId }) })
  },

  teleportNpcToPlayer: (npcId: string) => {
    sendMarasAction('teleportNpcToPlayer', { formId: npcId })
    set({ statusMsg: t('store.status.teleportingNpcToPlayer', { formId: npcId }) })
  },

  fleeChildrenFromCell: () => {
    sendMarasAction('fleeChildrenFromCell', {})
    set({ statusMsg: t('store.status.fleeingChildren') })
  },

  dismissChildCritter: (npcId: string) => {
    sendMarasAction('dismissChildCritter', { formId: npcId })
    set({ statusMsg: t('store.status.dismissingCritter', { formId: npcId }) })
  },

  dismissChildPet: (npcId: string) => {
    sendMarasAction('dismissChildPet', { formId: npcId })
    set({ statusMsg: t('store.status.dismissingPet', { formId: npcId }) })
  },

  growInfant: (childId: string) => {
    sendMarasAction('growInfant', { childId })
    set({ statusMsg: t('store.status.growingInfant', { childId }) })
  },

  spawnChild: (childId: string) => {
    sendMarasAction('spawnChild', { childId })
    set({ statusMsg: t('store.status.spawningChild', { childId }) })

    if (typeof window !== 'undefined' && !window.marasAction) {
      setTimeout(() => {
        set((state) => {
          const newChildren = new Map(state.rawChildren)
          const child = newChildren.get(childId)
          const newProfiles = new Map(state.npcProfiles)
          const profile = newProfiles.get(childId)

          if (child) {
            newChildren.set(childId, {
              ...child,
              hasRefID: true,
              isEphemeral: false,
            })
          }
          if (profile) {
            newProfiles.set(childId, {
              ...profile,
              hasRefID: true,
              isEphemeral: false,
            })
          }

          return {
            ...computeVisibleSecretsState(
              state.rawRelationships,
              newChildren,
              state.rawCheatingRecords,
              Boolean(state.settings.revealSecretsInUI),
              newProfiles,
            ),
            npcProfiles: newProfiles,
            statusMsg: t('store.status.childSpawnedSuccess', { childId }),
          }
        })
      }, 300)
    }
  },

  handleChildPromoted: (oldId: string, newId: string) => {
    const isSyntheticTarget = newId.toUpperCase().startsWith('FF7')
    set((state) => {
      const newChildren = new Map(state.rawChildren)
      const oldChild = newChildren.get(oldId)
      if (oldChild) {
        newChildren.delete(oldId)
        newChildren.set(newId, {
          ...oldChild,
          childId: newId,
          hasRefID: !isSyntheticTarget,
          isEphemeral: isSyntheticTarget,
        })
      }
      const newProfiles = new Map(state.npcProfiles)
      const oldProf = newProfiles.get(oldId)
      if (oldProf) {
        newProfiles.delete(oldId)
        newProfiles.set(newId, {
          ...oldProf,
          formId: newId,
          hasRefID: !isSyntheticTarget,
          isEphemeral: isSyntheticTarget,
        })
      }
      return {
        ...computeVisibleSecretsState(
          state.rawRelationships,
          newChildren,
          state.rawCheatingRecords,
          Boolean(state.settings.revealSecretsInUI),
          newProfiles,
        ),
        npcProfiles: newProfiles,
        npcDetailId: state.npcDetailId === oldId ? newId : state.npcDetailId,
        selectedNpcId: state.selectedNpcId === oldId ? newId : state.selectedNpcId,
        statusMsg: isSyntheticTarget
          ? t('store.status.childSentToTraining')
          : t('store.status.childSpawned'),
      }
    })
    if (get().isOpen) {
      sendMarasAction('fetchNPCDetail', { formId: newId })
      sendMarasAction('fetchOverview')
    }
  },

  sendChildToTraining: (childId: string, trainingClassIndex: number) => {
    sendMarasAction('sendChildToTraining', { childId, trainingClassIndex })
    set({ statusMsg: t('store.status.sendingChildToTraining', { childId }) })

    if (typeof window !== 'undefined' && !window.marasAction) {
      const TRAINING_INFO = [
        { className: 'Mage', location: 'College of Winterhold' },
        { className: 'Warrior', location: 'Jorrvaskr' },
        { className: 'Thief', location: 'The Cistern' },
        { className: 'Assassin', location: 'The Sanctuary' },
        { className: 'Bard', location: 'The Bards College' },
        { className: 'Stormcloak', location: 'Palace of the Kings' },
        { className: 'Legionnaire', location: 'Castle Dour' },
        { className: 'Dragon Slayer', location: 'Sky Haven Temple' },
        { className: 'Dawnguard', location: 'Fort Dawnguard' },
        { className: 'Necromancer', location: 'College of Whispers' },
        { className: 'Vigilant', location: "Stendarr's Beacon" },
      ]
      const info = TRAINING_INFO[trainingClassIndex] || TRAINING_INFO[1]
      setTimeout(() => {
        set((state) => {
          const newChildren = new Map(state.rawChildren)
          const child = newChildren.get(childId)
          const newProfiles = new Map(state.npcProfiles)
          const profile = newProfiles.get(childId)

          if (child) {
            newChildren.set(childId, {
              ...child,
              stage: 'training',
              hasRefID: false,
              isEphemeral: true,
              trainingClassIndex,
              trainingClassName: info.className,
              trainingLocation: info.location,
              trainingStartGameDay: state.currentGameDay,
            })
          }
          if (profile) {
            newProfiles.set(childId, {
              ...profile,
              stage: 'training',
              hasRefID: false,
              isEphemeral: true,
              trainingClassIndex,
              trainingClassName: info.className,
              trainingLocation: info.location,
              trainingStartGameDay: state.currentGameDay,
            })
          }

          return {
            ...computeVisibleSecretsState(
              state.rawRelationships,
              newChildren,
              state.rawCheatingRecords,
              Boolean(state.settings.revealSecretsInUI),
              newProfiles,
            ),
            npcProfiles: newProfiles,
            statusMsg: t('store.status.childSentToTrainingAt', {
              childId,
              location: info.location,
              className: info.className,
            }),
          }
        })
      }, 200)
    }
  },

  completeChildTraining: (childId: string) => {
    sendMarasAction('completeChildTraining', { childId })
    set({ statusMsg: t('store.status.completingChildTraining', { childId }) })

    if (typeof window !== 'undefined' && !window.marasAction) {
      setTimeout(() => {
        set((state) => {
          const newChildren = new Map(state.rawChildren)
          const child = newChildren.get(childId)
          const newProfiles = new Map(state.npcProfiles)
          const profile = newProfiles.get(childId)

          if (child) {
            newChildren.set(childId, {
              ...child,
              stage: 'adult',
              hasRefID: false,
              isEphemeral: true,
            })
          }
          if (profile) {
            newProfiles.set(childId, {
              ...profile,
              isChild: false,
              stage: 'adult',
              hasRefID: false,
              isEphemeral: true,
            })
          }

          return {
            ...computeVisibleSecretsState(
              state.rawRelationships,
              newChildren,
              state.rawCheatingRecords,
              Boolean(state.settings.revealSecretsInUI),
              newProfiles,
            ),
            npcProfiles: newProfiles,
            statusMsg: t('store.status.childCompletedTraining', { childId }),
          }
        })
      }, 200)
    }
  },

  evaluateChildSecret: (childId: string) => {
    sendMarasAction('evaluateChildSecret', { childId })
    set({
      evaluatingChildId: childId,
      statusMsg: t('store.status.evaluatingChildSecret', { childId }),
    })

    // Fallback in case LLM or backend takes long or is running standalone
    if (typeof window !== 'undefined' && !window.marasAction) {
      setTimeout(() => {
        set((state) => {
          const newChildren = new Map(state.rawChildren)
          const target = newChildren.get(childId)
          if (target) {
            newChildren.set(childId, {
              ...target,
              isSecret: false,
              isSecretForBioFather: false,
              isSecretForPartner: false,
            })
          }
          return {
            ...computeVisibleSecretsState(
              state.rawRelationships,
              newChildren,
              state.rawCheatingRecords,
              Boolean(state.settings.revealSecretsInUI),
              state.npcProfiles,
            ),
            evaluatingChildId: null,
            statusMsg: t('store.status.childSecretEvaluated', { childId }),
          }
        })
      }, 1500)
    } else {
      setTimeout(() => {
        if (get().evaluatingChildId === childId) {
          set({ evaluatingChildId: null })
        }
      }, 30000)
    }
  },

  setStatusMsg: (statusMsg: string) => set({ statusMsg }),
  setIsOpen: (isOpen: boolean) => {
    set((state) => ({
      isOpen,
      ...(!isOpen
        ? { isGamePaused: false }
        : !state.isOpen && !state.isInGame
          ? { isGamePaused: Boolean(state.settings.autoPauseOnOpen) }
          : {}),
    }))
  },
  setGamePaused: (paused: boolean, skipBridge = false) => {
    set({
      isGamePaused: paused,
      statusMsg: paused ? t('store.status.gamePaused') : t('store.status.gameUnpaused'),
    })
    if (!skipBridge) {
      sendMarasAction('setGamePaused', { paused })
    }
  },
  toggleGamePaused: () => {
    const nextPaused = !get().isGamePaused
    get().setGamePaused(nextPaused)
  },
  setNativeHotkeyEnabled: (nativeHotkeyEnabled: boolean) => set({ nativeHotkeyEnabled }),
  setPlayerHomes: (playerHomes: PlayerHouse[]) => set({ playerHomes }),

  setAllSkyrimNpcs: (allSkyrimNpcs) => {
    if (allNpcsLoadSafetyTimer) {
      clearTimeout(allNpcsLoadSafetyTimer)
      allNpcsLoadSafetyTimer = null
    }
    set({ allSkyrimNpcs, isLoadingAllNpcs: false })
  },

  fetchAllSkyrimNpcs: () => {
    const { isInGame } = get()
    if (allNpcsLoadSafetyTimer) {
      clearTimeout(allNpcsLoadSafetyTimer)
      allNpcsLoadSafetyTimer = null
    }
    set({ isLoadingAllNpcs: true })
    if (isInGame) {
      sendMarasAction('fetchAllSkyrimNpcs')
      allNpcsLoadSafetyTimer = setTimeout(() => {
        allNpcsLoadSafetyTimer = null
        if (get().isLoadingAllNpcs) {
          console.warn('[MarasStore] fetchAllSkyrimNpcs timed out after 15s; clearing spinner')
          set({ isLoadingAllNpcs: false })
        }
      }, 15000)
    } else {
      setTimeout(() => {
        set({ allSkyrimNpcs: mockAllSkyrimNpcs, isLoadingAllNpcs: false })
      }, 200)
    }
  },

  setSearchQuery: (side, query) => {
    const trimmed = query.trim()
    const { isInGame, npcProfiles } = get()

    if (side === 'a') {
      set({ searchQueryA: query })
      if (trimmed.length >= 3) {
        set({ isSearchingA: true })
        if (isInGame) {
          sendMarasAction('searchNPCs', { query: trimmed, side: 'A' })
        } else {
          setTimeout(() => {
            const results = Array.from(npcProfiles.values()).filter(
              (n) =>
                n.name.toLowerCase().includes(trimmed.toLowerCase()) ||
                n.race.toLowerCase().includes(trimmed.toLowerCase()) ||
                n.formId.toLowerCase().includes(trimmed.toLowerCase()) ||
                (n.pluginName && n.pluginName.toLowerCase().includes(trimmed.toLowerCase())),
            )
            get().setSearchResults('a', results)
          }, 200)
        }
      } else {
        set({ isSearchingA: false, searchResultsA: [] })
      }
    } else if (side === 'b') {
      set({ searchQueryB: query })
      if (trimmed.length >= 3) {
        set({ isSearchingB: true })
        if (isInGame) {
          sendMarasAction('searchNPCs', { query: trimmed, side: 'B' })
        } else {
          setTimeout(() => {
            const results = Array.from(npcProfiles.values()).filter(
              (n) =>
                n.name.toLowerCase().includes(trimmed.toLowerCase()) ||
                n.race.toLowerCase().includes(trimmed.toLowerCase()) ||
                n.formId.toLowerCase().includes(trimmed.toLowerCase()) ||
                (n.pluginName && n.pluginName.toLowerCase().includes(trimmed.toLowerCase())),
            )
            get().setSearchResults('b', results)
          }, 200)
        }
      } else {
        set({ isSearchingB: false, searchResultsB: [] })
      }
    } else if (side === 'modal') {
      set({ searchQueryModal: query })
      if (trimmed.length >= 3) {
        set({ isSearchingModal: true })
        if (isInGame) {
          sendMarasAction('searchNPCs', { query: trimmed, side: 'MODAL' })
        } else {
          setTimeout(() => {
            const results = Array.from(npcProfiles.values()).filter(
              (n) =>
                n.name.toLowerCase().includes(trimmed.toLowerCase()) ||
                n.race.toLowerCase().includes(trimmed.toLowerCase()) ||
                n.formId.toLowerCase().includes(trimmed.toLowerCase()) ||
                (n.pluginName && n.pluginName.toLowerCase().includes(trimmed.toLowerCase())),
            )
            get().setSearchResults('modal', results)
          }, 200)
        }
      } else {
        set({ isSearchingModal: false, searchResultsModal: [] })
      }
    }
  },

  setSearchResults: (side, results) => {
    set((state) => {
      const newNpcProfiles = new Map(state.npcProfiles)

      const profiles: NPCProfile[] = results.map((item) => {
        const existing = newNpcProfiles.get(item.formId)
        const profile: NPCProfile = {
          formId: item.formId,
          name: item.name || existing?.name || t('store.fallbackNpcName', { formId: item.formId }),
          race: item.race || existing?.race || t('store.fallbackRace'),
          pluginName: item.pluginName || existing?.pluginName,
          socialClass: existing?.socialClass ?? item.socialClass ?? SocialClass.Middle,
          skillType: existing?.skillType ?? item.skillType ?? SkillType.Warrior,
          temperament: existing?.temperament ?? item.temperament ?? Temperament.Proud,
          currentHome: existing?.currentHome ?? item.currentHome,
          originalHome: existing?.originalHome ?? item.originalHome,
          isChild: existing?.isChild ?? item.isChild,
          pendingIntent: existing?.pendingIntent ?? item.pendingIntent,
        }

        newNpcProfiles.set(item.formId, profile)
        return profile
      })

      if (side === 'a') {
        return { searchResultsA: profiles, isSearchingA: false, npcProfiles: newNpcProfiles }
      } else if (side === 'b') {
        return { searchResultsB: profiles, isSearchingB: false, npcProfiles: newNpcProfiles }
      } else {
        return { searchResultsModal: profiles, isSearchingModal: false, npcProfiles: newNpcProfiles }
      }
    })
  },

  setActiveTab: (activeTab: string) => {
    const normalized = activeTab === 'partners' ? 'household' : activeTab
    let defaultSub: string | null = null
    if (normalized === 'overview') defaultSub = 'dashboard'
    else if (normalized === 'household') defaultSub = 'all'
    else if (normalized === 'society') defaultSub = 'allPairs'
    else if (normalized === 'matchmaking') defaultSub = 'manualMatch'
    else if (normalized === 'settings') defaultSub = 'general'

    if (
      normalized === 'overview' ||
      normalized === 'household' ||
      normalized === 'society' ||
      normalized === 'matchmaking'
    ) {
      sendMarasAction('fetchNPCList')
    }

    set({
      activeTab: normalized,
      activeSubSection: defaultSub,
      npcDetailId: null,
      npcDetailPartnerId: null,
      npcDetailPreviousContext: null,
      selectedNpcId: null,
    })
  },

  setActiveSubSection: (activeSubSection: string | null) =>
    set({
      activeSubSection,
      npcDetailId: null,
      npcDetailPartnerId: null,
      npcDetailPreviousContext: null,
      selectedNpcId: null,
    }),

  setSelectedNpcId: (id: string | null) => {
    if (id) {
      sendMarasAction('fetchNPCDetail', { formId: id })
    }
    set({ selectedNpcId: id, detailPanelOpen: id !== null })
  },

  setSelectedNpcRelationsId: (id: string | null) => set({ selectedNpcRelationsId: id }),
  setMatchmakingNpcA: (id: string | null) => set({ matchmakingNpcA: id }),
  setMatchmakingNpcB: (id: string | null) => set({ matchmakingNpcB: id }),
  setDetailPanelOpen: (detailPanelOpen: boolean) => set({ detailPanelOpen }),
  dismissIntegrationWarning: (id: string) =>
    set((state) => ({
      dismissedIntegrationWarningIds: state.dismissedIntegrationWarningIds.includes(id)
        ? state.dismissedIntegrationWarningIds
        : [...state.dismissedIntegrationWarningIds, id],
    })),

  setLiveGameData: (data) => {
    set((state) => {
      const updates: Partial<MarasState> = {}

      if (data.currentGameDay != null) {
        updates.currentGameDay = data.currentGameDay
      }
      if (data.integrationWarnings && Array.isArray(data.integrationWarnings)) {
        updates.integrationWarnings = data.integrationWarnings
      }

      let nextProfiles = state.npcProfiles
      if (data.npcProfiles && Array.isArray(data.npcProfiles)) {
        const newMap = new Map<string, NPCProfile>()
        data.npcProfiles.forEach((npc) => {
          newMap.set(npc.formId, npc)
        })
        updates.npcProfiles = newMap
        nextProfiles = newMap
      }

      let nextRawRelationships = state.rawRelationships
      if (data.relationships && Array.isArray(data.relationships)) {
        nextRawRelationships = data.relationships
      }

      let nextRawChildren = state.rawChildren
      if (data.children && Array.isArray(data.children)) {
        const newMap = new Map<string, ChildRecord>()
        data.children.forEach((c) => {
          newMap.set(c.childId, c)
        })
        nextRawChildren = newMap
      }

      let nextRawCheating = state.rawCheatingRecords
      if (data.cheatingRecords && Array.isArray(data.cheatingRecords)) {
        nextRawCheating = data.cheatingRecords
      }

      if (data.chronicleEvents && Array.isArray(data.chronicleEvents)) {
        updates.chronicleEvents = data.chronicleEvents
      }

      if (data.affectionData && Array.isArray(data.affectionData)) {
        const newMap = new Map<string, AffectionData>()
        data.affectionData.forEach((aff) => newMap.set(aff.formId, aff))
        updates.affectionData = newMap
      }

      if (data.hierarchyRanks) {
        updates.hierarchyRanks = data.hierarchyRanks
      }

      if (data.playerHomes && Array.isArray(data.playerHomes)) {
        updates.playerHomes = data.playerHomes
      }

      if (typeof data.isGamePaused === 'boolean') {
        updates.isGamePaused = data.isGamePaused
      }

      let nextSettings = state.settings
      if (data.settings) {
        nextSettings = { ...state.settings, ...data.settings }
        updates.settings = nextSettings
        if (
          data.settings.matchmakingConfirmResults !== undefined ||
          data.settings.playerPartnerCheatingAgencyEnabled !== undefined ||
          data.settings.playerPartnerOpenRelAgencyEnabled !== undefined
        ) {
          const baseMatchSettings = updates.matchmakingSettings ?? state.matchmakingSettings
          updates.matchmakingSettings = {
            ...baseMatchSettings,
            ...(data.settings.matchmakingConfirmResults !== undefined
              ? { confirmResults: data.settings.matchmakingConfirmResults }
              : {}),
            ...(data.settings.playerPartnerCheatingAgencyEnabled !== undefined
              ? { playerPartnerCheatingAgencyEnabled: data.settings.playerPartnerCheatingAgencyEnabled }
              : {}),
            ...(data.settings.playerPartnerOpenRelAgencyEnabled !== undefined
              ? { playerPartnerOpenRelAgencyEnabled: data.settings.playerPartnerOpenRelAgencyEnabled }
              : {}),
            ...(data.settings.playerPartnerCheatingChanceMultiplier !== undefined ? { playerPartnerCheatingChanceMultiplier: data.settings.playerPartnerCheatingChanceMultiplier } : {}),
            ...(data.settings.playerPartnerCheatingMaxRollCap !== undefined ? { playerPartnerCheatingMaxRollCap: data.settings.playerPartnerCheatingMaxRollCap } : {}),
            ...(data.settings.playerPartnerCheatingMaxSecretLovers !== undefined ? { playerPartnerCheatingMaxSecretLovers: data.settings.playerPartnerCheatingMaxSecretLovers } : {}),
            ...(data.settings.playerPartnerCheatingAllowWhenHappy !== undefined ? { playerPartnerCheatingAllowWhenHappy: data.settings.playerPartnerCheatingAllowWhenHappy } : {}),
            ...(data.settings.playerPartnerCheatingEnableNeglect !== undefined ? { playerPartnerCheatingEnableNeglect: data.settings.playerPartnerCheatingEnableNeglect } : {}),
            ...(data.settings.playerPartnerCheatingEnableRevenge !== undefined ? { playerPartnerCheatingEnableRevenge: data.settings.playerPartnerCheatingEnableRevenge } : {}),
            ...(data.settings.playerPartnerCheatingEnableHierarchy !== undefined ? { playerPartnerCheatingEnableHierarchy: data.settings.playerPartnerCheatingEnableHierarchy } : {}),
            ...(data.settings.playerPartnerCheatingEnableChildrenAnchor !== undefined ? { playerPartnerCheatingEnableChildrenAnchor: data.settings.playerPartnerCheatingEnableChildrenAnchor } : {}),
            ...(data.settings.playerPartnerCheatingUseLLM !== undefined ? { playerPartnerCheatingUseLLM: data.settings.playerPartnerCheatingUseLLM } : {}),
            ...(data.settings.playerPartnerCheatingConfirmResults !== undefined
              ? { playerPartnerCheatingConfirmResults: data.settings.playerPartnerCheatingConfirmResults }
              : {}),
            ...(data.settings.lonelinessThresholdDays !== undefined ? { lonelinessThresholdDays: data.settings.lonelinessThresholdDays } : {}),
            ...(data.settings.playerPartnerAgencyOpenLoverChanceMultiplier !== undefined ? { playerPartnerAgencyOpenLoverChanceMultiplier: data.settings.playerPartnerAgencyOpenLoverChanceMultiplier } : {}),
            ...(data.settings.playerPartnerAgencyBreakupChanceMultiplier !== undefined ? { playerPartnerAgencyBreakupChanceMultiplier: data.settings.playerPartnerAgencyBreakupChanceMultiplier } : {}),
            ...(data.settings.playerPartnerAgencyEnableForceGreets !== undefined ? { playerPartnerAgencyEnableForceGreets: data.settings.playerPartnerAgencyEnableForceGreets } : {}),
            ...(data.settings.playerPartnerAgencyEnableHomeArrivalEvents !== undefined ? { playerPartnerAgencyEnableHomeArrivalEvents: data.settings.playerPartnerAgencyEnableHomeArrivalEvents } : {}),
            ...(data.settings.multLonelinessDecayStart !== undefined ? { multLonelinessDecayStart: data.settings.multLonelinessDecayStart } : {}),
            ...(data.settings.multPartnerAgencyScanInterval !== undefined ? { multPartnerAgencyScanInterval: data.settings.multPartnerAgencyScanInterval } : {}),
            ...(data.settings.multRecentAttentionWindow !== undefined ? { multRecentAttentionWindow: data.settings.multRecentAttentionWindow } : {}),
            ...(data.settings.multVeryRecentVisitWindow !== undefined ? { multVeryRecentVisitWindow: data.settings.multVeryRecentVisitWindow } : {}),
            ...(data.settings.multNeglectGrowthStart !== undefined ? { multNeglectGrowthStart: data.settings.multNeglectGrowthStart } : {}),
            ...(data.settings.multContentNeglectStart !== undefined ? { multContentNeglectStart: data.settings.multContentNeglectStart } : {}),
            ...(data.settings.multProlongedAbsencePenalty !== undefined ? { multProlongedAbsencePenalty: data.settings.multProlongedAbsencePenalty } : {}),
            ...(data.settings.multAffairTalkingEscalation !== undefined ? { multAffairTalkingEscalation: data.settings.multAffairTalkingEscalation } : {}),
            ...(data.settings.multMinSideFlingAgeForBreakup !== undefined ? { multMinSideFlingAgeForBreakup: data.settings.multMinSideFlingAgeForBreakup } : {}),
            ...(data.settings.multPartnerIntentTTL !== undefined ? { multPartnerIntentTTL: data.settings.multPartnerIntentTTL } : {}),
            ...(data.settings.multHomeArrivalCooldown !== undefined ? { multHomeArrivalCooldown: data.settings.multHomeArrivalCooldown } : {}),
            ...(data.settings.multAffairFatigueStart !== undefined ? { multAffairFatigueStart: data.settings.multAffairFatigueStart } : {}),
            ...(data.settings.multRomanticAttendedBreakup !== undefined ? { multRomanticAttendedBreakup: data.settings.multRomanticAttendedBreakup } : {}),
            ...(data.settings.multSuggestOpenNeglectMin !== undefined ? { multSuggestOpenNeglectMin: data.settings.multSuggestOpenNeglectMin } : {}),
          }
        }
      }

      if (
        data.relationships ||
        data.children ||
        data.cheatingRecords ||
        data.npcProfiles ||
        data.settings?.revealSecretsInUI !== undefined
      ) {
        Object.assign(
          updates,
          computeVisibleSecretsState(
            nextRawRelationships,
            nextRawChildren,
            nextRawCheating,
            Boolean(nextSettings.revealSecretsInUI),
            nextProfiles,
          ),
        )
      }

      return updates
    })
  },

  updateAffection: (formId: string, value: number, skipBridge = false) => {
    const clampedVal = Math.max(0, Math.min(100, value))
    const existing = get().affectionData.get(formId)

    if (existing && existing.permanent === clampedVal) {
      return
    }

    set((state) => {
      const newMap = new Map(state.affectionData)
      const prev = newMap.get(formId) || {
        formId,
        permanent: clampedVal,
        decayMultiplier: 1.0,
        daysSinceLastInteraction: 0,
      }
      newMap.set(formId, { ...prev, permanent: clampedVal })
      return { affectionData: newMap }
    })

    const existingTimer = setAffectionDebounceTimers.get(formId)
    if (existingTimer) {
      clearTimeout(existingTimer)
      setAffectionDebounceTimers.delete(formId)
    }

    if (!skipBridge) {
      pendingAffectionUpdates.set(formId, clampedVal)
      const timer = setTimeout(() => {
        sendMarasAction('setAffection', { formId, value: clampedVal })
        setAffectionDebounceTimers.delete(formId)
        pendingAffectionUpdates.delete(formId)
      }, 300)
      setAffectionDebounceTimers.set(formId, timer)
    }
  },

  updateNPCProfile: (formId: string, updates: Partial<NPCProfile>, skipBridge = false) => {
    const existing = get().npcProfiles.get(formId)

    const isSameValue = (valA: any, valB: any): boolean => {
      if (valA === valB) return true
      if (typeof valA === 'object' && valA !== null && typeof valB === 'object' && valB !== null) {
        return JSON.stringify(valA) === JSON.stringify(valB)
      }
      return false
    }

    const hasChanges =
      !existing ||
      (Object.keys(updates) as (keyof NPCProfile)[]).some((key) => {
        const newVal = updates[key]
        if (!skipBridge && newVal === undefined) return false
        return !isSameValue(newVal, existing[key])
      })

    if (!hasChanges) {
      return
    }

    if (!skipBridge) {
      if (updates.socialClass !== undefined && !isSameValue(updates.socialClass, existing?.socialClass)) {
        sendMarasAction('setSocialClass', { formId, socialClass: updates.socialClass })
      }
      if (updates.skillType !== undefined && !isSameValue(updates.skillType, existing?.skillType)) {
        sendMarasAction('setSkillType', { formId, skillType: updates.skillType })
      }
      if (updates.temperament !== undefined && !isSameValue(updates.temperament, existing?.temperament)) {
        sendMarasAction('setTemperament', { formId, temperament: updates.temperament })
      }
      if (updates.critterBanned !== undefined && !isSameValue(updates.critterBanned, existing?.critterBanned)) {
        sendMarasAction('setChildCritterBanned', { formId, banned: updates.critterBanned })
      }
      if (updates.petBanned !== undefined && !isSameValue(updates.petBanned, existing?.petBanned)) {
        sendMarasAction('setChildPetBanned', { formId, banned: updates.petBanned })
      }
      if (updates.currentHome !== undefined && !isSameValue(updates.currentHome, existing?.currentHome)) {
        sendMarasAction('setNPCCurrentHome', { formId, home: updates.currentHome })
      }
      if (updates.stayAtHome !== undefined && !isSameValue(updates.stayAtHome, existing?.stayAtHome)) {
        sendMarasAction('setNPCStayAtHome', { formId, stayAtHome: updates.stayAtHome })
      }
    }

    set((state) => {
      const newMap = new Map(state.npcProfiles)
      const currentExisting = newMap.get(formId)
      const base: NPCProfile = currentExisting || {
        formId,
        name: updates.name || t('store.fallbackNpcName', { formId }),
        race: updates.race || t('store.fallbackRace'),
        socialClass: SocialClass.Middle,
        skillType: SkillType.Warrior,
        temperament: Temperament.Proud,
      }
      newMap.set(formId, { ...base, ...updates })

      // Reactive family unit cascade when currentHome changes (only when family unit housing is grouped):
      if (updates.currentHome !== undefined && (state.settings.groupFamilyUnitHousing ?? true)) {
        const targetHome = updates.currentHome
        const childRec = state.children.get(formId)

        if (childRec) {
          // formId is a child: update their specific co-parent spouse and all siblings sharing this spouse
          const rawCoParentId = areSameFormId(childRec.guardianAId, PLAYER_FORM_ID)
            ? childRec.guardianBId
            : (areSameFormId(childRec.guardianBId, PLAYER_FORM_ID) ? childRec.guardianAId : undefined)
          const coParentId =
            rawCoParentId && rawCoParentId !== '00000000' && rawCoParentId !== '00700000'
              ? rawCoParentId
              : undefined

          if (coParentId && !areSameFormId(coParentId, PLAYER_FORM_ID)) {
            const spouseProf = newMap.get(coParentId)
            if (spouseProf) {
              newMap.set(coParentId, { ...spouseProf, currentHome: targetHome })
            }

            for (const c of state.children.values()) {
              if (
                !areSameFormId(c.childId, formId) &&
                ((areSameFormId(c.guardianAId, PLAYER_FORM_ID) && areSameFormId(c.guardianBId, coParentId)) ||
                  (areSameFormId(c.guardianBId, PLAYER_FORM_ID) && areSameFormId(c.guardianAId, coParentId)))
              ) {
                const sibProf = newMap.get(c.childId)
                if (sibProf) {
                  newMap.set(c.childId, { ...sibProf, currentHome: targetHome })
                }
              }
            }
          }
        } else {
          // formId is a spouse: update all children assigned to (PLAYER_FORM_ID, formId)
          for (const c of state.children.values()) {
            if (
              (areSameFormId(c.guardianAId, PLAYER_FORM_ID) && areSameFormId(c.guardianBId, formId)) ||
              (areSameFormId(c.guardianBId, PLAYER_FORM_ID) && areSameFormId(c.guardianAId, formId)) ||
              (areSameFormId(c.bioMotherId, formId) && areSameFormId(c.bioFatherId, PLAYER_FORM_ID)) ||
              (areSameFormId(c.bioFatherId, formId) && areSameFormId(c.bioMotherId, PLAYER_FORM_ID))
            ) {
              const childProf = newMap.get(c.childId)
              if (childProf) {
                newMap.set(c.childId, { ...childProf, currentHome: targetHome })
              }
            }
          }
        }
      }

      return { npcProfiles: newMap }
    })
  },

  setPairIsOpen: (actorA: string, actorB: string, isOpen: boolean, fromMatchmaking?: boolean) => {
    sendMarasAction('setPairIsOpen', { actorA, actorB, isOpen, fromMatchmaking })
    set((state) => {
      const newRels = state.rawRelationships.map((r) => {
        if (
          (r.actorA === actorA && r.actorB === actorB) ||
          (r.actorA === actorB && r.actorB === actorA)
        ) {
          return { ...r, isOpen }
        }
        return r
      })
      return computeVisibleSecretsState(
        newRels,
        state.rawChildren,
        state.rawCheatingRecords,
        Boolean(state.settings.revealSecretsInUI),
        state.npcProfiles,
      )
    })
  },

  setHierarchyRank: (formId: string, rankIndex: number) => {
    sendMarasAction('setHierarchyRank', { formId, rank: rankIndex })
    set((state) => {
      const ranks: [string, string, string] = [...state.hierarchyRanks] as [string, string, string]
      const existingIndex = ranks.indexOf(formId)
      if (existingIndex !== -1) ranks[existingIndex] = ''

      if (rankIndex >= 0 && rankIndex < 3) {
        ranks[rankIndex] = formId
      }
      return { hierarchyRanks: ranks }
    })
  },

  assignRelationshipStatus: (actorA: string, actorB: string, status: RelationshipStatus, dualMemories?: NpcMemoryEntry[], fromMatchmaking?: boolean) => {
    const currentState = get()
    const isMaskedSecretAffair =
      !currentState.settings.revealSecretsInUI &&
      status === RelationshipStatus.Lover &&
      checkRelationshipStatusAvailability(actorA, actorB, status, {
        relationships: currentState.relationships,
        npcProfiles: currentState.npcProfiles,
        enablePolygamy: currentState.settings.enablePolygamy,
      }).loverType === 'cheating'

    sendMarasAction('assignRelationship', { actorA, actorB, status, dualMemories, fromMatchmaking })

    if (isMaskedSecretAffair) {
      const nameA = getActorDisplayName(actorA, currentState.npcProfiles)
      const nameB = getActorDisplayName(actorB, currentState.npcProfiles)
      useDashboardNoticeStore.getState().showNotice({
        tone: 'info',
        title: t('matchmaking.statusAssignment.secretAffairRecordedTitle'),
        message: t('matchmaking.statusAssignment.secretAffairRecordedBody', { nameA, nameB }),
        showRevealSecretsAction: true,
      })
      // In-game C++ immediately pushes SendOverviewData() masked by Intrigue Mode;
      // skipping the optimistic Lover flash prevents a 1-frame flip to Lover and back to Candidate.
      if (currentState.isInGame) {
        return
      }
    }

    set((state) => {
      let nextProfiles = state.npcProfiles
      const ensureActorProfile = (formId: string) => {
        if (!formId || nextProfiles.has(formId)) return
        const compact = state.allSkyrimNpcs.find((n) => areSameFormId(n.formId, formId))
        const suggestion = state.aiSuggestions.find(
          (s) => areSameFormId(s.formId, formId) || (s.actorAFormId && areSameFormId(s.actorAFormId, formId)),
        )
        const fallbackName =
          compact?.name ||
          (suggestion && areSameFormId(suggestion.formId, formId) ? suggestion.name : suggestion?.actorAName)
        if (!fallbackName && !compact) return
        if (nextProfiles === state.npcProfiles) {
          nextProfiles = new Map(state.npcProfiles)
        }
        nextProfiles.set(formId, {
          formId,
          name: fallbackName || t('store.fallbackNpcName', { formId }),
          race: compact?.race || t('store.fallbackRace'),
          gender: compact?.gender || 'male',
          pluginName: compact?.pluginName,
          isChild: compact?.isChild,
          socialClass: SocialClass.Middle,
          skillType: SkillType.Warrior,
          temperament: Temperament.Proud,
        })
      }
      ensureActorProfile(actorA)
      ensureActorProfile(actorB)

      const pairIndex = state.rawRelationships.findIndex(
        (r) =>
          (areSameFormId(r.actorA, actorA) && areSameFormId(r.actorB, actorB)) ||
          (areSameFormId(r.actorA, actorB) && areSameFormId(r.actorB, actorA)),
      )

      const newRelationships = [...state.rawRelationships]
      if (pairIndex !== -1) {
        const oldPair = newRelationships[pairIndex]
        newRelationships[pairIndex] = {
          ...oldPair,
          status,
          statusHistory: [
            ...oldPair.statusHistory,
            {
              fromStatus: oldPair.status,
              toStatus: status,
              timestamp: state.currentGameDay,
              initiatorFormId: PLAYER_FORM_ID,
            },
          ],
        }
      } else {
        newRelationships.push({
          actorA,
          actorB,
          status,
          isOpen: false,
          statusHistory: [
            {
              fromStatus: RelationshipStatus.Candidate,
              toStatus: status,
              timestamp: state.currentGameDay,
              initiatorFormId: PLAYER_FORM_ID,
            },
          ],
        })
      }

      return {
        ...(nextProfiles !== state.npcProfiles ? { npcProfiles: nextProfiles } : {}),
        ...computeVisibleSecretsState(
          newRelationships,
          state.rawChildren,
          state.rawCheatingRecords,
          Boolean(state.settings.revealSecretsInUI),
          nextProfiles,
        ),
      }
    })
  },

  handleRealtimeStatusChanged: (
    actorA: string,
    actorB: string,
    status: RelationshipStatus,
    isOpen?: boolean,
    actorAProfile?: NPCProfile,
    actorBProfile?: NPCProfile,
  ) => {
    set((state) => {
      let nextProfiles = state.npcProfiles
      const upsertRealtimeProfile = (formId: string, incoming?: NPCProfile) => {
        if (!formId) return
        if (incoming && incoming.formId) {
          if (nextProfiles === state.npcProfiles) {
            nextProfiles = new Map(state.npcProfiles)
          }
          const existing = nextProfiles.get(incoming.formId)
          nextProfiles.set(incoming.formId, existing ? { ...existing, ...incoming } : incoming)
          return
        }
        if (!nextProfiles.has(formId)) {
          const compact = state.allSkyrimNpcs.find((n) => areSameFormId(n.formId, formId))
          if (compact) {
            if (nextProfiles === state.npcProfiles) {
              nextProfiles = new Map(state.npcProfiles)
            }
            nextProfiles.set(formId, {
              formId,
              name: compact.name,
              race: compact.race || t('store.fallbackRace'),
              gender: compact.gender || 'male',
              pluginName: compact.pluginName,
              isChild: compact.isChild,
              socialClass: SocialClass.Middle,
              skillType: SkillType.Warrior,
              temperament: Temperament.Proud,
            })
          }
        }
      }
      upsertRealtimeProfile(actorA, actorAProfile)
      upsertRealtimeProfile(actorB, actorBProfile)

      if (status === RelationshipStatus.Candidate || status === RelationshipStatus.Unknown) {
        const filtered = state.rawRelationships.filter(
          (r) =>
            !(
              (areSameFormId(r.actorA, actorA) && areSameFormId(r.actorB, actorB)) ||
              (areSameFormId(r.actorA, actorB) && areSameFormId(r.actorB, actorA))
            ),
        )
        return {
          ...(nextProfiles !== state.npcProfiles ? { npcProfiles: nextProfiles } : {}),
          ...computeVisibleSecretsState(
            filtered,
            state.rawChildren,
            state.rawCheatingRecords,
            Boolean(state.settings.revealSecretsInUI),
            nextProfiles,
          ),
        }
      }
      const pairIndex = state.rawRelationships.findIndex(
        (r) =>
          (areSameFormId(r.actorA, actorA) && areSameFormId(r.actorB, actorB)) ||
          (areSameFormId(r.actorA, actorB) && areSameFormId(r.actorB, actorA)),
      )
      const newRelationships = [...state.rawRelationships]
      if (pairIndex !== -1) {
        const oldPair = newRelationships[pairIndex]
        newRelationships[pairIndex] = {
          ...oldPair,
          status,
          ...(isOpen !== undefined ? { isOpen } : {}),
          statusHistory: [
            ...oldPair.statusHistory,
            {
              fromStatus: oldPair.status,
              toStatus: status,
              timestamp: state.currentGameDay,
              initiatorFormId: PLAYER_FORM_ID,
            },
          ],
        }
      } else {
        newRelationships.push({
          actorA,
          actorB,
          status,
          isOpen: isOpen ?? false,
          statusHistory: [
            {
              fromStatus: RelationshipStatus.Candidate,
              toStatus: status,
              timestamp: state.currentGameDay,
              initiatorFormId: PLAYER_FORM_ID,
            },
          ],
        })
      }
      return {
        ...(nextProfiles !== state.npcProfiles ? { npcProfiles: nextProfiles } : {}),
        ...computeVisibleSecretsState(
          newRelationships,
          state.rawChildren,
          state.rawCheatingRecords,
          Boolean(state.settings.revealSecretsInUI),
          nextProfiles,
        ),
      }
    })
  },

  removeRelationship: (actorA: string, actorB: string, fromMatchmaking?: boolean) => {
    sendMarasAction('removeRelationship', { actorA, actorB, fromMatchmaking })
    set((state) => {
      const isMatchingPair = (x: string, y: string) =>
        (areSameFormId(x, actorA) && areSameFormId(y, actorB)) ||
        (areSameFormId(x, actorB) && areSameFormId(y, actorA))

      const shouldClosePartnerDrawer =
        state.npcDetailId !== null &&
        state.npcDetailPartnerId !== null &&
        isMatchingPair(state.npcDetailId, state.npcDetailPartnerId)

      const playerPartnerId = areSameFormId(actorA, PLAYER_FORM_ID)
        ? actorB
        : areSameFormId(actorB, PLAYER_FORM_ID)
          ? actorA
          : null

      const nextRanks: [string, string, string] = playerPartnerId
        ? (state.hierarchyRanks.map((id) => (areSameFormId(id, playerPartnerId) ? '' : id)) as [
            string,
            string,
            string,
          ])
        : state.hierarchyRanks

      const nextRawRelationships = state.rawRelationships.filter((r) => !isMatchingPair(r.actorA, r.actorB))
      const nextRawCheating = state.rawCheatingRecords.filter(
        (c) =>
          !isMatchingPair(c.cheaterId, c.affairPartnerId) &&
          !isMatchingPair(c.cheaterId, c.victimId),
      )

      return {
        ...computeVisibleSecretsState(
          nextRawRelationships,
          state.rawChildren,
          nextRawCheating,
          Boolean(state.settings.revealSecretsInUI),
          state.npcProfiles,
        ),
        hierarchyRanks: nextRanks,
        ...(shouldClosePartnerDrawer ? { npcDetailPartnerId: null } : {}),
        statusMsg: t('store.status.relationshipRemoved'),
      }
    })
  },

  addChild: (
    child: {
      childId: string
      guardianAId: string
      guardianBId?: string
      isAdopted?: boolean
      houseId?: string
      assignSpouseHome?: boolean
    },
    skipBridge = false
  ) => {
    if (!skipBridge) {
      sendMarasAction('addChild', child)
    }
    set((state) => {
      const newProfiles = new Map(state.npcProfiles)
      const ensureGuardianProfile = (formId?: string) => {
        if (!formId || formId === PLAYER_FORM_ID || newProfiles.has(formId)) return
        const compact = state.allSkyrimNpcs.find((n) => areSameFormId(n.formId, formId))
        if (!compact) return
        newProfiles.set(formId, {
          formId,
          name: compact.name || t('store.fallbackNpcName', { formId }),
          race: compact.race || t('store.fallbackRace'),
          gender: compact.gender || 'male',
          pluginName: compact.pluginName,
          isChild: compact.isChild,
          socialClass: SocialClass.Middle,
          skillType: SkillType.Warrior,
          temperament: Temperament.Proud,
        })
      }
      ensureGuardianProfile(child.guardianAId)
      ensureGuardianProfile(child.guardianBId)

      const newChildren = new Map(state.rawChildren)
      const existingChildRecord = state.rawChildren.get(child.childId)
      const childNpc = newProfiles.get(child.childId)
      const guardianANpc =
        child.guardianAId === PLAYER_FORM_ID
          ? newProfiles.get(PLAYER_FORM_ID)
          : newProfiles.get(child.guardianAId)
      const guardianBNpc = child.guardianBId ? newProfiles.get(child.guardianBId) : undefined

      const record: ChildRecord = {
        ...existingChildRecord,
        childId: child.childId,
        name: childNpc?.name || existingChildRecord?.name || t('store.fallbackChildName', { childId: child.childId }),
        timestamp: state.currentGameDay,
        guardianAId: child.guardianAId,
        guardianBId: child.guardianBId || undefined,
        guardianAName:
          guardianANpc?.name ||
          (child.guardianAId === PLAYER_FORM_ID ? t('shared.playerFallback') : undefined),
        guardianBName: guardianBNpc?.name,
        isAdopted: child.isAdopted ?? true,
        isBiologicalChild: existingChildRecord?.isBiologicalChild ?? !(child.isAdopted ?? true),
        stage: childNpc?.stage || existingChildRecord?.stage || 'child',
        gender: childNpc?.gender || existingChildRecord?.gender,
      }
      newChildren.set(child.childId, record)

      const targetHouse = child.houseId
        ? state.playerHomes.find((h) => h.formId === child.houseId || h.name === child.houseId)
        : undefined
      const houseName = targetHouse?.name || child.houseId

      if (houseName) {
        const existingChild = newProfiles.get(child.childId)
        if (existingChild) {
          newProfiles.set(child.childId, { ...existingChild, currentHome: houseName, isChild: true })
        }

        const spouseId = child.guardianAId === PLAYER_FORM_ID ? child.guardianBId : child.guardianAId
        if (spouseId && child.assignSpouseHome) {
          const existingSpouse = newProfiles.get(spouseId)
          if (existingSpouse) {
            newProfiles.set(spouseId, {
              ...existingSpouse,
              currentHome: houseName,
              stayAtHome: false,
            })
          }
        }
      }

      return {
        ...computeVisibleSecretsState(
          state.rawRelationships,
          newChildren,
          state.rawCheatingRecords,
          Boolean(state.settings.revealSecretsInUI),
          newProfiles,
        ),
        npcProfiles: newProfiles,
      }
    })
  },

  createChild: (payload) => {
    sendMarasAction('createChild', payload)
  },

  removeChild: (childId: string, skipBridge = false) => {
    if (!skipBridge) {
      sendMarasAction('removeChild', { childId })
    }
    set((state) => {
      const newChildren = new Map(state.rawChildren)
      newChildren.delete(childId)
      const newProfiles = new Map(state.npcProfiles)
      newProfiles.delete(childId)
      return {
        ...computeVisibleSecretsState(
          state.rawRelationships,
          newChildren,
          state.rawCheatingRecords,
          Boolean(state.settings.revealSecretsInUI),
          newProfiles,
        ),
        npcProfiles: newProfiles,
        npcDetailId: state.npcDetailId === childId ? null : state.npcDetailId,
        selectedNpcId: state.selectedNpcId === childId ? null : state.selectedNpcId,
      }
    })
  },

  updateChild: (childId: string, updates: Partial<ChildRecord>, skipBridge = false) => {
    const stateSnapshot = get()
    const rawExisting = stateSnapshot.rawChildren.get(childId)
    let effectiveUpdates: Partial<ChildRecord> = { ...updates }
    if (
      !skipBridge &&
      !stateSnapshot.settings.revealSecretsInUI &&
      updates.bioFatherId !== undefined &&
      Boolean(rawExisting?.isSecretForPartner ?? rawExisting?.isSecret)
    ) {
      effectiveUpdates = {
        ...effectiveUpdates,
        presumedFatherId: undefined,
        presumedFatherName: undefined,
        isSecret: false,
        isSecretForPartner: false,
        isSecretForBioFather: false,
      }
      sendMarasAction('setPaternitySecretEdges', {
        childId,
        isSecretForBioFather: false,
        isSecretForPartner: false,
      })
    }
    if (!skipBridge) {
      sendMarasAction('updateChild', {
        childId,
        ...effectiveUpdates,
        ...(effectiveUpdates.presumedFatherId === undefined && 'presumedFatherId' in effectiveUpdates
          ? { presumedFatherId: '' }
          : {}),
      })
    }
    set((state) => {
      const newChildren = new Map(state.rawChildren)
      const existing = newChildren.get(childId)
      if (existing) {
        newChildren.set(childId, { ...existing, ...effectiveUpdates })
      } else {
        newChildren.set(childId, effectiveUpdates as ChildRecord)
      }

      const newProfiles = new Map(state.npcProfiles)
      const existingProf = newProfiles.get(childId)
      if (existingProf) {
        newProfiles.set(childId, {
          ...existingProf,
          ...(effectiveUpdates.name ? { name: effectiveUpdates.name } : {}),
          ...(effectiveUpdates.stage ? { stage: effectiveUpdates.stage } : {}),
          ...(effectiveUpdates.hasRefID !== undefined ? { hasRefID: effectiveUpdates.hasRefID } : {}),
          ...(effectiveUpdates.isEphemeral !== undefined ? { isEphemeral: effectiveUpdates.isEphemeral } : {}),
        })
      }

      return {
        ...computeVisibleSecretsState(
          state.rawRelationships,
          newChildren,
          state.rawCheatingRecords,
          Boolean(state.settings.revealSecretsInUI),
          newProfiles,
        ),
        npcProfiles: newProfiles,
      }
    })
  },

  relocateFamilyUnit: ({ childId, home, coParentId, siblingIds }) => {
    sendMarasAction('relocateFamilyUnit', { childId, home, coParentId, siblingIds })
    set((state) => {
      const newProfiles = new Map(state.npcProfiles)
      const updateHome = (id: string, stayAtHome?: boolean) => {
        const prof = newProfiles.get(id)
        if (prof) {
          newProfiles.set(id, {
            ...prof,
            currentHome: home,
            ...(stayAtHome !== undefined ? { stayAtHome } : {}),
          })
        }
      }
      updateHome(childId)
      if (coParentId) updateHome(coParentId, false)
      if (siblingIds) {
        siblingIds.forEach((sId) => updateHome(sId))
      }
      return {
        npcProfiles: newProfiles,
        statusMsg: t('store.status.relocatedFamilyUnit', { home }),
      }
    })
  },

  setPaternitySecretEdges: (childId: string, isSecretForBioFather: boolean, isSecretForPartner: boolean, isPregnancySecretForPartner?: boolean) => {
    sendMarasAction('setPaternitySecretEdges', {
      childId,
      isSecretForBioFather,
      isSecretForPartner,
      ...(isPregnancySecretForPartner !== undefined ? { isPregnancySecretForPartner } : {}),
    })
    set((state) => {
      const newChildren = new Map(state.rawChildren)
      const existing = newChildren.get(childId)
      const nextPregSecret =
        existing?.stage === 'unborn' && isSecretForPartner
          ? (isPregnancySecretForPartner ?? Boolean(existing?.isPregnancySecretForPartner))
          : false
      const isSecret = isSecretForBioFather || isSecretForPartner || nextPregSecret
      if (existing) {
        newChildren.set(childId, {
          ...existing,
          isSecret,
          isSecretForBioFather,
          isSecretForPartner,
          isPregnancySecretForPartner: nextPregSecret,
        })
      }
      return computeVisibleSecretsState(
        state.rawRelationships,
        newChildren,
        state.rawCheatingRecords,
        Boolean(state.settings.revealSecretsInUI),
        state.npcProfiles,
      )
    })
  },
  /*
    sendMarasAction('setPaternitySecretEdges', { childId, isSecretForBioFather, isSecretForPartner })
    set((state) => {
      const isSecret = isSecretForBioFather || isSecretForPartner
      const newChildren = new Map(state.rawChildren)
      const existing = newChildren.get(childId)
      if (existing) {
        newChildren.set(childId, {
          ...existing,
          isSecret,
          isSecretForBioFather,
          isSecretForPartner,
        })
      }
      return computeVisibleSecretsState(
        state.rawRelationships,
        newChildren,
        state.rawCheatingRecords,
        Boolean(state.settings.revealSecretsInUI),
        state.npcProfiles,
      )
    })
  },

  */
  setChildQuestProtectionUnblocked: (childId: string, unblocked: boolean) => {
    if (!childId) return
    sendMarasAction('setChildQuestProtectionUnblocked', { childId, unblocked })
    if (checkIsInGame()) return
    set((state) => {
      const protectedList = [...(state.settings.questProtectedChildren ?? [])]
      const unblockedList = [...(state.settings.unblockedChildren ?? [])]
      const nextProfiles = new Map(state.npcProfiles)
      const nextRawChildren = new Map(state.rawChildren)
      const nextChildren = new Map(state.children)
      if (unblocked) {
        const idx = protectedList.findIndex((p) => p.formId === childId)
        const removed = idx >= 0 ? protectedList.splice(idx, 1)[0] : undefined
        if (!unblockedList.some((u) => u.formId === childId)) {
          const prof = nextProfiles.get(childId)
          unblockedList.push({
            formId: childId,
            name: removed?.name || prof?.name || childId,
            pluginName: removed?.pluginName || prof?.pluginName,
            underlyingReason: removed?.reason || prof?.blockedFromAdoptionReason || '',
            isPermanent: removed?.isPermanent || prof?.blockedFromAdoptionIsPermanent,
          })
        }
        const prof = nextProfiles.get(childId)
        if (prof) {
          nextProfiles.set(childId, {
            ...prof,
            questProtectionOverridden: true,
            questProtectionUnderlyingReason: prof.blockedFromAdoptionReason || removed?.reason,
            blockedFromAdoptionReason: undefined,
            blockedFromAdoptionIsPermanent: undefined,
            blockedFromAdoptionQuestKey: undefined,
            blockedFromAdoptionQuestLabel: undefined,
          })
        }
        const rawChildRec = nextRawChildren.get(childId)
        if (rawChildRec) {
          nextRawChildren.set(childId, {
            ...rawChildRec,
            questProtectionOverridden: true,
            questProtectionUnderlyingReason: rawChildRec.blockedFromAdoptionReason || removed?.reason,
            blockedFromAdoptionReason: undefined,
            blockedFromAdoptionIsPermanent: undefined,
            blockedFromAdoptionQuestKey: undefined,
            blockedFromAdoptionQuestLabel: undefined,
          })
        }
        const childRec = nextChildren.get(childId)
        if (childRec) {
          nextChildren.set(childId, {
            ...childRec,
            questProtectionOverridden: true,
            questProtectionUnderlyingReason: childRec.blockedFromAdoptionReason || removed?.reason,
            blockedFromAdoptionReason: undefined,
            blockedFromAdoptionIsPermanent: undefined,
            blockedFromAdoptionQuestKey: undefined,
            blockedFromAdoptionQuestLabel: undefined,
          })
        }
      } else {
        const idx = unblockedList.findIndex((u) => u.formId === childId)
        const restored = idx >= 0 ? unblockedList.splice(idx, 1)[0] : undefined
        if (restored?.underlyingReason && !protectedList.some((p) => p.formId === childId)) {
          protectedList.push({
            formId: restored.formId,
            name: restored.name,
            pluginName: restored.pluginName,
            reason: restored.underlyingReason,
            isPermanent: restored.isPermanent,
          })
        }
        const prof = nextProfiles.get(childId)
        if (prof) {
          nextProfiles.set(childId, {
            ...prof,
            questProtectionOverridden: false,
            blockedFromAdoptionReason: restored?.underlyingReason || prof.questProtectionUnderlyingReason,
            questProtectionUnderlyingReason: undefined,
          })
        }
        const rawChildRec = nextRawChildren.get(childId)
        if (rawChildRec) {
          nextRawChildren.set(childId, {
            ...rawChildRec,
            questProtectionOverridden: false,
            blockedFromAdoptionReason: restored?.underlyingReason || rawChildRec.questProtectionUnderlyingReason,
            questProtectionUnderlyingReason: undefined,
          })
        }
        const childRec = nextChildren.get(childId)
        if (childRec) {
          nextChildren.set(childId, {
            ...childRec,
            questProtectionOverridden: false,
            blockedFromAdoptionReason: restored?.underlyingReason || childRec.questProtectionUnderlyingReason,
            questProtectionUnderlyingReason: undefined,
          })
        }
      }
      return {
        npcProfiles: nextProfiles,
        rawChildren: nextRawChildren,
        children: nextChildren,
        settings: {
          ...state.settings,
          questProtectedChildren: protectedList,
          unblockedChildren: unblockedList,
        },
      }
    })
  },

  setModQuestProtectionIgnored: (questKey: string, questLabel: string, ignored: boolean) => {
    if (!questKey) return
    sendMarasAction('setModQuestProtectionIgnored', { questKey, questLabel, ignored })
    if (checkIsInGame()) return
    set((state) => {
      const normalized = questKey.trim().toLowerCase()
      const ignoredList = [...(state.settings.ignoredProtectionQuests ?? [])]
      let protectedList = [...(state.settings.questProtectedChildren ?? [])]
      const nextProfiles = new Map(state.npcProfiles)
      const nextRawChildren = new Map(state.rawChildren)
      const nextChildren = new Map(state.children)
      if (ignored) {
        if (!ignoredList.some((q) => q.questKey === normalized)) {
          ignoredList.push({ questKey: normalized, label: questLabel || questKey })
        }
        protectedList = protectedList.filter((p) => p.activeQuestKey !== normalized)
        for (const [id, prof] of nextProfiles.entries()) {
          if (prof.blockedFromAdoptionQuestKey?.trim().toLowerCase() === normalized) {
            nextProfiles.set(id, {
              ...prof,
              blockedFromAdoptionReason: undefined,
              blockedFromAdoptionIsPermanent: undefined,
              blockedFromAdoptionQuestKey: undefined,
              blockedFromAdoptionQuestLabel: undefined,
            })
          }
        }
        for (const [id, rec] of nextRawChildren.entries()) {
          if (rec.blockedFromAdoptionQuestKey?.trim().toLowerCase() === normalized) {
            nextRawChildren.set(id, {
              ...rec,
              blockedFromAdoptionReason: undefined,
              blockedFromAdoptionIsPermanent: undefined,
              blockedFromAdoptionQuestKey: undefined,
              blockedFromAdoptionQuestLabel: undefined,
            })
          }
        }
        for (const [id, rec] of nextChildren.entries()) {
          if (rec.blockedFromAdoptionQuestKey?.trim().toLowerCase() === normalized) {
            nextChildren.set(id, {
              ...rec,
              blockedFromAdoptionReason: undefined,
              blockedFromAdoptionIsPermanent: undefined,
              blockedFromAdoptionQuestKey: undefined,
              blockedFromAdoptionQuestLabel: undefined,
            })
          }
        }
      } else {
        const idx = ignoredList.findIndex((q) => q.questKey === normalized)
        if (idx >= 0) ignoredList.splice(idx, 1)
      }
      return {
        npcProfiles: nextProfiles,
        rawChildren: nextRawChildren,
        children: nextChildren,
        settings: {
          ...state.settings,
          questProtectedChildren: protectedList,
          ignoredProtectionQuests: ignoredList,
        },
      }
    })
  },

  updateSetting: <K extends keyof MarasSettings>(key: K, value: MarasSettings[K]) => {
    let normalizedValue = value
    if (key === 'uiScale' && typeof value === 'number') {
      normalizedValue = (Math.round(Math.min(1.5, Math.max(0.75, value)) * 100) / 100) as MarasSettings[K]
    }

    set((state) => {
      const newSettings = { ...state.settings, [key]: normalizedValue }
      if (key === 'simulateNoSkyrimNet') {
        if (normalizedValue) {
          newSettings.hasSkyrimNet = false
        } else if (!isGameBuild) {
          newSettings.hasSkyrimNet = true
        }
      }
      if (key === 'autoPauseOnOpen') {
        const paused = Boolean(normalizedValue)
        return {
          settings: newSettings,
          isGamePaused: paused,
          statusMsg: paused
            ? t('store.status.autoPauseEnabled')
            : t('store.status.autoPauseDisabled'),
        }
      }
      if (key === 'uiFullScreen') {
        return {
          settings: newSettings,
          statusMsg: normalizedValue
            ? t('store.status.fullScreenMode')
            : t('store.status.windowedMode'),
        }
      }
      if (key === 'uiScale') {
        return {
          settings: newSettings,
          statusMsg: t('store.status.uiScaleSet', {
            percent: Math.round(Number(normalizedValue) * 100),
          }),
        }
      }
      if (key === 'revealSecretsInUI') {
        const reveal = Boolean(newSettings.revealSecretsInUI)
        if (!reveal) {
          useNpcHistoryStore.getState().maskCachedSecrets()
        }
        return {
          settings: newSettings,
          ...computeVisibleSecretsState(
            state.rawRelationships,
            state.rawChildren,
            state.rawCheatingRecords,
            reveal,
            state.npcProfiles,
          ),
          chronicleEvents: reveal
            ? state.chronicleEvents
            : state.chronicleEvents.filter((e) => !e.isSecret),
          statusMsg: normalizedValue
            ? t('store.status.secretsRevealed')
            : t('store.status.secretsHiddenIntrigue'),
        }
      }
      return { settings: newSettings }
    })

    const keyStr = key as string
    const existingTimer = updateSettingDebounceTimers.get(keyStr)
    if (existingTimer) {
      clearTimeout(existingTimer)
      updateSettingDebounceTimers.delete(keyStr)
    }

    // Debounce continuous numeric settings (sliders and numeric inputs) by 300ms
    if (typeof normalizedValue === 'number') {
      pendingSettingUpdates.set(keyStr, normalizedValue)
      const timer = setTimeout(() => {
        updateSettingDebounceTimers.delete(keyStr)
        pendingSettingUpdates.delete(keyStr)
        sendMarasAction('updateSetting', { key, value: normalizedValue })
      }, 300)
      updateSettingDebounceTimers.set(keyStr, timer)
    } else {
      pendingSettingUpdates.delete(keyStr)
      sendMarasAction('updateSetting', { key, value: normalizedValue })
    }
  },

  dumpData: () => {
    set({ isDumpingData: true })
    sendMarasAction('dumpData')
    if (!isGameBuild) {
      setTimeout(() => {
        const timeStr = new Date().toLocaleString()
        set({
          isDumpingData: false,
          lastDumpResult: {
            success: true,
            fileName: `maras_dump_${new Date().toISOString().replace(/[:.]/g, '-')}.json`,
            filePath: 'Data/SKSE/Plugins/MARAS/dumps/',
            absolutePath: 'E:/Skyrim/Data/SKSE/Plugins/MARAS/dumps/maras_dump_preview.json',
            timestamp: timeStr,
          },
        })
      }, 500)
    }
  },

  setIsDumpingData: (isDumping: boolean) => {
    set({ isDumpingData: isDumping })
  },

  setLastDumpResult: (result: DataDumpResult | null) => {
    set({ lastDumpResult: result })
  },

  dumpNPCIndex: () => {
    set({ isDumpingNPCIndex: true })
    sendMarasAction('dumpNPCIndex')
    if (!isGameBuild) {
      setTimeout(() => {
        const timeStr = new Date().toLocaleString()
        set({
          isDumpingNPCIndex: false,
          lastNPCIndexDumpResult: {
            success: true,
            fileName: `maras_npc_index_${new Date().toISOString().replace(/[:.]/g, '-')}.json`,
            filePath: 'Data/SKSE/Plugins/MARAS/dumps/',
            absolutePath: 'E:/Skyrim/Data/SKSE/Plugins/MARAS/dumps/maras_npc_index_preview.json',
            totalNPCs: 1420,
            timestamp: timeStr,
          },
        })
      }, 500)
    }
  },

  setIsDumpingNPCIndex: (isDumping: boolean) => {
    set({ isDumpingNPCIndex: isDumping })
  },

  setLastNPCIndexDumpResult: (result: DataDumpResult | null) => {
    set({ lastNPCIndexDumpResult: result })
  },

  closeUi: () => {
    flushAllPendingDebouncedActions()
    if (typeof window !== 'undefined' && window.marasAction) {
      sendMarasAction('closeUi')
    } else if (typeof window !== 'undefined' && window.closeMARAS) {
      window.closeMARAS()
    } else {
      window.log?.('closeMARAS called (standalone mode)')
    }
    set({ isOpen: false })
  },

  resetSessionState: () => {
    const emptyProfiles = new Map<string, NPCProfile>()
    const emptyChildren = new Map<string, ChildRecord>()
    set((state) => ({
      isOpen: false,
      isGamePaused: false,
      npcDetailId: null,
      npcDetailPartnerId: null,
      npcDetailPreviousContext: null,
      selectedNpcId: null,
      detailPanelOpen: false,
      evaluatingChildId: null,
      matchmakingModalOpen: false,
      matchmakingTargetNpcId: null,
      aiSuggestions: [],
      isGeneratingAiSuggestions: false,
      searchQueryA: '',
      searchQueryB: '',
      searchQueryModal: '',
      searchResultsA: [],
      searchResultsB: [],
      searchResultsModal: [],
      isSearchingA: false,
      isSearchingB: false,
      isSearchingModal: false,
      isLoadingAllNpcs: false,
      npcProfiles: emptyProfiles,
      ...computeVisibleSecretsState(
        [],
        emptyChildren,
        [],
        Boolean(state.settings.revealSecretsInUI),
        emptyProfiles,
      ),
      chronicleEvents: [],
      affectionData: new Map<string, AffectionData>(),
      hierarchyRanks: ['', '', ''],
      playerHomes: [],
      householdBuffs: null,
      isLoadingBuffs: false,
    }))
  },

  refreshData: () => {
    flushAllPendingDebouncedActions()
    const { isInGame, npcDetailId, npcDetailPartnerId } = get()
    if (isInGame) {
      sendMarasAction('fetchOverview')
      sendMarasAction('fetchNPCList')
      sendMarasAction('fetchAllSkyrimNpcs')
      sendMarasAction('fetchMatchmakingData')
      sendMarasAction('fetchHouseholdBuffs')
      if (npcDetailId) {
        sendMarasAction('fetchNPCDetail', { formId: npcDetailId })
      }
      if (npcDetailPartnerId) {
        sendMarasAction('fetchNPCDetail', { formId: npcDetailPartnerId })
      }
      set({ statusMsg: t('store.status.refreshedSkse') })
    } else {
      set({ statusMsg: t('store.status.refreshedStandalone') })
    }
  },

  logTestSignal: () => {
    const { statusMsg } = get()
    window.log?.(`Test signal dispatched from MARAS UI Store [Status: ${statusMsg}]`)
  },
}))
