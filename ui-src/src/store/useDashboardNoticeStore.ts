import { create } from 'zustand'

export type DashboardNoticeTone = 'error' | 'info'

export interface DashboardNotice {
  id: number
  tone: DashboardNoticeTone
  title: string
  message: string
  showRevealSecretsAction?: boolean
}

interface ShowNoticeInput {
  tone: DashboardNoticeTone
  title: string
  message: string
  showRevealSecretsAction?: boolean
  durationMs?: number
}

interface DashboardNoticeState {
  notice: DashboardNotice | null
  lastRejectedSeq: number
  showNotice: (input: ShowNoticeInput) => void
  recordActionRejection: (
    title: string,
    message: string,
    options?: { showRevealSecretsAction?: boolean },
  ) => void
  dismissNotice: () => void
}

let nextNoticeId = 1
let dismissTimer: ReturnType<typeof setTimeout> | null = null

function clearDismissTimer() {
  if (dismissTimer !== null) {
    clearTimeout(dismissTimer)
    dismissTimer = null
  }
}

export const useDashboardNoticeStore = create<DashboardNoticeState>((set) => ({
  notice: null,
  lastRejectedSeq: 0,

  showNotice: ({ tone, title, message, showRevealSecretsAction, durationMs }) => {
    clearDismissTimer()
    const id = nextNoticeId++
    const timeoutMs = durationMs ?? (tone === 'error' ? 12000 : 10000)

    set({
      notice: {
        id,
        tone,
        title,
        message,
        showRevealSecretsAction,
      },
    })

    if (timeoutMs > 0) {
      dismissTimer = setTimeout(() => {
        dismissTimer = null
        set((state) => (state.notice?.id === id ? { notice: null } : state))
      }, timeoutMs)
    }
  },

  recordActionRejection: (title, message, options) => {
    clearDismissTimer()
    const id = nextNoticeId++

    set((state) => ({
      lastRejectedSeq: state.lastRejectedSeq + 1,
      notice: {
        id,
        tone: 'error',
        title,
        message,
        showRevealSecretsAction: options?.showRevealSecretsAction,
      },
    }))

    dismissTimer = setTimeout(() => {
      dismissTimer = null
      set((state) => (state.notice?.id === id ? { notice: null } : state))
    }, 12000)
  },

  dismissNotice: () => {
    clearDismissTimer()
    set({ notice: null })
  },
}))
