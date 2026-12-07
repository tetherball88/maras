import React, { useEffect, useMemo, useRef, useState, useCallback } from 'react'
import { useTranslation } from '../../i18n'
import { useCompatibilityStore, CompatibilityFlagName } from '../../store/useCompatibilityStore'
import { useMarasStore } from '../../store/useMarasStore'
import {
  CompatibilityFlagSource,
  CompatibilityTriState,
  NpcCompatibilityRuleItem,
  ResolvedCompatibilityFlag,
} from '../../types'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { areSameFormId } from '../../utils/statusAvailability'
import { SettingsSectionCard, SearchableSettingBlock } from './SettingsSectionCard'
import { matchesSettingsTokens, useSettingsSearch } from './SettingsSearchContext'
import { SettingRow } from './SettingRow'
import { ToggleSwitch } from '../shared/ToggleSwitch'
import { Badge } from '../ui/badge'
import { Button } from '../ui/button'
import { Input } from '../ui/input'
import {
  Puzzle,
  Sparkles,
  ScrollText,
  UserCog,
  Search,
  RotateCcw,
  RefreshCw,
  CheckCircle2,
  Clock,
  Plus,
  ExternalLink,
} from 'lucide-react'

type NpcFilterTab = 'all' | 'overrides' | 'expansions' | 'customVoice'

function nextTriState(flag: ResolvedCompatibilityFlag, desired: boolean): CompatibilityTriState {
  if (desired === flag.baseline) return 'inherit'
  return desired ? 'on' : 'off'
}

function sourceBadgeMeta(
  source: CompatibilityFlagSource,
  t: (key: string, params?: Record<string, any>, fallback?: string) => string,
): { label: string; variant: 'default' | 'secondary' | 'success' | 'warning' } | null {
  switch (source) {
    case 'user':
      return { label: t('settings.compatibility.sourceUser'), variant: 'default' }
    case 'patch':
      return { label: t('settings.compatibility.sourcePatch'), variant: 'success' }
    case 'spid':
      return { label: t('settings.compatibility.sourceSpid'), variant: 'warning' }
    case 'auto_dialogue_expansion':
      return { label: t('settings.compatibility.sourceAutoExpansion'), variant: 'secondary' }
    case 'auto_custom_voice':
      return { label: t('settings.compatibility.sourceAutoCustomVoice'), variant: 'secondary' }
    default:
      return null
  }
}

const NpcRuleRow: React.FC<{
  npc: NpcCompatibilityRuleItem
  onToggleFlag: (formId: string, flag: CompatibilityFlagName, value: CompatibilityTriState) => void
  onReset: (formId: string) => void
  onOpenDetail: (formId: string) => void
}> = React.memo(({ npc, onToggleFlag, onReset, onOpenDetail }) => {
  const { t } = useTranslation()
  const hasUserOverride =
    npc.flags.ignoreInitialDialogue.userOverride !== 'inherit' ||
    npc.flags.ignoreProposal.userOverride !== 'inherit' ||
    npc.flags.useNpcVoiceInMisc.userOverride !== 'inherit'

  const voiceBadge = sourceBadgeMeta(npc.flags.useNpcVoiceInMisc.source, t)
  const proposalBadge = sourceBadgeMeta(npc.flags.ignoreProposal.source, t)
  const initBadge = sourceBadgeMeta(npc.flags.ignoreInitialDialogue.source, t)

  return (
    <div className="p-[0.625rem] rounded-md bg-panel-inset border border-border-subtle space-y-[0.5rem]">
      <div className="flex flex-wrap items-center justify-between gap-[0.5rem]">
        <div className="min-w-0 flex items-center flex-wrap gap-[0.375rem]">
          {npc.isRegistered ? (
            <button
              type="button"
              onClick={() => onOpenDetail(npc.formId)}
              className="text-xs font-semibold text-accent-bright hover:underline inline-flex items-center gap-[0.25rem] cursor-pointer"
            >
              <span>{npc.name}</span>
              <ExternalLink className="w-[0.75em] h-[0.75em]" />
            </button>
          ) : (
            <span className="text-xs font-semibold text-foreground-primary">{npc.name}</span>
          )}
          {npc.originPlugin && (
            <Badge variant="secondary" className="text-[0.6875rem] px-[0.45rem] py-0">
              {npc.originPlugin}
            </Badge>
          )}
          {npc.hasDialogueExpansion && (
            <Badge variant="default" className="text-[0.6875rem] px-[0.45rem] py-0">
              {t('settings.compatibility.expansionBadge', {
                plugin: npc.dialogueExpansionPlugin,
                count: npc.dialogueExpansionLineCount,
              })}
            </Badge>
          )}
          {npc.isCustomVoice && npc.voiceTypeEditorId && (
            <Badge variant="outline" className="text-[0.6875rem] px-[0.45rem] py-0 font-mono">
              {npc.voiceTypeEditorId}
            </Badge>
          )}
          {npc.patchSourceFile && (
            <Badge variant="success" className="text-[0.6875rem] px-[0.45rem] py-0">
              {npc.patchSourceFile}
            </Badge>
          )}
        </div>

        {hasUserOverride && (
          <Button
            variant="ghost"
            size="sm"
            onClick={() => onReset(npc.formId)}
            className="h-[1.625rem] px-[0.5rem] text-[0.6875rem] text-foreground-muted hover:text-foreground-primary"
          >
            <RotateCcw className="w-[0.875em] h-[0.875em] mr-[0.25rem]" />
            {t('settings.compatibility.resetBtn')}
          </Button>
        )}
      </div>

      <div className="cq-grid-3 pt-[0.25rem] border-t border-border-divider">
        {/* Ignore Initial Dialogue */}
        <div className="flex items-center justify-between gap-[0.375rem] px-[0.5rem] py-[0.375rem] rounded bg-panel border border-border-subtle">
          <div className="min-w-0">
            <div className="text-[0.6875rem] font-medium text-foreground-primary truncate">
              {t('settings.compatibility.flagIgnoreInitialShort')}
            </div>
            {initBadge && (
              <span className="text-[0.625rem] text-foreground-muted">{initBadge.label}</span>
            )}
          </div>
          <ToggleSwitch
            checked={npc.flags.ignoreInitialDialogue.effective}
            onChange={(val) =>
              onToggleFlag(npc.formId, 'ignoreInitialDialogue', nextTriState(npc.flags.ignoreInitialDialogue, val))
            }
          />
        </div>

        {/* Ignore MARAS Engagement / Marriage (hidden once married/engaged/divorced/jilted with player) */}
        {!npc.ignoreProposalHiddenByMarriage && (
          <div className="flex items-center justify-between gap-[0.375rem] px-[0.5rem] py-[0.375rem] rounded bg-panel border border-border-subtle">
            <div className="min-w-0">
              <div className="text-[0.6875rem] font-medium text-foreground-primary truncate">
                {t('settings.compatibility.flagIgnoreProposalShort')}
              </div>
              {proposalBadge && (
                <span className="text-[0.625rem] text-foreground-muted">{proposalBadge.label}</span>
              )}
            </div>
            <ToggleSwitch
              checked={npc.flags.ignoreProposal.effective}
              onChange={(val) =>
                onToggleFlag(npc.formId, 'ignoreProposal', nextTriState(npc.flags.ignoreProposal, val))
              }
            />
          </div>
        )}

        {/* Use Custom Greetings / Goodbyes */}
        <div className="flex items-center justify-between gap-[0.375rem] px-[0.5rem] py-[0.375rem] rounded bg-panel border border-border-subtle">
          <div className="min-w-0">
            <div className="text-[0.6875rem] font-medium text-foreground-primary truncate">
              {t('settings.compatibility.flagUseCustomVoiceShort')}
            </div>
            {voiceBadge && (
              <span className="text-[0.625rem] text-foreground-muted">{voiceBadge.label}</span>
            )}
          </div>
          <ToggleSwitch
            checked={npc.flags.useNpcVoiceInMisc.effective}
            onChange={(val) =>
              onToggleFlag(npc.formId, 'useNpcVoiceInMisc', nextTriState(npc.flags.useNpcVoiceInMisc, val))
            }
          />
        </div>
      </div>
    </div>
  )
})
NpcRuleRow.displayName = 'NpcRuleRow'

export const CompatibilitySettings: React.FC = () => {
  const { t } = useTranslation()
  const data = useCompatibilityStore((s) => s.data)
  const isLoading = useCompatibilityStore((s) => s.isLoading)
  const fetchCompatibilityData = useCompatibilityStore((s) => s.fetchCompatibilityData)
  const setAutoSetting = useCompatibilityStore((s) => s.setAutoSetting)
  const setNpcFlag = useCompatibilityStore((s) => s.setNpcFlag)
  const resetNpcOverrides = useCompatibilityStore((s) => s.resetNpcOverrides)
  const setQuestRuleEnabled = useCompatibilityStore((s) => s.setQuestRuleEnabled)
  const syncQuestEventNow = useCompatibilityStore((s) => s.syncQuestEventNow)

  const allSkyrimNpcs = useMarasStore((s) => s.allSkyrimNpcs)
  const fetchAllSkyrimNpcs = useMarasStore((s) => s.fetchAllSkyrimNpcs)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)

  const { tokens, isSearching } = useSettingsSearch()

  const [filterTab, setFilterTab] = useState<NpcFilterTab>('overrides')
  const [searchQuery, setSearchQuery] = useState('')
  const [visibleLimit, setVisibleLimit] = useState(40)
  const [addSearch, setAddSearch] = useState('')
  const [selectedAddNpcId, setSelectedAddNpcId] = useState<string | null>(null)
  const hasFetchedRef = useRef(false)

  const questPatchesSearchText = `${t('settings.compatibility.questPatchesTitle')} ${t('settings.compatibility.noQuestPatches')} compatibility`
  const npcRulesSearchText = `${t('settings.compatibility.npcRulesTitle')} ${t('settings.compatibility.addNpcTitle')} ${t('settings.compatibility.flagIgnoreInitialShort')} ${t('settings.compatibility.flagIgnoreProposalShort')} ${t('settings.compatibility.flagUseCustomVoiceShort')} compatibility`
  const autoDetectionSearchText = `${t('settings.compatibility.autoDetectionTitle')} ${t('settings.compatibility.autoCustomVoiceLabel')} ${t('settings.compatibility.autoCustomVoiceDesc')} ${t('settings.compatibility.autoDialogueExpansionLabel')} ${t('settings.compatibility.autoDialogueExpansionDesc')} compatibility`

  const hasMatchingCompatSection =
    !isSearching ||
    matchesSettingsTokens(tokens, autoDetectionSearchText) ||
    matchesSettingsTokens(tokens, questPatchesSearchText) ||
    matchesSettingsTokens(tokens, npcRulesSearchText)

  useEffect(() => {
    if (!hasMatchingCompatSection || hasFetchedRef.current) return
    hasFetchedRef.current = true
    fetchCompatibilityData()
    if (allSkyrimNpcs.length === 0) {
      fetchAllSkyrimNpcs()
    }
  }, [hasMatchingCompatSection, fetchCompatibilityData, fetchAllSkyrimNpcs, allSkyrimNpcs.length])

  const handleToggleFlag = useCallback(
    (formId: string, flag: CompatibilityFlagName, value: CompatibilityTriState) => {
      setNpcFlag(formId, flag, value)
    },
    [setNpcFlag],
  )

  const handleReset = useCallback(
    (formId: string) => {
      resetNpcOverrides(formId)
    },
    [resetNpcOverrides],
  )

  const handleOpenDetail = useCallback(
    (formId: string) => {
      openNpcDetail(formId)
    },
    [openNpcDetail],
  )

  const npcRules = data?.npcRules ?? []
  const questEvents = data?.questEvents ?? []
  const autoSettings = data?.autoSettings ?? {
    autoCustomVoiceGreetings: false,
    autoDialogueExpansionGreetings: true,
  }

  const ruleCounts = useMemo(() => {
    let overrides = 0
    let expansions = 0
    let customVoice = 0
    for (const r of npcRules) {
      const hasOverrideOrPatch =
        r.flags.ignoreInitialDialogue.userOverride !== 'inherit' ||
        r.flags.ignoreProposal.userOverride !== 'inherit' ||
        r.flags.useNpcVoiceInMisc.userOverride !== 'inherit' ||
        Boolean(r.patchSourceFile) ||
        r.hasExternalSpidBaseline
      if (hasOverrideOrPatch) overrides++
      if (r.hasDialogueExpansion) expansions++
      if (r.isCustomVoice) customVoice++
    }
    return { all: npcRules.length, overrides, expansions, customVoice }
  }, [npcRules])

  const filteredNpcRules = useMemo(() => {
    const q = searchQuery.trim().toLowerCase()
    return npcRules.filter((r) => {
      if (filterTab === 'overrides') {
        const hasOverrideOrPatch =
          r.flags.ignoreInitialDialogue.userOverride !== 'inherit' ||
          r.flags.ignoreProposal.userOverride !== 'inherit' ||
          r.flags.useNpcVoiceInMisc.userOverride !== 'inherit' ||
          Boolean(r.patchSourceFile) ||
          r.hasExternalSpidBaseline
        if (!hasOverrideOrPatch) return false
      } else if (filterTab === 'expansions' && !r.hasDialogueExpansion) {
        return false
      } else if (filterTab === 'customVoice' && !r.isCustomVoice) {
        return false
      }
      if (!q) return true
      return (
        r.name.toLowerCase().includes(q) ||
        r.originPlugin.toLowerCase().includes(q) ||
        r.voiceTypeEditorId.toLowerCase().includes(q) ||
        r.dialogueExpansionPlugin.toLowerCase().includes(q) ||
        r.formId.toLowerCase().includes(q)
      )
    })
  }, [npcRules, filterTab, searchQuery])

  const addSearchMatches = useMemo(() => {
    const q = addSearch.trim().toLowerCase()
    if (q.length < 2) return []
    const out = []
    for (const npc of allSkyrimNpcs) {
      if (npc.isChild || areSameFormId(npc.formId, PLAYER_FORM_ID)) continue
      if (
        npc.name.toLowerCase().includes(q) ||
        (npc.pluginName && npc.pluginName.toLowerCase().includes(q)) ||
        npc.formId.toLowerCase().includes(q)
      ) {
        out.push(npc)
        if (out.length >= 12) break
      }
    }
    return out
  }, [allSkyrimNpcs, addSearch])

  const selectedAddNpc = useMemo(() => {
    if (!selectedAddNpcId) return null
    return allSkyrimNpcs.find((n) => areSameFormId(n.formId, selectedAddNpcId)) ?? null
  }, [allSkyrimNpcs, selectedAddNpcId])

  const selectedAddExistingRule = useMemo(() => {
    if (!selectedAddNpcId) return null
    return (
      npcRules.find(
        (r) => areSameFormId(r.formId, selectedAddNpcId) || areSameFormId(r.baseFormId, selectedAddNpcId),
      ) ?? null
    )
  }, [npcRules, selectedAddNpcId])

  return (
    <>
      {/* 1. Automatic Voice & Dialogue Expansion Detection */}
      <SettingsSectionCard
        title={t('settings.compatibility.autoDetectionTitle')}
        icon={Sparkles}
        searchKeywords="compatibility"
        actionSlot={
          <Button
            variant="ghost"
            size="sm"
            onClick={() => fetchCompatibilityData()}
            disabled={isLoading}
            className="h-[1.625rem] px-[0.5rem] text-[0.6875rem]"
          >
            <RefreshCw className="w-[0.875em] h-[0.875em] mr-[0.25rem]" />
            {t('settings.compatibility.refreshBtn')}
          </Button>
        }
      >
        <p className="text-xs text-foreground-muted pb-[0.5rem] border-b border-border-divider">
          {t('settings.compatibility.globalStorageNote')}
        </p>

        <SettingRow
          label={t('settings.compatibility.autoCustomVoiceLabel')}
          description={t('settings.compatibility.autoCustomVoiceDesc')}
        >
          <ToggleSwitch
            checked={autoSettings.autoCustomVoiceGreetings}
            onChange={(val) => setAutoSetting('autoCustomVoiceGreetings', val)}
          />
        </SettingRow>

        <SettingRow
          label={t('settings.compatibility.autoDialogueExpansionLabel')}
          description={t('settings.compatibility.autoDialogueExpansionDesc')}
        >
          <ToggleSwitch
            checked={autoSettings.autoDialogueExpansionGreetings}
            onChange={(val) => setAutoSetting('autoDialogueExpansionGreetings', val)}
          />
        </SettingRow>
      </SettingsSectionCard>

      {/* 2. Active Custom Quest & Marriage Patches */}
      <SettingsSectionCard
        title={t('settings.compatibility.questPatchesTitle')}
        icon={ScrollText}
        subtitle={t('settings.compatibility.activeCount', { count: questEvents.length })}
        searchKeywords="compatibility"
      >
        <SearchableSettingBlock searchText={questPatchesSearchText}>
        {questEvents.length === 0 ? (
          <p className="text-xs text-foreground-muted py-[0.5rem]">
            {t('settings.compatibility.noQuestPatches')}
          </p>
        ) : (
          <div className="space-y-[0.5rem]">
            {questEvents.map((qe) => (
              <div
                key={qe.ruleKey}
                className="p-[0.625rem] rounded-md bg-panel-inset border border-border-subtle space-y-[0.5rem]"
              >
                <div className="flex flex-wrap items-center justify-between gap-[0.5rem]">
                  <div className="min-w-0">
                    <div className="flex flex-wrap items-center gap-[0.375rem]">
                      <span className="text-xs font-semibold text-foreground-primary">
                        {qe.questName || qe.comment || qe.questFormId}
                      </span>
                      <Badge variant="secondary" className="text-[0.6875rem] px-[0.45rem] py-0">
                        {qe.pluginName}
                      </Badge>
                      <Badge variant="outline" className="text-[0.6875rem] px-[0.45rem] py-0 font-mono">
                        {t('settings.compatibility.currentStageBadge', { stage: qe.currentStage })}
                      </Badge>
                    </div>
                    <div className="text-[0.6875rem] text-foreground-muted mt-[0.125rem]">
                      {qe.sourceFile} ({qe.questFormId})
                    </div>
                  </div>

                  <div className="flex items-center gap-[0.5rem]">
                    <span className="text-[0.6875rem] text-foreground-muted">
                      {qe.enabled
                        ? t('settings.compatibility.ruleEnabled')
                        : t('settings.compatibility.ruleDisabled')}
                    </span>
                    <ToggleSwitch
                      checked={qe.enabled}
                      onChange={(val) => setQuestRuleEnabled(qe.ruleKey, val)}
                    />
                  </div>
                </div>

                <div className="space-y-[0.375rem] pt-[0.25rem] border-t border-border-divider">
                  {qe.triggers.map((tr, tIdx) => {
                    const triggerLabel =
                      tr.triggerType === 'stage'
                        ? t('settings.compatibility.triggerStage', { stage: tr.stage ?? 0 })
                        : tr.triggerType === 'start'
                          ? t('settings.compatibility.triggerStart')
                          : tr.triggerType === 'stop'
                            ? t('settings.compatibility.triggerStop')
                            : (tr.triggerLabel ?? tr.triggerType)
                    const anyCanSync = tr.commands.some((c) => c.canSyncNow)
                    const allSynced = tr.commands.length > 0 && tr.commands.every((c) => c.isSynced)

                    return (
                      <div
                        key={`${qe.ruleKey}-${tr.triggerType}-${tr.stage ?? tIdx}`}
                        className="flex flex-wrap items-center justify-between gap-[0.5rem] px-[0.5rem] py-[0.375rem] rounded bg-panel border border-border-subtle"
                      >
                        <div className="flex flex-wrap items-center gap-[0.375rem] text-[0.6875rem]">
                          <Badge variant="outline" className="text-[0.6875rem] px-[0.4rem] py-0 font-mono">
                            {triggerLabel}
                          </Badge>
                          {tr.commands.map((cmd, cIdx) => (
                            <span key={cIdx} className="inline-flex items-center gap-[0.25rem] text-foreground-secondary">
                              <span>{cmd.npcName}</span>
                              <span>-&gt;</span>
                              <span className="font-semibold text-accent-bright">{cmd.argument}</span>
                            </span>
                          ))}
                        </div>

                        <div className="flex items-center gap-[0.375rem]">
                          {allSynced ? (
                            <Badge variant="success" className="text-[0.6875rem] px-[0.45rem] py-0 gap-[0.25rem]">
                              <CheckCircle2 className="w-[0.875em] h-[0.875em]" />
                              {t('settings.compatibility.statusSynced')}
                            </Badge>
                          ) : tr.stageDone ? (
                            <>
                              <Badge variant="warning" className="text-[0.6875rem] px-[0.45rem] py-0">
                                {t('settings.compatibility.statusStageDone')}
                              </Badge>
                              {anyCanSync && tr.stage !== undefined && (
                                <Button
                                  variant="secondary"
                                  size="sm"
                                  onClick={() => syncQuestEventNow(qe.questFormId, tr.stage!)}
                                  className="h-[1.5rem] px-[0.5rem] text-[0.6875rem]"
                                >
                                  {t('settings.compatibility.syncNowBtn')}
                                </Button>
                              )}
                            </>
                          ) : (
                            <Badge variant="secondary" className="text-[0.6875rem] px-[0.45rem] py-0 gap-[0.25rem]">
                              <Clock className="w-[0.875em] h-[0.875em]" />
                              {t('settings.compatibility.statusWaiting')}
                            </Badge>
                          )}
                        </div>
                      </div>
                    )
                  })}
                </div>
              </div>
            ))}
          </div>
        )}
        </SearchableSettingBlock>
      </SettingsSectionCard>

      {/* 3. NPC Compatibility Rules & Unregistered NPC Picker */}
      <SettingsSectionCard
        title={t('settings.compatibility.npcRulesTitle')}
        icon={UserCog}
        subtitle={t('settings.compatibility.managedCount', { count: npcRules.length })}
        searchKeywords="compatibility"
      >
        <SearchableSettingBlock searchText={npcRulesSearchText}>
        {/* Add / Configure Any Skyrim NPC (works for unregistered NPCs too) */}
        <div className="p-[0.625rem] rounded-md bg-panel-inset border border-border-subtle space-y-[0.5rem] mb-[0.75rem]">
          <div className="flex items-center gap-[0.375rem] text-xs font-semibold text-foreground-primary">
            <Plus className="w-[1em] h-[1em] text-accent" />
            <span>{t('settings.compatibility.addNpcTitle')}</span>
          </div>
          <div className="relative">
            <Search className="w-[1em] h-[1em] text-foreground-muted absolute left-[0.625rem] top-1/2 -translate-y-1/2 pointer-events-none" />
            <Input
              value={addSearch}
              onChange={(e) => {
                setAddSearch(e.target.value)
                setSelectedAddNpcId(null)
              }}
              placeholder={t('settings.compatibility.addNpcPlaceholder')}
              className="pl-[2rem] h-[2rem] text-xs"
            />
          </div>

          {addSearchMatches.length > 0 && !selectedAddNpc && (
            <div className="max-h-[11rem] overflow-y-auto rounded border border-border-subtle bg-panel divide-y divide-border-divider">
              {addSearchMatches.map((npc) => (
                <button
                  key={npc.formId}
                  type="button"
                  onClick={() => {
                    setSelectedAddNpcId(npc.formId)
                    setAddSearch(npc.name)
                  }}
                  className="w-full px-[0.625rem] py-[0.375rem] text-left text-xs hover:bg-interactive-hover flex items-center justify-between gap-[0.5rem] cursor-pointer"
                >
                  <span className="font-medium text-foreground-primary truncate">{npc.name}</span>
                  <span className="text-[0.6875rem] text-foreground-muted flex-shrink-0">
                    {npc.pluginName || npc.race} ({npc.formId})
                  </span>
                </button>
              ))}
            </div>
          )}

          {selectedAddNpc && (
            <div className="p-[0.5rem] rounded bg-panel border border-border-accent space-y-[0.5rem]">
              <div className="flex items-center justify-between gap-[0.5rem]">
                <div className="flex items-center gap-[0.375rem]">
                  <span className="text-xs font-semibold text-accent-bright">{selectedAddNpc.name}</span>
                  {selectedAddNpc.pluginName && (
                    <Badge variant="secondary" className="text-[0.6875rem] px-[0.45rem] py-0">
                      {selectedAddNpc.pluginName}
                    </Badge>
                  )}
                </div>
                <Button
                  variant="ghost"
                  size="sm"
                  onClick={() => {
                    setSelectedAddNpcId(null)
                    setAddSearch('')
                  }}
                  className="h-[1.5rem] px-[0.5rem] text-[0.6875rem]"
                >
                  {t('settings.compatibility.doneBtn')}
                </Button>
              </div>
              <div className="cq-grid-3">
                <div className="flex items-center justify-between gap-[0.375rem] px-[0.5rem] py-[0.375rem] rounded bg-panel-inset border border-border-subtle">
                  <span className="text-[0.6875rem] text-foreground-primary">
                    {t('settings.compatibility.flagIgnoreInitialShort')}
                  </span>
                  <ToggleSwitch
                    checked={Boolean(selectedAddExistingRule?.flags.ignoreInitialDialogue.effective)}
                    onChange={(val) =>
                      handleToggleFlag(
                        selectedAddNpc.formId,
                        'ignoreInitialDialogue',
                        selectedAddExistingRule
                          ? nextTriState(selectedAddExistingRule.flags.ignoreInitialDialogue, val)
                          : val
                            ? 'on'
                            : 'inherit',
                      )
                    }
                  />
                </div>
                {!selectedAddExistingRule?.ignoreProposalHiddenByMarriage && (
                  <div className="flex items-center justify-between gap-[0.375rem] px-[0.5rem] py-[0.375rem] rounded bg-panel-inset border border-border-subtle">
                    <span className="text-[0.6875rem] text-foreground-primary">
                      {t('settings.compatibility.flagIgnoreProposalShort')}
                    </span>
                    <ToggleSwitch
                      checked={Boolean(selectedAddExistingRule?.flags.ignoreProposal.effective)}
                      onChange={(val) =>
                        handleToggleFlag(
                          selectedAddNpc.formId,
                          'ignoreProposal',
                          selectedAddExistingRule
                            ? nextTriState(selectedAddExistingRule.flags.ignoreProposal, val)
                            : val
                              ? 'on'
                              : 'inherit',
                        )
                      }
                    />
                  </div>
                )}
                <div className="flex items-center justify-between gap-[0.375rem] px-[0.5rem] py-[0.375rem] rounded bg-panel-inset border border-border-subtle">
                  <span className="text-[0.6875rem] text-foreground-primary">
                    {t('settings.compatibility.flagUseCustomVoiceShort')}
                  </span>
                  <ToggleSwitch
                    checked={Boolean(selectedAddExistingRule?.flags.useNpcVoiceInMisc.effective)}
                    onChange={(val) =>
                      handleToggleFlag(
                        selectedAddNpc.formId,
                        'useNpcVoiceInMisc',
                        selectedAddExistingRule
                          ? nextTriState(selectedAddExistingRule.flags.useNpcVoiceInMisc, val)
                          : val
                            ? 'on'
                            : 'inherit',
                      )
                    }
                  />
                </div>
              </div>
            </div>
          )}
        </div>

        {/* Filter Pills + Search */}
        <div className="flex flex-wrap items-center justify-between gap-[0.5rem] mb-[0.625rem]">
          <div className="flex flex-wrap items-center gap-[0.25rem]">
            {(
              [
                ['overrides', t('settings.compatibility.tabOverrides', { count: ruleCounts.overrides })],
                ['expansions', t('settings.compatibility.tabExpansions', { count: ruleCounts.expansions })],
                ['customVoice', t('settings.compatibility.tabCustomVoice', { count: ruleCounts.customVoice })],
                ['all', t('settings.compatibility.tabAll', { count: ruleCounts.all })],
              ] as [NpcFilterTab, string][]
            ).map(([tabId, label]) => (
              <button
                key={tabId}
                type="button"
                onClick={() => {
                  setFilterTab(tabId)
                  setVisibleLimit(40)
                }}
                className={`px-[0.625rem] py-[0.25rem] rounded text-[0.6875rem] font-medium transition-colors cursor-pointer ${
                  filterTab === tabId
                    ? 'bg-accent-soft text-accent-bright border border-border-accent'
                    : 'bg-panel-inset text-foreground-muted border border-border-subtle hover:text-foreground-primary'
                }`}
              >
                {label}
              </button>
            ))}
          </div>

          <div className="relative min-w-[12rem] flex-1 max-w-[18rem]">
            <Search className="w-[0.95em] h-[0.95em] text-foreground-muted absolute left-[0.5rem] top-1/2 -translate-y-1/2 pointer-events-none" />
            <Input
              value={searchQuery}
              onChange={(e) => {
                setSearchQuery(e.target.value)
                setVisibleLimit(40)
              }}
              placeholder={t('settings.compatibility.filterRulesPlaceholder')}
              className="pl-[1.75rem] h-[1.875rem] text-xs"
            />
          </div>
        </div>

        {filteredNpcRules.length === 0 ? (
          <div className="py-[1rem] text-center text-xs text-foreground-muted flex flex-col items-center gap-[0.25rem]">
            <Puzzle className="w-[1.5em] h-[1.5em] text-foreground-muted opacity-60" />
            <span>{t('settings.compatibility.noMatchingNpcRules')}</span>
          </div>
        ) : (
          <div className="space-y-[0.5rem]">
            {filteredNpcRules.slice(0, visibleLimit).map((npc) => (
              <NpcRuleRow
                key={npc.baseFormId}
                npc={npc}
                onToggleFlag={handleToggleFlag}
                onReset={handleReset}
                onOpenDetail={handleOpenDetail}
              />
            ))}
            {filteredNpcRules.length > visibleLimit && (
              <div className="pt-[0.25rem] text-center">
                <Button
                  variant="secondary"
                  size="sm"
                  onClick={() => setVisibleLimit((n) => n + 40)}
                >
                  {t('settings.compatibility.showMoreBtn', {
                    remaining: filteredNpcRules.length - visibleLimit,
                  })}
                </Button>
              </div>
            )}
          </div>
        )}
        </SearchableSettingBlock>
      </SettingsSectionCard>
    </>
  )
}
