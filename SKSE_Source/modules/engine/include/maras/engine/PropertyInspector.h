#pragma once

#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldState.h"
#include "maras/state/WorldTables.h"

#include "RE/Skyrim.h"

#include <cstdint>
#include <string>
#include <vector>

namespace MARAS::Engine {

    struct InspectedCellInfo {
        RE::FormID cellId{ 0 };
        std::string name{};
        bool isAnchor{ false };
        bool isManuallyLinked{ false };
        bool isLoaded{ false };
        std::uint16_t adultDoubleBeds{ 0 };
        std::uint16_t adultSingleBeds{ 0 };
        std::uint16_t childBeds{ 0 };
    };

    struct HouseSpouseShopInfo {
        RE::FormID spouseId{ 0 };
        std::string spouseName{};
        std::vector<std::string> shopTypes{};
    };

    struct HouseCityContext {
        RE::FormID settlementId{ 0 };
        std::string settlementName{};
        RE::FormID holdId{ 0 };
        std::string holdName{};
        bool isInCityOrTown{ false };
    };

    struct HouseInspectionReport {
        RE::FormID houseId{ 0 };
        std::string displayName{};
        std::string nativeName{};
        std::string pluginName{};
        RE::FormID markerId{ 0 };
        bool isCustomRegistered{ false };
        bool isCellKeyed{ false };
        bool isMissingForm{ false };
        bool isMissingMarker{ false };
        State::HouseCapabilityCache capabilities{};
        State::CustomChildMarkers customChildMarkers{};
        std::vector<InspectedCellInfo> cells{};
        HouseCityContext cityContext{};
        std::vector<HouseSpouseShopInfo> spouseShops{};
        std::vector<std::string> combinedShopTypes{};
    };

    struct PlayerLocationContext {
        RE::FormID currentCellId{ 0 };
        std::string currentCellName{};
        RE::FormID currentLocationId{ 0 };
        std::string currentLocationName{};
        RE::FormID currentWorldspaceId{ 0 };
        std::string currentWorldspaceName{};
        bool isInterior{ false };
        bool isCustomWorldspace{ false };
        bool isTamrielExterior{ false };
        bool canRegisterHere{ false };
        bool wouldBeCellKeyed{ false };
        RE::FormID existingRegisteredHouseId{ 0 };
        std::string existingRegisteredHouseName{};
        std::string blockReason{};
        std::uint16_t previewConnectedCells{ 0 };
    };

    class PropertyInspector {
    public:
        static PropertyInspector& GetSingleton();

        // Walks parentLoc upward while parent also carries LocTypePlayerHouse or BYOH_LocTypeHomestead.
        [[nodiscard]] static RE::BGSLocation* ResolveRootPlayerHouseLocation(RE::BGSLocation* loc);

        // Returns true if loc is a broad public/civic/dungeon location that must never receive LocTypePlayerHouse.
        [[nodiscard]] static bool IsBroadPublicOrCivicLocation(const RE::BGSLocation* loc);

        // Returns true if cell is inside Tamriel (0x0000003C) or another vanilla outdoor worldspace rather than an interior or private worldspace.
        [[nodiscard]] static bool IsCustomExteriorWorldspace(const RE::TESWorldSpace* ws);

        // Resolves the city/town/settlement and hold containing a location or cell.
        [[nodiscard]] HouseCityContext ResolveCityContextForLocation(const RE::BGSLocation* loc) const;
        [[nodiscard]] HouseCityContext ResolveCityContextForCell(const RE::TESObjectCELL* cell) const;
        [[nodiscard]] HouseCityContext ResolveCityContextForHouse(RE::FormID houseId) const;

        // Returns true if actor's original home/editor settlement matches the house's settlement.
        [[nodiscard]] bool IsActorInHomeCity(RE::FormID actorId, RE::FormID houseId) const;

        // Resolves all interior cells belonging to houseId (BGSLocation subtree + same-plugin interior door BFS + manual links).
        [[nodiscard]] std::vector<RE::TESObjectCELL*> ResolveHouseCells(
            RE::FormID houseId,
            const State::WorldStateSnapshot& snap) const;

        // Finds which registered player house owns a given cell or location (returns 0 if none).
        [[nodiscard]] RE::FormID FindRegisteredHouseForCellOrLocation(
            const RE::TESObjectCELL* cell,
            const RE::BGSLocation* loc,
            const State::WorldStateSnapshot& snap) const;

        // Scans house cells/location, returning a full inspection report (pure read-only; does not mutate WorldStore).
        [[nodiscard]] HouseInspectionReport InspectHouse(
            RE::FormID houseId,
            const State::WorldStateSnapshot& snap) const;

        // Scans and persists refreshed capability cache into WorldStore (call on main thread when cells are loaded).
        bool ScanAndCacheHouse(RE::FormID houseId);

        // Hooked from CellFullyLoadedEventSink: refreshes cache if cell belongs to a registered house.
        void OnCellFullyLoaded(RE::FormID cellId);

        // Inspects where the player is currently standing for the Dashboard's "Current Location" banner.
        [[nodiscard]] PlayerLocationContext InspectPlayerCurrentLocation(
            const State::WorldStateSnapshot& snap) const;

        // Computes multi-spouse shop specialties for all adult tenants housed at houseId.
        [[nodiscard]] std::vector<HouseSpouseShopInfo> ResolveHouseSpouseShops(
            RE::FormID houseId,
            const State::WorldStateSnapshot& snap) const;

        // Runtime LocTypePlayerHouse keyword management for dedicated custom BGSLocation houses.
        bool ApplyCustomPlayerHouseKeyword(RE::FormID locationId);
        bool RemoveCustomPlayerHouseKeyword(RE::FormID locationId);

        // Finds the nearest enabled non-respawning container within maxDistance of the player (for Milestone 4 Child Chest binding).
        [[nodiscard]] RE::TESObjectREFR* FindNearestPlayerContainer(float maxDistance = 350.0f) const;

    private:
        PropertyInspector() = default;
        ~PropertyInspector() = default;
        PropertyInspector(const PropertyInspector&) = delete;
        PropertyInspector& operator=(const PropertyInspector&) = delete;

        [[nodiscard]] std::vector<RE::TESObjectCELL*> CollectDoorConnectedInteriorCells(
            RE::TESObjectCELL* seedCell) const;
    };

}  // namespace MARAS::Engine
