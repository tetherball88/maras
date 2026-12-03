import React from 'react'
import {
  LayoutDashboard,
  Home,
  Globe2,
  HeartHandshake,
  Settings,
  Users,
  Baby,
  Building2,
  Zap,
  Sparkles,
  Network,
  Activity,
  Bot,
} from 'lucide-react'

export interface MainTabItem {
  id: 'overview' | 'household' | 'society' | 'matchmaking' | 'settings'
  labelKey: string
  icon: React.ElementType
}

export interface SubTabItem {
  id: string
  labelKey: string
  icon: React.ElementType
  requiresSkyrimNet?: boolean
}

export const mainNavTabs: MainTabItem[] = [
  { id: 'overview', labelKey: 'layout.nav.overview', icon: LayoutDashboard },
  { id: 'household', labelKey: 'layout.nav.household', icon: Home },
  { id: 'society', labelKey: 'layout.nav.society', icon: Globe2 },
  { id: 'matchmaking', labelKey: 'layout.nav.matchmaking', icon: HeartHandshake },
  { id: 'settings', labelKey: 'layout.nav.settings', icon: Settings },
]

export const subNavConfig: Record<string, SubTabItem[]> = {
  household: [
    { id: 'all', labelKey: 'layout.subNav.household.all', icon: Users },
    { id: 'children', labelKey: 'layout.subNav.household.children', icon: Baby },
    { id: 'properties', labelKey: 'layout.subNav.household.properties', icon: Building2 },
    { id: 'buffs', labelKey: 'layout.subNav.household.buffs', icon: Zap },
  ],
  society: [
    { id: 'allPairs', labelKey: 'layout.subNav.society.couples', icon: Sparkles },
    { id: 'browse', labelKey: 'layout.subNav.society.people', icon: Network },
    { id: 'activity', labelKey: 'layout.subNav.society.chronicle', icon: Activity },
  ],
  matchmaking: [
    { id: 'manualMatch', labelKey: 'layout.subNav.matchmaking.manualMatch', icon: Sparkles },
    {
      id: 'llmMatch',
      labelKey: 'layout.subNav.matchmaking.llmMatch',
      icon: Bot,
      requiresSkyrimNet: true,
    },
    { id: 'adoption', labelKey: 'layout.subNav.matchmaking.adoption', icon: Baby },
  ],
}
