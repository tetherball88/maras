import { create } from 'zustand'
import { NpcHistoryPayload, PersonalHistoryEntryPayload, SkyrimNetMemoryItem } from '../types'
import { sendMarasAction } from './uiBridge'

const isGameBuild = typeof window !== 'undefined' && typeof (window as any).marasAction === 'function'

function normalizeId(formId: string): string {
  return formId.replace(/^0x/i, '').toUpperCase().padStart(8, '0')
}

function buildMockHistory(formId: string, includeSkyrimNet: boolean): NpcHistoryPayload {
  const norm = normalizeId(formId)
  const mockEntries: PersonalHistoryEntryPayload[] = [
    {
      seqId: 101,
      kind: 'affection',
      gameDay: 41.2,
      code: 'gift',
      delta: 3.5,
      resultingScore: -1,
      text: '',
      secondaryText: '',
    },
    {
      seqId: 102,
      kind: 'intimate_scene',
      gameDay: 41.4,
      code: 'ostim',
      delta: 0,
      resultingScore: -1,
      text: 'Breezehome',
      secondaryText: '',
      relatedActorId: '00000014',
      relatedActorName: 'Dragonborn',
    },
    {
      seqId: 103,
      kind: 'affection',
      gameDay: 41.4,
      code: 'intimacy',
      delta: 4.5,
      resultingScore: -1,
      text: '',
      secondaryText: '',
    },
    {
      seqId: 104,
      kind: 'child_milestone',
      gameDay: 40.5,
      code: 'sent_to_training',
      delta: 0,
      resultingScore: -1,
      text: 'College of Winterhold',
      secondaryText: 'Battle Mage',
      relatedActorId: '03003F5E',
      relatedActorName: 'Lucia',
    },
    {
      seqId: 105,
      kind: 'affection',
      gameDay: 40.5,
      code: 'child_milestone',
      delta: 4,
      resultingScore: 86,
      text: '',
      secondaryText: '',
    },
    {
      seqId: 106,
      kind: 'maras_memory',
      gameDay: 39.8,
      code: 'RELATIONSHIP',
      delta: 0,
      resultingScore: -1,
      text: 'We spent a warm evening together by the hearth in Whiterun talking about our family and Lucia heading off to study.',
      secondaryText: 'affectionate|Breezehome',
      relatedActorId: '00000014',
      relatedActorName: 'Dragonborn',
    },
    {
      seqId: 107,
      kind: 'affection',
      gameDay: 38.0,
      code: 'loneliness',
      delta: -1.5,
      resultingScore: -1,
      text: '',
      secondaryText: '',
    },
  ]

  const mockSkyrimNet: SkyrimNetMemoryItem[] = includeSkyrimNet
    ? [
        {
          id: 502,
          content: 'Shared a quiet meal after returning from Bleak Falls Barrow and joked about carrying burdens.',
          type: 'EPISODIC',
          emotion: 'warm',
          location: 'Breezehome',
          importance: 0.72,
          gameDay: 41.3,
          timestamp: 'Day 41',
        },
        {
          id: 489,
          content: 'Spoke with Belethor at the Whiterun market about supplies for the household.',
          type: 'EPISODIC',
          emotion: 'neutral',
          location: 'Whiterun',
          importance: 0.45,
          gameDay: 39.4,
          timestamp: 'Day 39',
        },
      ]
    : []

  return {
    formId: norm,
    entries: mockEntries,
    todayDailyAffection: { gift: 3.5, intimacy: 4.5 },
    skyrimNetAvailable: true,
    skyrimNetMemoriesLoaded: includeSkyrimNet,
    skyrimNetMemories: mockSkyrimNet,
  }
}

interface NpcHistoryStoreState {
  byFormId: Record<string, NpcHistoryPayload>
  loadingFormId: string | null
  loadingSkyrimNetFormId: string | null
  setHistoryPayload: (payload: NpcHistoryPayload) => void
  fetchNpcHistory: (formId: string, includeSkyrimNetMemories?: boolean) => void
  clearAllHistory: () => void
}

export const useNpcHistoryStore = create<NpcHistoryStoreState>((set) => ({
  byFormId: {},
  loadingFormId: null,
  loadingSkyrimNetFormId: null,

  setHistoryPayload: (payload) => {
    if (!payload || !payload.formId) return
    const key = normalizeId(payload.formId)
    set((state) => ({
      byFormId: {
        ...state.byFormId,
        [key]: {
          ...payload,
          formId: key,
          entries: Array.isArray(payload.entries) ? payload.entries : [],
          todayDailyAffection:
            payload.todayDailyAffection && typeof payload.todayDailyAffection === 'object'
              ? payload.todayDailyAffection
              : {},
          skyrimNetMemories: Array.isArray(payload.skyrimNetMemories)
            ? payload.skyrimNetMemories
            : [],
        },
      },
      loadingFormId: state.loadingFormId === key ? null : state.loadingFormId,
      loadingSkyrimNetFormId:
        state.loadingSkyrimNetFormId === key ? null : state.loadingSkyrimNetFormId,
    }))
  },

  fetchNpcHistory: (formId, includeSkyrimNetMemories = false) => {
    const key = normalizeId(formId)
    if (isGameBuild) {
      set({
        loadingFormId: key,
        loadingSkyrimNetFormId: includeSkyrimNetMemories ? key : null,
      })
      sendMarasAction('fetchNPCHistory', {
        formId: key,
        includeSkyrimNetMemories,
      })
    } else {
      const mock = buildMockHistory(key, includeSkyrimNetMemories)
      set((state) => ({
        byFormId: { ...state.byFormId, [key]: mock },
        loadingFormId: null,
        loadingSkyrimNetFormId: null,
      }))
    }
  },

  clearAllHistory: () =>
    set({
      byFormId: {},
      loadingFormId: null,
      loadingSkyrimNetFormId: null,
    }),
}))
