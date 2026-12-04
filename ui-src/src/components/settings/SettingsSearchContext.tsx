import React, { createContext, useContext, useMemo } from 'react'

export interface SettingsSearchState {
  query: string
  tokens: string[]
  isSearching: boolean
  sectionMatched: boolean
  sectionText: string
}

const DEFAULT_SEARCH_STATE: SettingsSearchState = {
  query: '',
  tokens: [],
  isSearching: false,
  sectionMatched: false,
  sectionText: '',
}

const SettingsSearchContext = createContext<SettingsSearchState>(DEFAULT_SEARCH_STATE)

export function tokenizeSettingsQuery(query: string): string[] {
  const trimmed = query.trim().toLowerCase()
  return trimmed ? trimmed.split(/\s+/) : []
}

export function matchesSettingsTokens(
  tokens: string[],
  ...fields: Array<string | undefined | null>
): boolean {
  if (tokens.length === 0) return true
  const haystack = fields.filter(Boolean).join(' ').toLowerCase()
  return tokens.every((tok) => haystack.includes(tok))
}

export const SettingsSearchProvider: React.FC<{
  query: string
  children: React.ReactNode
}> = ({ query, children }) => {
  const value = useMemo<SettingsSearchState>(() => {
    const tokens = tokenizeSettingsQuery(query)
    return {
      query,
      tokens,
      isSearching: tokens.length > 0,
      sectionMatched: false,
      sectionText: '',
    }
  }, [query])

  return (
    <SettingsSearchContext.Provider value={value}>{children}</SettingsSearchContext.Provider>
  )
}

export const SettingsSectionScopeProvider: React.FC<{
  sectionMatched: boolean
  sectionText: string
  children: React.ReactNode
}> = ({ sectionMatched, sectionText, children }) => {
  const parent = useContext(SettingsSearchContext)
  const value = useMemo<SettingsSearchState>(
    () => ({
      ...parent,
      sectionMatched,
      sectionText,
    }),
    [parent, sectionMatched, sectionText],
  )

  return (
    <SettingsSearchContext.Provider value={value}>{children}</SettingsSearchContext.Provider>
  )
}

export function useSettingsSearch(): SettingsSearchState {
  return useContext(SettingsSearchContext)
}
