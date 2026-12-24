#include "maras/engine/PropertyInspector.h"

#include "maras/domain/household/PropertyRules.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/FormUtils.h"
#include "maras/engine/HouseholdEngineOps.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/foundation/StringUtils.h"
#include "maras/state/WorldStore.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <format>
#include <queue>
#include <unordered_set>

namespace MARAS::Engine {

    namespace {

        constexpr RE::FormID kTamrielWorldspaceId = 0x0000003Cu;
        constexpr std::uint32_t kFurnitureCanSleepMask =
            static_cast<std::uint32_t>(RE::TESFurniture::ActiveMarker::kCanSleep);
        constexpr std::uint32_t kFurnitureActiveSlotsMask = 0x00FFFFFFu;
        constexpr std::size_t kMaxDoorBfsDepth = 3u;
        constexpr std::size_t kMaxDoorBfsCells = 16u;

        [[nodiscard]] std::string GetBestFormName(const RE::TESForm* form) {
            if (!form) {
                return {};
            }
            if (const char* name = form->GetName(); name && name[0] != '\0') {
                return name;
            }
            if (const char* edid = Utils::GetFormEditorIDCStr(form); edid && edid[0] != '\0') {
                return edid;
            }
            return std::format("{:08X}", form->GetFormID());
        }

        [[nodiscard]] std::string GetOriginPluginName(const RE::TESForm* form) {
            if (!form) {
                return {};
            }
            if (const auto* file = form->GetFile(0); file && file->fileName && file->fileName[0] != '\0') {
                return file->fileName;
            }
            return {};
        }

        [[nodiscard]] bool IsSameOriginPlugin(const RE::TESForm* a, const RE::TESForm* b) noexcept {
            if (!a || !b) {
                return false;
            }
            const auto* fa = a->GetFile(0);
            const auto* fb = b->GetFile(0);
            return fa != nullptr && fa == fb;
        }

        [[nodiscard]] bool IsLocationInSubtree(const RE::BGSLocation* candidate, const RE::BGSLocation* root) noexcept {
            if (!candidate || !root) {
                return false;
            }
            const RE::BGSLocation* cur = candidate;
            int guard = 0;
            while (cur && guard++ < 16) {
                if (cur == root) {
                    return true;
                }
                cur = cur->parentLoc;
            }
            return false;
        }

        [[nodiscard]] bool IsRefExcludedFromScan(const RE::TESObjectREFR* ref) noexcept {
            return !ref || ref->IsDeleted() || ref->IsDisabled();
        }

        [[nodiscard]] std::uint32_t MapRefTypeToChildMarkerBit(
            const RE::BGSLocationRefType* refType,
            FormCache& fc) noexcept {
            if (!refType) {
                return 0u;
            }
            if (refType == fc.GetBYOHSandboxHomeRefType()) return State::ChildMarkerMask::kSandboxHome;
            if (refType == fc.GetBYOHSandboxRoomRefType()) return State::ChildMarkerMask::kSandboxRoom;
            if (refType == fc.GetBYOHSandboxOutsideRefType()) return State::ChildMarkerMask::kSandboxOutside;
            if (refType == fc.GetBYOHPatrolChoresRefType()) return State::ChildMarkerMask::kPatrolChores;
            if (refType == fc.GetBYOHDiningTableRefType()) return State::ChildMarkerMask::kDiningTable;
            if (refType == fc.GetBYOHDollMarkerRefType()) return State::ChildMarkerMask::kDollMarker;
            if (refType == fc.GetBYOHPracticeDummyRefType()) return State::ChildMarkerMask::kPracticeDummy;
            if (refType == fc.GetBYOHSceneMarkerRefType()) return State::ChildMarkerMask::kSceneMarker;
            if (refType == fc.GetBYOHChildChestRefType()) return State::ChildMarkerMask::kChildChest;
            if (refType == fc.GetBYOHPetDoorRefType()) return State::ChildMarkerMask::kPetDoor;
            return 0u;
        }

        [[nodiscard]] std::uint32_t InspectLocationSpecialRefsMask(const RE::BGSLocation* loc) {
            if (!loc) {
                return 0u;
            }
            auto& fc = FormCache::GetSingleton();
            std::uint32_t mask = 0u;
            for (const auto& entry : loc->specialRefs) {
                const std::uint32_t bit = MapRefTypeToChildMarkerBit(entry.type, fc);
                if (bit == 0u) {
                    continue;
                }
                if (entry.refData.refID != 0) {
                    if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(entry.refData.refID)) {
                        if (ref->IsDeleted() || ref->IsDisabled()) {
                            continue;
                        }
                    }
                }
                mask |= bit;
            }
            return mask;
        }

        [[nodiscard]] std::uint32_t ClassifyFurnitureAmenities(const RE::TESFurniture* furn) {
            if (!furn) {
                return 0u;
            }
            std::uint32_t mask = 0u;
            using BenchType = RE::TESFurniture::WorkBenchData::BenchType;
            const auto bench = furn->workBenchData.benchType.get();

            if (bench == BenchType::kAlchemy || bench == BenchType::kAlchemyExperiment ||
                furn->HasKeywordString("CraftingAlchemy")) {
                mask |= State::HouseAmenityMask::kAlchemy;
            }
            if (bench == BenchType::kEnchanting || bench == BenchType::kEnchantingExperiment ||
                furn->HasKeywordString("CraftingEnchanting")) {
                mask |= State::HouseAmenityMask::kEnchanting;
            }
            if (furn->HasKeywordString("CraftingSmithingForge") ||
                furn->HasKeywordString("CraftingSmithingSkyforge")) {
                mask |= State::HouseAmenityMask::kForge;
            }
            if (bench == BenchType::kSmithingWeapon ||
                furn->HasKeywordString("CraftingSmithingSharpeningWheel")) {
                mask |= State::HouseAmenityMask::kGrindstone;
            }
            if (bench == BenchType::kSmithingArmor ||
                furn->HasKeywordString("CraftingSmithingArmorTable")) {
                mask |= State::HouseAmenityMask::kWorkbench;
            }
            if (furn->HasKeywordString("CraftingTanningRack")) {
                mask |= State::HouseAmenityMask::kTanningRack;
            }
            if (furn->HasKeywordString("CraftingSmelter")) {
                mask |= State::HouseAmenityMask::kSmelter;
            }
            if (furn->HasKeywordString("CraftingCookpot") ||
                furn->HasKeywordString("CraftingOven") ||
                furn->HasKeywordString("BYOHCraftingOven") ||
                furn->HasKeywordString("DLC1CraftingOven")) {
                mask |= State::HouseAmenityMask::kCooking;
            }
            return mask;
        }

        [[nodiscard]] bool IsShrineActivator(const RE::TESObjectACTI* acti) {
            if (!acti) {
                return false;
            }
            if (const char* edid = Utils::GetFormEditorIDCStr(acti); edid && edid[0] != '\0') {
                const std::string lower = Foundation::StringUtils::ToLowerStd(edid);
                if (lower.find("shrine") != std::string::npos || lower.find("altar") != std::string::npos) {
                    return true;
                }
            }
            return false;
        }

        [[nodiscard]] bool IsCellLoadedInMemory(const RE::TESObjectCELL* cell) noexcept {
            return cell != nullptr && cell->IsAttached();
        }

        [[nodiscard]] bool IsDoubleBed(const RE::TESFurniture* furn) noexcept {
            if (!furn) {
                return false;
            }
            const std::uint32_t slotBits = furn->furnFlags.underlying() & kFurnitureActiveSlotsMask;
            if (std::popcount(slotBits) >= 2) {
                return true;
            }
            if (const char* edid = Utils::GetFormEditorIDCStr(furn); edid && edid[0] != '\0') {
                const std::string lower = Foundation::StringUtils::ToLowerStd(edid);
                if (lower.find("double") != std::string::npos) {
                    return true;
                }
            }
            return false;
        }

        [[nodiscard]] bool IsSettlementLocation(const RE::BGSLocation* loc, FormCache& fc) noexcept {
            if (!loc) {
                return false;
            }
            if (auto* kw = fc.GetLocTypeCityKeyword(); kw && loc->HasKeyword(kw)) return true;
            if (auto* kw = fc.GetLocTypeTownKeyword(); kw && loc->HasKeyword(kw)) return true;
            if (auto* kw = fc.GetLocTypeSettlementKeyword(); kw && loc->HasKeyword(kw)) return true;
            if (auto* kw = fc.GetLocTypeOrcStrongholdKeyword(); kw && loc->HasKeyword(kw)) return true;
            return false;
        }

        [[nodiscard]] bool IsActorOrBaseInFaction(RE::Actor* actor, RE::TESNPC* base, RE::TESFaction* faction) noexcept {
            if (!faction) {
                return false;
            }
            if (actor && actor->IsInFaction(faction)) {
                return true;
            }
            if (base) {
                for (const auto& f : base->factions) {
                    if (f.faction == faction && f.rank >= 0) {
                        return true;
                    }
                }
            }
            return false;
        }

    }  // namespace

    PropertyInspector& PropertyInspector::GetSingleton() {
        static PropertyInspector instance;
        return instance;
    }

    RE::BGSLocation* PropertyInspector::ResolveRootPlayerHouseLocation(RE::BGSLocation* loc) {
        if (!loc) {
            return nullptr;
        }
        auto& fc = FormCache::GetSingleton();
        auto* kwPlayerHouse = fc.GetLocTypePlayerHouseKeyword();
        auto* kwHomestead = fc.GetBYOHLocTypeHomesteadKeyword();

        RE::BGSLocation* root = loc;
        int guard = 0;
        while (root && root->parentLoc && guard++ < 16) {
            auto* parent = root->parentLoc;
            if (IsBroadPublicOrCivicLocation(parent)) {
                break;
            }
            const bool parentIsHouse =
                (kwPlayerHouse && parent->HasKeyword(kwPlayerHouse)) ||
                (kwHomestead && parent->HasKeyword(kwHomestead));
            if (!parentIsHouse) {
                break;
            }
            root = parent;
        }
        return root;
    }

    bool PropertyInspector::IsBroadPublicOrCivicLocation(const RE::BGSLocation* loc) {
        if (!loc) {
            return false;
        }
        auto& fc = FormCache::GetSingleton();
        auto hasKw = [&](RE::BGSKeyword* kw) { return kw != nullptr && loc->HasKeyword(kw); };
        return hasKw(fc.GetLocTypeCityKeyword()) ||
               hasKw(fc.GetLocTypeTownKeyword()) ||
               hasKw(fc.GetLocTypeSettlementKeyword()) ||
               hasKw(fc.GetLocTypeOrcStrongholdKeyword()) ||
               hasKw(fc.GetLocTypeHoldKeyword()) ||
               hasKw(fc.GetLocTypeInnKeyword()) ||
               hasKw(fc.GetLocTypeStoreKeyword()) ||
               hasKw(fc.GetLocTypeTempleKeyword()) ||
               hasKw(fc.GetLocTypeGuildKeyword()) ||
               hasKw(fc.GetLocTypeBarracksKeyword()) ||
               hasKw(fc.GetLocTypeCastleKeyword()) ||
               hasKw(fc.GetLocTypeDungeonKeyword());
    }

    bool PropertyInspector::IsCustomExteriorWorldspace(const RE::TESWorldSpace* ws) {
        if (!ws) {
            return false;
        }
        if (ws->GetFormID() == kTamrielWorldspaceId) {
            return false;
        }
        // Treat vanilla city / DLC outdoor worldspaces as non-custom
        if (const auto* file = ws->GetFile(0); file && file->fileName) {
            const std::string lower = Foundation::StringUtils::ToLowerStd(file->fileName);
            if (lower == "skyrim.esm" || lower == "update.esm" ||
                lower == "dawnguard.esm" || lower == "hearthfires.esm" || lower == "dragonborn.esm") {
                return false;
            }
        }
        return true;
    }

    HouseCityContext PropertyInspector::ResolveCityContextForLocation(const RE::BGSLocation* loc) const {
        HouseCityContext ctx{};
        if (!loc) {
            return ctx;
        }
        auto& fc = FormCache::GetSingleton();
        auto* kwHold = fc.GetLocTypeHoldKeyword();

        const RE::BGSLocation* cur = loc;
        int guard = 0;
        while (cur && guard++ < 16) {
            if (!ctx.isInCityOrTown && IsSettlementLocation(cur, fc)) {
                ctx.isInCityOrTown = true;
                ctx.settlementId = cur->GetFormID();
                ctx.settlementName = GetBestFormName(cur);
            }
            if (ctx.holdId == 0 && kwHold && cur->HasKeyword(kwHold)) {
                ctx.holdId = cur->GetFormID();
                ctx.holdName = GetBestFormName(cur);
            }
            cur = cur->parentLoc;
        }
        return ctx;
    }

    HouseCityContext PropertyInspector::ResolveCityContextForCell(const RE::TESObjectCELL* cell) const {
        if (!cell) {
            return {};
        }
        if (const auto* loc = cell->GetLocation()) {
            auto ctx = ResolveCityContextForLocation(loc);
            if (ctx.isInCityOrTown || ctx.holdId != 0) {
                return ctx;
            }
        }
        // Fallback: follow exterior exit door from an interior cell
        if (cell->IsInteriorCell()) {
            HouseCityContext found{};
            const_cast<RE::TESObjectCELL*>(cell)->ForEachReference([&](RE::TESObjectREFR* ref) {
                if (!ref || ref->IsDeleted() || ref->IsDisabled()) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                auto* teleport = ref->extraList.GetByType<RE::ExtraTeleport>();
                if (!teleport || !teleport->teleportData) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                if (auto linked = std::as_const(teleport->teleportData->linkedDoor).get()) {
                    if (auto* destCell = linked->GetParentCell(); destCell && !destCell->IsInteriorCell()) {
                        auto ctx = ResolveCityContextForLocation(destCell->GetLocation());
                        if (ctx.isInCityOrTown || ctx.holdId != 0) {
                            found = std::move(ctx);
                            return RE::BSContainer::ForEachResult::kStop;
                        }
                    }
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            return found;
        }
        return {};
    }

    HouseCityContext PropertyInspector::ResolveCityContextForHouse(RE::FormID houseId) const {
        if (houseId == 0) {
            return {};
        }
        if (auto* form = RE::TESForm::LookupByID(houseId)) {
            if (auto* loc = form->As<RE::BGSLocation>()) {
                auto ctx = ResolveCityContextForLocation(loc);
                if (ctx.isInCityOrTown || ctx.holdId != 0) {
                    return ctx;
                }
            }
            if (auto* cell = form->As<RE::TESObjectCELL>()) {
                return ResolveCityContextForCell(cell);
            }
        }
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (snap && snap->household) {
            if (const auto* meta = snap->household->FindHouseMetadata(State::HouseId{ houseId });
                meta && !meta->anchorCellId.IsNull()) {
                if (auto* cell = RE::TESForm::LookupByID<RE::TESObjectCELL>(meta->anchorCellId.raw())) {
                    return ResolveCityContextForCell(cell);
                }
            }
            if (const auto* house = snap->household->FindHouse(State::HouseId{ houseId });
                house && !house->markerId.IsNull()) {
                if (auto* marker = RE::TESForm::LookupByID<RE::TESObjectREFR>(house->markerId.raw())) {
                    return ResolveCityContextForCell(marker->GetParentCell());
                }
            }
        }
        return {};
    }

    bool PropertyInspector::IsActorInHomeCity(RE::FormID actorId, RE::FormID houseId) const {
        if (actorId == 0 || houseId == 0 || Foundation::IsSyntheticChildRawId(actorId)) {
            return false;
        }
        const auto houseCity = ResolveCityContextForHouse(houseId);
        if (!houseCity.isInCityOrTown || houseCity.settlementId == 0) {
            return false;
        }

        const auto& idx = SpatialWorldIndex::GetSingleton();
        RE::FormID actorSettlementId = 0;

        if (const RE::FormID homeCellId = idx.GetNpcHome(actorId); homeCellId != 0) {
            if (auto* homeCell = RE::TESForm::LookupByID<RE::TESObjectCELL>(homeCellId)) {
                const auto c = ResolveCityContextForCell(homeCell);
                if (c.isInCityOrTown) {
                    actorSettlementId = c.settlementId;
                }
            }
        }
        if (actorSettlementId == 0) {
            if (const auto entry = idx.FindByFormID(actorId)) {
                if (entry->editorLocationID != 0) {
                    if (auto* loc = RE::TESForm::LookupByID<RE::BGSLocation>(entry->editorLocationID)) {
                        const auto c = ResolveCityContextForLocation(loc);
                        if (c.isInCityOrTown) {
                            actorSettlementId = c.settlementId;
                        }
                    }
                }
                if (actorSettlementId == 0 && entry->placementCellID != 0) {
                    if (auto* pCell = RE::TESForm::LookupByID<RE::TESObjectCELL>(entry->placementCellID)) {
                        const auto c = ResolveCityContextForCell(pCell);
                        if (c.isInCityOrTown) {
                            actorSettlementId = c.settlementId;
                        }
                    }
                }
            }
        }
        return actorSettlementId != 0 && actorSettlementId == houseCity.settlementId;
    }

    std::vector<RE::TESObjectCELL*> PropertyInspector::CollectDoorConnectedInteriorCells(
        RE::TESObjectCELL* seedCell) const {
        std::vector<RE::TESObjectCELL*> out;
        if (!seedCell || !seedCell->IsInteriorCell()) {
            return out;
        }

        std::unordered_set<RE::FormID> visited;
        std::queue<std::pair<RE::TESObjectCELL*, std::size_t>> q;
        visited.insert(seedCell->GetFormID());
        q.emplace(seedCell, 0u);
        out.push_back(seedCell);

        while (!q.empty() && out.size() < kMaxDoorBfsCells) {
            auto [curCell, depth] = q.front();
            q.pop();
            if (depth >= kMaxDoorBfsDepth) {
                continue;
            }

            curCell->ForEachReference([&](RE::TESObjectREFR* ref) {
                if (out.size() >= kMaxDoorBfsCells) {
                    return RE::BSContainer::ForEachResult::kStop;
                }
                if (!ref || ref->IsDeleted() || ref->IsDisabled()) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                auto* teleport = ref->extraList.GetByType<RE::ExtraTeleport>();
                if (!teleport || !teleport->teleportData) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                auto linked = std::as_const(teleport->teleportData->linkedDoor).get();
                if (!linked || linked->IsDeleted() || linked->IsDisabled()) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                auto* destCell = linked->GetParentCell();
                if (!destCell || !destCell->IsInteriorCell()) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const RE::FormID destId = destCell->GetFormID();
                if (destId == 0 || visited.contains(destId)) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                if (!IsSameOriginPlugin(seedCell, destCell)) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                if (const auto* destLoc = destCell->GetLocation()) {
                    const auto* seedLoc = seedCell->GetLocation();
                    if (destLoc != seedLoc && IsBroadPublicOrCivicLocation(destLoc)) {
                        return RE::BSContainer::ForEachResult::kContinue;
                    }
                }
                visited.insert(destId);
                out.push_back(destCell);
                q.emplace(destCell, depth + 1u);
                return RE::BSContainer::ForEachResult::kContinue;
            });
        }

        return out;
    }

    std::vector<RE::TESObjectCELL*> PropertyInspector::ResolveHouseCells(
        RE::FormID houseId,
        const State::WorldStateSnapshot& snap) const {
        std::vector<RE::TESObjectCELL*> cells;
        if (houseId == 0) {
            return cells;
        }
        std::unordered_set<RE::FormID> seen;
        auto addCell = [&](RE::TESObjectCELL* c) {
            if (c && c->GetFormID() != 0 && seen.insert(c->GetFormID()).second) {
                cells.push_back(c);
            }
        };

        const State::HouseMetadataRecord* meta =
            (snap.household) ? snap.household->FindHouseMetadata(State::HouseId{ houseId }) : nullptr;
        const State::PlayerHouseRecord* houseRec =
            (snap.household) ? snap.household->FindHouse(State::HouseId{ houseId }) : nullptr;

        RE::TESObjectCELL* anchorCell = nullptr;
        if (meta && !meta->anchorCellId.IsNull()) {
            anchorCell = RE::TESForm::LookupByID<RE::TESObjectCELL>(meta->anchorCellId.raw());
        }
        if (!anchorCell && houseRec && !houseRec->markerId.IsNull()) {
            if (auto* markerRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(houseRec->markerId.raw())) {
                anchorCell = markerRef->GetParentCell();
            }
        }

        auto* houseForm = RE::TESForm::LookupByID(houseId);
        if (auto* directCell = houseForm ? houseForm->As<RE::TESObjectCELL>() : nullptr) {
            if (!anchorCell) {
                anchorCell = directCell;
            }
            addCell(directCell);
        }

        if (anchorCell) {
            addCell(anchorCell);
        }

        // 1. BGSLocation subtree interior cells
        if (auto* houseLoc = houseForm ? houseForm->As<RE::BGSLocation>() : nullptr) {
            auto* rootLoc = ResolveRootPlayerHouseLocation(houseLoc);
            if (!rootLoc) {
                rootLoc = houseLoc;
            }
            if (auto* dataHandler = RE::TESDataHandler::GetSingleton()) {
                for (auto* interior : dataHandler->interiorCells) {
                    if (!interior) {
                        continue;
                    }
                    if (IsLocationInSubtree(interior->GetLocation(), rootLoc)) {
                        addCell(interior);
                    }
                }
            }
        }

        // 2. Same-plugin interior door-graph BFS from anchorCell (or first discovered interior cell)
        RE::TESObjectCELL* bfsSeed = anchorCell;
        if (!bfsSeed) {
            for (auto* c : cells) {
                if (c && c->IsInteriorCell()) {
                    bfsSeed = c;
                    break;
                }
            }
        }
        if (bfsSeed && bfsSeed->IsInteriorCell()) {
            for (auto* connected : CollectDoorConnectedInteriorCells(bfsSeed)) {
                addCell(connected);
            }
        }

        // 3. Manually linked extra cells from 'PHX1'
        if (meta) {
            for (const State::CellId extraId : meta->linkedExtraCellIds) {
                if (auto* extraCell = RE::TESForm::LookupByID<RE::TESObjectCELL>(extraId.raw())) {
                    addCell(extraCell);
                }
            }
        }

        return cells;
    }

    RE::FormID PropertyInspector::FindRegisteredHouseForCellOrLocation(
        const RE::TESObjectCELL* cell,
        const RE::BGSLocation* loc,
        const State::WorldStateSnapshot& snap) const {
        if (!snap.household) {
            return 0;
        }
        const RE::FormID cellId = cell ? cell->GetFormID() : 0;

        // Direct exact cell match first (for cell-keyed custom houses or manual links)
        if (cellId != 0) {
            if (snap.household->FindHouse(State::HouseId{ cellId }) != nullptr) {
                return cellId;
            }
            for (const auto& [hId, meta] : snap.household->AllHouseMetadata()) {
                if (meta.anchorCellId.raw() == cellId) {
                    return hId.raw();
                }
                for (const State::CellId linked : meta.linkedExtraCellIds) {
                    if (linked.raw() == cellId) {
                        return hId.raw();
                    }
                }
            }
        }

        // Direct or subtree BGSLocation match
        if (loc) {
            const RE::BGSLocation* rootLoc =
                ResolveRootPlayerHouseLocation(const_cast<RE::BGSLocation*>(loc));
            for (const auto& h : snap.household->AllHouses()) {
                if (h.houseId.raw() == loc->GetFormID() ||
                    (rootLoc && h.houseId.raw() == rootLoc->GetFormID())) {
                    return h.houseId.raw();
                }
                if (auto* hLoc = RE::TESForm::LookupByID<RE::BGSLocation>(h.houseId.raw())) {
                    if (IsLocationInSubtree(loc, hLoc)) {
                        return h.houseId.raw();
                    }
                }
            }
        }

        // Multi-cell door-graph fallback for loaded interior cells
        if (cell && cell->IsInteriorCell()) {
            for (const auto& h : snap.household->AllHouses()) {
                const auto houseCells = ResolveHouseCells(h.houseId.raw(), snap);
                for (const auto* hc : houseCells) {
                    if (hc && hc->GetFormID() == cellId) {
                        return h.houseId.raw();
                    }
                }
            }
        }

        return 0;
    }

    HouseInspectionReport PropertyInspector::InspectHouse(
        RE::FormID houseId,
        const State::WorldStateSnapshot& snap) const {
        HouseInspectionReport report{};
        report.houseId = houseId;
        if (houseId == 0 || !snap.household) {
            report.isMissingForm = true;
            return report;
        }

        const auto* houseRec = snap.household->FindHouse(State::HouseId{ houseId });
        const auto* meta = snap.household->FindHouseMetadata(State::HouseId{ houseId });
        if (houseRec) {
            report.markerId = houseRec->markerId.raw();
        }
        if (meta) {
            report.isCustomRegistered = meta->isCustomRegistered;
            report.isCellKeyed = meta->isCellKeyed;
            report.customChildMarkers = meta->customChildMarkers;
        }

        auto* houseForm = RE::TESForm::LookupByID(houseId);
        if (!houseForm) {
            report.isMissingForm = true;
            report.nativeName = std::format("{:08X}", houseId);
            report.displayName = (meta && !meta->customName.empty()) ? meta->customName : report.nativeName;
            if (meta) {
                report.capabilities = meta->cachedScan;
            }
            report.spouseShops = ResolveHouseSpouseShops(houseId, snap);
            return report;
        }

        if (houseForm->As<RE::TESObjectCELL>() != nullptr) {
            report.isCellKeyed = true;
        }
        report.nativeName = GetBestFormName(houseForm);
        report.displayName = (meta && !meta->customName.empty()) ? meta->customName : report.nativeName;
        report.pluginName = GetOriginPluginName(houseForm);

        if (report.markerId == 0) {
            report.isMissingMarker = true;
        } else if (auto* markerRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(report.markerId);
                   !markerRef || markerRef->IsDeleted()) {
            report.isMissingMarker = true;
        }

        auto* houseLoc = houseForm->As<RE::BGSLocation>();
        auto& fc = FormCache::GetSingleton();

        // Collect all cells belonging to the property
        const auto houseCells = ResolveHouseCells(houseId, snap);
        RE::FormID anchorCellId = (meta && !meta->anchorCellId.IsNull()) ? meta->anchorCellId.raw() : 0;
        if (anchorCellId == 0 && report.markerId != 0) {
            if (auto* markerRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(report.markerId)) {
                if (auto* mc = markerRef->GetParentCell()) {
                    anchorCellId = mc->GetFormID();
                }
            }
        }
        if (anchorCellId == 0 && !houseCells.empty()) {
            anchorCellId = houseCells.front()->GetFormID();
        }

        std::unordered_set<RE::FormID> manualCellSet;
        if (meta) {
            for (const State::CellId cid : meta->linkedExtraCellIds) {
                manualCellSet.insert(cid.raw());
            }
        }

        std::uint32_t nativeMarkerMask = InspectLocationSpecialRefsMask(houseLoc);
        std::uint32_t liveAmenities = 0u;
        std::uint16_t liveDoubleBeds = 0u;
        std::uint16_t liveSingleBeds = 0u;
        std::uint16_t liveChildBeds = 0u;
        bool anyCellLoaded = false;
        State::HouseExteriorKind detectedExterior = State::HouseExteriorKind::None;

        auto* kwPlayerHouse = fc.GetLocTypePlayerHouseKeyword();
        auto* kwHomestead = fc.GetBYOHLocTypeHomesteadKeyword();
        if (houseLoc && kwHomestead && houseLoc->HasKeyword(kwHomestead)) {
            detectedExterior = State::HouseExteriorKind::PrivateHomesteadYard;
        }

        report.cells.reserve(houseCells.size());
        for (auto* cell : houseCells) {
            if (!cell) {
                continue;
            }
            const bool loaded = IsCellLoadedInMemory(cell);
            if (loaded) {
                anyCellLoaded = true;
            }
            InspectedCellInfo ci{};
            ci.cellId = cell->GetFormID();
            ci.name = GetBestFormName(cell);
            ci.isAnchor = (ci.cellId == anchorCellId);
            ci.isManuallyLinked = manualCellSet.contains(ci.cellId);
            ci.isLoaded = loaded;

            if (auto* cellLoc = cell->GetLocation(); cellLoc && cellLoc != houseLoc) {
                nativeMarkerMask |= InspectLocationSpecialRefsMask(cellLoc);
            }

            if (!cell->IsInteriorCell()) {
                if (IsCustomExteriorWorldspace(cell->GetRuntimeData().worldSpace)) {
                    detectedExterior = State::HouseExteriorKind::CustomWorldspace;
                }
            }

            cell->ForEachReference([&](RE::TESObjectREFR* ref) {
                if (IsRefExcludedFromScan(ref)) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }

                if (auto* lrt = ref->extraList.GetByType<RE::ExtraLocationRefType>()) {
                    nativeMarkerMask |= MapRefTypeToChildMarkerBit(lrt->locRefType, fc);
                }

                // Check exterior exit doors for yard / custom worldspace / city residence classification
                if (auto* teleport = ref->extraList.GetByType<RE::ExtraTeleport>();
                    teleport && teleport->teleportData) {
                    if (auto linked = std::as_const(teleport->teleportData->linkedDoor).get()) {
                        if (auto* destCell = linked->GetParentCell(); destCell && !destCell->IsInteriorCell()) {
                            auto* destWs = destCell->GetRuntimeData().worldSpace;
                            auto* destLoc = destCell->GetLocation();
                            if (IsCustomExteriorWorldspace(destWs)) {
                                detectedExterior = State::HouseExteriorKind::CustomWorldspace;
                            } else if (destLoc &&
                                       ((houseLoc && IsLocationInSubtree(destLoc, houseLoc)) ||
                                        (kwHomestead && destLoc->HasKeyword(kwHomestead)) ||
                                        (kwPlayerHouse && destLoc->HasKeyword(kwPlayerHouse)))) {
                                if (detectedExterior != State::HouseExteriorKind::CustomWorldspace) {
                                    detectedExterior = State::HouseExteriorKind::PrivateHomesteadYard;
                                }
                            } else if (destLoc && IsSettlementLocation(destLoc, fc)) {
                                if (detectedExterior == State::HouseExteriorKind::None) {
                                    detectedExterior = State::HouseExteriorKind::CityResidence;
                                }
                            }
                        }
                    }
                }

                auto* base = ref->GetBaseObject();
                if (!base) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }

                if (base->formType == RE::FormType::Furniture) {
                    if (auto* furn = base->As<RE::TESFurniture>()) {
                        const bool canSleep = (furn->furnFlags.underlying() & kFurnitureCanSleepMask) != 0u;
                        if (canSleep) {
                            const bool isChild = (furn->GetFormFlags() & RE::TESFurniture::RecordFlags::kChildCanUse) != 0u;
                            if (isChild) {
                                ++ci.childBeds;
                                ++liveChildBeds;
                            } else if (IsDoubleBed(furn)) {
                                ++ci.adultDoubleBeds;
                                ++liveDoubleBeds;
                            } else {
                                ++ci.adultSingleBeds;
                                ++liveSingleBeds;
                            }
                        }
                        liveAmenities |= ClassifyFurnitureAmenities(furn);
                    }
                } else if (base->formType == RE::FormType::Activator) {
                    if (auto* acti = base->As<RE::TESObjectACTI>(); IsShrineActivator(acti)) {
                        liveAmenities |= State::HouseAmenityMask::kShrine;
                    }
                }

                return RE::BSContainer::ForEachResult::kContinue;
            });

            report.cells.push_back(std::move(ci));
        }

        // Build effective capability snapshot: prefer live loaded scan, merge with cached scan when unloaded
        State::HouseCapabilityCache caps{};
        if (meta && meta->cachedScan.scanned) {
            caps = meta->cachedScan;
        }
        caps.nativeChildMarkerMask |= nativeMarkerMask;
        caps.discoveredCellCount = static_cast<std::uint16_t>(
            std::max<std::size_t>(houseCells.size(), caps.discoveredCellCount));
        if (detectedExterior != State::HouseExteriorKind::None) {
            caps.exteriorKind = detectedExterior;
        }

        if (anyCellLoaded) {
            caps.scanned = true;
            // If all cells are loaded, live counts are authoritative; if partial, preserve max so unloaded wing beds aren't zeroed
            const bool allLoaded = !report.cells.empty() &&
                                   std::all_of(report.cells.begin(), report.cells.end(),
                                               [](const InspectedCellInfo& c) { return c.isLoaded; });
            if (allLoaded) {
                caps.adultDoubleBeds = liveDoubleBeds;
                caps.adultSingleBeds = liveSingleBeds;
                caps.childBeds = liveChildBeds;
                caps.amenityMask = liveAmenities;
            } else {
                caps.adultDoubleBeds = std::max(caps.adultDoubleBeds, liveDoubleBeds);
                caps.adultSingleBeds = std::max(caps.adultSingleBeds, liveSingleBeds);
                caps.childBeds = std::max(caps.childBeds, liveChildBeds);
                caps.amenityMask |= liveAmenities;
            }
        }

        // City context
        report.cityContext = ResolveCityContextForHouse(houseId);
        if (report.cityContext.isInCityOrTown && caps.exteriorKind == State::HouseExteriorKind::None) {
            caps.exteriorKind = State::HouseExteriorKind::CityResidence;
        }

        report.capabilities = caps;
        report.spouseShops = ResolveHouseSpouseShops(houseId, snap);

        std::unordered_set<std::string> seenShops;
        for (const auto& sp : report.spouseShops) {
            for (const auto& st : sp.shopTypes) {
                if (seenShops.insert(st).second) {
                    report.combinedShopTypes.push_back(st);
                }
            }
        }
        std::sort(report.combinedShopTypes.begin(), report.combinedShopTypes.end());

        return report;
    }

    bool PropertyInspector::ScanAndCacheHouse(RE::FormID houseId) {
        if (houseId == 0) {
            return false;
        }
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->household || !snap->household->FindHouse(State::HouseId{ houseId })) {
            return false;
        }
        const auto report = InspectHouse(houseId, *snap);
        State::CellId anchorCell{};
        for (const auto& c : report.cells) {
            if (c.isAnchor && c.cellId != 0) {
                anchorCell = State::CellId{ c.cellId };
                break;
            }
        }

        return State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            return Domain::Household::ApplyUpdateHouseCapabilityCache(
                ws, State::HouseId{ houseId }, report.capabilities, anchorCell);
        });
    }

    void PropertyInspector::OnCellFullyLoaded(RE::FormID cellId) {
        if (cellId == 0) {
            return;
        }
        auto* cell = RE::TESForm::LookupByID<RE::TESObjectCELL>(cellId);
        if (!cell) {
            return;
        }
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->household || snap->household->AllHouses().empty()) {
            return;
        }
        const RE::FormID matchedHouseId = FindRegisteredHouseForCellOrLocation(cell, cell->GetLocation(), *snap);
        if (matchedHouseId != 0) {
            (void)ScanAndCacheHouse(matchedHouseId);
            MARAS_LOG_DEBUG("PropertyInspector::OnCellFullyLoaded: refreshed cached capabilities for house {:08X} from cell {:08X}",
                            matchedHouseId, cellId);
        }
    }

    PlayerLocationContext PropertyInspector::InspectPlayerCurrentLocation(
        const State::WorldStateSnapshot& snap) const {
        PlayerLocationContext ctx{};
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            ctx.blockReason = "no_player";
            return ctx;
        }
        auto* cell = player->GetParentCell();
        if (!cell) {
            ctx.blockReason = "no_cell";
            return ctx;
        }
        auto* loc = player->GetCurrentLocation();
        if (!loc) {
            loc = cell->GetLocation();
        }

        ctx.currentCellId = cell->GetFormID();
        ctx.currentCellName = GetBestFormName(cell);
        if (loc) {
            ctx.currentLocationId = loc->GetFormID();
            ctx.currentLocationName = GetBestFormName(loc);
        }
        ctx.isInterior = cell->IsInteriorCell();
        if (auto* ws = cell->GetRuntimeData().worldSpace) {
            ctx.currentWorldspaceId = ws->GetFormID();
            ctx.currentWorldspaceName = GetBestFormName(ws);
            ctx.isCustomWorldspace = IsCustomExteriorWorldspace(ws);
            ctx.isTamrielExterior = !ctx.isInterior && !ctx.isCustomWorldspace;
        } else {
            ctx.isTamrielExterior = !ctx.isInterior;
        }

        ctx.existingRegisteredHouseId = FindRegisteredHouseForCellOrLocation(cell, loc, snap);
        if (ctx.existingRegisteredHouseId != 0) {
            ctx.existingRegisteredHouseName = HouseholdEngineOps::GetHouseName(ctx.existingRegisteredHouseId);
        }

        if (ctx.isInterior || ctx.isCustomWorldspace) {
            ctx.canRegisterHere = true;
            ctx.wouldBeCellKeyed = (loc == nullptr || IsBroadPublicOrCivicLocation(loc));
            if (ctx.isInterior) {
                ctx.previewConnectedCells = static_cast<std::uint16_t>(
                    CollectDoorConnectedInteriorCells(cell).size());
            } else {
                ctx.previewConnectedCells = 1u;
            }
        } else {
            ctx.canRegisterHere = false;
            ctx.blockReason = "tamriel_exterior";
        }
        return ctx;
    }

    std::vector<HouseSpouseShopInfo> PropertyInspector::ResolveHouseSpouseShops(
        RE::FormID houseId,
        const State::WorldStateSnapshot& snap) const {
        std::vector<HouseSpouseShopInfo> out;
        if (houseId == 0 || !snap.household) {
            return out;
        }
        const auto* house = snap.household->FindHouse(State::HouseId{ houseId });
        if (!house) {
            return out;
        }

        auto& fc = FormCache::GetSingleton();
        struct ShopMapping {
            const char* key;
            RE::TESFaction* skyrimFaction;
            RE::TESFaction* housedFaction;
        };
        const std::array<ShopMapping, 8> mappings{{
            { "apothecary", fc.GetApothecaryFaction(), fc.GetApothecaryMerchantHousedFaction() },
            { "blacksmith", fc.GetBlacksmithFaction(), fc.GetBlacksmithMerchantHousedFaction() },
            { "fletcher", fc.GetFletcherFaction(), fc.GetFletcherMerchantHousedFaction() },
            { "hunter", fc.GetHunterFaction(), fc.GetHunterMerchantHousedFaction() },
            { "innkeeper", fc.GetInnKeeperFaction(), fc.GetInnkeeperMerchantHousedFaction() },
            { "jeweler", fc.GetJewelerFaction(), fc.GetJewelerMerchantHousedFaction() },
            { "spells", fc.GetSpellFaction(), fc.GetSpellsMerchantHousedFaction() },
            { "tailor", fc.GetTailorFaction(), fc.GetTailorMerchantHousedFaction() }
        }};

        for (const std::uint32_t tid : house->tenantOrder) {
            if (tid == 0 || tid == kPlayerFormID || Foundation::IsSyntheticChildRawId(tid)) {
                continue;
            }
            if (snap.lineage) {
                if (const auto* childRec = snap.lineage->FindChild(State::ChildId{ tid });
                    childRec && childRec->stage != Foundation::ChildStage::Adult) {
                    continue;
                }
            }

            RE::Actor* actor = RE::TESForm::LookupByID<RE::Actor>(tid);
            RE::TESNPC* base = actor ? actor->GetActorBase() : ActorSvc::GetActorBase(tid);

            HouseSpouseShopInfo info{};
            info.spouseId = tid;
            info.spouseName = ActorSvc::GetName(tid);

            for (const auto& m : mappings) {
                if (IsActorOrBaseInFaction(actor, base, m.housedFaction) ||
                    IsActorOrBaseInFaction(actor, base, m.skyrimFaction)) {
                    info.shopTypes.emplace_back(m.key);
                }
            }
            if (info.shopTypes.empty()) {
                info.shopTypes.emplace_back("general");
            }
            out.push_back(std::move(info));
        }

        return out;
    }

    bool PropertyInspector::ApplyCustomPlayerHouseKeyword(RE::FormID locationId) {
        if (locationId == 0) {
            return false;
        }
        auto* loc = RE::TESForm::LookupByID<RE::BGSLocation>(locationId);
        if (!loc || IsBroadPublicOrCivicLocation(loc)) {
            return false;
        }
        auto* kw = FormCache::GetSingleton().GetLocTypePlayerHouseKeyword();
        if (!kw) {
            return false;
        }
        if (!loc->HasKeyword(kw)) {
            (void)loc->AddKeyword(kw);
            MARAS_LOG_INFO("PropertyInspector: injected LocTypePlayerHouse keyword onto custom location {:08X} ('{}')",
                           locationId, GetBestFormName(loc));
            return true;
        }
        return true;
    }

    bool PropertyInspector::RemoveCustomPlayerHouseKeyword(RE::FormID locationId) {
        if (locationId == 0) {
            return false;
        }
        auto* loc = RE::TESForm::LookupByID<RE::BGSLocation>(locationId);
        auto* kw = FormCache::GetSingleton().GetLocTypePlayerHouseKeyword();
        if (!loc || !kw) {
            return false;
        }
        if (loc->HasKeyword(kw)) {
            (void)loc->RemoveKeyword(kw);
            MARAS_LOG_INFO("PropertyInspector: removed runtime LocTypePlayerHouse keyword from location {:08X} ('{}')",
                           locationId, GetBestFormName(loc));
            return true;
        }
        return false;
    }

    RE::TESObjectREFR* PropertyInspector::FindNearestPlayerContainer(float maxDistance) const {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return nullptr;
        }
        auto* cell = player->GetParentCell();
        if (!cell) {
            return nullptr;
        }

        const auto playerPos = player->GetPosition();
        const float maxDistSq = maxDistance * maxDistance;
        RE::TESObjectREFR* bestRef = nullptr;
        float bestDistSq = maxDistSq;

        cell->ForEachReference([&](RE::TESObjectREFR* ref) {
            if (!ref || ref->IsDeleted() || ref->IsDisabled()) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            auto* base = ref->GetBaseObject();
            if (!base || base->formType != RE::FormType::Container) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            auto* cont = base->As<RE::TESObjectCONT>();
            if (!cont) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            // Skip respawning containers so child gifts/items aren't wiped by cell reset
            if (cont->data.flags.any(RE::CONT_DATA::Flag::kRespawn)) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            const float distSq = ref->GetPosition().GetSquaredDistance(playerPos);
            if (distSq < bestDistSq) {
                bestDistSq = distSq;
                bestRef = ref;
            }
            return RE::BSContainer::ForEachResult::kContinue;
        });

        return bestRef;
    }

}  // namespace MARAS::Engine
