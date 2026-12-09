#include "maras/app/PropertyCoordinator.h"

#include "maras/app/AppContext.h"
#include "maras/app/HouseholdUseCases.h"
#include "maras/app/IdeHearthfireBridge.h"
#include "maras/app/LineageUseCases.h"
#include "maras/app/SpouseOutingCoordinator.h"
#include "maras/domain/household/PropertyRules.h"
#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FactionReconciler.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/IdeHearthfireRuntimePatch.h"
#include "maras/engine/GlobalVarReconciler.h"
#include "maras/engine/HouseholdEngineOps.h"
#include "maras/engine/LocalizationService.h"
#include "maras/engine/PackageReconciler.h"
#include "maras/engine/PlayerChildrenEngineOps.h"
#include "maras/engine/PropertyInspector.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/state/WorldStore.h"

#include <format>

namespace MARAS::App {

    namespace {

        void BroadcastPropertyUiRefresh() {
            auto& ui = GetUiBridgeGateway();
            ui.SendOverviewData();
            ui.SendPropertiesData();
        }

        void SafeDisableAndDeleteMarker(RE::FormID markerId) {
            if (markerId == 0 || (markerId >> 24) != 0xFFu) {
                return;
            }
            if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(markerId); ref && !ref->IsDeleted()) {
                ref->Disable();
                ref->SetDelete(true);
            }
        }

        void ForceAliasRefIfUnfilled(RE::TESQuest* quest, std::uint32_t aliasId, RE::TESObjectREFR* targetRef) {
            if (!quest || !targetRef || targetRef->IsDeleted()) {
                return;
            }
            const auto existing = quest->GetAliasedRef(aliasId);
            if (existing.get() != nullptr) {
                return;
            }
            quest->ForceRefIntoAlias(aliasId, targetRef);
        }

    }  // namespace

    PropertyCoordinator& PropertyCoordinator::GetSingleton() {
        static PropertyCoordinator instance;
        return instance;
    }

    PropertyActionResult PropertyCoordinator::RegisterHouseAtPlayer(std::string_view customName) {
        PropertyActionResult result{};
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            result.message = "Player unavailable";
            return result;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        auto& inspector = Engine::PropertyInspector::GetSingleton();
        const auto ctx = inspector.InspectPlayerCurrentLocation(*snap);

        if (!ctx.canRegisterHere) {
            result.message = Tr("properties.error.tamriel_exterior_blocked");
            return result;
        }

        if (ctx.existingRegisteredHouseId != 0) {
            result.formId = ctx.existingRegisteredHouseId;
            result.message = TrFmt("properties.error.already_registered",
                                   { { "house", ctx.existingRegisteredHouseName } });
            return result;
        }

        auto* cell = player->GetParentCell();
        if (!cell) {
            result.message = "No active cell";
            return result;
        }

        auto* loc = player->GetCurrentLocation();
        if (!loc) {
            loc = cell->GetLocation();
        }

        RE::FormID houseId = 0;
        bool isCellKeyed = false;
        if (loc && !Engine::PropertyInspector::IsBroadPublicOrCivicLocation(loc)) {
            if (auto* rootLoc = Engine::PropertyInspector::ResolveRootPlayerHouseLocation(loc)) {
                houseId = rootLoc->GetFormID();
            } else {
                houseId = loc->GetFormID();
            }
            isCellKeyed = false;
        } else {
            houseId = cell->GetFormID();
            isCellKeyed = true;
        }

        if (houseId == 0) {
            result.message = "Invalid cell or location FormID";
            return result;
        }

        auto* markerStatic = FormCache::GetSingleton().GetHomeSandboxMarkerStatic();
        if (!markerStatic) {
            result.message = "Home sandbox marker static form missing";
            return result;
        }

        auto placedMarker = player->PlaceObjectAtMe(markerStatic, true);
        if (!placedMarker) {
            result.message = "Failed to place house marker at player";
            return result;
        }

        const RE::FormID markerId = placedMarker->GetFormID();
        const bool ok = State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            return Domain::Household::ApplyRegisterCustomHouse(
                ws,
                State::HouseId{ houseId },
                State::RefId{ markerId },
                State::CellId{ cell->GetFormID() },
                isCellKeyed,
                customName);
        });

        if (!ok) {
            SafeDisableAndDeleteMarker(markerId);
            result.message = "Failed to register custom house";
            return result;
        }

        if (!isCellKeyed) {
            (void)inspector.ApplyCustomPlayerHouseKeyword(houseId);
        }

        (void)inspector.ScanAndCacheHouse(houseId);
        GlobalVarReconciler::GetSingleton().ReconcileGlobals();
        BroadcastPropertyUiRefresh();

        result.success = true;
        result.formId = houseId;
        result.message = HouseholdEngineOps::GetHouseName(houseId);
        MARAS_LOG_INFO(
            "PropertyCoordinator::RegisterHouseAtPlayer: registered {} house {:08X} ('{}') cellKeyed={} marker={:08X}",
            isCellKeyed ? "cell-keyed custom" : "location-keyed custom",
            houseId,
            result.message,
            isCellKeyed,
            markerId);
        return result;
    }

    PropertyActionResult PropertyCoordinator::MoveHouseMarkerToPlayer(RE::FormID houseId) {
        PropertyActionResult result{};
        if (houseId == 0) {
            return result;
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* cell = player ? player->GetParentCell() : nullptr;
        if (!player || !cell) {
            return result;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        auto& inspector = Engine::PropertyInspector::GetSingleton();
        const auto ctx = inspector.InspectPlayerCurrentLocation(*snap);
        if (!ctx.canRegisterHere) {
            result.message = Tr("properties.error.tamriel_exterior_blocked");
            return result;
        }

        const auto* houseRec = snap->household->FindHouse(State::HouseId{ houseId });
        if (!houseRec) {
            return result;
        }

        RE::FormID markerId = houseRec->markerId.raw();
        auto* markerRef = (markerId != 0) ? RE::TESForm::LookupByID<RE::TESObjectREFR>(markerId) : nullptr;
        if (!markerRef || markerRef->IsDeleted()) {
            auto* markerStatic = FormCache::GetSingleton().GetHomeSandboxMarkerStatic();
            if (!markerStatic) {
                return result;
            }
            auto newRef = player->PlaceObjectAtMe(markerStatic, true);
            if (!newRef) {
                return result;
            }
            markerRef = newRef.get();
            markerId = markerRef->GetFormID();
        } else {
            markerRef->MoveTo(player);
        }

        const std::vector<std::uint32_t> tenantsCopy = houseRec->tenantOrder;
        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            (void)ws.household.Write().RegisterHouse(State::HouseId{ houseId }, State::RefId{ markerId }, houseRec->initialMoveDone);
            State::HouseMetadataRecord meta{};
            if (const auto* existing = ws.household.Read().FindHouseMetadata(State::HouseId{ houseId })) {
                meta = *existing;
            }
            meta.anchorCellId = State::CellId{ cell->GetFormID() };
            ws.household.Write().UpsertHouseMetadata(State::HouseId{ houseId }, std::move(meta));
        });

        // Re-sync all adult & child tenant home markers to the relocated house marker
        const auto postSnap = State::WorldStore::GetSingleton().Snapshot();
        for (const std::uint32_t tid : tenantsCopy) {
            if (tid == 0 || Foundation::IsSyntheticChildRawId(tid)) {
                continue;
            }
            const auto* childRec = postSnap->lineage ? postSnap->lineage->FindChild(State::ChildId{ tid }) : nullptr;
            if (childRec && childRec->stage != Foundation::ChildStage::Adult) {
                (void)PlayerChildrenEngineOps::GetSingleton().MoveChildAndMarkerToHouse(tid, houseId, /*moveChild=*/false);
            } else {
                (void)HouseholdEngineOps::GetSingleton().UpdateSpouseHomeMarker(tid, houseId);
            }
            PackageReconciler::GetSingleton().ReconcileActor(tid);
        }

        (void)inspector.ScanAndCacheHouse(houseId);
        BroadcastPropertyUiRefresh();

        result.success = true;
        result.formId = markerId;
        MARAS_LOG_INFO("PropertyCoordinator::MoveHouseMarkerToPlayer: moved house {:08X} marker {:08X} to cell {:08X}",
                       houseId, markerId, cell->GetFormID());
        return result;
    }

    PropertyActionResult PropertyCoordinator::RenameHouse(RE::FormID houseId, std::string_view customName) {
        PropertyActionResult result{};
        if (houseId == 0) {
            return result;
        }
        const bool ok = State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            return Domain::Household::ApplyRenameHouse(ws, State::HouseId{ houseId }, customName);
        });
        if (!ok) {
            return result;
        }
        BroadcastPropertyUiRefresh();
        result.success = true;
        result.formId = houseId;
        result.message = HouseholdEngineOps::GetHouseName(houseId);
        return result;
    }

    PropertyActionResult PropertyCoordinator::LinkCurrentCellToHouse(RE::FormID houseId) {
        PropertyActionResult result{};
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* cell = player ? player->GetParentCell() : nullptr;
        if (houseId == 0 || !cell || !cell->IsInteriorCell()) {
            return result;
        }
        const RE::FormID cellId = cell->GetFormID();
        const bool ok = State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            return Domain::Household::ApplyLinkExtraCell(ws, State::HouseId{ houseId }, State::CellId{ cellId });
        });
        if (!ok) {
            return result;
        }
        (void)Engine::PropertyInspector::GetSingleton().ScanAndCacheHouse(houseId);
        BroadcastPropertyUiRefresh();
        result.success = true;
        result.formId = cellId;
        MARAS_LOG_INFO("PropertyCoordinator::LinkCurrentCellToHouse: linked cell {:08X} to house {:08X}",
                       cellId, houseId);
        return result;
    }

    PropertyActionResult PropertyCoordinator::UnlinkCellFromHouse(RE::FormID houseId, RE::FormID cellId) {
        PropertyActionResult result{};
        if (houseId == 0 || cellId == 0) {
            return result;
        }
        const bool ok = State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            return Domain::Household::ApplyUnlinkExtraCell(ws, State::HouseId{ houseId }, State::CellId{ cellId });
        });
        if (!ok) {
            return result;
        }
        (void)Engine::PropertyInspector::GetSingleton().ScanAndCacheHouse(houseId);
        BroadcastPropertyUiRefresh();
        result.success = true;
        result.formId = cellId;
        return result;
    }

    PropertyActionResult PropertyCoordinator::UnregisterHouse(RE::FormID houseId) {
        PropertyActionResult result{};
        if (houseId == 0) {
            return result;
        }

        RE::FormID markerToClean = 0;
        State::CustomChildMarkers customMarkersToClean{};
        bool removeRuntimeKeyword = false;

        {
            const auto snap = State::WorldStore::GetSingleton().Snapshot();
            if (!Domain::Household::CanUnregisterHouse(*snap, State::HouseId{ houseId })) {
                result.message = Tr("properties.error.cannot_unregister_occupied");
                return result;
            }
            if (const auto* h = snap->household->FindHouse(State::HouseId{ houseId })) {
                markerToClean = h->markerId.raw();
            }
            if (const auto* meta = snap->household->FindHouseMetadata(State::HouseId{ houseId })) {
                removeRuntimeKeyword = meta->isCustomRegistered && !meta->isCellKeyed;
                customMarkersToClean = meta->customChildMarkers;
            }
        }

        const bool ok = State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            return Domain::Household::ApplyUnregisterHouse(ws, State::HouseId{ houseId });
        });
        if (!ok) {
            return result;
        }

        SafeDisableAndDeleteMarker(markerToClean);
        SafeDisableAndDeleteMarker(customMarkersToClean.sandboxHome.raw());
        SafeDisableAndDeleteMarker(customMarkersToClean.sandboxRoom.raw());
        SafeDisableAndDeleteMarker(customMarkersToClean.sandboxOutside.raw());
        SafeDisableAndDeleteMarker(customMarkersToClean.patrolChores1.raw());
        SafeDisableAndDeleteMarker(customMarkersToClean.patrolChores2.raw());
        SafeDisableAndDeleteMarker(customMarkersToClean.dollMarker.raw());
        // Never delete customMarkersToClean.childChest — it is a bound existing world container!

        if (removeRuntimeKeyword) {
            (void)Engine::PropertyInspector::GetSingleton().RemoveCustomPlayerHouseKeyword(houseId);
        }

        GlobalVarReconciler::GetSingleton().ReconcileGlobals();
        BroadcastPropertyUiRefresh();

        result.success = true;
        result.formId = houseId;
        MARAS_LOG_INFO("PropertyCoordinator::UnregisterHouse: removed house {:08X}", houseId);
        return result;
    }

    PropertyActionResult PropertyCoordinator::RescanHouse(RE::FormID houseId) {
        PropertyActionResult result{};
        if (houseId == 0) {
            return result;
        }
        result.success = Engine::PropertyInspector::GetSingleton().ScanAndCacheHouse(houseId);
        result.formId = houseId;
        if (result.success) {
            BroadcastPropertyUiRefresh();
        }
        return result;
    }

    PropertyActionResult PropertyCoordinator::EvacuateHouse(RE::FormID fromHouseId, RE::FormID toHouseId) {
        PropertyActionResult result{};
        if (fromHouseId == 0 || toHouseId == 0 || fromHouseId == toHouseId) {
            return result;
        }

        std::vector<std::uint32_t> anchors;
        {
            const auto snap = State::WorldStore::GetSingleton().Snapshot();
            anchors = Domain::Household::PlanEvacuateHouse(
                *snap, State::HouseId{ fromHouseId }, State::HouseId{ toHouseId });
        }
        if (anchors.empty()) {
            return result;
        }

        auto& hh = HouseholdUseCases::GetSingleton();
        std::size_t movedTotal = 0;
        for (const std::uint32_t anchorId : anchors) {
            const auto moved = hh.RelocateFamilyUnit(anchorId, toHouseId, /*moveParents=*/true);
            for (const std::uint32_t movedId : moved) {
                if (!Foundation::IsSyntheticChildRawId(movedId)) {
                    SpouseOutingCoordinator::GetSingleton().CancelOutingForActor(movedId);
                }
            }
            movedTotal += moved.size();
        }

        BroadcastPropertyUiRefresh();
        result.success = (movedTotal > 0);
        result.formId = toHouseId;
        MARAS_LOG_INFO("PropertyCoordinator::EvacuateHouse: relocated {} member(s) from {:08X} to {:08X}",
                       movedTotal, fromHouseId, toHouseId);
        return result;
    }

    PropertyActionResult PropertyCoordinator::AssignTenantOrFamilyToHouse(
        RE::FormID anchorId,
        RE::FormID targetHouseId,
        Foundation::TenantScheduleMode scheduleMode) {
        PropertyActionResult result{};
        if (anchorId == 0 || targetHouseId == 0) {
            return result;
        }

        auto& hh = HouseholdUseCases::GetSingleton();
        const auto relocated = hh.RelocateFamilyUnit(anchorId, targetHouseId, /*moveParents=*/true);
        if (relocated.empty()) {
            return result;
        }
        for (const std::uint32_t movedId : relocated) {
            if (!Foundation::IsSyntheticChildRawId(movedId)) {
                SpouseOutingCoordinator::GetSingleton().CancelOutingForActor(movedId);
            }
        }

        // Apply requested schedule mode for adult anchors (children stay StayAtHome automatically)
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        const auto* childRec = snap->lineage ? snap->lineage->FindChild(State::ChildId{ anchorId }) : nullptr;
        const bool isYoungChild = Foundation::IsSyntheticChildRawId(anchorId) ||
                                  (childRec != nullptr && childRec->stage != Foundation::ChildStage::Adult);
        if (!isYoungChild) {
            if (scheduleMode == Foundation::TenantScheduleMode::CommuteOffWork &&
                !Engine::PropertyInspector::GetSingleton().IsActorInHomeCity(anchorId, targetHouseId)) {
                scheduleMode = Foundation::TenantScheduleMode::StayAtHome;
            }
            (void)SetTenantScheduleMode(anchorId, scheduleMode);
        } else {
            BroadcastPropertyUiRefresh();
        }

        result.success = true;
        result.formId = anchorId;
        return result;
    }

    PropertyActionResult PropertyCoordinator::SetTenantScheduleMode(
        RE::FormID tenantId,
        Foundation::TenantScheduleMode scheduleMode) {
        PropertyActionResult result{};
        if (tenantId == 0) {
            return result;
        }

        State::HouseId houseId{};
        const bool updated = State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            return Domain::Household::ApplySetTenantScheduleMode(ws, tenantId, scheduleMode, &houseId);
        });
        if (!updated) {
            return result;
        }

        if (!Foundation::IsSyntheticChildRawId(tenantId)) {
            if (scheduleMode != Foundation::TenantScheduleMode::StayAtHome) {
                SpouseOutingCoordinator::GetSingleton().CancelOutingForActor(tenantId);
            }
            if ((scheduleMode == Foundation::TenantScheduleMode::StayAtHome ||
                 scheduleMode == Foundation::TenantScheduleMode::CommuteOffWork) &&
                !houseId.IsNull()) {
                (void)HouseholdEngineOps::GetSingleton().UpdateSpouseHomeMarker(tenantId, houseId.raw());
            }
            FactionReconciler::GetSingleton().ReconcileActor(tenantId);
            PackageReconciler::GetSingleton().ReconcileActor(tenantId);
        }

        BroadcastPropertyUiRefresh();
        GetUiBridgeGateway().SendNPCDetail(tenantId);
        result.success = true;
        result.formId = tenantId;
        MARAS_LOG_INFO("PropertyCoordinator::SetTenantScheduleMode: tenant {:08X} -> mode {}",
                       tenantId, static_cast<int>(scheduleMode));
        return result;
    }

    PropertyActionResult PropertyCoordinator::TeleportPlayerToHouse(RE::FormID houseId) {
        PropertyActionResult result{};
        if (houseId == 0) {
            return result;
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* marker = HouseholdEngineOps::GetSingleton().GetHouseMarkerRef(houseId);
        if (!player || !marker || marker->IsDeleted()) {
            return result;
        }
        GetUiBridgeGateway().HideDashboard();
        player->MoveTo(marker);
        result.success = true;
        result.formId = houseId;
        MARAS_LOG_INFO("PropertyCoordinator::TeleportPlayerToHouse: teleported player to house {:08X} marker {:08X}",
                       houseId, marker->GetFormID());
        return result;
    }

    PropertyActionResult PropertyCoordinator::TeleportPlayerToSharedCell(RE::FormID cellId) {
        PropertyActionResult result{};
        if (cellId == 0) {
            return result;
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return result;
        }

        RE::TESObjectREFR* targetRef = nullptr;
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (snap && snap->household) {
            if (const auto it = snap->household->AllSharedCells().find(State::CellId{ cellId });
                it != snap->household->AllSharedCells().end()) {
                for (const State::ActorId sp : it->second.sharingSpouses) {
                    const RE::FormID markerId =
                        SpatialWorldIndex::GetSingleton().GetNpcOriginalHouseCenterMarker(sp.raw());
                    if (markerId != 0) {
                        if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(markerId);
                            ref && !ref->IsDeleted()) {
                            targetRef = ref;
                            break;
                        }
                    }
                }
            }
        }
        if (!targetRef) {
            if (auto* cell = RE::TESForm::LookupByID<RE::TESObjectCELL>(cellId)) {
                cell->ForEachReference([&](RE::TESObjectREFR* ref) {
                    if (ref && !ref->IsDeleted() && !ref->IsDisabled() && ref->IsPersistent()) {
                        targetRef = ref;
                        return RE::BSContainer::ForEachResult::kStop;
                    }
                    return RE::BSContainer::ForEachResult::kContinue;
                });
            }
        }
        if (!targetRef) {
            return result;
        }

        GetUiBridgeGateway().HideDashboard();
        player->MoveTo(targetRef);
        result.success = true;
        result.formId = cellId;
        MARAS_LOG_INFO("PropertyCoordinator::TeleportPlayerToSharedCell: teleported player to shared cell {:08X} ref {:08X}",
                       cellId, targetRef->GetFormID());
        return result;
    }

    PropertyActionResult PropertyCoordinator::SummonHouseTenants(RE::FormID houseId) {
        PropertyActionResult result{};
        if (houseId == 0) {
            return result;
        }
        auto* houseMarker = HouseholdEngineOps::GetSingleton().GetHouseMarkerRef(houseId);
        if (!houseMarker || houseMarker->IsDeleted()) {
            return result;
        }

        const auto tenants = HouseholdUseCases::GetSingleton().GetPlayerHouseTenants(houseId);
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        std::size_t summoned = 0;

        for (const RE::FormID tid : tenants) {
            if (tid == 0 || Foundation::IsSyntheticChildRawId(tid)) {
                continue;
            }
            auto* actor = SpatialWorldIndex::GetSingleton().GetActorFromFormId(tid);
            if (!actor) {
                actor = RE::TESForm::LookupByID<RE::Actor>(tid);
            }
            if (!actor || actor->IsDead() || actor->IsDeleted() || actor->IsPlayerTeammate() ||
                Utils::IsPlayerFollower(actor)) {
                continue;
            }
            const auto* childRec = snap->lineage ? snap->lineage->FindChild(State::ChildId{ tid }) : nullptr;
            if (childRec && childRec->stage != Foundation::ChildStage::Adult) {
                (void)PlayerChildrenEngineOps::GetSingleton().MoveChildAndMarkerToHouse(tid, houseId, true);
            } else {
                (void)HouseholdEngineOps::GetSingleton().MoveActorToHouse(tid, houseId, true);
            }
            ++summoned;
        }

        result.success = (summoned > 0);
        result.formId = houseId;
        MARAS_LOG_INFO("PropertyCoordinator::SummonHouseTenants: summoned {} tenant(s) to house {:08X}",
                       summoned, houseId);
        return result;
    }

    PropertyActionResult PropertyCoordinator::TrackSharedHomeOnMap(RE::FormID spouseId) {
        PropertyActionResult result{};
        if (spouseId == 0) {
            return result;
        }
        EmitModCallbackEvent("maras_track_shared_home", "", 0.0f, spouseId);
        result.success = true;
        result.formId = spouseId;
        MARAS_LOG_INFO("PropertyCoordinator::TrackSharedHomeOnMap: requested map tracker for spouse {:08X}",
                       spouseId);
        return result;
    }

    PropertyActionResult PropertyCoordinator::StopShareSpouseHome(RE::FormID spouseId) {
        PropertyActionResult result{};
        if (spouseId == 0) {
            return result;
        }
        result.success = HouseholdUseCases::GetSingleton().StopShareHouseWithPlayer(spouseId, "manual");
        result.formId = spouseId;
        if (result.success) {
            BroadcastPropertyUiRefresh();
            GetUiBridgeGateway().SendNPCDetail(spouseId);
        }
        return result;
    }

    PropertyActionResult PropertyCoordinator::DropCustomChildMarker(
        RE::FormID houseId,
        Foundation::ChildMarkerSlot slot) {
        PropertyActionResult result{};
        if (houseId == 0 || slot == Foundation::ChildMarkerSlot::ChildChest) {
            return result;
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* markerStatic = FormCache::GetSingleton().GetHomeSandboxMarkerStatic();
        if (!player || !markerStatic) {
            return result;
        }

        auto placed = player->PlaceObjectAtMe(markerStatic, true);
        if (!placed) {
            return result;
        }
        const RE::FormID newMarkerId = placed->GetFormID();
        State::RefId prevMarker{};
        const bool ok = State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            return Domain::Household::ApplySetCustomChildMarker(
                ws, State::HouseId{ houseId }, slot, State::RefId{ newMarkerId }, &prevMarker);
        });
        if (!ok) {
            SafeDisableAndDeleteMarker(newMarkerId);
            return result;
        }
        if (!prevMarker.IsNull() && prevMarker.raw() != newMarkerId) {
            SafeDisableAndDeleteMarker(prevMarker.raw());
        }

        (void)Engine::PropertyInspector::GetSingleton().ScanAndCacheHouse(houseId);
        BroadcastPropertyUiRefresh();

        result.success = true;
        result.formId = newMarkerId;
        MARAS_LOG_INFO("PropertyCoordinator::DropCustomChildMarker: house {:08X} slot {} -> marker {:08X}",
                       houseId, static_cast<int>(slot), newMarkerId);
        return result;
    }

    PropertyActionResult PropertyCoordinator::BindNearestChildChest(RE::FormID houseId) {
        PropertyActionResult result{};
        if (houseId == 0) {
            return result;
        }
        auto* containerRef = Engine::PropertyInspector::GetSingleton().FindNearestPlayerContainer(350.0f);
        if (!containerRef) {
            result.message = Tr("properties.error.no_nearby_container");
            return result;
        }
        const RE::FormID containerId = containerRef->GetFormID();
        const bool ok = State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            return Domain::Household::ApplySetCustomChildMarker(
                ws, State::HouseId{ houseId }, Foundation::ChildMarkerSlot::ChildChest, State::RefId{ containerId });
        });
        if (!ok) {
            return result;
        }

        (void)Engine::PropertyInspector::GetSingleton().ScanAndCacheHouse(houseId);
        BroadcastPropertyUiRefresh();

        result.success = true;
        result.formId = containerId;
        if (const char* name = containerRef->GetDisplayFullName(); name && name[0] != '\0') {
            result.message = name;
        } else {
            result.message = std::format("{:08X}", containerId);
        }
        MARAS_LOG_INFO("PropertyCoordinator::BindNearestChildChest: house {:08X} bound container {:08X} ('{}')",
                       houseId, containerId, result.message);
        return result;
    }

    PropertyActionResult PropertyCoordinator::ClearCustomChildMarker(
        RE::FormID houseId,
        Foundation::ChildMarkerSlot slot) {
        PropertyActionResult result{};
        if (houseId == 0) {
            return result;
        }
        State::RefId prevMarker{};
        const bool ok = State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            return Domain::Household::ApplySetCustomChildMarker(
                ws, State::HouseId{ houseId }, slot, State::RefId{}, &prevMarker);
        });
        if (!ok) {
            return result;
        }
        if (slot != Foundation::ChildMarkerSlot::ChildChest && !prevMarker.IsNull()) {
            SafeDisableAndDeleteMarker(prevMarker.raw());
        }
        (void)Engine::PropertyInspector::GetSingleton().ScanAndCacheHouse(houseId);
        BroadcastPropertyUiRefresh();

        result.success = true;
        result.formId = houseId;
        return result;
    }

    bool PropertyCoordinator::FillCustomHouseSandboxAliases(RE::TESQuest* sandboxQuest, RE::FormID houseId) {
        if (!sandboxQuest || !sandboxQuest->IsEnabled() || !sandboxQuest->IsRunning() || houseId == 0) {
            return false;
        }
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->household) {
            return false;
        }

        const auto* meta = snap->household->FindHouseMetadata(State::HouseId{ houseId });
        const auto* houseRec = snap->household->FindHouse(State::HouseId{ houseId });
        RE::TESObjectREFR* houseFallbackMarker =
            (houseRec && !houseRec->markerId.IsNull())
                ? RE::TESForm::LookupByID<RE::TESObjectREFR>(houseRec->markerId.raw())
                : nullptr;

        auto lookupMarker = [](State::RefId id) -> RE::TESObjectREFR* {
            if (id.IsNull()) {
                return nullptr;
            }
            auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(id.raw());
            return (ref && !ref->IsDeleted()) ? ref : nullptr;
        };

        // Alias IDs on TTM_ChildrenSandbox (0002BC:TT_MARAS.esp):
        // 12=DollMarker, 14=ChildChest, 16=SandboxOutside, 17=SandboxHome, 21=SandboxRoom, 22=PatrolChores1, 23=PatrolChores2
        if (meta && meta->customChildMarkers.HasAny()) {
            const auto& cm = meta->customChildMarkers;
            ForceAliasRefIfUnfilled(sandboxQuest, 12u, lookupMarker(cm.dollMarker));
            ForceAliasRefIfUnfilled(sandboxQuest, 14u, lookupMarker(cm.childChest));
            ForceAliasRefIfUnfilled(sandboxQuest, 16u, lookupMarker(cm.sandboxOutside));
            ForceAliasRefIfUnfilled(sandboxQuest, 17u, lookupMarker(cm.sandboxHome));
            ForceAliasRefIfUnfilled(sandboxQuest, 21u, lookupMarker(cm.sandboxRoom));
            ForceAliasRefIfUnfilled(sandboxQuest, 22u, lookupMarker(cm.patrolChores1));
            ForceAliasRefIfUnfilled(sandboxQuest, 23u, lookupMarker(cm.patrolChores2));
        }

        // For cell-keyed or marker-less custom houses, ensure SandboxHome (17) has at least the house's main marker
        if (houseFallbackMarker) {
            ForceAliasRefIfUnfilled(sandboxQuest, 17u, houseFallbackMarker);
        }

        // Refresh IDE Hearthfire re-parented child prompts, personality factions, and house spouse alias.
        Engine::IdeHearthfireRuntimePatch::GetSingleton().RefreshActiveHouseChildBindings(/*advanceRotation=*/false);
        IdeHearthfireBridge::SyncHouseSpouseAlias(*snap, State::HouseId{ houseId });

        return true;
    }

    void PropertyCoordinator::ReconcileCustomHousesOnLoad() {
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->household) {
            return;
        }
        auto& inspector = Engine::PropertyInspector::GetSingleton();
        std::size_t restoredKeywords = 0;
        for (const auto& [hId, meta] : snap->household->AllHouseMetadata()) {
            if (meta.isCustomRegistered && !meta.isCellKeyed && !hId.IsNull()) {
                if (inspector.ApplyCustomPlayerHouseKeyword(hId.raw())) {
                    ++restoredKeywords;
                }
            }
        }
        if (restoredKeywords > 0) {
            MARAS_LOG_INFO("PropertyCoordinator::ReconcileCustomHousesOnLoad: re-applied LocTypePlayerHouse on {} custom house(s)",
                           restoredKeywords);
        }
    }

    RE::FormID PropertyCoordinator::ResolveCellKeyedHouse(RE::TESObjectCELL* cell) const {
        if (!cell) {
            return 0;
        }
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->household) {
            return 0;
        }

        const RE::FormID matchedHouseId =
            Engine::PropertyInspector::GetSingleton().FindRegisteredHouseForCellOrLocation(
                cell, cell->GetLocation(), *snap);

        if (matchedHouseId != 0) {
            if (const auto* meta = snap->household->FindHouseMetadata(State::HouseId{ matchedHouseId });
                meta && meta->isCellKeyed) {
                return matchedHouseId;
            }
        }
        return 0;
    }

    void PropertyCoordinator::SeedTrackedCellHouseOnLoad() {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* cell = player ? player->GetParentCell() : nullptr;
        lastTrackedCellHouseId_ = ResolveCellKeyedHouse(cell);
    }

    void PropertyCoordinator::OnPlayerCellChanged(RE::FormID newCellId) {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* cell = (newCellId != 0) ? RE::TESForm::LookupByID<RE::TESObjectCELL>(newCellId)
                                      : (player ? player->GetParentCell() : nullptr);
        if (!cell) {
            return;
        }

        const RE::FormID currentCellHouseId = ResolveCellKeyedHouse(cell);
        if (currentCellHouseId != lastTrackedCellHouseId_) {
            const RE::FormID prev = lastTrackedCellHouseId_;
            lastTrackedCellHouseId_ = currentCellHouseId;
            EmitModCallbackEvent("maras_player_house_cell_changed",
                                 std::format("{:08X}", prev),
                                 static_cast<float>(currentCellHouseId != 0 ? 1.0f : 0.0f),
                                 currentCellHouseId);
        }
    }

    void PropertyCoordinator::Revert() noexcept {
        lastTrackedCellHouseId_ = 0;
    }

}  // namespace MARAS::App
