import { create } from 'zustand'

export interface WindowRect {
  x: number
  y: number
  width: number
  height: number
  /** Viewport dimensions when saved, so switching 1080p <-> 1440p <-> 4K scales proportionally. */
  vw?: number
  vh?: number
}

interface UiPrefsState {
  windowRect: WindowRect | null
  showTechnicalIds: boolean
  setWindowRect: (rect: WindowRect | null) => void
  resetWindowRect: () => void
  setShowTechnicalIds: (show: boolean) => void
  toggleShowTechnicalIds: () => void
}

const STORAGE_KEY_RECT = 'maras.ui.windowRect.v2'
const STORAGE_KEY_TECH = 'maras.ui.showTechnicalIds.v1'

function safeReadJson<T>(key: string, fallback: T): T {
  try {
    if (typeof window === 'undefined' || !window.localStorage) return fallback
    const raw = window.localStorage.getItem(key)
    if (!raw) return fallback
    return JSON.parse(raw) as T
  } catch {
    return fallback
  }
}

function safeWriteJson(key: string, value: unknown): void {
  try {
    if (typeof window === 'undefined' || !window.localStorage) return
    if (value === null || value === undefined) {
      window.localStorage.removeItem(key)
    } else {
      window.localStorage.setItem(key, JSON.stringify(value))
    }
  } catch {
    // Ignore storage quota or file:// origin restrictions
  }
}

function loadInitialRect(): WindowRect | null {
  const parsed = safeReadJson<Partial<WindowRect> | null>(STORAGE_KEY_RECT, null)
  if (
    parsed &&
    typeof parsed.x === 'number' &&
    typeof parsed.y === 'number' &&
    typeof parsed.width === 'number' &&
    typeof parsed.height === 'number' &&
    Number.isFinite(parsed.x) &&
    Number.isFinite(parsed.y) &&
    parsed.width >= 320 &&
    parsed.height >= 260
  ) {
    return {
      x: parsed.x,
      y: parsed.y,
      width: parsed.width,
      height: parsed.height,
      vw: typeof parsed.vw === 'number' && parsed.vw > 0 ? parsed.vw : undefined,
      vh: typeof parsed.vh === 'number' && parsed.vh > 0 ? parsed.vh : undefined,
    }
  }
  return null
}

export const useUiPrefsStore = create<UiPrefsState>((set) => ({
  windowRect: loadInitialRect(),
  showTechnicalIds: Boolean(safeReadJson<boolean>(STORAGE_KEY_TECH, false)),

  setWindowRect: (rect) => {
    const stamped =
      rect && typeof window !== 'undefined'
        ? { ...rect, vw: window.innerWidth, vh: window.innerHeight }
        : rect
    safeWriteJson(STORAGE_KEY_RECT, stamped)
    set({ windowRect: stamped })
  },

  resetWindowRect: () => {
    safeWriteJson(STORAGE_KEY_RECT, null)
    set({ windowRect: null })
  },

  setShowTechnicalIds: (show) => {
    safeWriteJson(STORAGE_KEY_TECH, show)
    set({ showTechnicalIds: show })
  },

  toggleShowTechnicalIds: () =>
    set((state) => {
      const next = !state.showTechnicalIds
      safeWriteJson(STORAGE_KEY_TECH, next)
      return { showTechnicalIds: next }
    }),
}))
