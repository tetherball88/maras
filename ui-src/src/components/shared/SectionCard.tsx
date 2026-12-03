import React from 'react'
import { LucideIcon } from 'lucide-react'
import { cn } from '@/lib/utils'
import { AmberRule } from './AmberRule'

interface SectionCardProps {
  title: string
  icon?: LucideIcon
  subtitle?: string
  actionSlot?: React.ReactNode
  children: React.ReactNode
  className?: string
}

export const SectionCard: React.FC<SectionCardProps> = ({
  title,
  icon: Icon,
  subtitle,
  actionSlot,
  children,
  className = '',
}) => {
  return (
    <section className={cn('obs-plate p-[0.875rem] space-y-[0.625rem]', className)}>
      <div className="space-y-[0.4375rem]">
        <div className="flex flex-row items-center justify-between gap-[0.5rem]">
          <h3 className="rpg-title text-xs text-accent-bright flex items-center gap-[0.375rem]">
            {Icon && <Icon className="w-[1.125em] h-[1.125em] text-accent shrink-0" />}
            <span>{title}</span>
          </h3>
          {actionSlot}
          {subtitle && !actionSlot && (
            <span className="text-xs font-semibold text-accent">{subtitle}</span>
          )}
        </div>
        <AmberRule variant="left" />
      </div>

      <div className="text-xs">{children}</div>
    </section>
  )
}
