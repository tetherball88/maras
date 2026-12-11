import {
  AffairStatus,
  CheatingRecord,
  ChildRecord,
  NPCProfile,
  PersonalHistoryEntryPayload,
  RelationshipPair,
  RelationshipStatus,
  SkyrimNetMemoryItem,
} from '../../types'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { areSameFormId } from '../../utils/statusAvailability'
import { isActorChild } from '../../utils/childUtils'
import { formatGameDay } from '../../utils/dateUtils'
import {
  buildChronicleEvents,
  ChronicleActorRef,
  ChronicleEvent,
} from '../overview/chronicleEvents'

export type PersonalHistoryCategory =
  | 'affection'
  | 'relationship'
  | 'family'
  | 'intimacy'
  | 'memory'

export type PersonalHistoryItemKind =
  | 'status'
  | 'affair'
  | 'birth'
  | 'adoption'
  | 'expecting'
  | 'training'
  | 'affection'
  | 'child_milestone'
  | 'intimate_scene'
  | 'maras_memory'
  | 'skyrimnet_memory'
  | 'life_event'

export interface PersonalHistoryTimelineItem {
  id: string
  kind: PersonalHistoryItemKind
  category: PersonalHistoryCategory
  timestamp: number
  orderIndex: number
  templateKey?: string
  actorTokens?: Record<string, ChronicleActorRef>
  textTokens?: Record<string, string>
  searchText: string
  // Status / affair fields (from backfilled Chronicle events)
  status?: RelationshipStatus
  fromStatus?: RelationshipStatus
  affairIsSecret?: boolean
  affairStatus?: AffairStatus
  // Persisted personal history fields
  code?: string
  delta?: number
  resultingScore?: number
  bodyText?: string
  detailText?: string
  emotion?: string
  location?: string
  timestampLabel?: string
  frameworkLabel?: string
  relatedActor?: ChronicleActorRef
  isSecret?: boolean
}

export interface PersonalHistoryDayChapter {
  key: string
  label: string
  items: PersonalHistoryTimelineItem[]
}

type TranslateFn = (
  key: string,
  vars?: Record<string, string | number | boolean | undefined | null>,
) => string

function isValidFormId(id?: string): id is string {
  return Boolean(id && id !== '00000000' && id !== '00700000')
}

function resolveActorRef(
  id: string | undefined,
  fallbackName: string | undefined,
  npcProfiles: Map<string, NPCProfile>,
  t: TranslateFn,
): ChronicleActorRef | null {
  if (!isValidFormId(id)) {
    return fallbackName ? { name: fallbackName } : null
  }
  if (areSameFormId(id, PLAYER_FORM_ID)) {
    return {
      id: PLAYER_FORM_ID,
      name: npcProfiles.get(PLAYER_FORM_ID)?.name || t('shared.playerFallback'),
    }
  }
  const profile = npcProfiles.get(id)
  const rawName = profile?.name && !profile.name.startsWith('NPC_') ? profile.name : undefined
  const cleanFallback = fallbackName && !fallbackName.startsWith('NPC_') ? fallbackName : undefined
  return {
    id,
    name: rawName || cleanFallback || profile?.name || t('shared.npcWithId', { id }),
  }
}

export function getAffectionReasonLabel(code: string, t: TranslateFn): string {
  const norm = (code || 'direct').toLowerCase().trim()
  const keyMap: Record<string, string> = {
    gift: 'npcDetail.history.reasonGift',
    intimacy: 'npcDetail.history.reasonIntimacy',
    awww: 'npcDetail.history.reasonAwww',
    slept: 'npcDetail.history.reasonSlept',
    dialoguestarted: 'npcDetail.history.reasonDialogue',
    dialogue: 'npcDetail.history.reasonDialogue',
    promotion: 'npcDetail.history.reasonPromotion',
    loneliness: 'npcDetail.history.reasonLoneliness',
    decay: 'npcDetail.history.reasonLoneliness',
    manual_ui: 'npcDetail.history.reasonManualUi',
    direct: 'npcDetail.history.reasonDirect',
    proposal_rejected_by_partner: 'npcDetail.history.reasonProposalRejected',
    pregnancy_conceived: 'npcDetail.history.reasonPregnancyConceived',
    pregnancy_lost: 'npcDetail.history.reasonPregnancyLost',
    child_birth: 'npcDetail.history.reasonChildBirth',
    child_adopted: 'npcDetail.history.reasonChildAdopted',
    child_milestone: 'npcDetail.history.reasonChildMilestone',
    child_milestone_child: 'npcDetail.history.reasonChildGrew',
    child_milestone_training: 'npcDetail.history.reasonChildTraining',
    child_milestone_adult: 'npcDetail.history.reasonChildGraduated',
    cheating_caught: 'npcDetail.history.reasonCheatingCaught',
    affair_confessed: 'npcDetail.history.reasonAffairConfessed',
    affair_exposed: 'npcDetail.history.reasonAffairExposed',
    affair_resolved: 'npcDetail.history.reasonAffairResolved',
    open_rel_toggled: 'npcDetail.history.reasonOpenRelToggled',
    open_rel_opened: 'npcDetail.history.reasonOpenRelOpened',
    open_rel_closed: 'npcDetail.history.reasonOpenRelClosed',
    open_rel_walkin: 'npcDetail.history.reasonOpenRelWalkIn',
    paternity_revealed: 'npcDetail.history.reasonPaternityRevealed',
  }
  if (keyMap[norm]) {
    return t(keyMap[norm])
  }
  if (norm.startsWith('pregnancy_lost')) return t('npcDetail.history.reasonPregnancyLost')
  if (norm.startsWith('pregnancy')) return t('npcDetail.history.reasonPregnancyConceived')
  if (norm.startsWith('paternity')) return t('npcDetail.history.reasonPaternityRevealed')
  if (norm.startsWith('child_milestone')) return t('npcDetail.history.reasonChildMilestone')
  if (norm.startsWith('affair_')) return t('npcDetail.history.reasonAffairResolved')
  if (norm.startsWith('open_rel')) return t('npcDetail.history.reasonOpenRelToggled')

  // Readable fallback for any custom/modded affection reason
  return norm
    .replace(/[_-]+/g, ' ')
    .replace(/\b\w/g, (ch) => ch.toUpperCase())
}

function formatFrameworkLabel(code: string, t: TranslateFn): string {
  const norm = (code || '').toLowerCase()
  if (norm === 'ostim') return 'OStim'
  if (norm === 'sexlab') return 'SexLab'
  if (norm === 'awww') return 'Awww'
  return t('npcDetail.history.badgeIntimacy')
}

function formatRankLabel(raw: string, t: TranslateFn): string {
  const norm = (raw || '').toLowerCase()
  if (norm === '1st') return t('overview.hierarchy.rank1')
  if (norm === '2nd') return t('overview.hierarchy.rank2')
  if (norm === '3rd') return t('overview.hierarchy.rank3')
  return t('npcDetail.history.rankSubordinate')
}

function buildLifeEventTemplate(
  code: string,
  relatedActor: ChronicleActorRef | undefined,
  detailText: string,
  t: TranslateFn,
): {
  category: PersonalHistoryCategory
  templateKey: string
  actorTokens?: Record<string, ChronicleActorRef>
  textTokens?: Record<string, string>
} {
  const norm = (code || '').toLowerCase()
  const otherRef = relatedActor || { name: detailText || t('shared.unknownNpc') }
  switch (norm) {
    case 'widowed':
      return {
        category: 'relationship',
        templateKey: 'npcDetail.history.lifeWidowed',
        actorTokens: { actor: otherRef },
      }
    case 'partner_deceased':
      return {
        category: 'relationship',
        templateKey: 'npcDetail.history.lifePartnerDeceased',
        actorTokens: { actor: otherRef },
      }
    case 'relationship_opened':
      return {
        category: 'relationship',
        templateKey: 'npcDetail.history.lifeRelationshipOpened',
        actorTokens: { actor: otherRef },
      }
    case 'relationship_closed':
      return {
        category: 'relationship',
        templateKey: 'npcDetail.history.lifeRelationshipClosed',
        actorTokens: { actor: otherRef },
      }
    case 'proposal_declined':
      return {
        category: 'relationship',
        templateKey: detailText
          ? 'npcDetail.history.lifeProposalDeclinedStatus'
          : 'npcDetail.history.lifeProposalDeclined',
        actorTokens: { actor: otherRef },
        textTokens: detailText ? { status: detailText } : undefined,
      }
    case 'proposal_rejected':
      return {
        category: 'relationship',
        templateKey: detailText
          ? 'npcDetail.history.lifeProposalRejectedStatus'
          : 'npcDetail.history.lifeProposalRejected',
        actorTokens: { actor: otherRef },
        textTokens: detailText ? { status: detailText } : undefined,
      }
    case 'hierarchy_promoted':
      return {
        category: 'relationship',
        templateKey: 'npcDetail.history.lifeHierarchyPromoted',
        textTokens: { rank: formatRankLabel(detailText, t) },
      }
    case 'hierarchy_demoted':
      return {
        category: 'relationship',
        templateKey: 'npcDetail.history.lifeHierarchyDemoted',
        textTokens: { rank: formatRankLabel(detailText, t) },
      }
    case 'moved_home':
      return {
        category: 'family',
        templateKey: 'npcDetail.history.lifeMovedHome',
        textTokens: { home: detailText || t('npcDetail.history.familyHomeFallback') },
      }
    case 'pregnancy_lost':
      return relatedActor
        ? {
            category: 'family',
            templateKey: 'npcDetail.history.lifePregnancyLostPartner',
            actorTokens: { actor: relatedActor },
          }
        : {
            category: 'family',
            templateKey: 'npcDetail.history.lifePregnancyLostSelf',
          }
    default:
      return {
        category: 'relationship',
        templateKey: 'npcDetail.history.lifeGeneric',
        textTokens: { detail: detailText || norm },
      }
  }
}

function chronicleInvolvesActor(
  ev: ChronicleEvent,
  npcId: string,
  children: Map<string, ChildRecord>,
): boolean {
  for (const ref of Object.values(ev.actorTokens)) {
    if (ref.id && areSameFormId(ref.id, npcId)) {
      return true
    }
  }
  // Training events in Chronicle only carry { child } in actorTokens; also include on parents/guardians!
  if (ev.kind === 'training') {
    const childTokenId = ev.actorTokens.child?.id
    if (childTokenId) {
      const childRec = children.get(childTokenId)
      if (childRec && isActorChild(childRec, npcId)) {
        return true
      }
    }
  }
  return false
}

function buildChildMilestoneTemplate(
  code: string,
  childRef: ChronicleActorRef,
  detailText: string,
  secondaryText: string,
  t: TranslateFn,
): { templateKey: string; actorTokens: Record<string, ChronicleActorRef>; textTokens?: Record<string, string> } {
  const norm = (code || '').toLowerCase()
  const location = detailText || t('household.children.defaultAcademy')
  switch (norm) {
    case 'expecting':
      return {
        templateKey: 'npcDetail.history.childExpecting',
        actorTokens: { child: childRef },
      }
    case 'born':
      return {
        templateKey: 'npcDetail.history.childBorn',
        actorTokens: { child: childRef },
      }
    case 'adopted':
      return {
        templateKey: 'npcDetail.history.childAdopted',
        actorTokens: { child: childRef },
      }
    case 'grew_child':
      return {
        templateKey: 'npcDetail.history.childGrewUp',
        actorTokens: { child: childRef },
      }
    case 'sent_to_training':
      return secondaryText
        ? {
            templateKey: 'npcDetail.history.childSentTrainingClass',
            actorTokens: { child: childRef },
            textTokens: { location, className: secondaryText },
          }
        : {
            templateKey: 'npcDetail.history.childSentTraining',
            actorTokens: { child: childRef },
            textTokens: { location },
          }
    case 'became_adult':
      return secondaryText
        ? {
            templateKey: 'npcDetail.history.childBecameAdultClass',
            actorTokens: { child: childRef },
            textTokens: { location, className: secondaryText },
          }
        : {
            templateKey: 'npcDetail.history.childBecameAdult',
            actorTokens: { child: childRef },
            textTokens: { location },
          }
    case 'paternity_revealed':
      return {
        templateKey: 'npcDetail.history.childPaternityRevealed',
        actorTokens: { child: childRef },
      }
    case 'travel_started':
      return {
        templateKey: 'npcDetail.history.childTravelStarted',
        actorTokens: { child: childRef },
        textTokens: { destination: detailText || t('npcDetail.history.skyrimFallback') },
      }
    case 'family_visit':
      return {
        templateKey: 'npcDetail.history.childFamilyVisit',
        actorTokens: { child: childRef },
        textTokens: { destination: detailText || t('npcDetail.history.familyHomeFallback') },
      }
    case 'custody_gained':
      return {
        templateKey: 'npcDetail.history.childCustodyGained',
        actorTokens: { child: childRef },
      }
    case 'custody_inherited':
    case 'inherited':
      return {
        templateKey: 'npcDetail.history.childCustodyInherited',
        actorTokens: { child: childRef },
      }
    case 'custody_retained_divorce':
      return {
        templateKey: 'npcDetail.history.childCustodyRetainedDivorce',
        actorTokens: { child: childRef },
      }
    case 'custody_lost':
      return {
        templateKey: 'npcDetail.history.childCustodyLost',
        actorTokens: { child: childRef },
      }
    case 'custody_lost_divorce':
      return {
        templateKey: 'npcDetail.history.childCustodyLostDivorce',
        actorTokens: { child: childRef },
      }
    case 'custody_transferred':
      return detailText
        ? {
            templateKey: 'npcDetail.history.childCustodyTransferred',
            actorTokens: { child: childRef },
            textTokens: { guardians: detailText },
          }
        : {
            templateKey: 'npcDetail.history.childCustodyChanged',
            actorTokens: { child: childRef },
          }
    case 'child_orphaned':
      return {
        templateKey: 'npcDetail.history.childOrphaned',
        actorTokens: { child: childRef },
      }
    case 'guardians_changed':
    case 'custody_divorce':
      return {
        templateKey: 'npcDetail.history.childCustodyChanged',
        actorTokens: { child: childRef },
      }
    case 'child_deceased':
      return {
        templateKey: 'npcDetail.history.childDeceased',
        actorTokens: { child: childRef },
      }
    case 'parent_deceased':
      return {
        templateKey: 'npcDetail.history.childParentDeceased',
        actorTokens: { parent: childRef },
      }
    case 'child_moved_home':
      return {
        templateKey: 'npcDetail.history.childMovedHome',
        actorTokens: { child: childRef },
        textTokens: { home: detailText || t('npcDetail.history.familyHomeFallback') },
      }
    case 'child_adopted_pet':
      return {
        templateKey: 'npcDetail.history.childAdoptedPet',
        actorTokens: { child: childRef },
        textTokens: { pet: detailText || t('npcDetail.history.petFallback') },
      }
    case 'child_adopted_critter':
      return {
        templateKey: 'npcDetail.history.childAdoptedCritter',
        actorTokens: { child: childRef },
        textTokens: { critter: detailText || t('npcDetail.history.critterFallback') },
      }
    case 'child_beastblood':
      return {
        templateKey: 'npcDetail.history.childBeastblood',
        actorTokens: { child: childRef },
      }
    case 'child_daedric_blessing':
      return {
        templateKey: 'npcDetail.history.childDaedricBlessing',
        actorTokens: { child: childRef },
        textTokens: { blessing: detailText || t('npcDetail.history.blessingFallback') },
      }
    default:
      return {
        templateKey: 'npcDetail.history.childGenericMilestone',
        actorTokens: { child: childRef },
        textTokens: { detail: detailText || norm },
      }
  }
}

export function buildPersonalHistoryTimeline(params: {
  npcId: string
  persistedEntries: PersonalHistoryEntryPayload[]
  skyrimNetMemories?: SkyrimNetMemoryItem[]
  relationships: RelationshipPair[]
  children: Map<string, ChildRecord>
  cheatingRecords: CheatingRecord[]
  npcProfiles: Map<string, NPCProfile>
  t: TranslateFn
}): PersonalHistoryTimelineItem[] {
  const {
    npcId,
    persistedEntries,
    skyrimNetMemories = [],
    relationships,
    children,
    cheatingRecords,
    npcProfiles,
    t,
  } = params
  const items: PersonalHistoryTimelineItem[] = []
  let seq = 0

  // Track persisted child milestones and MARAS memory content for clean deduplication
  const persistedChildKeys = new Set<string>()
  const marasMemoryContents = new Set<string>()
  for (const e of persistedEntries) {
    if (e.kind === 'child_milestone' && e.relatedActorId) {
      persistedChildKeys.add(`${e.relatedActorId.toUpperCase()}:${e.code.toLowerCase()}`)
    }
    if (e.kind === 'maras_memory' && e.text) {
      marasMemoryContents.add(e.text.trim().toLowerCase())
    }
  }

  // 1. Persisted personal history entries (affection, child milestones, OStim/SexLab intimacy, MARAS memories)
  for (const e of persistedEntries) {
    const relRef = e.relatedActorId
      ? resolveActorRef(e.relatedActorId, e.relatedActorName, npcProfiles, t) ?? undefined
      : undefined

    if (e.kind === 'affection') {
      const reasonLabel = getAffectionReasonLabel(e.code, t)
      items.push({
        id: `ph-aff-${e.seqId}`,
        kind: 'affection',
        category: 'affection',
        timestamp: e.gameDay,
        orderIndex: e.seqId || ++seq,
        code: e.code,
        delta: e.delta,
        resultingScore: e.resultingScore,
        bodyText: reasonLabel,
        detailText: e.text || undefined,
        relatedActor: relRef,
        isSecret: e.isSecret,
        searchText: `${reasonLabel} ${e.code} ${e.text || ''} ${relRef?.name || ''}`.toLowerCase(),
      })
    } else if (e.kind === 'life_event') {
      const built = buildLifeEventTemplate(e.code, relRef, e.text, t)
      items.push({
        id: `ph-life-${e.seqId}`,
        kind: 'life_event',
        category: built.category,
        timestamp: e.gameDay,
        orderIndex: e.seqId || ++seq,
        code: e.code,
        templateKey: built.templateKey,
        actorTokens: built.actorTokens,
        textTokens: built.textTokens,
        relatedActor: relRef,
        isSecret: e.isSecret,
        searchText: `${e.code} ${e.text} ${relRef?.name || ''}`.toLowerCase(),
      })
    } else if (e.kind === 'child_milestone') {
      const childRef =
        relRef || {
          id: e.relatedActorId,
          name: e.relatedActorName || t('shared.unknownNpc'),
        }
      const built = buildChildMilestoneTemplate(
        e.code,
        childRef,
        e.text,
        e.secondaryText,
        t,
      )
      items.push({
        id: `ph-ch-${e.seqId}`,
        kind: 'child_milestone',
        category: 'family',
        timestamp: e.gameDay,
        orderIndex: e.seqId || ++seq,
        code: e.code,
        templateKey: built.templateKey,
        actorTokens: built.actorTokens,
        textTokens: built.textTokens,
        relatedActor: childRef,
        isSecret: e.isSecret,
        searchText: `${childRef.name} ${e.code} ${e.text} ${e.secondaryText}`.toLowerCase(),
      })
    } else if (e.kind === 'intimate_scene') {
      const fwLabel = formatFrameworkLabel(e.code, t)
      const isAwww = (e.code || '').toLowerCase() === 'awww'
      const partnerRef = relRef || { name: t('shared.unknownNpc') }
      const templateKey = isAwww
        ? e.text
          ? 'npcDetail.history.romanticMomentWithLocation'
          : 'npcDetail.history.romanticMoment'
        : e.text
          ? 'npcDetail.history.intimateSceneWithLocation'
          : 'npcDetail.history.intimateScene'
      items.push({
        id: `ph-int-${e.seqId}`,
        kind: 'intimate_scene',
        category: 'intimacy',
        timestamp: e.gameDay,
        orderIndex: e.seqId || ++seq,
        code: e.code,
        frameworkLabel: fwLabel,
        location: e.text || undefined,
        templateKey,
        actorTokens: { partner: partnerRef },
        textTokens: e.text ? { location: e.text } : undefined,
        relatedActor: partnerRef,
        isSecret: e.isSecret,
        searchText: `${partnerRef.name} ${fwLabel} ${e.text}`.toLowerCase(),
      })
    } else if (e.kind === 'maras_memory') {
      const [emotionRaw, locationRaw] = (e.secondaryText || '').split('|')
      const emotion = emotionRaw?.trim() || undefined
      const location = locationRaw?.trim() || undefined
      items.push({
        id: `ph-mem-${e.seqId}`,
        kind: 'maras_memory',
        category: 'memory',
        timestamp: e.gameDay,
        orderIndex: e.seqId || ++seq,
        code: e.code,
        bodyText: e.text,
        emotion,
        location,
        relatedActor: relRef,
        isSecret: e.isSecret,
        searchText: `${e.text} ${emotion || ''} ${location || ''} ${relRef?.name || ''}`.toLowerCase(),
      })
    }
  }

  // 1b. General SkyrimNet memories merged chronologically (deduplicating against MARAS memories)
  skyrimNetMemories.forEach((mem, idx) => {
    const cleanContent = (mem.content || '').trim()
    if (!cleanContent) return
    if (marasMemoryContents.has(cleanContent.toLowerCase())) {
      return
    }
    const ts =
      typeof mem.gameDay === 'number' && Number.isFinite(mem.gameDay) && mem.gameDay >= 0
        ? mem.gameDay
        : 0
    items.push({
      id: `sn-mem-${mem.id ?? idx}-${ts}`,
      kind: 'skyrimnet_memory',
      category: 'memory',
      timestamp: ts,
      orderIndex: mem.id ?? (skyrimNetMemories.length - idx),
      code: mem.type || undefined,
      bodyText: cleanContent,
      emotion: mem.emotion || undefined,
      location: mem.location || undefined,
      timestampLabel: mem.timestamp || undefined,
      searchText: `${cleanContent} ${mem.type || ''} ${mem.emotion || ''} ${mem.location || ''}`.toLowerCase(),
    })
  })

  // 2. Backfilled Chronicle events involving this actor (relationships, affairs, legacy child timestamps)
  const chronicle = buildChronicleEvents({
    relationships,
    children,
    cheatingRecords,
    npcProfiles,
    t,
  })

  for (const ev of chronicle) {
    if (!chronicleInvolvesActor(ev, npcId, children)) {
      continue
    }

    // Deduplicate child milestones that already exist in persisted personal history
    const childIdUpper = ev.actorTokens.child?.id?.toUpperCase()
    if (childIdUpper) {
      if (ev.kind === 'training' && persistedChildKeys.has(`${childIdUpper}:sent_to_training`)) {
        continue
      }
      if (ev.kind === 'birth' && persistedChildKeys.has(`${childIdUpper}:born`)) {
        continue
      }
      if (ev.kind === 'adoption' && persistedChildKeys.has(`${childIdUpper}:adopted`)) {
        continue
      }
      if (ev.kind === 'expecting' && persistedChildKeys.has(`${childIdUpper}:expecting`)) {
        continue
      }
    }

    if (
      ev.kind !== 'status' &&
      ev.kind !== 'birth' &&
      ev.kind !== 'adoption' &&
      ev.kind !== 'expecting' &&
      ev.kind !== 'training' &&
      ev.kind !== 'affair'
    ) {
      continue
    }

    const category: PersonalHistoryCategory =
      ev.category === 'family' ? 'family' : 'relationship'

    items.push({
      id: `chr-${ev.id}`,
      kind: ev.kind,
      category,
      timestamp: ev.timestamp,
      orderIndex: ev.orderIndex,
      templateKey: ev.templateKey,
      actorTokens: ev.actorTokens,
      textTokens: ev.textTokens,
      searchText: ev.searchText,
      status: ev.status,
      fromStatus: ev.fromStatus,
      affairIsSecret: ev.affairIsSecret,
      affairStatus: ev.affairStatus,
    })
  }

  const sortRank = (ts: number) => {
    if (Number.isNaN(ts)) return -2000000
    if (ts < 0) return -1000000 + ts
    return ts
  }

  // Causal tie-breaker for events recorded on the exact same game tick (higher = newer/later effect)
  const sameTickRank = (kind: PersonalHistoryItemKind): number => {
    switch (kind) {
      case 'maras_memory':
      case 'skyrimnet_memory':
        return 4
      case 'affection':
        return 3
      case 'child_milestone':
      case 'life_event':
      case 'intimate_scene':
        return 2
      case 'status':
      case 'affair':
      case 'birth':
      case 'adoption':
      case 'expecting':
      case 'training':
      default:
        return 1
    }
  }

  items.sort((a, b) => {
    const diff = sortRank(b.timestamp) - sortRank(a.timestamp)
    if (Math.abs(diff) > 1e-6) return diff
    const rankDiff = sameTickRank(b.kind) - sameTickRank(a.kind)
    if (rankDiff !== 0) return rankDiff
    return b.orderIndex - a.orderIndex
  })

  return items
}

export function groupPersonalHistoryByDay(
  items: PersonalHistoryTimelineItem[],
  currentGameDay: number,
  t: TranslateFn,
): PersonalHistoryDayChapter[] {
  const chapters: PersonalHistoryDayChapter[] = []
  const byKey = new Map<string, PersonalHistoryDayChapter>()
  const todayFloor = Math.floor(currentGameDay)

  for (const item of items) {
    let key: string
    let label: string

    if (Number.isNaN(item.timestamp) || item.timestamp === 0) {
      key = 'undated'
      label = t('overview.fullActivity.chapterUnknownDate')
    } else if (item.timestamp < 0) {
      key = 'historical'
      label = t('overview.fullActivity.chapterHistorical')
    } else {
      const dayFloor = Math.floor(item.timestamp)
      key = `day-${dayFloor}`
      if (currentGameDay >= 0 && dayFloor === todayFloor) {
        label = t('overview.fullActivity.chapterToday', { day: dayFloor })
      } else {
        label = t('overview.fullActivity.chapterDay', {
          day: dayFloor,
          relative: formatGameDay(dayFloor, currentGameDay),
        })
      }
    }

    let chapter = byKey.get(key)
    if (!chapter) {
      chapter = { key, label, items: [] }
      byKey.set(key, chapter)
      chapters.push(chapter)
    }
    chapter.items.push(item)
  }

  return chapters
}
