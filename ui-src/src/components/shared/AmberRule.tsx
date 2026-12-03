import React from 'react'
import { cn } from '@/lib/utils'

interface AmberRuleProps {
  variant?: 'center' | 'left'
  className?: string
}

export const AmberRule: React.FC<AmberRuleProps> = ({ variant = 'center', className }) => {
  return (
    <div
      aria-hidden="true"
      className={cn(variant === 'left' ? 'amber-rule-left' : 'amber-rule', className)}
    />
  )
}
