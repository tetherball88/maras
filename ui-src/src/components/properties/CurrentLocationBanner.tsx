import React, { useState } from 'react'
import { MapPin, PlusCircle, RefreshCw, Crosshair, AlertTriangle, Layers } from 'lucide-react'
import { useTranslation } from '../../i18n'
import { usePropertyStore } from '../../store/usePropertyStore'
import { PlayerLocationContext } from '../../types/property'
import { AppTooltip } from '../shared/AppTooltip'

interface CurrentLocationBannerProps {
  currentLocation: PlayerLocationContext
}

export const CurrentLocationBanner: React.FC<CurrentLocationBannerProps> = ({ currentLocation }) => {
  const { t, tp } = useTranslation()
  const registerHouseAtPlayer = usePropertyStore((s) => s.registerHouseAtPlayer)
  const moveHouseMarkerToPlayer = usePropertyStore((s) => s.moveHouseMarkerToPlayer)
  const rescanHouse = usePropertyStore((s) => s.rescanHouse)
  const setSelectedHouseId = usePropertyStore((s) => s.setSelectedHouseId)
  const setActiveSubTab = usePropertyStore((s) => s.setActiveSubTab)

  const [customName, setCustomName] = useState('')
  const [showRegisterForm, setShowRegisterForm] = useState(false)

  const isInRegisteredHouse = Boolean(currentLocation.existingRegisteredHouseId)
  const locationLabel =
    currentLocation.cellName ||
    currentLocation.locationName ||
    currentLocation.worldspaceName ||
    t('properties.banner.unknownLocation')

  const handleConfirmRegister = () => {
    registerHouseAtPlayer(customName.trim())
    setCustomName('')
    setShowRegisterForm(false)
  }

  return (
    <div className="obs-plate px-[0.875rem] py-[0.5625rem] flex flex-col gap-[0.5rem] shrink-0">
      <div className="flex flex-wrap items-center justify-between gap-[0.625rem]">
        <div className="flex items-center gap-[0.5rem] min-w-0">
          <MapPin className="w-[1.125em] h-[1.125em] text-accent flex-shrink-0" />
          <div className="min-w-0">
            <div className="flex items-center gap-[0.5rem] flex-wrap">
              <span className="text-[0.6875rem] uppercase tracking-wider font-semibold text-foreground-muted">
                {t('properties.banner.youAreIn')}
              </span>
              <span className="text-xs font-semibold text-foreground-primary truncate">
                {locationLabel}
              </span>
              {currentLocation.locationName &&
                currentLocation.locationName !== currentLocation.cellName && (
                  <span className="text-[0.6875rem] text-foreground-muted truncate">
                    ({currentLocation.locationName})
                  </span>
                )}
              {isInRegisteredHouse && (
                <button
                  onClick={() => {
                    setActiveSubTab('player')
                    setSelectedHouseId(currentLocation.existingRegisteredHouseId)
                  }}
                  className="text-[0.6875rem] px-[0.45rem] py-[0.1rem] rounded bg-accent-soft text-accent-bright border border-accent/30 hover:bg-accent/20 cursor-pointer transition-colors"
                >
                  {t('properties.banner.registeredAs', { name: currentLocation.existingRegisteredHouseName })}
                </button>
              )}
              {!isInRegisteredHouse && currentLocation.canRegisterHere && (
                <span className="text-[0.6875rem] px-[0.45rem] py-[0.1rem] rounded bg-panel-inset text-foreground-secondary border border-border-divider inline-flex items-center gap-[0.25rem]">
                  <Layers className="w-[0.85em] h-[0.85em] text-accent" />
                  {tp('properties.banner.customHomePreview', currentLocation.previewConnectedCells)}
                </span>
              )}
            </div>
          </div>
        </div>

        {/* Action buttons */}
        <div className="flex items-center gap-[0.5rem] flex-shrink-0">
          {isInRegisteredHouse ? (
            <>
              <AppTooltip
                content={t('properties.banner.moveMarkerTooltip')}
              >
                <button
                  onClick={() => moveHouseMarkerToPlayer(currentLocation.existingRegisteredHouseId)}
                  className="inline-flex items-center gap-[0.35rem] px-[0.625rem] py-[0.325rem] rounded-md text-xs font-medium bg-panel-inset hover:bg-interactive-hover text-foreground-primary border border-border-subtle cursor-pointer transition-colors"
                >
                  <Crosshair className="w-[0.95em] h-[0.95em] text-accent" />
                  <span>{t('properties.banner.moveMarkerHere')}</span>
                </button>
              </AppTooltip>
              <AppTooltip
                content={t('properties.banner.rescanTooltip')}
              >
                <button
                  onClick={() => rescanHouse(currentLocation.existingRegisteredHouseId)}
                  className="inline-flex items-center gap-[0.35rem] px-[0.625rem] py-[0.325rem] rounded-md text-xs font-medium bg-panel-inset hover:bg-interactive-hover text-foreground-secondary border border-border-subtle cursor-pointer transition-colors"
                >
                  <RefreshCw className="w-[0.95em] h-[0.95em]" />
                  <span>{t('properties.banner.rescan')}</span>
                </button>
              </AppTooltip>
            </>
          ) : currentLocation.canRegisterHere ? (
            <button
              onClick={() => setShowRegisterForm((v) => !v)}
              className="inline-flex items-center gap-[0.35rem] px-[0.75rem] py-[0.35rem] rounded-md text-xs font-semibold bg-accent-soft hover:bg-accent/25 text-accent-bright border border-accent/40 cursor-pointer transition-colors"
            >
              <PlusCircle className="w-[1em] h-[1em]" />
              <span>{t('properties.banner.registerHere')}</span>
            </button>
          ) : (
            <div className="inline-flex items-center gap-[0.35rem] text-[0.6875rem] text-amber-400/90 bg-amber-500/10 border border-amber-500/25 rounded-md px-[0.625rem] py-[0.25rem]">
              <AlertTriangle className="w-[0.95em] h-[0.95em] flex-shrink-0" />
              <span>
                {t('properties.banner.tamrielBlocked')}
              </span>
            </div>
          )}
        </div>
      </div>

      {/* Inline Custom House Registration Bar */}
      {showRegisterForm && !isInRegisteredHouse && currentLocation.canRegisterHere && (
        <div className="flex flex-wrap items-center gap-[0.5rem] pt-[0.5rem] border-t border-border-divider">
          <input
            type="text"
            value={customName}
            onChange={(e) => setCustomName(e.target.value)}
            onKeyDown={(e) => {
              if (e.key === 'Enter') handleConfirmRegister()
              if (e.key === 'Escape') setShowRegisterForm(false)
            }}
            placeholder={t('properties.banner.customNamePlaceholder', { fallback: locationLabel })}
            className="flex-1 min-w-[14rem] h-[2rem] px-[0.625rem] rounded-md bg-panel-inset border border-border-subtle text-xs text-foreground-primary placeholder:text-foreground-muted focus:outline-none focus:border-accent"
          />
          <button
            onClick={handleConfirmRegister}
            className="px-[0.75rem] h-[2rem] rounded-md text-xs font-semibold bg-accent text-panel hover:opacity-90 cursor-pointer transition-opacity"
          >
            {t('properties.banner.confirmRegister')}
          </button>
          <button
            onClick={() => setShowRegisterForm(false)}
            className="px-[0.625rem] h-[2rem] rounded-md text-xs text-foreground-muted hover:text-foreground-primary bg-panel-inset border border-border-subtle cursor-pointer"
          >
            {t('properties.common.cancel')}
          </button>
        </div>
      )}
    </div>
  )
}
