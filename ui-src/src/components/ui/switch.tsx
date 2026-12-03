import * as React from "react"
import * as SwitchPrimitives from "@radix-ui/react-switch"

import { cn } from "@/lib/utils"

const Switch = React.forwardRef<
  React.ElementRef<typeof SwitchPrimitives.Root>,
  React.ComponentPropsWithoutRef<typeof SwitchPrimitives.Root>
>(({ className, ...props }, ref) => (
  <SwitchPrimitives.Root
    className={cn(
      "peer inline-flex h-[1.1875rem] w-[2.25rem] shrink-0 cursor-pointer items-center rounded-full border border-border-subtle transition-colors focus-visible:outline-none focus-visible:ring-1 focus-visible:ring-accent disabled:cursor-not-allowed disabled:opacity-50 data-[state=checked]:bg-accent-soft data-[state=checked]:border-border-accent data-[state=unchecked]:bg-panel-inset",
      className
    )}
    {...props}
    ref={ref}
  >
    <SwitchPrimitives.Thumb
      className={cn(
        "pointer-events-none block h-[0.8125rem] w-[0.8125rem] rounded-full bg-foreground-muted transition-transform data-[state=checked]:translate-x-[1.0625rem] data-[state=unchecked]:translate-x-[0.125rem] data-[state=checked]:bg-accent-bright data-[state=checked]:shadow-glow"
      )}
    />
  </SwitchPrimitives.Root>
))
Switch.displayName = SwitchPrimitives.Root.displayName

export { Switch }
