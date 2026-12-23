#include "maras/domain/household/PropertyRules.h"

#include "maras/domain/household/DeceasedQueries.h"
#include "maras/domain/household/HouseholdRules.h"
#include "maras/foundation/StringUtils.h"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace MARAS::Domain::Household {

    namespace {

        [[nodiscard]] bool IsHousedYoungChild(
            const State::WorldStateSnapshot& snap,
            std::uint32_t tenantRawId) noexcept {
            if (Foundation::IsSyntheticChildRawId(tenantRawId)) {
                return true;
            }
            if (!snap.lineage) {
                return false;
            }
            const auto* rec = snap.lineage->FindChild(ChildId{ tenantRawId });
            return rec != nullptr && rec->stage != Foundation::ChildStage::Adult;
        }

        [[nodiscard]] std::string SanitizeCustomHouseName(std::string_view rawName) {
            std::string trimmed = Foundation::StringUtils::TrimStd(rawName);
            if (trimmed.size() > kMaxHouseCustomNameLen) {
                trimmed.resize(kMaxHouseCustomNameLen);
            }
            return trimmed;
        }

        void PruneDefaultHouseMetadata(State::HouseholdTable& hh, HouseId houseId) {
            if (const auto* meta = hh.FindHouseMetadata(houseId); meta && meta->IsDefaultEmpty()) {
                (void)hh.EraseHouseMetadata(houseId);
            }
        }

    }  // namespace

    HouseCapacitySummary EvaluateHouseCapacity(
        const State::HouseCapabilityCache& scan,
        std::uint16_t adultTenantCount,
        std::uint16_t childTenantCount) noexcept {
        HouseCapacitySummary out{};
        out.scanned = scan.scanned;
        out.adultDoubleBeds = scan.adultDoubleBeds;
        out.adultSingleBeds = scan.adultSingleBeds;
        out.adultSleepSlots = static_cast<std::uint16_t>(
            static_cast<std::uint32_t>(scan.adultDoubleBeds) * 2u + scan.adultSingleBeds);
        out.childBeds = scan.childBeds;
        out.adultTenantCount = adultTenantCount;
        out.childTenantCount = childTenantCount;
        out.childSandboxLimit = kChildSandboxAliasLimit;
        out.adultsOverCapacity = scan.scanned && (adultTenantCount > out.adultSleepSlots);
        out.childrenOverBedCapacity = scan.scanned && (childTenantCount > scan.childBeds);
        out.childrenAtSandboxCap = (childTenantCount >= kChildSandboxAliasLimit);
        return out;
    }

    ChildReadinessTier EvaluateChildReadiness(
        const State::HouseCapabilityCache& scan,
        const State::CustomChildMarkers& custom) noexcept {
        const std::uint32_t nativeMask = scan.nativeChildMarkerMask;
        const std::uint32_t customMask = custom.ComputeMask();
        const std::uint32_t effectiveMask = nativeMask | customMask;

        constexpr std::uint32_t kCoreHearthfireMask =
            State::ChildMarkerMask::kSandboxHome |
            State::ChildMarkerMask::kSandboxRoom |
            State::ChildMarkerMask::kChildChest;

        if ((nativeMask & kCoreHearthfireMask) == kCoreHearthfireMask && scan.childBeds > 0u) {
            return ChildReadinessTier::FullHearthfire;
        }
        if (custom.HasAny() &&
            ((effectiveMask & State::ChildMarkerMask::kSandboxHome) != 0u ||
             (effectiveMask & State::ChildMarkerMask::kSandboxRoom) != 0u ||
             (effectiveMask & State::ChildMarkerMask::kChildChest) != 0u ||
             scan.childBeds > 0u)) {
            return ChildReadinessTier::CustomConfigured;
        }
        if (scan.childBeds > 0u || (nativeMask & kCoreHearthfireMask) != 0u) {
            return ChildReadinessTier::PartialBedsOnly;
        }
        return ChildReadinessTier::BasicSandboxOnly;
    }

    std::vector<FamilyUnitGroup> BuildFamilyUnitsForHouse(
        const State::WorldStateSnapshot& snap,
        HouseId houseId) {
        std::vector<FamilyUnitGroup> units;
        if (!snap.household || houseId.IsNull()) {
            return units;
        }
        const auto* house = snap.household->FindHouse(houseId);
        if (!house) {
            return units;
        }

        std::vector<ActorId> adultTenants;
        std::vector<ChildId> childTenants;
        adultTenants.reserve(house->tenantOrder.size());
        childTenants.reserve(house->tenantOrder.size());

        for (const std::uint32_t rawId : house->tenantOrder) {
            if (rawId == 0 || rawId == Foundation::kPlayerRefRawId) {
                continue;
            }
            if (IsHousedYoungChild(snap, rawId)) {
                childTenants.emplace_back(rawId);
            } else {
                adultTenants.emplace_back(rawId);
            }
        }

        std::unordered_map<ActorId, std::size_t> spouseUnitIndex;
        spouseUnitIndex.reserve(adultTenants.size());
        units.reserve(adultTenants.size() + 1u);

        for (const ActorId spouseId : adultTenants) {
            FamilyUnitGroup group{};
            group.spouseId = spouseId;
            group.scheduleMode = snap.household->GetTenantScheduleMode(spouseId.raw());
            const auto rem = CanRemoveTenant(snap, spouseId.raw());
            bool hasSharedLivingChild = false;
            if (snap.lineage) {
                for (const auto& [cid, rec] : snap.lineage->AllChildren()) {
                    (void)cid;
                    if (rec.stage == Foundation::ChildStage::Adult ||
                        rec.stage == Foundation::ChildStage::Training ||
                        rec.stage == Foundation::ChildStage::Unborn) {
                        continue;
                    }
                    if (IsDeceased(snap, rec.childId.AsActorId())) {
                        continue;
                    }
                    if (rec.guardians.HasGuardian(ActorId::Player()) &&
                        rec.guardians.HasGuardian(spouseId)) {
                        hasSharedLivingChild = true;
                        break;
                    }
                }
            }
            group.canRemoveSpouse = rem.eligible && !hasSharedLivingChild;
            spouseUnitIndex.emplace(spouseId, units.size());
            units.push_back(std::move(group));
        }

        const bool groupFamilyUnit = !snap.settings || snap.settings->groupFamilyUnitHousing;
        std::vector<ChildId> soleChildren;
        for (const ChildId childId : childTenants) {
            ActorId matchedSpouse{};
            if (groupFamilyUnit && snap.lineage) {
                if (const auto* rec = snap.lineage->FindChild(childId)) {
                    const ActorId other = rec->guardians.HasGuardian(ActorId::Player())
                                              ? rec->guardians.OtherGuardian(ActorId::Player())
                                              : ActorId{};
                    if (!other.IsNull() && spouseUnitIndex.contains(other)) {
                        matchedSpouse = other;
                    } else if (!rec->guardians.slotA.IsNull() && !rec->guardians.slotA.IsPlayer() &&
                               spouseUnitIndex.contains(rec->guardians.slotA)) {
                        matchedSpouse = rec->guardians.slotA;
                    } else if (!rec->guardians.slotB.IsNull() && !rec->guardians.slotB.IsPlayer() &&
                               spouseUnitIndex.contains(rec->guardians.slotB)) {
                        matchedSpouse = rec->guardians.slotB;
                    }
                }
            }
            if (!matchedSpouse.IsNull()) {
                units[spouseUnitIndex[matchedSpouse]].children.push_back(childId);
            } else {
                soleChildren.push_back(childId);
            }
        }

        for (const ChildId soleChild : soleChildren) {
            FamilyUnitGroup soleGroup{};
            soleGroup.spouseId = ActorId{};
            soleGroup.scheduleMode = TenantScheduleMode::StayAtHome;
            soleGroup.canRemoveSpouse = false;
            soleGroup.children.push_back(soleChild);
            units.push_back(std::move(soleGroup));
        }

        return units;
    }

    bool CanUnregisterHouse(
        const State::WorldStateSnapshot& snap,
        HouseId houseId) noexcept {
        if (!snap.household || houseId.IsNull()) {
            return false;
        }
        const auto* house = snap.household->FindHouse(houseId);
        return house != nullptr && house->tenantOrder.empty();
    }

    std::vector<std::uint32_t> PlanEvacuateHouse(
        const State::WorldStateSnapshot& snap,
        HouseId fromHouseId,
        HouseId toHouseId) {
        std::vector<std::uint32_t> anchors;
        if (!snap.household || fromHouseId.IsNull() || toHouseId.IsNull() || fromHouseId == toHouseId) {
            return anchors;
        }
        if (!snap.household->FindHouse(fromHouseId) || !snap.household->FindHouse(toHouseId)) {
            return anchors;
        }

        const auto units = BuildFamilyUnitsForHouse(snap, fromHouseId);
        std::unordered_set<std::uint32_t> seen;
        for (const auto& unit : units) {
            if (!unit.spouseId.IsNull()) {
                if (seen.insert(unit.spouseId.raw()).second) {
                    anchors.push_back(unit.spouseId.raw());
                }
            } else {
                for (const ChildId cid : unit.children) {
                    if (seen.insert(cid.raw()).second) {
                        anchors.push_back(cid.raw());
                    }
                }
            }
        }
        return anchors;
    }

    bool ApplyRegisterCustomHouse(
        State::WorldState& ws,
        HouseId houseId,
        RefId markerId,
        CellId anchorCellId,
        bool isCellKeyed,
        std::string_view customName) {
        if (houseId.IsNull() || markerId.IsNull()) {
            return false;
        }
        auto& hh = ws.household.Write();
        if (!hh.RegisterHouse(houseId, markerId, false)) {
            return false;
        }
        State::HouseMetadataRecord meta{};
        if (const auto* existing = hh.FindHouseMetadata(houseId)) {
            meta = *existing;
        }
        meta.isCustomRegistered = true;
        meta.isCellKeyed = isCellKeyed;
        if (!anchorCellId.IsNull()) {
            meta.anchorCellId = anchorCellId;
        }
        const std::string sanitized = SanitizeCustomHouseName(customName);
        if (!sanitized.empty()) {
            meta.customName = sanitized;
        }
        hh.UpsertHouseMetadata(houseId, std::move(meta));
        return true;
    }

    bool ApplyRenameHouse(
        State::WorldState& ws,
        HouseId houseId,
        std::string_view rawName) {
        if (houseId.IsNull() || ws.household.Read().FindHouse(houseId) == nullptr) {
            return false;
        }
        auto& hh = ws.household.Write();
        State::HouseMetadataRecord meta{};
        if (const auto* existing = hh.FindHouseMetadata(houseId)) {
            meta = *existing;
        }
        meta.customName = SanitizeCustomHouseName(rawName);
        hh.UpsertHouseMetadata(houseId, std::move(meta));
        PruneDefaultHouseMetadata(hh, houseId);
        return true;
    }

    bool ApplyUpdateHouseCapabilityCache(
        State::WorldState& ws,
        HouseId houseId,
        const State::HouseCapabilityCache& cache,
        CellId anchorCellId) {
        if (houseId.IsNull() || ws.household.Read().FindHouse(houseId) == nullptr) {
            return false;
        }
        auto& hh = ws.household.Write();
        State::HouseMetadataRecord meta{};
        if (const auto* existing = hh.FindHouseMetadata(houseId)) {
            meta = *existing;
        }
        meta.cachedScan = cache;
        if (!anchorCellId.IsNull()) {
            meta.anchorCellId = anchorCellId;
        }
        hh.UpsertHouseMetadata(houseId, std::move(meta));
        PruneDefaultHouseMetadata(hh, houseId);
        return true;
    }

    bool ApplyLinkExtraCell(
        State::WorldState& ws,
        HouseId houseId,
        CellId cellId) {
        if (houseId.IsNull() || cellId.IsNull() || ws.household.Read().FindHouse(houseId) == nullptr) {
            return false;
        }
        auto& hh = ws.household.Write();
        State::HouseMetadataRecord meta{};
        if (const auto* existing = hh.FindHouseMetadata(houseId)) {
            meta = *existing;
        }
        if (meta.anchorCellId == cellId || cellId.raw() == houseId.raw()) {
            return false;
        }
        if (std::find(meta.linkedExtraCellIds.begin(), meta.linkedExtraCellIds.end(), cellId) !=
            meta.linkedExtraCellIds.end()) {
            return false;
        }
        if (meta.linkedExtraCellIds.size() >= kMaxLinkedExtraCells) {
            return false;
        }
        meta.linkedExtraCellIds.push_back(cellId);
        hh.UpsertHouseMetadata(houseId, std::move(meta));
        return true;
    }

    bool ApplyUnlinkExtraCell(
        State::WorldState& ws,
        HouseId houseId,
        CellId cellId) {
        if (houseId.IsNull() || cellId.IsNull() || ws.household.Read().FindHouse(houseId) == nullptr) {
            return false;
        }
        auto& hh = ws.household.Write();
        auto* existing = hh.FindHouseMetadataMutable(houseId);
        if (!existing) {
            return false;
        }
        const auto it = std::find(existing->linkedExtraCellIds.begin(), existing->linkedExtraCellIds.end(), cellId);
        if (it == existing->linkedExtraCellIds.end()) {
            return false;
        }
        existing->linkedExtraCellIds.erase(it);
        PruneDefaultHouseMetadata(hh, houseId);
        return true;
    }

    bool ApplyUnregisterHouse(
        State::WorldState& ws,
        HouseId houseId) {
        if (houseId.IsNull()) {
            return false;
        }
        return ws.household.Write().UnregisterHouse(houseId);
    }

    bool ApplySetTenantScheduleMode(
        State::WorldState& ws,
        std::uint32_t tenantRawId,
        TenantScheduleMode mode,
        HouseId* outHouseId) {
        if (tenantRawId == 0 || static_cast<std::uint8_t>(mode) >= static_cast<std::uint8_t>(TenantScheduleMode::_Count)) {
            return false;
        }
        const HouseId houseId = ws.household.Read().GetTenantHouse(tenantRawId);
        if (houseId.IsNull()) {
            return false;
        }
        // Young children always remain StayAtHome
        if (Foundation::IsSyntheticChildRawId(tenantRawId)) {
            mode = TenantScheduleMode::StayAtHome;
        } else if (const auto* childRec = ws.lineage.Read().FindChild(ChildId{ tenantRawId });
                   childRec != nullptr && childRec->stage != Foundation::ChildStage::Adult) {
            mode = TenantScheduleMode::StayAtHome;
        }

        ws.household.Write().SetTenantScheduleMode(tenantRawId, mode);
        if (outHouseId != nullptr) {
            *outHouseId = houseId;
        }
        return true;
    }

    std::optional<ChildMarkerSlot> ParseChildMarkerSlot(
        std::string_view raw,
        bool allowChildChest) noexcept {
        if (raw == "sandbox_home" || raw == "sandboxHome") {
            return ChildMarkerSlot::SandboxHome;
        }
        if (raw == "sandbox_room" || raw == "sandboxRoom") {
            return ChildMarkerSlot::SandboxRoom;
        }
        if (raw == "sandbox_outside" || raw == "sandboxOutside") {
            return ChildMarkerSlot::SandboxOutside;
        }
        if (raw == "patrol_chores_1" || raw == "patrolChores1") {
            return ChildMarkerSlot::PatrolChores1;
        }
        if (raw == "patrol_chores_2" || raw == "patrolChores2") {
            return ChildMarkerSlot::PatrolChores2;
        }
        if (raw == "doll_marker" || raw == "dollMarker") {
            return ChildMarkerSlot::DollMarker;
        }
        if (allowChildChest && (raw == "child_chest" || raw == "childChest")) {
            return ChildMarkerSlot::ChildChest;
        }
        return std::nullopt;
    }

    bool ApplySetCustomChildMarker(
        State::WorldState& ws,
        HouseId houseId,
        ChildMarkerSlot slot,
        RefId refId,
        RefId* outPreviousRef) {
        if (houseId.IsNull() ||
            static_cast<std::uint8_t>(slot) >= static_cast<std::uint8_t>(ChildMarkerSlot::_Count) ||
            ws.household.Read().FindHouse(houseId) == nullptr) {
            return false;
        }
        auto& hh = ws.household.Write();
        State::HouseMetadataRecord meta{};
        if (const auto* existing = hh.FindHouseMetadata(houseId)) {
            meta = *existing;
        }
        if (outPreviousRef != nullptr) {
            *outPreviousRef = meta.customChildMarkers.GetSlot(slot);
        }
        meta.customChildMarkers.SetSlot(slot, refId);
        hh.UpsertHouseMetadata(houseId, std::move(meta));
        PruneDefaultHouseMetadata(hh, houseId);
        return true;
    }

}  // namespace MARAS::Domain::Household
