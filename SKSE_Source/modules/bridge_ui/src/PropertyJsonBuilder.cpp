#include "maras/bridge_ui/PropertyJsonBuilder.h"

#include "maras/app/HouseholdUseCases.h"
#include "maras/app/SpouseOutingCoordinator.h"
#include "maras/domain/household/DeceasedQueries.h"
#include "maras/domain/household/PropertyRules.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/BedOwnershipReconciler.h"
#include "maras/engine/CityPoiIndex.h"
#include "maras/engine/HouseholdEngineOps.h"
#include "maras/engine/PropertyInspector.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/projection/PerspectiveView.h"
#include "maras/state/SpatialActorSnapshot.h"
#include "maras/state/WorldStore.h"

#include <algorithm>
#include <format>
#include <string>
#include <unordered_set>

namespace MARAS::Bridge::Ui {

    namespace {

        [[nodiscard]] std::string HexId(RE::FormID id) {
            return id != 0 ? std::format("{:08X}", id) : "";
        }

        [[nodiscard]] const char* ScheduleModeToString(State::TenantScheduleMode mode) noexcept {
            switch (mode) {
                case State::TenantScheduleMode::CommuteOffWork:
                    return "commute_off_work";
                case State::TenantScheduleMode::OriginalRoutine:
                    return "original_routine";
                case State::TenantScheduleMode::StayAtHome:
                default:
                    return "stay_at_home";
            }
        }

        [[nodiscard]] const char* ExteriorKindToString(State::HouseExteriorKind kind) noexcept {
            switch (kind) {
                case State::HouseExteriorKind::CityResidence:
                    return "city_residence";
                case State::HouseExteriorKind::PrivateHomesteadYard:
                    return "private_homestead_yard";
                case State::HouseExteriorKind::CustomWorldspace:
                    return "custom_worldspace";
                case State::HouseExteriorKind::None:
                default:
                    return "none";
            }
        }

        [[nodiscard]] const char* ChildReadinessToString(State::ChildReadinessTier tier) noexcept {
            switch (tier) {
                case State::ChildReadinessTier::FullHearthfire:
                    return "full_hearthfire";
                case State::ChildReadinessTier::CustomConfigured:
                    return "custom_configured";
                case State::ChildReadinessTier::PartialBedsOnly:
                    return "partial_beds_only";
                case State::ChildReadinessTier::BasicSandboxOnly:
                default:
                    return "basic_sandbox_only";
            }
        }

        [[nodiscard]] const char* ChildStageToString(State::ChildStage stage) noexcept {
            switch (stage) {
                case State::ChildStage::Unborn: return "unborn";
                case State::ChildStage::Infant: return "infant";
                case State::ChildStage::Child: return "child";
                case State::ChildStage::Training: return "training";
                case State::ChildStage::Adult: return "adult";
                default: return "child";
            }
        }

        [[nodiscard]] nlohmann::json BuildAmenitiesArray(std::uint32_t mask) {
            nlohmann::json arr = nlohmann::json::array();
            if (mask & State::HouseAmenityMask::kAlchemy) arr.push_back("alchemy");
            if (mask & State::HouseAmenityMask::kEnchanting) arr.push_back("enchanting");
            if (mask & State::HouseAmenityMask::kForge) arr.push_back("forge");
            if (mask & State::HouseAmenityMask::kGrindstone) arr.push_back("grindstone");
            if (mask & State::HouseAmenityMask::kWorkbench) arr.push_back("workbench");
            if (mask & State::HouseAmenityMask::kTanningRack) arr.push_back("tanning");
            if (mask & State::HouseAmenityMask::kSmelter) arr.push_back("smelter");
            if (mask & State::HouseAmenityMask::kCooking) arr.push_back("cooking");
            if (mask & State::HouseAmenityMask::kShrine) arr.push_back("shrine");
            return arr;
        }

        [[nodiscard]] std::string ResolveRefDisplayName(RE::FormID refId) {
            if (refId == 0) {
                return {};
            }
            if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(refId)) {
                if (const char* name = ref->GetDisplayFullName(); name && name[0] != '\0') {
                    return name;
                }
                if (auto* base = ref->GetBaseObject()) {
                    if (const char* bname = base->GetName(); bname && bname[0] != '\0') {
                        return bname;
                    }
                }
            }
            return HexId(refId);
        }

        [[nodiscard]] std::string ResolveActorName(
            RE::FormID id,
            const State::WorldStateSnapshot& snap) {
            if (id == 0) {
                return {};
            }
            if (snap.lineage) {
                if (const auto* child = snap.lineage->FindChild(State::ChildId{ id });
                    child && !child->name.empty()) {
                    return child->name;
                }
            }
            std::string name = ActorSvc::GetName(id);
            if (!name.empty()) {
                return name;
            }
            return HexId(id);
        }

    }  // namespace

    nlohmann::json BuildPropertiesOverviewJson() {
        const auto worldSnap = State::WorldStore::GetSingleton().Snapshot();
        const auto spatialSnap = State::SpatialSnapshotStore::GetSingleton().Snapshot();
        const auto view = Projection::PerspectiveView::ForDashboard(worldSnap, spatialSnap);
        auto& inspector = Engine::PropertyInspector::GetSingleton();
        auto& spatialIdx = SpatialWorldIndex::GetSingleton();

        nlohmann::json root = nlohmann::json::object();

        // 1. Current Player Location Banner Context
        const auto curCtx = inspector.InspectPlayerCurrentLocation(*worldSnap);
        root["currentLocation"] = {
            { "cellId", HexId(curCtx.currentCellId) },
            { "cellName", curCtx.currentCellName },
            { "locationId", HexId(curCtx.currentLocationId) },
            { "locationName", curCtx.currentLocationName },
            { "worldspaceId", HexId(curCtx.currentWorldspaceId) },
            { "worldspaceName", curCtx.currentWorldspaceName },
            { "isInterior", curCtx.isInterior },
            { "isCustomWorldspace", curCtx.isCustomWorldspace },
            { "isTamrielExterior", curCtx.isTamrielExterior },
            { "canRegisterHere", curCtx.canRegisterHere },
            { "wouldBeCellKeyed", curCtx.wouldBeCellKeyed },
            { "existingRegisteredHouseId", HexId(curCtx.existingRegisteredHouseId) },
            { "existingRegisteredHouseName", curCtx.existingRegisteredHouseName },
            { "blockReason", curCtx.blockReason },
            { "previewConnectedCells", curCtx.previewConnectedCells }
        };

        // 2. Registered Player Houses
        nlohmann::json housesArr = nlohmann::json::array();
        if (worldSnap && worldSnap->household) {
            for (const auto& houseRec : worldSnap->household->AllHouses()) {
                const RE::FormID houseId = houseRec.houseId.raw();
                const auto report = inspector.InspectHouse(houseId, *worldSnap);
                const auto units = Domain::Household::BuildFamilyUnitsForHouse(*worldSnap, houseRec.houseId);

                std::uint16_t adultCount = 0;
                std::uint16_t childCount = 0;
                for (const auto& u : units) {
                    if (!u.spouseId.IsNull()) {
                        ++adultCount;
                    }
                    childCount = static_cast<std::uint16_t>(childCount + u.children.size());
                }

                const auto cap = Domain::Household::EvaluateHouseCapacity(report.capabilities, adultCount, childCount);
                const auto readiness = Domain::Household::EvaluateChildReadiness(
                    report.capabilities, report.customChildMarkers);
                const auto* meta = worldSnap->household->FindHouseMetadata(houseRec.houseId);

                const std::uint32_t nativeMask = report.capabilities.nativeChildMarkerMask;
                const std::uint32_t customMask = report.customChildMarkers.ComputeMask();
                const auto markerStatus = [&](std::uint32_t bit, State::RefId customRef) -> const char* {
                    if ((nativeMask & bit) != 0u) return "native";
                    if (!customRef.IsNull()) return "custom";
                    return "missing";
                };

                nlohmann::json cellsArr = nlohmann::json::array();
                for (const auto& c : report.cells) {
                    cellsArr.push_back({
                        { "cellId", HexId(c.cellId) },
                        { "name", c.name },
                        { "isAnchor", c.isAnchor },
                        { "isManuallyLinked", c.isManuallyLinked },
                        { "isLoaded", c.isLoaded },
                        { "adultDoubleBeds", c.adultDoubleBeds },
                        { "adultSingleBeds", c.adultSingleBeds },
                        { "childBeds", c.childBeds }
                    });
                }

                nlohmann::json shopsBySpouseArr = nlohmann::json::array();
                for (const auto& sp : report.spouseShops) {
                    shopsBySpouseArr.push_back({
                        { "spouseId", HexId(sp.spouseId) },
                        { "spouseName", sp.spouseName },
                        { "shopTypes", sp.shopTypes }
                    });
                }

                nlohmann::json familyUnitsArr = nlohmann::json::array();
                for (const auto& u : units) {
                    nlohmann::json kidsArr = nlohmann::json::array();
                    for (const State::ChildId cid : u.children) {
                        const auto perceived = view.GetPerceivedChild(cid);
                        const std::string cName =
                            (perceived && !perceived->name.empty())
                                ? perceived->name
                                : ResolveActorName(cid.raw(), *worldSnap);
                        const State::ChildStage stage =
                            perceived ? perceived->stage : State::ChildStage::Child;
                        std::string petName;
                        std::string critterName;
                        if (const auto* hhChild = worldSnap->household->FindChildState(cid)) {
                            if (!hhChild->petId.IsNull()) {
                                petName = ResolveActorName(hhChild->petId.raw(), *worldSnap);
                            }
                            if (!hhChild->critterId.IsNull()) {
                                critterName = ResolveActorName(hhChild->critterId.raw(), *worldSnap);
                            }
                        }
                        kidsArr.push_back({
                            { "childId", HexId(cid.raw()) },
                            { "name", cName },
                            { "stage", ChildStageToString(stage) },
                            { "petName", petName },
                            { "critterName", critterName }
                        });
                    }

                    const bool hasSpouse = !u.spouseId.IsNull();
                    const std::string outingName =
                        hasSpouse ? App::SpouseOutingCoordinator::GetSingleton().GetActiveOutingName(u.spouseId.raw())
                                  : std::string{};
                    familyUnitsArr.push_back({
                        { "spouseId", hasSpouse ? HexId(u.spouseId.raw()) : "" },
                        { "spouseName", hasSpouse ? ResolveActorName(u.spouseId.raw(), *worldSnap) : "" },
                        { "scheduleMode", ScheduleModeToString(u.scheduleMode) },
                        { "isInHomeCity", hasSpouse && inspector.IsActorInHomeCity(u.spouseId.raw(), houseId) },
                        { "canRemoveSpouse", u.canRemoveSpouse },
                        { "activeOutingName", outingName },
                        { "children", std::move(kidsArr) }
                    });
                }

                // Visiting Stage 4 Adult Children currently targeting this house
                nlohmann::json visitingArr = nlohmann::json::array();
                for (const auto& [cid, travel] : worldSnap->household->AllAdultChildTravel()) {
                    if (!travel.isFamilyVisit) {
                        continue;
                    }
                    const bool matchesHouse =
                        (travel.targetLocationId.raw() == houseId) ||
                        (!houseRec.markerId.IsNull() && travel.targetMarkerId == houseRec.markerId);
                    if (!matchesHouse) {
                        continue;
                    }
                    const auto perceived = view.GetPerceivedChild(cid);
                    if (!perceived) {
                        continue;
                    }
                    visitingArr.push_back({
                        { "childId", HexId(cid.raw()) },
                        { "name", !perceived->name.empty() ? perceived->name : ResolveActorName(cid.raw(), *worldSnap) },
                        { "arrivedGameDay", travel.arrivedGameDay },
                        { "stayDurationDays", travel.stayDurationDays }
                    });
                }

                nlohmann::json poisArr = nlohmann::json::array();
                if (report.cityContext.isInCityOrTown && report.cityContext.settlementId != 0) {
                    const auto cityPois = Engine::CityPoiIndex::GetSingleton().GetPoisForSettlement(
                        report.cityContext.settlementId);
                    for (const auto& p : cityPois) {
                        poisArr.push_back({
                            { "name", p.name },
                            { "category", Engine::CityPoiIndex::CategoryToString(p.category) },
                            { "markerId", HexId(p.markerId) },
                            { "isOutdoor", p.isOutdoor },
                            { "isCurated", p.isCurated }
                        });
                    }
                }

                nlohmann::json hObj = {
                    { "houseId", HexId(houseId) },
                    { "displayName", report.displayName },
                    { "nativeName", report.nativeName },
                    { "customName", (meta ? meta->customName : "") },
                    { "pluginName", report.pluginName },
                    { "markerId", HexId(report.markerId) },
                    { "isCustomRegistered", report.isCustomRegistered },
                    { "isCellKeyed", report.isCellKeyed },
                    { "isMissingForm", report.isMissingForm },
                    { "isMissingMarker", report.isMissingMarker },
                    { "canUnregister", Domain::Household::CanUnregisterHouse(*worldSnap, houseRec.houseId) },
                    { "exteriorKind", ExteriorKindToString(report.capabilities.exteriorKind) },
                    { "childReadiness", ChildReadinessToString(readiness) },
                    { "capacity", {
                        { "scanned", cap.scanned },
                        { "adultDoubleBeds", cap.adultDoubleBeds },
                        { "adultSingleBeds", cap.adultSingleBeds },
                        { "adultSleepSlots", cap.adultSleepSlots },
                        { "childBeds", cap.childBeds },
                        { "adultTenantCount", cap.adultTenantCount },
                        { "childTenantCount", cap.childTenantCount },
                        { "childSandboxLimit", cap.childSandboxLimit },
                        { "adultsOverCapacity", cap.adultsOverCapacity },
                        { "childrenOverBedCapacity", cap.childrenOverBedCapacity },
                        { "childrenAtSandboxCap", cap.childrenAtSandboxCap }
                    }},
                    { "childMarkers", {
                        { "nativeMask", nativeMask },
                        { "customMask", customMask },
                        { "sandboxHome", markerStatus(State::ChildMarkerMask::kSandboxHome, report.customChildMarkers.sandboxHome) },
                        { "sandboxRoom", markerStatus(State::ChildMarkerMask::kSandboxRoom, report.customChildMarkers.sandboxRoom) },
                        { "sandboxOutside", markerStatus(State::ChildMarkerMask::kSandboxOutside, report.customChildMarkers.sandboxOutside) },
                        { "patrolChores", markerStatus(State::ChildMarkerMask::kPatrolChores,
                                                       !report.customChildMarkers.patrolChores1.IsNull()
                                                           ? report.customChildMarkers.patrolChores1
                                                           : report.customChildMarkers.patrolChores2) },
                        { "diningTable", ((nativeMask & State::ChildMarkerMask::kDiningTable) != 0u) ? "native" : "missing" },
                        { "dollMarker", markerStatus(State::ChildMarkerMask::kDollMarker, report.customChildMarkers.dollMarker) },
                        { "practiceDummy", ((nativeMask & State::ChildMarkerMask::kPracticeDummy) != 0u) ? "native" : "missing" },
                        { "sceneMarker", ((nativeMask & State::ChildMarkerMask::kSceneMarker) != 0u) ? "native" : "missing" },
                        { "childChest", markerStatus(State::ChildMarkerMask::kChildChest, report.customChildMarkers.childChest) },
                        { "petDoor", ((nativeMask & State::ChildMarkerMask::kPetDoor) != 0u) ? "native" : "missing" },
                        { "customChestName", ResolveRefDisplayName(report.customChildMarkers.childChest.raw()) },
                        { "hasCustomPatrolChores1", !report.customChildMarkers.patrolChores1.IsNull() },
                        { "hasCustomPatrolChores2", !report.customChildMarkers.patrolChores2.IsNull() }
                    }},
                    { "amenities", BuildAmenitiesArray(report.capabilities.amenityMask) },
                    { "cells", std::move(cellsArr) },
                    { "cityContext", {
                        { "settlementId", HexId(report.cityContext.settlementId) },
                        { "settlementName", report.cityContext.settlementName },
                        { "holdId", HexId(report.cityContext.holdId) },
                        { "holdName", report.cityContext.holdName },
                        { "isInCityOrTown", report.cityContext.isInCityOrTown },
                        { "pois", std::move(poisArr) }
                    }},
                    { "shops", {
                        { "combined", report.combinedShopTypes },
                        { "bySpouse", std::move(shopsBySpouseArr) }
                    }},
                    { "familyUnits", std::move(familyUnitsArr) },
                    { "visitingAdultChildren", std::move(visitingArr) }
                };

                housesArr.push_back(std::move(hObj));
            }
        }
        root["playerHouses"] = std::move(housesArr);

        // 3. Active Shared Spouse Homes ('SPAS')
        nlohmann::json sharedHomesArr = nlohmann::json::array();
        std::unordered_set<RE::FormID> spousesCurrentlySharing;
        if (worldSnap && worldSnap->household) {
            for (const auto& [cellId, rec] : worldSnap->household->AllSharedCells()) {
                if (!rec.sharedWithPlayer || rec.sharingSpouses.empty()) {
                    continue;
                }
                auto* cell = RE::TESForm::LookupByID<RE::TESObjectCELL>(cellId.raw());
                std::string cellName = BedOwnershipReconciler::GetCellName(cellId.raw());
                if (cellName.empty()) {
                    cellName = HexId(cellId.raw());
                }
                std::string pluginName;
                if (cell) {
                    if (const auto* f = cell->GetFile(0); f && f->fileName) {
                        pluginName = f->fileName;
                    }
                }
                const auto cityCtx = cell ? inspector.ResolveCityContextForCell(cell) : Engine::HouseCityContext{};
                const auto doors = spatialIdx.GetCellDoors(cellId.raw());

                std::unordered_set<RE::FormID> sharedBeds;
                bool hasCenterMarker = false;
                nlohmann::json spousesArr = nlohmann::json::array();
                for (const State::ActorId sp : rec.sharingSpouses) {
                    spousesCurrentlySharing.insert(sp.raw());
                    for (const RE::FormID bId : spatialIdx.GetNpcBeds(sp.raw())) {
                        sharedBeds.insert(bId);
                    }
                    if (!hasCenterMarker && spatialIdx.GetNpcOriginalHouseCenterMarker(sp.raw()) != 0) {
                        hasCenterMarker = true;
                    }
                    const State::HouseId assignedHouse = worldSnap->household->GetTenantHouse(sp.raw());
                    const std::string assignedName =
                        !assignedHouse.IsNull() ? HouseholdEngineOps::GetHouseName(assignedHouse.raw()) : "";
                    const bool livesHere = assignedHouse.IsNull() ||
                                           !worldSnap->household->GetTenantStayAtHome(sp.raw());
                    spousesArr.push_back({
                        { "formId", HexId(sp.raw()) },
                        { "name", ResolveActorName(sp.raw(), *worldSnap) },
                        { "currentPlayerHomeName", assignedName },
                        { "livesHere", livesHere }
                    });
                }

                sharedHomesArr.push_back({
                    { "cellId", HexId(cellId.raw()) },
                    { "name", cellName },
                    { "pluginName", pluginName },
                    { "cityName", cityCtx.settlementName },
                    { "holdName", cityCtx.holdName },
                    { "originalWasPrivate", rec.originalPublicRecorded && !rec.originalPublicState },
                    { "sharedBedCount", sharedBeds.size() },
                    { "doorCount", doors.size() },
                    { "hasCenterMarker", hasCenterMarker },
                    { "sharingSpouses", std::move(spousesArr) }
                });
            }
        }
        root["sharedHomes"] = std::move(sharedHomesArr);

        // 4. Unshared Spouse Homes (Read-Only overview) + Assignable Family Units (for "+ Assign Family" picker)
        nlohmann::json unsharedArr = nlohmann::json::array();
        nlohmann::json assignableArr = nlohmann::json::array();

        if (worldSnap && worldSnap->relationships && worldSnap->household) {
            std::vector<State::ActorId> marriedSpouses;
            for (const auto& [partnerId, status] :
                 worldSnap->relationships->GetActivePartners(State::ActorId::Player())) {
                if (status != State::RelationshipStatus::Married || partnerId.IsNull() || partnerId.IsPlayer()) {
                    continue;
                }
                if (Domain::Household::IsDeceased(*worldSnap, partnerId)) {
                    continue;
                }
                marriedSpouses.push_back(partnerId);
            }
            std::sort(marriedSpouses.begin(), marriedSpouses.end());

            for (const State::ActorId sp : marriedSpouses) {
                const std::string spName = ResolveActorName(sp.raw(), *worldSnap);
                const State::HouseId curHouse = worldSnap->household->GetTenantHouse(sp.raw());
                const std::string curHouseName =
                    !curHouse.IsNull() ? HouseholdEngineOps::GetHouseName(curHouse.raw()) : "";

                // Unshared home entry
                if (!spousesCurrentlySharing.contains(sp.raw())) {
                    const RE::FormID homeCellId = spatialIdx.GetNpcHome(sp.raw());
                    std::string homeCellName;
                    std::string cityName;
                    if (homeCellId != 0) {
                        homeCellName = BedOwnershipReconciler::GetCellName(homeCellId);
                        if (auto* hc = RE::TESForm::LookupByID<RE::TESObjectCELL>(homeCellId)) {
                            cityName = inspector.ResolveCityContextForCell(hc).settlementName;
                        }
                    }
                    unsharedArr.push_back({
                        { "spouseId", HexId(sp.raw()) },
                        { "spouseName", spName },
                        { "hasOriginalHome", homeCellId != 0 },
                        { "homeCellId", HexId(homeCellId) },
                        { "homeCellName", homeCellName },
                        { "cityName", cityName },
                        { "currentPlayerHomeName", curHouseName }
                    });
                }

                // Assignable family unit entry (spouse + their living player-custodied children when grouped)
                const bool groupFamilyUnit = !worldSnap->settings || worldSnap->settings->groupFamilyUnitHousing;
                nlohmann::json sharedChildNames = nlohmann::json::array();
                if (groupFamilyUnit && worldSnap->lineage) {
                    for (const auto& [cid, rec] : worldSnap->lineage->AllChildren()) {
                        if (rec.stage == State::ChildStage::Adult || rec.stage == State::ChildStage::Unborn) {
                            continue;
                        }
                        if (Domain::Household::IsDeceased(*worldSnap, cid.AsActorId())) {
                            continue;
                        }
                        if (rec.guardians.HasSameSet(State::ActorId::Player(), sp)) {
                            const auto perceived = view.GetPerceivedChild(cid);
                            sharedChildNames.push_back(
                                (perceived && !perceived->name.empty()) ? perceived->name : ResolveActorName(cid.raw(), *worldSnap));
                        }
                    }
                }
                nlohmann::json commuteHouses = nlohmann::json::array();
                for (const auto& h : worldSnap->household->AllHouses()) {
                    if (!h.houseId.IsNull() && inspector.IsActorInHomeCity(sp.raw(), h.houseId.raw())) {
                        commuteHouses.push_back(HexId(h.houseId.raw()));
                    }
                }
                assignableArr.push_back({
                    { "anchorId", HexId(sp.raw()) },
                    { "anchorName", spName },
                    { "isSoleChild", false },
                    { "currentHouseId", HexId(curHouse.raw()) },
                    { "currentHouseName", curHouseName },
                    { "childNames", std::move(sharedChildNames) },
                    { "commuteEligibleHouseIds", std::move(commuteHouses) }
                });
            }

            // Individually assignable living player-custodied children
            // (sole-player children when family unit grouping is enabled; all player-custodied children when opted out)
            const bool groupFamilyUnit = !worldSnap->settings || worldSnap->settings->groupFamilyUnitHousing;
            if (worldSnap->lineage) {
                for (const auto& [cid, rec] : worldSnap->lineage->AllChildren()) {
                    if (rec.stage == State::ChildStage::Adult || rec.stage == State::ChildStage::Unborn) {
                        continue;
                    }
                    if (Domain::Household::IsDeceased(*worldSnap, cid.AsActorId())) {
                        continue;
                    }
                    const bool isIndividuallyAssignable = groupFamilyUnit
                        ? rec.guardians.IsSoleGuardian(State::ActorId::Player())
                        : rec.guardians.HasGuardian(State::ActorId::Player());
                    if (!isIndividuallyAssignable) {
                        continue;
                    }
                    const auto perceived = view.GetPerceivedChild(cid);
                    const std::string cName =
                        (perceived && !perceived->name.empty()) ? perceived->name : ResolveActorName(cid.raw(), *worldSnap);
                    const State::HouseId curHouse = worldSnap->household->GetTenantHouse(cid.raw());
                    assignableArr.push_back({
                        { "anchorId", HexId(cid.raw()) },
                        { "anchorName", cName },
                        { "isSoleChild", true },
                        { "currentHouseId", HexId(curHouse.raw()) },
                        { "currentHouseName", !curHouse.IsNull() ? HouseholdEngineOps::GetHouseName(curHouse.raw()) : "" },
                        { "childNames", nlohmann::json::array() },
                        { "commuteEligibleHouseIds", nlohmann::json::array() }
                    });
                }
            }
        }
        root["unsharedSpouseHomes"] = std::move(unsharedArr);
        root["assignableUnits"] = std::move(assignableArr);

        return root;
    }

}  // namespace MARAS::Bridge::Ui
