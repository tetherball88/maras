#include "maras/engine/BedOwnershipReconciler.h"

#include "maras/domain/household/SpouseAssetRules.h"
#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/DeferredActorResolver.h"
#include "maras/engine/FactionReconciler.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/HouseholdEngineOps.h"
#include "maras/engine/LocalizationService.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/state/WorldStore.h"

#include <format>
#include <functional>

namespace MARAS {

    namespace {

        void ForEachNpcBed(RE::FormID npcFormId, const std::function<void(RE::TESObjectREFR*)>& fn) {
            if (!HasPhysicalActor(npcFormId)) {
                return;
            }
            const auto beds = SpatialWorldIndex::GetSingleton().GetNpcBeds(npcFormId);
            for (const RE::FormID bedId : beds) {
                if (auto* form = RE::TESForm::LookupByID(bedId)) {
                    if (auto* ref = form->As<RE::TESObjectREFR>()) {
                        fn(ref);
                    }
                }
            }
        }

        void RestoreCellOriginalPublicState(RE::FormID cellFormId, const State::SharedCellRecord& data) {
            if (!data.originalPublicRecorded || data.originalPublicState) {
                return;
            }
            if (auto* form = RE::TESForm::LookupByID(cellFormId)) {
                if (auto* cell = form->As<RE::TESObjectCELL>()) {
                    cell->SetPublic(false);
                    MARAS_LOG_INFO("BedOwnershipReconciler: restored cell {:08X} public=false", cellFormId);
                }
            }
        }

        void QueueStoppedSharingHudMessage(RE::FormID npcFormId, std::string_view reason) {
            const std::string spouseName = ActorSvc::GetName(npcFormId);
            if (reason == "divorce") {
                QueueHUDMessage(TrFmt("hud.spouse_shared_home_stopped_divorce", { { "spouse", spouseName } }));
            } else if (reason == "deceased") {
                QueueHUDMessage(TrFmt("hud.spouse_shared_home_stopped_deceased", { { "spouse", spouseName } }));
            } else if (reason == "affection") {
                QueueHUDMessage(TrFmt("hud.spouse_shared_home_stopped_affection", { { "spouse", spouseName } }));
            } else {
                QueueHUDMessage(TrFmt("hud.spouse_shared_home_stopped_other", { { "spouse", spouseName } }));
            }
        }

    }  // namespace

    BedOwnershipReconciler& BedOwnershipReconciler::GetSingleton() {
        static BedOwnershipReconciler instance;
        return instance;
    }

    RE::FormID BedOwnershipReconciler::GetNpcHomeCell(RE::FormID npcFormId) const {
        if (!HasPhysicalActor(npcFormId)) {
            return 0;
        }
        return SpatialWorldIndex::GetSingleton().GetNpcHome(npcFormId);
    }

    std::string BedOwnershipReconciler::GetCellName(RE::FormID cellFormId) {
        if (cellFormId == 0) {
            return {};
        }
        if (auto* cell = RE::TESForm::LookupByID<RE::TESObjectCELL>(cellFormId)) {
            if (cell->GetName()) {
                return cell->GetName();
            }
        }
        return {};
    }

    void BedOwnershipReconciler::ApplyCellSharedPublicState(RE::FormID cellFormId, State::SharedCellRecord& data) const {
        auto* form = RE::TESForm::LookupByID(cellFormId);
        if (!form) {
            MARAS_LOG_WARN("BedOwnershipReconciler: could not lookup cell {:08X} to apply public state", cellFormId);
            return;
        }
        auto* cell = form->As<RE::TESObjectCELL>();
        if (!cell) {
            MARAS_LOG_WARN("BedOwnershipReconciler: cell {:08X} form is not a TESObjectCELL", cellFormId);
            return;
        }

        const std::uint16_t flags = cell->cellFlags.underlying();
        const bool isPublic = (flags & static_cast<std::uint16_t>(RE::TESObjectCELL::Flag::kPublicArea)) != 0;
        if (!data.originalPublicRecorded) {
            data.originalPublicRecorded = true;
            data.originalPublicState = isPublic;
        }
        if (!isPublic) {
            cell->SetPublic(true);
            MARAS_LOG_INFO("BedOwnershipReconciler: set cell {:08X} public=true (was private)", cellFormId);
        }
    }

    void BedOwnershipReconciler::RestoreUnsharedCells(
        const std::vector<std::pair<RE::FormID, State::SharedCellRecord>>& cellsToRestore) const {
        for (const auto& [cellIdRaw, rec] : cellsToRestore) {
            RestoreCellOriginalPublicState(cellIdRaw, rec);
        }
    }

    void BedOwnershipReconciler::ApplyShareFurniture(RE::FormID npcFormId) {
        if (!HasPhysicalActor(npcFormId) || !ActorSvc::IsValid(npcFormId)) {
            return;
        }

        auto* playerFaction = FormCache::GetSingleton().GetPlayerFaction();
        if (!playerFaction) {
            MARAS_LOG_WARN("BedOwnershipReconciler::ApplyShareFurniture: player faction not available");
            return;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        const auto& savedOwners = snap->household->AllOriginalBedOwners();
        std::vector<std::pair<State::RefId, State::FormRawId>> newBedOwners;

        ForEachNpcBed(npcFormId, [&](RE::TESObjectREFR* ref) {
            const State::RefId bedRefId{ ref->GetFormID() };
            if (!savedOwners.contains(bedRefId)) {
                auto* origOwner = ref->extraList.GetOwner();
                if (origOwner != playerFaction) {
                    newBedOwners.emplace_back(bedRefId, State::FormRawId{ origOwner ? origOwner->GetFormID() : 0 });
                }
            }
            ref->extraList.SetOwner(playerFaction);
        });

        if (!newBedOwners.empty()) {
            State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                auto& hh = ws.household.Write();
                for (const auto& [bedRefId, ownerRaw] : newBedOwners) {
                    if (!hh.AllOriginalBedOwners().contains(bedRefId)) {
                        hh.SetOriginalBedOwner(bedRefId, ownerRaw);
                    }
                }
            });
        }
    }

    void BedOwnershipReconciler::RestoreFurniture(RE::FormID npcFormId) {
        if (!HasPhysicalActor(npcFormId)) {
            return;
        }

        auto* actorBase = ActorSvc::GetActorBase(npcFormId);
        auto* playerFaction = FormCache::GetSingleton().GetPlayerFaction();
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        const auto& savedOwners = snap->household->AllOriginalBedOwners();
        std::vector<State::RefId> bedsToErase;

        ForEachNpcBed(npcFormId, [&](RE::TESObjectREFR* ref) {
            const State::RefId bedRefId{ ref->GetFormID() };
            if (const auto it = savedOwners.find(bedRefId); it != savedOwners.end()) {
                const RE::FormID savedOwnerId = it->second.raw();
                bedsToErase.push_back(bedRefId);
                if (savedOwnerId == 0) {
                    ref->extraList.SetOwner(nullptr);
                    return;
                }
                if (auto* restoredOwner = RE::TESForm::LookupByID(savedOwnerId)) {
                    ref->extraList.SetOwner(restoredOwner);
                    return;
                }
                ref->extraList.SetOwner(nullptr);
                return;
            }
            if (playerFaction && ref->extraList.GetOwner() == playerFaction && actorBase) {
                ref->extraList.SetOwner(actorBase);
            }
        });

        if (!bedsToErase.empty()) {
            State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                auto& hh = ws.household.Write();
                for (const auto bedRefId : bedsToErase) {
                    hh.EraseOriginalBedOwner(bedRefId);
                }
            });
        }

        // If another spouse still shares this home cell, keep their beds shared with PlayerFaction.
        const RE::FormID homeCell = GetNpcHomeCell(npcFormId);
        if (homeCell != 0) {
            const auto postSnap = State::WorldStore::GetSingleton().Snapshot();
            if (postSnap && postSnap->household) {
                if (const auto cellIt = postSnap->household->AllSharedCells().find(State::CellId{ homeCell });
                    cellIt != postSnap->household->AllSharedCells().end() && cellIt->second.sharedWithPlayer) {
                    for (const State::ActorId remainingSpouse : cellIt->second.sharingSpouses) {
                        if (remainingSpouse.raw() != npcFormId) {
                            ApplyShareFurniture(remainingSpouse.raw());
                        }
                    }
                }
            }
        }
    }

    bool BedOwnershipReconciler::ApplyShareHomeWithPlayer(RE::FormID npcFormId) {
        if (!HasPhysicalActor(npcFormId) || !ActorSvc::IsValid(npcFormId)) {
            return false;
        }

        const RE::FormID homeCell = GetNpcHomeCell(npcFormId);
        if (homeCell == 0) {
            MARAS_LOG_WARN("BedOwnershipReconciler::ApplyShareHomeWithPlayer: NPC {:08X} has no known home", npcFormId);
            if (DeferredActorResolver::GetSingleton().CanSyncEngineInline()) {
                Utils::AddToFaction(npcFormId, FormCache::GetSingleton().GetSpouseNoInitialHouseFaction(), 0);
            } else {
                AddCurrentEpochTask("BedOwnershipReconciler::AddNoInitialHouseFaction", [npcFormId]() {
                    Utils::AddToFaction(npcFormId, FormCache::GetSingleton().GetSpouseNoInitialHouseFaction(), 0);
                });
            }
            QueueHUDMessage(TrFmt("hud.spouse_no_home", { { "spouse", ActorSvc::GetName(npcFormId) } }));
            return false;
        }

        const State::CellId cellId{ homeCell };
        State::SharedCellRecord cellRecord{};
        {
            const auto snap = State::WorldStore::GetSingleton().Snapshot();
            const auto& existingCells = snap->household->AllSharedCells();
            if (const auto it = existingCells.find(cellId); it != existingCells.end()) {
                cellRecord = it->second;
            }
        }

        ApplyCellSharedPublicState(homeCell, cellRecord);

        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            State::SharedCellRecord updated{};
            const auto& existingCells = ws.household.Read().AllSharedCells();
            if (const auto it = existingCells.find(cellId); it != existingCells.end()) {
                updated = it->second;
            }
            if (!updated.originalPublicRecorded && cellRecord.originalPublicRecorded) {
                updated.originalPublicRecorded = true;
                updated.originalPublicState = cellRecord.originalPublicState;
            }
            updated.sharingSpouses.insert(State::ActorId{ npcFormId });
            updated.sharedWithPlayer = true;
            ws.household.Write().UpsertSharedCell(cellId, std::move(updated));
        });

        ApplyShareFurniture(npcFormId);
        FactionReconciler::GetSingleton().ReconcileActor(npcFormId);
        HouseholdEngineOps::GetSingleton().UnlockAndGrantSpouseHomeAccess(homeCell);

        std::string cellName = GetCellName(homeCell);
        if (cellName.empty()) {
            cellName = HouseholdEngineOps::GetHouseName(homeCell);
        }
        QueueHUDMessage(TrFmt("hud.spouse_shared_home",
                              { { "spouse", ActorSvc::GetName(npcFormId) },
                                { "home", cellName } }));

        MARAS_LOG_INFO("BedOwnershipReconciler::ApplyShareHomeWithPlayer: NPC {:08X} shared home {:08X}",
                       npcFormId, homeCell);
        return true;
    }

    bool BedOwnershipReconciler::StopShareHomeWithPlayer(RE::FormID npcFormId, std::string_view reason) {
        if (!HasPhysicalActor(npcFormId)) {
            return false;
        }

        const State::ActorId spouseId{ npcFormId };
        {
            const auto snap = State::WorldStore::GetSingleton().Snapshot();
            bool isSharingAnyCell = false;
            if (snap && snap->household) {
                for (const auto& [cellId, rec] : snap->household->AllSharedCells()) {
                    (void)cellId;
                    if (rec.sharingSpouses.contains(spouseId)) {
                        isSharingAnyCell = true;
                        break;
                    }
                }
            }
            if (!isSharingAnyCell) {
                return false;
            }
        }

        bool found = false;
        std::vector<std::pair<RE::FormID, State::SharedCellRecord>> cellsToRestore;

        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            bool isSharing = false;
            for (const auto& [cellId, rec] : ws.household.Read().AllSharedCells()) {
                if (rec.sharingSpouses.contains(spouseId)) {
                    isSharing = true;
                    if (rec.sharingSpouses.size() == 1) {
                        cellsToRestore.emplace_back(cellId.raw(), rec);
                    }
                }
            }
            if (!isSharing) {
                return;
            }
            found = ws.household.Write().StopSharingForSpouse(spouseId);
        });

        if (!found) {
            return false;
        }

        RestoreFurniture(npcFormId);
        FactionReconciler::GetSingleton().ReconcileActor(npcFormId);
        QueueStoppedSharingHudMessage(npcFormId, reason);
        RestoreUnsharedCells(cellsToRestore);

        MARAS_LOG_INFO(
            "BedOwnershipReconciler::StopShareHomeWithPlayer: stopped sharing for NPC {:08X} (cells={}, reason='{}')",
            npcFormId, cellsToRestore.size(), reason);
        return true;
    }

    bool BedOwnershipReconciler::ReconcileStoppedSharingFromMutation(
        RE::FormID npcFormId,
        const State::WorldMutationResult& mut,
        std::string_view reason) {
        if (!HasPhysicalActor(npcFormId)) {
            return false;
        }

        const State::ActorId targetId{ npcFormId };
        const bool found =
            std::find(mut.stoppedSharingSpouses.begin(), mut.stoppedSharingSpouses.end(), targetId) !=
            mut.stoppedSharingSpouses.end();

        std::vector<std::pair<RE::FormID, State::SharedCellRecord>> cellsToRestore;
        cellsToRestore.reserve(mut.restoredSharedCells.size());
        for (const auto& delta : mut.restoredSharedCells) {
            cellsToRestore.emplace_back(delta.cellId.raw(), delta.previousRecord);
        }
        RestoreUnsharedCells(cellsToRestore);

        if (found) {
            RestoreFurniture(npcFormId);
            FactionReconciler::GetSingleton().ReconcileActor(npcFormId);
            QueueStoppedSharingHudMessage(npcFormId, reason);
            MARAS_LOG_INFO(
                "BedOwnershipReconciler::ReconcileStoppedSharingFromMutation: reconciled stopped sharing for NPC {:08X} (cells={}, reason='{}')",
                npcFormId, cellsToRestore.size(), reason);
        }
        return found;
    }

    void BedOwnershipReconciler::ReapplyAllSharedCellsOnLoad() {
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        const auto& sharedCells = snap->household->AllSharedCells();

        std::vector<std::pair<State::CellId, State::SharedCellRecord>> publicFlagUpdates;
        std::size_t reappliedCount = 0;

        for (const auto& [cellId, data] : sharedCells) {
            if (!data.sharedWithPlayer || data.sharingSpouses.empty()) {
                continue;
            }
            State::SharedCellRecord updated = data;
            ApplyCellSharedPublicState(cellId.raw(), updated);
            if (updated.originalPublicRecorded != data.originalPublicRecorded ||
                updated.originalPublicState != data.originalPublicState) {
                publicFlagUpdates.emplace_back(cellId, updated);
            }
            for (const auto spouseId : data.sharingSpouses) {
                ApplyShareFurniture(spouseId.raw());
            }
            ++reappliedCount;
        }

        if (!publicFlagUpdates.empty()) {
            State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                auto& hh = ws.household.Write();
                for (const auto& [cellId, flagSnapshot] : publicFlagUpdates) {
                    if (const auto it = hh.AllSharedCells().find(cellId); it != hh.AllSharedCells().end()) {
                        State::SharedCellRecord merged = it->second;
                        if (!merged.originalPublicRecorded && flagSnapshot.originalPublicRecorded) {
                            merged.originalPublicRecorded = true;
                            merged.originalPublicState = flagSnapshot.originalPublicState;
                            hh.UpsertSharedCell(cellId, std::move(merged));
                        }
                    }
                }
            });
        }

        MARAS_LOG_INFO("BedOwnershipReconciler::ReapplyAllSharedCellsOnLoad: re-applied sharing for {} home cell(s)",
                       reappliedCount);
    }

    void BedOwnershipReconciler::OnCellFullyLoaded(RE::FormID cellFormId) {
        if (cellFormId == 0) {
            return;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        const State::CellId cellId{ cellFormId };
        const bool isHomeCell = SpatialWorldIndex::GetSingleton().IsHomeCell(cellFormId);
        const bool isTrackedSharedCell =
            snap && snap->household && snap->household->AllSharedCells().contains(cellId);
        const bool hasTrackedBedOverrides =
            snap && snap->household && !snap->household->AllOriginalBedOwners().empty();

        if (!isHomeCell && !isTrackedSharedCell && !hasTrackedBedOverrides) {
            return;
        }

        auto* cell = RE::TESForm::LookupByID<RE::TESObjectCELL>(cellFormId);
        if (!cell || !cell->IsInteriorCell()) {
            return;
        }

        static const std::unordered_map<State::RefId, State::FormRawId> kEmptyOwners{};
        const auto& savedOwners =
            (snap && snap->household) ? snap->household->AllOriginalBedOwners() : kEmptyOwners;
        const auto loadedBedRefs =
            SpatialWorldIndex::GetSingleton().RefreshHomeCellBeds(cell, savedOwners);

        if (!snap || !snap->household) {
            return;
        }

        const auto plan =
            Domain::Household::PlanLoadedCellBedReconciliation(*snap, cellId, loadedBedRefs);
        if (plan.shouldEnsureCellPublic) {
            State::SharedCellRecord cellRecord{};
            if (const auto it = snap->household->AllSharedCells().find(cellId);
                it != snap->household->AllSharedCells().end()) {
                cellRecord = it->second;
            }
            ApplyCellSharedPublicState(cellFormId, cellRecord);
            if (plan.shouldRecordOriginalPublic && cellRecord.originalPublicRecorded) {
                State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                    auto& hh = ws.household.Write();
                    if (const auto it = hh.AllSharedCells().find(cellId);
                        it != hh.AllSharedCells().end()) {
                        State::SharedCellRecord merged = it->second;
                        if (!merged.originalPublicRecorded) {
                            merged.originalPublicRecorded = true;
                            merged.originalPublicState = cellRecord.originalPublicState;
                            hh.UpsertSharedCell(cellId, std::move(merged));
                        }
                    }
                });
            }
            for (const State::ActorId spouseId : plan.sharingSpouses) {
                ApplyShareFurniture(spouseId.raw());
            }
            MARAS_LOG_DEBUG(
                "BedOwnershipReconciler::OnCellFullyLoaded: reconciled shared cell {:08X} ({} spouse(s), {} bed(s))",
                cellFormId,
                plan.sharingSpouses.size(),
                loadedBedRefs.size());
            return;
        }

        if (!plan.staleTrackedBedsToRestore.empty()) {
            std::vector<State::RefId> restoredBeds;
            restoredBeds.reserve(plan.staleTrackedBedsToRestore.size());
            for (const auto& [bedRefId, origOwnerRaw] : plan.staleTrackedBedsToRestore) {
                auto* bedRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(bedRefId.raw());
                if (!bedRef || bedRef->IsDeleted()) {
                    continue;
                }
                if (origOwnerRaw.IsNull()) {
                    bedRef->extraList.SetOwner(nullptr);
                } else if (auto* restoredOwner = RE::TESForm::LookupByID(origOwnerRaw.raw())) {
                    bedRef->extraList.SetOwner(restoredOwner);
                } else {
                    bedRef->extraList.SetOwner(nullptr);
                }
                restoredBeds.push_back(bedRefId);
            }

            if (!restoredBeds.empty()) {
                State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                    auto& hh = ws.household.Write();
                    for (const State::RefId bedRefId : restoredBeds) {
                        hh.EraseOriginalBedOwner(bedRefId);
                    }
                });
                MARAS_LOG_INFO(
                    "BedOwnershipReconciler::OnCellFullyLoaded: restored {} previously shared bed(s) in unshared cell {:08X}",
                    restoredBeds.size(),
                    cellFormId);
            }
        }
    }

}  // namespace MARAS
