import React, { useState, useEffect, useMemo } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { BuffCard, getBuffCategoryLabel } from './BuffCard'
import { AmberRule } from '../shared/AmberRule'
import { ScrollArea } from '@/components/ui/scroll-area'
import { Switch } from '@/components/ui/switch'
import { Input } from '@/components/ui/input'
import { Shield, Swords, Search, RotateCw, EyeOff } from 'lucide-react'
import { useTranslation } from '../../i18n'

export const HouseholdBuffsPage: React.FC = () => {
  const { t, revision } = useTranslation()
  const householdBuffs = useMarasStore((s) => s.householdBuffs)
  const isLoadingBuffs = useMarasStore((s) => s.isLoadingBuffs)
  const fetchHouseholdBuffs = useMarasStore((s) => s.fetchHouseholdBuffs)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)

  const [searchQuery, setSearchQuery] = useState('')
  const [hideInactive, setHideInactive] = useState(false)

  useEffect(() => {
    fetchHouseholdBuffs()
  }, [fetchHouseholdBuffs])

  const permanentBuffs = householdBuffs?.permanentBuffs || []
  const followerBuffs = householdBuffs?.followerBuffs || []

  const filterAndSort = (buffs: typeof permanentBuffs) => {
    void revision
    return buffs
      .filter((b) => {
        if (hideInactive && !b.isActive) return false
        if (!searchQuery.trim()) return true

        const q = searchQuery.toLowerCase().trim()
        const matchesName = b.name.toLowerCase().includes(q)
        const matchesCategory =
          b.category.toLowerCase().includes(q) ||
          getBuffCategoryLabel(b.category).toLowerCase().includes(q)
        const matchesDesc = b.description.toLowerCase().includes(q)
        const matchesContributor = b.contributors.some((c) => c.name.toLowerCase().includes(q))
        const matchesPotential = b.potentialSpouses?.some((p) => p.name.toLowerCase().includes(q))

        return (
          matchesName || matchesCategory || matchesDesc || matchesContributor || matchesPotential
        )
      })
      .sort((a, b) => {
        if (a.isActive !== b.isActive) return a.isActive ? -1 : 1
        return a.name.localeCompare(b.name)
      })
  }

  const filteredPermanent = useMemo(
    () => filterAndSort(permanentBuffs),
    [permanentBuffs, searchQuery, hideInactive, revision],
  )

  const filteredFollower = useMemo(
    () => filterAndSort(followerBuffs),
    [followerBuffs, searchQuery, hideInactive, revision],
  )

  const activePermCount =
    householdBuffs?.activePermanentCount ?? permanentBuffs.filter((b) => b.isActive).length
  const activeFollCount =
    householdBuffs?.activeFollowerCount ?? followerBuffs.filter((b) => b.isActive).length

  return (
    <div className="flex flex-col h-full w-full gap-[0.875rem] overflow-hidden">
      {/* Compact Telemetry & Filter Header */}
      <div className="flex flex-wrap items-center justify-between gap-[0.75rem] pb-[0.625rem] border-b border-border-divider shrink-0">
        <div className="flex items-center gap-[1rem] flex-wrap text-xs">
          <div className="flex items-center gap-[0.375rem]">
            <Shield className="w-[0.95em] h-[0.95em] text-accent" />
            <span className="text-foreground-secondary">
              {t('household.buffs.permanentStatLabel')}
            </span>
            <span className="rpg-num text-accent-bright">
              {activePermCount} / {permanentBuffs.length}
            </span>
          </div>
          <span className="text-border-subtle">|</span>
          <div className="flex items-center gap-[0.375rem]">
            <Swords className="w-[0.95em] h-[0.95em] text-accent" />
            <span className="text-foreground-secondary">
              {t('household.buffs.followerStatLabel')}
            </span>
            <span className="rpg-num text-accent-bright">
              {activeFollCount} / {followerBuffs.length}
            </span>
          </div>
        </div>

        <div className="flex items-center gap-[0.625rem] flex-wrap">
          <div className="relative w-[14rem]">
            <Search className="absolute left-[0.625rem] top-1/2 -translate-y-1/2 w-[0.9em] h-[0.9em] text-foreground-muted" />
            <Input
              value={searchQuery}
              onChange={(e) => setSearchQuery(e.target.value)}
              placeholder={t('household.buffs.searchPlaceholder')}
              className="pl-[2rem] h-[2rem] text-xs bg-panel-inset border-border-divider"
            />
          </div>

          <label className="flex items-center gap-[0.4375rem] text-xs text-foreground-secondary cursor-pointer select-none">
            <EyeOff className="w-[0.9em] h-[0.9em] text-foreground-muted" />
            <span>{t('household.buffs.hideInactive')}</span>
            <Switch checked={hideInactive} onCheckedChange={setHideInactive} />
          </label>

          <button
            type="button"
            onClick={() => fetchHouseholdBuffs()}
            disabled={isLoadingBuffs}
            className="inline-flex items-center gap-[0.3125rem] px-[0.625rem] h-[2rem] rounded-sm border border-border-subtle bg-panel text-xs font-semibold text-foreground-secondary hover:border-border-accent hover:text-accent-bright transition-colors cursor-pointer"
          >
            <RotateCw
              className={`w-[0.9em] h-[0.9em] ${isLoadingBuffs ? 'animate-spin text-accent' : ''}`}
            />
            <span>{t('household.buffs.refreshButton')}</span>
          </button>
        </div>
      </div>

      {/* Main Scrollable Content */}
      <ScrollArea className="flex-1 min-h-0 h-full pr-[0.375rem]">
        <div className="space-y-[1.25rem] pb-[1.5rem]">
          {/* Section 1: Permanent Buffs */}
          <section className="space-y-[0.625rem]">
            <div className="flex items-center justify-between gap-[0.5rem] flex-wrap">
              <div className="flex items-center gap-[0.5rem]">
                <Shield className="w-[0.95em] h-[0.95em] text-accent" />
                <h2 className="rpg-title text-xs text-accent-bright">
                  {t('household.buffs.permanentSectionTitle')}
                </h2>
                <span className="text-xs rpg-num text-foreground-muted">
                  ({filteredPermanent.length})
                </span>
              </div>
              <span className="text-[0.6875rem] text-foreground-muted">
                {t('household.buffs.permanentSectionHint')}
              </span>
            </div>
            <AmberRule variant="left" />

            {filteredPermanent.length > 0 ? (
              <div className="cq-buffs-grid items-stretch">
                {filteredPermanent.map((buff) => (
                  <BuffCard key={buff.id} buff={buff} onNpcClick={openNpcDetail} />
                ))}
              </div>
            ) : (
              <div className="p-[1.25rem] text-center obs-plate text-xs text-foreground-muted">
                {t('household.buffs.emptyPermanent')}
              </div>
            )}
          </section>

          {/* Section 2: Follower Buffs */}
          <section className="space-y-[0.625rem]">
            <div className="flex items-center justify-between gap-[0.5rem] flex-wrap">
              <div className="flex items-center gap-[0.5rem]">
                <Swords className="w-[0.95em] h-[0.95em] text-accent" />
                <h2 className="rpg-title text-xs text-accent-bright">
                  {t('household.buffs.followerSectionTitle')}
                </h2>
                <span className="text-xs rpg-num text-foreground-muted">
                  ({filteredFollower.length})
                </span>
              </div>
              <span className="text-[0.6875rem] text-foreground-muted">
                {t('household.buffs.followerSectionHint')}
              </span>
            </div>
            <AmberRule variant="left" />

            {filteredFollower.length > 0 ? (
              <div className="cq-buffs-grid items-stretch">
                {filteredFollower.map((buff) => (
                  <BuffCard key={buff.id} buff={buff} onNpcClick={openNpcDetail} />
                ))}
              </div>
            ) : (
              <div className="p-[1.25rem] text-center obs-plate text-xs text-foreground-muted">
                {t('household.buffs.emptyFollower')}
              </div>
            )}
          </section>
        </div>
      </ScrollArea>
    </div>
  )
}
