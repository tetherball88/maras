import * as React from "react"
import { cva, type VariantProps } from "class-variance-authority"
import { cn } from "@/lib/utils"

const badgeVariants = cva(
  "inline-flex items-center rounded-sm border px-[0.4375rem] py-[0.125rem] text-[0.6875rem] font-semibold uppercase tracking-wider transition-colors focus:outline-none focus:ring-2 focus:ring-accent focus:ring-offset-2",
  {
    variants: {
      variant: {
        default:
          "border-border-strong bg-accent-soft text-accent-bright",
        secondary:
          "border-border-divider bg-panel text-foreground-secondary",
        outline:
          "border-border-subtle text-foreground-primary",
        success:
          "border-status-success/40 bg-status-success-soft text-status-success",
        danger:
          "border-status-danger/40 bg-status-danger-soft text-status-danger",
        warning:
          "border-status-warning/40 bg-status-warning-soft text-status-warning",
        rose:
          "border-status-rose/40 bg-status-rose-soft text-status-rose",
      },
    },
    defaultVariants: {
      variant: "default",
    },
  }
)

export interface BadgeProps
  extends React.HTMLAttributes<HTMLDivElement>,
  VariantProps<typeof badgeVariants> { }

function Badge({ className, variant, ...props }: BadgeProps) {
  return (
    <div className={cn(badgeVariants({ variant }), className)} {...props} />
  )
}

export { Badge, badgeVariants }
