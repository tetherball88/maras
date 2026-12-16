import React, { useRef, useState } from 'react'
import { Slider } from '@/components/ui/slider'

interface SliderInputProps {
  value: number
  min: number
  max: number
  step?: number
  unit?: string
  disabled?: boolean
  onChange: (val: number) => void
  className?: string
}

export const SliderInput: React.FC<SliderInputProps> = ({
  value,
  min,
  max,
  step = 1,
  unit = '',
  disabled = false,
  onChange,
  className = '',
}) => {
  const stepStr = step.toString()
  const decimals = stepStr.includes('.') ? stepStr.split('.')[1].length : 0
  const roundToStep = (val: number) =>
    decimals > 0 ? Number(val.toFixed(decimals)) : Math.round(val)
  const clampAndSnap = (raw: number) => {
    const clamped = Math.min(max, Math.max(min, raw))
    const snapped = step > 0 ? min + Math.round((clamped - min) / step) * step : clamped
    return roundToStep(Math.min(max, Math.max(min, snapped)))
  }

  const displayValue = roundToStep(value)
  const [isEditing, setIsEditing] = useState(false)
  const [draft, setDraft] = useState('')
  const skipNextBlurCommitRef = useRef(false)

  const inputWidthClass =
    Math.abs(max) >= 1000 || Math.abs(min) >= 1000
      ? 'w-[3.25rem]'
      : Math.abs(max) >= 100 || Math.abs(min) >= 100 || decimals > 0
        ? 'w-[2.5rem]'
        : 'w-[2rem]'

  const commitDraft = (rawText: string) => {
    const trimmed = rawText.trim()
    if (trimmed !== '') {
      const parsed = Number(trimmed)
      if (Number.isFinite(parsed)) {
        const nextVal = clampAndSnap(parsed)
        if (nextVal !== displayValue) {
          onChange(nextVal)
        }
      }
    }
    setIsEditing(false)
  }

  const handleKeyDown = (e: React.KeyboardEvent<HTMLInputElement>) => {
    if (e.key === 'Enter') {
      e.preventDefault()
      commitDraft(draft)
      skipNextBlurCommitRef.current = true
      e.currentTarget.blur()
      return
    }
    if (e.key === 'Escape') {
      e.preventDefault()
      e.stopPropagation()
      skipNextBlurCommitRef.current = true
      setDraft(String(displayValue))
      setIsEditing(false)
      e.currentTarget.blur()
      return
    }
    if (e.key === 'ArrowUp' || e.key === 'ArrowDown') {
      e.preventDefault()
      const delta = (e.key === 'ArrowUp' ? 1 : -1) * step * (e.shiftKey ? 10 : 1)
      const base = Number.isFinite(Number(draft.trim())) && draft.trim() !== '' ? Number(draft.trim()) : displayValue
      const nextVal = clampAndSnap(base + delta)
      setDraft(String(nextVal))
      if (nextVal !== displayValue) {
        onChange(nextVal)
      }
    }
  }

  return (
    <div className={`flex items-center gap-[0.625rem] ${className} ${disabled ? 'opacity-40' : ''}`}>
      <Slider
        value={[displayValue]}
        min={min}
        max={max}
        step={step}
        disabled={disabled}
        onValueChange={(vals) => {
          setIsEditing(false)
          onChange(roundToStep(vals[0]))
        }}
        className="flex-1 min-w-[6rem]"
      />
      <div
        className={`inline-flex items-center justify-end gap-[0.125rem] rounded-sm border px-[0.375rem] py-[0.125rem] text-xs font-mono font-semibold transition-colors ${
          disabled
            ? 'border-transparent bg-transparent text-accent-bright'
            : 'border-border-subtle/70 bg-panel-inset/70 text-accent-bright hover:border-border-accent/60 focus-within:border-border-accent focus-within:bg-panel-inset'
        }`}
      >
        <input
          type="text"
          inputMode={decimals > 0 ? 'decimal' : 'numeric'}
          disabled={disabled}
          value={isEditing ? draft : String(displayValue)}
          onFocus={(e) => {
            skipNextBlurCommitRef.current = false
            setDraft(String(displayValue))
            setIsEditing(true)
            e.currentTarget.select()
          }}
          onChange={(e) => setDraft(e.target.value)}
          onBlur={() => {
            if (skipNextBlurCommitRef.current) {
              skipNextBlurCommitRef.current = false
              return
            }
            commitDraft(draft)
          }}
          onKeyDown={handleKeyDown}
          className={`${inputWidthClass} bg-transparent text-right text-xs font-mono font-semibold text-accent-bright focus:outline-none disabled:cursor-not-allowed`}
        />
        {unit && <span className="text-foreground-muted font-normal select-none">{unit}</span>}
      </div>
    </div>
  )
}
