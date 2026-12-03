import * as React from "react"
import * as SliderPrimitive from "@radix-ui/react-slider"

import { cn } from "@/lib/utils"

const Slider = React.forwardRef<
  React.ElementRef<typeof SliderPrimitive.Root>,
  React.ComponentPropsWithoutRef<typeof SliderPrimitive.Root>
>(({ className, ...props }, ref) => (
  <SliderPrimitive.Root
    ref={ref}
    className={cn(
      "relative flex w-full touch-none select-none items-center cursor-pointer",
      className
    )}
    {...props}
  >
    <SliderPrimitive.Track className="relative h-[0.375rem] w-full grow overflow-hidden rounded-full bg-panel-inset border border-border-divider">
      <SliderPrimitive.Range className="absolute h-full bg-gradient-to-r from-accent-deep via-accent to-accent-bright" />
    </SliderPrimitive.Track>
    <SliderPrimitive.Thumb className="block h-[0.9375rem] w-[0.9375rem] rounded-full border border-border-accent bg-accent-bright shadow-glow transition-colors focus-visible:outline-none focus-visible:ring-1 focus-visible:ring-accent disabled:pointer-events-none disabled:opacity-50" />
  </SliderPrimitive.Root>
))
Slider.displayName = SliderPrimitive.Root.displayName

export { Slider }
