import React, { useState, useMemo, useEffect } from 'react'
import { useTranslation } from '../../i18n'
import { useMarasStore } from '../../store/useMarasStore'
import { RelationshipStatus } from '../../types'
import { PLAYER_FORM_ID } from '../../data/mockData'
import { Baby, X, Shuffle, User, ShieldAlert, Search, Sparkles } from 'lucide-react'
import { AppTooltip } from '../shared/AppTooltip'

export interface CreateChildModalProps {
  isOpen: boolean
  onClose: () => void
  initialParentA?: string | null
  initialParentB?: string | null
}

export const CreateChildModal: React.FC<CreateChildModalProps> = ({
  isOpen,
  onClose,
  initialParentA = null,
  initialParentB = null,
}) => {
  const { t } = useTranslation()
  const npcProfiles = useMarasStore((s) => s.npcProfiles)
  const allSkyrimNpcs = useMarasStore((s) => s.allSkyrimNpcs)
  const fetchAllSkyrimNpcs = useMarasStore((s) => s.fetchAllSkyrimNpcs)
  const relationships = useMarasStore((s) => s.relationships)
  const settings = useMarasStore((s) => s.settings)
  const createChild = useMarasStore((s) => s.createChild)

  const [selectedMotherId, setSelectedMotherId] = useState<string>('')
  const [selectedFatherId, setSelectedFatherId] = useState<string>('')
  const [motherQuery, setMotherQuery] = useState('')
  const [fatherQuery, setFatherQuery] = useState('')
  const [gender, setGender] = useState<0 | 1 | 2>(2)
  const [stage, setStage] = useState<0 | 1 | 2>(0)
  const [customName, setCustomName] = useState('')
  const [secretFromPartner, setSecretFromPartner] = useState<boolean>(true)

  const preselectedPair = Boolean(initialParentA && initialParentB)

  const resolveActorName = (id: string): string => {
    if (!id) return ''
    if (id === PLAYER_FORM_ID) {
      return npcProfiles.get(PLAYER_FORM_ID)?.name || t('shared.playerFallback')
    }
    return npcProfiles.get(id)?.name || allSkyrimNpcs.find((n) => n.formId === id)?.name || id
  }

  useEffect(() => {
    if (isOpen && !preselectedPair && allSkyrimNpcs.length === 0) {
      fetchAllSkyrimNpcs()
    }
  }, [isOpen, preselectedPair, allSkyrimNpcs.length, fetchAllSkyrimNpcs])

  useEffect(() => {
    if (!isOpen) return
    setGender(2)
    setStage(0)
    setCustomName('')
    setMotherQuery('')
    setFatherQuery('')

    if (initialParentA && initialParentB) {
      const pA = npcProfiles.get(initialParentA) || allSkyrimNpcs.find((n) => n.formId === initialParentA)
      const pB = npcProfiles.get(initialParentB) || allSkyrimNpcs.find((n) => n.formId === initialParentB)
      if (pA?.gender === 'female' || pB?.gender === 'male') {
        setSelectedMotherId(initialParentA)
        setSelectedFatherId(initialParentB)
      } else {
        setSelectedMotherId(initialParentB)
        setSelectedFatherId(initialParentA)
      }
    } else {
      setSelectedMotherId('')
      setSelectedFatherId('')
    }
  }, [isOpen, initialParentA, initialParentB, npcProfiles])

  const { femaleAdults, maleAdults } = useMemo(() => {
    const females: Array<{ formId: string; name: string; race: string }> = []
    const males: Array<{ formId: string; name: string; race: string }> = []
    const seen = new Set<string>()
    const pushAdult = (formId: string, name: string, race: string, sex?: string, isChild?: boolean) => {
      if (!formId || isChild || seen.has(formId)) return
      seen.add(formId)
      if (sex === 'female') {
        females.push({ formId, name, race })
      } else if (sex === 'male') {
        males.push({ formId, name, race })
      }
    }
    npcProfiles.forEach((npc) => {
      pushAdult(npc.formId, npc.name, npc.race, npc.gender, npc.isChild)
    })
    for (const npc of allSkyrimNpcs) {
      pushAdult(npc.formId, npc.name, npc.race, npc.gender, npc.isChild)
    }
    females.sort((a, b) => a.name.localeCompare(b.name))
    males.sort((a, b) => a.name.localeCompare(b.name))
    return { femaleAdults: females, maleAdults: males }
  }, [npcProfiles, allSkyrimNpcs])

  const filteredFemales = useMemo(() => {
    const q = motherQuery.trim().toLowerCase()
    if (!q) return femaleAdults.slice(0, 40)
    return femaleAdults.filter((n) => n.name.toLowerCase().includes(q) || n.formId.toLowerCase().includes(q)).slice(0, 40)
  }, [femaleAdults, motherQuery])

  const filteredMales = useMemo(() => {
    const q = fatherQuery.trim().toLowerCase()
    if (!q) return maleAdults.slice(0, 40)
    return maleAdults.filter((n) => n.name.toLowerCase().includes(q) || n.formId.toLowerCase().includes(q)).slice(0, 40)
  }, [maleAdults, fatherQuery])

  const otherMainPartnerInfo = useMemo(() => {
    if (!selectedMotherId || !selectedFatherId) return null
    const hasMainBondWithFather = relationships.some(
      (r) =>
        ((r.actorA === selectedMotherId && r.actorB === selectedFatherId) ||
          (r.actorA === selectedFatherId && r.actorB === selectedMotherId)) &&
        (r.status === RelationshipStatus.Married ||
          r.status === RelationshipStatus.Engaged ||
          r.status === RelationshipStatus.Dating),
    )
    if (hasMainBondWithFather) return null

    let best: { partnerId: string; isOpen: boolean; prio: number } | null = null
    for (const r of relationships) {
      if (r.actorA !== selectedMotherId && r.actorB !== selectedMotherId) continue
      const other = r.actorA === selectedMotherId ? r.actorB : r.actorA
      if (!other || other === selectedFatherId) continue
      let prio = 0
      if (r.status === RelationshipStatus.Married) prio = 3
      else if (r.status === RelationshipStatus.Engaged) prio = 2
      else if (r.status === RelationshipStatus.Dating) prio = 1
      if (prio > 0 && (!best || prio > best.prio)) {
        best = { partnerId: other, isOpen: Boolean(r.isOpen), prio }
      }
    }
    return best
  }, [relationships, selectedMotherId, selectedFatherId])

  useEffect(() => {
    if (otherMainPartnerInfo) {
      setSecretFromPartner(!otherMainPartnerInfo.isOpen)
    }
  }, [otherMainPartnerInfo])

  if (!isOpen) return null

  const canSubmit = Boolean(selectedMotherId && selectedFatherId && selectedMotherId !== selectedFatherId)
  const pregDays = settings.nativePregnancyDays ?? 7
  const infDays = settings.nativeInfancyDays ?? 7

  const handleConfirm = () => {
    if (!canSubmit) return
    createChild({
      parentA: selectedMotherId,
      parentB: selectedFatherId,
      gender,
      stage,
      name: customName.trim() || undefined,
      secretFromPartner: otherMainPartnerInfo ? secretFromPartner : undefined,
    })
    onClose()
  }

  return (
    <div
      className="fixed inset-0 z-modal bg-overlay flex items-center justify-center p-[1rem]"
      onClick={(e) => {
        e.stopPropagation()
        onClose()
      }}
    >
      <div
        className="bg-panel border border-border-accent/40 rounded-xl shadow-2xl max-w-[30rem] w-full flex flex-col overflow-hidden text-foreground-primary font-ui"
        onClick={(e) => e.stopPropagation()}
      >
        {/* Header */}
        <div className="p-[1rem] border-b border-border-divider flex items-center justify-between bg-panel-raised">
          <div className="flex items-center gap-[0.625rem] min-w-0">
            <div className="p-[0.5rem] rounded-full bg-accent-soft text-accent border border-border-accent shrink-0">
              <Baby className="w-[1.125rem] h-[1.125rem]" />
            </div>
            <div className="min-w-0">
              <h2 className="text-sm font-bold text-accent-bright truncate">
                {t('npcDetail.createChildModal.title')}
              </h2>
              <p className="text-[0.6875rem] text-foreground-muted truncate">
                {t('npcDetail.createChildModal.subtitle')}
              </p>
            </div>
          </div>
          <AppTooltip content={t('npcDetail.createChildModal.cancel')}>
            <button
              type="button"
              onClick={onClose}
              className="p-[0.375rem] text-foreground-muted hover:text-foreground-primary hover:bg-panel-inset rounded-lg transition-colors cursor-pointer"
              aria-label={t('npcDetail.createChildModal.cancel')}
            >
              <X className="w-[1.125rem] h-[1.125rem]" />
            </button>
          </AppTooltip>
        </div>

        {/* Body */}
        <div className="p-[1rem] space-y-[0.875rem] text-xs max-h-[75vh] overflow-y-auto">
          {/* Parents */}
          {preselectedPair ? (
            <div className="grid grid-cols-2 gap-[0.5rem]">
              <div className="bg-panel-inset border border-border-subtle rounded-lg p-[0.625rem]">
                <div className="text-[0.625rem] uppercase tracking-wider text-foreground-muted font-semibold">
                  {t('npcDetail.createChildModal.motherLabel')}
                </div>
                <div className="text-xs font-bold text-foreground-primary truncate mt-[0.125rem]">
                  {resolveActorName(selectedMotherId)}
                </div>
              </div>
              <div className="bg-panel-inset border border-border-subtle rounded-lg p-[0.625rem]">
                <div className="text-[0.625rem] uppercase tracking-wider text-foreground-muted font-semibold">
                  {t('npcDetail.createChildModal.fatherLabel')}
                </div>
                <div className="text-xs font-bold text-foreground-primary truncate mt-[0.125rem]">
                  {resolveActorName(selectedFatherId)}
                </div>
              </div>
            </div>
          ) : (
            <div className="grid grid-cols-2 gap-[0.625rem]">
              {/* Mother Picker */}
              <div className="space-y-[0.375rem]">
                <label className="text-[0.6875rem] font-semibold text-foreground-secondary block">
                  {t('npcDetail.createChildModal.motherLabel')}
                </label>
                <div className="relative">
                  <Search className="w-[0.85em] h-[0.85em] text-foreground-muted absolute left-[0.5rem] top-1/2 -translate-y-1/2 pointer-events-none" />
                  <input
                    type="text"
                    value={motherQuery}
                    onChange={(e) => setMotherQuery(e.target.value)}
                    placeholder={t('npcDetail.createChildModal.searchMotherPlaceholder')}
                    className="w-full bg-panel-inset border border-border-subtle rounded pl-[1.625rem] pr-[0.5rem] py-[0.3125rem] text-xs text-foreground-primary focus:outline-none focus:border-border-accent"
                  />
                </div>
                <div className="max-h-[7.5rem] overflow-y-auto bg-panel-inset border border-border-subtle rounded divide-y divide-border-divider">
                  {filteredFemales.map((f) => {
                    const active = selectedMotherId === f.formId
                    return (
                      <button
                        key={f.formId}
                        type="button"
                        onClick={() => setSelectedMotherId(f.formId)}
                        className={`w-full text-left px-[0.5rem] py-[0.3125rem] text-[0.75rem] flex items-center justify-between gap-[0.25rem] cursor-pointer transition-colors ${
                          active
                            ? 'bg-accent-soft text-accent-bright font-semibold'
                            : 'text-foreground-primary hover:bg-panel-raised'
                        }`}
                      >
                        <span className="truncate">{f.name}</span>
                        <span className="text-[0.625rem] text-foreground-muted shrink-0">{f.race}</span>
                      </button>
                    )
                  })}
                </div>
              </div>

              {/* Father Picker */}
              <div className="space-y-[0.375rem]">
                <label className="text-[0.6875rem] font-semibold text-foreground-secondary block">
                  {t('npcDetail.createChildModal.fatherLabel')}
                </label>
                <div className="relative">
                  <Search className="w-[0.85em] h-[0.85em] text-foreground-muted absolute left-[0.5rem] top-1/2 -translate-y-1/2 pointer-events-none" />
                  <input
                    type="text"
                    value={fatherQuery}
                    onChange={(e) => setFatherQuery(e.target.value)}
                    placeholder={t('npcDetail.createChildModal.searchFatherPlaceholder')}
                    className="w-full bg-panel-inset border border-border-subtle rounded pl-[1.625rem] pr-[0.5rem] py-[0.3125rem] text-xs text-foreground-primary focus:outline-none focus:border-border-accent"
                  />
                </div>
                <div className="max-h-[7.5rem] overflow-y-auto bg-panel-inset border border-border-subtle rounded divide-y divide-border-divider">
                  {filteredMales.map((m) => {
                    const active = selectedFatherId === m.formId
                    return (
                      <button
                        key={m.formId}
                        type="button"
                        onClick={() => setSelectedFatherId(m.formId)}
                        className={`w-full text-left px-[0.5rem] py-[0.3125rem] text-[0.75rem] flex items-center justify-between gap-[0.25rem] cursor-pointer transition-colors ${
                          active
                            ? 'bg-accent-soft text-accent-bright font-semibold'
                            : 'text-foreground-primary hover:bg-panel-raised'
                        }`}
                      >
                        <span className="truncate">{m.name}</span>
                        <span className="text-[0.625rem] text-foreground-muted shrink-0">{m.race}</span>
                      </button>
                    )
                  })}
                </div>
              </div>
            </div>
          )}

          {/* Gender Selection */}
          <div className="space-y-[0.375rem]">
            <label className="text-[0.6875rem] font-semibold text-foreground-secondary block">
              {t('npcDetail.createChildModal.genderLabel')}
            </label>
            <div className="grid grid-cols-3 gap-[0.375rem]">
              {(
                [
                  { id: 2 as const, label: t('npcDetail.createChildModal.genderRandom'), icon: Shuffle },
                  { id: 0 as const, label: t('npcDetail.createChildModal.genderMale'), icon: User },
                  { id: 1 as const, label: t('npcDetail.createChildModal.genderFemale'), icon: User },
                ] as const
              ).map((opt) => {
                const Icon = opt.icon
                const active = gender === opt.id
                return (
                  <button
                    key={opt.id}
                    type="button"
                    onClick={() => setGender(opt.id)}
                    className={`px-[0.5rem] py-[0.4375rem] rounded border text-xs font-semibold flex items-center justify-center gap-[0.3125rem] cursor-pointer transition-colors ${
                      active
                        ? 'bg-accent-soft text-accent-bright border-border-strong'
                        : 'bg-panel-inset text-foreground-secondary border-border-subtle hover:border-border-accent'
                    }`}
                  >
                    <Icon className="w-[0.9em] h-[0.9em]" />
                    <span>{opt.label}</span>
                  </button>
                )
              })}
            </div>
          </div>

          {/* Starting Stage */}
          <div className="space-y-[0.375rem]">
            <label className="text-[0.6875rem] font-semibold text-foreground-secondary block">
              {t('npcDetail.createChildModal.stageLabel')}
            </label>
            <div className="grid grid-cols-3 gap-[0.375rem]">
              {(
                [
                  { id: 0 as const, label: t('npcDetail.createChildModal.stageUnborn') },
                  { id: 1 as const, label: t('npcDetail.createChildModal.stageInfant') },
                  { id: 2 as const, label: t('npcDetail.createChildModal.stageChild') },
                ] as const
              ).map((opt) => {
                const active = stage === opt.id
                return (
                  <button
                    key={opt.id}
                    type="button"
                    onClick={() => setStage(opt.id)}
                    className={`px-[0.5rem] py-[0.4375rem] rounded border text-xs font-semibold text-center cursor-pointer transition-colors ${
                      active
                        ? 'bg-accent-soft text-accent-bright border-border-strong'
                        : 'bg-panel-inset text-foreground-secondary border-border-subtle hover:border-border-accent'
                    }`}
                  >
                    {opt.label}
                  </button>
                )
              })}
            </div>
            {stage < 2 && (
              <p className="text-[0.6875rem] text-foreground-muted">
                {t('npcDetail.createChildModal.autoAgingHint', { pregDays, infDays })}
              </p>
            )}
          </div>

          {/* Optional Name */}
          <div className="space-y-[0.375rem]">
            <label className="text-[0.6875rem] font-semibold text-foreground-secondary block">
              {t('npcDetail.createChildModal.nameLabel')}
            </label>
            <input
              type="text"
              value={customName}
              onChange={(e) => setCustomName(e.target.value)}
              placeholder={t('npcDetail.createChildModal.namePlaceholder')}
              maxLength={48}
              className="w-full bg-panel-inset border border-border-subtle rounded px-[0.625rem] py-[0.4375rem] text-xs text-foreground-primary focus:outline-none focus:border-border-accent"
            />
          </div>

          {/* Contextual Paternity Secret Option */}
          {otherMainPartnerInfo && (
            <label className="flex items-start gap-[0.5rem] p-[0.625rem] rounded-lg bg-status-warning-soft border border-status-warning/40 cursor-pointer">
              <input
                type="checkbox"
                checked={secretFromPartner}
                onChange={(e) => setSecretFromPartner(e.target.checked)}
                className="mt-[0.125rem] accent-accent cursor-pointer"
              />
              <div className="min-w-0 space-y-[0.125rem]">
                <div className="text-xs font-semibold text-status-warning flex items-center gap-[0.3125rem]">
                  <ShieldAlert className="w-[0.95em] h-[0.95em] shrink-0" />
                  <span>
                    {t('npcDetail.createChildModal.secretFromPartnerLabel', {
                      partner: resolveActorName(otherMainPartnerInfo.partnerId),
                    })}
                  </span>
                </div>
                <p className="text-[0.6875rem] text-foreground-secondary">
                  {t('npcDetail.createChildModal.secretFromPartnerDesc')}
                </p>
              </div>
            </label>
          )}
        </div>

        {/* Footer */}
        <div className="p-[0.875rem] border-t border-border-divider bg-panel-raised flex items-center justify-end gap-[0.5rem]">
          <button
            type="button"
            onClick={onClose}
            className="px-[0.875rem] py-[0.4375rem] rounded border border-border-subtle bg-panel-inset text-xs font-semibold text-foreground-secondary hover:text-foreground-primary transition-colors cursor-pointer"
          >
            {t('npcDetail.createChildModal.cancel')}
          </button>
          <button
            type="button"
            disabled={!canSubmit}
            onClick={handleConfirm}
            className="px-[0.875rem] py-[0.4375rem] rounded border border-border-strong bg-accent-soft text-xs font-bold text-accent-bright hover:bg-accent/25 disabled:opacity-40 disabled:cursor-not-allowed transition-colors cursor-pointer inline-flex items-center gap-[0.375rem]"
          >
            <Sparkles className="w-[0.95em] h-[0.95em]" />
            <span>{t('npcDetail.createChildModal.confirm')}</span>
          </button>
        </div>
      </div>
    </div>
  )
}
