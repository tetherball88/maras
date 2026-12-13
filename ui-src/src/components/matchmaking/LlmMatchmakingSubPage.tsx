import React, { useState } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { RelationshipStatus } from '../../types'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { SearchInput } from '../shared/SearchInput'
import { SelectInput } from '../shared/SelectInput'
import { VirtualList } from '../shared/VirtualList'
import { AppTooltip } from '../shared/AppTooltip'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { useWindowLayout } from '../layout/WindowLayoutContext'
import { getStatusLabel, StatusIcon } from '../shared/StatusBadge'
import { getAvailableStatuses } from '../../utils/statusAvailability'
import {
  Baby,
  Bot,
  Sparkles,
  User,
  Check,
  HeartHandshake,
  BookOpen,
  Settings2,
  Globe,
} from 'lucide-react'
import { useTranslation } from '../../i18n'
import { FamilyLifecycleResultsList } from './FamilyLifecycleResultsList'

export const LlmMatchmakingSubPage: React.FC = () => {
  const { t } = useTranslation()
  const { isNarrow } = useWindowLayout()
  const [narrowPane, setNarrowPane] = useState<'setup' | 'results'>('setup')
  const settings = useMarasStore((s) => s.settings)
  const matchmakingSettings = useMarasStore((s) => s.matchmakingSettings)
  const setActiveTab = useMarasStore((s) => s.setActiveTab)
  const setActiveSubSection = useMarasStore((s) => s.setActiveSubSection)
  const npcProfiles = useMarasStore((s) => s.npcProfiles)

  const aiSuggestions = useMarasStore((s) => s.aiSuggestions)
  const familySuggestions = useMarasStore((s) => s.familySuggestions)
  const familyScanCompletedEmpty = useMarasStore((s) => s.familyScanCompletedEmpty)
  const matchmakingScanType = useMarasStore((s) => s.matchmakingScanType)
  const isGeneratingAi = useMarasStore((s) => s.isGeneratingAiSuggestions)
  const generateAiSuggestions = useMarasStore((s) => s.generateAiSuggestions)
  const generateGlobalAiSuggestions = useMarasStore((s) => s.generateGlobalAiSuggestions)
  const runFamilyLifecycleScan = useMarasStore((s) => s.runFamilyLifecycleScan)
  const generateMatchMemories = useMarasStore((s) => s.generateMatchMemories)
  const toggleAiSuggestionSelected = useMarasStore((s) => s.toggleAiSuggestionSelected)
  const toggleFamilySuggestionSelected = useMarasStore((s) => s.toggleFamilySuggestionSelected)
  const updateAiSuggestionStatus = useMarasStore((s) => s.updateAiSuggestionStatus)
  const applyAiSuggestions = useMarasStore((s) => s.applyAiSuggestions)
  const applyFamilySuggestions = useMarasStore((s) => s.applyFamilySuggestions)
  const applySingleFamilySuggestion = useMarasStore((s) => s.applySingleFamilySuggestion)
  const assignRelationshipStatus = useMarasStore((s) => s.assignRelationshipStatus)
  const removeRelationship = useMarasStore((s) => s.removeRelationship)
  const setPairIsOpen = useMarasStore((s) => s.setPairIsOpen)

  const allSkyrimNpcs = useMarasStore((s) => s.allSkyrimNpcs)

  // Candidate Target NPCs (Adults only, player excluded for NPC matchmaking)
  const allNpcs = allSkyrimNpcs.filter((n) => !n.isChild && n.formId !== PLAYER_FORM_ID)

  const [targetNpcId, setTargetNpcId] = useState<string>(() => allNpcs[0]?.formId || '')
  const [targetSearch, setTargetSearch] = useState('')

  const isSkyrimNetEnabled = Boolean(settings.hasSkyrimNet)
  const usesFamilyLlm = Boolean(settings.hasSkyrimNet && (matchmakingSettings.useLLM ?? true))

  const filteredTargetNpcs = allNpcs.filter(
    (n) =>
      n.name.toLowerCase().includes(targetSearch.toLowerCase()) ||
      n.formId.toLowerCase().includes(targetSearch.toLowerCase()) ||
      n.race.toLowerCase().includes(targetSearch.toLowerCase()) ||
      (n.pluginName && n.pluginName.toLowerCase().includes(targetSearch.toLowerCase())),
  )

  const targetProfile = npcProfiles.get(targetNpcId) || allNpcs.find((n) => n.formId === targetNpcId)

  const isFamilyScan = matchmakingScanType === 'family'
  const isGlobalScan =
    matchmakingScanType === 'global' ||
    (matchmakingScanType === 'target' &&
      aiSuggestions.length > 0 &&
      aiSuggestions.some((s) => s.actorAFormId && s.actorAFormId !== targetNpcId))

  const handleGenerate = () => {
    if (!isSkyrimNetEnabled || !targetNpcId) return
    generateAiSuggestions(targetNpcId)
    if (isNarrow) setNarrowPane('results')
  }

  const handleSelectAll = (selected: boolean) => {
    if (isFamilyScan) {
      familySuggestions.forEach((s) => {
        if (s.selected !== selected) {
          toggleFamilySuggestionSelected(s.id)
        }
      })
      return
    }
    aiSuggestions.forEach((s) => {
      if (s.selected !== selected) {
        toggleAiSuggestionSelected(s.formId)
      }
    })
  }

  const getActionBadge = (action?: string) => {
    const act = (action || 'new').toLowerCase()
    if (act === 'new' || act === 'create') {
      return (
        <span className="px-[0.375rem] py-[0.125rem] rounded-sm text-[0.625rem] font-bold uppercase tracking-wider bg-status-success-soft text-status-success border border-status-success/40">
          {t('matchmaking.llm.actionNew')}
        </span>
      )
    }
    if (act === 'advance') {
      return (
        <span className="px-[0.375rem] py-[0.125rem] rounded-sm text-[0.625rem] font-bold uppercase tracking-wider bg-accent-soft text-accent-bright border border-border-strong">
          {t('matchmaking.llm.actionAdvance')}
        </span>
      )
    }
    if (act === 'breakup') {
      return (
        <span className="px-[0.375rem] py-[0.125rem] rounded-sm text-[0.625rem] font-bold uppercase tracking-wider bg-status-danger-soft text-status-danger border border-status-danger/45">
          {t('matchmaking.llm.actionBreakup')}
        </span>
      )
    }
    if (act === 'open') {
      return (
        <span className="px-[0.375rem] py-[0.125rem] rounded-sm text-[0.625rem] font-bold uppercase tracking-wider bg-status-warning-soft text-status-warning border border-status-warning/45">
          {t('matchmaking.llm.actionOpen')}
        </span>
      )
    }
    if (act === 'close') {
      return (
        <span className="px-[0.375rem] py-[0.125rem] rounded-sm text-[0.625rem] font-bold uppercase tracking-wider bg-status-rose-soft text-status-rose border border-status-rose/45">
          {t('matchmaking.llm.actionClose')}
        </span>
      )
    }
    return null
  }

  const resolveTargetStatusLabel = (targetStatus?: string, suggestedStatus?: RelationshipStatus) => {
    if (targetStatus) {
      const lower = targetStatus.trim().toLowerCase()
      switch (lower) {
        case 'candidate':
          return getStatusLabel(RelationshipStatus.Candidate)
        case 'dating':
          return getStatusLabel(RelationshipStatus.Dating)
        case 'lover':
        case 'lovers':
          return getStatusLabel(RelationshipStatus.Lover)
        case 'engaged':
          return getStatusLabel(RelationshipStatus.Engaged)
        case 'married':
          return getStatusLabel(RelationshipStatus.Married)
        case 'divorced':
          return getStatusLabel(RelationshipStatus.Divorced)
        case 'jilted':
          return getStatusLabel(RelationshipStatus.Jilted)
        case 'exdating':
        case 'ex-dating':
          return getStatusLabel(RelationshipStatus.ExDating)
        case 'exlover':
        case 'ex-lover':
          return getStatusLabel(RelationshipStatus.ExLover)
        default:
          break
      }
    }
    if (suggestedStatus !== undefined) {
      return getStatusLabel(suggestedStatus)
    }
    return getStatusLabel(RelationshipStatus.Dating)
  }

  const showSetup = !isNarrow || narrowPane === 'setup'
  const showResults = !isNarrow || narrowPane === 'results'

  const setupPane = (
    <div className="w-full h-full min-h-0 flex flex-col gap-[0.625rem] obs-plate p-[0.875rem] overflow-hidden">
        {/* Header */}
        <div className="flex items-center gap-[0.5rem] pb-[0.5rem] border-b border-border-divider shrink-0">
          <span className="medallion w-[2rem] h-[2rem]">
            <Bot className="w-[1rem] h-[1rem] text-accent" />
          </span>
          <div className="min-w-0">
            <h2 className="rpg-title text-xs text-accent-bright truncate">{t('matchmaking.llm.setupTitle')}</h2>
            <p className="text-[0.6875rem] text-foreground-muted truncate">{t('matchmaking.llm.setupSubtitle')}</p>
          </div>
        </div>

        {/* Target NPC Selection */}
        <div className="space-y-[0.375rem] flex-1 flex flex-col min-h-0 overflow-hidden">
          <label className="text-xs font-semibold text-foreground-secondary flex items-center justify-between shrink-0">
            <span>{t('matchmaking.llm.targetNpcLabel')}</span>
            <span className="text-[0.6875rem] text-accent-bright font-semibold truncate max-w-[10rem]">
              {targetProfile?.name || targetNpcId || t('shared.none')}
            </span>
          </label>

          <SearchInput
            value={targetSearch}
            placeholder={t('matchmaking.llm.searchTargetPlaceholder')}
            onChange={setTargetSearch}
          />

          <VirtualList
            items={filteredTargetNpcs}
            estimateSize={52}
            overscan={6}
            className="flex-1 min-h-0 border border-border-divider rounded-sm p-[0.375rem] bg-panel-inset/60 overflow-y-auto"
            emptyMessage={t('matchmaking.llm.emptyTargetCharacters')}
            renderItem={(npc) => {
              const isSelected = targetNpcId === npc.formId
              return (
                <div
                  onClick={() => {
                    if (targetNpcId !== npc.formId) {
                      setTargetNpcId(npc.formId)
                      useMarasStore.setState({ aiSuggestions: [], matchmakingScanType: 'target' })
                    }
                  }}
                  className={`px-[0.5625rem] py-[0.4375rem] rounded-sm flex items-center justify-between gap-[0.5rem] text-xs cursor-pointer transition-colors ${isSelected
                      ? 'obs-plate-hero'
                      : 'obs-plate obs-plate-interactive'
                    }`}
                >
                  <div className="flex items-center gap-[0.5rem] min-w-0 flex-1">
                    <span className={`medallion w-[1.75rem] h-[1.75rem] ${isSelected ? 'medallion-glow' : ''}`}>
                      <User className={`w-[0.85rem] h-[0.85rem] ${isSelected ? 'text-accent-bright' : 'text-foreground-muted'}`} />
                    </span>
                    <div className="min-w-0 flex-1">
                      <div className={`font-semibold truncate ${isSelected ? 'text-accent-bright' : 'text-foreground-primary'}`}>
                        {npc.name}
                      </div>
                      <div className="text-[0.6875rem] text-foreground-muted flex items-center gap-[0.3125rem] flex-wrap">
                        <span className="truncate">{npc.race}</span>
                        <TechnicalBadge formId={npc.formId} pluginName={npc.pluginName} />
                      </div>
                    </div>
                  </div>
                  {isSelected && <Check className="w-[0.95rem] h-[0.95rem] text-accent-bright shrink-0" />}
                </div>
              )
            }}
          />
        </div>

        {/* Action Button */}
        <button
          type="button"
          onClick={handleGenerate}
          disabled={!isSkyrimNetEnabled || isGeneratingAi || !targetNpcId}
          className={`w-full py-[0.5625rem] px-[1rem] rounded-sm font-semibold text-xs flex items-center justify-center gap-[0.5rem] transition-colors cursor-pointer shrink-0 ${!isSkyrimNetEnabled || !targetNpcId
              ? 'bg-panel-inset text-foreground-muted cursor-not-allowed border border-border-divider'
              : isGeneratingAi
                ? 'bg-accent/50 text-accent-bright cursor-wait'
                : 'bg-accent hover:bg-accent-bright text-foreground-onAccent border border-border-accent shadow-glow'
            }`}
        >
          <Sparkles className="w-[1em] h-[1em]" />
          <span>
            {isGeneratingAi
              ? t('matchmaking.llm.analyzingContext')
              : t('matchmaking.llm.generateTargetMatches')}
          </span>
        </button>

        {/* Global Matchmaking Scan */}
        <div className="pt-[0.5rem] border-t border-border-divider flex flex-col gap-[0.375rem] shrink-0">
          <div className="flex items-center justify-between">
            <span className="text-xs font-semibold text-foreground-secondary">{t('matchmaking.llm.globalMatchmakerLabel')}</span>
            <span className="text-[0.625rem] text-foreground-muted">{t('matchmaking.llm.allSkyrimNpcs')}</span>
          </div>
          <button
            type="button"
            onClick={() => {
              generateGlobalAiSuggestions(false)
              if (isNarrow) setNarrowPane('results')
            }}
            disabled={!isSkyrimNetEnabled || isGeneratingAi}
            className={`w-full py-[0.5rem] px-[0.75rem] rounded-sm font-semibold text-xs flex items-center justify-center gap-[0.375rem] transition-colors cursor-pointer border ${!isSkyrimNetEnabled
                ? 'bg-panel-inset text-foreground-muted cursor-not-allowed border-border-divider'
                : isGeneratingAi
                  ? 'bg-accent/50 text-accent-bright cursor-wait border-border-accent'
                  : 'bg-panel-inset hover:bg-accent-faint text-foreground-primary border-border-subtle hover:border-border-accent'
              }`}
          >
            <Globe className="w-[1em] h-[1em] text-accent" />
            <span>{t('matchmaking.llm.scanAnyNpcs')}</span>
          </button>

          <AppTooltip
            content={
              usesFamilyLlm
                ? t('matchmaking.llm.scanWorldFamiliesTooltipLlm')
                : t('matchmaking.llm.scanWorldFamiliesTooltipDeterministic')
            }
          >
            <button
              type="button"
              onClick={() => {
                runFamilyLifecycleScan(false)
                if (isNarrow) setNarrowPane('results')
              }}
              disabled={isGeneratingAi}
              className={`w-full py-[0.5rem] px-[0.75rem] rounded-sm font-semibold text-xs flex items-center justify-center gap-[0.375rem] transition-colors cursor-pointer border ${isGeneratingAi
                  ? 'bg-accent/50 text-accent-bright cursor-wait border-border-accent'
                  : 'bg-panel-inset hover:bg-accent-faint text-foreground-primary border-border-subtle hover:border-border-accent'
                }`}
            >
              <Baby className="w-[1em] h-[1em] text-accent" />
              <span>{t('matchmaking.llm.scanWorldFamilies')}</span>
            </button>
          </AppTooltip>
        </div>

        {/* Quick hint for Settings */}
        <div className="text-center shrink-0">
          <button
            type="button"
            onClick={() => {
              setActiveTab('settings')
              setActiveSubSection('matchmaking')
            }}
            className="text-[0.6875rem] text-accent hover:text-accent-bright hover:underline inline-flex items-center gap-[0.25rem] cursor-pointer"
          >
            <Settings2 className="w-[0.875em] h-[0.875em]" />
            {t('matchmaking.llm.configureRulesLink')}
          </button>
        </div>
      </div>
  )

  const resultsPane = (
    <div className="w-full h-full min-w-0 min-h-0 flex flex-col gap-[0.75rem] obs-plate p-[0.875rem] overflow-hidden">
        {/* Header */}
        <div className="flex flex-wrap items-center justify-between pb-[0.5rem] border-b border-border-divider gap-[0.625rem]">
          <div className="flex items-center gap-[0.5rem] min-w-0">
            <HeartHandshake className="w-[1.25em] h-[1.25em] text-accent flex-shrink-0" />
            <div className="min-w-0">
              <h2 className="text-sm font-bold text-accent-bright truncate">
                {t('matchmaking.llm.recommendationsTitle')}
              </h2>
              <p className="text-[0.6875rem] text-foreground-muted truncate">
                {isFamilyScan ? (
                  <span>
                    {t('matchmaking.llm.showingWorldScan', { scanType: '[[SCAN]]' })
                      .split(/(\[\[SCAN\]\])/g)
                      .map((part, idx) =>
                        part === '[[SCAN]]' ? (
                          <span key={idx} className="font-semibold text-foreground-primary">
                            {t('matchmaking.llm.worldFamilyScan')}
                          </span>
                        ) : (
                          <React.Fragment key={idx}>{part}</React.Fragment>
                        ),
                      )}
                  </span>
                ) : isGlobalScan ? (
                  <span>
                    {t('matchmaking.llm.showingWorldScan', { scanType: '[[SCAN]]' })
                      .split(/(\[\[SCAN\]\])/g)
                      .map((part, idx) =>
                        part === '[[SCAN]]' ? (
                          <span key={idx} className="font-semibold text-foreground-primary">
                            {t('matchmaking.llm.worldMatchmakingScan')}
                          </span>
                        ) : (
                          <React.Fragment key={idx}>{part}</React.Fragment>
                        ),
                      )}
                  </span>
                ) : (
                  <span>
                    {t('matchmaking.llm.showingPartnerEval', { name: '[[NAME]]' })
                      .split(/(\[\[NAME\]\])/g)
                      .map((part, idx) =>
                        part === '[[NAME]]' ? (
                          <span key={idx} className="font-semibold text-foreground-primary">
                            {targetProfile?.name || targetNpcId}
                          </span>
                        ) : (
                          <React.Fragment key={idx}>{part}</React.Fragment>
                        ),
                      )}
                  </span>
                )}
              </p>
            </div>
          </div>

          {((isFamilyScan && familySuggestions.length > 0) || (!isFamilyScan && aiSuggestions.length > 0)) && (
            <div className="flex items-center gap-[0.5rem] flex-shrink-0">
              <button
                type="button"
                onClick={() =>
                  handleSelectAll(
                    isFamilyScan
                      ? familySuggestions.some((s) => !s.selected)
                      : aiSuggestions.some((s) => !s.selected),
                  )
                }
                className="px-[0.625rem] py-[0.25rem] bg-panel-inset hover:bg-interactive-hover border border-border-subtle rounded text-xs text-foreground-secondary cursor-pointer transition-colors whitespace-nowrap flex-shrink-0"
              >
                {(isFamilyScan
                  ? familySuggestions.every((s) => s.selected)
                  : aiSuggestions.every((s) => s.selected))
                  ? t('matchmaking.llm.deselectAll')
                  : t('matchmaking.llm.selectAll')}
              </button>
              <button
                type="button"
                onClick={() => (isFamilyScan ? applyFamilySuggestions() : applyAiSuggestions(targetNpcId))}
                disabled={
                  isFamilyScan
                    ? !familySuggestions.some((s) => s.selected)
                    : !aiSuggestions.some((s) => s.selected)
                }
                className="px-[0.75rem] py-[0.25rem] bg-accent hover:bg-accent-bright disabled:opacity-50 text-panel font-semibold text-xs rounded transition-colors flex items-center gap-[0.25rem] cursor-pointer whitespace-nowrap flex-shrink-0"
              >
                <Check className="w-[0.875em] h-[0.875em]" />
                <span>{t('matchmaking.llm.applySelected')}</span>
              </button>
            </div>
          )}
        </div>

        {/* Results Body */}
        {isGeneratingAi ? (
          <div className="flex-1 flex flex-col items-center justify-center p-[2rem] text-center gap-[0.75rem]">
            <Bot className="w-[2.5em] h-[2.5em] text-accent animate-pulse" />
            <div>
              <div className="text-sm font-bold text-foreground-primary">
                {t('matchmaking.llm.queryingTitle')}
              </div>
              <div className="text-xs text-foreground-muted mt-[0.25rem]">
                {t('matchmaking.llm.queryingSubtitle')}
              </div>
            </div>
            <div className="flex items-center gap-[0.5rem]">
              <div className="w-[0.5rem] h-[0.5rem] rounded-full bg-accent animate-bounce" />
              <div className="w-[0.5rem] h-[0.5rem] rounded-full bg-accent animate-bounce [animation-delay:0.2s]" />
              <div className="w-[0.5rem] h-[0.5rem] rounded-full bg-accent animate-bounce [animation-delay:0.4s]" />
            </div>
            <div className="pt-[0.5rem]">
              <button
                type="button"
                onClick={() => useMarasStore.setState({ isGeneratingAiSuggestions: false })}
                className="px-[0.75rem] py-[0.25rem] bg-panel-inset hover:bg-interactive-hover border border-border-subtle rounded text-xs text-foreground-secondary cursor-pointer transition-colors"
              >
                {t('matchmaking.llm.cancelButton')}
              </button>
            </div>
          </div>
        ) : isFamilyScan ? (
          familySuggestions.length === 0 ? (
            <div className="flex-1 flex flex-col items-center justify-center p-[2rem] text-center gap-[0.75rem] bg-panel-inset border border-border-subtle rounded-lg text-foreground-muted">
              <Baby className="w-[2.5em] h-[2.5em] text-accent/50" />
              <div>
                <div className="text-sm font-semibold text-foreground-primary">
                  {familyScanCompletedEmpty
                    ? t('matchmaking.llm.familyScanEmptyTitle')
                    : t('matchmaking.llm.emptyAnalysisTitle')}
                </div>
                <div className="text-xs max-w-[22rem] mt-[0.25rem]">
                  {t('matchmaking.llm.familyScanEmptyDesc')}
                </div>
              </div>
            </div>
          ) : (
            <FamilyLifecycleResultsList
              suggestions={familySuggestions}
              onToggleSelected={toggleFamilySuggestionSelected}
              onApplySingle={applySingleFamilySuggestion}
            />
          )
        ) : aiSuggestions.length === 0 ? (
          <div className="flex-1 flex flex-col items-center justify-center p-[2rem] text-center gap-[0.75rem] bg-panel-inset border border-border-subtle rounded-lg text-foreground-muted">
            <Sparkles className="w-[2.5em] h-[2.5em] text-accent/50" />
            <div>
              <div className="text-sm font-semibold text-foreground-primary">
                {t('matchmaking.llm.emptyAnalysisTitle')}
              </div>
              <div className="text-xs max-w-[22rem] mt-[0.25rem]">
                {t('matchmaking.llm.emptyAnalysisDesc', { action: '[[ACTION]]' })
                  .split(/(\[\[ACTION\]\])/g)
                  .map((part, idx) =>
                    part === '[[ACTION]]' ? (
                      <span key={idx} className="text-accent font-semibold">
                        {t('matchmaking.llm.scanAnyNpcs')}
                      </span>
                    ) : (
                      <React.Fragment key={idx}>{part}</React.Fragment>
                    ),
                  )}
              </div>
            </div>
          </div>
        ) : (
          <div className="flex-1 min-h-0 overflow-y-auto pr-[0.375rem] space-y-[0.75rem]">
            {aiSuggestions.map((s) => {
              const candidateProfile = npcProfiles.get(s.formId) || allNpcs.find((n) => n.formId === s.formId)
              const profileA = s.actorAFormId ? (npcProfiles.get(s.actorAFormId) || allNpcs.find((n) => n.formId === s.actorAFormId)) : undefined
              const candidateName = s.name || candidateProfile?.name || s.formId
              const score = s.compatibilityScore || 85
              void score
              const memory = s.memory || s.reasoning || t('matchmaking.llm.defaultReasoning')
              void memory
              const tags = s.synergyTags || [
                t('matchmaking.llm.defaultTagSynergy'),
                t('matchmaking.llm.defaultTagLore'),
              ]

              const primaryActor = s.actorAFormId || targetNpcId
              const suggestionOptions = getAvailableStatuses(primaryActor, s.formId)
              const loverOpt = suggestionOptions.find((o) => o.status === RelationshipStatus.Lover)
              const isLoverCheating = loverOpt?.loverType === 'cheating'
              const currentStatusOpt = suggestionOptions.find((o) => o.value === s.suggestedStatus)
              const canApply =
                s.action === 'open' ||
                s.action === 'close' ||
                s.action === 'breakup' ||
                (currentStatusOpt?.enabled ?? false)

              return (
                <div
                  key={s.formId}
                  className={`p-[0.875rem] rounded-lg border flex flex-col gap-[0.625rem] transition-all ${s.selected
                      ? 'bg-panel-raised border-border-accent shadow-sm'
                      : 'bg-panel-inset border-border-divider opacity-70'
                    }`}
                >
                  {/* Top Row: Checkbox, Partners & Badges */}
                  <div className="flex flex-wrap items-start justify-between gap-[0.5rem]">
                    {/* Left: Checkbox + Partner(s) */}
                    <div className="flex items-start gap-[0.625rem] min-w-0 flex-1">
                      <button
                        type="button"
                        onClick={() => toggleAiSuggestionSelected(s.formId)}
                        className={`mt-[0.1875rem] w-[1.25rem] h-[1.25rem] rounded flex items-center justify-center transition-all cursor-pointer border flex-shrink-0 ${s.selected
                            ? 'bg-accent border-accent text-panel font-bold shadow-sm'
                            : 'bg-panel-inset border-border-divider hover:border-accent/60 text-transparent'
                          }`}
                      >
                        <Check className="w-[0.875rem] h-[0.875rem] stroke-[3]" />
                      </button>

                      <div className="min-w-0 flex-1 space-y-[0.375rem]">
                        {isGlobalScan && s.actorAName ? (
                          /* Dual-Character Pairing Layout (World Scan) */
                          <div className="flex items-center gap-[0.375rem] flex-wrap">
                            {/* Partner A */}
                            <div className="inline-flex items-center gap-[0.375rem] bg-panel-inset px-[0.5rem] py-[0.25rem] rounded border border-border-subtle max-w-full">
                              <User className="w-[0.875em] h-[0.875em] text-accent flex-shrink-0" />
                              <span className="text-xs font-bold text-accent truncate">{s.actorAName}</span>
                              {s.actorAFormId && (
                                <span className="text-[0.625rem] text-foreground-muted font-mono font-normal flex-shrink-0">
                                  {s.actorAFormId}
                                </span>
                              )}
                              {profileA?.race && (
                                <span className="text-[0.625rem] text-foreground-secondary border-l border-border-divider pl-[0.375rem] flex-shrink-0">
                                  {profileA.race}
                                </span>
                              )}
                            </div>

                            <span className="text-accent-bright font-bold text-xs flex-shrink-0">↔</span>

                            {/* Partner B */}
                            <div className="inline-flex items-center gap-[0.375rem] bg-panel-inset px-[0.5rem] py-[0.25rem] rounded border border-border-subtle max-w-full">
                              <User className="w-[0.875em] h-[0.875em] text-accent flex-shrink-0" />
                              <span className="text-xs font-bold text-foreground-primary truncate">{candidateName}</span>
                              <span className="text-[0.625rem] text-foreground-muted font-mono font-normal flex-shrink-0">
                                {s.formId}
                              </span>
                              {candidateProfile?.race && (
                                <span className="text-[0.625rem] text-foreground-secondary border-l border-border-divider pl-[0.375rem] flex-shrink-0">
                                  {candidateProfile.race}
                                </span>
                              )}
                            </div>
                          </div>
                        ) : (
                          /* Single Candidate Layout (Target Mode) */
                          <div className="flex items-center gap-[0.375rem] flex-wrap">
                            <User className="w-[1em] h-[1em] text-accent flex-shrink-0" />
                            <span className="text-sm font-bold text-foreground-primary">{candidateName}</span>
                            <span className="text-[0.6875rem] text-foreground-muted font-mono font-normal">
                              ({s.formId})
                            </span>
                            <span className="text-[0.6875rem] text-foreground-secondary">
                              • {candidateProfile?.race || t('matchmaking.llm.skyrimNpcRaceFallback')}
                            </span>
                            {candidateProfile?.pluginName && (
                              <span className="font-mono text-[0.625rem] text-foreground-muted bg-panel-inset px-[0.25rem] py-[0.0625rem] rounded border border-border-subtle">
                                {candidateProfile.pluginName}
                              </span>
                            )}
                          </div>
                        )}
                      </div>
                    </div>

                    {/* Right: Badges cluster */}
                    <div className="flex items-center gap-[0.375rem] flex-shrink-0">
                      {getActionBadge(s.action)}

                      {(s.targetStatus?.toLowerCase() === 'lover' || s.suggestedStatus === RelationshipStatus.Lover) && (
                        isLoverCheating ? (
                          <AppTooltip content={t('matchmaking.llm.cheatingTooltip')}>
                            <span className="px-[0.375rem] py-[0.125rem] rounded text-[0.625rem] font-bold uppercase tracking-wider bg-rose-950/60 text-rose-400 border border-rose-800/80">
                              {t('matchmaking.llm.cheatingBadge')}
                            </span>
                          </AppTooltip>
                        ) : (
                          <AppTooltip content={t('matchmaking.llm.allowedTooltip')}>
                            <span className="px-[0.375rem] py-[0.125rem] rounded text-[0.625rem] font-bold uppercase tracking-wider bg-emerald-950/60 text-emerald-400 border border-emerald-800/80">
                              {t('matchmaking.llm.allowedBadge')}
                            </span>
                          </AppTooltip>
                        )
                      )}

                      <div className="px-[0.5rem] py-[0.125rem] rounded-sm border text-[0.6875rem] font-bold flex items-center gap-[0.3125rem] text-accent-bright bg-accent-soft border-border-strong shrink-0">
                        <StatusIcon status={s.suggestedStatus} size="1.25rem" showTooltip={false} />
                        <span>{resolveTargetStatusLabel(s.targetStatus, s.suggestedStatus)}</span>
                      </div>
                    </div>
                  </div>

                  {/* Dual-POV Memories Section (SkyrimNet Integration) */}
                  {s.isGeneratingMemory ? (
                    <div className="flex items-center gap-[0.5rem] text-xs text-accent-bright bg-accent-soft p-[0.625rem] rounded-sm border border-border-strong">
                      <Bot className="w-[1.25em] h-[1.25em] animate-spin" />
                      <span>{t('matchmaking.llm.generatingMemories')}</span>
                    </div>
                  ) : s.dualMemories && s.dualMemories.length > 0 ? (
                    <div className="space-y-[0.375rem]">
                      <div className="flex items-center justify-between text-[0.6875rem] font-semibold text-accent-bright">
                        <span className="flex items-center gap-[0.25rem]">
                          <BookOpen className="w-[1em] h-[1em]" />
                          <span>{t('matchmaking.llm.dualPovTitle')}</span>
                        </span>
                        <button
                          type="button"
                          onClick={() => generateMatchMemories(s.actorAFormId || targetNpcId, s.formId, s.targetStatus || 'dating', s.action)}
                          className="text-[0.625rem] text-foreground-secondary hover:text-accent-bright flex items-center gap-[0.25rem] cursor-pointer transition-colors"
                        >
                          <Sparkles className="w-[0.75em] h-[0.75em]" />
                          <span>{t('matchmaking.llm.regenerateMemories')}</span>
                        </button>
                      </div>
                      <div className="cq-grid-2">
                        {s.dualMemories.map((mem, memIdx) => (
                          <div
                            key={memIdx}
                            className="bg-panel-inset p-[0.625rem] rounded border border-border-subtle flex flex-col justify-between gap-[0.375rem] text-xs"
                          >
                            <div>
                              <div className="flex items-center justify-between mb-[0.25rem] text-[0.6875rem]">
                                <span className="font-bold text-accent-bright flex items-center gap-[0.25rem]">
                                  <User className="w-[0.875em] h-[0.875em]" />
                                  <span>
                                    {t('matchmaking.llm.actorPov', {
                                      actor:
                                        mem.actor ||
                                        (memIdx === 0
                                          ? s.actorAName || targetProfile?.name || targetNpcId
                                          : candidateProfile?.name || candidateName),
                                    })}
                                  </span>
                                </span>
                                {mem.emotion && (
                                  <span className="px-[0.375rem] py-[0.0625rem] rounded bg-accent-soft text-accent-bright font-mono uppercase text-[0.625rem] border border-border-accent/40">
                                    {mem.emotion}
                                  </span>
                                )}
                              </div>
                              <p className="italic text-foreground-primary leading-relaxed text-[0.6875rem]">
                                "{mem.content}"
                              </p>
                            </div>
                            <div className="pt-[0.25rem] border-t border-border-divider/50 flex items-center justify-between text-[0.625rem] text-foreground-muted">
                              <span className="truncate max-w-[12rem]">
                                {mem.location || t('matchmaking.llm.defaultLocation')}
                              </span>
                              {mem.importance_score !== undefined && (
                                <span className="font-mono text-accent">
                                  {t('matchmaking.llm.memoryScore', {
                                    score: (mem.importance_score * 100).toFixed(0),
                                  })}
                                </span>
                              )}
                            </div>
                            {mem.tags && mem.tags.length > 0 && (
                              <div className="flex items-center gap-[0.25rem] flex-wrap mt-[0.125rem]">
                                {mem.tags.slice(0, 5).map((tagText, ti) => (
                                  <span key={ti} className="text-[0.5625rem] px-[0.25rem] py-[0.03125rem] rounded bg-panel text-foreground-muted font-mono border border-border-subtle/50">
                                    #{tagText.replace(/^#/, '')}
                                  </span>
                                ))}
                              </div>
                            )}
                          </div>
                        ))}
                      </div>
                    </div>
                  ) : (
                    <div className="flex items-center justify-between text-xs bg-panel-inset p-[0.5rem] rounded border border-border-subtle">
                      <span className="text-foreground-muted flex items-center gap-[0.375rem]">
                        <BookOpen className="w-[1em] h-[1em] text-foreground-secondary" />
                        <span>{t('matchmaking.llm.noMemoriesYet')}</span>
                      </span>
                      <button
                        type="button"
                        onClick={() => generateMatchMemories(s.actorAFormId || targetNpcId, s.formId, s.targetStatus || 'dating', s.action)}
                        className="px-[0.625rem] py-[0.25rem] bg-accent-soft hover:bg-accent/20 text-accent-bright border border-border-accent font-semibold rounded transition-colors cursor-pointer flex items-center gap-[0.375rem] text-xs shadow-sm"
                      >
                        <Sparkles className="w-[0.875em] h-[0.875em]" />
                        <span>{t('matchmaking.llm.generateMemories')}</span>
                      </button>
                    </div>
                  )}

                  {/* Bottom Row: Synergy Tags, Status Selector & Assign Action */}
                  <div className="flex items-center justify-between pt-[0.375rem] border-t border-border-divider text-xs gap-[0.5rem] flex-wrap">
                    {/* Tags */}
                    <div className="flex items-center gap-[0.375rem] flex-wrap min-w-0">
                      {tags.map((tag, i) => (
                        <span
                          key={i}
                          className="px-[0.375rem] py-[0.125rem] rounded bg-accent-soft text-accent-bright text-[0.6875rem] font-medium"
                        >
                          {tag}
                        </span>
                      ))}
                    </div>

                    {/* Status Selector & Direct Assign */}
                    <div className="flex items-center gap-[0.5rem] flex-shrink-0 ml-auto">
                      <span className="text-foreground-muted text-[0.6875rem]">
                        {t('matchmaking.llm.statusLabel')}
                      </span>
                      <div className="min-w-[8.5rem] w-auto">
                        <SelectInput
                          value={s.suggestedStatus}
                          options={suggestionOptions}
                          onChange={(val) => updateAiSuggestionStatus(s.formId, parseInt(val))}
                          className="w-full text-xs"
                        />
                      </div>
                      <AppTooltip content={!canApply ? currentStatusOpt?.tooltip : undefined}>
                        <span className="inline-flex">
                          <button
                            onClick={() => {
                              const primaryActor = s.actorAFormId || targetNpcId
                              if (!primaryActor || !canApply) return
                              if (s.action === 'open') {
                                setPairIsOpen(primaryActor, s.formId, true, true)
                              } else if (s.action === 'close') {
                                setPairIsOpen(primaryActor, s.formId, false, true)
                              } else if (s.action === 'breakup') {
                                removeRelationship(primaryActor, s.formId, true)
                              } else {
                                assignRelationshipStatus(primaryActor, s.formId, s.suggestedStatus, s.dualMemories, true)
                              }
                            }}
                            disabled={!canApply}
                            className={`px-[0.625rem] py-[0.25rem] rounded font-semibold text-xs transition-colors flex items-center gap-[0.25rem] whitespace-nowrap ${canApply
                                ? 'bg-accent-soft hover:bg-accent/20 text-accent-bright border border-border-accent cursor-pointer'
                                : 'bg-panel-inset text-foreground-disabled border border-border-subtle cursor-not-allowed opacity-50'
                              }`}
                          >
                            <span>{t('matchmaking.llm.applyMatch')}</span>
                          </button>
                        </span>
                      </AppTooltip>
                    </div>
                  </div>
                </div>
              )
            })}
          </div>
        )}
      </div>
  )

  if (isNarrow) {
    return (
      <div className="flex flex-col h-full min-h-0 gap-[0.625rem] select-none font-ui overflow-hidden">
        <div className="grid grid-cols-2 gap-[0.375rem] shrink-0">
          <button
            type="button"
            onClick={() => setNarrowPane('setup')}
            className={`px-[0.625rem] py-[0.4375rem] rounded-sm border text-xs font-semibold inline-flex items-center justify-center gap-[0.375rem] cursor-pointer transition-colors ${
              narrowPane === 'setup'
                ? 'bg-accent-soft text-accent-bright border-border-strong shadow-glow'
                : 'bg-panel text-foreground-secondary border-border-divider hover:border-border-accent'
            }`}
          >
            <Bot className="w-[0.95em] h-[0.95em]" />
            <span className="truncate">{t('matchmaking.llm.setupTitle')}</span>
          </button>
          <button
            type="button"
            onClick={() => setNarrowPane('results')}
            className={`px-[0.625rem] py-[0.4375rem] rounded-sm border text-xs font-semibold inline-flex items-center justify-center gap-[0.375rem] cursor-pointer transition-colors ${
              narrowPane === 'results'
                ? 'bg-accent-soft text-accent-bright border-border-strong shadow-glow'
                : 'bg-panel text-foreground-secondary border-border-divider hover:border-border-accent'
            }`}
          >
            <HeartHandshake className="w-[0.95em] h-[0.95em]" />
            <span className="truncate">
              {t('matchmaking.llm.recommendationsTitle')}
              {(isFamilyScan ? familySuggestions.length : aiSuggestions.length) > 0
                ? ` (${isFamilyScan ? familySuggestions.length : aiSuggestions.length})`
                : ''}
            </span>
          </button>
        </div>

        <div className="flex-1 min-h-0 overflow-hidden">
          {showSetup ? setupPane : resultsPane}
        </div>
      </div>
    )
  }

  return (
    <div className="cq-master-detail w-full select-none font-ui">
      {showSetup && setupPane}
      {showResults && resultsPane}
    </div>
  )
}
