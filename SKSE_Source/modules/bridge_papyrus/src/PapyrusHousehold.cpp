#include "maras/bridge_papyrus/PapyrusInterface.h"

#include "maras/app/HouseholdUseCases.h"
#include "maras/app/LineageUseCases.h"
#include "maras/app/PropertyCoordinator.h"
#include "maras/app/RelationshipUseCases.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/PropertyInspector.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/engine/TemporaryActorPersistence.h"
#include "maras/state/WorldStore.h"

namespace MARAS::PapyrusInterface {

    namespace {
        template <class FormT>
        [[nodiscard]] std::vector<FormT*> LookupFormsById(const std::vector<RE::FormID>& formIds) {
            std::vector<FormT*> result;
            result.reserve(formIds.size());
            for (const RE::FormID id : formIds) {
                if (id == 0) {
                    continue;
                }
                if (auto* form = RE::TESForm::LookupByID<FormT>(id)) {
                    result.push_back(form);
                }
            }
            return result;
        }

        [[nodiscard]] std::vector<RE::Actor*> ResolveActorsById(const std::vector<RE::FormID>& actorIds) {
            std::vector<RE::Actor*> result;
            result.reserve(actorIds.size());
            const auto& index = SpatialWorldIndex::GetSingleton();
            for (const RE::FormID id : actorIds) {
                if (id == 0) {
                    continue;
                }
                if (auto* actor = index.GetActorFromFormId(id)) {
                    result.push_back(actor);
                }
            }
            return result;
        }
    }  // namespace

    // ========================================
    // Player House & Tenant Management
    // ========================================

    bool RegisterPlayerHouseCell(RE::StaticFunctionTag*, RE::BGSLocation* loc, RE::TESObjectREFR* homeMarker) {
        if (!loc) {
            MARAS_LOG_WARN("RegisterPlayerHouseCell: null location provided");
            return false;
        }

        RE::BGSLocation* rootLoc = Engine::PropertyInspector::ResolveRootPlayerHouseLocation(loc);
        if (!rootLoc) {
            rootLoc = loc;
        }

        const RE::FormID markerId = homeMarker ? homeMarker->GetFormID() : 0;
        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        return App::HouseholdUseCases::GetSingleton().RegisterPlayerHouseCell(rootLoc->GetFormID(), markerId);
    }

    std::vector<RE::BGSLocation*> GetAllPlayerHouses(RE::StaticFunctionTag*) {
        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        return LookupFormsById<RE::BGSLocation>(App::HouseholdUseCases::GetSingleton().GetAllPlayerHouses());
    }

    std::vector<std::string> GetAllPlayerHousesNames(RE::StaticFunctionTag*) {
        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        return App::HouseholdUseCases::GetSingleton().GetAllPlayerHousesNames();
    }

    bool RegisterTenantInPlayerHouse(RE::StaticFunctionTag*,
                                     RE::Actor* spouse,
                                     RE::BGSLocation* playerHouse,
                                     bool stayAtHome) {
        if (!spouse || !playerHouse) {
            MARAS_LOG_WARN("RegisterTenantInPlayerHouse: null spouse or house provided");
            return false;
        }

        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        auto& houseSvc = App::HouseholdUseCases::GetSingleton();
        const RE::FormID spouseId = spouse->GetFormID();
        const RE::FormID houseId = playerHouse->GetFormID();
        // Preserve CommuteOffWork when legacy Papyrus (TTM_ServicePlayerHouse.ChooseHomeForSpouseMsg)
        // follows up ShowChooseHomeModal with RegisterTenantInPlayerHouse(spouse, house, GetTenantStayAtHome(spouse)).
        const bool preserveCommute =
            !stayAtHome &&
            houseSvc.GetTenantHouseFormID(spouseId) == houseId &&
            houseSvc.GetTenantScheduleMode(spouseId) == Foundation::TenantScheduleMode::CommuteOffWork;
        const auto res = houseSvc.RelocateFamilyUnit(
            spouseId, houseId, /*moveParents=*/true);
        if (!res.empty()) {
            if (!preserveCommute) {
                houseSvc.SetTenantStayAtHome(spouseId, stayAtHome);
            }
            return true;
        }
        return false;
    }

    bool RemoveTenantFromPlayerHouse(RE::StaticFunctionTag*, RE::Actor* spouse) {
        if (!spouse) {
            MARAS_LOG_WARN("RemoveTenantFromPlayerHouse: null spouse provided");
            return false;
        }

        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        return App::HouseholdUseCases::GetSingleton().RemoveTenantFromPlayerHouse(spouse->GetFormID());
    }

    void SetTenantStayAtHome(RE::StaticFunctionTag*, RE::Actor* spouse, bool stayAtHome) {
        if (!spouse) {
            MARAS_LOG_WARN("SetTenantStayAtHome: null spouse provided");
            return;
        }

        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        App::HouseholdUseCases::GetSingleton().SetTenantStayAtHome(spouse->GetFormID(), stayAtHome);
    }

    bool GetTenantStayAtHome(RE::StaticFunctionTag*, RE::Actor* spouse) {
        if (!spouse) {
            return false;
        }

        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        return App::HouseholdUseCases::GetSingleton().GetTenantStayAtHome(spouse->GetFormID());
    }

    std::vector<RE::Actor*> GetPlayerHouseTenants(RE::StaticFunctionTag*, RE::BGSLocation* playerHouse) {
        if (!playerHouse) {
            return {};
        }

        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        return ResolveActorsById(
            App::HouseholdUseCases::GetSingleton().GetPlayerHouseTenants(playerHouse->GetFormID()));
    }

    RE::TESObjectREFR* GetHouseMarker(RE::StaticFunctionTag*, RE::BGSLocation* playerHouse) {
        if (!playerHouse) {
            return nullptr;
        }

        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        return App::HouseholdUseCases::GetSingleton().GetHouseMarkerRef(playerHouse->GetFormID());
    }

    RE::BGSLocation* GetTenantHouse(RE::StaticFunctionTag*, RE::Actor* npc) {
        if (!npc) {
            return nullptr;
        }

        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        const RE::FormID houseID = App::HouseholdUseCases::GetSingleton().GetTenantHouseFormID(npc->GetFormID());
        return houseID != 0 ? RE::TESForm::LookupByID<RE::BGSLocation>(houseID) : nullptr;
    }

    int32_t CountPlayerHouses(RE::StaticFunctionTag*) {
        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        return static_cast<int32_t>(App::HouseholdUseCases::GetSingleton().CountPlayerHouses());
    }

    int32_t GetCurrentPlayerHouseFormID(RE::StaticFunctionTag*) {
        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return 0;
        }
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->household) {
            return 0;
        }
        const RE::FormID houseId = Engine::PropertyInspector::GetSingleton().FindRegisteredHouseForCellOrLocation(
            player->GetParentCell(), player->GetCurrentLocation(), *snap);
        return static_cast<int32_t>(houseId);
    }

    std::vector<RE::Actor*> GetChildrenAssignedToHouseById(RE::StaticFunctionTag*, int32_t houseFormId) {
        if (houseFormId == 0) {
            return {};
        }
        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        const auto rawId = static_cast<RE::FormID>(static_cast<std::uint32_t>(houseFormId));
        return ResolveActorsById(
            App::LineageUseCases::GetSingleton().GetChildrenForHouse(rawId, /*onlyRealActors=*/true));
    }

    bool FillCustomHouseSandboxAliases(RE::StaticFunctionTag*, RE::TESQuest* sandboxQuest, int32_t houseFormId) {
        if (!sandboxQuest || houseFormId == 0) {
            return false;
        }
        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        const auto rawId = static_cast<RE::FormID>(static_cast<std::uint32_t>(houseFormId));
        return App::PropertyCoordinator::GetSingleton().FillCustomHouseSandboxAliases(sandboxQuest, rawId);
    }

    RE::TESObjectREFR* GetNpcOriginalHouseCenterMarker(RE::StaticFunctionTag*, RE::Actor* npc) {
        if (!npc) {
            return nullptr;
        }

        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        const RE::FormID markerID = SpatialWorldIndex::GetSingleton().GetNpcOriginalHouseCenterMarker(npc);
        return markerID != 0 ? RE::TESForm::LookupByID<RE::TESObjectREFR>(markerID) : nullptr;
    }

    std::vector<RE::TESObjectREFR*> GetNpcBeds(RE::StaticFunctionTag*, RE::Actor* npc) {
        if (!npc) {
            return {};
        }

        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        return LookupFormsById<RE::TESObjectREFR>(SpatialWorldIndex::GetSingleton().GetNpcBeds(npc));
    }

    // ========================================
    // Shared Spouse Houses & Home Markers
    // ========================================

    bool ShareHouseWithPlayer(RE::StaticFunctionTag*, RE::Actor* npc) {
        if (!npc) {
            MARAS_LOG_WARN("ShareHouseWithPlayer: null npc");
            return false;
        }

        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        return App::HouseholdUseCases::GetSingleton().ShareHouseWithPlayer(npc->GetFormID());
    }

    bool StopShareHouseWithPlayer(RE::StaticFunctionTag*, RE::Actor* npc, std::string reason) {
        if (!npc) {
            MARAS_LOG_WARN("StopShareHouseWithPlayer: null npc");
            return false;
        }

        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        return App::HouseholdUseCases::GetSingleton().StopShareHouseWithPlayer(npc->GetFormID(), reason);
    }

    bool IsHouseSharedWithPlayer(RE::StaticFunctionTag*, RE::TESObjectCELL* currentCell) {
        if (!currentCell) {
            return false;
        }

        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        return App::HouseholdUseCases::GetSingleton().IsHouseSharedWithPlayer(currentCell->GetFormID());
    }

    RE::TESObjectREFR* GetTrackedNpcHomeMarker(RE::StaticFunctionTag*, RE::Actor* npc) {
        if (!npc) {
            return nullptr;
        }

        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        const auto markerId = App::RelationshipUseCases::GetSingleton().GetHomeMarker(npc->GetFormID());
        if (!markerId || *markerId == 0) {
            return nullptr;
        }
        if (auto* marker = RE::TESForm::LookupByID<RE::TESObjectREFR>(*markerId);
            marker && !marker->IsDeleted()) {
            return marker;
        }
        return nullptr;
    }

    bool SetTrackedNpcHomeMarker(RE::StaticFunctionTag*, RE::Actor* npc, RE::TESObjectREFR* marker) {
        if (!npc) {
            MARAS_LOG_WARN("SetTrackedNpcHomeMarker: null NPC provided");
            return false;
        }

        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        const RE::FormID markerID = marker ? marker->GetFormID() : 0;
        return App::RelationshipUseCases::GetSingleton().SetHomeMarker(npc->GetFormID(), markerID);
    }

    RE::TESObjectREFR* GetChildHomeMarker(RE::StaticFunctionTag*, RE::Actor* child) {
        if (!child) {
            return nullptr;
        }

        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        const auto* st = snap->household ? snap->household->FindChildState(State::ChildId{ child->GetFormID() }) : nullptr;
        if (!st || st->homeMarkerId.IsNull()) {
            return nullptr;
        }
        if (auto* marker = RE::TESForm::LookupByID<RE::TESObjectREFR>(st->homeMarkerId.raw());
            marker && !marker->IsDeleted()) {
            return marker;
        }
        return nullptr;
    }

    std::vector<RE::Actor*> GetTrackedTemporaryActors(
        RE::StaticFunctionTag*,
        std::vector<RE::Actor*> currentPersisted) {
        std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        return Engine::CollectTrackedTemporaryActors(*snap, currentPersisted);
    }

}  // namespace MARAS::PapyrusInterface
