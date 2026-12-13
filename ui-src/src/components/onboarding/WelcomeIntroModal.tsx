import React, { useState } from 'react'
import {
  Sparkles,
  Keyboard,
  HeartHandshake,
  Home,
  EyeOff,
  AlertTriangle,
  Bot,
  Clapperboard,
  Info,
} from 'lucide-react'
import { CustomModalTemplateProps, registerModalTemplate } from '@/components/modals/modalRegistry'
import { Button } from '@/components/ui/button'
import { Checkbox } from '@/components/ui/checkbox'
import { formatHotkeyTokens } from '@/utils/keys'
import { useTranslation } from '@/i18n'

export const WelcomeIntroModal: React.FC<CustomModalTemplateProps> = ({ modal, onSubmit }) => {
  const { t } = useTranslation()
  const data = modal.customData || {}

  const hotkeyTokens = formatHotkeyTokens(
    typeof data.toggleUIKey === 'number' ? data.toggleUIKey : 0x30,
    Boolean(data.toggleUIModCtrl),
    Boolean(data.toggleUIModShift),
    data.toggleUIModAlt !== undefined ? Boolean(data.toggleUIModAlt) : true,
  )
  const hasSkyrimNet = Boolean(data.hasSkyrimNet)
  const hasFmr = Boolean(data.hasFmr)
  const hasLegacyFertilityMode = Boolean(data.hasLegacyFertilityMode)
  const hasBeeingFemale = Boolean(data.hasBeeingFemale)
  const hasFertilityMod = hasFmr || hasBeeingFemale
  const hasOStim = Boolean(data.hasOStim)
  const hasSexLab = Boolean(data.hasSexLab)
  const hasAdultFramework = hasOStim || hasSexLab

  const [suppressOnNewSaves, setSuppressOnNewSaves] = useState<boolean>(
    Boolean(data.suppressIntroDefault),
  )

  const fertilityModNames = [
    hasFmr ? 'Fertility Mode Reloaded' : null,
    hasBeeingFemale ? 'Beeing Female NG' : null,
  ]
    .filter(Boolean)
    .join(' & ')

  const adultFrameworkNames = [
    hasOStim ? 'OStim' : null,
    hasSexLab ? 'SexLab' : null,
  ]
    .filter(Boolean)
    .join(' & ')

  const handleSubmit = (buttonId: string, buttonIndex: number) => {
    onSubmit(buttonId, buttonIndex, {
      suppressIntroOnNewSaves: suppressOnNewSaves,
    })
  }

  return (
    <div className="flex flex-col max-h-[86vh] overflow-hidden">
      {/* Header */}
      <div className="px-[1.25rem] py-[1rem] border-b border-border-divider bg-panel flex items-center gap-[0.875rem] shrink-0">
        <div className="p-[0.625rem] rounded-full border bg-accent-soft text-accent-bright border-border-accent shrink-0 shadow-glow">
          <Sparkles className="w-[1.375em] h-[1.375em]" />
        </div>
        <div className="min-w-0 flex-1">
          <h2 className="text-lg font-bold tracking-wide text-accent-bright leading-tight">
            {t('onboarding.welcome.title')}
          </h2>
          <p className="text-xs text-foreground-secondary mt-[0.125rem]">
            {t('onboarding.welcome.subtitle')}
          </p>
        </div>
      </div>

      {/* Scrollable Body */}
      <div className="p-[1.25rem] overflow-y-auto space-y-[0.875rem] flex-1 min-h-0">
        {/* Hotkey & No-MCM Callout */}
        <div className="p-[0.875rem] rounded-md border border-border-accent bg-accent-faint flex items-center justify-between gap-[1rem]">
          <div className="flex items-start gap-[0.625rem] min-w-0">
            <Keyboard className="w-[1.125em] h-[1.125em] text-accent-bright shrink-0 mt-[0.125rem]" />
            <div className="min-w-0">
              <div className="text-sm font-semibold text-foreground-primary">
                {t('onboarding.welcome.hotkeyTitle')}
              </div>
              <p className="text-xs text-foreground-secondary mt-[0.125rem] leading-relaxed">
                {t('onboarding.welcome.noMcmNote')}
              </p>
            </div>
          </div>
          <div className="flex items-center gap-[0.25rem] shrink-0">
            {hotkeyTokens.map((tok, idx) => (
              <React.Fragment key={`${tok}-${idx}`}>
                {idx > 0 && <span className="text-xs text-foreground-muted font-bold">+</span>}
                <kbd className="px-[0.5rem] py-[0.25rem] rounded border border-border-accent bg-panel-raised text-xs font-bold text-accent-bright shadow-raised">
                  {tok}
                </kbd>
              </React.Fragment>
            ))}
          </div>
        </div>

        {/* Core Capabilities */}
        <div className="grid grid-cols-1 gap-[0.5rem]">
          <div className="p-[0.75rem] rounded-md border border-border-subtle bg-panel-inset flex items-start gap-[0.625rem]">
            <HeartHandshake className="w-[1.125em] h-[1.125em] text-accent shrink-0 mt-[0.125rem]" />
            <div>
              <div className="text-xs font-semibold text-foreground-primary">
                {t('onboarding.welcome.featureRomanceTitle')}
              </div>
              <p className="text-xs text-foreground-secondary mt-[0.125rem] leading-relaxed">
                {hasSkyrimNet
                  ? t('onboarding.welcome.featureRomanceDescSkyrimNet')
                  : t('onboarding.welcome.featureRomanceDesc')}
              </p>
            </div>
          </div>

          <div className="p-[0.75rem] rounded-md border border-border-subtle bg-panel-inset flex items-start gap-[0.625rem]">
            <Home className="w-[1.125em] h-[1.125em] text-accent shrink-0 mt-[0.125rem]" />
            <div>
              <div className="text-xs font-semibold text-foreground-primary">
                {t('onboarding.welcome.featureHouseholdTitle')}
              </div>
              <p className="text-xs text-foreground-secondary mt-[0.125rem] leading-relaxed">
                {t('onboarding.welcome.featureHouseholdDesc')}
              </p>
            </div>
          </div>

          <div className="p-[0.75rem] rounded-md border border-border-subtle bg-panel-inset flex items-start gap-[0.625rem]">
            <EyeOff className="w-[1.125em] h-[1.125em] text-accent shrink-0 mt-[0.125rem]" />
            <div>
              <div className="text-xs font-semibold text-foreground-primary">
                {t('onboarding.welcome.featureIntrigueTitle')}
              </div>
              <p className="text-xs text-foreground-secondary mt-[0.125rem] leading-relaxed">
                {t('onboarding.welcome.featureIntrigueDesc')}
              </p>
            </div>
          </div>
        </div>

        {/* Conditional Fertility Mod Warning */}
        {hasFertilityMod && (
          <div className="p-[0.875rem] rounded-md border border-status-warning bg-status-warning-soft flex items-start gap-[0.625rem]">
            <AlertTriangle className="w-[1.125em] h-[1.125em] text-status-warning shrink-0 mt-[0.125rem]" />
            <div className="space-y-[0.25rem]">
              <div className="text-xs font-bold text-status-warning">
                {t('onboarding.welcome.fertilityWarningTitle', { mods: fertilityModNames })}
              </div>
              <p className="text-xs text-foreground-primary leading-relaxed">
                {t('onboarding.welcome.fertilityWarningDesc')}
              </p>
              <p className="text-xs text-foreground-secondary leading-relaxed">
                {t('onboarding.welcome.fertilityVersionNote')}
              </p>
            </div>
          </div>
        )}

        {/* Conditional Legacy Fertility Mode v3 Unsupported Warning */}
        {hasLegacyFertilityMode && !hasFmr && (
          <div className="p-[0.875rem] rounded-md border border-status-warning bg-status-warning-soft flex items-start gap-[0.625rem]">
            <AlertTriangle className="w-[1.125em] h-[1.125em] text-status-warning shrink-0 mt-[0.125rem]" />
            <div className="space-y-[0.25rem]">
              <div className="text-xs font-bold text-status-warning">
                {t('onboarding.welcome.legacyFertilityWarningTitle')}
              </div>
              <p className="text-xs text-foreground-primary leading-relaxed">
                {t('onboarding.welcome.legacyFertilityWarningDesc')}
              </p>
            </div>
          </div>
        )}

        {/* Conditional OStim / SexLab Info */}
        {hasAdultFramework && (
          <div className="p-[0.75rem] rounded-md border border-border-accent bg-accent-faint flex items-start gap-[0.625rem]">
            <Clapperboard className="w-[1.125em] h-[1.125em] text-accent-bright shrink-0 mt-[0.125rem]" />
            <div>
              <div className="text-xs font-semibold text-accent-bright">
                {t('onboarding.welcome.adultFrameworkDetectedTitle', { mods: adultFrameworkNames })}
              </div>
              <p className="text-xs text-foreground-secondary mt-[0.125rem] leading-relaxed">
                {t('onboarding.welcome.adultFrameworkDetectedDesc')}
              </p>
            </div>
          </div>
        )}

        {/* Conditional SkyrimNet Info */}
        {hasSkyrimNet && (
          <div className="p-[0.75rem] rounded-md border border-border-accent bg-accent-faint flex items-start gap-[0.625rem]">
            <Bot className="w-[1.125em] h-[1.125em] text-accent-bright shrink-0 mt-[0.125rem]" />
            <div>
              <div className="text-xs font-semibold text-accent-bright">
                {t('onboarding.welcome.skyrimNetDetectedTitle')}
              </div>
              <p className="text-xs text-foreground-secondary mt-[0.125rem] leading-relaxed">
                {t('onboarding.welcome.skyrimNetDetectedDesc')}
              </p>
            </div>
          </div>
        )}

        {/* Stay at Home & Guide Tip */}
        <div className="p-[0.75rem] rounded-md border border-border-divider bg-panel flex items-start gap-[0.625rem]">
          <Info className="w-[1em] h-[1em] text-accent shrink-0 mt-[0.125rem]" />
          <p className="text-xs text-foreground-secondary leading-relaxed">
            {t('onboarding.welcome.stayAtHomeTip')}
          </p>
        </div>
      </div>

      {/* Footer */}
      <div className="px-[1.25rem] py-[0.875rem] border-t border-border-divider bg-panel flex items-center justify-between gap-[1rem] shrink-0 flex-wrap">
        <label className="flex items-center gap-[0.5rem] cursor-pointer text-xs text-foreground-secondary hover:text-foreground-primary transition-colors">
          <Checkbox
            checked={suppressOnNewSaves}
            onCheckedChange={(checked) => setSuppressOnNewSaves(Boolean(checked))}
          />
          <span>{t('onboarding.welcome.dontShowNewSaves')}</span>
        </label>

        <div className="flex items-center gap-[0.5rem]">
          <Button
            variant="secondary"
            size="sm"
            data-modal-footer-btn="true"
            onClick={() => handleSubmit('got_it', 1)}
          >
            {t('onboarding.welcome.gotItBtn')}
          </Button>
          <Button
            variant="default"
            size="sm"
            data-modal-footer-btn="true"
            onClick={() => handleSubmit('open_dashboard_tour', 0)}
          >
            {t('onboarding.welcome.openDashboardTourBtn')}
          </Button>
        </div>
      </div>
    </div>
  )
}

registerModalTemplate('maras_welcome', WelcomeIntroModal)
