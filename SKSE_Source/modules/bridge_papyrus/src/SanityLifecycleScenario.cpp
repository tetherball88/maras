#include "maras/bridge_papyrus/SanityLifecycleScenario.h"

#include "RE/Skyrim.h"

#include "maras/app/AgencyWorkflowCoordinator.h"
#include "maras/app/AppContext.h"
#include "maras/app/AppLifecycleCoordinator.h"
#include "maras/app/LineageUseCases.h"
#include "maras/app/RelationshipUseCases.h"
#include "maras/engine/EngineEventHooks.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldStore.h"

#include <algorithm>
#include <mutex>

namespace MARAS::PapyrusInterface {

    namespace {

        // Deterministic vanilla Skyrim.esm actors used for S6 lifecycle regression checks
        constexpr RE::FormID kCarlottaRefId = 0x0001A675u;  // CarlottaValentinaREF (single mother of Mila)
        constexpr RE::FormID kMilaRefId = 0x0001A676u;      // MilaValentinaREF
        constexpr RE::FormID kAmrenRefId = 0x0001A66Au;     // AmrenREF (father of Braith, married to Saffir)
        constexpr RE::FormID kSaffirRefId = 0x0001A66Cu;    // SaffirREF (mother of Braith, married to Amren)
        constexpr RE::FormID kBraithRefId = 0x0001A66Bu;    // BraithREF
        constexpr RE::FormID kMikaelRefId = 0x0001A671u;    // Mikael (Engaged -> Married auto-marriage check)
        constexpr RE::FormID kYsoldaRefId = 0x0001A69Au;    // Ysolda (Engaged -> Married auto-marriage check)

        class ScopedMemoryMute {
        public:
            ScopedMemoryMute() { App::GetSkyrimNetGateway().PushSuppressMemories(); }
            ~ScopedMemoryMute() { App::GetSkyrimNetGateway().PopSuppressMemories(); }

            ScopedMemoryMute(const ScopedMemoryMute&) = delete;
            ScopedMemoryMute& operator=(const ScopedMemoryMute&) = delete;
        };

        struct SavedS6Settings {
            bool matchmakingEnabled{ true };
            int matchmakingIntervalDays{ 3 };
            bool simulateNoSkyrimNet{ false };
            bool initialRelationshipScanDone{ false };
            bool revealSecretsInUI{ false };
            float lastMatchmakingDay{ -1.0f };
        };

        class ScopedS6Restore {
        public:
            explicit ScopedS6Restore(SavedS6Settings saved) noexcept : saved_(saved) {}

            ~ScopedS6Restore() {
                App::AppLifecycleCoordinator::GetSingleton().ResetPendingDailyAgency();
                auto& rel = App::RelationshipUseCases::GetSingleton();
                (void)rel.UnregisterNPC(kMikaelRefId);
                (void)rel.UnregisterNPC(kYsoldaRefId);

                State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                    auto& settings = ws.settings.Write();
                    settings.matchmakingEnabled = saved_.matchmakingEnabled;
                    settings.matchmakingIntervalDays = saved_.matchmakingIntervalDays;
                    settings.simulateNoSkyrimNet = saved_.simulateNoSkyrimNet;
                    settings.initialRelationshipScanDone = saved_.initialRelationshipScanDone;
                    settings.revealSecretsInUI = saved_.revealSecretsInUI;
                    ws.cooldowns.Write().lastMatchmakingDay = saved_.lastMatchmakingDay;
                });
            }

            ScopedS6Restore(const ScopedS6Restore&) = delete;
            ScopedS6Restore& operator=(const ScopedS6Restore&) = delete;

        private:
            SavedS6Settings saved_;
        };

        [[nodiscard]] float GetSimDayForAutoMarriage() noexcept {
            float currentDay = 10.0f;
            if (auto* cal = RE::Calendar::GetSingleton()) {
                const float d = cal->GetDaysPassed();
                if (d >= 0.0f) {
                    currentDay = d;
                }
            }
            // Guarantee simDay - 6.0f >= 4.0f (>= 0.0f) even on a fresh Day 0/1 save so
            // CollectAutoMarriageCandidates treats the timestamp as matured rather than missing.
            return std::max(currentDay, 10.0f);
        }

    }  // namespace

    Scenario6Result RunScenario6LifecycleChecks() {
        Scenario6Result result{};
        std::lock_guard<MARAS::PapyrusDomainMutex> lock(MARAS::GetPapyrusMutex());
        ScopedMemoryMute muteMemories;

        const auto initSnap = State::WorldStore::GetSingleton().Snapshot();
        SavedS6Settings saved{};
        if (initSnap && initSnap->settings) {
            saved.matchmakingEnabled = initSnap->settings->matchmakingEnabled;
            saved.matchmakingIntervalDays = initSnap->settings->matchmakingIntervalDays;
            saved.simulateNoSkyrimNet = initSnap->settings->simulateNoSkyrimNet;
            saved.initialRelationshipScanDone = initSnap->settings->initialRelationshipScanDone;
            saved.revealSecretsInUI = initSnap->settings->revealSecretsInUI;
        }
        if (initSnap && initSnap->cooldowns) {
            saved.lastMatchmakingDay = initSnap->cooldowns->lastMatchmakingDay;
        }
        ScopedS6Restore restoreOnExit(saved);

        auto& rel = App::RelationshipUseCases::GetSingleton();
        auto& lineage = App::LineageUseCases::GetSingleton();
        auto& agency = App::AgencyWorkflowCoordinator::GetSingleton();
        auto& ui = App::GetUiBridgeGateway();
        const float simDay = GetSimDayForAutoMarriage();

        // 1. Clear baseline vanilla family records & test pair so scan/auto-marriage must populate them fresh
        (void)lineage.RemoveChild(kMilaRefId);
        (void)lineage.RemoveChild(kBraithRefId);
        (void)rel.UnregisterNPC(kCarlottaRefId);
        (void)rel.UnregisterNPC(kAmrenRefId);
        (void)rel.UnregisterNPC(kSaffirRefId);
        (void)rel.UnregisterNPC(kMikaelRefId);
        (void)rel.UnregisterNPC(kYsoldaRefId);

        // Prepare backdated Engaged NPC couple (Mikael <-> Ysolda, engaged 6 days ago -> exceeds 5-day threshold)
        (void)rel.RegisterCandidate(kMikaelRefId);
        (void)rel.RegisterCandidate(kYsoldaRefId);
        (void)rel.PromoteToEngaged(kMikaelRefId, kYsoldaRefId, /*sendEvent=*/false);
        State::WorldStore::GetSingleton().Modify([simDay](State::WorldState& ws) {
            auto& edge = ws.relationships.Write().GetOrCreateEdge(
                State::ActorId{ kMikaelRefId }, State::ActorId{ kYsoldaRefId });
            bool updatedEngaged = false;
            for (auto it = edge.statusHistory.rbegin(); it != edge.statusHistory.rend(); ++it) {
                if (it->toStatus == Foundation::RelationshipStatus::Engaged) {
                    it->timestamp = simDay - 6.0f;
                    updatedEngaged = true;
                    break;
                }
            }
            if (!updatedEngaged) {
                using HistoryEntry = std::decay_t<decltype(edge.statusHistory)>::value_type;
                HistoryEntry entry{};
                entry.fromStatus = Foundation::RelationshipStatus::Candidate;
                entry.toStatus = Foundation::RelationshipStatus::Engaged;
                entry.timestamp = simDay - 6.0f;
                entry.initiator = State::ActorId{ kMikaelRefId };
                edge.statusHistory.push_back(entry);
            }

            // Configure pre-scan startup state for Matchmaking Startup Gate check #1
            auto& settings = ws.settings.Write();
            settings.matchmakingEnabled = true;
            settings.matchmakingIntervalDays = 3;
            settings.simulateNoSkyrimNet = true;
            settings.revealSecretsInUI = false;
            settings.initialRelationshipScanDone = false;
            ws.cooldowns.Write().lastMatchmakingDay = -1.0f;
        });

        // 2. Exercise Matchmaking Startup Gate #1 (must NOT fire while initialRelationshipScanDone == false)
        agency.TryScheduledMatchmaking(simDay);
        result.gateDumpPath = ui.DumpStoredData("s6_matchmaking_gate");

        // 3. Exercise real Vanilla Parent-Child Scan Import (suppressing audit modal for modded load orders)
        rel.ScanExistingRelationships(/*isNewGame=*/true, /*suppressAuditModal=*/true);

        // Seed post-scan matchmaking baseline 1 day before simDay (interval == 3 -> 1.0 < 3.0 must stay gated)
        // so any regression that fires matchmaking on simDay visibly jumps lastMatchmakingDay from simDay-1 to simDay.
        const float seededMatchmakingDay = simDay - 1.0f;
        State::WorldStore::GetSingleton().Modify([seededMatchmakingDay](State::WorldState& ws) {
            ws.settings.Write().initialRelationshipScanDone = true;
            ws.cooldowns.Write().lastMatchmakingDay = seededMatchmakingDay;
        });

        // 4. Exercise real EngineEventHooks::OnPollingDayChanged + staggered OnPollingFastTick:
        //    - Must auto-marry backdated Engaged pair (Mikael <-> Ysolda) via ProcessPollingAutoMarriageTick
        //    - Must NOT fire scheduled matchmaking while elapsed < matchmakingIntervalDays (lastMatchmakingDay stays simDay - 1)
        if (auto* hooks = Engine::GetEngineEventHooks()) {
            hooks->OnPollingDayChanged(simDay);
            hooks->OnPollingFastTick(0.0f);
        } else {
            MARAS_LOG_ERROR("[SanityScenario6] Engine::GetEngineEventHooks() is null");
        }
        App::AppLifecycleCoordinator::GetSingleton().ResetPendingDailyAgency();

        result.lifecycleDumpPath = ui.DumpStoredData("s6_lifecycle");
        result.ok = (!result.gateDumpPath.empty() && !result.lifecycleDumpPath.empty());

        MARAS_LOG_INFO(
            "[SanityScenario6] Completed S6 lifecycle checks (simDay={:.2f}, gateDump='{}', lifecycleDump='{}')",
            simDay,
            result.gateDumpPath,
            result.lifecycleDumpPath);
        return result;
    }

}  // namespace MARAS::PapyrusInterface
