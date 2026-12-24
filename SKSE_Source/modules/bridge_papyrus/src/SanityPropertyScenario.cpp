#include "maras/bridge_papyrus/SanityPropertyScenario.h"

#include "RE/Skyrim.h"

#include "maras/app/AppContext.h"
#include "maras/app/HouseholdUseCases.h"
#include "maras/app/PropertyCoordinator.h"
#include "maras/app/RelationshipUseCases.h"
#include "maras/app/SpouseOutingCoordinator.h"
#include "maras/domain/household/PropertyRules.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/PackageReconciler.h"
#include "maras/engine/PropertyInspector.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldStore.h"

#include <algorithm>
#include <mutex>

namespace MARAS::PapyrusInterface {

    namespace {

        // Deterministic vanilla Skyrim.esm records for S7 Property Management checks
        constexpr RE::FormID kBreezehomeLocId = 0x0001F86Fu;     // WhiterunBreezehomeLocation
        constexpr RE::FormID kBreezehomeMarkerId = 0x0001F88Eu;  // WhiterunBreezehomeCenterMarker
        constexpr RE::FormID kHoneysideLocId = 0x0005E0FDu;      // RiftenHoneysideLocation
        constexpr RE::FormID kCustomHouseCellId = 0x0001605Eu;   // WhiterunBanneredMare (cell-keyed custom house test)
        constexpr RE::FormID kExtraLinkedCellId = 0x000165ACu;   // WhiterunYsoldasHouse (extra cell link test)
        constexpr RE::FormID kArcadiaRefId = 0x0001A66Du;        // ArcadiaREF (native Whiterun apothecary merchant)
        constexpr RE::FormID kYsoldaRefId = 0x0001A69Au;         // YsoldaREF (Whiterun resident, StayAtHome outing test)

        class ScopedMemoryMute {
        public:
            ScopedMemoryMute() { App::GetSkyrimNetGateway().PushSuppressMemories(); }
            ~ScopedMemoryMute() { App::GetSkyrimNetGateway().PopSuppressMemories(); }

            ScopedMemoryMute(const ScopedMemoryMute&) = delete;
            ScopedMemoryMute& operator=(const ScopedMemoryMute&) = delete;
        };

        struct SavedS7State {
            bool enablePlayerPolygamy{ false };
            bool simulateNoSkyrimNet{ false };
            bool revealSecretsInUI{ false };
            bool hadHoneysideBefore{ false };
            bool hadCustomHouseBefore{ false };
            bool startedSandboxQuest{ false };
        };

        class ScopedS7Restore {
        public:
            explicit ScopedS7Restore(SavedS7State saved) noexcept : saved_(saved) {}

            ~ScopedS7Restore() {
                auto& outings = App::SpouseOutingCoordinator::GetSingleton();
                outings.CancelOutingForActor(kYsoldaRefId);
                outings.CancelOutingForActor(kArcadiaRefId);
                outings.Revert();

                if (saved_.startedSandboxQuest) {
                    if (auto* quest = FormCache::GetSingleton().GetChildrenSandboxQuest();
                        quest && quest->IsRunning()) {
                        quest->Stop();
                    }
                }

                auto& hh = App::HouseholdUseCases::GetSingleton();
                (void)hh.RemoveTenantFromPlayerHouse(kArcadiaRefId);
                (void)hh.RemoveTenantFromPlayerHouse(kYsoldaRefId);

                auto& rel = App::RelationshipUseCases::GetSingleton();
                (void)rel.UnregisterNPC(kArcadiaRefId);
                (void)rel.UnregisterNPC(kYsoldaRefId);

                auto& props = App::PropertyCoordinator::GetSingleton();
                if (!saved_.hadCustomHouseBefore) {
                    (void)props.UnregisterHouse(kCustomHouseCellId);
                }
                if (!saved_.hadHoneysideBefore) {
                    (void)props.UnregisterHouse(kHoneysideLocId);
                }

                State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                    auto& settings = ws.settings.Write();
                    settings.enablePlayerPolygamy = saved_.enablePlayerPolygamy;
                    settings.simulateNoSkyrimNet = saved_.simulateNoSkyrimNet;
                    settings.revealSecretsInUI = saved_.revealSecretsInUI;
                });
            }

            void MarkStartedSandboxQuest() noexcept { saved_.startedSandboxQuest = true; }

            ScopedS7Restore(const ScopedS7Restore&) = delete;
            ScopedS7Restore& operator=(const ScopedS7Restore&) = delete;

        private:
            SavedS7State saved_;
        };

        void EnsurePlayerMarriedForS7(RE::FormID npcId) {
            auto& rel = App::RelationshipUseCases::GetSingleton();
            (void)rel.UnregisterNPC(npcId);
            (void)rel.RegisterCandidate(npcId);
            (void)rel.PromoteToMarried(npcId, Foundation::kPlayerRefRawId, /*sendEvent=*/false);
        }

        [[nodiscard]] RE::FormID FindFallbackNonRespawningContainerInPlayerCell() {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* cell = player ? player->GetParentCell() : nullptr;
            if (!cell) {
                return 0;
            }
            RE::FormID foundId = 0;
            cell->ForEachReference([&](RE::TESObjectREFR* ref) {
                if (!ref || ref->IsDeleted() || ref->IsDisabled()) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                auto* base = ref->GetBaseObject();
                auto* cont = base ? base->As<RE::TESObjectCONT>() : nullptr;
                if (!cont || cont->data.flags.any(RE::CONT_DATA::Flag::kRespawn)) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                foundId = ref->GetFormID();
                return RE::BSContainer::ForEachResult::kStop;
            });
            return foundId;
        }

        [[nodiscard]] float GetSimDayForOuting() noexcept {
            float currentDay = 12.0f;
            if (auto* cal = RE::Calendar::GetSingleton()) {
                const float d = cal->GetDaysPassed();
                if (d >= 0.0f) {
                    currentDay = d;
                }
            }
            return std::max(currentDay, 12.0f);
        }

        [[nodiscard]] RE::FormID ResolveHoneysideMarkerId() {
            if (auto* loc = RE::TESForm::LookupByID<RE::BGSLocation>(kHoneysideLocId);
                loc && loc->worldLocMarker) {
                if (auto ref = std::as_const(loc->worldLocMarker).get(); ref && !ref->IsDeleted()) {
                    return ref->GetFormID();
                }
            }
            return kBreezehomeMarkerId;
        }

    }  // namespace

    Scenario7Result RunScenario7PropertyChecks() {
        Scenario7Result result{};
        std::lock_guard<MARAS::PapyrusDomainMutex> lock(MARAS::GetPapyrusMutex());
        ScopedMemoryMute muteMemories;

        const auto initSnap = State::WorldStore::GetSingleton().Snapshot();
        SavedS7State saved{};
        if (initSnap && initSnap->settings) {
            saved.enablePlayerPolygamy = initSnap->settings->enablePlayerPolygamy;
            saved.simulateNoSkyrimNet = initSnap->settings->simulateNoSkyrimNet;
            saved.revealSecretsInUI = initSnap->settings->revealSecretsInUI;
        }
        if (initSnap && initSnap->household) {
            saved.hadHoneysideBefore = (initSnap->household->FindHouse(State::HouseId{ kHoneysideLocId }) != nullptr);
            saved.hadCustomHouseBefore = (initSnap->household->FindHouse(State::HouseId{ kCustomHouseCellId }) != nullptr);
        }
        ScopedS7Restore restoreOnExit(saved);

        State::WorldStore::GetSingleton().Modify([](State::WorldState& ws) {
            auto& settings = ws.settings.Write();
            settings.enablePlayerPolygamy = true;
            settings.simulateNoSkyrimNet = true;
            settings.revealSecretsInUI = false;
        });

        auto& hh = App::HouseholdUseCases::GetSingleton();
        auto& props = App::PropertyCoordinator::GetSingleton();
        auto& inspector = Engine::PropertyInspector::GetSingleton();
        auto& outings = App::SpouseOutingCoordinator::GetSingleton();
        auto& ui = App::GetUiBridgeGateway();
        auto& fc = FormCache::GetSingleton();

        // 1. Register & inspect Breezehome (0001F86F)
        (void)hh.RegisterPlayerHouseCell(kBreezehomeLocId, kBreezehomeMarkerId);
        (void)inspector.ScanAndCacheHouse(kBreezehomeLocId);

        // 2. Register a cell-keyed custom house (WhiterunBanneredMare 0001605E), rename, link extra cell,
        //    drop custom child markers, bind ChildChest, and backfill TTM_ChildrenSandbox aliases.
        if (saved.hadCustomHouseBefore) {
            (void)props.UnregisterHouse(kCustomHouseCellId);
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* markerStatic = fc.GetHomeSandboxMarkerStatic();
        RE::FormID customHouseMarkerId = kBreezehomeMarkerId;
        if (player && markerStatic) {
            if (auto placed = player->PlaceObjectAtMe(markerStatic, true)) {
                customHouseMarkerId = placed->GetFormID();
            }
        }
        (void)State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            return Domain::Household::ApplyRegisterCustomHouse(
                ws,
                State::HouseId{ kCustomHouseCellId },
                State::RefId{ customHouseMarkerId },
                State::CellId{ kCustomHouseCellId },
                /*isCellKeyed=*/true,
                "Sanity Custom Manor");
        });
        (void)props.RenameHouse(kCustomHouseCellId, "Sanity Custom Lodge");
        (void)State::WorldStore::GetSingleton().Modify([](State::WorldState& ws) {
            return Domain::Household::ApplyLinkExtraCell(
                ws,
                State::HouseId{ kCustomHouseCellId },
                State::CellId{ kExtraLinkedCellId });
        });
        (void)props.DropCustomChildMarker(kCustomHouseCellId, Foundation::ChildMarkerSlot::SandboxHome);
        (void)props.DropCustomChildMarker(kCustomHouseCellId, Foundation::ChildMarkerSlot::DollMarker);

        const auto chestRes = props.BindNearestChildChest(kCustomHouseCellId);
        if (!chestRes.success) {
            if (const RE::FormID fallbackChestId = FindFallbackNonRespawningContainerInPlayerCell();
                fallbackChestId != 0) {
                (void)State::WorldStore::GetSingleton().Modify([fallbackChestId](State::WorldState& ws) {
                    return Domain::Household::ApplySetCustomChildMarker(
                        ws,
                        State::HouseId{ kCustomHouseCellId },
                        Foundation::ChildMarkerSlot::ChildChest,
                        State::RefId{ fallbackChestId });
                });
            }
        }

        if (auto* sandboxQuest = fc.GetChildrenSandboxQuest()) {
            if (!sandboxQuest->IsRunning()) {
                (void)sandboxQuest->Start();
                if (sandboxQuest->IsRunning()) {
                    restoreOnExit.MarkStartedSandboxQuest();
                }
            }
            if (sandboxQuest->IsRunning()) {
                (void)props.FillCustomHouseSandboxAliases(sandboxQuest, kCustomHouseCellId);
            }
        }

        // 3. Marry & house Arcadia (native Whiterun merchant -> CommuteOffWork) and Ysolda (StayAtHome -> City Outing)
        EnsurePlayerMarriedForS7(kArcadiaRefId);
        EnsurePlayerMarriedForS7(kYsoldaRefId);
        (void)props.AssignTenantOrFamilyToHouse(
            kArcadiaRefId, kBreezehomeLocId, Foundation::TenantScheduleMode::CommuteOffWork);
        (void)props.AssignTenantOrFamilyToHouse(
            kYsoldaRefId, kBreezehomeLocId, Foundation::TenantScheduleMode::StayAtHome);

        // 4. Trigger midday city outing roll until Ysolda starts an outing (0xDD5 LinkedRef + 0xDD6 package)
        outings.Revert();
        const float simDay = GetSimDayForOuting();
        for (int attempt = 0; attempt < 40; ++attempt) {
            outings.OnHourChanged(13.0f, simDay);
            if (PackageReconciler::GetSingleton().GetActorCityOutingMarker(kYsoldaRefId) != 0) {
                break;
            }
        }

        result.activeDumpPath = ui.DumpStoredData("s7_active");

        // 5. Cross-house relocation (Breezehome -> Honeyside) must reset Arcadia CommuteOffWork -> StayAtHome,
        //    evening cutoff (>= 19:00) must end Ysolda's outing & clear 0xDD5 LinkedRef, and custom house must clean up.
        (void)hh.RegisterPlayerHouseCell(kHoneysideLocId, ResolveHoneysideMarkerId());
        (void)hh.RelocateFamilyUnit(kArcadiaRefId, kHoneysideLocId, /*moveParents=*/true);

        outings.OnHourChanged(20.0f, simDay);

        (void)props.UnlinkCellFromHouse(kCustomHouseCellId, kExtraLinkedCellId);
        (void)props.ClearCustomChildMarker(kCustomHouseCellId, Foundation::ChildMarkerSlot::SandboxHome);
        (void)props.ClearCustomChildMarker(kCustomHouseCellId, Foundation::ChildMarkerSlot::DollMarker);
        (void)props.UnregisterHouse(kCustomHouseCellId);

        result.cleanupDumpPath = ui.DumpStoredData("s7_cleanup");
        result.ok = (!result.activeDumpPath.empty() && !result.cleanupDumpPath.empty());

        MARAS_LOG_INFO(
            "[SanityScenario7] Completed S7 property checks (simDay={:.2f}, activeDump='{}', cleanupDump='{}')",
            simDay,
            result.activeDumpPath,
            result.cleanupDumpPath);
        return result;
    }

}  // namespace MARAS::PapyrusInterface
