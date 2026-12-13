import React from 'react'
import { Baby, Check, GraduationCap, User } from 'lucide-react'
import { FamilyLifecycleSuggestion } from '../../types'
import { useTranslation } from '../../i18n'

interface FamilyLifecycleResultsListProps {
  suggestions: FamilyLifecycleSuggestion[]
  onToggleSelected: (id: string) => void
  onApplySingle: (id: string) => void
}

export const FamilyLifecycleResultsList: React.FC<FamilyLifecycleResultsListProps> = ({
  suggestions,
  onToggleSelected,
  onApplySingle,
}) => {
  const { t } = useTranslation()

  return (
    <div className="flex-1 min-h-0 overflow-y-auto pr-[0.375rem] space-y-[0.75rem]">
      {suggestions.map((item) => {
        const isBirth = item.kind === 'birth'
        return (
          <div
            key={item.id}
            className={`p-[0.875rem] rounded-lg border flex flex-col gap-[0.625rem] transition-all ${
              item.selected
                ? 'bg-panel-raised border-border-accent shadow-sm'
                : 'bg-panel-inset border-border-divider opacity-70'
            }`}
          >
            {/* Top Row */}
            <div className="flex flex-wrap items-start justify-between gap-[0.5rem]">
              <div className="flex items-start gap-[0.625rem] min-w-0 flex-1">
                <button
                  type="button"
                  onClick={() => onToggleSelected(item.id)}
                  className={`mt-[0.1875rem] w-[1.25rem] h-[1.25rem] rounded flex items-center justify-center transition-all cursor-pointer border flex-shrink-0 ${
                    item.selected
                      ? 'bg-accent border-accent text-panel font-bold shadow-sm'
                      : 'bg-panel-inset border-border-divider hover:border-accent/60 text-transparent'
                  }`}
                >
                  <Check className="w-[0.875rem] h-[0.875rem] stroke-[3]" />
                </button>

                <div className="min-w-0 flex-1 space-y-[0.375rem]">
                  {isBirth ? (
                    <div className="flex items-center gap-[0.375rem] flex-wrap">
                      <div className="inline-flex items-center gap-[0.375rem] bg-panel-inset px-[0.5rem] py-[0.25rem] rounded border border-border-subtle max-w-full">
                        <User className="w-[0.875em] h-[0.875em] text-accent flex-shrink-0" />
                        <span className="text-xs font-bold text-accent truncate">
                          {item.motherName || item.motherFormId}
                        </span>
                        {item.motherFormId && (
                          <span className="text-[0.625rem] text-foreground-muted font-mono font-normal flex-shrink-0">
                            {item.motherFormId}
                          </span>
                        )}
                      </div>

                      <span className="text-accent-bright font-bold text-xs flex-shrink-0">+</span>

                      <div className="inline-flex items-center gap-[0.375rem] bg-panel-inset px-[0.5rem] py-[0.25rem] rounded border border-border-subtle max-w-full">
                        <User className="w-[0.875em] h-[0.875em] text-accent flex-shrink-0" />
                        <span className="text-xs font-bold text-foreground-primary truncate">
                          {item.fatherName || item.fatherFormId}
                        </span>
                        {!item.isMaskedSecret && item.fatherFormId && (
                          <span className="text-[0.625rem] text-foreground-muted font-mono font-normal flex-shrink-0">
                            {item.fatherFormId}
                          </span>
                        )}
                      </div>
                    </div>
                  ) : (
                    <div className="space-y-[0.25rem]">
                      <div className="flex items-center gap-[0.375rem] flex-wrap">
                        <GraduationCap className="w-[1em] h-[1em] text-accent flex-shrink-0" />
                        <span className="text-sm font-bold text-foreground-primary">
                          {item.childName || item.childFormId}
                        </span>
                        {item.childFormId && (
                          <span className="text-[0.6875rem] text-foreground-muted font-mono font-normal">
                            ({item.childFormId})
                          </span>
                        )}
                      </div>
                      {item.parentNames && (
                        <div className="text-[0.6875rem] text-foreground-muted">
                          <span className="text-foreground-secondary font-semibold">
                            {t('matchmaking.llm.familyParentsLabel')}{' '}
                          </span>
                          {item.parentNames}
                        </div>
                      )}
                      {item.trainingClassName && (
                        <div className="text-[0.6875rem] text-foreground-secondary">
                          <span className="font-semibold">{t('matchmaking.llm.familyTrainingPathLabel')} </span>
                          <span className="text-accent-bright font-semibold">{item.trainingClassName}</span>
                          {item.trainingLocationName && (
                            <span className="text-foreground-muted"> • {item.trainingLocationName}</span>
                          )}
                        </div>
                      )}
                    </div>
                  )}
                </div>
              </div>

              {/* Badges & Apply Button */}
              <div className="flex items-center gap-[0.375rem] flex-shrink-0 flex-wrap">
                {isBirth ? (
                  <>
                    <span className="px-[0.5rem] py-[0.125rem] rounded-sm text-[0.625rem] font-bold uppercase tracking-wider bg-status-success-soft text-status-success border border-status-success/40 inline-flex items-center gap-[0.25rem]">
                      <Baby className="w-[0.875em] h-[0.875em]" />
                      {t('matchmaking.llm.familyBadgeBirth')}
                    </span>
                    {item.isPlayerPartnerSideRelation && item.isOpenLover && (
                      <span className="px-[0.375rem] py-[0.125rem] rounded-sm text-[0.625rem] font-bold uppercase tracking-wider bg-status-warning-soft text-status-warning border border-status-warning/45">
                        {t('matchmaking.llm.familyBadgeSideLover')}
                      </span>
                    )}
                    {item.isPlayerPartnerSideRelation && item.isPhysicalAffair && !item.isMaskedSecret && (
                      <span className="px-[0.375rem] py-[0.125rem] rounded-sm text-[0.625rem] font-bold uppercase tracking-wider bg-status-rose-soft text-status-rose border border-status-rose/45">
                        {t('matchmaking.llm.familyBadgeSideAffair')}
                      </span>
                    )}
                  </>
                ) : (
                  <span className="px-[0.5rem] py-[0.125rem] rounded-sm text-[0.625rem] font-bold uppercase tracking-wider bg-accent-soft text-accent-bright border border-border-strong inline-flex items-center gap-[0.25rem]">
                    <GraduationCap className="w-[0.875em] h-[0.875em]" />
                    {t('matchmaking.llm.familyBadgeTraining')}
                  </span>
                )}

                <button
                  type="button"
                  onClick={() => onApplySingle(item.id)}
                  className="px-[0.625rem] py-[0.25rem] bg-accent hover:bg-accent-bright text-panel font-semibold text-xs rounded transition-colors inline-flex items-center gap-[0.25rem] cursor-pointer"
                >
                  <Check className="w-[0.875em] h-[0.875em]" />
                  <span>{t('matchmaking.llm.familyApplyOne')}</span>
                </button>
              </div>
            </div>

            {item.reason && (
              <div className="text-xs text-foreground-secondary bg-panel-inset/70 border border-border-divider rounded px-[0.625rem] py-[0.5rem] leading-relaxed">
                {item.reason}
              </div>
            )}
          </div>
        )
      })}
    </div>
  )
}
