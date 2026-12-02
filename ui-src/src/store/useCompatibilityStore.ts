import { create } from 'zustand'
import {
  CompatibilityOverviewData,
  CompatibilityTriState,
  RelationshipStatus,
} from '../types'
import { sendMarasAction } from './uiBridge'

const isGameBuild = typeof window !== 'undefined' && typeof (window as any).marasAction === 'function'

const mockCompatibilityData: CompatibilityOverviewData = {
  autoSettings: {
    autoCustomVoiceGreetings: false,
    autoDialogueExpansionGreetings: true,
  },
  questEvents: [
    {
      ruleKey: 'SeranaDialogAddon.esp|0xB2F967',
      questFormId: '0x05B2F967',
      formKey: '__formData|SeranaDialogAddon.esp|0xB2F967',
      pluginName: 'SeranaDialogAddon.esp',
      sourceFile: 'SeranaSDAMarriageQuest.json',
      comment: 'A New Covenant (SDA Marriage)',
      questName: 'A New Covenant',
      questEditorId: 'SDA_RomanceQuest',
      currentStage: 25,
      isRunning: false,
      isCompleted: true,
      enabled: true,
      triggers: [
        {
          triggerType: 'stage',
          stage: 25,
          stageDone: true,
          commands: [
            {
              commandType: 'promoteToStatus',
              npcSpecifier: '__formData|Dawnguard.esm|0x2b74',
              npcFormId: '0x02002B74',
              npcBaseFormId: '0x02002B6C',
              npcName: 'Serana',
              argument: 'Married',
              isSynced: false,
              isDeceased: false,
              canSyncNow: true,
            },
          ],
        },
      ],
    },
  ],
  npcRules: [
    {
      formId: '0x02002B74',
      baseFormId: '0x02002B6C',
      canonicalFormKey: '__formData|Dawnguard.esm|0x2B6C',
      name: 'Serana',
      originPlugin: 'Dawnguard.esm',
      voiceTypeEditorId: 'DLC1FemaleUniqueSerana',
      voiceTypePlugin: 'Dawnguard.esm',
      isCustomVoice: true,
      hasDialogueExpansion: true,
      dialogueExpansionPlugin: 'SeranaDialogAddon.esp',
      dialogueExpansionLineCount: 148,
      patchSourceFile: 'SeranaCustomMarriageOverride.json',
      hasExternalSpidBaseline: false,
      isRegistered: true,
      playerStatus: RelationshipStatus.Dating,
      ignoreProposalHiddenByMarriage: false,
      flags: {
        ignoreInitialDialogue: { effective: false, baseline: false, source: 'none', userOverride: 'inherit' },
        ignoreProposal: { effective: true, baseline: true, source: 'patch', userOverride: 'inherit' },
        useNpcVoiceInMisc: { effective: true, baseline: true, source: 'auto_custom_voice', userOverride: 'inherit' },
      },
    },
  ],
}

export type CompatibilityFlagName =
  | 'ignoreInitialDialogue'
  | 'ignoreProposal'
  | 'useNpcVoiceInMisc'

interface CompatibilityStoreState {
  data: CompatibilityOverviewData | null
  isLoading: boolean
  setCompatibilityData: (data: CompatibilityOverviewData | null) => void
  fetchCompatibilityData: () => void
  setAutoSetting: (key: 'autoCustomVoiceGreetings' | 'autoDialogueExpansionGreetings', enabled: boolean) => void
  setNpcFlag: (formId: string, flag: CompatibilityFlagName, value: CompatibilityTriState) => void
  resetNpcOverrides: (formId: string) => void
  setQuestRuleEnabled: (ruleKey: string, enabled: boolean) => void
  syncQuestEventNow: (questFormId: string, stage: number) => void
}

export const useCompatibilityStore = create<CompatibilityStoreState>((set, get) => ({
  data: isGameBuild ? null : mockCompatibilityData,
  isLoading: false,

  setCompatibilityData: (data) => set({ data, isLoading: false }),

  fetchCompatibilityData: () => {
    if (typeof window !== 'undefined' && window.marasAction) {
      set({ isLoading: true })
      sendMarasAction('fetchCompatibilityData')
    } else {
      set({ data: get().data ?? mockCompatibilityData, isLoading: false })
    }
  },

  setAutoSetting: (key, enabled) => {
    sendMarasAction('setCompatibilityAutoSetting', { key, enabled })
    const cur = get().data
    if (cur) {
      set({
        data: {
          ...cur,
          autoSettings: { ...cur.autoSettings, [key]: enabled },
        },
      })
    }
  },

  setNpcFlag: (formId, flag, value) => {
    sendMarasAction('setNpcCompatibilityFlag', { formId, flag, value })
    if (!isGameBuild) {
      const cur = get().data
      if (!cur) return
      const updated = cur.npcRules.map((npc) => {
        if (npc.formId !== formId && npc.baseFormId !== formId) return npc
        const prev = npc.flags[flag]
        const effective = value === 'inherit' ? prev.baseline : value === 'on'
        return {
          ...npc,
          flags: {
            ...npc.flags,
            [flag]: {
              ...prev,
              effective,
              userOverride: value,
              source: value === 'inherit' ? (prev.baseline ? 'patch' : 'none') : 'user',
            },
          },
        }
      })
      set({ data: { ...cur, npcRules: updated } })
    }
  },

  resetNpcOverrides: (formId) => {
    sendMarasAction('resetNpcCompatibilityOverrides', { formId })
    if (!isGameBuild) {
      const cur = get().data
      if (!cur) return
      const updated = cur.npcRules.map((npc) => {
        if (npc.formId !== formId && npc.baseFormId !== formId) return npc
        return {
          ...npc,
          flags: {
            ignoreInitialDialogue: {
              ...npc.flags.ignoreInitialDialogue,
              effective: npc.flags.ignoreInitialDialogue.baseline,
              userOverride: 'inherit' as CompatibilityTriState,
            },
            ignoreProposal: {
              ...npc.flags.ignoreProposal,
              effective: npc.ignoreProposalHiddenByMarriage ? false : npc.flags.ignoreProposal.baseline,
              userOverride: 'inherit' as CompatibilityTriState,
            },
            useNpcVoiceInMisc: {
              ...npc.flags.useNpcVoiceInMisc,
              effective: npc.flags.useNpcVoiceInMisc.baseline,
              userOverride: 'inherit' as CompatibilityTriState,
            },
          },
        }
      })
      set({ data: { ...cur, npcRules: updated } })
    }
  },

  setQuestRuleEnabled: (ruleKey, enabled) => {
    sendMarasAction('setQuestEventEnabled', { ruleKey, enabled })
    const cur = get().data
    if (cur) {
      set({
        data: {
          ...cur,
          questEvents: cur.questEvents.map((q) => (q.ruleKey === ruleKey ? { ...q, enabled } : q)),
        },
      })
    }
  },

  syncQuestEventNow: (questFormId, stage) => {
    sendMarasAction('syncQuestEventNow', { questFormId, stage })
    if (!isGameBuild) {
      const cur = get().data
      if (!cur) return
      set({
        data: {
          ...cur,
          questEvents: cur.questEvents.map((q) =>
            q.questFormId === questFormId
              ? {
                  ...q,
                  triggers: q.triggers.map((tr) =>
                    tr.stage === stage
                      ? {
                          ...tr,
                          commands: tr.commands.map((c) => ({ ...c, isSynced: true, canSyncNow: false })),
                        }
                      : tr,
                  ),
                }
              : q,
          ),
        },
      })
    }
  },
}))
