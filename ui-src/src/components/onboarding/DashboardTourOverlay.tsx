import React, { useEffect, useLayoutEffect, useState, useCallback } from 'react'
import { ChevronLeft, ChevronRight, Sparkles, X } from 'lucide-react'
import { useMarasStore } from '@/store/useMarasStore'
import {
  DASHBOARD_TOUR_STEP_COUNT,
  useOnboardingStore,
} from '@/store/useOnboardingStore'
import { PLAYER_FORM_ID } from '@/data/mockData'
import { areSameFormId } from '@/utils/statusAvailability'
import { Button } from '@/components/ui/button'
import { useTranslation } from '@/i18n'

interface TourStepConfig {
  selector: string
  tab?: string
  subSection?: string
  detailKind?: 'adult' | 'child'
  titleKey: string
  descKey: string
  preferredSide: 'right' | 'bottom' | 'left' | 'top' | 'center' | 'bottomRight'
}

const TOUR_STEPS: TourStepConfig[] = [
  {
    selector: '[data-tour="sidebar-nav"]',
    tab: 'overview',
    titleKey: 'onboarding.tour.step1Title',
    descKey: 'onboarding.tour.step1Desc',
    preferredSide: 'right',
  },
  {
    selector: '[data-tour="header-actions"]',
    tab: 'overview',
    titleKey: 'onboarding.tour.step2Title',
    descKey: 'onboarding.tour.step2Desc',
    preferredSide: 'bottom',
  },
  {
    selector: '[data-tour="main-content"]',
    tab: 'overview',
    titleKey: 'onboarding.tour.step3Title',
    descKey: 'onboarding.tour.step3Desc',
    preferredSide: 'center',
  },
  {
    selector: '[data-tour="main-content"]',
    tab: 'household',
    subSection: 'all',
    titleKey: 'onboarding.tour.step4Title',
    descKey: 'onboarding.tour.step4Desc',
    preferredSide: 'center',
  },
  {
    selector: '[data-tour="main-content"]',
    detailKind: 'adult',
    titleKey: 'onboarding.tour.stepAdultDetailTitle',
    descKey: 'onboarding.tour.stepAdultDetailDesc',
    preferredSide: 'bottomRight',
  },
  {
    selector: '[data-tour="main-content"]',
    detailKind: 'child',
    titleKey: 'onboarding.tour.stepChildDetailTitle',
    descKey: 'onboarding.tour.stepChildDetailDesc',
    preferredSide: 'bottomRight',
  },
  {
    selector: '[data-tour="main-content"]',
    tab: 'matchmaking',
    titleKey: 'onboarding.tour.step5Title',
    descKey: 'onboarding.tour.step5Desc',
    preferredSide: 'center',
  },
  {
    selector: '[data-tour="header-guide-btn"]',
    tab: 'settings',
    titleKey: 'onboarding.tour.step6Title',
    descKey: 'onboarding.tour.step6Desc',
    preferredSide: 'left',
  },
]

interface TargetRect {
  top: number
  left: number
  width: number
  height: number
}

export const DashboardTourOverlay: React.FC = () => {
  const { t } = useTranslation()
  const isTourActive = useOnboardingStore((s) => s.isTourActive)
  const tourStep = useOnboardingStore((s) => s.tourStep)
  const nextTourStep = useOnboardingStore((s) => s.nextTourStep)
  const prevTourStep = useOnboardingStore((s) => s.prevTourStep)
  const finishTour = useOnboardingStore((s) => s.finishTour)

  const setActiveTab = useMarasStore((s) => s.setActiveTab)
  const setActiveSubSection = useMarasStore((s) => s.setActiveSubSection)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)
  const closeNpcDetail = useMarasStore((s) => s.closeNpcDetail)
  const hasSkyrimNet = useMarasStore((s) => Boolean(s.settings.hasSkyrimNet))
  const hasChildren = useMarasStore((s) => s.children.size > 0)

  const [targetRect, setTargetRect] = useState<TargetRect | null>(null)
  const [viewport, setViewport] = useState({ w: window.innerWidth, h: window.innerHeight })

  const stepConfig = TOUR_STEPS[tourStep] || TOUR_STEPS[0]

  useEffect(() => {
    if (!isTourActive || !stepConfig) return
    const state = useMarasStore.getState()

    if (stepConfig.detailKind === 'adult') {
      // Prefer a player partner, then any tracked adult NPC, then Player profile fallback
      let sampleAdultId: string | null = null
      for (const rel of state.relationships) {
        if (areSameFormId(rel.actorA, PLAYER_FORM_ID) && !state.children.has(rel.actorB)) {
          sampleAdultId = rel.actorB
          break
        }
        if (areSameFormId(rel.actorB, PLAYER_FORM_ID) && !state.children.has(rel.actorA)) {
          sampleAdultId = rel.actorA
          break
        }
      }
      if (!sampleAdultId) {
        for (const [id, prof] of state.npcProfiles.entries()) {
          if (!areSameFormId(id, PLAYER_FORM_ID) && !prof.isChild && !state.children.has(id)) {
            sampleAdultId = id
            break
          }
        }
      }
      openNpcDetail(sampleAdultId || PLAYER_FORM_ID)
      return
    }

    if (stepConfig.detailKind === 'child') {
      let sampleChildId: string | null = null
      for (const [id, child] of state.children.entries()) {
        if (
          areSameFormId(child.guardianAId, PLAYER_FORM_ID) ||
          areSameFormId(child.guardianBId, PLAYER_FORM_ID)
        ) {
          sampleChildId = id
          break
        }
      }
      if (!sampleChildId) {
        const first = state.children.keys().next()
        if (!first.done) {
          sampleChildId = first.value
        }
      }
      if (sampleChildId) {
        openNpcDetail(sampleChildId)
      } else {
        if (state.npcDetailId) {
          closeNpcDetail()
        }
        setActiveTab('household')
        setActiveSubSection('children')
      }
      return
    }

    if (state.npcDetailId) {
      closeNpcDetail()
    }
    if (stepConfig.tab) {
      setActiveTab(stepConfig.tab)
    }
    if (stepConfig.subSection) {
      setActiveSubSection(stepConfig.subSection)
    }
  }, [isTourActive, tourStep, stepConfig, setActiveTab, setActiveSubSection, openNpcDetail, closeNpcDetail])

  const measureTarget = useCallback(() => {
    if (!isTourActive || !stepConfig) return
    setViewport({ w: window.innerWidth, h: window.innerHeight })
    const el = document.querySelector(stepConfig.selector)
    if (!el) {
      setTargetRect(null)
      return
    }
    const r = el.getBoundingClientRect()
    const pad = 4
    setTargetRect({
      top: Math.max(0, r.top - pad),
      left: Math.max(0, r.left - pad),
      width: Math.min(window.innerWidth, r.width + pad * 2),
      height: Math.min(window.innerHeight, r.height + pad * 2),
    })
  }, [isTourActive, stepConfig])

  useLayoutEffect(() => {
    if (!isTourActive) return
    measureTarget()
    const raf = window.requestAnimationFrame(measureTarget)
    window.addEventListener('resize', measureTarget)
    return () => {
      window.cancelAnimationFrame(raf)
      window.removeEventListener('resize', measureTarget)
    }
  }, [isTourActive, tourStep, measureTarget])

  if (!isTourActive || !stepConfig) return null

  const isLastStep = tourStep === DASHBOARD_TOUR_STEP_COUNT - 1
  const rootFontSize =
    typeof window !== 'undefined'
      ? parseFloat(window.getComputedStyle(document.documentElement).fontSize) || 16
      : 16
  const cardWidth = Math.min(Math.round(28 * rootFontSize), viewport.w - 32)
  const cardEstHeight = Math.round(14 * rootFontSize)
  const margin = Math.round(1 * rootFontSize)

  let cardTop = Math.max(margin, (viewport.h - cardEstHeight) / 2)
  let cardLeft = Math.max(margin, (viewport.w - cardWidth) / 2)

  if (targetRect && stepConfig.preferredSide === 'bottomRight') {
    cardLeft = Math.max(
      margin,
      Math.min(viewport.w - cardWidth - margin, targetRect.left + targetRect.width - cardWidth - margin),
    )
    cardTop = Math.max(
      margin,
      Math.min(viewport.h - cardEstHeight - margin, targetRect.top + targetRect.height - cardEstHeight - margin),
    )
  } else if (targetRect && stepConfig.preferredSide !== 'center') {
    if (stepConfig.preferredSide === 'right') {
      cardLeft = Math.min(viewport.w - cardWidth - margin, targetRect.left + targetRect.width + 14)
      cardTop = Math.min(
        viewport.h - cardEstHeight - margin,
        Math.max(margin, targetRect.top + 16),
      )
    } else if (stepConfig.preferredSide === 'bottom') {
      cardLeft = Math.min(viewport.w - cardWidth - margin, Math.max(margin, targetRect.left))
      cardTop = Math.min(viewport.h - cardEstHeight - margin, targetRect.top + targetRect.height + 14)
    } else if (stepConfig.preferredSide === 'left') {
      cardLeft = Math.max(margin, targetRect.left - cardWidth - 14)
      cardTop = Math.min(
        viewport.h - cardEstHeight - margin,
        Math.max(margin, targetRect.top + targetRect.height + 10),
      )
    }
  } else if (targetRect && stepConfig.preferredSide === 'center') {
    cardLeft = Math.min(
      viewport.w - cardWidth - margin,
      Math.max(margin, targetRect.left + (targetRect.width - cardWidth) / 2),
    )
    cardTop = Math.min(
      viewport.h - cardEstHeight - margin,
      Math.max(margin, targetRect.top + 24),
    )
  }

  const descText =
    stepConfig.descKey === 'onboarding.tour.step5Desc' && hasSkyrimNet
      ? t('onboarding.tour.step5DescSkyrimNet')
      : stepConfig.descKey === 'onboarding.tour.stepChildDetailDesc' && !hasChildren
        ? t('onboarding.tour.stepChildDetailDescEmpty')
        : t(stepConfig.descKey)

  const scrimStyle = 'fixed bg-black/65 pointer-events-auto transition-opacity duration-150'

  return (
    <div
      className="fixed inset-0 z-modal pointer-events-none select-none font-ui"
      role="dialog"
      aria-modal="true"
      aria-label={t(stepConfig.titleKey)}
    >
      {/* 4-strip scrim around target (zero backdrop-filter) */}
      {targetRect ? (
        <>
          <div
            className={scrimStyle}
            style={{ top: 0, left: 0, width: '100%', height: `${targetRect.top}px` }}
          />
          <div
            className={scrimStyle}
            style={{
              top: `${targetRect.top}px`,
              left: 0,
              width: `${targetRect.left}px`,
              height: `${targetRect.height}px`,
            }}
          />
          <div
            className={scrimStyle}
            style={{
              top: `${targetRect.top}px`,
              left: `${targetRect.left + targetRect.width}px`,
              right: 0,
              height: `${targetRect.height}px`,
            }}
          />
          <div
            className={scrimStyle}
            style={{
              top: `${targetRect.top + targetRect.height}px`,
              left: 0,
              width: '100%',
              bottom: 0,
            }}
          />

          {/* Spotlight Highlight Ring */}
          <div
            className="fixed rounded-md border-2 border-accent shadow-glow pointer-events-none"
            style={{
              top: `${targetRect.top}px`,
              left: `${targetRect.left}px`,
              width: `${targetRect.width}px`,
              height: `${targetRect.height}px`,
            }}
          />
        </>
      ) : (
        <div className="fixed inset-0 bg-black/65 pointer-events-auto" />
      )}

      {/* Positioned Tour Card */}
      <div
        className="fixed pointer-events-auto rounded-lg border border-border-accent bg-window shadow-window overflow-hidden flex flex-col"
        style={{
          top: `${cardTop}px`,
          left: `${cardLeft}px`,
          width: `${cardWidth}px`,
        }}
      >
        <div className="px-[1rem] py-[0.75rem] border-b border-border-divider bg-panel flex items-center justify-between gap-[0.5rem]">
          <div className="flex items-center gap-[0.5rem] min-w-0">
            <Sparkles className="w-[1em] h-[1em] text-accent-bright shrink-0" />
            <span className="text-sm font-bold text-accent-bright truncate">
              {t(stepConfig.titleKey)}
            </span>
          </div>
          <div className="flex items-center gap-[0.5rem] shrink-0">
            <span className="text-xs font-semibold text-foreground-muted">
              {t('onboarding.tour.stepCounter', {
                current: tourStep + 1,
                total: DASHBOARD_TOUR_STEP_COUNT,
              })}
            </span>
            <button
              type="button"
              onClick={() => finishTour(true)}
              className="p-[0.1875rem] rounded text-foreground-muted hover:text-foreground-primary hover:bg-interactive-hover cursor-pointer transition-colors"
              aria-label={t('onboarding.tour.skipBtn')}
            >
              <X className="w-[0.95rem] h-[0.95rem]" />
            </button>
          </div>
        </div>

        <div className="p-[1rem] text-xs text-foreground-secondary leading-relaxed">
          {descText}
        </div>

        <div className="px-[1rem] py-[0.75rem] border-t border-border-divider bg-panel flex items-center justify-between gap-[0.5rem] flex-wrap">
          <Button variant="ghost" size="sm" className="shrink-0 whitespace-nowrap" onClick={() => finishTour(true)}>
            {t('onboarding.tour.skipBtn')}
          </Button>
          <div className="flex items-center gap-[0.375rem] ml-auto shrink-0">
            {tourStep > 0 && (
              <Button variant="secondary" size="sm" className="shrink-0 whitespace-nowrap" onClick={prevTourStep}>
                <ChevronLeft className="w-[1em] h-[1em] mr-[0.125rem]" />
                {t('onboarding.tour.backBtn')}
              </Button>
            )}
            <Button variant="default" size="sm" className="shrink-0 whitespace-nowrap" onClick={nextTourStep}>
              {isLastStep ? t('onboarding.tour.finishBtn') : t('onboarding.tour.nextBtn')}
              {!isLastStep && <ChevronRight className="w-[1em] h-[1em] ml-[0.125rem]" />}
            </Button>
          </div>
        </div>
      </div>
    </div>
  )
}
