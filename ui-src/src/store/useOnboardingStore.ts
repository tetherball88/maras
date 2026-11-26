import { create } from 'zustand'
import { sendMarasAction } from './uiBridge'
import { useMarasStore } from './useMarasStore'

export type GuideTopicId =
  | 'gettingStarted'
  | 'relationships'
  | 'households'
  | 'children'
  | 'intrigue'
  | 'intimateScenes'
  | 'skyrimNet'

export const DASHBOARD_TOUR_STEP_COUNT = 8

interface OnboardingState {
  isGuideOpen: boolean
  guideTopic: GuideTopicId
  isTourActive: boolean
  tourStep: number

  openGuide: (topic?: GuideTopicId) => void
  closeGuide: () => void
  setGuideTopic: (topic: GuideTopicId) => void

  startTour: () => void
  nextTourStep: () => void
  prevTourStep: () => void
  setTourStep: (step: number) => void
  finishTour: (persist?: boolean) => void
}

export const useOnboardingStore = create<OnboardingState>((set, get) => ({
  isGuideOpen: false,
  guideTopic: 'gettingStarted',
  isTourActive: false,
  tourStep: 0,

  openGuide: (topic) =>
    set((state) => ({
      isGuideOpen: true,
      isTourActive: false,
      guideTopic: topic ?? state.guideTopic,
    })),

  closeGuide: () => set({ isGuideOpen: false }),

  setGuideTopic: (guideTopic) => set({ guideTopic }),

  startTour: () => {
    const maras = useMarasStore.getState()
    if (maras.npcDetailId) {
      maras.closeNpcDetail()
    }
    maras.setActiveTab('overview')
    set({
      isGuideOpen: false,
      isTourActive: true,
      tourStep: 0,
    })
  },

  nextTourStep: () => {
    const { tourStep, finishTour } = get()
    if (tourStep + 1 >= DASHBOARD_TOUR_STEP_COUNT) {
      finishTour(true)
      return
    }
    set({ tourStep: tourStep + 1 })
  },

  prevTourStep: () => {
    const { tourStep } = get()
    if (tourStep <= 0) return
    set({ tourStep: tourStep - 1 })
  },

  setTourStep: (step) => {
    const clamped = Math.max(0, Math.min(DASHBOARD_TOUR_STEP_COUNT - 1, step))
    set({ tourStep: clamped })
  },

  finishTour: (persist = true) => {
    const maras = useMarasStore.getState()
    if (maras.npcDetailId) {
      maras.closeNpcDetail()
    }
    set({ isTourActive: false, tourStep: 0 })
    if (persist) {
      useMarasStore.setState((state) => ({
        settings: { ...state.settings, dashboardTourCompleted: true },
      }))
      sendMarasAction('setDashboardTourCompleted', { completed: true })
    }
  },
}))
