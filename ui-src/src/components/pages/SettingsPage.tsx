import React, { useLayoutEffect, useRef, useState } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { GeneralSettings } from '../settings/GeneralSettings'
import { ConfirmationSettings } from '../settings/ConfirmationSettings'
import { MatchmakingSettings } from '../settings/MatchmakingSettings'
import { PartnerAgencySettings } from '../settings/PartnerAgencySettings'
import { ScenesSettings } from '../settings/ScenesSettings'
import { ChildrenSettings } from '../settings/ChildrenSettings'
import { FertilitySettings } from '../settings/FertilitySettings'
import { AIDialogueSettings } from '../settings/AIDialogueSettings'
import { SkyrimNetSettings } from '../settings/SkyrimNetSettings'
import { CompatibilitySettings } from '../settings/CompatibilitySettings'
import { CheatsSettings } from '../settings/CheatsSettings'
import { SettingsPresetsSection } from '../settings/SettingsPresetsSection'
import { SettingsSearchProvider } from '../settings/SettingsSearchContext'
import { ScrollArea } from '@/components/ui/scroll-area'
import { SearchInput } from '../shared/SearchInput'
import { AppTooltip } from '../shared/AppTooltip'
import { useWindowLayout } from '../layout/WindowLayoutContext'
import { Sliders, Bookmark, HeartHandshake, Baby, Bot, Wrench, Search, X } from 'lucide-react'
import { useTranslation } from '@/i18n'

type SettingsDomainId = 'general' | 'presets' | 'agency' | 'family' | 'ai' | 'debug'

function resolveDomainId(subSection: string | null): SettingsDomainId {
  switch (subSection) {
    case 'general':
    case 'confirmations':
      return 'general'
    case 'presets':
      return 'presets'
    case 'agency':
    case 'matchmaking':
    case 'partnerAgency':
    case 'scenes':
      return 'agency'
    case 'family':
    case 'children':
    case 'fertility':
      return 'family'
    case 'ai':
    case 'aiDialogue':
    case 'skyrimNet':
      return 'ai'
    case 'debug':
    case 'compatibility':
    case 'cheats':
      return 'debug'
    default:
      return 'general'
  }
}

export const SettingsPage: React.FC = () => {
  const { t } = useTranslation()
  const { isNarrow } = useWindowLayout()
  const activeSubSection = useMarasStore((s) => s.activeSubSection)
  const setActiveSubSection = useMarasStore((s) => s.setActiveSubSection)
  const hasSkyrimNet = useMarasStore((s) => Boolean(s.settings.hasSkyrimNet))
  const useLLM = useMarasStore((s) => s.matchmakingSettings.useLLM ?? true)
  const [searchQuery, setSearchQuery] = useState('')
  const [hasNoMatches, setHasNoMatches] = useState(false)
  const resultsRef = useRef<HTMLDivElement>(null)

  const activeDomain = resolveDomainId(activeSubSection)
  const isSearching = searchQuery.trim().length > 0

  useLayoutEffect(() => {
    if (!isSearching) {
      setHasNoMatches(false)
      return
    }
    setHasNoMatches((resultsRef.current?.childElementCount ?? 0) === 0)
  }, [isSearching, searchQuery, hasSkyrimNet, useLLM])

  const domains: Array<{
    id: SettingsDomainId
    label: string
    icon: React.ElementType
  }> = [
    {
      id: 'general',
      label: t('settings.groups.general'),
      icon: Sliders,
    },
    {
      id: 'presets',
      label: t('settings.groups.presets'),
      icon: Bookmark,
    },
    {
      id: 'agency',
      label: t('settings.groups.agency'),
      icon: HeartHandshake,
    },
    {
      id: 'family',
      label: t('settings.groups.family'),
      icon: Baby,
    },
    {
      id: 'ai',
      label: t('settings.groups.ai'),
      icon: Bot,
    },
    {
      id: 'debug',
      label: t('settings.groups.debug'),
      icon: Wrench,
    },
  ]

  const renderDomainContent = (domain: SettingsDomainId) => {
    switch (domain) {
      case 'general':
        return (
          <>
            <GeneralSettings />
            <ConfirmationSettings />
          </>
        )
      case 'presets':
        return <SettingsPresetsSection />
      case 'agency':
        return (
          <>
            <MatchmakingSettings />
            <PartnerAgencySettings />
            <ScenesSettings />
          </>
        )
      case 'family':
        return (
          <>
            <ChildrenSettings />
            <FertilitySettings />
          </>
        )
      case 'ai':
        return (
          <>
            <AIDialogueSettings />
            <SkyrimNetSettings />
          </>
        )
      case 'debug':
        return (
          <>
            <CompatibilitySettings />
            <CheatsSettings />
          </>
        )
    }
  }

  return (
    <div className="flex flex-col h-full w-full gap-[0.875rem] overflow-hidden">
      {/* Live Global Settings Search Bar */}
      <div className="flex flex-wrap items-center justify-between gap-[0.75rem] pb-[0.625rem] border-b border-border-divider shrink-0">
        <div className="flex items-center gap-[0.375rem] flex-1 min-w-[14rem] max-w-[28rem]">
          <SearchInput
            value={searchQuery}
            onChange={setSearchQuery}
            placeholder={t('settings.searchPlaceholder')}
            className="flex-1"
          />
          {isSearching && (
            <AppTooltip content={t('shared.close')}>
              <button
                type="button"
                onClick={() => setSearchQuery('')}
                aria-label={t('shared.close')}
                className="h-[2rem] w-[2rem] shrink-0 inline-flex items-center justify-center rounded-md bg-panel-inset border border-border-subtle text-foreground-muted hover:text-accent-bright hover:border-border-accent transition-colors cursor-pointer"
              >
                <X className="w-[0.95em] h-[0.95em]" />
              </button>
            </AppTooltip>
          )}
        </div>
        {isSearching && (
          <span className="rpg-label cq-hide-narrow">
            {t('settings.searchActiveHint')}
          </span>
        )}
      </div>

      {/* Category Rail (wide) or Compact Wrapping Pills (narrow) + Settings Content */}
      <div className="cq-settings-layout flex-1 min-h-0">
        {/* 5 Consolidated Domain Buttons */}
        <nav
          className={
            isNarrow
              ? 'flex flex-wrap items-center gap-[0.3125rem] pb-[0.5rem] border-b border-border-divider shrink-0'
              : 'flex flex-col gap-[0.25rem] pr-[0.5rem] border-r border-border-divider overflow-y-auto'
          }
          aria-label={t('layout.nav.settings')}
        >
          {domains.map((d) => {
            const Icon = d.icon
            const isActive = !isSearching && activeDomain === d.id
            return (
              <button
                key={d.id}
                type="button"
                onClick={() => {
                  setSearchQuery('')
                  setActiveSubSection(d.id)
                }}
                className={`flex items-center gap-[0.4375rem] text-left rounded-sm text-xs font-semibold border transition-colors cursor-pointer ${
                  isNarrow
                    ? 'px-[0.5625rem] py-[0.3125rem]'
                    : 'px-[0.75rem] py-[0.5625rem]'
                } ${
                  isActive
                    ? 'bg-accent-soft text-accent-bright border-border-strong shadow-glow'
                    : isNarrow
                      ? 'bg-panel-inset text-foreground-secondary border-border-divider hover:border-border-accent hover:text-foreground-primary'
                      : 'bg-transparent text-foreground-secondary border-transparent hover:bg-accent-faint hover:text-foreground-primary'
                }`}
              >
                <Icon
                  className={`w-[1em] h-[1em] shrink-0 ${
                    isActive ? 'text-accent-bright' : 'text-foreground-muted'
                  }`}
                />
                <span className="truncate">{d.label}</span>
              </button>
            )
          })}
        </nav>

        {/* Settings Scroll Canvas */}
        <SettingsSearchProvider query={searchQuery}>
          <ScrollArea className="h-full w-full min-h-0">
            <div className="max-w-[54rem] pb-[2rem]">
              <div ref={resultsRef} className="space-y-[1rem]">
                {isSearching ? (
                  <>
                    <GeneralSettings />
                    <ConfirmationSettings />
                    <SettingsPresetsSection />
                    <MatchmakingSettings />
                    <PartnerAgencySettings />
                    <ScenesSettings />
                    <ChildrenSettings />
                    <FertilitySettings />
                    <AIDialogueSettings />
                    <SkyrimNetSettings />
                    <CompatibilitySettings />
                    <CheatsSettings />
                  </>
                ) : (
                  renderDomainContent(activeDomain)
                )}
              </div>

              {isSearching && hasNoMatches && (
                <div className="obs-plate p-[2rem] text-center flex flex-col items-center gap-[0.625rem]">
                  <Search className="w-[1.5rem] h-[1.5rem] text-foreground-muted opacity-60" />
                  <p className="text-xs text-foreground-secondary">{t('shared.emptyList')}</p>
                </div>
              )}
            </div>
          </ScrollArea>
        </SettingsSearchProvider>
      </div>
    </div>
  )
}
