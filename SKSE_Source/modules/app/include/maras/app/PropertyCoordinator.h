#pragma once

#include "maras/foundation/DomainEnums.h"

#include "RE/Skyrim.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace MARAS::App {

    struct PropertyActionResult {
        bool success{ false };
        RE::FormID formId{ 0 };
        std::string message{};
    };

    class PropertyCoordinator {
    public:
        static PropertyCoordinator& GetSingleton();

        // Registers the player's current interior or custom-worldspace cell/location as a Player House,
        // placing a persistent HomeSandboxMarker at the player's position.
        PropertyActionResult RegisterHouseAtPlayer(std::string_view customName = {});

        // Moves an existing house's anchor marker (or places a replacement if lost) to where the player stands.
        PropertyActionResult MoveHouseMarkerToPlayer(RE::FormID houseId);

        // Renames a registered player house (empty string restores native name).
        PropertyActionResult RenameHouse(RE::FormID houseId, std::string_view customName);

        // Links/unlinks a secondary interior cell to a registered player house.
        PropertyActionResult LinkCurrentCellToHouse(RE::FormID houseId);
        PropertyActionResult UnlinkCellFromHouse(RE::FormID houseId, RE::FormID cellId);

        // Safely unregisters an empty player house, cleaning up custom markers and runtime keywords.
        PropertyActionResult UnregisterHouse(RE::FormID houseId);

        // Refreshes cached bed/marker/amenity inspection data for a house.
        PropertyActionResult RescanHouse(RE::FormID houseId);

        // Bulk-moves all family units and sole tenants from fromHouseId to toHouseId.
        PropertyActionResult EvacuateHouse(RE::FormID fromHouseId, RE::FormID toHouseId);

        // Assigns/relocates an adult spouse (with family unit) or sole child to targetHouseId and sets schedule mode.
        PropertyActionResult AssignTenantOrFamilyToHouse(
            RE::FormID anchorId,
            RE::FormID targetHouseId,
            Foundation::TenantScheduleMode scheduleMode = Foundation::TenantScheduleMode::StayAtHome);

        // Updates an adult tenant's 3-way schedule mode (StayAtHome / CommuteOffWork / OriginalRoutine).
        PropertyActionResult SetTenantScheduleMode(
            RE::FormID tenantId,
            Foundation::TenantScheduleMode scheduleMode);

        // Utility actions: teleport player to house/shared home, summon tenants, map-track or stop-share spouse home.
        PropertyActionResult TeleportPlayerToHouse(RE::FormID houseId);
        PropertyActionResult TeleportPlayerToSharedCell(RE::FormID cellId);
        PropertyActionResult SummonHouseTenants(RE::FormID houseId);
        PropertyActionResult TrackSharedHomeOnMap(RE::FormID spouseId);
        PropertyActionResult StopShareSpouseHome(RE::FormID spouseId);

        // Milestone 4: Custom child-support marker placement & nearest-container ChildChest binding.
        PropertyActionResult DropCustomChildMarker(RE::FormID houseId, Foundation::ChildMarkerSlot slot);
        PropertyActionResult BindNearestChildChest(RE::FormID houseId);
        PropertyActionResult ClearCustomChildMarker(RE::FormID houseId, Foundation::ChildMarkerSlot slot);

        // Fills any unfilled optional aliases on TTM_ChildrenSandbox using custom child markers (or house marker fallback).
        bool FillCustomHouseSandboxAliases(RE::TESQuest* sandboxQuest, RE::FormID houseId);

        // Post-load lifecycle: re-injects runtime LocTypePlayerHouse keywords for custom location-keyed houses.
        void ReconcileCustomHousesOnLoad();

        // Seeds lastTrackedCellHouseId_ from the player's loaded cell so post-load cell events don't fire a false house entry.
        void SeedTrackedCellHouseOnLoad();

        // Tracks player cell transitions for cell-keyed custom houses so child sandbox starts/stops cleanly.
        void OnPlayerCellChanged(RE::FormID newCellId);

        void Revert() noexcept;

    private:
        PropertyCoordinator() = default;
        ~PropertyCoordinator() = default;
        PropertyCoordinator(const PropertyCoordinator&) = delete;
        PropertyCoordinator& operator=(const PropertyCoordinator&) = delete;

        [[nodiscard]] RE::FormID ResolveCellKeyedHouse(RE::TESObjectCELL* cell) const;

        RE::FormID lastTrackedCellHouseId_{ 0 };
    };

}  // namespace MARAS::App
