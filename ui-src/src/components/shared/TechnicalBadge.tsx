import React from 'react'
import { useUiPrefsStore } from '@/store/useUiPrefsStore'
import { cn } from '@/lib/utils'

interface TechnicalBadgeProps {
  formId?: string
  pluginName?: string
  forceShow?: boolean
  className?: string
}

export const TechnicalBadge: React.FC<TechnicalBadgeProps> = ({
  formId,
  pluginName,
  forceShow = false,
  className,
}) => {
  const showTechnicalIds = useUiPrefsStore((s) => s.showTechnicalIds)
  if (!forceShow && !showTechnicalIds) return null
  if (!formId && !pluginName) return null

  return (
    <span
      className={cn(
        'inline-flex items-center gap-[0.25rem] font-mono text-[0.65rem] text-foreground-muted bg-panel-inset px-[0.375rem] py-[0.0625rem] rounded-sm border border-border-divider',
        className,
      )}
    >
      {formId && <span>{formId}</span>}
      {formId && pluginName && <span className="opacity-50">·</span>}
      {pluginName && <span>{pluginName}</span>}
    </span>
  )
}
