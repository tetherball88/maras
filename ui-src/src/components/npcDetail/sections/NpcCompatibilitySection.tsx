import React from 'react'
import { useTranslation } from '../../../i18n'
import { useMarasStore } from '../../../store/useMarasStore'
import { useCompatibilityStore } from '../../../store/useCompatibilityStore'
import { CompatibilityFlagSource, CompatibilityTriState, ResolvedCompatibilityFlag } from '../../../types'
import { SectionCard } from '../../shared/SectionCard'
import { ToggleSwitch } from '../../shared/ToggleSwitch'
import { Badge } from '../../ui/badge'
import { Button } from '../../ui/button'
import { Puzzle, RotateCcw, ScrollText, CheckCircle2, Clock } from 'lucide-react'

interface NpcCompatibilitySectionProps {
  npcId: string
  className?: string
}

function nextTriState(flag: ResolvedCompatibilityFlag, desired: boolean): CompatibilityTriState {
  if (desired === flag.baseline) return 'inherit'
  return desired ? 'on' : 'off'
}

function formatSourceLabel(
  source: CompatibilityFlagSource,
  t: (key: string, params?: Record<string, any>, fallback?: string) => string,
): string | null {
  switch (source) {
    case 'user':
      return t('settings.compatibility.sourceUser')
    case 'patch':
      return t('settings.compatibility.sourcePatch')
    case 'spid':
      return t('settings.compatibility.sourceSpid')
    case 'auto_dialogue_expansion':
      return t('settings.compatibility.sourceAutoExpansion')
    case 'auto_custom_voice':
      return t('settings.compatibility.sourceAutoCustomVoice')
    default:
      return null
  }
}

export const NpcCompatibilitySection: React.FC<NpcCompatibilitySectionProps> = ({
  npcId,
  className = '',
}) => {
  const { t } = useTranslation()
  const npc = useMarasStore((s) => s.npcProfiles.get(npcId))
  const setNpcFlag = useCompatibilityStore((s) => s.setNpcFlag)
  const resetNpcOverrides = useCompatibilityStore((s) => s.resetNpcOverrides)
  const syncQuestEventNow = useCompatibilityStore((s) => s.syncQuestEventNow)

  const compat = npc?.compatibility
  if (!compat) {
    return null
  }

  const hasUserOverride =
    compat.flags.ignoreInitialDialogue.userOverride !== 'inherit' ||
    compat.flags.ignoreProposal.userOverride !== 'inherit' ||
    compat.flags.useNpcVoiceInMisc.userOverride !== 'inherit'

  const initSource = formatSourceLabel(compat.flags.ignoreInitialDialogue.source, t)
  const proposalSource = formatSourceLabel(compat.flags.ignoreProposal.source, t)
  const voiceSource = formatSourceLabel(compat.flags.useNpcVoiceInMisc.source, t)

  return (
    <SectionCard
      title={t('npcDetail.compatibility.title')}
      icon={Puzzle}
      className={className}
      actionSlot={
        hasUserOverride ? (
          <Button
            variant="ghost"
            size="sm"
            onClick={() => resetNpcOverrides(npcId)}
            className="h-[1.5rem] px-[0.5rem] text-[0.6875rem] text-foreground-muted hover:text-foreground-primary"
          >
            <RotateCcw className="w-[0.875em] h-[0.875em] mr-[0.25rem]" />
            {t('settings.compatibility.resetBtn')}
          </Button>
        ) : undefined
      }
    >
      <div className="space-y-[0.625rem]">
        {/* Origin Plugin & Voice Metadata */}
        <div className="flex flex-wrap items-center gap-[0.375rem]">
          {compat.originPlugin && (
            <Badge variant="secondary" className="text-[0.6875rem] px-[0.45rem] py-0">
              {t('npcDetail.compatibility.pluginLabel', { plugin: compat.originPlugin })}
            </Badge>
          )}
          {compat.voiceTypeEditorId && (
            <Badge
              variant={compat.isCustomVoice ? 'default' : 'outline'}
              className="text-[0.6875rem] px-[0.45rem] py-0 font-mono"
            >
              {compat.voiceTypeEditorId}
            </Badge>
          )}
          {compat.hasDialogueExpansion && (
            <Badge variant="default" className="text-[0.6875rem] px-[0.45rem] py-0">
              {t('settings.compatibility.expansionBadge', {
                plugin: compat.dialogueExpansionPlugin,
                count: compat.dialogueExpansionLineCount,
              })}
            </Badge>
          )}
          {compat.patchSourceFile && (
            <Badge variant="success" className="text-[0.6875rem] px-[0.45rem] py-0">
              {compat.patchSourceFile}
            </Badge>
          )}
        </div>

        {/* Live Compatibility Toggles */}
        <div className="cq-grid-3">
          <div className="flex items-center justify-between gap-[0.5rem] p-[0.5rem] rounded bg-panel-inset border border-border-subtle">
            <div className="min-w-0">
              <div className="text-[0.6875rem] font-medium text-foreground-primary">
                {t('settings.compatibility.flagIgnoreInitialShort')}
              </div>
              <div className="text-[0.625rem] text-foreground-muted">
                {initSource || t('npcDetail.compatibility.flagIgnoreInitialHint')}
              </div>
            </div>
            <ToggleSwitch
              checked={compat.flags.ignoreInitialDialogue.effective}
              onChange={(val) =>
                setNpcFlag(npcId, 'ignoreInitialDialogue', nextTriState(compat.flags.ignoreInitialDialogue, val))
              }
            />
          </div>

          {!compat.ignoreProposalHiddenByMarriage && (
            <div className="flex items-center justify-between gap-[0.5rem] p-[0.5rem] rounded bg-panel-inset border border-border-subtle">
              <div className="min-w-0">
                <div className="text-[0.6875rem] font-medium text-foreground-primary">
                  {t('settings.compatibility.flagIgnoreProposalShort')}
                </div>
                <div className="text-[0.625rem] text-foreground-muted">
                  {proposalSource || t('npcDetail.compatibility.flagIgnoreProposalHint')}
                </div>
              </div>
              <ToggleSwitch
                checked={compat.flags.ignoreProposal.effective}
                onChange={(val) =>
                  setNpcFlag(npcId, 'ignoreProposal', nextTriState(compat.flags.ignoreProposal, val))
                }
              />
            </div>
          )}

          <div className="flex items-center justify-between gap-[0.5rem] p-[0.5rem] rounded bg-panel-inset border border-border-subtle">
            <div className="min-w-0">
              <div className="text-[0.6875rem] font-medium text-foreground-primary">
                {t('settings.compatibility.flagUseCustomVoiceShort')}
              </div>
              <div className="text-[0.625rem] text-foreground-muted">
                {voiceSource || t('npcDetail.compatibility.flagUseCustomVoiceHint')}
              </div>
            </div>
            <ToggleSwitch
              checked={compat.flags.useNpcVoiceInMisc.effective}
              onChange={(val) =>
                setNpcFlag(npcId, 'useNpcVoiceInMisc', nextTriState(compat.flags.useNpcVoiceInMisc, val))
              }
            />
          </div>
        </div>

        {/* Active Quest Event Hooks for This NPC */}
        {compat.questHooks && compat.questHooks.length > 0 && (
          <div className="pt-[0.375rem] border-t border-border-divider space-y-[0.375rem]">
            <div className="flex items-center gap-[0.375rem] text-[0.6875rem] font-semibold text-foreground-secondary">
              <ScrollText className="w-[0.95em] h-[0.95em] text-accent" />
              <span>{t('npcDetail.compatibility.questHooksTitle')}</span>
            </div>
            {compat.questHooks.map((hook) => (
              <div
                key={hook.ruleKey}
                className="p-[0.5rem] rounded bg-panel-inset border border-border-subtle space-y-[0.25rem]"
              >
                <div className="flex flex-wrap items-center justify-between gap-[0.375rem]">
                  <span className="text-[0.6875rem] font-semibold text-foreground-primary">
                    {hook.questName || hook.comment || hook.questFormId} ({hook.pluginName})
                  </span>
                  <Badge variant="outline" className="text-[0.625rem] px-[0.375rem] py-0 font-mono">
                    {t('settings.compatibility.currentStageBadge', { stage: hook.currentStage })}
                  </Badge>
                </div>
                {hook.triggers.map((tr, idx) => {
                  const anyCanSync = tr.commands.some((c) => c.canSyncNow)
                  const allSynced = tr.commands.length > 0 && tr.commands.every((c) => c.isSynced)
                  return (
                    <div
                      key={`${hook.ruleKey}-${tr.triggerType}-${tr.stage ?? idx}`}
                      className="flex flex-wrap items-center justify-between gap-[0.375rem] text-[0.6875rem]"
                    >
                      <span className="text-foreground-muted">
                        {tr.triggerType === 'stage'
                          ? t('settings.compatibility.triggerStage', { stage: tr.stage ?? 0 })
                          : tr.triggerType === 'start'
                            ? t('settings.compatibility.triggerStart')
                            : tr.triggerType === 'stop'
                              ? t('settings.compatibility.triggerStop')
                              : (tr.triggerLabel ?? tr.triggerType)}{' '}
                        -&gt; {tr.commands.map((c) => c.argument).join(', ')}
                      </span>
                      <div className="flex items-center gap-[0.375rem]">
                        {allSynced ? (
                          <Badge variant="success" className="text-[0.625rem] px-[0.375rem] py-0 gap-[0.2rem]">
                            <CheckCircle2 className="w-[0.875em] h-[0.875em]" />
                            {t('settings.compatibility.statusSynced')}
                          </Badge>
                        ) : tr.stageDone && anyCanSync && tr.stage !== undefined ? (
                          <Button
                            variant="secondary"
                            size="sm"
                            onClick={() => syncQuestEventNow(hook.questFormId, tr.stage!)}
                            className="h-[1.375rem] px-[0.5rem] text-[0.625rem]"
                          >
                            {t('settings.compatibility.syncNowBtn')}
                          </Button>
                        ) : (
                          <Badge variant="secondary" className="text-[0.625rem] px-[0.375rem] py-0 gap-[0.2rem]">
                            <Clock className="w-[0.875em] h-[0.875em]" />
                            {t('settings.compatibility.statusWaiting')}
                          </Badge>
                        )}
                      </div>
                    </div>
                  )
                })}
              </div>
            ))}
          </div>
        )}
      </div>
    </SectionCard>
  )
}
