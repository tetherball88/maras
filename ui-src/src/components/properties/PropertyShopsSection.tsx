import React from 'react'
import { Store } from 'lucide-react'
import { useTranslation } from '../../i18n'
import { SectionCard } from '../shared/SectionCard'
import { PlayerPropertyItem } from '../../types/property'

interface PropertyShopsSectionProps {
  house: PlayerPropertyItem
}

export const PropertyShopsSection: React.FC<PropertyShopsSectionProps> = ({ house }) => {
  const { t } = useTranslation()
  const { combined, bySpouse } = house.shops

  const shopLabels: Record<string, string> = {
    general: t('properties.shops.general'),
    apothecary: t('properties.shops.apothecary'),
    blacksmith: t('properties.shops.blacksmith'),
    fletcher: t('properties.shops.fletcher'),
    hunter: t('properties.shops.hunter'),
    innkeeper: t('properties.shops.innkeeper'),
    jeweler: t('properties.shops.jeweler'),
    spells: t('properties.shops.spells'),
    tailor: t('properties.shops.tailor'),
  }

  return (
    <SectionCard
      title={t('properties.shops.title')}
      icon={Store}
      subtitle={
        combined.length > 0
          ? t('properties.shops.count', { count: combined.length })
          : undefined
      }
    >
      {bySpouse.length === 0 ? (
        <p className="text-[0.75rem] text-foreground-muted italic">
          {t('properties.shops.empty')}
        </p>
      ) : (
        <div className="space-y-[0.625rem]">
          {/* Combined summary across all housed spouses */}
          <div>
            <div className="text-[0.6875rem] uppercase tracking-wider font-semibold text-foreground-muted mb-[0.25rem]">
              {t('properties.shops.availableHere')}
            </div>
            <div className="flex flex-wrap gap-[0.3rem]">
              {combined.map((shopKey) => (
                <span
                  key={shopKey}
                  className="text-[0.6875rem] font-semibold px-[0.5rem] py-[0.15rem] rounded bg-accent-soft text-accent-bright border border-accent/30"
                >
                  {shopLabels[shopKey] ?? shopKey}
                </span>
              ))}
            </div>
          </div>

          {/* Per-spouse vendor attribution */}
          <div className="space-y-[0.3rem] pt-[0.375rem] border-t border-border-divider">
            {bySpouse.map((sp) => (
              <div
                key={sp.spouseId}
                className="flex flex-wrap items-center justify-between gap-[0.375rem] bg-panel-inset rounded px-[0.5rem] py-[0.3rem] border border-border-divider"
              >
                <span className="text-xs font-medium text-foreground-primary">{sp.spouseName}</span>
                <div className="flex flex-wrap gap-[0.25rem]">
                  {sp.shopTypes.map((st) => (
                    <span
                      key={st}
                      className="text-[0.6875rem] px-[0.4rem] py-[0.075rem] rounded bg-panel border border-border-subtle text-foreground-secondary"
                    >
                      {shopLabels[st] ?? st}
                    </span>
                  ))}
                </div>
              </div>
            ))}
          </div>
        </div>
      )}
    </SectionCard>
  )
}
