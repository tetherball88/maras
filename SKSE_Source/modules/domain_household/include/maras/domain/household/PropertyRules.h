#pragma once

#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldState.h"

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace MARAS::Domain::Household {

    using Foundation::ActorId;
    using Foundation::CellId;
    using Foundation::ChildId;
    using Foundation::ChildMarkerSlot;
    using Foundation::ChildReadinessTier;
    using Foundation::HouseId;
    using Foundation::RefId;
    using Foundation::TenantScheduleMode;

    inline constexpr std::uint16_t kChildSandboxAliasLimit = 20u;
    inline constexpr std::size_t kMaxHouseCustomNameLen = 128u;
    inline constexpr std::size_t kMaxLinkedExtraCells = 64u;

    struct HouseCapacitySummary {
        bool scanned{ false };
        std::uint16_t adultDoubleBeds{ 0 };
        std::uint16_t adultSingleBeds{ 0 };
        std::uint16_t adultSleepSlots{ 0 };
        std::uint16_t childBeds{ 0 };
        std::uint16_t adultTenantCount{ 0 };
        std::uint16_t childTenantCount{ 0 };
        std::uint16_t childSandboxLimit{ kChildSandboxAliasLimit };
        bool adultsOverCapacity{ false };
        bool childrenOverBedCapacity{ false };
        bool childrenAtSandboxCap{ false };

        bool operator==(const HouseCapacitySummary&) const noexcept = default;
    };

    struct FamilyUnitGroup {
        ActorId spouseId{};
        TenantScheduleMode scheduleMode{ TenantScheduleMode::StayAtHome };
        bool canRemoveSpouse{ false };
        std::vector<ChildId> children{};

        bool operator==(const FamilyUnitGroup&) const = default;
    };

    [[nodiscard]] HouseCapacitySummary EvaluateHouseCapacity(
        const State::HouseCapabilityCache& scan,
        std::uint16_t adultTenantCount,
        std::uint16_t childTenantCount) noexcept;

    [[nodiscard]] ChildReadinessTier EvaluateChildReadiness(
        const State::HouseCapabilityCache& scan,
        const State::CustomChildMarkers& custom) noexcept;

    [[nodiscard]] std::vector<FamilyUnitGroup> BuildFamilyUnitsForHouse(
        const State::WorldStateSnapshot& snap,
        HouseId houseId);

    [[nodiscard]] bool CanUnregisterHouse(
        const State::WorldStateSnapshot& snap,
        HouseId houseId) noexcept;

    [[nodiscard]] std::vector<std::uint32_t> PlanEvacuateHouse(
        const State::WorldStateSnapshot& snap,
        HouseId fromHouseId,
        HouseId toHouseId);

    bool ApplyRegisterCustomHouse(
        State::WorldState& ws,
        HouseId houseId,
        RefId markerId,
        CellId anchorCellId,
        bool isCellKeyed,
        std::string_view customName);

    bool ApplyRenameHouse(
        State::WorldState& ws,
        HouseId houseId,
        std::string_view rawName);

    bool ApplyUpdateHouseCapabilityCache(
        State::WorldState& ws,
        HouseId houseId,
        const State::HouseCapabilityCache& cache,
        CellId anchorCellId = {});

    bool ApplyLinkExtraCell(
        State::WorldState& ws,
        HouseId houseId,
        CellId cellId);

    bool ApplyUnlinkExtraCell(
        State::WorldState& ws,
        HouseId houseId,
        CellId cellId);

    bool ApplyUnregisterHouse(
        State::WorldState& ws,
        HouseId houseId);

    bool ApplySetTenantScheduleMode(
        State::WorldState& ws,
        std::uint32_t tenantRawId,
        TenantScheduleMode mode,
        HouseId* outHouseId = nullptr);

    [[nodiscard]] std::optional<ChildMarkerSlot> ParseChildMarkerSlot(
        std::string_view raw,
        bool allowChildChest = true) noexcept;

    bool ApplySetCustomChildMarker(
        State::WorldState& ws,
        HouseId houseId,
        ChildMarkerSlot slot,
        RefId refId,
        RefId* outPreviousRef = nullptr);

}  // namespace MARAS::Domain::Household
