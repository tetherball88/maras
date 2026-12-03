import React, { useId } from 'react'
import { cn } from '@/lib/utils'

interface RadialGaugeProps {
  value: number // 0 - 100
  sizeRem?: number
  label?: string
  iconUrl?: string
  iconAlt?: string
  tone?: 'affection' | 'amber' | 'success' | 'warning'
  className?: string
}

export const RadialGauge: React.FC<RadialGaugeProps> = ({
  value,
  sizeRem = 4.5,
  label,
  iconUrl,
  iconAlt = '',
  tone = 'affection',
  className,
}) => {
  const gradId = useId()
  const clamped = Math.max(0, Math.min(100, Math.round(value)))
  const viewBoxSize = 100
  const strokeWidth = 6.5
  const radius = (viewBoxSize - strokeWidth) / 2 - 2
  const circumference = 2 * Math.PI * radius
  const dashOffset = circumference * (1 - clamped / 100)

  const strokeAttr =
    tone === 'affection'
      ? `url(#${gradId})`
      : tone === 'success'
        ? 'var(--status-success)'
        : tone === 'warning'
          ? 'var(--status-warning)'
          : 'var(--accent-bright)'

  const displayLabel = label ?? `${clamped}%`

  return (
    <div
      className={cn('relative inline-flex items-center justify-center shrink-0', className)}
      style={{ width: `${sizeRem}rem`, height: `${sizeRem}rem` }}
    >
      <svg
        viewBox={`0 0 ${viewBoxSize} ${viewBoxSize}`}
        className="w-full h-full -rotate-90"
        aria-hidden="true"
      >
        {tone === 'affection' && (
          <defs>
            <linearGradient id={gradId} x1="0%" y1="0%" x2="100%" y2="0%">
              <stop offset="0%" stopColor="var(--status-success)" />
              <stop offset="65%" stopColor="var(--accent)" />
              <stop offset="100%" stopColor="var(--accent-bright)" />
            </linearGradient>
          </defs>
        )}
        <circle
          cx={viewBoxSize / 2}
          cy={viewBoxSize / 2}
          r={radius}
          fill="var(--panel-bg)"
          stroke="var(--border-divider)"
          strokeWidth={strokeWidth}
        />
        <circle
          cx={viewBoxSize / 2}
          cy={viewBoxSize / 2}
          r={radius}
          fill="none"
          stroke={strokeAttr}
          strokeWidth={strokeWidth}
          strokeLinecap="round"
          strokeDasharray={circumference}
          strokeDashoffset={dashOffset}
        />
      </svg>

      <div className="absolute inset-0 flex flex-col items-center justify-center pointer-events-none">
        {iconUrl && (
          <img
            src={iconUrl}
            alt={iconAlt}
            className="maras-icon-blend"
            style={{ width: `${sizeRem * 0.44}rem`, height: `${sizeRem * 0.44}rem` }}
          />
        )}
        <span
          className={cn(
            'rpg-num leading-none text-accent-bright',
            iconUrl ? 'text-[0.6875rem] mt-[0.125rem]' : 'text-xs',
          )}
        >
          {displayLabel}
        </span>
      </div>
    </div>
  )
}
