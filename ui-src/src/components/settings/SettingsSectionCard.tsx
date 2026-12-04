import React from 'react'
import { LucideIcon } from 'lucide-react'
import { SectionCard } from '../shared/SectionCard'
import { SettingRow, SettingRowProps } from './SettingRow'
import {
  SettingsSectionScopeProvider,
  matchesSettingsTokens,
  useSettingsSearch,
} from './SettingsSearchContext'

export interface SearchableSettingBlockProps {
  searchText: string
  children: React.ReactNode
}

export const SearchableSettingBlock: React.FC<SearchableSettingBlockProps> = ({
  searchText,
  children,
}) => {
  const { tokens, isSearching, sectionMatched, sectionText } = useSettingsSearch()
  if (isSearching && !sectionMatched) {
    if (!matchesSettingsTokens(tokens, sectionText, searchText)) {
      return null
    }
  }
  return <>{children}</>
}

interface SettingsSectionCardProps {
  title: string
  icon?: LucideIcon
  subtitle?: string
  actionSlot?: React.ReactNode
  searchKeywords?: string
  children: React.ReactNode
  className?: string
}

function hasMatchingSearchChild(
  children: React.ReactNode,
  tokens: string[],
  sectionText: string,
): boolean {
  let matched = false

  React.Children.forEach(children, (child) => {
    if (matched || !React.isValidElement(child)) return

    if (child.type === SettingRow) {
      const { label, description } = child.props as SettingRowProps
      if (matchesSettingsTokens(tokens, sectionText, label, description)) {
        matched = true
      }
      return
    }

    if (child.type === SearchableSettingBlock) {
      const { searchText } = child.props as SearchableSettingBlockProps
      if (matchesSettingsTokens(tokens, sectionText, searchText)) {
        matched = true
      }
      return
    }

    if (
      (child.type === React.Fragment || typeof child.type === 'string') &&
      child.props &&
      (child.props as { children?: React.ReactNode }).children !== undefined
    ) {
      if (
        hasMatchingSearchChild(
          (child.props as { children?: React.ReactNode }).children,
          tokens,
          sectionText,
        )
      ) {
        matched = true
      }
    }
  })

  return matched
}

export const SettingsSectionCard: React.FC<SettingsSectionCardProps> = ({
  title,
  icon,
  subtitle,
  actionSlot,
  searchKeywords,
  children,
  className,
}) => {
  const { tokens, isSearching } = useSettingsSearch()

  if (!isSearching) {
    return (
      <SectionCard
        title={title}
        icon={icon}
        subtitle={subtitle}
        actionSlot={actionSlot}
        className={className}
      >
        {children}
      </SectionCard>
    )
  }

  const sectionText = [title, subtitle, searchKeywords].filter(Boolean).join(' ')
  const sectionMatched = matchesSettingsTokens(tokens, sectionText)

  if (!sectionMatched && !hasMatchingSearchChild(children, tokens, sectionText)) {
    return null
  }

  return (
    <SettingsSectionScopeProvider sectionMatched={sectionMatched} sectionText={sectionText}>
      <SectionCard
        title={title}
        icon={icon}
        subtitle={subtitle}
        actionSlot={actionSlot}
        className={className}
      >
        {children}
      </SectionCard>
    </SettingsSectionScopeProvider>
  )
}
