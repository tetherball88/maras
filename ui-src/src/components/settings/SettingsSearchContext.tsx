import React, { createContext, useContext } from 'react'

const SettingsSearchContext = createContext<string>('')

export const SettingsSearchProvider: React.FC<{
  query: string
  children: React.ReactNode
}> = ({ query, children }) => (
  <SettingsSearchContext.Provider value={query}>{children}</SettingsSearchContext.Provider>
)

export function useSettingsSearchQuery(): string {
  return useContext(SettingsSearchContext)
}
