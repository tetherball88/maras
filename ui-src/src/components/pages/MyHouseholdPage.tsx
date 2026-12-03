import React, { Suspense } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { PartnerList } from '../partners/PartnerList'
import { ChildrenList } from '../partners/ChildrenList'
import { HouseholdBuffsPage } from '../partners/HouseholdBuffsPage'
import { useTranslation } from '../../i18n'

const PropertiesPage = React.lazy(() =>
  import('../properties/PropertiesPage').then((m) => ({ default: m.PropertiesPage })),
)

export const MyHouseholdPage: React.FC = () => {
  const { t } = useTranslation()
  const activeSubSection = useMarasStore((s) => s.activeSubSection)

  const renderContent = () => {
    switch (activeSubSection) {
      case 'children':
        return <ChildrenList />
      case 'buffs':
        return <HouseholdBuffsPage />
      case 'properties':
        return (
          <Suspense
            fallback={
              <div className="flex-1 flex items-center justify-center text-xs text-foreground-muted">
                {t('properties.loadingView')}
              </div>
            }
          >
            <PropertiesPage />
          </Suspense>
        )
      default:
        return <PartnerList />
    }
  }

  return (
    <div className="flex h-full w-full gap-[1rem] overflow-hidden">
      {renderContent()}
    </div>
  )
}
