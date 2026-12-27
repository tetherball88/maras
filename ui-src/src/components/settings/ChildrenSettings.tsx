import React, { useState } from 'react'
import { useMarasStore } from '../../store/useMarasStore'
import { useTranslation } from '../../i18n'
import { SettingRow } from './SettingRow'
import { ToggleSwitch } from '../shared/ToggleSwitch'
import { SliderInput } from '../shared/SliderInput'
import { AppTooltip } from '../shared/AppTooltip'
import { TechnicalBadge } from '../shared/TechnicalBadge'
import { SettingsSectionCard } from './SettingsSectionCard'
import { SettingsFamilyScanBlock } from './SettingsFamilyScanBlock'
import {
  confirmIgnoreModQuestProtection,
  confirmUnblockChildProtection,
} from '../../utils/childProtectionModals'
import {
  Baby,
  Ban,
  ChevronDown,
  ChevronRight,
  ExternalLink,
  GraduationCap,
  RotateCcw,
  ShieldAlert,
  ShieldOff,
  Sparkles,
} from 'lucide-react'

export const ChildrenSettings: React.FC = () => {
  const { t, tp } = useTranslation()
  const settings = useMarasStore((s) => s.settings)
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const updateSetting = useMarasStore((s) => s.updateSetting)
  const openNpcDetail = useMarasStore((s) => s.openNpcDetail)
  const setChildQuestProtectionUnblocked = useMarasStore((s) => s.setChildQuestProtectionUnblocked)
  const setModQuestProtectionIgnored = useMarasStore((s) => s.setModQuestProtectionIgnored)
  const [protectedListOpen, setProtectedListOpen] = useState(false)
  const trainingDays = settings.childTrainingDurationDays ?? 14
  const trainingCost = settings.childTrainingCost ?? 2000
  const canSpawnAdultActors =
    settings.hasAdultChildSpawner ??
    Boolean(settings.hasMorwha || settings.hasFmr || settings.hasBeeingFemale)
  const familyEnabled = settings.enableAutonomousFamilyLifecycle ?? true
  const allowVanillaChildren = settings.autonomousFamilyAllowVanillaChildren ?? true
  const allowAdoptFjotra = settings.allowAdoptFjotraAfterQuest ?? false
  const protectModdedQuests = settings.protectChildrenInModdedQuests ?? true
  const protectedChildren = settings.questProtectedChildren ?? []
  const unblockedChildren = settings.unblockedChildren ?? []
  const ignoredQuests = settings.ignoredProtectionQuests ?? []
  const overrideCount = unblockedChildren.length + ignoredQuests.length
  const familyIntervalDays = settings.familyLifecycleIntervalDays ?? 14
  const maxChildrenPerCouple = settings.maxChildrenPerNpcCouple ?? 2
  const nativePregDays = settings.nativePregnancyDays ?? 7
  const nativeInfDays = settings.nativeInfancyDays ?? 7
  const minTrainingAgeDays = settings.minChildDaysBeforeAutonomousTraining ?? 21

  return (
    <>
      <SettingsSectionCard title={t('settings.children.autonomousFamilyTitle')} icon={Sparkles}>
        <SettingRow
          label={t('settings.children.enableAutonomousFamilyLabel')}
          description={t('settings.children.enableAutonomousFamilyDesc')}
        >
          <ToggleSwitch
            checked={familyEnabled}
            onChange={(val) => updateSetting('enableAutonomousFamilyLifecycle', val)}
          />
        </SettingRow>

        <SettingRow
          label={t('settings.children.allowPlayerPartnerSideChildrenLabel')}
          description={t('settings.children.allowPlayerPartnerSideChildrenDesc')}
        >
          <ToggleSwitch
            checked={settings.autonomousFamilyAllowPlayerPartnerSideChildren ?? true}
            onChange={(val) => updateSetting('autonomousFamilyAllowPlayerPartnerSideChildren', val)}
          />
        </SettingRow>

        <SettingRow
          label={t('settings.children.allowAutonomousTrainingLabel')}
          description={t('settings.children.allowAutonomousTrainingDesc')}
        >
          {canSpawnAdultActors ? (
            <ToggleSwitch
              checked={settings.autonomousFamilyAllowTraining ?? true}
              onChange={(val) => updateSetting('autonomousFamilyAllowTraining', val)}
            />
          ) : (
            <AppTooltip content={t('npcDetail.childResidence.trainingRequiresSpawnerTooltip')}>
              <span className="inline-flex">
                <ToggleSwitch
                  checked={false}
                  disabled
                  onChange={() => {}}
                />
              </span>
            </AppTooltip>
          )}
        </SettingRow>

        <SettingRow
          label={t('settings.children.allowVanillaChildrenTrainingLabel')}
          description={t('settings.children.allowVanillaChildrenTrainingDesc')}
        >
          {canSpawnAdultActors ? (
            <ToggleSwitch
              checked={allowVanillaChildren}
              onChange={(val) => updateSetting('autonomousFamilyAllowVanillaChildren', val)}
            />
          ) : (
            <AppTooltip content={t('npcDetail.childResidence.trainingRequiresSpawnerTooltip')}>
              <span className="inline-flex">
                <ToggleSwitch
                  checked={false}
                  disabled
                  onChange={() => {}}
                />
              </span>
            </AppTooltip>
          )}
        </SettingRow>

        <SettingRow
          label={t('settings.children.allowAdoptFjotraAfterQuestLabel')}
          description={t('settings.children.allowAdoptFjotraAfterQuestDesc')}
        >
          <ToggleSwitch
            checked={allowAdoptFjotra}
            onChange={(val) => updateSetting('allowAdoptFjotraAfterQuest', val)}
          />
        </SettingRow>

        <SettingRow
          label={t('settings.children.protectChildrenInModdedQuestsLabel')}
          description={t('settings.children.protectChildrenInModdedQuestsDesc')}
        >
          <ToggleSwitch
            checked={protectModdedQuests}
            onChange={(val) => updateSetting('protectChildrenInModdedQuests', val)}
          />
        </SettingRow>

        <div className="my-[0.375rem] rounded-sm border border-border-divider bg-panel-inset/60">
          <button
            type="button"
            onClick={() => setProtectedListOpen((prev) => !prev)}
            className="w-full px-[0.75rem] py-[0.5rem] flex items-center justify-between gap-[0.5rem] text-left hover:bg-interactive-hover transition-colors cursor-pointer"
          >
            <div className="flex items-center gap-[0.5rem] min-w-0">
              <ShieldAlert className="w-[1rem] h-[1rem] text-status-warning shrink-0" />
              <div className="min-w-0">
                <div className="text-xs font-semibold text-foreground-primary flex items-center gap-[0.375rem] flex-wrap">
                  <span>{tp('settings.children.protectedChildrenTitle', protectedChildren.length)}</span>
                  {overrideCount > 0 && (
                    <span className="px-[0.3125rem] py-[0.0625rem] rounded-sm text-[0.625rem] font-semibold bg-accent-soft text-accent-bright border border-border-strong">
                      {tp('settings.children.protectedOverridesBadge', overrideCount)}
                    </span>
                  )}
                </div>
                <div className="text-[0.6875rem] text-foreground-muted truncate">
                  {t('settings.children.protectedChildrenSubtitle')}
                </div>
              </div>
            </div>
            {protectedListOpen ? (
              <ChevronDown className="w-[1rem] h-[1rem] text-foreground-muted shrink-0" />
            ) : (
              <ChevronRight className="w-[1rem] h-[1rem] text-foreground-muted shrink-0" />
            )}
          </button>

          {protectedListOpen && (
            <div className="px-[0.75rem] pb-[0.625rem] pt-[0.375rem] border-t border-border-divider space-y-[0.5rem]">
              {!allowVanillaChildren && (
                <div className="p-[0.5rem] rounded-sm bg-status-warning-soft border border-status-warning/35 text-[0.6875rem] text-status-warning">
                  {t('settings.children.protectedChildrenVanillaOffNotice')}
                </div>
              )}

              {protectedChildren.length === 0 ? (
                <div className="text-[0.6875rem] text-foreground-muted italic py-[0.25rem]">
                  {t('settings.children.protectedChildrenEmpty')}
                </div>
              ) : (
                <div className="max-h-[14rem] overflow-y-auto space-y-[0.3125rem] pr-[0.25rem]">
                  {protectedChildren.map((item) => (
                    <div
                      key={item.formId}
                      className="p-[0.5rem] rounded-sm border border-border-subtle bg-panel flex items-start justify-between gap-[0.5rem] text-xs"
                    >
                      <div className="min-w-0 space-y-[0.125rem]">
                        <div className="flex items-center gap-[0.375rem] flex-wrap">
                          <span className="font-semibold text-foreground-primary">{item.name}</span>
                          <TechnicalBadge formId={item.formId} pluginName={item.pluginName} />
                          {item.isPermanent && (
                            <span className="px-[0.3125rem] py-[0.0625rem] rounded-sm text-[0.625rem] font-semibold bg-status-warning-soft text-status-warning border border-status-warning/40">
                              {t('settings.children.protectedChildrenPermanentBadge')}
                            </span>
                          )}
                        </div>
                        <div className="text-[0.6875rem] text-status-warning">{item.reason}</div>
                      </div>
                      <div className="flex items-center gap-[0.25rem] shrink-0">
                        {item.canIgnoreQuest && item.activeQuestKey && (
                          <AppTooltip content={t('settings.children.ignoreQuestTooltip')}>
                            <button
                              type="button"
                              onClick={() =>
                                confirmIgnoreModQuestProtection({
                                  questKey: item.activeQuestKey!,
                                  questLabel: item.activeQuestLabel || item.questCode || item.activeQuestKey!,
                                  t,
                                  onConfirm: () =>
                                    setModQuestProtectionIgnored(
                                      item.activeQuestKey!,
                                      item.activeQuestLabel || item.questCode || item.activeQuestKey!,
                                      true,
                                    ),
                                })
                              }
                              className="inline-flex items-center gap-[0.25rem] px-[0.375rem] py-[0.1875rem] rounded-sm text-[0.6875rem] font-semibold border border-border-subtle bg-panel-inset text-foreground-secondary hover:text-status-warning hover:border-status-warning/40 transition-colors cursor-pointer"
                            >
                              <Ban className="w-[0.875em] h-[0.875em]" />
                              <span>{t('settings.children.ignoreQuestButton')}</span>
                            </button>
                          </AppTooltip>
                        )}
                        <AppTooltip content={t('settings.children.unblockChildTooltip')}>
                          <button
                            type="button"
                            onClick={() =>
                              confirmUnblockChildProtection({
                                childId: item.formId,
                                childName: item.name,
                                reason: item.reason,
                                isPermanent: item.isPermanent,
                                t,
                                onConfirm: () => setChildQuestProtectionUnblocked(item.formId, true),
                              })
                            }
                            className="inline-flex items-center gap-[0.25rem] px-[0.375rem] py-[0.1875rem] rounded-sm text-[0.6875rem] font-semibold border border-status-warning/40 bg-status-warning-soft text-status-warning hover:bg-status-warning/20 transition-colors cursor-pointer"
                          >
                            <ShieldOff className="w-[0.875em] h-[0.875em]" />
                            <span>{t('settings.children.unblockChildButton')}</span>
                          </button>
                        </AppTooltip>
                        <AppTooltip content={t('settings.children.protectedChildrenInspectTooltip')}>
                          <button
                            type="button"
                            onClick={() => openNpcDetail(item.formId)}
                            className="p-[0.25rem] rounded-sm text-foreground-muted hover:text-accent hover:bg-panel-inset transition-colors cursor-pointer shrink-0"
                            aria-label={t('settings.children.protectedChildrenInspectTooltip')}
                          >
                            <ExternalLink className="w-[0.875em] h-[0.875em]" />
                          </button>
                        </AppTooltip>
                      </div>
                    </div>
                  ))}
                </div>
              )}

              {unblockedChildren.length > 0 && (
                <div className="pt-[0.375rem] border-t border-border-divider space-y-[0.3125rem]">
                  <div className="text-[0.6875rem] font-semibold text-foreground-secondary uppercase tracking-wider">
                    {tp('settings.children.unblockedChildrenTitle', unblockedChildren.length)}
                  </div>
                  <div className="max-h-[10rem] overflow-y-auto space-y-[0.25rem] pr-[0.25rem]">
                    {unblockedChildren.map((item) => (
                      <div
                        key={item.formId}
                        className="p-[0.4375rem] rounded-sm border border-border-subtle bg-panel flex items-start justify-between gap-[0.5rem] text-xs"
                      >
                        <div className="min-w-0 space-y-[0.125rem]">
                          <div className="flex items-center gap-[0.375rem] flex-wrap">
                            <span className="font-semibold text-foreground-primary">{item.name}</span>
                            <TechnicalBadge formId={item.formId} pluginName={item.pluginName} />
                          </div>
                          {item.underlyingReason ? (
                            <div className="text-[0.6875rem] text-foreground-muted">{item.underlyingReason}</div>
                          ) : (
                            <div className="text-[0.6875rem] text-foreground-muted italic">
                              {t('settings.children.unblockedNoActiveRule')}
                            </div>
                          )}
                        </div>
                        <div className="flex items-center gap-[0.25rem] shrink-0">
                          <AppTooltip content={t('settings.children.restoreProtectionTooltip')}>
                            <button
                              type="button"
                              onClick={() => setChildQuestProtectionUnblocked(item.formId, false)}
                              className="inline-flex items-center gap-[0.25rem] px-[0.375rem] py-[0.1875rem] rounded-sm text-[0.6875rem] font-semibold border border-border-subtle bg-panel-inset text-foreground-secondary hover:text-accent-bright hover:border-border-strong transition-colors cursor-pointer"
                            >
                              <RotateCcw className="w-[0.875em] h-[0.875em]" />
                              <span>{t('settings.children.restoreButton')}</span>
                            </button>
                          </AppTooltip>
                          {npcProfiles.has(item.formId) && (
                            <AppTooltip content={t('settings.children.protectedChildrenInspectTooltip')}>
                              <button
                                type="button"
                                onClick={() => openNpcDetail(item.formId)}
                                className="p-[0.25rem] rounded-sm text-foreground-muted hover:text-accent hover:bg-panel-inset transition-colors cursor-pointer shrink-0"
                                aria-label={t('settings.children.protectedChildrenInspectTooltip')}
                              >
                                <ExternalLink className="w-[0.875em] h-[0.875em]" />
                              </button>
                            </AppTooltip>
                          )}
                        </div>
                      </div>
                    ))}
                  </div>
                </div>
              )}

              {ignoredQuests.length > 0 && (
                <div className="pt-[0.375rem] border-t border-border-divider space-y-[0.3125rem]">
                  <div className="text-[0.6875rem] font-semibold text-foreground-secondary uppercase tracking-wider">
                    {tp('settings.children.ignoredQuestsTitle', ignoredQuests.length)}
                  </div>
                  <div className="max-h-[10rem] overflow-y-auto space-y-[0.25rem] pr-[0.25rem]">
                    {ignoredQuests.map((item) => (
                      <div
                        key={item.questKey}
                        className="p-[0.4375rem] rounded-sm border border-border-subtle bg-panel flex items-center justify-between gap-[0.5rem] text-xs"
                      >
                        <div className="min-w-0">
                          <div className="font-semibold text-foreground-primary truncate">{item.label}</div>
                          <div className="text-[0.625rem] font-mono text-foreground-muted truncate">
                            {item.questKey}
                          </div>
                        </div>
                        <AppTooltip content={t('settings.children.restoreQuestTooltip')}>
                          <button
                            type="button"
                            onClick={() => setModQuestProtectionIgnored(item.questKey, item.label, false)}
                            className="inline-flex items-center gap-[0.25rem] px-[0.375rem] py-[0.1875rem] rounded-sm text-[0.6875rem] font-semibold border border-border-subtle bg-panel-inset text-foreground-secondary hover:text-accent-bright hover:border-border-strong transition-colors cursor-pointer shrink-0"
                          >
                            <RotateCcw className="w-[0.875em] h-[0.875em]" />
                            <span>{t('settings.children.restoreButton')}</span>
                          </button>
                        </AppTooltip>
                      </div>
                    ))}
                  </div>
                </div>
              )}
            </div>
          )}
        </div>

        <SettingRow
          label={t('settings.children.familyIntervalLabel')}
          description={tp('settings.children.familyIntervalDesc', familyIntervalDays)}
        >
          <SliderInput
            value={familyIntervalDays}
            min={3}
            max={365}
            step={1}
            unit={t('settings.children.unitDaysShort')}
            onChange={(val) => updateSetting('familyLifecycleIntervalDays', Math.round(val))}
          />
        </SettingRow>

        <SettingRow
          label={t('settings.children.maxChildrenPerCoupleLabel')}
          description={tp('settings.children.maxChildrenPerCoupleDesc', maxChildrenPerCouple)}
        >
          <SliderInput
            value={maxChildrenPerCouple}
            min={1}
            max={6}
            step={1}
            onChange={(val) => updateSetting('maxChildrenPerNpcCouple', Math.round(val))}
          />
        </SettingRow>

        <SettingRow
          label={t('settings.children.nativePregnancyDaysLabel')}
          description={tp('settings.children.nativePregnancyDaysDesc', nativePregDays)}
        >
          <SliderInput
            value={nativePregDays}
            min={1}
            max={365}
            step={1}
            unit={t('settings.children.unitDaysShort')}
            onChange={(val) => updateSetting('nativePregnancyDays', Math.round(val))}
          />
        </SettingRow>

        <SettingRow
          label={t('settings.children.nativeInfancyDaysLabel')}
          description={tp('settings.children.nativeInfancyDaysDesc', nativeInfDays)}
        >
          <SliderInput
            value={nativeInfDays}
            min={1}
            max={365}
            step={1}
            unit={t('settings.children.unitDaysShort')}
            onChange={(val) => updateSetting('nativeInfancyDays', Math.round(val))}
          />
        </SettingRow>

        <SettingRow
          label={t('settings.children.minDaysBeforeAutonomousTrainingLabel')}
          description={tp('settings.children.minDaysBeforeAutonomousTrainingDesc', minTrainingAgeDays)}
        >
          <SliderInput
            value={minTrainingAgeDays}
            min={1}
            max={730}
            step={1}
            unit={t('settings.children.unitDaysShort')}
            onChange={(val) => updateSetting('minChildDaysBeforeAutonomousTraining', Math.round(val))}
          />
        </SettingRow>

        <SettingsFamilyScanBlock />
      </SettingsSectionCard>

      <SettingsSectionCard title={t('settings.children.trainingTitle')} icon={GraduationCap}>
        <SettingRow
          label={t('settings.children.trainingDurationLabel')}
          description={tp('settings.children.trainingDurationDesc', trainingDays)}
        >
          <SliderInput
            value={trainingDays}
            min={1}
            max={730}
            step={1}
            unit={t('settings.children.unitDaysShort')}
            onChange={(val) => updateSetting('childTrainingDurationDays', Math.round(val))}
          />
        </SettingRow>

        <SettingRow
          label={t('settings.children.trainingCostLabel')}
          description={t('settings.children.trainingCostDesc', { cost: trainingCost })}
        >
          <SliderInput
            value={trainingCost}
            min={0}
            max={10000}
            step={100}
            unit={t('settings.children.unitGoldShort')}
            onChange={(val) => updateSetting('childTrainingCost', Math.round(val))}
          />
        </SettingRow>

        <SettingRow
          label={t('settings.children.requireFactionLabel')}
          description={t('settings.children.requireFactionDesc')}
        >
          <ToggleSwitch
            checked={settings.childTrainingRequireFaction ?? true}
            onChange={(val) => updateSetting('childTrainingRequireFaction', val)}
          />
        </SettingRow>
      </SettingsSectionCard>

      <SettingsSectionCard title={t('settings.children.petAndCustodyTitle')} icon={Baby}>
        <SettingRow
          label={t('settings.children.groupFamilyUnitHousingLabel')}
          description={t('settings.children.groupFamilyUnitHousingDesc')}
        >
          <ToggleSwitch
            checked={settings.groupFamilyUnitHousing ?? true}
            onChange={(val) => updateSetting('groupFamilyUnitHousing', val)}
          />
        </SettingRow>

        <SettingRow
          label={t('settings.children.globalBanCritterLabel')}
          description={t('settings.children.globalBanCritterDesc')}
        >
          <ToggleSwitch
            checked={!!settings.globalBanCritter}
            onChange={(val) => updateSetting('globalBanCritter' as any, val)}
          />
        </SettingRow>

        <SettingRow
          label={t('settings.children.globalBanPetLabel')}
          description={t('settings.children.globalBanPetDesc')}
        >
          <ToggleSwitch
            checked={!!settings.globalBanPet}
            onChange={(val) => updateSetting('globalBanPet' as any, val)}
          />
        </SettingRow>

        <SettingRow
          label={t('settings.children.prioritizeBioParentLabel')}
          description={t('settings.children.prioritizeBioParentDesc')}
        >
          <ToggleSwitch
            checked={settings.childCustodyPrioritizeBioParent !== false}
            onChange={(val) => updateSetting('childCustodyPrioritizeBioParent' as any, val)}
          />
        </SettingRow>

        <SettingRow
          label={t('settings.children.genderCustodyLabel')}
          description={t('settings.children.genderCustodyDesc')}
        >
          <select
            value={settings.childCustodyGenderPolicy ?? 0}
            onChange={(e) =>
              updateSetting('childCustodyGenderPolicy' as any, parseInt(e.target.value, 10))
            }
            className="min-w-[13rem] w-auto bg-panel-inset text-foreground-primary text-xs border border-border-subtle rounded px-[0.5rem] py-[0.25rem] focus:outline-none focus:border-border-accent"
          >
            <option value={0}>{t('settings.children.custodyStayMother')}</option>
            <option value={1}>{t('settings.children.custodyStayFather')}</option>
          </select>
        </SettingRow>

        <SettingRow
          label={t('settings.children.playerCustodyLabel')}
          description={t('settings.children.playerCustodyDesc')}
        >
          <select
            value={settings.childCustodyPlayerPolicy ?? 0}
            onChange={(e) =>
              updateSetting('childCustodyPlayerPolicy' as any, parseInt(e.target.value, 10))
            }
            className="min-w-[13rem] w-auto bg-panel-inset text-foreground-primary text-xs border border-border-subtle rounded px-[0.5rem] py-[0.25rem] focus:outline-none focus:border-border-accent"
          >
            <option value={0}>{t('settings.children.custodyUseGender')}</option>
            <option value={1}>{t('settings.children.custodyAlwaysPlayer')}</option>
            <option value={2}>{t('settings.children.custodyNeverPlayer')}</option>
          </select>
        </SettingRow>
      </SettingsSectionCard>
    </>
  )
}
