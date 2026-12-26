#include "maras/app/AppLifecycleCoordinator.h"

#include "maras/app/AffectionEventCoordinator.h"
#include "maras/app/AgencyWorkflowCoordinator.h"
#include "maras/app/BanterSceneCoordinator.h"
#include "maras/app/FamilyLifecycleCoordinator.h"
#include "maras/app/FertilityChildNamingCoordinator.h"
#include "maras/app/FertilityLifecycleCoordinator.h"
#include "maras/app/HouseholdUseCases.h"
#include "maras/app/LineageUseCases.h"
#include "maras/app/MigrationDiagnosticsCoordinator.h"
#include "maras/app/NpcCompatibilityCoordinator.h"
#include "maras/app/OnboardingCoordinator.h"
#include "maras/app/PaternityWorkflowCoordinator.h"
#include "maras/app/PersonalHistoryRecorder.h"
#include "maras/app/PropertyCoordinator.h"
#include "maras/app/RelationshipInteractionCoordinator.h"
#include "maras/app/RelationshipUseCases.h"
#include "maras/app/SettingsCoordinator.h"
#include "maras/app/SettingsPresetService.h"
#include "maras/app/SkyrimNetActionCoordinator.h"
#include "maras/app/SpouseOutingCoordinator.h"
#include "maras/domain/household/HouseholdRules.h"
#include "maras/domain/household/TemporaryActorPersistenceRules.h"
#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/AwwwIntegrationService.h"
#include "maras/engine/BedOwnershipReconciler.h"
#include "maras/engine/BuffReconciler.h"
#include "maras/engine/ChildSpawnService.h"
#include "maras/engine/ChildVisualReconciler.h"
#include "maras/engine/DawnguardVampireSpousePatch.h"
#include "maras/engine/DeferredActorResolver.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FactionReconciler.h"
#include "maras/engine/GlobalVarReconciler.h"
#include "maras/engine/HouseholdEngineOps.h"
#include "maras/engine/PackageReconciler.h"
#include "maras/engine/PlayerChildrenEngineOps.h"
#include "maras/engine/RelationshipEngineReconciler.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/engine/TemporaryActorPersistence.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/DomainEnums.h"
#include "maras/state/WorldStore.h"

#include <unordered_set>
#include <utility>
#include <vector>

namespace MARAS::App {

    namespace {

        class ScopedSuppressionGuard {
        public:
            explicit ScopedSuppressionGuard(AppLifecycleCoordinator& owner,
                                            void (AppLifecycleCoordinator::*releaseFn)() noexcept) noexcept
                : owner_(owner), releaseFn_(releaseFn) {}
            ~ScopedSuppressionGuard() { (owner_.*releaseFn_)(); }
            ScopedSuppressionGuard(const ScopedSuppressionGuard&) = delete;
            ScopedSuppressionGuard& operator=(const ScopedSuppressionGuard&) = delete;

        private:
            AppLifecycleCoordinator& owner_;
            void (AppLifecycleCoordinator::*releaseFn_)() noexcept;
        };

    }  // namespace

    AppLifecycleCoordinator& AppLifecycleCoordinator::GetSingleton() {
        static AppLifecycleCoordinator instance;
        return instance;
    }

    void AppLifecycleCoordinator::RegisterWithEngine() noexcept {
        Engine::SetEngineEventHooks(this);
    }

    void AppLifecycleCoordinator::ReleaseCoSaveLoadSuppressions() noexcept {
        std::lock_guard lock(suppressionMutex_);
        loadProfileSuppression_.reset();
        loadMemorySuppression_.reset();
    }

    void AppLifecycleCoordinator::AbortCoSaveLoad() noexcept {
        ReleaseCoSaveLoadSuppressions();
    }

    void AppLifecycleCoordinator::ClearCoSaveLoadedFlag() noexcept {
        coSaveLoadedInEpoch_.store(false, std::memory_order_release);
    }

    void AppLifecycleCoordinator::ResetPendingDailyAgency() noexcept {
        pendingDailyAgencyStep_.store(0, std::memory_order_release);
        pendingDailyAgencyDay_.store(-1.0f, std::memory_order_relaxed);
        pendingDailyAgencyEpoch_.store(0, std::memory_order_relaxed);
    }

    // =========================================================================
    // SKSE Co-Save Lifecycle
    // =========================================================================

    void AppLifecycleCoordinator::BeginCoSaveLoad() {
        ClearCoSaveLoadedFlag();
        ResetPendingDailyAgency();
        std::lock_guard lock(suppressionMutex_);
        if (!loadMemorySuppression_.has_value()) {
            loadMemorySuppression_.emplace();
        }
        if (!loadProfileSuppression_.has_value()) {
            loadProfileSuppression_.emplace();
        }
        MARAS_LOG_DEBUG("[AppLifecycleCoordinator] BeginCoSaveLoad: active memory/profile suppression scopes acquired");
    }

    void AppLifecycleCoordinator::FinalizeCoSaveLoad(
        bool loadedAny,
        const State::CoSaveLoadReport& report) {
        ScopedSuppressionGuard releaseOnExit(*this, &AppLifecycleCoordinator::ReleaseCoSaveLoadSuppressions);

        BanterSceneCoordinator::GetSingleton().CleanupRetiredSceneMarkers(report.retiredSceneMarkers);
        MigrationDiagnosticsCoordinator::GetSingleton().OnCoSaveLoaded(report);

        if (!loadedAny) {
            GlobalVarReconciler::GetSingleton().ResetSessionGlobalsToDefaults();
            MARAS_LOG_INFO("[AppLifecycleCoordinator] FinalizeCoSaveLoad: no prior co-save chunks loaded");
            return;
        }

        coSaveLoadedInEpoch_.store(true, std::memory_order_release);
        SettingsCoordinator::GetSingleton().ApplyPostLoadEngineSideEffects();
        RelationshipUseCases::GetSingleton().FinalizeLoad();
        PaternityWorkflowCoordinator::GetSingleton().FinalizeLoad();
        PropertyCoordinator::GetSingleton().ReconcileCustomHousesOnLoad();
        BanterSceneCoordinator::GetSingleton().RecoverStaleMutesOnLoad();

        if (GetSkyrimNetGateway().IsAvailable()) {
            const auto snap = State::WorldStore::GetSingleton().Snapshot();
            if (snap && snap->lineage) {
                auto& skyrimNet = GetSkyrimNetGateway();
                for (const auto& [childId, child] : snap->lineage->AllChildren()) {
                    if ((child.stage == Foundation::ChildStage::Child ||
                         child.stage == Foundation::ChildStage::Adult) &&
                        HasPhysicalActor(childId.raw())) {
                        skyrimNet.MarkActorStageUpdated(childId.raw(), child.stage);
                    }
                }
            }
        }

        MARAS_LOG_INFO("[AppLifecycleCoordinator] FinalizeCoSaveLoad: staged co-save state (awaiting kPostLoadGame convergence)");
    }

    void AppLifecycleCoordinator::ConvergePostLoadState(bool isNewGame) {
        const bool hasCoSave = !isNewGame && coSaveLoadedInEpoch_.load(std::memory_order_acquire);

        ChildVisualReconciler::GetSingleton().FlushRetiredForms();

        if (hasCoSave) {
            PropertyCoordinator::GetSingleton().SeedTrackedCellHouseOnLoad();
            HouseholdEngineOps::GetSingleton().ReconcileTenantsOnLoad();
            BedOwnershipReconciler::GetSingleton().ReapplyAllSharedCellsOnLoad();
            PlayerChildrenEngineOps::GetSingleton().ReassertChildPackagesOnLoad();
            HouseholdUseCases::GetSingleton().ReassertAllTravelOnLoad();
            ChildVisualReconciler::GetSingleton().ReassertAllChildVisualsOnLoad();
            if (const auto snap = State::WorldStore::GetSingleton().Snapshot(); snap && snap->lineage) {
                for (const auto& [childId, rec] : snap->lineage->AllChildren()) {
                    const RE::FormID srcRaw = rec.trainingSourceChildId.raw();
                    if (srcRaw != 0u && srcRaw != childId.raw() && !Foundation::IsDynamicPrefixRawId(srcRaw)) {
                        (void)ChildSpawnService::GetSingleton().DisableActorOnly(srcRaw);
                    }
                }
            }
        }

        NpcCompatibilityCoordinator::GetSingleton().ReconcileAllKeywordsOnLoad();
        if (!hasCoSave) {
            GlobalVarReconciler::GetSingleton().SyncExternalPolygamyGlobalToStore();
            (void)SettingsPresetService::GetSingleton().ApplyDefaultNewGamePresetIfConfigured();
        }
        GlobalVarReconciler::GetSingleton().ReconcileGlobals();
        if (hasCoSave) {
            FactionReconciler::GetSingleton().ReconcileAllOnLoad();
            PackageReconciler::GetSingleton().ReconcileWorld();
        } else {
            FactionReconciler::GetSingleton().ReconcilePlayer();
        }
        BuffReconciler::GetSingleton().ReconcilePlayerBuffs();

        if (hasCoSave) {
            auto& ui = GetUiBridgeGateway();
            if (ui.IsDashboardOpen()) {
                ui.SendOverviewData();
                ui.SendSettingsData();
                ui.SendNPCList();
                ui.SendHouseholdBuffs();
                ui.SendPropertiesData();
                ui.SendCompatibilityData();
            }
        }

        MARAS_LOG_INFO("[AppLifecycleCoordinator] ConvergePostLoadState completed (isNewGame={}, hasCoSave={})",
                       isNewGame, hasCoSave);
    }

    void AppLifecycleCoordinator::OnCoSaveRevert() {
        ClearCoSaveLoadedFlag();
        ResetPendingDailyAgency();
        ReleaseCoSaveLoadSuppressions();
        MigrationDiagnosticsCoordinator::GetSingleton().OnCoSaveRevert();

        auto& visualReconciler = ChildVisualReconciler::GetSingleton();
        visualReconciler.Revert();
        AwwwIntegrationService::GetSingleton().Revert();

        GetSkyrimNetGateway().RevertMemories();
        GetSkyrimNetGateway().RevertProfiles();
        GetSkyrimNetGateway().RevertEvents();
        GetUiBridgeGateway().Revert();
        GetModalGateway().Revert();

        SettingsCoordinator::GetSingleton().RevertGameSettings();
        RelationshipUseCases::GetSingleton().Revert();
        LineageUseCases::GetSingleton().Revert();
        PaternityWorkflowCoordinator::GetSingleton().Revert();
        HouseholdUseCases::GetSingleton().Revert();
        PropertyCoordinator::GetSingleton().Revert();
        SpouseOutingCoordinator::GetSingleton().Revert();
        AgencyWorkflowCoordinator::GetSingleton().Revert();
        FamilyLifecycleCoordinator::GetSingleton().Revert();
        SkyrimNetActionCoordinator::GetSingleton().Revert();
        OnboardingCoordinator::GetSingleton().Revert();
        BanterSceneCoordinator::GetSingleton().Revert();

        MARAS_LOG_INFO("[AppLifecycleCoordinator] OnCoSaveRevert: reverted all gateways and Layer 4 coordinators");
    }

    // =========================================================================
    // PollingService Timers (Main Thread)
    // =========================================================================

    void AppLifecycleCoordinator::OnPollingFastTick(float deltaSeconds) {
        SkyrimNetActionCoordinator::GetSingleton().TickPendingNarrations(deltaSeconds);
        OnboardingCoordinator::GetSingleton().Tick(deltaSeconds);
        BanterSceneCoordinator::GetSingleton().TickActiveScene(deltaSeconds);

        if (pendingDailyAgencyStep_.load(std::memory_order_acquire) == 0) {
            return;
        }
        std::lock_guard lock(GetPapyrusMutex());
        const std::uint8_t step = pendingDailyAgencyStep_.load(std::memory_order_acquire);
        const State::SessionEpoch scheduledEpoch = pendingDailyAgencyEpoch_.load(std::memory_order_relaxed);
        if (step == 0 || !State::IsSessionEpochCurrent(scheduledEpoch)) {
            ResetPendingDailyAgency();
            return;
        }

        const float scheduledDay = pendingDailyAgencyDay_.load(std::memory_order_relaxed);
        auto& agency = AgencyWorkflowCoordinator::GetSingleton();
        switch (step) {
            case 1:
                pendingDailyAgencyStep_.store(2, std::memory_order_release);
                agency.TryScheduledMatchmaking(scheduledDay);
                break;
            case 2:
                pendingDailyAgencyStep_.store(3, std::memory_order_release);
                agency.TryScheduledPlayerPartnerInfidelity(scheduledDay);
                break;
            case 3:
                ResetPendingDailyAgency();
                FamilyLifecycleCoordinator::GetSingleton().TryScheduledFamilyLifecycle(scheduledDay);
                break;
            default:
                ResetPendingDailyAgency();
                break;
        }
    }

    void AppLifecycleCoordinator::OnPollingUpdate(float currentGameDay) {
        if (GetSkyrimNetGateway().IsAvailable()) {
            GetSkyrimNetGateway().TickMemories();
        }

        std::lock_guard lock(GetPapyrusMutex());
        PaternityWorkflowCoordinator::GetSingleton().PollFertilityTick(currentGameDay);

        auto& lineageUseCases = LineageUseCases::GetSingleton();
        if (currentGameDay >= 0.0f) {
            const auto snap = State::WorldStore::GetSingleton().Snapshot();
            if (snap && snap->household &&
                Domain::Household::HasExpiredChildOrders(*snap->household, currentGameDay)) {
                const auto expiredOrderChildren = State::WorldStore::GetSingleton().Modify(
                    [currentGameDay](State::WorldState& ws) {
                        return Domain::Household::ApplyExpireChildOrders(ws, currentGameDay);
                    });
                for (const State::ChildId childId : expiredOrderChildren) {
                    MARAS_LOG_INFO("[AppLifecycleCoordinator] Child {:08X} order expired at game day {:.3f}",
                                   childId.raw(), currentGameDay);
                    lineageUseCases.ApplyPackageForCurrentState(childId.raw());
                }
            }
            lineageUseCases.CheckChildrenTrainingProgress(currentGameDay);
            FertilityLifecycleCoordinator::GetSingleton().CheckPhysicalInfantsGrowth(currentGameDay);
        }

        HouseholdUseCases::GetSingleton().PollTick(currentGameDay);
    }

    void AppLifecycleCoordinator::OnPollingAutoMarriageTick(float currentGameDay) {
        std::lock_guard lock(GetPapyrusMutex());
        RelationshipUseCases::GetSingleton().ProcessPollingAutoMarriageTick(currentGameDay);
    }

    void AppLifecycleCoordinator::OnPollingHourChanged(float currentGameHour, float currentGameDay) {
        std::lock_guard lock(GetPapyrusMutex());
        SpouseOutingCoordinator::GetSingleton().OnHourChanged(currentGameHour, currentGameDay);
    }

    void AppLifecycleCoordinator::OnPollingDayChanged(float currentGameDay) {
        std::lock_guard lock(GetPapyrusMutex());
        auto& relUseCases = RelationshipUseCases::GetSingleton();
        relUseCases.ProcessDailyAffectionTick(currentGameDay);
        relUseCases.ProcessPollingAutoMarriageTick(currentGameDay);
        LineageUseCases::GetSingleton().ProcessDayChange(currentGameDay);
        FertilityLifecycleCoordinator::GetSingleton().TriggerExternalFertilityUnbornReconciliationIfNeeded();
        PaternityWorkflowCoordinator::GetSingleton().ProcessDailyTick(currentGameDay);
        HouseholdUseCases::GetSingleton().ProcessDailyTick(currentGameDay);

        // Stagger autonomous candidate-scanning passes across the next two 500 ms fast ticks
        // so midnight rollover never concentrates 6 subsystems into a single render frame.
        pendingDailyAgencyDay_.store(currentGameDay, std::memory_order_relaxed);
        pendingDailyAgencyEpoch_.store(State::GetSessionEpoch(), std::memory_order_relaxed);
        pendingDailyAgencyStep_.store(1, std::memory_order_release);
    }

    void AppLifecycleCoordinator::OnPollingRefreshChildVisuals() {
        std::lock_guard lock(GetPapyrusMutex());
        LineageUseCases::GetSingleton().RefreshAllChildVisuals();
    }

    // =========================================================================
    // Engine Event Sinks & Faction Hooks (Main Thread)
    // =========================================================================

    void AppLifecycleCoordinator::OnActorLoadedBatch(const std::vector<RE::FormID>& initActors,
                                                     const std::vector<RE::FormID>& loadedActors) {
        if (initActors.empty() && loadedActors.empty()) {
            return;
        }

        std::unordered_set<RE::FormID> initSet(initActors.begin(), initActors.end());
        std::unordered_set<RE::FormID> seenIds;
        seenIds.reserve(initActors.size() + loadedActors.size());

        std::lock_guard lock(GetPapyrusMutex());

        auto& spatialIndex = SpatialWorldIndex::GetSingleton();
        auto& deferredResolver = DeferredActorResolver::GetSingleton();
        auto& relUseCases = RelationshipUseCases::GetSingleton();
        auto& lineageUseCases = LineageUseCases::GetSingleton();

        struct ResolvedLoadedActor {
            RE::FormID actorId{ 0 };
            RE::Actor* actor{ nullptr };
            bool fromInitScript{ false };
        };

        std::vector<ResolvedLoadedActor> resolvedBatch;
        resolvedBatch.reserve(initActors.size() + loadedActors.size());
        std::vector<RE::Actor*> actorPtrs;
        actorPtrs.reserve(initActors.size() + loadedActors.size());

        auto collectActor = [&](RE::FormID actorId, bool fromInitScript) {
            if (!HasPhysicalActor(actorId) || !seenIds.insert(actorId).second) {
                return;
            }
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(actorId);
            if (!actor || actor->IsDeleted()) {
                return;
            }
            resolvedBatch.push_back(ResolvedLoadedActor{ actorId, actor, fromInitScript });
            actorPtrs.push_back(actor);
        };

        for (const RE::FormID id : initActors) {
            collectActor(id, true);
        }
        for (const RE::FormID id : loadedActors) {
            collectActor(id, initSet.contains(id));
        }

        if (resolvedBatch.empty()) {
            return;
        }

        // Batch-index all newly loaded actors under a single exclusive SpatialWorldIndex lock.
        spatialIndex.RegisterLoadedActors(actorPtrs);

        for (const auto& item : resolvedBatch) {
            if (auto* base = item.actor->GetActorBase()) {
                lineageUseCases.TryResolvePendingChildren(base->GetFormID(), item.actorId);
            }
            deferredResolver.OnActorLoaded(item.actor);
            Engine::DawnguardVampireSpousePatch::GetSingleton().OnActorLoaded(item.actor);
            relUseCases.OnActorLoaded(item.actorId, item.fromInitScript);
            if (item.actor->Is3DLoaded()) {
                lineageUseCases.ApplyChildVisualsOn3DLoad(item.actor);
            }
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        for (const auto& item : resolvedBatch) {
            if (Domain::Household::IsTrackedPhysicalActorInSnapshot(*snap, item.actorId) &&
                Engine::NeedsTemporaryPersistence(item.actor, /*alreadyPersisted=*/false)) {
                Engine::NotifyActorTrackedForPersistence(item.actorId);
                break;
            }
        }
    }

    void AppLifecycleCoordinator::OnActorDeath(RE::FormID victimId,
                                               RE::FormID killerId,
                                               bool isPlayerKiller) {
        std::lock_guard lock(GetPapyrusMutex());
        LineageUseCases::GetSingleton().RecordActorDeath(victimId, killerId, isPlayerKiller);
    }

    bool AppLifecycleCoordinator::OnQuestCommand(std::string_view commandType,
                                                 RE::FormID npcId,
                                                 std::string_view argument,
                                                 std::string_view context) {
        std::lock_guard lock(GetPapyrusMutex());
        return RelationshipUseCases::GetSingleton().ExecuteQuestCommand(commandType, npcId, argument, context);
    }

    bool AppLifecycleCoordinator::CanAcceptExternalMarriage(RE::FormID actorId) {
        std::lock_guard lock(GetPapyrusMutex());
        return RelationshipUseCases::GetSingleton().CanAcceptExternalMarriage(actorId);
    }

    void AppLifecycleCoordinator::OnExternalMarriageFactionAdded(RE::FormID actorId, std::int8_t rank) {
        std::lock_guard lock(GetPapyrusMutex());
        RelationshipUseCases::GetSingleton().HandleExternalMarriageFactionAdded(actorId, rank);
    }

    void AppLifecycleCoordinator::OnExternalMarriageFactionRemoved(RE::FormID actorId) {
        std::lock_guard lock(GetPapyrusMutex());
        RelationshipUseCases::GetSingleton().HandleExternalMarriageFactionRemoved(actorId);
    }

    void AppLifecycleCoordinator::EnsureActorRegistered(RE::FormID actorId) {
        std::lock_guard lock(GetPapyrusMutex());
        (void)RelationshipUseCases::GetSingleton().EnsureRegistered(actorId);
    }

    void AppLifecycleCoordinator::OnDialogueOpened(RE::FormID npcId) {
        std::lock_guard lock(GetPapyrusMutex());
        if (npcId == 0 || npcId == RelationshipUseCases::kPlayerFormID) {
            return;
        }
        auto& rel = RelationshipUseCases::GetSingleton();
        const auto playerStatus = rel.GetRelationshipStatus(npcId, RelationshipUseCases::kPlayerFormID);
        if (playerStatus == Foundation::RelationshipStatus::Unknown && !rel.IsRegistered(npcId)) {
            RelationshipEngineReconciler::GetSingleton().ApplyNoAiDialogueChanceGlobals({});
            return;
        }
        if (playerStatus != Foundation::RelationshipStatus::Unknown) {
            AffectionEventCoordinator::GetSingleton().OnDialogueOpened(npcId);
        }
        RelationshipInteractionCoordinator::GetSingleton().OnDialogueOpened(npcId);
    }

    void AppLifecycleCoordinator::OnDialogueClosed() {
        std::lock_guard lock(GetPapyrusMutex());
        (void)NpcCompatibilityCoordinator::GetSingleton().SyncTriggeredGlobalMarriagesLive();
    }

    bool AppLifecycleCoordinator::OnRecordIntimateCheating(RE::FormID cheaterId,
                                                           RE::FormID victimId,
                                                           RE::FormID affairPartnerId,
                                                           bool isSecret) {
        std::lock_guard lock(GetPapyrusMutex());
        auto& rel = RelationshipUseCases::GetSingleton();
        if (!isSecret && cheaterId != 0 && affairPartnerId != 0) {
            // Expose any pre-existing secret affair for this victim/paramour via "caught" BEFORE
            // RecordCheating flips isSecret to false so maras_affair_exposed fires and Confess* intent clears.
            (void)rel.SetCheatingDiscovered(cheaterId, affairPartnerId, "caught", victimId);
        }
        return rel.RecordCheating(
            cheaterId,
            victimId,
            affairPartnerId,
            isSecret,
            Foundation::AffairType::Casual,
            Foundation::AffairStatus::Ongoing,
            Foundation::AffairStage::Physical);
    }

    void AppLifecycleCoordinator::OnIntimateCheatingCaught(RE::FormID cheaterId,
                                                           RE::FormID victimId,
                                                           RE::FormID affairPartnerId,
                                                           std::string_view framework,
                                                           std::int32_t threadId,
                                                           bool isWalkIn) {
        std::lock_guard lock(GetPapyrusMutex());

        // Mark secret affairs discovered & reconcile factions BEFORE downstream affection/SkyrimNet reactions
        RelationshipUseCases::GetSingleton().HandleIntimateCheatingCaught(
            cheaterId, victimId, affairPartnerId, isWalkIn);

        AffectionEventCoordinator::GetSingleton().OnCheatingCaught(cheaterId, victimId);

        if (GetSkyrimNetGateway().IsAvailable()) {
            GetSkyrimNetGateway().EmitCheatingCaught(victimId, cheaterId, affairPartnerId, isWalkIn);
            GetSkyrimNetGateway().RecordInfidelityEvent(
                cheaterId, victimId, affairPartnerId, "caught", isWalkIn);
        }

        auto& ui = GetUiBridgeGateway();
        if (ui.IsDashboardOpen()) {
            ui.SendOverviewData();
            ui.SendNPCList();
            if (HasPhysicalActor(cheaterId)) {
                ui.SendNPCDetail(cheaterId);
            }
        }

        MARAS_LOG_INFO(
            "[AppLifecycleCoordinator] Processed intimate cheating caught (cheater={:08X}, victim={:08X}, partner={:08X}, framework='{}', thread={}, walkIn={})",
            cheaterId, victimId, affairPartnerId, framework, threadId, isWalkIn);
    }

    void AppLifecycleCoordinator::OnIntimateOpenRelationshipWalkIn(RE::FormID partnerId,
                                                                   RE::FormID witnessId,
                                                                   RE::FormID otherPartnerId,
                                                                   std::string_view framework,
                                                                   std::int32_t threadId,
                                                                   bool isWalkIn) {
        std::lock_guard lock(GetPapyrusMutex());
        AffectionEventCoordinator::GetSingleton().OnOpenRelationshipWalkIn(partnerId, witnessId);
        if (GetSkyrimNetGateway().IsAvailable()) {
            GetSkyrimNetGateway().EmitOpenRelationshipWalkIn(witnessId, partnerId, otherPartnerId, isWalkIn);
        }
        MARAS_LOG_INFO(
            "[AppLifecycleCoordinator] Processed open relationship walk-in affection check (partner={:08X}, witness={:08X}, other={:08X}, framework='{}', thread={}, walkIn={})",
            partnerId, witnessId, otherPartnerId, framework, threadId, isWalkIn);
    }

    void AppLifecycleCoordinator::OnPlayerGiftCompleted(
        RE::FormID receiverId,
        std::string_view playerName,
        std::string_view receiverName,
        std::span<const Domain::Relationships::GiftedItemEntry> items) {
        if (State::IsLegacyMigrationActive()) {
            return;
        }
        std::lock_guard lock(GetPapyrusMutex());
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap) {
            return;
        }
        const bool isEngineFamily = Utils::AreVanillaEngineFamily(receiverId, Foundation::kPlayerRefRawId);
        const auto outcome = Domain::Relationships::EvaluateGiftSession(
            *snap, State::ActorId{ receiverId }, playerName, receiverName, items, nullptr, isEngineFamily);
        if (!outcome.valid) {
            return;
        }
        if (GetSkyrimNetGateway().IsAvailable()) {
            GetSkyrimNetGateway().EmitAffectionGift(outcome.skyrimNetMessage, receiverId);
        }
        std::string giftDetail = outcome.formattedItems;
        if (!giftDetail.empty() && outcome.totalGoldValue > 0) {
            giftDetail += std::format(" ({}g)", outcome.totalGoldValue);
        }
        AffectionEventCoordinator::GetSingleton().AddGiftAffection(
            receiverId, static_cast<float>(outcome.totalGoldValue), giftDetail);
        MARAS_LOG_DEBUG("[AppLifecycleCoordinator] Gift completed (receiver={:08X}, value={}, items='{}')",
                        receiverId, outcome.totalGoldValue, outcome.formattedItems);
    }

    Domain::Household::SleepRestedPlan AppLifecycleCoordinator::OnPlayerSlept(
        std::span<const RE::FormID> sameCellActorIds,
        RE::FormID currentLocationId,
        std::span<const RE::FormID> presentAtLocationRawIds,
        Foundation::ActorSex playerSex) {
        if (State::IsLegacyMigrationActive()) {
            return {};
        }
        std::lock_guard lock(GetPapyrusMutex());
        std::vector<State::ActorId> cellActors;
        cellActors.reserve(sameCellActorIds.size());
        for (const RE::FormID rawId : sameCellActorIds) {
            cellActors.emplace_back(rawId);
        }
        {
            const auto snap = State::WorldStore::GetSingleton().Snapshot();
            if (snap) {
                const auto partners =
                    Domain::Household::EvaluateSleepPaidAffectionPartners(*snap, cellActors);
                for (const auto partner : partners) {
                    AffectionEventCoordinator::GetSingleton().AddSleptAffection(partner.raw());
                }
            }
        }
        const auto postSnap = State::WorldStore::GetSingleton().Snapshot();
        if (!postSnap) {
            return {};
        }
        return Domain::Household::EvaluateSleepRestedPlan(
            *postSnap, State::HouseId{ currentLocationId }, presentAtLocationRawIds, playerSex);
    }

    void AppLifecycleCoordinator::OnIntimateThreadEnded(
        std::span<const RE::FormID> recordedPartnerIds,
        bool hadSex,
        const IntimateThreadEndedInfo& sceneInfo) {
        if (State::IsLegacyMigrationActive()) {
            return;
        }
        std::lock_guard lock(GetPapyrusMutex());
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap) {
            return;
        }
        std::vector<State::ActorId> partners;
        std::vector<State::ActorId> engineFamilyWithPlayer;
        partners.reserve(recordedPartnerIds.size());
        for (const RE::FormID rawId : recordedPartnerIds) {
            partners.emplace_back(rawId);
            if (Utils::AreVanillaEngineFamily(rawId, Foundation::kPlayerRefRawId)) {
                engineFamilyWithPlayer.emplace_back(rawId);
            }
        }
        const auto outcome =
            Domain::Relationships::EvaluateIntimateThreadCompletion(
                *snap, partners, hadSex, engineFamilyWithPlayer);
        for (const auto partner : outcome.eligiblePartners) {
            AffectionEventCoordinator::GetSingleton().AddIntimacyAffection(
                partner.raw(), outcome.baseAffection);
        }
        if (hadSex) {
            PersonalHistoryRecorder::RecordIntimateScene(IntimateSceneHistoryInfo{
                .framework = sceneInfo.framework,
                .allActorIds = sceneInfo.allActorIds,
                .victimActorIds = sceneInfo.victimActorIds,
                .sexualPairs = sceneInfo.sexualPairs,
                .hadSex = hadSex,
                .locationName = sceneInfo.locationName,
            });
        }
        MARAS_LOG_DEBUG("[AppLifecycleCoordinator] Intimate thread ended (framework={}, partners={}, hadSex={}, baseAffection={})",
                        sceneInfo.framework, outcome.eligiblePartners.size(), hadSex, outcome.baseAffection);
    }

    void AppLifecycleCoordinator::OnAwwwSceneEndedAffection(
        RE::FormID targetId,
        float baseAffection) {
        if (State::IsLegacyMigrationActive() || targetId == 0 || targetId == RelationshipUseCases::kPlayerFormID) {
            return;
        }
        std::lock_guard lock(GetPapyrusMutex());
        std::string locationName;
        if (auto* targetActor = RE::TESForm::LookupByID<RE::Actor>(targetId);
            targetActor && !targetActor->IsDeleted()) {
            if (auto* loc = targetActor->GetCurrentLocation(); loc && loc->GetName() && loc->GetName()[0] != '\0') {
                locationName = loc->GetName();
            } else if (auto* cell = targetActor->GetParentCell(); cell && cell->GetName() && cell->GetName()[0] != '\0') {
                locationName = cell->GetName();
            }
        }
        PersonalHistoryRecorder::RecordRomanticMoment(targetId, "awww", locationName);
        AffectionEventCoordinator::GetSingleton().AddIntimacyAffection(targetId, baseAffection, "awww");
    }

    void AppLifecycleCoordinator::OnBlockedFertilityMcmClick(
        Domain::Lineage::BlockedFertilityMcmClick blockedClick,
        std::string_view optionStateName) {
        std::lock_guard lock(GetPapyrusMutex());
        FertilityLifecycleCoordinator::GetSingleton().ShowBlockedFertilityMcmModal(
            blockedClick,
            optionStateName);
    }

    void AppLifecycleCoordinator::OnFertilityChildNamingRequested(
        FertilityChildNamingRequest request,
        std::function<void(const std::string&)> onResolved) {
        std::lock_guard lock(GetPapyrusMutex());
        FertilityChildNamingCoordinator::GetSingleton().ShowChildNamingModal(
            std::move(request),
            std::move(onResolved));
    }

}  // namespace MARAS::App
