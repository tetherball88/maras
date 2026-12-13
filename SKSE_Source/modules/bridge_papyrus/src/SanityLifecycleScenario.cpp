#include "maras/bridge_papyrus/SanityLifecycleScenario.h"

#include "RE/Skyrim.h"

#include "maras/app/AgencyWorkflowCoordinator.h"
#include "maras/app/AppContext.h"
#include "maras/app/AppLifecycleCoordinator.h"
#include "maras/app/FamilyLifecycleCoordinator.h"
#include "maras/app/LineageUseCases.h"
#include "maras/app/RelationshipUseCases.h"
#include "maras/engine/EngineEventHooks.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldStore.h"

#include <algorithm>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace MARAS::PapyrusInterface {

    namespace {

        // Deterministic vanilla Skyrim.esm actors used for S6 lifecycle regression checks
        constexpr RE::FormID kCarlottaRefId = 0x0001A675u;  // CarlottaValentinaREF (single mother of Mila)
        constexpr RE::FormID kMilaRefId = 0x0001A676u;      // MilaValentinaREF
        constexpr RE::FormID kAmrenRefId = 0x0001A66Au;     // AmrenREF (father of Braith, married to Saffir)
        constexpr RE::FormID kSaffirRefId = 0x0001A66Cu;    // SaffirREF (mother of Braith, married to Amren)
        constexpr RE::FormID kBraithRefId = 0x0001A66Bu;    // BraithREF
        constexpr RE::FormID kMikaelRefId = 0x0001A671u;    // Mikael (Engaged -> Married + native child check)
        constexpr RE::FormID kYsoldaRefId = 0x0001A69Au;    // Ysolda (Engaged -> Married + native child check)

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
            bool enableAutonomousFamilyLifecycle{ true };
            bool autonomousFamilyAllowPlayerPartnerSideChildren{ false };
            bool autonomousFamilyAllowTraining{ true };
            int familyLifecycleIntervalDays{ 14 };
            int maxChildrenPerNpcCouple{ 2 };
            int nativePregnancyDays{ 7 };
            int nativeInfancyDays{ 14 };
            int minChildDaysBeforeAutonomousTraining{ 14 };
            bool simulateNoSkyrimNet{ false };
            bool initialRelationshipScanDone{ false };
            bool revealSecretsInUI{ false };
            float lastMatchmakingDay{ -1.0f };
            float lastFamilyLifecycleDay{ -1.0f };
            std::unordered_map<State::ActorId, float> npcLastConceptionDay{};
            std::shared_ptr<const State::PersonalHistoryTable> personalHistory{};
        };

        class ScopedS6Restore {
        public:
            explicit ScopedS6Restore(SavedS6Settings saved) noexcept : saved_(std::move(saved)) {}

            ~ScopedS6Restore() {
                App::AppLifecycleCoordinator::GetSingleton().ResetPendingDailyAgency();
                App::FamilyLifecycleCoordinator::GetSingleton().Revert();
                if (createdChildId_ != 0) {
                    (void)App::LineageUseCases::GetSingleton().RemoveChild(createdChildId_);
                }
                auto& rel = App::RelationshipUseCases::GetSingleton();
                (void)rel.UnregisterNPC(kMikaelRefId);
                (void)rel.UnregisterNPC(kYsoldaRefId);

                State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                    auto& settings = ws.settings.Write();
                    settings.matchmakingEnabled = saved_.matchmakingEnabled;
                    settings.matchmakingIntervalDays = saved_.matchmakingIntervalDays;
                    settings.enableAutonomousFamilyLifecycle = saved_.enableAutonomousFamilyLifecycle;
                    settings.autonomousFamilyAllowPlayerPartnerSideChildren =
                        saved_.autonomousFamilyAllowPlayerPartnerSideChildren;
                    settings.autonomousFamilyAllowTraining = saved_.autonomousFamilyAllowTraining;
                    settings.familyLifecycleIntervalDays = saved_.familyLifecycleIntervalDays;
                    settings.maxChildrenPerNpcCouple = saved_.maxChildrenPerNpcCouple;
                    settings.nativePregnancyDays = saved_.nativePregnancyDays;
                    settings.nativeInfancyDays = saved_.nativeInfancyDays;
                    settings.minChildDaysBeforeAutonomousTraining = saved_.minChildDaysBeforeAutonomousTraining;
                    settings.simulateNoSkyrimNet = saved_.simulateNoSkyrimNet;
                    settings.initialRelationshipScanDone = saved_.initialRelationshipScanDone;
                    settings.revealSecretsInUI = saved_.revealSecretsInUI;

                    auto& cd = ws.cooldowns.Write();
                    cd.lastMatchmakingDay = saved_.lastMatchmakingDay;
                    cd.lastFamilyLifecycleDay = saved_.lastFamilyLifecycleDay;
                    cd.npcLastConceptionDay = saved_.npcLastConceptionDay;
                    if (saved_.personalHistory) {
                        ws.personalHistory.Write() = *saved_.personalHistory;
                    }
                });
            }

            void SetCreatedChildId(RE::FormID id) noexcept { createdChildId_ = id; }

            ScopedS6Restore(const ScopedS6Restore&) = delete;
            ScopedS6Restore& operator=(const ScopedS6Restore&) = delete;

        private:
            SavedS6Settings saved_;
            RE::FormID createdChildId_{ 0 };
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
            saved.enableAutonomousFamilyLifecycle = initSnap->settings->enableAutonomousFamilyLifecycle;
            saved.autonomousFamilyAllowPlayerPartnerSideChildren =
                initSnap->settings->autonomousFamilyAllowPlayerPartnerSideChildren;
            saved.autonomousFamilyAllowTraining = initSnap->settings->autonomousFamilyAllowTraining;
            saved.familyLifecycleIntervalDays = initSnap->settings->familyLifecycleIntervalDays;
            saved.maxChildrenPerNpcCouple = initSnap->settings->maxChildrenPerNpcCouple;
            saved.nativePregnancyDays = initSnap->settings->nativePregnancyDays;
            saved.nativeInfancyDays = initSnap->settings->nativeInfancyDays;
            saved.minChildDaysBeforeAutonomousTraining = initSnap->settings->minChildDaysBeforeAutonomousTraining;
            saved.simulateNoSkyrimNet = initSnap->settings->simulateNoSkyrimNet;
            saved.initialRelationshipScanDone = initSnap->settings->initialRelationshipScanDone;
            saved.revealSecretsInUI = initSnap->settings->revealSecretsInUI;
        }
        if (initSnap && initSnap->cooldowns) {
            saved.lastMatchmakingDay = initSnap->cooldowns->lastMatchmakingDay;
            saved.lastFamilyLifecycleDay = initSnap->cooldowns->lastFamilyLifecycleDay;
            saved.npcLastConceptionDay = initSnap->cooldowns->npcLastConceptionDay;
        }
        if (initSnap && initSnap->personalHistory) {
            saved.personalHistory = initSnap->personalHistory;
        }
        ScopedS6Restore restoreOnExit(std::move(saved));

        auto& rel = App::RelationshipUseCases::GetSingleton();
        auto& lineage = App::LineageUseCases::GetSingleton();
        auto& agency = App::AgencyWorkflowCoordinator::GetSingleton();
        auto& family = App::FamilyLifecycleCoordinator::GetSingleton();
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

            // Configure pre-scan startup state for Matchmaking & Family Lifecycle Startup Gate checks
            auto& settings = ws.settings.Write();
            settings.matchmakingEnabled = true;
            settings.matchmakingIntervalDays = 3;
            settings.enableAutonomousFamilyLifecycle = true;
            settings.familyLifecycleIntervalDays = 14;
            settings.nativePregnancyDays = 2;
            settings.nativeInfancyDays = 2;
            settings.simulateNoSkyrimNet = true;
            settings.revealSecretsInUI = false;
            settings.initialRelationshipScanDone = false;

            auto& cd = ws.cooldowns.Write();
            cd.lastMatchmakingDay = -1.0f;
            cd.lastFamilyLifecycleDay = -1.0f;
            cd.npcLastConceptionDay.clear();
        });

        // 2. Exercise Matchmaking & Family Lifecycle Startup Gates (neither may fire while initialRelationshipScanDone == false)
        agency.TryScheduledMatchmaking(simDay);
        family.TryScheduledFamilyLifecycle(simDay);
        result.gateDumpPath = ui.DumpStoredData("s6_matchmaking_gate");

        // 3. Exercise real Vanilla Parent-Child Scan Import (suppressing audit modal for modded load orders)
        rel.ScanExistingRelationships(/*isNewGame=*/true, /*suppressAuditModal=*/true);

        // Seed post-scan schedule baselines 1 day before simDay (1.0 < 3.0 & 1.0 < 14.0 -> both must stay gated)
        const float seededScheduleDay = simDay - 1.0f;
        State::WorldStore::GetSingleton().Modify([seededScheduleDay](State::WorldState& ws) {
            ws.settings.Write().initialRelationshipScanDone = true;
            auto& cd = ws.cooldowns.Write();
            cd.lastMatchmakingDay = seededScheduleDay;
            cd.lastFamilyLifecycleDay = seededScheduleDay;
        });

        // 4. Exercise real EngineEventHooks::OnPollingDayChanged + all 3 staggered OnPollingFastTick agency steps:
        //    - Auto-marries backdated Engaged pair (Mikael <-> Ysolda) via ProcessPollingAutoMarriageTick
        //    - Keeps both scheduled matchmaking (step 1) & scheduled family lifecycle (step 3) gated within interval
        auto* hooks = Engine::GetEngineEventHooks();
        if (hooks) {
            hooks->OnPollingDayChanged(simDay);
            hooks->OnPollingFastTick(0.0f);
            hooks->OnPollingFastTick(0.0f);
            hooks->OnPollingFastTick(0.0f);
        } else {
            MARAS_LOG_ERROR("[SanityScenario6] Engine::GetEngineEventHooks() is null");
        }
        App::AppLifecycleCoordinator::GetSingleton().ResetPendingDailyAgency();

        // 5. Exercise Dashboard Child Creation (CreateChildFromDashboard) + Native Auto-Aging (Unborn -> Infant -> Child)
        //    + non-SkyrimNet deterministic manual family lifecycle scan
        App::ManualChildCreationRequest childReq{};
        childReq.parentA = kYsoldaRefId;
        childReq.parentB = kMikaelRefId;
        childReq.gender = 1;
        childReq.stage = Foundation::ChildStage::Unborn;
        childReq.customName = "SanityNativeChild";
        const auto created = family.CreateChildFromDashboard(childReq);
        if (created.success && created.childId != 0) {
            restoreOnExit.SetCreatedChildId(created.childId);
            State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                if (auto* rec = ws.lineage.Write().FindChildMutable(State::ChildId{ created.childId })) {
                    rec->conceptionTimestamp = simDay;
                }
                ws.cooldowns.Write().npcLastConceptionDay[State::ActorId{ kYsoldaRefId }] = simDay;
            });

            if (hooks) {
                // +2.5 days (>= nativePregnancyDays=2): Unborn -> Infant
                hooks->OnPollingDayChanged(simDay + 2.5f);
                App::AppLifecycleCoordinator::GetSingleton().ResetPendingDailyAgency();
                // +5.0 days (>= birthTimestamp + nativeInfancyDays=2): Infant -> Child (isNativeAutoAging -> false)
                hooks->OnPollingDayChanged(simDay + 5.0f);
                App::AppLifecycleCoordinator::GetSingleton().ResetPendingDailyAgency();
            }
        } else {
            MARAS_LOG_ERROR("[SanityScenario6] CreateChildFromDashboard failed for SanityNativeChild: {}",
                            created.errorMessage);
        }

        (void)family.RunManualFamilyLifecycleScan(/*autoApply=*/false);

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
