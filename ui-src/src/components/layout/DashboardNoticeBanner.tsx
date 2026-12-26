import React, { useEffect } from 'react'
import { AlertCircle, Eye, EyeOff, X } from 'lucide-react'
import { useDashboardNoticeStore } from '@/store/useDashboardNoticeStore'
import { useMarasStore } from '@/store/useMarasStore'
import { AppTooltip } from '@/components/shared/AppTooltip'
import { useTranslation } from '@/i18n'

export const DashboardNoticeBanner: React.FC = () => {
  const { t } = useTranslation()
  const notice = useDashboardNoticeStore((s) => s.notice)
  const dismissNotice = useDashboardNoticeStore((s) => s.dismissNotice)
  const revealSecretsInUI = useMarasStore((s) => Boolean(s.settings.revealSecretsInUI))
  const updateSetting = useMarasStore((s) => s.updateSetting)

  useEffect(() => {
    return () => {
      useDashboardNoticeStore.getState().dismissNotice()
    }
  }, [])

  if (!notice) {
    return null
  }

  const isError = notice.tone === 'error'
  const showRevealBtn = Boolean(notice.showRevealSecretsAction && !revealSecretsInUI)

  const handleRevealSecrets = () => {
    updateSetting('revealSecretsInUI', true)
    dismissNotice()
  }

  return (
    <div className="shrink-0 px-[1.25rem] pt-[0.5rem]">
      <div
        role={isError ? 'alert' : 'status'}
        className={`rounded-sm border px-[0.75rem] py-[0.5rem] text-foreground-primary ${
          isError
            ? 'border-status-danger bg-status-danger-soft'
            : 'border-border-accent bg-accent-soft'
        }`}
      >
        <div className="flex items-center justify-between gap-[0.75rem]">
          <div className="flex items-center gap-[0.5rem] min-w-0">
            {isError ? (
              <AlertCircle className="h-[1em] w-[1em] shrink-0 text-status-danger" />
            ) : (
              <EyeOff className="h-[1em] w-[1em] shrink-0 text-accent-bright" />
            )}
            <div className="min-w-0 text-[0.8125rem] leading-snug">
              <span
                className={`font-semibold ${
                  isError ? 'text-status-danger' : 'text-accent-bright'
                }`}
              >
                {notice.title}
              </span>
              <span className="text-foreground-secondary"> — </span>
              <span className="text-foreground-primary">{notice.message}</span>
            </div>
          </div>

          <div className="flex items-center gap-[0.375rem] shrink-0">
            {showRevealBtn && (
              <button
                type="button"
                onClick={handleRevealSecrets}
                className="inline-flex items-center gap-[0.25rem] rounded-sm border border-border-accent bg-panel px-[0.5rem] py-[0.1875rem] text-[0.75rem] font-semibold text-accent-bright hover:bg-panel-raised transition-opacity cursor-pointer"
              >
                <Eye className="h-[0.875em] w-[0.875em]" />
                <span>{t('bridge.revealSecretsAction')}</span>
              </button>
            )}

            <AppTooltip content={t('bridge.dismissNoticeTooltip')}>
              <button
                type="button"
                aria-label={t('bridge.dismissNoticeTooltip')}
                onClick={dismissNotice}
                className="inline-flex items-center justify-center rounded-sm p-[0.25rem] text-foreground-secondary hover:text-foreground-primary transition-opacity cursor-pointer"
              >
                <X className="h-[0.95em] w-[0.95em]" />
              </button>
            </AppTooltip>
          </div>
        </div>
      </div>
    </div>
  )
}
