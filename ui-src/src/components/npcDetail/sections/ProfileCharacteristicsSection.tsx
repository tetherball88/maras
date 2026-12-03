import React from 'react'
import { useTranslation } from '../../../i18n'
import { useMarasStore } from '../../../store/useMarasStore'
import { SocialClass, SkillType, Temperament } from '../../../types'
import { SectionCard } from '../../shared/SectionCard'
import { SelectInput } from '../../shared/SelectInput'
import {
  SocialClassIcon,
  SkillTypeIcon,
  TemperamentIcon,
  getSocialClassLabel,
  getSkillTypeLabel,
  getTemperamentLabel,
} from '../../shared/TraitIcons'
import { Shield } from 'lucide-react'

interface ProfileCharacteristicsSectionProps {
  npcId: string
  className?: string
}

export const ProfileCharacteristicsSection: React.FC<ProfileCharacteristicsSectionProps> = ({
  npcId,
  className = '',
}) => {
  const { t } = useTranslation()
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const updateNPCProfile = useMarasStore((s) => s.updateNPCProfile)
  const npc = npcProfiles.get(npcId)

  if (!npc) return null

  return (
    <SectionCard title={t('npcDetail.characteristics.title')} icon={Shield} className={className}>
      <div className="cq-grid-3 pt-[0.25rem]">
        {/* Social Class Archetype Medallion Card */}
        <div className="p-[0.625rem] rounded-sm bg-panel-inset/75 border border-border-divider flex items-center gap-[0.625rem] min-w-0">
          <span className="medallion medallion-glow w-[2.75rem] h-[2.75rem] shrink-0">
            <SocialClassIcon value={npc.socialClass} size="lg" showTooltip={false} />
          </span>
          <div className="flex-1 min-w-0 space-y-[0.25rem]">
            <label className="rpg-label text-[0.625rem] block truncate">
              {t('npcDetail.characteristics.socialClass')}
            </label>
            <SelectInput
              value={String(npc.socialClass)}
              options={Object.values(SocialClass)
                .filter((v): v is SocialClass => typeof v === 'number')
                .map((val) => ({
                  value: String(val),
                  label: getSocialClassLabel(val),
                  icon: <SocialClassIcon value={val} size="sm" showTooltip={false} />,
                }))}
              onChange={(val) => updateNPCProfile(npcId, { socialClass: parseInt(val) })}
              className="w-full text-xs"
            />
          </div>
        </div>

        {/* Skill Class Archetype Medallion Card */}
        <div className="p-[0.625rem] rounded-sm bg-panel-inset/75 border border-border-divider flex items-center gap-[0.625rem] min-w-0">
          <span className="medallion medallion-glow w-[2.75rem] h-[2.75rem] shrink-0">
            <SkillTypeIcon value={npc.skillType} size="lg" showTooltip={false} />
          </span>
          <div className="flex-1 min-w-0 space-y-[0.25rem]">
            <label className="rpg-label text-[0.625rem] block truncate">
              {t('npcDetail.characteristics.skillType')}
            </label>
            <SelectInput
              value={String(npc.skillType)}
              options={Object.values(SkillType)
                .filter((v): v is SkillType => typeof v === 'number')
                .map((val) => ({
                  value: String(val),
                  label: getSkillTypeLabel(val),
                  icon: <SkillTypeIcon value={val} size="sm" showTooltip={false} />,
                }))}
              onChange={(val) => updateNPCProfile(npcId, { skillType: parseInt(val) })}
              className="w-full text-xs"
            />
          </div>
        </div>

        {/* Temperament Archetype Medallion Card */}
        <div className="p-[0.625rem] rounded-sm bg-panel-inset/75 border border-border-divider flex items-center gap-[0.625rem] min-w-0">
          <span className="medallion medallion-glow w-[2.75rem] h-[2.75rem] shrink-0">
            <TemperamentIcon value={npc.temperament} size="lg" showTooltip={false} />
          </span>
          <div className="flex-1 min-w-0 space-y-[0.25rem]">
            <label className="rpg-label text-[0.625rem] block truncate">
              {t('npcDetail.characteristics.temperament')}
            </label>
            <SelectInput
              value={String(npc.temperament)}
              options={Object.values(Temperament)
                .filter((v): v is Temperament => typeof v === 'number')
                .map((val) => ({
                  value: String(val),
                  label: getTemperamentLabel(val),
                  icon: <TemperamentIcon value={val} size="sm" showTooltip={false} />,
                }))}
              onChange={(val) => updateNPCProfile(npcId, { temperament: parseInt(val) })}
              className="w-full text-xs"
            />
          </div>
        </div>
      </div>
    </SectionCard>
  )
}
