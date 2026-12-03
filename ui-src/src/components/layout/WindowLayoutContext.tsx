import React, { createContext, useContext } from 'react'

export interface WindowLayoutMetrics {
  widthPx: number
  heightPx: number
  widthRem: number
  isCompact: boolean // < 40rem
  isNarrow: boolean // < 48rem
  isMedium: boolean // < 56rem
  isWide: boolean // >= 64rem
}

const DEFAULT_METRICS: WindowLayoutMetrics = {
  widthPx: 1120,
  heightPx: 720,
  widthRem: 62,
  isCompact: false,
  isNarrow: false,
  isMedium: false,
  isWide: false,
}

const WindowLayoutContext = createContext<WindowLayoutMetrics>(DEFAULT_METRICS)

export const WindowLayoutProvider: React.FC<{
  metrics: WindowLayoutMetrics
  children: React.ReactNode
}> = ({ metrics, children }) => (
  <WindowLayoutContext.Provider value={metrics}>{children}</WindowLayoutContext.Provider>
)

export function useWindowLayout(): WindowLayoutMetrics {
  return useContext(WindowLayoutContext)
}
