import React from 'react'
import {
  BookOpen,
  Sparkles,
  HeartHandshake,
  Home,
  Baby,
  EyeOff,
  Clapperboard,
  Bot,
  X,
  Compass,
  AlertTriangle,
  Keyboard,
} from 'lucide-react'
import { GuideTopicId, useOnboardingStore } from '@/store/useOnboardingStore'
import { useMarasStore } from '@/store/useMarasStore'
import { Button } from '@/components/ui/button'
import { formatHotkeyTokens } from '@/utils/keys'
import { useTranslation } from '@/i18n'

interface GuideTopicNavItem {
  id: GuideTopicId
  labelKey: string
  icon: React.ElementType
}

const GUIDE_TOPICS: GuideTopicNavItem[] = [
  { id: 'gettingStarted', labelKey: 'onboarding.guide.topics.gettingStarted', icon: Sparkles },
  { id: 'relationships', labelKey: 'onboarding.guide.topics.relationships', icon: HeartHandshake },
  { id: 'households', labelKey: 'onboarding.guide.topics.households', icon: Home },
  { id: 'children', labelKey: 'onboarding.guide.topics.children', icon: Baby },
  { id: 'intrigue', labelKey: 'onboarding.guide.topics.intrigue', icon: EyeOff },
  { id: 'intimateScenes', labelKey: 'onboarding.guide.topics.intimateScenes', icon: Clapperboard },
  { id: 'skyrimNet', labelKey: 'onboarding.guide.topics.skyrimNet', icon: Bot },
]

export const DashboardGuideModal: React.FC = () => {
  const { t } = useTranslation()
  const isGuideOpen = useOnboardingStore((s) => s.isGuideOpen)
  const guideTopic = useOnboardingStore((s) => s.guideTopic)
  const setGuideTopic = useOnboardingStore((s) => s.setGuideTopic)
  const closeGuide = useOnboardingStore((s) => s.closeGuide)
  const startTour = useOnboardingStore((s) => s.startTour)

  const settings = useMarasStore((s) => s.settings)

  if (!isGuideOpen) return null

  const hotkeyTokens = formatHotkeyTokens(
    settings.toggleUIKey,
    settings.toggleUIModCtrl,
    settings.toggleUIModShift,
    settings.toggleUIModAlt,
  )
  const hasSkyrimNet = Boolean(settings.hasSkyrimNet)
  const hasFmr = Boolean(settings.hasFmr)
  const hasBeeingFemale = Boolean(settings.hasBeeingFemale)
  const hasOStim = Boolean(settings.hasOStim)
  const hasSexLab = Boolean(settings.hasSexLab)
  const hasAdultFramework = hasOStim || hasSexLab
  const adultFrameworkNames = [
    hasOStim ? 'OStim' : null,
    hasSexLab ? 'SexLab' : null,
  ]
    .filter(Boolean)
    .join(' & ')

  const renderTopicContent = () => {
    switch (guideTopic) {
      case 'gettingStarted':
        return (
          <div className="space-y-[0.875rem]">
            <div className="p-[0.875rem] rounded-md border border-border-accent bg-accent-faint flex items-center justify-between gap-[1rem]">
              <div className="flex items-start gap-[0.625rem]">
                <Keyboard className="w-[1.125em] h-[1.125em] text-accent-bright shrink-0 mt-[0.125rem]" />
                <div>
                  <div className="text-xs font-bold text-foreground-primary">
                    {t('onboarding.guide.gettingStarted.hotkeyHeading')}
                  </div>
                  <p className="text-xs text-foreground-secondary mt-[0.125rem] leading-relaxed">
                    {t('onboarding.guide.gettingStarted.hotkeyDesc')}
                  </p>
                </div>
              </div>
              <div className="flex items-center gap-[0.25rem] shrink-0">
                {hotkeyTokens.map((tok, idx) => (
                  <React.Fragment key={`${tok}-${idx}`}>
                    {idx > 0 && <span className="text-xs text-foreground-muted font-bold">+</span>}
                    <kbd className="px-[0.5rem] py-[0.25rem] rounded border border-border-accent bg-panel-raised text-xs font-bold text-accent-bright shadow-raised">
                      {tok}
                    </kbd>
                  </React.Fragment>
                ))}
              </div>
            </div>

            <div className="space-y-[0.5rem]">
              <h4 className="text-xs uppercase tracking-wider font-semibold text-foreground-muted">
                {t('onboarding.guide.gettingStarted.cheatSheetHeading')}
              </h4>
              <div className="rounded-md border border-border-subtle overflow-hidden divide-y divide-border-divider text-xs">
                {(hasSkyrimNet
                  ? [
                      [
                        'skyrimNetRomance',
                        'onboarding.guide.gettingStarted.rowSkyrimNetRomanceAction',
                        'onboarding.guide.gettingStarted.rowSkyrimNetRomanceHow',
                      ],
                      [
                        'skyrimNetManage',
                        'onboarding.guide.gettingStarted.rowSkyrimNetManageAction',
                        'onboarding.guide.gettingStarted.rowSkyrimNetManageHow',
                      ],
                    ]
                  : [
                      [
                        'startRomance',
                        'onboarding.guide.gettingStarted.rowRomanceAction',
                        'onboarding.guide.gettingStarted.rowRomanceHow',
                      ],
                      [
                        'propose',
                        'onboarding.guide.gettingStarted.rowProposeAction',
                        'onboarding.guide.gettingStarted.rowProposeHow',
                      ],
                    ]
                )
                  .concat([
                    [
                      'polygamy',
                      'onboarding.guide.gettingStarted.rowPolygamyAction',
                      'onboarding.guide.gettingStarted.rowPolygamyHow',
                    ],
                    [
                      'adopt',
                      'onboarding.guide.gettingStarted.rowAdoptAction',
                      'onboarding.guide.gettingStarted.rowAdoptHow',
                    ],
                    [
                      'sendKids',
                      'onboarding.guide.gettingStarted.rowSendKidsAction',
                      'onboarding.guide.gettingStarted.rowSendKidsHow',
                    ],
                  ])
                  .map(([key, actionKey, howKey]) => (
                    <div
                      key={key}
                      className="grid grid-cols-[11rem_1fr] gap-[0.75rem] p-[0.625rem] bg-panel-inset"
                    >
                      <span className="font-semibold text-foreground-primary">{t(actionKey)}</span>
                      <span className="text-foreground-secondary leading-relaxed">{t(howKey)}</span>
                    </div>
                  ))}
              </div>
            </div>
          </div>
        )

      case 'relationships':
        return (
          <div className="space-y-[0.75rem] text-xs text-foreground-secondary leading-relaxed">
            <div className="p-[0.875rem] rounded-md border border-border-subtle bg-panel-inset space-y-[0.375rem]">
              <div className="font-semibold text-foreground-primary">
                {t('onboarding.guide.relationships.stagesTitle')}
              </div>
              <p>{t('onboarding.guide.relationships.stagesDesc')}</p>
            </div>
            <div className="p-[0.875rem] rounded-md border border-border-subtle bg-panel-inset space-y-[0.375rem]">
              <div className="font-semibold text-foreground-primary">
                {t('onboarding.guide.relationships.affectionTitle')}
              </div>
              <p>{t('onboarding.guide.relationships.affectionDesc')}</p>
            </div>
            <div className="p-[0.875rem] rounded-md border border-border-subtle bg-panel-inset space-y-[0.375rem]">
              <div className="font-semibold text-foreground-primary">
                {t('onboarding.guide.relationships.polygamyOpenTitle')}
              </div>
              <p>{t('onboarding.guide.relationships.polygamyOpenDesc')}</p>
            </div>
          </div>
        )

      case 'households':
        return (
          <div className="space-y-[0.75rem] text-xs text-foreground-secondary leading-relaxed">
            <div className="p-[0.875rem] rounded-md border border-border-subtle bg-panel-inset space-y-[0.375rem]">
              <div className="font-semibold text-foreground-primary">
                {t('onboarding.guide.households.housingTitle')}
              </div>
              <p>{t('onboarding.guide.households.housingDesc')}</p>
            </div>
            <div className="p-[0.875rem] rounded-md border border-border-accent bg-accent-faint space-y-[0.375rem]">
              <div className="font-semibold text-accent-bright">
                {t('onboarding.guide.households.stayAtHomeTitle')}
              </div>
              <p className="text-foreground-primary">{t('onboarding.guide.households.stayAtHomeDesc')}</p>
            </div>
            <div className="p-[0.875rem] rounded-md border border-border-subtle bg-panel-inset space-y-[0.375rem]">
              <div className="font-semibold text-foreground-primary">
                {t('onboarding.guide.households.buffsTitle')}
              </div>
              <p>{t('onboarding.guide.households.buffsDesc')}</p>
            </div>
          </div>
        )

      case 'children':
        return (
          <div className="space-y-[0.75rem] text-xs text-foreground-secondary leading-relaxed">
            <div className="p-[0.875rem] rounded-md border border-status-warning bg-status-warning-soft flex items-start gap-[0.625rem]">
              <AlertTriangle className="w-[1.125em] h-[1.125em] text-status-warning shrink-0 mt-[0.125rem]" />
              <div className="space-y-[0.25rem]">
                <div className="font-bold text-status-warning">
                  {t('onboarding.guide.children.fertilityWarningTitle')}
                  {(hasFmr || hasBeeingFemale) && (
                    <span className="ml-[0.375rem] px-[0.375rem] py-[0.0625rem] rounded bg-panel-raised border border-status-warning text-[0.6875rem]">
                      {t('onboarding.guide.common.detectedBadge')}
                    </span>
                  )}
                </div>
                <p className="text-foreground-primary">
                  {t('onboarding.guide.children.fertilityWarningDesc')}
                </p>
              </div>
            </div>

            <div className="p-[0.875rem] rounded-md border border-border-subtle bg-panel-inset space-y-[0.375rem]">
              <div className="font-semibold text-foreground-primary">
                {t('onboarding.guide.children.adoptionTitle')}
              </div>
              <p>{t('onboarding.guide.children.adoptionDesc')}</p>
            </div>

            <div className="p-[0.875rem] rounded-md border border-border-subtle bg-panel-inset space-y-[0.375rem]">
              <div className="font-semibold text-foreground-primary">
                {t('onboarding.guide.children.petsAndLimitsTitle')}
              </div>
              <p>{t('onboarding.guide.children.petsAndLimitsDesc')}</p>
            </div>
          </div>
        )

      case 'intrigue':
        return (
          <div className="space-y-[0.75rem] text-xs text-foreground-secondary leading-relaxed">
            <div className="p-[0.875rem] rounded-md border border-border-subtle bg-panel-inset space-y-[0.375rem]">
              <div className="font-semibold text-foreground-primary">
                {t('onboarding.guide.intrigue.whatIsHiddenTitle')}
              </div>
              <p>{t('onboarding.guide.intrigue.whatIsHiddenDesc')}</p>
            </div>
            <div className="p-[0.875rem] rounded-md border border-border-subtle bg-panel-inset space-y-[0.375rem]">
              <div className="font-semibold text-foreground-primary">
                {t('onboarding.guide.intrigue.howToToggleTitle')}
              </div>
              <p>{t('onboarding.guide.intrigue.howToToggleDesc')}</p>
            </div>
          </div>
        )

      case 'intimateScenes':
        return (
          <div className="space-y-[0.75rem] text-xs text-foreground-secondary leading-relaxed">
            <div
              className={`p-[0.875rem] rounded-md border flex items-center justify-between gap-[0.75rem] ${
                hasAdultFramework
                  ? 'border-border-accent bg-accent-faint'
                  : 'border-border-subtle bg-panel-inset'
              }`}
            >
              <div className="flex items-center gap-[0.5rem]">
                <Clapperboard
                  className={`w-[1.125em] h-[1.125em] ${
                    hasAdultFramework ? 'text-accent-bright' : 'text-foreground-muted'
                  }`}
                />
                <span className="font-semibold text-foreground-primary">
                  {hasAdultFramework
                    ? t('onboarding.guide.intimateScenes.statusActive', { mods: adultFrameworkNames })
                    : t('onboarding.guide.intimateScenes.statusInactive')}
                </span>
              </div>
              <span
                className={`px-[0.5rem] py-[0.125rem] rounded-sm text-[0.6875rem] font-semibold border ${
                  hasAdultFramework
                    ? 'bg-status-success-soft text-status-success border-status-success'
                    : 'bg-panel-raised text-foreground-muted border-border-subtle'
                }`}
              >
                {hasAdultFramework
                  ? t('onboarding.guide.common.detectedBadge')
                  : t('onboarding.guide.common.optionalBadge')}
              </span>
            </div>

            <div className="p-[0.875rem] rounded-md border border-border-subtle bg-panel-inset space-y-[0.375rem]">
              <div className="font-semibold text-foreground-primary">
                {t('onboarding.guide.intimateScenes.affectionCheatingTitle')}
              </div>
              <p>{t('onboarding.guide.intimateScenes.affectionCheatingDesc')}</p>
            </div>

            <div className="p-[0.875rem] rounded-md border border-border-subtle bg-panel-inset space-y-[0.375rem]">
              <div className="font-semibold text-foreground-primary">
                {t('onboarding.guide.intimateScenes.kidsEvacTitle')}
              </div>
              <p>{t('onboarding.guide.intimateScenes.kidsEvacDesc')}</p>
            </div>

            <div className="p-[0.875rem] rounded-md border border-border-subtle bg-panel-inset space-y-[0.375rem]">
              <div className="font-semibold text-foreground-primary">
                {t('onboarding.guide.intimateScenes.npcScenesTitle')}
              </div>
              <p>{t('onboarding.guide.intimateScenes.npcScenesDesc')}</p>
            </div>
          </div>
        )

      case 'skyrimNet':
        return (
          <div className="space-y-[0.75rem] text-xs text-foreground-secondary leading-relaxed">
            <div
              className={`p-[0.875rem] rounded-md border flex items-center justify-between gap-[0.75rem] ${
                hasSkyrimNet
                  ? 'border-border-accent bg-accent-faint'
                  : 'border-border-subtle bg-panel-inset'
              }`}
            >
              <div className="flex items-center gap-[0.5rem]">
                <Bot
                  className={`w-[1.125em] h-[1.125em] ${
                    hasSkyrimNet ? 'text-accent-bright' : 'text-foreground-muted'
                  }`}
                />
                <span className="font-semibold text-foreground-primary">
                  {hasSkyrimNet
                    ? t('onboarding.guide.skyrimNet.statusActive')
                    : t('onboarding.guide.skyrimNet.statusInactive')}
                </span>
              </div>
              <span
                className={`px-[0.5rem] py-[0.125rem] rounded-sm text-[0.6875rem] font-semibold border ${
                  hasSkyrimNet
                    ? 'bg-status-success-soft text-status-success border-status-success'
                    : 'bg-panel-raised text-foreground-muted border-border-subtle'
                }`}
              >
                {hasSkyrimNet
                  ? t('onboarding.guide.common.detectedBadge')
                  : t('onboarding.guide.common.optionalBadge')}
              </span>
            </div>

            <div className="p-[0.875rem] rounded-md border border-border-subtle bg-panel-inset space-y-[0.375rem]">
              <div className="font-semibold text-foreground-primary">
                {t('onboarding.guide.skyrimNet.capabilitiesTitle')}
              </div>
              <p>{t('onboarding.guide.skyrimNet.capabilitiesDesc')}</p>
            </div>

            <div className="p-[0.875rem] rounded-md border border-border-subtle bg-panel-inset space-y-[0.375rem]">
              <div className="font-semibold text-foreground-primary">
                {t('onboarding.guide.skyrimNet.withoutTitle')}
              </div>
              <p>{t('onboarding.guide.skyrimNet.withoutDesc')}</p>
            </div>
          </div>
        )
    }
  }

  return (
    <div
      className="fixed inset-0 z-modal bg-black/65 flex items-center justify-center p-[1.25rem] select-none font-ui"
      onClick={closeGuide}
      role="dialog"
      aria-modal="true"
      aria-label={t('onboarding.guide.title')}
    >
      <div
        className="w-full max-w-[54rem] max-h-[82vh] rounded-lg border border-border-strong bg-window shadow-window flex flex-col overflow-hidden"
        onClick={(e) => e.stopPropagation()}
      >
        {/* Header */}
        <div className="px-[1.25rem] py-[0.875rem] border-b border-border-divider bg-panel flex items-center justify-between gap-[1rem] shrink-0">
          <div className="flex items-center gap-[0.625rem]">
            <div className="p-[0.4375rem] rounded-full border border-border-accent bg-accent-soft text-accent-bright">
              <BookOpen className="w-[1.125em] h-[1.125em]" />
            </div>
            <div>
              <h2 className="text-base font-bold text-accent-bright leading-tight">
                {t('onboarding.guide.title')}
              </h2>
              <p className="text-xs text-foreground-secondary">
                {t('onboarding.guide.subtitle')}
              </p>
            </div>
          </div>
          <button
            type="button"
            onClick={closeGuide}
            className="w-[2rem] h-[2rem] rounded-md border border-border-strong bg-panel-raised text-foreground-primary hover:text-status-danger hover:border-status-danger hover:bg-status-danger-soft transition-colors cursor-pointer flex items-center justify-center"
            aria-label={t('onboarding.guide.closeBtn')}
          >
            <X className="w-[1rem] h-[1rem]" />
          </button>
        </div>

        {/* Two-column body */}
        <div className="flex-1 flex min-h-0 overflow-hidden">
          <nav className="w-[13.5rem] shrink-0 border-r border-border-divider bg-panel p-[0.625rem] flex flex-col gap-[0.25rem] overflow-y-auto">
            {GUIDE_TOPICS.map((topic) => {
              const Icon = topic.icon
              const active = guideTopic === topic.id
              return (
                <button
                  key={topic.id}
                  type="button"
                  onClick={() => setGuideTopic(topic.id)}
                  className={`flex items-center gap-[0.5rem] px-[0.75rem] py-[0.5rem] rounded-md text-xs font-medium text-left transition-colors cursor-pointer ${
                    active
                      ? 'bg-accent-soft text-accent-bright font-semibold border-l-2 border-accent'
                      : 'text-foreground-secondary hover:text-foreground-primary hover:bg-interactive-hover'
                  }`}
                >
                  <Icon
                    className={`w-[1em] h-[1em] shrink-0 ${
                      active ? 'text-accent-bright' : 'text-foreground-muted'
                    }`}
                  />
                  <span className="truncate">{t(topic.labelKey)}</span>
                </button>
              )
            })}
          </nav>

          <div className="flex-1 p-[1.25rem] overflow-y-auto min-w-0">
            {renderTopicContent()}
          </div>
        </div>

        {/* Footer */}
        <div className="px-[1.25rem] py-[0.75rem] border-t border-border-divider bg-panel flex items-center justify-between gap-[0.75rem] shrink-0">
          <Button variant="secondary" size="sm" onClick={startTour}>
            <Compass className="w-[1em] h-[1em] mr-[0.375rem] text-accent" />
            {t('onboarding.guide.replayTourBtn')}
          </Button>
          <Button variant="default" size="sm" onClick={closeGuide}>
            {t('onboarding.guide.closeBtn')}
          </Button>
        </div>
      </div>
    </div>
  )
}
