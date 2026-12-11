import {
  AffairStatus,
  CheatingRecord,
  ChildRecord,
  NPCProfile,
  RelationshipPair,
  RelationshipStatus,
  WorldChronicleEventPayload,
} from '../../types'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { areSameFormId } from '../../utils/statusAvailability'
import { isActorChild } from '../../utils/childUtils'
import { formatGameDay } from '../../utils/dateUtils'
import { getStatusLabel } from '../shared/StatusBadge'

export type ChronicleCategory = 'union' | 'romance' | 'family' | 'affair' | 'ended' | 'loss'
export type ChronicleEventKind =
  | 'status'
  | 'birth'
  | 'adoption'
  | 'expecting'
  | 'training'
  | 'affair'
  | 'custody'
  | 'move'
  | 'open_rel'
  | 'death'
  | 'pregnancy_lost'
  | 'growth'
  | 'graduation'

export interface ChronicleActorRef {
  id?: string
  name: string
}

export interface ChronicleEvent {
  id: string
  kind: ChronicleEventKind
  category: ChronicleCategory
  timestamp: number
  orderIndex: number
  seqId?: number
  involvesPlayer: boolean
  templateKey: string
  actorTokens: Record<string, ChronicleActorRef>
  textTokens?: Record<string, string>
  searchText: string
  code?: string
  isSecret?: boolean
  status?: RelationshipStatus
  fromStatus?: RelationshipStatus
  affairIsSecret?: boolean
  affairStatus?: AffairStatus
}

export interface ChronicleDayChapter {
  key: string
  label: string
  events: ChronicleEvent[]
}

type TranslateFn = (key: string, vars?: Record<string, string | number | boolean | undefined | null>) => string

export function isValidFormId(id?: string): id is string {
  return Boolean(id && id !== '00000000' && id !== '00700000')
}

export function resolveActorRef(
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

function collectUniqueParents(
  candidates: Array<{ id?: string; name?: string }>,
  npcProfiles: Map<string, NPCProfile>,
  t: TranslateFn,
): ChronicleActorRef[] {
  const out: ChronicleActorRef[] = []
  for (const item of candidates) {
    const ref = resolveActorRef(item.id, item.name, npcProfiles, t)
    if (!ref) continue
    const duplicate = out.some(
      (existing) =>
        (existing.id && ref.id && areSameFormId(existing.id, ref.id)) ||
        (!existing.id && !ref.id && existing.name === ref.name),
    )
    if (!duplicate) out.push(ref)
    if (out.length >= 2) break
  }
  return out
}

function classifyStatus(status: RelationshipStatus): ChronicleCategory {
  if (status === RelationshipStatus.Married || status === RelationshipStatus.Engaged) {
    return 'union'
  }
  if (status === RelationshipStatus.Dating || status === RelationshipStatus.Lover) {
    return 'romance'
  }
  return 'ended'
}

export function buildChronicleEvents(params: {
  relationships: RelationshipPair[]
  children: Map<string, ChildRecord>
  cheatingRecords: CheatingRecord[]
  chronicleHistory?: WorldChronicleEventPayload[]
  npcProfiles: Map<string, NPCProfile>
  t: TranslateFn
}): ChronicleEvent[] {
  const { relationships, children, cheatingRecords, chronicleHistory, npcProfiles, t } = params
  const events: ChronicleEvent[] = []
  let seq = 0

  // 1. Relationship status transitions
  relationships.forEach((rel, pairIdx) => {
    const isPlayerPair =
      areSameFormId(rel.actorA, PLAYER_FORM_ID) || areSameFormId(rel.actorB, PLAYER_FORM_ID)

    rel.statusHistory.forEach((h, histIdx) => {
      if (
        h.toStatus === RelationshipStatus.Candidate ||
        h.toStatus === RelationshipStatus.Unknown
      ) {
        return
      }

      const refA = resolveActorRef(rel.actorA, undefined, npcProfiles, t)!
      const refB = resolveActorRef(rel.actorB, undefined, npcProfiles, t)!
      const initId = isValidFormId(h.initiatorFormId) ? h.initiatorFormId : undefined
      const initiatorIsA = Boolean(initId && areSameFormId(initId, rel.actorA))
      const initiatorIsB = Boolean(initId && areSameFormId(initId, rel.actorB))
      const hasInitiator = initiatorIsA || initiatorIsB
      const initiatorRef = initiatorIsA ? refA : refB
      const otherRef = initiatorIsA ? refB : refA

      let templateKey = 'overview.fullActivity.entryStatusGeneric'
      let actorTokens: Record<string, ChronicleActorRef> = { actorA: refA, actorB: refB }
      let textTokens: Record<string, string> | undefined

      switch (h.toStatus) {
        case RelationshipStatus.Married:
          templateKey = 'overview.fullActivity.entryMarried'
          break
        case RelationshipStatus.Engaged:
          if (hasInitiator) {
            templateKey = 'overview.fullActivity.entryEngagedInitiator'
            actorTokens = { initiator: initiatorRef, other: otherRef }
          } else {
            templateKey = 'overview.fullActivity.entryEngaged'
          }
          break
        case RelationshipStatus.Dating:
          if (hasInitiator) {
            templateKey = 'overview.fullActivity.entryDatingInitiator'
            actorTokens = { initiator: initiatorRef, other: otherRef }
          } else {
            templateKey = 'overview.fullActivity.entryDating'
          }
          break
        case RelationshipStatus.Lover:
          templateKey = 'overview.fullActivity.entryLover'
          break
        case RelationshipStatus.Divorced:
          if (hasInitiator) {
            templateKey = 'overview.fullActivity.entryDivorcedInitiator'
            actorTokens = { initiator: initiatorRef, other: otherRef }
          } else {
            templateKey = 'overview.fullActivity.entryDivorced'
          }
          break
        case RelationshipStatus.Jilted:
          if (hasInitiator) {
            templateKey = 'overview.fullActivity.entryJiltedInitiator'
            actorTokens = { initiator: initiatorRef, other: otherRef }
          } else {
            templateKey = 'overview.fullActivity.entryJilted'
          }
          break
        case RelationshipStatus.ExDating:
          if (hasInitiator) {
            templateKey = 'overview.fullActivity.entryExDatingInitiator'
            actorTokens = { initiator: initiatorRef, other: otherRef }
          } else {
            templateKey = 'overview.fullActivity.entryExDating'
          }
          break
        case RelationshipStatus.ExLover:
          if (hasInitiator) {
            templateKey = 'overview.fullActivity.entryExLoverInitiator'
            actorTokens = { initiator: initiatorRef, other: otherRef }
          } else {
            templateKey = 'overview.fullActivity.entryExLover'
          }
          break
        default:
          textTokens = { status: getStatusLabel(h.toStatus) }
          break
      }

      const statusName = getStatusLabel(h.toStatus)
      events.push({
        id: `rel-${pairIdx}-${histIdx}-${h.timestamp}`,
        kind: 'status',
        category: classifyStatus(h.toStatus),
        timestamp: h.timestamp,
        orderIndex: seq++,
        involvesPlayer: isPlayerPair,
        templateKey,
        actorTokens,
        textTokens,
        searchText: `${refA.name} ${refB.name} ${statusName}`.toLowerCase(),
        status: h.toStatus,
        fromStatus: h.fromStatus,
      })
    })
  })

  // 2. Family milestones (masked children store: births, adoptions, pregnancies, academy training)
  Array.from(children.values()).forEach((c) => {
    const npc = npcProfiles.get(c.childId)
    const childRef = resolveActorRef(c.childId, c.name, npcProfiles, t)
    if (!childRef) return

    const involvesPlayer = isActorChild(c, PLAYER_FORM_ID)
    const stage = c.stage || npc?.stage || 'child'

    const guardianParents = collectUniqueParents(
      [
        { id: c.guardianAId, name: c.guardianAName },
        { id: c.guardianBId, name: c.guardianBName },
      ],
      npcProfiles,
      t,
    )
    const bioParents = collectUniqueParents(
      [
        { id: c.bioMotherId, name: c.bioMotherName },
        { id: c.bioFatherId, name: c.bioFatherName },
      ],
      npcProfiles,
      t,
    )

    if (stage === 'unborn') {
      const ts = c.conceptionTimestamp && c.conceptionTimestamp > 0 ? c.conceptionTimestamp : c.timestamp
      if (ts != null && ts !== 0) {
        const parents = bioParents.length > 0 ? bioParents : guardianParents
        if (parents.length >= 2) {
          events.push({
            id: `child-exp-${c.childId}`,
            kind: 'expecting',
            category: 'family',
            timestamp: ts,
            orderIndex: seq++,
            involvesPlayer,
            templateKey: 'overview.fullActivity.entryChildExpectingPair',
            actorTokens: { parentA: parents[0], parentB: parents[1] },
            searchText: `${childRef.name} ${parents[0].name} ${parents[1].name} ${t('overview.fullActivity.badgeExpecting')}`.toLowerCase(),
          })
        } else if (parents.length === 1) {
          events.push({
            id: `child-exp-${c.childId}`,
            kind: 'expecting',
            category: 'family',
            timestamp: ts,
            orderIndex: seq++,
            involvesPlayer,
            templateKey: 'overview.fullActivity.entryChildExpectingSingle',
            actorTokens: { parent: parents[0] },
            searchText: `${childRef.name} ${parents[0].name} ${t('overview.fullActivity.badgeExpecting')}`.toLowerCase(),
          })
        }
      }
    } else {
      const isAdopted = Boolean(c.isAdopted)
      const primaryTs =
        c.birthTimestamp != null && c.birthTimestamp > 0 ? c.birthTimestamp : c.timestamp
      if (primaryTs != null && primaryTs !== 0) {
        const parents = isAdopted
          ? guardianParents.length > 0
            ? guardianParents
            : bioParents
          : bioParents.length > 0
            ? bioParents
            : guardianParents

        let templateKey: string
        let actorTokens: Record<string, ChronicleActorRef>
        if (parents.length >= 2) {
          templateKey = isAdopted
            ? 'overview.fullActivity.entryChildAdoptedPair'
            : 'overview.fullActivity.entryChildBornPair'
          actorTokens = { child: childRef, parentA: parents[0], parentB: parents[1] }
        } else if (parents.length === 1) {
          templateKey = isAdopted
            ? 'overview.fullActivity.entryChildAdoptedSingle'
            : 'overview.fullActivity.entryChildBornSingle'
          actorTokens = { child: childRef, parent: parents[0] }
        } else {
          templateKey = isAdopted
            ? 'overview.fullActivity.entryChildAdopted'
            : 'overview.fullActivity.entryChildBorn'
          actorTokens = { child: childRef }
        }

        const parentSearch = parents.map((p) => p.name).join(' ')
        const badgeWord = isAdopted
          ? t('overview.fullActivity.badgeAdoption')
          : t('overview.fullActivity.badgeBirth')
        events.push({
          id: `child-join-${c.childId}`,
          kind: isAdopted ? 'adoption' : 'birth',
          category: 'family',
          timestamp: primaryTs,
          orderIndex: seq++,
          involvesPlayer,
          templateKey,
          actorTokens,
          searchText: `${childRef.name} ${parentSearch} ${badgeWord}`.toLowerCase(),
        })
      }

      const trainDay = c.trainingStartGameDay ?? npc?.trainingStartGameDay
      if (trainDay != null && trainDay > 0) {
        const location =
          c.trainingLocation || npc?.trainingLocation || t('household.children.defaultAcademy')
        const className = c.trainingClassName || npc?.trainingClassName
        events.push({
          id: `child-train-${c.childId}`,
          kind: 'training',
          category: 'family',
          timestamp: trainDay,
          orderIndex: seq++,
          involvesPlayer,
          templateKey: className
            ? 'overview.fullActivity.entryChildTrainingClass'
            : 'overview.fullActivity.entryChildTraining',
          actorTokens: { child: childRef },
          textTokens: className ? { className, location } : { location },
          searchText: `${childRef.name} ${location} ${className || ''} ${t('overview.fullActivity.badgeTraining')}`.toLowerCase(),
        })
      }
    }
  })

  // 3. Affair / cheating records (already Intrigue-Mode masked by useMarasStore)
  cheatingRecords.forEach((rec, idx) => {
    const cheater = resolveActorRef(rec.cheaterId, undefined, npcProfiles, t)
    const partner = resolveActorRef(rec.affairPartnerId, undefined, npcProfiles, t)
    const victim = resolveActorRef(rec.victimId, undefined, npcProfiles, t)
    if (!cheater || !partner) return

    const involvesPlayer =
      areSameFormId(rec.cheaterId, PLAYER_FORM_ID) ||
      areSameFormId(rec.affairPartnerId, PLAYER_FORM_ID) ||
      (isValidFormId(rec.victimId) && areSameFormId(rec.victimId, PLAYER_FORM_ID))

    let templateKey = 'overview.fullActivity.entryAffairPublic'
    let actorTokens: Record<string, ChronicleActorRef> = victim
      ? { cheater, partner, victim }
      : { cheater, partner }

    if (rec.affairStatus === AffairStatus.Allowed) {
      templateKey = 'overview.fullActivity.entryAffairAllowed'
      actorTokens = { cheater, partner }
    } else if (rec.affairStatus === AffairStatus.EndedConfronted && victim) {
      templateKey = 'overview.fullActivity.entryAffairConfronted'
      actorTokens = { victim, cheater, partner }
    } else if (
      rec.affairStatus === AffairStatus.EndedBreakup ||
      rec.affairStatus === AffairStatus.EndedVictimSplit
    ) {
      templateKey = 'overview.fullActivity.entryAffairEnded'
      actorTokens = { cheater, partner }
    } else if (rec.isSecret && victim) {
      templateKey = 'overview.fullActivity.entryAffairOngoing'
      actorTokens = { cheater, partner, victim }
    } else if (!victim) {
      templateKey = 'overview.fullActivity.entryAffairEnded'
      actorTokens = { cheater, partner }
    }

    events.push({
      id: `affair-${idx}-${rec.cheaterId}-${rec.affairPartnerId}-${rec.lastTimestamp}`,
      kind: 'affair',
      category: 'affair',
      timestamp: rec.lastTimestamp ?? 0,
      orderIndex: seq++,
      involvesPlayer,
      templateKey,
      actorTokens,
      searchText: `${cheater.name} ${partner.name} ${victim?.name || ''} ${t('overview.fullActivity.badgeAffair')}`.toLowerCase(),
      affairIsSecret: Boolean(rec.isSecret),
      affairStatus: rec.affairStatus,
    })
  })

  // 4. World-level major life & family history events (projected & deduplicated by C++ PerspectiveView)
  if (chronicleHistory && chronicleHistory.length > 0) {
    chronicleHistory.forEach((item) => {
      const code = (item.code || '').toLowerCase()
      const ts = item.gameDay ?? 0
      const subjectRef = resolveActorRef(item.subjectId, item.subjectName, npcProfiles, t)
      const relatedRef = resolveActorRef(
        item.relatedActorId,
        item.relatedActorName || item.text || undefined,
        npcProfiles,
        t,
      )

      let kind: ChronicleEventKind | null = null
      let category: ChronicleCategory = 'family'
      let templateKey = ''
      let actorTokens: Record<string, ChronicleActorRef> = {}
      let textTokens: Record<string, string> | undefined
      let searchExtra = ''

      switch (code) {
        case 'custody_transferred': {
          if (!subjectRef) return
          kind = 'custody'
          category = 'family'
          actorTokens = { child: subjectRef }
          if (item.text) {
            templateKey = 'overview.fullActivity.entryCustodyTransferred'
            textTokens = { guardians: item.text }
          } else {
            templateKey = 'overview.fullActivity.entryCustodyChanged'
          }
          searchExtra = `${item.text || ''} ${t('overview.fullActivity.badgeCustody')}`
          break
        }
        case 'child_orphaned': {
          if (!subjectRef) return
          kind = 'custody'
          category = 'family'
          templateKey = 'overview.fullActivity.entryChildOrphaned'
          actorTokens = { child: subjectRef }
          searchExtra = t('overview.fullActivity.badgeCustody')
          break
        }
        case 'moved_home':
        case 'child_moved_home': {
          if (!subjectRef) return
          const home = item.text || t('npcDetail.history.familyHomeFallback')
          kind = 'move'
          category = 'family'
          templateKey = 'overview.fullActivity.entryMovedHome'
          actorTokens = { actor: subjectRef }
          textTokens = { home }
          searchExtra = `${home} ${t('overview.fullActivity.badgeMovedHome')}`
          break
        }
        case 'relationship_opened':
        case 'relationship_closed':
        case 'open_rel_opened':
        case 'open_rel_closed': {
          if (!subjectRef || !relatedRef) return
          const isOpened = code === 'relationship_opened' || code === 'open_rel_opened'
          kind = 'open_rel'
          category = 'romance'
          templateKey = isOpened
            ? 'overview.fullActivity.entryOpenRelOpened'
            : 'overview.fullActivity.entryOpenRelClosed'
          actorTokens = { actorA: subjectRef, actorB: relatedRef }
          searchExtra = isOpened
            ? t('overview.fullActivity.badgeOpenRelOpened')
            : t('overview.fullActivity.badgeOpenRelClosed')
          break
        }
        case 'widowed':
        case 'partner_deceased': {
          if (!subjectRef || !relatedRef) return
          kind = 'death'
          category = 'loss'
          templateKey =
            code === 'widowed'
              ? 'overview.fullActivity.entryWidowed'
              : 'overview.fullActivity.entryPartnerDeceased'
          actorTokens = { actor: subjectRef, deceased: relatedRef }
          searchExtra =
            code === 'widowed'
              ? t('overview.fullActivity.badgeWidowed')
              : t('overview.fullActivity.badgeDeceased')
          break
        }
        case 'child_deceased': {
          const childRef =
            subjectRef || (item.text ? { name: item.text } : null)
          if (!childRef) return
          kind = 'death'
          category = 'loss'
          templateKey = 'overview.fullActivity.entryChildDeceased'
          actorTokens = { child: childRef }
          searchExtra = t('overview.fullActivity.badgeDeceased')
          break
        }
        case 'parent_deceased': {
          const deceasedRef =
            subjectRef || (item.text ? { name: item.text } : null)
          if (!deceasedRef) return
          kind = 'death'
          category = 'loss'
          templateKey = 'overview.fullActivity.entryParentDeceased'
          actorTokens = { deceased: deceasedRef }
          searchExtra = t('overview.fullActivity.badgeDeceased')
          break
        }
        case 'pregnancy_lost': {
          if (!subjectRef) return
          kind = 'pregnancy_lost'
          category = 'loss'
          if (relatedRef && item.relatedActorId) {
            templateKey = 'overview.fullActivity.entryPregnancyLostPair'
            actorTokens = { mother: subjectRef, partner: relatedRef }
          } else {
            templateKey = 'overview.fullActivity.entryPregnancyLostSingle'
            actorTokens = { mother: subjectRef }
          }
          searchExtra = t('overview.fullActivity.badgePregnancyLost')
          break
        }
        case 'grew_child': {
          if (!subjectRef) return
          kind = 'growth'
          category = 'family'
          templateKey = 'overview.fullActivity.entryChildGrewUp'
          actorTokens = { child: subjectRef }
          searchExtra = t('overview.fullActivity.badgeChildGrew')
          break
        }
        case 'became_adult': {
          if (!subjectRef) return
          const location = item.text || t('household.children.defaultAcademy')
          const className = item.secondaryText || ''
          kind = 'graduation'
          category = 'family'
          actorTokens = { child: subjectRef }
          if (className) {
            templateKey = 'overview.fullActivity.entryChildGraduatedClass'
            textTokens = { location, className }
          } else {
            templateKey = 'overview.fullActivity.entryChildGraduated'
            textTokens = { location }
          }
          searchExtra = `${location} ${className} ${t('overview.fullActivity.badgeGraduated')}`
          break
        }
        default:
          return
      }

      const actorSearch = Object.values(actorTokens)
        .map((r) => r.name)
        .join(' ')
      const normalizedCode =
        code === 'open_rel_opened'
          ? 'relationship_opened'
          : code === 'open_rel_closed'
            ? 'relationship_closed'
            : code
      events.push({
        id: `hist-${item.seqId}-${normalizedCode}-${item.subjectId || 'x'}`,
        kind,
        category,
        timestamp: ts,
        orderIndex: seq++,
        seqId: item.seqId,
        involvesPlayer: Boolean(item.involvesPlayer),
        templateKey,
        actorTokens,
        textTokens,
        searchText: `${actorSearch} ${searchExtra}`.toLowerCase(),
        code: normalizedCode,
        isSecret: Boolean(item.isSecret),
      })
    })
  }

  // Sort newest first; undated (0) at bottom before historical (-1).
  // Same-tick tie-breaker orders causal consequences (custody/moves) above their trigger (marriage/divorce/death).
  const causalRank = (ev: ChronicleEvent) => {
    if (ev.kind === 'custody' || ev.kind === 'move') return 2
    if (ev.kind === 'status' || ev.kind === 'death') return 1
    return 1
  }

  events.sort((a, b) => {
    const diff = chronicleSortRank(b.timestamp) - chronicleSortRank(a.timestamp)
    if (Math.abs(diff) > 0.0001) return diff
    const cDiff = causalRank(b) - causalRank(a)
    if (cDiff !== 0) return cDiff
    if (a.seqId !== undefined && b.seqId !== undefined && a.seqId !== b.seqId) {
      return b.seqId - a.seqId
    }
    return b.orderIndex - a.orderIndex
  })

  return events
}

export function chronicleSortRank(ts: number): number {
  if (Number.isNaN(ts)) return -2000000
  if (ts < 0) return -1000000 + ts
  return ts
}

export function groupItemsByGameDay<T>(
  items: T[],
  getTimestamp: (item: T) => number,
  currentGameDay: number,
  t: TranslateFn,
): Array<{ key: string; label: string; items: T[] }> {
  const chapters: Array<{ key: string; label: string; items: T[] }> = []
  const byKey = new Map<string, { key: string; label: string; items: T[] }>()
  const todayFloor = Math.floor(currentGameDay)

  for (const item of items) {
    const ts = getTimestamp(item)
    let key: string
    let label: string

    if (Number.isNaN(ts) || ts === 0) {
      key = 'undated'
      label = t('overview.fullActivity.chapterUnknownDate')
    } else if (ts < 0) {
      key = 'historical'
      label = t('overview.fullActivity.chapterHistorical')
    } else {
      const dayFloor = Math.floor(ts)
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

export function groupChronicleByDay(
  events: ChronicleEvent[],
  currentGameDay: number,
  t: TranslateFn,
): ChronicleDayChapter[] {
  return groupItemsByGameDay(events, (ev) => ev.timestamp, currentGameDay, t).map((ch) => ({
    key: ch.key,
    label: ch.label,
    events: ch.items,
  }))
}
