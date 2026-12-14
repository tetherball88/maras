import React, { useState } from 'react'
import { AlertTriangle, ChevronDown, ChevronUp, X } from 'lucide-react'
import { useMarasStore } from '@/store/useMarasStore'
import { AppTooltip } from '@/components/shared/AppTooltip'
import { useTranslation } from '@/i18n'

const LEGACY_FERTILITY_WARNING_ID = 'legacy_fertility_mode'

export const IntegrationWarningsBanner: React.FC = () => {
  const { t, tp } = useTranslation()
  const integrationWarnings = useMarasStore((s) => s.integrationWarnings)
  const hasLegacyFertilityMode = useMarasStore(
    (s) => Boolean(s.settings.hasLegacyFertilityMode) && !s.settings.hasFmr,
  )
  const dismissedIds = useMarasStore((s) => s.dismissedIntegrationWarningIds)
  const dismissWarning = useMarasStore((s) => s.dismissIntegrationWarning)
  const [expandedId, setExpandedId] = useState<string | null>(null)

  const visibleWarnings = integrationWarnings.filter(
    (w) => w.details.length > 0 && !dismissedIds.includes(w.id),
  )
  const showLegacyFertilityWarning =
    hasLegacyFertilityMode && !dismissedIds.includes(LEGACY_FERTILITY_WARNING_ID)

  if (visibleWarnings.length === 0 && !showLegacyFertilityWarning) {
    return null
  }

  const isLegacyExpanded = expandedId === LEGACY_FERTILITY_WARNING_ID

  return (
    <div className="shrink-0 px-[1.25rem] pt-[0.5rem] flex flex-col gap-[0.375rem]">
      {showLegacyFertilityWarning && (
        <div className="rounded-sm border border-status-warning bg-status-warning-soft px-[0.75rem] py-[0.5rem] text-foreground-primary">
          <div className="flex items-center justify-between gap-[0.75rem]">
            <div className="flex items-center gap-[0.5rem] min-w-0">
              <AlertTriangle className="h-[1em] w-[1em] shrink-0 text-status-warning" />
              <div className="min-w-0 text-[0.8125rem] leading-snug">
                <span className="font-semibold text-status-warning">
                  {t('integrationWarnings.legacyFertilityTitle')}
                </span>
                <span className="text-foreground-secondary"> — </span>
                <span className="text-foreground-secondary">
                  {t('integrationWarnings.legacyFertilitySubtitle')}
                </span>
              </div>
            </div>

            <div className="flex items-center gap-[0.375rem] shrink-0">
              <button
                type="button"
                onClick={() =>
                  setExpandedId(isLegacyExpanded ? null : LEGACY_FERTILITY_WARNING_ID)
                }
                className="inline-flex items-center gap-[0.25rem] rounded-sm border border-border-strong bg-panel px-[0.5rem] py-[0.1875rem] text-[0.75rem] text-foreground-primary hover:border-border-accent transition-opacity cursor-pointer"
              >
                <span>
                  {isLegacyExpanded
                    ? t('integrationWarnings.hideDetails')
                    : t('integrationWarnings.showDetails')}
                </span>
                {isLegacyExpanded ? (
                  <ChevronUp className="h-[0.875em] w-[0.875em]" />
                ) : (
                  <ChevronDown className="h-[0.875em] w-[0.875em]" />
                )}
              </button>

              <AppTooltip content={t('integrationWarnings.dismissTooltip')}>
                <button
                  type="button"
                  aria-label={t('integrationWarnings.dismissTooltip')}
                  onClick={() => dismissWarning(LEGACY_FERTILITY_WARNING_ID)}
                  className="inline-flex items-center justify-center rounded-sm p-[0.25rem] text-foreground-secondary hover:text-foreground-primary transition-opacity cursor-pointer"
                >
                  <X className="h-[0.95em] w-[0.95em]" />
                </button>
              </AppTooltip>
            </div>
          </div>

          {isLegacyExpanded && (
            <div className="mt-[0.5rem] border-t border-border-divider pt-[0.5rem] text-[0.75rem] text-foreground-primary leading-relaxed">
              {t('integrationWarnings.legacyFertilityDetails')}
            </div>
          )}
        </div>
      )}
      {visibleWarnings.map((warn) => {
        const isExpanded = expandedId === warn.id
        const issueCount = warn.details.length
        return (
          <div
            key={warn.id}
            className="rounded-sm border border-status-warning bg-status-warning-soft px-[0.75rem] py-[0.5rem] text-foreground-primary"
          >
            <div className="flex items-center justify-between gap-[0.75rem]">
              <div className="flex items-center gap-[0.5rem] min-w-0">
                <AlertTriangle className="h-[1em] w-[1em] shrink-0 text-status-warning" />
                <div className="min-w-0 text-[0.8125rem] leading-snug">
                  <span className="font-semibold text-status-warning">
                    {t('integrationWarnings.title', { mod: warn.modName })}
                  </span>
                  <span className="text-foreground-secondary"> — </span>
                  <span className="text-foreground-secondary">
                    {tp('integrationWarnings.subtitle', issueCount, { count: issueCount })}
                  </span>
                </div>
              </div>

              <div className="flex items-center gap-[0.375rem] shrink-0">
                <button
                  type="button"
                  onClick={() => setExpandedId(isExpanded ? null : warn.id)}
                  className="inline-flex items-center gap-[0.25rem] rounded-sm border border-border-strong bg-panel px-[0.5rem] py-[0.1875rem] text-[0.75rem] text-foreground-primary hover:border-border-accent transition-opacity cursor-pointer"
                >
                  <span>
                    {isExpanded
                      ? t('integrationWarnings.hideDetails')
                      : t('integrationWarnings.showDetails')}
                  </span>
                  {isExpanded ? (
                    <ChevronUp className="h-[0.875em] w-[0.875em]" />
                  ) : (
                    <ChevronDown className="h-[0.875em] w-[0.875em]" />
                  )}
                </button>

                <AppTooltip content={t('integrationWarnings.dismissTooltip')}>
                  <button
                    type="button"
                    aria-label={t('integrationWarnings.dismissTooltip')}
                    onClick={() => dismissWarning(warn.id)}
                    className="inline-flex items-center justify-center rounded-sm p-[0.25rem] text-foreground-secondary hover:text-foreground-primary transition-opacity cursor-pointer"
                  >
                    <X className="h-[0.95em] w-[0.95em]" />
                  </button>
                </AppTooltip>
              </div>
            </div>

            {isExpanded && (
              <div className="mt-[0.5rem] border-t border-border-divider pt-[0.5rem] text-[0.75rem] text-foreground-secondary space-y-[0.25rem]">
                <ul className="list-disc pl-[1.125rem] space-y-[0.1875rem]">
                  {warn.details.map((detail, idx) => (
                    <li key={`${warn.id}-${idx}`} className="text-foreground-primary">
                      {detail}
                    </li>
                  ))}
                </ul>
                <p className="pt-[0.25rem] text-foreground-muted">
                  {t('integrationWarnings.logHint')}
                </p>
              </div>
            )}
          </div>
        )
      })}
    </div>
  )
}
