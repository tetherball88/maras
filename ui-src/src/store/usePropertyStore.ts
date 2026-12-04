import { create } from 'zustand'
import {
  CustomChildMarkerSlot,
  PropertiesOverviewData,
  TenantScheduleMode,
} from '../types/property'
import { sendMarasAction } from './uiBridge'

const isGameBuild = typeof window !== 'undefined' && typeof (window as any).marasAction === 'function'

const mockPropertiesData: PropertiesOverviewData = {
  currentLocation: {
    cellId: '000165A8',
    cellName: 'Breezehome',
    locationId: '000165A7',
    locationName: 'Breezehome',
    worldspaceId: '',
    worldspaceName: '',
    isInterior: true,
    isCustomWorldspace: false,
    isTamrielExterior: false,
    canRegisterHere: true,
    wouldBeCellKeyed: false,
    existingRegisteredHouseId: '000165A7',
    existingRegisteredHouseName: 'Breezehome',
    blockReason: '',
    previewConnectedCells: 1,
  },
  playerHouses: [
    {
      houseId: '000165A7',
      displayName: 'Breezehome',
      nativeName: 'Breezehome',
      customName: '',
      pluginName: 'Skyrim.esm',
      markerId: 'FF001234',
      isCustomRegistered: false,
      isCellKeyed: false,
      isMissingForm: false,
      isMissingMarker: false,
      canUnregister: false,
      exteriorKind: 'city_residence',
      childReadiness: 'full_hearthfire',
      capacity: {
        scanned: true,
        adultDoubleBeds: 1,
        adultSingleBeds: 1,
        adultSleepSlots: 3,
        childBeds: 2,
        adultTenantCount: 2,
        childTenantCount: 2,
        childSandboxLimit: 20,
        adultsOverCapacity: false,
        childrenOverBedCapacity: false,
        childrenAtSandboxCap: false,
      },
      childMarkers: {
        nativeMask: 0x3ff,
        customMask: 0,
        sandboxHome: 'native',
        sandboxRoom: 'native',
        sandboxOutside: 'native',
        patrolChores: 'native',
        diningTable: 'native',
        dollMarker: 'native',
        practiceDummy: 'native',
        sceneMarker: 'native',
        childChest: 'native',
        petDoor: 'native',
        customChestName: '',
        hasCustomPatrolChores1: false,
        hasCustomPatrolChores2: false,
      },
      amenities: ['alchemy', 'cooking'],
      cells: [
        {
          cellId: '000165A8',
          name: 'Breezehome',
          isAnchor: true,
          isManuallyLinked: false,
          isLoaded: true,
          adultDoubleBeds: 1,
          adultSingleBeds: 1,
          childBeds: 2,
        },
      ],
      cityContext: {
        settlementId: '00018A56',
        settlementName: 'Whiterun',
        holdId: '00016772',
        holdName: 'Whiterun Hold',
        isInCityOrTown: true,
        pois: [
          { name: 'The Bannered Mare', category: 'tavern', markerId: '0001A6C1', isOutdoor: false, isCurated: false },
          { name: 'Whiterun Market', category: 'market', markerId: '0001A6C2', isOutdoor: true, isCurated: true },
          { name: 'Temple of Kynareth', category: 'temple', markerId: '0001A6C3', isOutdoor: false, isCurated: false },
          { name: 'Gildergreen Plaza', category: 'plaza', markerId: '0001A6C4', isOutdoor: true, isCurated: true },
        ],
      },
      shops: {
        combined: ['apothecary', 'general', 'blacksmith'],
        bySpouse: [
          { spouseId: '0001A69A', spouseName: 'Ysolda', shopTypes: ['general'] },
          { spouseId: '0001A697', spouseName: 'Arcadia', shopTypes: ['apothecary'] },
        ],
      },
      familyUnits: [
        {
          spouseId: '0001A69A',
          spouseName: 'Ysolda',
          scheduleMode: 'commute_off_work',
          isInHomeCity: true,
          canRemoveSpouse: false,
          activeOutingName: '',
          children: [
            { childId: '00003B8E', name: 'Lucia', stage: 'child', petName: 'Meeko', critterName: '' },
            { childId: '00003B8F', name: 'Sofie', stage: 'child', petName: '', critterName: 'Kit' },
          ],
        },
        {
          spouseId: '0001A697',
          spouseName: 'Arcadia',
          scheduleMode: 'stay_at_home',
          isInHomeCity: true,
          canRemoveSpouse: true,
          activeOutingName: 'The Bannered Mare',
          children: [],
        },
      ],
      visitingAdultChildren: [],
    },
    {
      houseId: '0300300E',
      displayName: 'Lakeview Manor',
      nativeName: 'Lakeview Manor',
      customName: '',
      pluginName: 'HearthFires.esm',
      markerId: 'FF002345',
      isCustomRegistered: false,
      isCellKeyed: false,
      isMissingForm: false,
      isMissingMarker: false,
      canUnregister: true,
      exteriorKind: 'private_homestead_yard',
      childReadiness: 'full_hearthfire',
      capacity: {
        scanned: true,
        adultDoubleBeds: 2,
        adultSingleBeds: 2,
        adultSleepSlots: 6,
        childBeds: 2,
        adultTenantCount: 0,
        childTenantCount: 0,
        childSandboxLimit: 20,
        adultsOverCapacity: false,
        childrenOverBedCapacity: false,
        childrenAtSandboxCap: false,
      },
      childMarkers: {
        nativeMask: 0x3ff,
        customMask: 0,
        sandboxHome: 'native',
        sandboxRoom: 'native',
        sandboxOutside: 'native',
        patrolChores: 'native',
        diningTable: 'native',
        dollMarker: 'native',
        practiceDummy: 'native',
        sceneMarker: 'native',
        childChest: 'native',
        petDoor: 'native',
        customChestName: '',
        hasCustomPatrolChores1: false,
        hasCustomPatrolChores2: false,
      },
      amenities: ['alchemy', 'enchanting', 'forge', 'grindstone', 'workbench', 'tanning', 'smelter', 'cooking', 'shrine'],
      cells: [
        {
          cellId: '03003010',
          name: 'Lakeview Manor',
          isAnchor: true,
          isManuallyLinked: false,
          isLoaded: false,
          adultDoubleBeds: 2,
          adultSingleBeds: 2,
          childBeds: 2,
        },
        {
          cellId: '03003011',
          name: 'Lakeview Manor Cellar',
          isAnchor: false,
          isManuallyLinked: false,
          isLoaded: false,
          adultDoubleBeds: 0,
          adultSingleBeds: 0,
          childBeds: 0,
        },
      ],
      cityContext: {
        settlementId: '',
        settlementName: '',
        holdId: '0001676F',
        holdName: 'Falkreath Hold',
        isInCityOrTown: false,
        pois: [],
      },
      shops: { combined: [], bySpouse: [] },
      familyUnits: [],
      visitingAdultChildren: [],
    },
  ],
  sharedHomes: [
    {
      cellId: '000165AE',
      name: "Ysolda's House",
      pluginName: 'Skyrim.esm',
      cityName: 'Whiterun',
      holdName: 'Whiterun Hold',
      originalWasPrivate: true,
      sharedBedCount: 1,
      doorCount: 1,
      hasCenterMarker: true,
      sharingSpouses: [
        {
          formId: '0001A69A',
          name: 'Ysolda',
          currentPlayerHomeName: 'Breezehome',
          livesHere: false,
        },
      ],
    },
  ],
  unsharedSpouseHomes: [
    {
      spouseId: '0001A697',
      spouseName: 'Arcadia',
      hasOriginalHome: true,
      homeCellId: '000165B7',
      homeCellName: "Arcadia's Cauldron",
      cityName: 'Whiterun',
      currentPlayerHomeName: 'Breezehome',
    },
    {
      spouseId: '000A2C94',
      spouseName: 'Lydia',
      hasOriginalHome: false,
      homeCellId: '',
      homeCellName: '',
      cityName: '',
      currentPlayerHomeName: '',
    },
  ],
  assignableUnits: [
    {
      anchorId: '0001A69A',
      anchorName: 'Ysolda',
      isSoleChild: false,
      currentHouseId: '000165A7',
      currentHouseName: 'Breezehome',
      childNames: ['Lucia', 'Sofie'],
      commuteEligibleHouseIds: ['000165A7'],
    },
    {
      anchorId: '0001A697',
      anchorName: 'Arcadia',
      isSoleChild: false,
      currentHouseId: '000165A7',
      currentHouseName: 'Breezehome',
      childNames: [],
      commuteEligibleHouseIds: ['000165A7'],
    },
    {
      anchorId: '000A2C94',
      anchorName: 'Lydia',
      isSoleChild: false,
      currentHouseId: '',
      currentHouseName: '',
      childNames: [],
      commuteEligibleHouseIds: ['000165A7'],
    },
  ],
}

interface PropertyStoreState {
  data: PropertiesOverviewData | null
  isLoading: boolean
  activeSubTab: 'player' | 'shared'
  selectedHouseId: string | null
  setPropertiesData: (data: PropertiesOverviewData | null) => void
  setActiveSubTab: (tab: 'player' | 'shared') => void
  setSelectedHouseId: (houseId: string | null) => void
  fetchProperties: () => void
  registerHouseAtPlayer: (customName?: string) => void
  moveHouseMarkerToPlayer: (houseId: string) => void
  renameHouse: (houseId: string, customName: string) => void
  linkCurrentCellToHouse: (houseId: string) => void
  unlinkCellFromHouse: (houseId: string, cellId: string) => void
  unregisterHouse: (houseId: string) => void
  rescanHouse: (houseId: string) => void
  evacuateHouse: (fromHouseId: string, toHouseId: string) => void
  assignTenantToHouse: (anchorId: string, houseId: string, scheduleMode?: TenantScheduleMode) => void
  setTenantScheduleMode: (formId: string, scheduleMode: TenantScheduleMode) => void
  removeTenantFromHouse: (formId: string) => void
  teleportToHouse: (houseId: string) => void
  teleportToSharedHome: (cellId: string) => void
  summonHouseTenants: (houseId: string) => void
  trackSharedHomeOnMap: (spouseId: string) => void
  stopShareSpouseHome: (spouseId: string) => void
  dropCustomChildMarker: (houseId: string, slot: CustomChildMarkerSlot) => void
  bindNearestChildChest: (houseId: string) => void
  clearCustomChildMarker: (houseId: string, slot: CustomChildMarkerSlot) => void
}

export const usePropertyStore = create<PropertyStoreState>((set, get) => ({
  data: isGameBuild ? null : mockPropertiesData,
  isLoading: false,
  activeSubTab: 'player',
  selectedHouseId: isGameBuild ? null : mockPropertiesData.playerHouses[0]?.houseId ?? null,

  setPropertiesData: (data) => {
    const prevSelected = get().selectedHouseId
    const houses = data?.playerHouses ?? []
    const stillExists = prevSelected && houses.some((h) => h.houseId === prevSelected)
    set({
      data,
      isLoading: false,
      selectedHouseId: stillExists ? prevSelected : houses[0]?.houseId ?? null,
    })
  },

  setActiveSubTab: (activeSubTab) => set({ activeSubTab }),
  setSelectedHouseId: (selectedHouseId) => set({ selectedHouseId }),

  fetchProperties: () => {
    if (typeof window !== 'undefined' && window.marasAction) {
      set({ isLoading: true })
      sendMarasAction('fetchProperties')
    } else {
      const cur = get().data ?? mockPropertiesData
      set({
        data: cur,
        isLoading: false,
        selectedHouseId: get().selectedHouseId ?? cur.playerHouses[0]?.houseId ?? null,
      })
    }
  },

  registerHouseAtPlayer: (customName = '') => {
    sendMarasAction('registerHouseAtPlayer', { customName })
  },

  moveHouseMarkerToPlayer: (houseId) => {
    sendMarasAction('moveHouseMarkerToPlayer', { houseId })
  },

  renameHouse: (houseId, customName) => {
    sendMarasAction('renameHouse', { houseId, customName })
    if (!isGameBuild) {
      const cur = get().data
      if (!cur) return
      set({
        data: {
          ...cur,
          playerHouses: cur.playerHouses.map((h) =>
            h.houseId === houseId
              ? { ...h, customName, displayName: customName.trim() || h.nativeName }
              : h,
          ),
        },
      })
    }
  },

  linkCurrentCellToHouse: (houseId) => {
    sendMarasAction('linkCurrentCellToHouse', { houseId })
  },

  unlinkCellFromHouse: (houseId, cellId) => {
    sendMarasAction('unlinkCellFromHouse', { houseId, cellId })
  },

  unregisterHouse: (houseId) => {
    sendMarasAction('unregisterHouse', { houseId })
    if (!isGameBuild) {
      const cur = get().data
      if (!cur) return
      const nextHouses = cur.playerHouses.filter((h) => h.houseId !== houseId)
      set({
        data: { ...cur, playerHouses: nextHouses },
        selectedHouseId: nextHouses[0]?.houseId ?? null,
      })
    }
  },

  rescanHouse: (houseId) => {
    sendMarasAction('rescanHouse', { houseId })
  },

  evacuateHouse: (fromHouseId, toHouseId) => {
    sendMarasAction('evacuateHouse', { fromHouseId, toHouseId })
  },

  assignTenantToHouse: (anchorId, houseId, scheduleMode = 'stay_at_home') => {
    sendMarasAction('assignTenantToHouse', { anchorId, houseId, scheduleMode })
  },

  setTenantScheduleMode: (formId, scheduleMode) => {
    sendMarasAction('setTenantScheduleMode', { formId, scheduleMode })
    if (!isGameBuild) {
      const cur = get().data
      if (!cur) return
      set({
        data: {
          ...cur,
          playerHouses: cur.playerHouses.map((h) => ({
            ...h,
            familyUnits: h.familyUnits.map((u) =>
              u.spouseId === formId ? { ...u, scheduleMode } : u,
            ),
          })),
        },
      })
    }
  },

  removeTenantFromHouse: (formId) => {
    sendMarasAction('setNPCCurrentHome', { formId, home: 'Unset' })
  },

  teleportToHouse: (houseId) => {
    sendMarasAction('teleportToHouse', { houseId })
  },

  teleportToSharedHome: (cellId) => {
    sendMarasAction('teleportToSharedHome', { cellId })
  },

  summonHouseTenants: (houseId) => {
    sendMarasAction('summonHouseTenants', { houseId })
  },

  trackSharedHomeOnMap: (spouseId) => {
    sendMarasAction('trackSharedHomeOnMap', { spouseId })
  },

  stopShareSpouseHome: (spouseId) => {
    sendMarasAction('stopShareSpouseHome', { spouseId })
    if (!isGameBuild) {
      const cur = get().data
      if (!cur) return
      set({
        data: {
          ...cur,
          sharedHomes: cur.sharedHomes
            .map((sh) => ({
              ...sh,
              sharingSpouses: sh.sharingSpouses.filter((s) => s.formId !== spouseId),
            }))
            .filter((sh) => sh.sharingSpouses.length > 0),
        },
      })
    }
  },

  dropCustomChildMarker: (houseId, slot) => {
    sendMarasAction('dropCustomChildMarker', { houseId, slot })
  },

  bindNearestChildChest: (houseId) => {
    sendMarasAction('bindNearestChildChest', { houseId })
  },

  clearCustomChildMarker: (houseId, slot) => {
    sendMarasAction('clearCustomChildMarker', { houseId, slot })
  },
}))
