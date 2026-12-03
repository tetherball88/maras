import React from 'react'
import { Progress } from '@/components/ui/progress'

interface AffectionBarProps {
  value: number // 0 - 100
  size?: 'sm' | 'md' | 'lg'
  showLabel?: boolean
  className?: string
}

export const AffectionBar: React.FC<AffectionBarProps> = ({
  value,
  size = 'md',
  showLabel = true,
  className = '',
}) => {
  const clampedValue = Math.round(Math.max(0, Math.min(100, value)))

  let indicatorColor = 'bg-accent'
  if (clampedValue >= 70) {
    indicatorColor = 'bg-gradient-to-r from-status-success via-accent to-accent-bright'
  } else if (clampedValue >= 40) {
    indicatorColor = 'bg-gradient-to-r from-accent-deep to-accent-bright'
  } else {
    indicatorColor = 'bg-status-warning'
  }

  const heightClass =
    size === 'sm' ? 'h-[0.3125rem]' : size === 'lg' ? 'h-[0.625rem]' : 'h-[0.4375rem]'

  return (
    <div className={`flex items-center gap-[0.5rem] w-full ${className}`}>
      <Progress
        value={clampedValue}
        className={`flex-1 ${heightClass}`}
        indicatorClassName={indicatorColor}
      />
      {showLabel && (
        <span className="text-xs rpg-num text-accent-bright min-w-[2.25rem] text-right">
          {clampedValue}%
        </span>
      )}
    </div>
  )
}
