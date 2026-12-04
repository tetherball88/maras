import React from 'react'
import { matchesSettingsTokens, useSettingsSearch } from './SettingsSearchContext'

export interface SettingRowProps {
  label: string
  description?: string
  disabled?: boolean
  children: React.ReactNode
}

export const SettingRow: React.FC<SettingRowProps> = ({
  label,
  description,
  disabled = false,
  children,
}) => {
  const { tokens, isSearching, sectionMatched, sectionText } = useSettingsSearch()
  if (isSearching && !sectionMatched) {
    if (!matchesSettingsTokens(tokens, sectionText, label, description)) {
      return null
    }
  }

  return (
    <div
      className={`cq-setting-row py-[0.6875rem] px-[0.25rem] border-b border-border-divider last:border-b-0 ${
        disabled ? 'opacity-50' : ''
      }`}
    >
      <div className="flex flex-col min-w-0 flex-1">
        <span className="text-xs font-semibold text-foreground-primary">{label}</span>
        {description && (
          <span className="text-[0.6875rem] text-foreground-muted mt-[0.125rem] leading-relaxed">
            {description}
          </span>
        )}
      </div>

      <div className="shrink-0">{children}</div>
    </div>
  )
}
