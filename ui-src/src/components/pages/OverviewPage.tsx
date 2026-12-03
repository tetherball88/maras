import React, { useEffect } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { usePropertyStore } from '../../store/usePropertyStore'
import { StatCards } from '../overview/StatCards'
import { HierarchyDisplay } from '../overview/HierarchyDisplay'
import { HouseholdSnapshot } from '../overview/HouseholdSnapshot'
import { ActivityFeed } from '../overview/ActivityFeed'
import { ScrollArea } from '@/components/ui/scroll-area'

export const OverviewPage: React.FC = () => {
  const fetchHouseholdBuffs = useMarasStore((s) => s.fetchHouseholdBuffs)
  const householdBuffs = useMarasStore((s) => s.householdBuffs)
  const propertyData = usePropertyStore((s) => s.data)
  const fetchProperties = usePropertyStore((s) => s.fetchProperties)

  useEffect(() => {
    if (!householdBuffs) {
      fetchHouseholdBuffs()
    }
    if (!propertyData) {
      fetchProperties()
    }
  }, [householdBuffs, fetchHouseholdBuffs, propertyData, fetchProperties])

  return (
    <ScrollArea className="h-full w-full pr-[0.375rem]">
      <div className="space-y-[1.25rem] pb-[1rem]">
        {/* Top Visual Bond Telemetry & Hearth Vitals */}
        <StatCards />

        {/* Focal Centerpiece: Spouse Hierarchy & Affection */}
        <HierarchyDisplay />

        {/* Bottom 2-Column Composition: Bounded Estate Ledger & Glowing Chronicle */}
        <div className="cq-two-col pt-[0.25rem]">
          <HouseholdSnapshot />
          <ActivityFeed limit={15} />
        </div>
      </div>
    </ScrollArea>
  )
}
