export type TenantScheduleMode = 'stay_at_home' | 'commute_off_work' | 'original_routine'

export type ExteriorKind = 'none' | 'city_residence' | 'private_homestead_yard' | 'custom_worldspace'

export type ChildReadinessTier =
  | 'full_hearthfire'
  | 'custom_configured'
  | 'partial_beds_only'
  | 'basic_sandbox_only'

export type MarkerStatus = 'native' | 'custom' | 'missing'

export type CustomChildMarkerSlot =
  | 'sandbox_home'
  | 'sandbox_room'
  | 'sandbox_outside'
  | 'patrol_chores_1'
  | 'patrol_chores_2'
  | 'doll_marker'
  | 'child_chest'

export interface CityPoiItem {
  name: string
  category: string
  markerId: string
  isOutdoor: boolean
  isCurated: boolean
}

export interface PlayerLocationContext {
  cellId: string
  cellName: string
  locationId: string
  locationName: string
  worldspaceId: string
  worldspaceName: string
  isInterior: boolean
  isCustomWorldspace: boolean
  isTamrielExterior: boolean
  canRegisterHere: boolean
  wouldBeCellKeyed: boolean
  existingRegisteredHouseId: string
  existingRegisteredHouseName: string
  blockReason: string
  previewConnectedCells: number
}

export interface PropertyCellInfo {
  cellId: string
  name: string
  isAnchor: boolean
  isManuallyLinked: boolean
  isLoaded: boolean
  adultDoubleBeds: number
  adultSingleBeds: number
  childBeds: number
}

export interface PropertyCapacity {
  scanned: boolean
  adultDoubleBeds: number
  adultSingleBeds: number
  adultSleepSlots: number
  childBeds: number
  adultTenantCount: number
  childTenantCount: number
  childSandboxLimit: number
  adultsOverCapacity: boolean
  childrenOverBedCapacity: boolean
  childrenAtSandboxCap: boolean
}

export interface PropertyChildMarkers {
  nativeMask: number
  customMask: number
  sandboxHome: MarkerStatus
  sandboxRoom: MarkerStatus
  sandboxOutside: MarkerStatus
  patrolChores: MarkerStatus
  diningTable: MarkerStatus
  dollMarker: MarkerStatus
  practiceDummy: MarkerStatus
  sceneMarker: MarkerStatus
  childChest: MarkerStatus
  petDoor: MarkerStatus
  customChestName: string
  hasCustomPatrolChores1: boolean
  hasCustomPatrolChores2: boolean
}

export interface PropertySpouseShop {
  spouseId: string
  spouseName: string
  shopTypes: string[]
}

export interface PropertyChildMember {
  childId: string
  name: string
  stage: string
  petName: string
  critterName: string
}

export interface PropertyFamilyUnit {
  spouseId: string
  spouseName: string
  scheduleMode: TenantScheduleMode
  isInHomeCity: boolean
  canRemoveSpouse: boolean
  activeOutingName: string
  children: PropertyChildMember[]
}

export interface VisitingAdultChild {
  childId: string
  name: string
  arrivedGameDay: number
  stayDurationDays: number
}

export interface PropertyCityContext {
  settlementId: string
  settlementName: string
  holdId: string
  holdName: string
  isInCityOrTown: boolean
  pois: CityPoiItem[]
}

export interface PlayerPropertyItem {
  houseId: string
  displayName: string
  nativeName: string
  customName: string
  pluginName: string
  markerId: string
  isCustomRegistered: boolean
  isCellKeyed: boolean
  isMissingForm: boolean
  isMissingMarker: boolean
  canUnregister: boolean
  exteriorKind: ExteriorKind
  childReadiness: ChildReadinessTier
  capacity: PropertyCapacity
  childMarkers: PropertyChildMarkers
  amenities: string[]
  cells: PropertyCellInfo[]
  cityContext: PropertyCityContext
  shops: {
    combined: string[]
    bySpouse: PropertySpouseShop[]
  }
  familyUnits: PropertyFamilyUnit[]
  visitingAdultChildren: VisitingAdultChild[]
}

export interface SharedHomeSpouse {
  formId: string
  name: string
  currentPlayerHomeName: string
  livesHere: boolean
}

export interface SharedHomeItem {
  cellId: string
  name: string
  pluginName: string
  cityName: string
  holdName: string
  originalWasPrivate: boolean
  sharedBedCount: number
  doorCount: number
  hasCenterMarker: boolean
  sharingSpouses: SharedHomeSpouse[]
}

export interface UnsharedSpouseHomeItem {
  spouseId: string
  spouseName: string
  hasOriginalHome: boolean
  homeCellId: string
  homeCellName: string
  cityName: string
  currentPlayerHomeName: string
}

export interface AssignableFamilyUnit {
  anchorId: string
  anchorName: string
  isSoleChild: boolean
  currentHouseId: string
  currentHouseName: string
  childNames: string[]
  commuteEligibleHouseIds?: string[]
}

export interface PropertiesOverviewData {
  currentLocation: PlayerLocationContext
  playerHouses: PlayerPropertyItem[]
  sharedHomes: SharedHomeItem[]
  unsharedSpouseHomes: UnsharedSpouseHomeItem[]
  assignableUnits: AssignableFamilyUnit[]
}
