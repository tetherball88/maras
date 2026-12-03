import React, { useCallback, useEffect, useMemo, useRef, useState } from 'react'
import { useUiPrefsStore, WindowRect } from '@/store/useUiPrefsStore'
import { useMarasStore } from '@/store/useMarasStore'
import { WindowLayoutProvider } from './WindowLayoutContext'
import { cn } from '@/lib/utils'

interface WindowFrameProps {
  isFullScreen: boolean
  onToggleFullScreen: () => void
  children: (helpers: {
    onHeaderMouseDown: (e: React.MouseEvent) => void
    onHeaderDoubleClick: (e: React.MouseEvent) => void
    isDragging: boolean
  }) => React.ReactNode
}

type ResizeDir = 'n' | 's' | 'e' | 'w' | 'nw' | 'ne' | 'sw' | 'se'

const MIN_WIDTH_REM = 32
const MIN_HEIGHT_REM = 24

function getRootFontSize(): number {
  if (typeof window === 'undefined') return 18
  const parsed = parseFloat(getComputedStyle(document.documentElement).fontSize)
  return Number.isFinite(parsed) && parsed > 0 ? parsed : 18
}

function getMargin(): number {
  return Math.max(8, Math.round(getRootFontSize() * 0.65))
}

function getMinDims(vw: number, vh: number): { minW: number; minH: number; margin: number } {
  const rootFont = getRootFontSize()
  const margin = getMargin()
  const maxW = Math.max(320, vw - margin * 2)
  const maxH = Math.max(260, vh - margin * 2)
  return {
    minW: Math.min(Math.round(rootFont * MIN_WIDTH_REM), maxW),
    minH: Math.min(Math.round(rootFont * MIN_HEIGHT_REM), maxH),
    margin,
  }
}

function computeDefaultRect(): WindowRect {
  const vw = typeof window !== 'undefined' ? window.innerWidth : 1280
  const vh = typeof window !== 'undefined' ? window.innerHeight : 720
  const rootFont = getRootFontSize()
  const { minW, minH } = getMinDims(vw, vh)
  const desiredW = Math.min(Math.round(rootFont * 68), Math.round(vw * 0.92))
  const desiredH = Math.min(Math.round(rootFont * 44), Math.round(vh * 0.9))
  const width = Math.max(minW, desiredW)
  const height = Math.max(minH, desiredH)
  return {
    x: Math.round((vw - width) / 2),
    y: Math.round((vh - height) / 2),
    width,
    height,
    vw,
    vh,
  }
}

function clampRect(rect: WindowRect): WindowRect {
  const vw = typeof window !== 'undefined' ? window.innerWidth : 1280
  const vh = typeof window !== 'undefined' ? window.innerHeight : 720
  const { minW, minH, margin } = getMinDims(vw, vh)
  const maxW = Math.max(320, vw - margin * 2)
  const maxH = Math.max(260, vh - margin * 2)

  // Proportionally scale saved rect if player changed game resolution (e.g. 1080p <-> 4K)
  let rawX = rect.x
  let rawY = rect.y
  let rawW = rect.width
  let rawH = rect.height
  if (rect.vw && rect.vh && (rect.vw !== vw || rect.vh !== vh)) {
    const sx = vw / rect.vw
    const sy = vh / rect.vh
    rawX *= sx
    rawW *= sx
    rawY *= sy
    rawH *= sy
  }

  const width = Math.max(minW, Math.min(maxW, Math.round(rawW)))
  const height = Math.max(minH, Math.min(maxH, Math.round(rawH)))
  const x = Math.max(margin, Math.min(vw - width - margin, Math.round(rawX)))
  const y = Math.max(margin, Math.min(vh - height - margin, Math.round(rawY)))
  return { x, y, width, height, vw, vh }
}

const RESIZE_HANDLES: { dir: ResizeDir; className: string }[] = [
  { dir: 'n', className: 'top-0 left-[0.625rem] right-[0.625rem] h-[0.375rem] cursor-ns-resize' },
  { dir: 's', className: 'bottom-0 left-[0.625rem] right-[0.625rem] h-[0.375rem] cursor-ns-resize' },
  { dir: 'e', className: 'right-0 top-[0.625rem] bottom-[0.625rem] w-[0.375rem] cursor-ew-resize' },
  { dir: 'w', className: 'left-0 top-[0.625rem] bottom-[0.625rem] w-[0.375rem] cursor-ew-resize' },
  { dir: 'nw', className: 'top-0 left-0 w-[0.75rem] h-[0.75rem] cursor-nwse-resize' },
  { dir: 'ne', className: 'top-0 right-0 w-[0.75rem] h-[0.75rem] cursor-nesw-resize' },
  { dir: 'sw', className: 'bottom-0 left-0 w-[0.75rem] h-[0.75rem] cursor-nesw-resize' },
  { dir: 'se', className: 'bottom-0 right-0 w-[0.875rem] h-[0.875rem] cursor-nwse-resize' },
]

export const WindowFrame: React.FC<WindowFrameProps> = ({
  isFullScreen,
  onToggleFullScreen,
  children,
}) => {
  const storedRect = useUiPrefsStore((s) => s.windowRect)
  const setStoredRect = useUiPrefsStore((s) => s.setWindowRect)
  const uiScale = useMarasStore((s) => s.settings.uiScale ?? 1)

  const [liveRect, setLiveRect] = useState<WindowRect>(() =>
    clampRect(storedRect ?? computeDefaultRect()),
  )
  const [viewportSize, setViewportSize] = useState(() => ({
    vw: typeof window !== 'undefined' ? window.innerWidth : 1280,
    vh: typeof window !== 'undefined' ? window.innerHeight : 720,
  }))
  const [isDragging, setIsDragging] = useState(false)
  const opRef = useRef<{
    mode: 'move' | 'resize'
    dir?: ResizeDir
    sx: number
    sy: number
    start: WindowRect
  } | null>(null)
  const latestRectRef = useRef<WindowRect>(liveRect)
  latestRectRef.current = liveRect

  // Sync when Reset Window clears storedRect or uiScale changes
  useEffect(() => {
    if (storedRect === null) {
      setLiveRect(clampRect(computeDefaultRect()))
    } else {
      setLiveRect(clampRect(storedRect))
    }
  }, [storedRect, uiScale])

  // Re-clamp on viewport resize
  useEffect(() => {
    const onResize = () => {
      setViewportSize({ vw: window.innerWidth, vh: window.innerHeight })
      setLiveRect((prev) => clampRect(prev))
    }
    window.addEventListener('resize', onResize)
    return () => window.removeEventListener('resize', onResize)
  }, [])

  // Pointer move/up listeners only while actively dragging/resizing
  useEffect(() => {
    if (!isDragging) return

    const onMouseMove = (e: MouseEvent) => {
      const op = opRef.current
      if (!op) return
      const dx = e.clientX - op.sx
      const dy = e.clientY - op.sy
      const vw = window.innerWidth
      const vh = window.innerHeight
      const { minW, minH, margin } = getMinDims(vw, vh)

      if (op.mode === 'move') {
        setLiveRect(
          clampRect({
            ...op.start,
            x: op.start.x + dx,
            y: op.start.y + dy,
            vw,
            vh,
          }),
        )
        return
      }

      const d = op.dir || 'se'
      let { x, y, width, height } = op.start

      if (d.includes('e')) {
        width = op.start.width + dx
      }
      if (d.includes('s')) {
        height = op.start.height + dy
      }
      if (d.includes('w')) {
        const clampedW = Math.max(minW, Math.min(op.start.x + op.start.width - margin, op.start.width - dx))
        x = op.start.x + (op.start.width - clampedW)
        width = clampedW
      }
      if (d.includes('n')) {
        const clampedH = Math.max(minH, Math.min(op.start.y + op.start.height - margin, op.start.height - dy))
        y = op.start.y + (op.start.height - clampedH)
        height = clampedH
      }

      setLiveRect(clampRect({ x, y, width, height, vw, vh }))
    }

    const onMouseUp = () => {
      opRef.current = null
      setIsDragging(false)
      setStoredRect(latestRectRef.current)
    }

    window.addEventListener('mousemove', onMouseMove)
    window.addEventListener('mouseup', onMouseUp)
    return () => {
      window.removeEventListener('mousemove', onMouseMove)
      window.removeEventListener('mouseup', onMouseUp)
    }
  }, [isDragging, setStoredRect])

  const onHeaderMouseDown = useCallback(
    (e: React.MouseEvent) => {
      if (isFullScreen || e.button !== 0) return
      const target = e.target as HTMLElement | null
      if (target?.closest('button, input, select, a, [role="menu"], [data-no-drag="true"]')) {
        return
      }
      e.preventDefault()
      opRef.current = {
        mode: 'move',
        sx: e.clientX,
        sy: e.clientY,
        start: latestRectRef.current,
      }
      setIsDragging(true)
    },
    [isFullScreen],
  )

  const onHeaderDoubleClick = useCallback(
    (e: React.MouseEvent) => {
      const target = e.target as HTMLElement | null
      if (target?.closest('button, input, select, a, [data-no-drag="true"]')) {
        return
      }
      onToggleFullScreen()
    },
    [onToggleFullScreen],
  )

  const startResize = useCallback(
    (dir: ResizeDir) => (e: React.MouseEvent) => {
      if (isFullScreen || e.button !== 0) return
      e.preventDefault()
      e.stopPropagation()
      opRef.current = {
        mode: 'resize',
        dir,
        sx: e.clientX,
        sy: e.clientY,
        start: latestRectRef.current,
      }
      setIsDragging(true)
    },
    [isFullScreen],
  )

  const frameStyle: React.CSSProperties | undefined = isFullScreen
    ? undefined
    : {
        left: `${liveRect.x}px`,
        top: `${liveRect.y}px`,
        width: `${liveRect.width}px`,
        height: `${liveRect.height}px`,
      }

  const layoutMetrics = useMemo(() => {
    const widthPx = isFullScreen ? viewportSize.vw : liveRect.width
    const heightPx = isFullScreen ? viewportSize.vh : liveRect.height
    const rootFont = getRootFontSize()
    const widthRem = widthPx / rootFont
    return {
      widthPx,
      heightPx,
      widthRem,
      isCompact: widthRem < 40,
      isNarrow: widthRem < 48,
      isMedium: widthRem < 56,
      isWide: widthRem >= 64,
    }
  }, [isFullScreen, viewportSize.vw, viewportSize.vh, liveRect.width, liveRect.height, uiScale])

  return (
    <WindowLayoutProvider metrics={layoutMetrics}>
      <div
        style={frameStyle}
        className={cn(
          'maras-window-surface flex flex-col overflow-hidden text-foreground-primary z-window',
          isFullScreen
            ? 'fixed inset-0 w-full h-full rounded-none border-0'
            : 'fixed rounded-lg border border-border-strong',
        )}
      >
        {!isFullScreen &&
          RESIZE_HANDLES.map((h) => (
            <div
              key={h.dir}
              onMouseDown={startResize(h.dir)}
              className={cn('absolute z-40', h.className)}
            />
          ))}

        {children({ onHeaderMouseDown, onHeaderDoubleClick, isDragging })}

        {!isFullScreen && (
          <svg
            viewBox="0 0 12 12"
            aria-hidden="true"
            className="w-[0.75rem] h-[0.75rem] absolute right-[0.25rem] bottom-[0.25rem] pointer-events-none opacity-40 text-accent"
            stroke="currentColor"
            strokeWidth="1.2"
          >
            <line x1="11" y1="3" x2="3" y2="11" />
            <line x1="11" y1="7" x2="7" y2="11" />
          </svg>
        )}
      </div>
    </WindowLayoutProvider>
  )
}
