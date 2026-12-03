import { MarkerStatus, PropertyChildMarkers } from '@/types/property'

const CHILD_MARKER_STATUS_KEYS: ReadonlyArray<keyof PropertyChildMarkers> = [
  'sandboxHome',
  'sandboxRoom',
  'sandboxOutside',
  'patrolChores',
  'diningTable',
  'dollMarker',
  'practiceDummy',
  'sceneMarker',
  'childChest',
  'petDoor',
]

export function getChildMarkerReadiness(markers: PropertyChildMarkers): {
  ready: number
  total: number
  percent: number
} {
  let ready = 0
  for (const key of CHILD_MARKER_STATUS_KEYS) {
    const val = markers[key] as MarkerStatus | undefined
    if (val === 'native' || val === 'custom') {
      ready += 1
    }
  }
  const total = CHILD_MARKER_STATUS_KEYS.length
  return {
    ready,
    total,
    percent: Math.round((ready / total) * 100),
  }
}
