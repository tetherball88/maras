export enum RelationshipStatus {
  Candidate = 0,
  Engaged = 1,
  Married = 2,
  Divorced = 3,
  Jilted = 4,
  Dating = 5,
  Lover = 6,
  ExDating = 7,
  ExLover = 8,
  Unknown = 255,
}

export enum SocialClass {
  Outcast = 0,
  Poverty = 1,
  Working = 2,
  Middle = 3,
  Wealthy = 4,
  Religious = 5,
  Nobles = 6,
  Rulers = 7,
}

export enum SkillType {
  Warrior = 0,
  Mage = 1,
  Rogue = 2,
  Craftsman = 3,
  Ranger = 4,
  Orator = 5,
}

export enum Temperament {
  Proud = 0,
  Humble = 1,
  Jealous = 2,
  Romantic = 3,
  Independent = 4,
}

export enum AffairType {
  Casual = 0,
  Dating = 1,
  Lover = 2,
}

export enum AffairStatus {
  Ongoing = 0,
  EndedBreakup = 1,
  EndedVictimSplit = 2,
  Allowed = 3,
  EndedConfronted = 4,
}

export enum AffairStage {
  Talking = 0,
  Physical = 1,
}

export interface CheatingRecord {
  cheaterId: string
  victimId: string
  affairPartnerId: string
  count: number
  lastTimestamp: number
  isSecret: boolean
  affairType?: AffairType
  affairStatus?: AffairStatus
  affairStage?: AffairStage
}

export type ChildStage = 'unborn' | 'infant' | 'child' | 'training' | 'adult'

export interface TrainingDiscountEntry {
  percent: number
  reason: string
}

export interface IntegrationWarning {
  id: string
  modName: string
  details: string[]
}

export interface ChildRecord {
  childId: string
  name: string
  timestamp: number
  isAdopted?: boolean
  guardianAId?: string
  guardianBId?: string
  guardianAName?: string
  guardianBName?: string
  bioMotherId?: string
  bioFatherId?: string
  bioMotherName?: string
  bioFatherName?: string
  presumedFatherId?: string
  presumedFatherName?: string
  stage?: ChildStage
  isEphemeral?: boolean
  hasRefID?: boolean
  canGrowInfant?: boolean
  trainingLocation?: string
  trainingClassIndex?: number
  trainingClassName?: string
  trainingStartGameDay?: number
  isBiologicalChild?: boolean
  conceptionTimestamp?: number
  birthTimestamp?: number
  isSecret?: boolean
  isSecretForBioFather?: boolean
  isSecretForPartner?: boolean
  isPregnancySecretForPartner?: boolean
  hasPhenotypeMismatch?: boolean
  discoveredByPartner?: boolean
  discoveredByBioFather?: boolean
  hasBeastblood?: boolean
  blockedFromAdoptionReason?: string
  blockedFromAdoptionIsPermanent?: boolean
  blockedFromAdoptionQuestKey?: string
  blockedFromAdoptionQuestLabel?: string
  questProtectionOverridden?: boolean
  questProtectionUnderlyingReason?: string
  trainingDiscounts?: Record<string, TrainingDiscountEntry>
  gender?: 'male' | 'female' | 'unknown' | 'undefined'
}

export interface StatusChangeRecord {
  fromStatus: RelationshipStatus
  toStatus: RelationshipStatus
  timestamp: number
  initiatorFormId: string
}

export interface PlayerHouse {
  formId: string
  name: string
  locationName?: string
}

export interface ChildCompanionInfo {
  formId: string
  name: string
}

export interface CompactNPC {
  formId: string
  name: string
  race: string
  gender?: 'male' | 'female' | 'unknown' | 'undefined'
  isChild?: boolean
  pluginName?: string
}

export interface NPCProfile {
  formId: string
  name: string
  race: string
  gender?: 'male' | 'female' | 'unknown' | 'undefined'
  socialClass: SocialClass
  skillType: SkillType
  temperament: Temperament
  currentHome?: string
  originalHome?: string
  homeMarker?: string
  stayAtHome?: boolean
  scheduleMode?: 'stay_at_home' | 'commute_off_work' | 'original_routine'
  currentPackage?: string
  isChild?: boolean
  stage?: ChildStage
  isEphemeral?: boolean
  hasRefID?: boolean
  canGrowInfant?: boolean
  trainingLocation?: string
  trainingClassIndex?: number
  trainingClassName?: string
  trainingStartGameDay?: number
  critterBanned?: boolean
  petBanned?: boolean
  currentCritter?: ChildCompanionInfo | null
  currentPet?: ChildCompanionInfo | null
  pluginName?: string
  blockedFromAdoptionReason?: string
  blockedFromAdoptionIsPermanent?: boolean
  blockedFromAdoptionQuestKey?: string
  blockedFromAdoptionQuestLabel?: string
  questProtectionOverridden?: boolean
  questProtectionUnderlyingReason?: string
  pendingIntent?: string
  hasBeastblood?: boolean
  compatibility?: NpcCompatibilityDetail
}

export interface RelationshipPair {
  actorA: string
  actorB: string
  status: RelationshipStatus
  isOpen: boolean
  statusHistory: StatusChangeRecord[]
}

export interface AffectionData {
  formId: string
  permanent: number
  decayMultiplier: number
  daysSinceLastInteraction: number
}

export interface QuestProtectedChildInfo {
  formId: string
  name: string
  pluginName?: string
  questCode?: string
  reason: string
  isPermanent?: boolean
  canIgnoreQuest?: boolean
  activeQuestKey?: string
  activeQuestLabel?: string
}

export interface UnblockedChildInfo {
  formId: string
  name: string
  pluginName?: string
  underlyingReason?: string
  isPermanent?: boolean
}

export interface IgnoredProtectionQuestInfo {
  questKey: string
  label: string
}

export interface TrainingCatalogItem {
  index: number
  id?: string
  className: string
  location: string
  description?: string
  image?: string
  costMultiplier: number
  effectiveCost?: number
  requirementMet?: boolean
  factionKey?: string
  factionLabel?: string
  requiresBeastblood?: boolean
  hasSkyrimLocation?: boolean
}

export interface MarasSettings {
  skipWedding: boolean
  affectionDecayMult: number
  enablePolygamy: boolean
  disablePolygamyQuest?: boolean
  toggleUIKey: number
  toggleUIModCtrl: boolean
  toggleUIModShift: boolean
  toggleUIModAlt: boolean
  startDialGender: number
  minRelRankForDial: number
  hasSkyrimNet: boolean
  simulateNoSkyrimNet?: boolean
  enableConfirmationModal?: boolean
  enableScenes?: boolean
  scenesCooldownHours?: number
  enableScenes_Lover?: boolean
  enableScenes_Dating?: boolean
  enableScenes_Engaged?: boolean
  enableScenes_Married?: boolean
  enableScenes_OpenRelationship?: boolean
  enableScenes_Cheating?: boolean
  enableScenes_CheatingDiscovered?: boolean
  enableScenes_CheatingCaught?: boolean
  enableIntimateWalkIn_OpenRelationship?: boolean
  enableIntimateWalkIn_Cheating?: boolean
  enableIntimateCheatingDetection?: boolean
  // Location Types for Scenes
  // Interiors
  enableScenes_LocTypeTemple?: boolean
  enableScenes_LocTypeStore?: boolean
  enableScenes_LocTypeStewardsDwelling?: boolean
  enableScenes_LocTypeInn?: boolean
  enableScenes_LocTypeHouse?: boolean
  enableScenes_LocTypeBarracks?: boolean
  enableScenes_LocTypeGuild?: boolean
  // Player Houses
  enableScenes_LocTypePlayerHouse?: boolean
  enableScenes_BYOH_LocTypeHomestead?: boolean
  // Streets
  enableScenes_LocTypeTown?: boolean
  enableScenes_LocTypeSettlement?: boolean
  enableScenes_LocTypeOrcStronghold?: boolean
  enableScenes_LocTypeCity?: boolean
  enableScenes_LocTypeLumberMill?: boolean
  enableScenes_LocTypeFarm?: boolean
  enableConfirmPlayerNpc: boolean
  enableConfirmNpcNpc: boolean
  confirmStatusChange_Dating: boolean
  confirmStatusChange_Engagement: boolean
  confirmStatusChange_Lover: boolean
  confirmStatusChange_Marry: boolean
  confirmBreakup_Dating: boolean
  confirmBreakup_Engagement: boolean
  confirmBreakup_Lover: boolean
  confirmDivorce: boolean
  confirmDivorceDuringLowAffectionQuest: boolean
  confirmOpenRelationship: boolean
  confirmCloseRelationship: boolean
  alwaysSuccess: boolean
  debugSpell: boolean
  logLevel: number
  logDestination: number
  childCustodyGenderPolicy: number
  childCustodyPlayerPolicy: number
  childCustodyPrioritizeBioParent: boolean
  globalBanCritter?: boolean
  globalBanPet?: boolean
  childTrainingDurationDays?: number
  childTrainingCost?: number
  childTrainingRequireFaction?: boolean
  enableAutonomousFamilyLifecycle?: boolean
  autonomousFamilyAllowPlayerPartnerSideChildren?: boolean
  autonomousFamilyAllowTraining?: boolean
  familyLifecycleIntervalDays?: number
  maxChildrenPerNpcCouple?: number
  nativePregnancyDays?: number
  nativeInfancyDays?: number
  minChildDaysBeforeAutonomousTraining?: number
  autonomousFamilyAllowVanillaChildren?: boolean
  allowAdoptFjotraAfterQuest?: boolean
  protectChildrenInModdedQuests?: boolean
  groupFamilyUnitHousing?: boolean
  questProtectedChildren?: QuestProtectedChildInfo[]
  unblockedChildren?: UnblockedChildInfo[]
  ignoredProtectionQuests?: IgnoredProtectionQuestInfo[]
  playerTrainingFactions?: {
    playerGold: number
    [key: string]: boolean | number | undefined
  }
  trainingCatalog?: TrainingCatalogItem[]
  skyrimnetActionRadius?: number
  skyrimnetUseLLMMemories?: boolean
  skyrimnetUseDecisions?: boolean
  matchmakingEnabled?: boolean
  matchmakingIntervalDays?: number
  matchmakingMaxSuggestions?: number
  matchmakingNpcCooldownDays?: number
  matchmakingAllowBreakups?: boolean
  matchmakingAllowOpenClose?: boolean
  matchmakingAllowCheating?: boolean
  matchmakingOrientation?: number
  matchmakingConfirmResults?: boolean
  playerPartnerCheatingAgencyEnabled?: boolean
  playerPartnerOpenRelAgencyEnabled?: boolean

  playerPartnerCheatingChanceMultiplier?: number
  playerPartnerCheatingMaxRollCap?: number
  playerPartnerCheatingMaxSecretLovers?: number
  playerPartnerCheatingAllowWhenHappy?: boolean
  playerPartnerCheatingEnableNeglect?: boolean
  playerPartnerCheatingEnableRevenge?: boolean
  playerPartnerCheatingEnableHierarchy?: boolean
  playerPartnerCheatingEnableChildrenAnchor?: boolean
  playerPartnerCheatingUseLLM?: boolean
  playerPartnerCheatingConfirmResults?: boolean
  lonelinessThresholdDays?: number
  playerPartnerAgencyOpenLoverChanceMultiplier?: number
  playerPartnerAgencyBreakupChanceMultiplier?: number
  playerPartnerAgencyEnableForceGreets?: boolean
  playerPartnerAgencyEnableHomeArrivalEvents?: boolean
  multLonelinessDecayStart?: number
  multPartnerAgencyScanInterval?: number
  multRecentAttentionWindow?: number
  multVeryRecentVisitWindow?: number
  multNeglectGrowthStart?: number
  multContentNeglectStart?: number
  multProlongedAbsencePenalty?: number
  multAffairTalkingEscalation?: number
  multMinSideFlingAgeForBreakup?: number
  multPartnerIntentTTL?: number
  multHomeArrivalCooldown?: number
  multAffairFatigueStart?: number
  multRomanticAttendedBreakup?: number
  multSuggestOpenNeglectMin?: number
  paternityBaseChance?: number
  paternityDailyGrowth?: number
  paternityMaxChance?: number
  paternityPhenotypeBaseChance?: number
  paternityPhenotypeDailyGrowth?: number
  paternityPhenotypeMaxChance?: number
  paternityPhenotypeBirthChance?: number
  paternityNonSkyrimNetRevealChance?: number
  paternityBreakupChance?: number
  paternityBioStepUpChance?: number
  paternityForceDiceRolls?: boolean
  revealSecretsInUI?: boolean
  uiFullScreen?: boolean
  uiScale?: number
  autoPauseOnOpen?: boolean
  language?: string
  resolvedLanguage?: string
  hasFmr?: boolean
  hasLegacyFertilityMode?: boolean
  hasBeeingFemale?: boolean
  hasMorwha?: boolean
  hasAdultChildSpawner?: boolean
  hasOStim?: boolean
  hasSexLab?: boolean
  dashboardTourCompleted?: boolean
  suppressIntroOnNewSaves?: boolean
}

export interface LocaleMeta {
  code: string
  name: string
  nativeName: string
  author?: string
  marasVersion?: string
  fontFamily?: string
}

export interface LocalePayload {
  selectedLanguage: string
  resolvedLanguage: string
  detectedSkyrimLanguage?: string
  fontFamily?: string
  availableLanguages: LocaleMeta[]
  strings: Record<string, string>
}

export enum MatchmakingOrientation {
  Any = 0,
  Heterosexual = 1,
  Homosexual = 2,
  Gay = 3,
  Lesbian = 4,
  HeteroAndGay = 5,
  HeteroAndLesbian = 6,
}

export interface MatchmakingSettings {
  enabled: boolean
  intervalDays: number
  maxSuggestions: number
  npcCooldownDays: number
  allowBreakups: boolean
  allowOpenClose: boolean
  allowCheating: boolean
  orientation: MatchmakingOrientation
  useLLM?: boolean
  generateMemories?: boolean
  evaluationStep?: boolean
  confirmResults?: boolean
  diceRollChanceNewDating?: number
  diceRollChanceNewEngaged?: number
  diceRollChanceNewLoverAllowed?: number
  diceRollChanceNewLoverCheating?: number
  diceRollChanceAdvance?: number
  diceRollChanceBreakup?: number
  diceRollChanceOpenClose?: number
  playerPartnerCheatingAgencyEnabled?: boolean
  playerPartnerOpenRelAgencyEnabled?: boolean

  playerPartnerCheatingChanceMultiplier?: number
  playerPartnerCheatingMaxRollCap?: number
  playerPartnerCheatingMaxSecretLovers?: number
  playerPartnerCheatingAllowWhenHappy?: boolean
  playerPartnerCheatingEnableNeglect?: boolean
  playerPartnerCheatingEnableRevenge?: boolean
  playerPartnerCheatingEnableHierarchy?: boolean
  playerPartnerCheatingEnableChildrenAnchor?: boolean
  playerPartnerCheatingUseLLM?: boolean
  playerPartnerCheatingConfirmResults?: boolean
  lonelinessThresholdDays?: number
  playerPartnerAgencyOpenLoverChanceMultiplier?: number
  playerPartnerAgencyBreakupChanceMultiplier?: number
  playerPartnerAgencyEnableForceGreets?: boolean
  playerPartnerAgencyEnableHomeArrivalEvents?: boolean
  multLonelinessDecayStart?: number
  multPartnerAgencyScanInterval?: number
  multRecentAttentionWindow?: number
  multVeryRecentVisitWindow?: number
  multNeglectGrowthStart?: number
  multContentNeglectStart?: number
  multProlongedAbsencePenalty?: number
  multAffairTalkingEscalation?: number
  multMinSideFlingAgeForBreakup?: number
  multPartnerIntentTTL?: number
  multHomeArrivalCooldown?: number
  multAffairFatigueStart?: number
  multRomanticAttendedBreakup?: number
  multSuggestOpenNeglectMin?: number
}

export interface NpcMemoryEntry {
  actor?: string
  actorFormId?: string
  content: string
  location?: string
  emotion?: string
  importance_score?: number
  tags?: string[]
  type?: string
}

export interface AiMatchSuggestion {
  formId: string
  name?: string
  actorAFormId?: string
  actorAName?: string
  suggestedStatus: RelationshipStatus
  action?: string // "new", "advance", "breakup", "open", "close"
  targetStatus?: string
  selected: boolean
  compatibilityScore?: number
  reasoning?: string
  memory?: string
  dualMemories?: NpcMemoryEntry[]
  isGeneratingMemory?: boolean
  isCheating?: boolean
  synergyTags?: string[]
}

export interface FamilyLifecycleSuggestion {
  id: string
  kind: 'birth' | 'training'
  selected: boolean
  motherFormId?: string
  motherName?: string
  fatherFormId?: string
  fatherName?: string
  isPlayerPartnerSideRelation?: boolean
  isPhysicalAffair?: boolean
  isOpenLover?: boolean
  isMaskedSecret?: boolean
  relationshipStatus?: string
  childFormId?: string
  childName?: string
  parentNames?: string
  trainingClassIndex?: number
  trainingClassId?: string
  trainingClassName?: string
  trainingLocationName?: string
  reason?: string
}

export interface DataDumpResult {
  success: boolean
  fileName?: string
  filePath?: string
  absolutePath?: string
  timestamp: string
  totalNPCs?: number
  error?: string
}

export interface BuffContributor {
  formId: string
  name: string
  rank?: number
  rankMultiplier?: number
  affection: number
  affectionMultiplier: number
  multiplier: number
  isFollower: boolean
}

export interface BuffItem {
  id: string
  name: string
  category: string
  categoryType: 'permanent' | 'follower'
  description: string
  baseValue: number
  unit: string
  type: string
  multiplier: number
  effectiveValue: number
  isActive: boolean
  contributors: BuffContributor[]
  potentialSpouses?: BuffContributor[]
}

export interface HouseholdBuffsData {
  permanentBuffs: BuffItem[]
  followerBuffs: BuffItem[]
  activePermanentCount: number
  activeFollowerCount: number
}

export type CompatibilityTriState = 'inherit' | 'on' | 'off'

export type CompatibilityFlagSource =
  | 'none'
  | 'auto_custom_voice'
  | 'auto_dialogue_expansion'
  | 'spid'
  | 'patch'
  | 'user'
  | 'released_after_marriage'

export interface ResolvedCompatibilityFlag {
  effective: boolean
  baseline: boolean
  source: CompatibilityFlagSource
  userOverride: CompatibilityTriState
}

export interface QuestEventCommandItem {
  commandType: string
  npcSpecifier: string
  npcFormId: string
  npcBaseFormId: string
  npcName: string
  argument: string
  isSynced: boolean
  isDeceased: boolean
  canSyncNow: boolean
}

export interface QuestEventTriggerItem {
  triggerType: 'start' | 'stage' | 'stop' | 'topicInfo' | 'global'
  triggerLabel?: string
  stage?: number
  stageDone: boolean
  commands: QuestEventCommandItem[]
}

export interface QuestEventRuleItem {
  ruleKey: string
  questFormId: string
  formKey: string
  pluginName: string
  sourceFile: string
  comment: string
  questName: string
  questEditorId: string
  currentStage: number
  isRunning: boolean
  isCompleted: boolean
  enabled: boolean
  triggers: QuestEventTriggerItem[]
}

export interface NpcCompatibilityRuleItem {
  formId: string
  baseFormId: string
  canonicalFormKey: string
  name: string
  originPlugin: string
  voiceTypeEditorId: string
  voiceTypePlugin: string
  isCustomVoice: boolean
  hasDialogueExpansion: boolean
  dialogueExpansionPlugin: string
  dialogueExpansionLineCount: number
  patchSourceFile: string
  hasExternalSpidBaseline: boolean
  isRegistered: boolean
  playerStatus: RelationshipStatus
  ignoreProposalHiddenByMarriage: boolean
  flags: {
    ignoreInitialDialogue: ResolvedCompatibilityFlag
    ignoreProposal: ResolvedCompatibilityFlag
    useNpcVoiceInMisc: ResolvedCompatibilityFlag
  }
}

export interface NpcCompatibilityDetail extends NpcCompatibilityRuleItem {
  questHooks?: QuestEventRuleItem[]
}

export interface CompatibilityAutoSettings {
  autoCustomVoiceGreetings: boolean
  autoDialogueExpansionGreetings: boolean
}

export interface CompatibilityOverviewData {
  autoSettings: CompatibilityAutoSettings
  questEvents: QuestEventRuleItem[]
  npcRules: NpcCompatibilityRuleItem[]
}

export type PersonalHistoryEntryKind =
  | 'affection'
  | 'child_milestone'
  | 'maras_memory'
  | 'intimate_scene'
  | 'life_event'

export interface PersonalHistoryEntryPayload {
  seqId: number
  kind: PersonalHistoryEntryKind
  gameDay: number
  code: string
  delta: number
  resultingScore: number
  text: string
  secondaryText: string
  isSecret?: boolean
  relatedActorId?: string
  relatedActorName?: string
}

export interface SkyrimNetMemoryItem {
  id?: number
  content: string
  type?: string
  emotion?: string
  location?: string
  importance?: number
  gameDay?: number
  timestamp?: string
}

export interface NpcHistoryPayload {
  formId: string
  entries: PersonalHistoryEntryPayload[]
  todayDailyAffection: Record<string, number>
  skyrimNetAvailable: boolean
  skyrimNetMemoriesLoaded: boolean
  skyrimNetMemories: SkyrimNetMemoryItem[]
}

export interface WorldChronicleEventPayload {
  seqId: number
  kind: PersonalHistoryEntryKind
  gameDay: number
  code: string
  subjectId?: string
  subjectName?: string
  relatedActorId?: string
  relatedActorName?: string
  text: string
  secondaryText: string
  involvesPlayer: boolean
  isSecret?: boolean
}

export * from './types/modal'

