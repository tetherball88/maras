import React from 'react'
import { RelationshipStatus } from '../../types'
import { AppTooltip } from './AppTooltip'
import { cn } from '@/lib/utils'
import { t } from '../../i18n'
import { useLocaleStore } from '../../store/useLocaleStore'

interface StatusBadgeProps {
  status: RelationshipStatus
  showLabel?: boolean
  showIcon?: boolean
  size?: string
  className?: string
}

export const getStatusLabel = (status: RelationshipStatus): string => {
  switch (status) {
    case RelationshipStatus.Candidate:
      return t('enums.relationshipStatus.candidate')
    case RelationshipStatus.Dating:
      return t('enums.relationshipStatus.dating')
    case RelationshipStatus.Lover:
      return t('enums.relationshipStatus.lover')
    case RelationshipStatus.Engaged:
      return t('enums.relationshipStatus.engaged')
    case RelationshipStatus.Married:
      return t('enums.relationshipStatus.married')
    case RelationshipStatus.Divorced:
      return t('enums.relationshipStatus.divorced')
    case RelationshipStatus.Jilted:
      return t('enums.relationshipStatus.jilted')
    case RelationshipStatus.ExDating:
      return t('enums.relationshipStatus.exDating')
    case RelationshipStatus.ExLover:
      return t('enums.relationshipStatus.exLover')
    default:
      return t('enums.relationshipStatus.unknown')
  }
}

export const getStatusIconUrl = (status: RelationshipStatus): string => {
  switch (status) {
    case RelationshipStatus.Married:
      return './assets/icons/married.png'
    case RelationshipStatus.Engaged:
      return './assets/icons/engaged.png'
    case RelationshipStatus.Lover:
      return './assets/icons/lovers.png'
    case RelationshipStatus.Dating:
      return './assets/icons/dating.png'
    case RelationshipStatus.Divorced:
      return './assets/icons/divorced.png'
    case RelationshipStatus.Jilted:
      return './assets/icons/jilted.png'
    case RelationshipStatus.ExDating:
      return './assets/icons/exdating.png'
    case RelationshipStatus.ExLover:
      return './assets/icons/exlover.png'
    case RelationshipStatus.Candidate:
    default:
      return './assets/icons/candidate.png'
  }
}

export const getStatusBorderColorClass = (status: RelationshipStatus): string => {
  switch (status) {
    case RelationshipStatus.Married:
      return 'border-border-strong'
    case RelationshipStatus.Dating:
    case RelationshipStatus.Lover:
      return 'border-border-accent'
    case RelationshipStatus.Engaged:
      return 'border-status-warning'
    case RelationshipStatus.Divorced:
    case RelationshipStatus.Jilted:
      return 'border-status-danger'
    case RelationshipStatus.Candidate:
    case RelationshipStatus.ExDating:
    case RelationshipStatus.ExLover:
    default:
      return 'border-border-subtle'
  }
}

export const getStatusToneClass = (status: RelationshipStatus): string => {
  switch (status) {
    case RelationshipStatus.Married:
      return 'text-accent-bright border-border-strong bg-accent-soft'
    case RelationshipStatus.Dating:
      return 'text-status-success border-status-success/40 bg-status-success-soft'
    case RelationshipStatus.Lover:
      return 'text-status-rose border-status-rose/40 bg-status-rose-soft'
    case RelationshipStatus.Engaged:
      return 'text-status-warning border-status-warning/40 bg-status-warning-soft'
    case RelationshipStatus.Divorced:
    case RelationshipStatus.Jilted:
    case RelationshipStatus.ExDating:
    case RelationshipStatus.ExLover:
      return 'text-status-danger border-status-danger/40 bg-status-danger-soft'
    case RelationshipStatus.Candidate:
    default:
      return 'text-foreground-secondary border-border-divider bg-panel'
  }
}

export const getStatusIcon = (status: RelationshipStatus): string => {
  switch (status) {
    case RelationshipStatus.Married:
      return '💍'
    case RelationshipStatus.Engaged:
      return '💖'
    case RelationshipStatus.Lover:
      return '💕'
    case RelationshipStatus.Dating:
      return '💑'
    case RelationshipStatus.Divorced:
      return '💔'
    case RelationshipStatus.Jilted:
      return '🥀'
    case RelationshipStatus.ExDating:
      return '🌧️'
    case RelationshipStatus.ExLover:
      return '🌧️'
    default:
      return '✨'
  }
}

export interface StatusIconProps extends React.ImgHTMLAttributes<HTMLImageElement> {
  status: RelationshipStatus
  size?: string
  showTooltip?: boolean
  glow?: boolean
  className?: string
}

export const StatusIcon = React.forwardRef<HTMLImageElement, StatusIconProps>(
  ({ status, size = '2em', showTooltip = true, glow, className, style, alt, ...props }, ref) => {
    const revision = useLocaleStore((s) => s.revision)
    void revision
    const label = getStatusLabel(status)
    const iconUrl = getStatusIconUrl(status)
    const borderColorClass = getStatusBorderColorClass(status)
    const isGlowing =
      glow ??
      (status === RelationshipStatus.Married ||
        status === RelationshipStatus.Engaged ||
        status === RelationshipStatus.Lover ||
        status === RelationshipStatus.Dating)

    const node = (
      <span
        style={{ width: size, height: size, ...style }}
        className={cn(
          'medallion align-middle',
          isGlowing && 'medallion-glow',
          borderColorClass,
          className,
        )}
      >
        <img
          ref={ref}
          src={iconUrl}
          alt={alt || label}
          className="maras-icon-blend w-[86%] h-[86%]"
          {...props}
        />
      </span>
    )

    if (showTooltip) {
      return <AppTooltip content={t('shared.statusTooltip', { label })}>{node}</AppTooltip>
    }

    return node
  },
)
StatusIcon.displayName = 'StatusIcon'

export const StatusBadge: React.FC<StatusBadgeProps> = ({
  status,
  showLabel = false,
  showIcon = true,
  size = '2em',
  className = '',
}) => {
  const revision = useLocaleStore((s) => s.revision)
  void revision
  const label = getStatusLabel(status)

  if (showLabel) {
    return (
      <span
        className={cn(
          'inline-flex items-center gap-[0.3125rem] px-[0.4375rem] py-[0.125rem] rounded-sm border text-[0.6875rem] font-semibold uppercase tracking-wider whitespace-nowrap',
          getStatusToneClass(status),
          className,
        )}
      >
        {showIcon && (
          <img
            src={getStatusIconUrl(status)}
            alt={label}
            className="maras-icon-blend w-[1.15em] h-[1.15em] shrink-0"
          />
        )}
        <span>{label}</span>
      </span>
    )
  }

  return <StatusIcon status={status} size={size} showTooltip className={className} />
}
