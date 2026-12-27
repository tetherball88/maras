#include "maras/bridge_papyrus/SanityChildrenIdeScenario.h"

#include "RE/Skyrim.h"

#include "maras/app/AppContext.h"
#include "maras/app/ChildInteractionCoordinator.h"
#include "maras/app/ChildSpawnCoordinator.h"
#include "maras/app/HouseholdUseCases.h"
#include "maras/app/LineageUseCases.h"
#include "maras/app/PropertyCoordinator.h"
#include "maras/app/RelationshipUseCases.h"
#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/ChildSpawnService.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FactionReconciler.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/GlobalVarReconciler.h"
#include "maras/engine/IdeHearthfireRuntimePatch.h"
#include "maras/engine/JsonService.h"
#include "maras/engine/PackageReconciler.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/engine/TemporaryActorPersistence.h"
#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/StringUtils.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldStore.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace MARAS::PapyrusInterface {

    namespace {

        // Deterministic vanilla Skyrim.esm records for S8 checks
        constexpr RE::FormID kBreezehomeLocId = 0x0001F86Fu;     // WhiterunBreezehomeLocation
        constexpr RE::FormID kBreezehomeMarkerId = 0x0001F88Eu;  // WhiterunBreezehomeCenterMarker
        constexpr RE::FormID kCarlottaRefId = 0x0001A675u;       // CarlottaValentinaREF (Tier 1 married housed spouse)
        constexpr RE::FormID kMilaRefId = 0x0001A676u;           // MilaValentinaREF (unhoused vanilla non-0xFF child)
        constexpr RE::FormID kYsoldaRefId = 0x0001A69Au;         // YsoldaREF (Tier 2 divorced ex-partner)
        constexpr RE::FormID kMikaelRefId = 0x0001A671u;         // MikaelREF (pure Candidate -> excluded)
        constexpr RE::FormID kAmrenRefId = 0x0001A66Au;          // AmrenREF (persistent NPC parent -> Tier 3)
        constexpr RE::FormID kSaffirRefId = 0x0001A66Cu;         // SaffirREF (vanilla NPC-NPC spouse -> excluded)
        constexpr RE::FormID kBraithRefId = 0x0001A66Bu;         // BraithREF (adopted child #1)
        constexpr RE::FormID kBraithBaseNpcId = 0x00013BA9u;     // Braith TESNPC (FemaleChild voice 0x013AE9)
        constexpr RE::FormID kFarmerAdultBaseId = 0x001034E4u;   // WEFarmerMale non-unique adult TESNPC
        constexpr RE::FormID kArobRefId = 0x0001992Au;           // ArobREF (persistent unloaded follower probe)
        constexpr RE::FormID kDelphineRefId = 0x00013485u;       // DelphineREF (persistent unloaded fallback)

        class ScopedUnloadedFollowerProbe {
        public:
            void Arm() {
                auto* fac = FormCache::GetSingleton().GetCurrentFollowerFaction();
                if (!fac) {
                    return;
                }
                for (const RE::FormID candidateId : { kArobRefId, kDelphineRefId }) {
                    auto* actor = RE::TESForm::LookupByID<RE::Actor>(candidateId);
                    if (actor && !actor->IsDeleted() && !actor->IsDead() &&
                        !actor->Is3DLoaded() && !actor->IsInFaction(fac)) {
                        (void)Utils::AddToFaction(actor, fac, 0);
                        armedActorId_ = candidateId;
                        return;
                    }
                }
            }

            void Restore() {
                if (armedActorId_ == 0) {
                    return;
                }
                const RE::FormID id = armedActorId_;
                armedActorId_ = 0;
                if (auto* fac = FormCache::GetSingleton().GetCurrentFollowerFaction()) {
                    (void)Utils::RemoveFromFaction(id, fac);
                    (void)Utils::PurgeNegativeFactionChange(id, fac);
                }
            }

            [[nodiscard]] RE::FormID ArmedActorId() const noexcept { return armedActorId_; }

            ~ScopedUnloadedFollowerProbe() { Restore(); }

        private:
            RE::FormID armedActorId_{ 0 };
        };

        class ScopedMemoryMute {
        public:
            ScopedMemoryMute() { App::GetSkyrimNetGateway().PushSuppressMemories(); }
            ~ScopedMemoryMute() { App::GetSkyrimNetGateway().PopSuppressMemories(); }

            ScopedMemoryMute(const ScopedMemoryMute&) = delete;
            ScopedMemoryMute& operator=(const ScopedMemoryMute&) = delete;
        };

        struct SavedS8State {
            bool enablePlayerPolygamy{ false };
            bool simulateNoSkyrimNet{ false };
            bool revealSecretsInUI{ false };
            int childTrainingCost{ 2000 };
            bool childTrainingRequireFaction{ true };
            bool childChestIntroduced{ false };
            bool nameCallingUsedLast{ false };
            std::int32_t lastGenericForcegreetEvent{ 0 };
            std::optional<float> lastWelcomeHomeDay{};
            float ideQuestioningOverused{ 0.0f };
            bool startedSandboxQuest{ false };
        };

        class ScopedS8Restore {
        public:
            explicit ScopedS8Restore(SavedS8State saved) noexcept : saved_(saved) {}

            ~ScopedS8Restore() {
                CleanupRuntimeTestEntities();

                if (auto* cdGlobal = FormCache::GetSingleton().GetIdeHearthfireQuestioningOverused()) {
                    cdGlobal->value = saved_.ideQuestioningOverused;
                }

                State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                    auto& settings = ws.settings.Write();
                    settings.enablePlayerPolygamy = saved_.enablePlayerPolygamy;
                    settings.simulateNoSkyrimNet = saved_.simulateNoSkyrimNet;
                    settings.revealSecretsInUI = saved_.revealSecretsInUI;
                    settings.childTrainingCost = saved_.childTrainingCost;
                    settings.childTrainingRequireFaction = saved_.childTrainingRequireFaction;

                    auto& hh = ws.household.Write();
                    hh.SetChildChestIntroduced(saved_.childChestIntroduced);
                    hh.SetNameCallingUsedLast(saved_.nameCallingUsedLast);
                    hh.SetLastGenericForcegreetEvent(saved_.lastGenericForcegreetEvent);
                    if (saved_.lastWelcomeHomeDay.has_value()) {
                        hh.SetLastWelcomeHomeDay(State::HouseId{ kBreezehomeLocId }, *saved_.lastWelcomeHomeDay);
                    } else {
                        hh.SetLastWelcomeHomeDay(State::HouseId{ kBreezehomeLocId }, -10.0f);
                    }
                });

                if (const auto snap = State::WorldStore::GetSingleton().Snapshot()) {
                    Engine::IdeHearthfireRuntimePatch::GetSingleton().SyncPlayerChildCount(*snap);
                }
                GlobalVarReconciler::GetSingleton().ReconcileGlobals();
                Engine::RevertTemporaryActorPersistence();
            }

            void TrackDynamicActor(RE::FormID id) {
                if (id != 0) {
                    dynamicActors_.push_back(id);
                }
            }

            void MarkStartedSandboxQuest() noexcept { saved_.startedSandboxQuest = true; }

            void CleanupRuntimeTestEntities() {
                if (cleanedUp_) {
                    return;
                }
                cleanedUp_ = true;

                if (saved_.startedSandboxQuest) {
                    if (auto* sandboxQ = FormCache::GetSingleton().GetChildrenSandboxQuest();
                        sandboxQ && sandboxQ->IsEnabled() && sandboxQ->IsRunning()) {
                        sandboxQ->Stop();
                    }
                }

                auto& lineage = App::LineageUseCases::GetSingleton();
                if (const auto snap = State::WorldStore::GetSingleton().Snapshot(); snap && snap->lineage) {
                    std::vector<RE::FormID> synthGraduates;
                    for (const auto& [cid, rec] : snap->lineage->AllChildren()) {
                        if (rec.name == "SanityGuildTraineeFF") {
                            synthGraduates.push_back(cid.raw());
                        }
                    }
                    for (const RE::FormID gid : synthGraduates) {
                        MARAS::ChildSpawnCoordinator::GetSingleton().CleanupParkedTrainingSource(gid);
                        (void)lineage.RemoveChild(gid);
                    }
                }
                for (const RE::FormID dynId : dynamicActors_) {
                    (void)lineage.RemoveChild(dynId);
                }
                (void)lineage.RemoveChild(kBraithRefId);
                (void)lineage.RemoveChild(kMilaRefId);

                auto& hh = App::HouseholdUseCases::GetSingleton();
                (void)hh.RemoveTenantFromPlayerHouse(kCarlottaRefId);

                auto& rel = App::RelationshipUseCases::GetSingleton();
                for (const RE::FormID npcId : {
                         kCarlottaRefId, kYsoldaRefId, kMikaelRefId, kAmrenRefId, kSaffirRefId }) {
                    (void)rel.UnregisterNPC(npcId);
                }

                for (const RE::FormID dynId : dynamicActors_) {
                    if (Foundation::IsDynamicRuntimeActorRawId(dynId)) {
                        (void)ChildSpawnService::GetSingleton().DisableAndDeleteActor(dynId);
                    }
                }
                Engine::RevertTemporaryActorPersistence();
            }

            ScopedS8Restore(const ScopedS8Restore&) = delete;
            ScopedS8Restore& operator=(const ScopedS8Restore&) = delete;

        private:
            SavedS8State saved_;
            std::vector<RE::FormID> dynamicActors_{};
            bool cleanedUp_{ false };
        };

        [[nodiscard]] float GetCurrentGameDaySafe() noexcept {
            if (auto* cal = RE::Calendar::GetSingleton()) {
                const float d = cal->GetDaysPassed();
                if (d >= 0.0f) {
                    return std::max(d, 5.0f);
                }
            }
            return 5.0f;
        }

        [[nodiscard]] RE::Actor* SpawnTemporaryTestActor(RE::FormID baseNpcId, const char* displayName) {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* baseNpc = RE::TESForm::LookupByID<RE::TESNPC>(baseNpcId);
            if (!player || !baseNpc) {
                return nullptr;
            }
            // abForcePersist = false creates a genuinely non-persistent (Temporary) 0xFF reference
            auto placed = player->PlaceObjectAtMe(baseNpc, /*a_forcePersist=*/false);
            auto* actor = placed ? placed->As<RE::Actor>() : nullptr;
            if (actor && displayName && displayName[0] != '\0') {
                actor->SetDisplayName(displayName, true);
            }
            return actor;
        }

        void ForceSandboxChildSlotAlias(RE::TESQuest* sandboxQuest, std::uint32_t slot, RE::Actor* child) {
            if (!sandboxQuest || !child || child->IsDeleted()) {
                return;
            }
            const std::string slotName = std::format("Child{:03}", slot);
            for (const auto* alias : sandboxQuest->aliases) {
                if (alias && alias->aliasName.c_str() &&
                    Foundation::StringUtils::CaseInsensitiveEquals(alias->aliasName.c_str(), slotName)) {
                    sandboxQuest->ForceRefIntoAlias(alias->aliasID, child);
                    return;
                }
            }
        }

    }  // namespace

    Scenario8Result RunScenario8ChildrenAndIdeChecks(bool stopSandboxOnCleanup) {
        Scenario8Result result{};
        std::lock_guard<MARAS::PapyrusDomainMutex> lock(MARAS::GetPapyrusMutex());
        ScopedMemoryMute muteMemories;

        auto& fc = FormCache::GetSingleton();
        const auto initSnap = State::WorldStore::GetSingleton().Snapshot();
        SavedS8State saved{};
        saved.startedSandboxQuest = stopSandboxOnCleanup;
        if (initSnap && initSnap->settings) {
            saved.enablePlayerPolygamy = initSnap->settings->enablePlayerPolygamy;
            saved.simulateNoSkyrimNet = initSnap->settings->simulateNoSkyrimNet;
            saved.revealSecretsInUI = initSnap->settings->revealSecretsInUI;
            saved.childTrainingCost = initSnap->settings->childTrainingCost;
            saved.childTrainingRequireFaction = initSnap->settings->childTrainingRequireFaction;
        }
        if (initSnap && initSnap->household) {
            saved.childChestIntroduced = initSnap->household->IsChildChestIntroduced();
            saved.nameCallingUsedLast = initSnap->household->IsNameCallingUsedLast();
            saved.lastGenericForcegreetEvent = initSnap->household->GetLastGenericForcegreetEvent();
            saved.lastWelcomeHomeDay = initSnap->household->GetLastWelcomeHomeDay(State::HouseId{ kBreezehomeLocId });
        }
        if (auto* cdGlobal = fc.GetIdeHearthfireQuestioningOverused()) {
            saved.ideQuestioningOverused = cdGlobal->value;
        }
        ScopedS8Restore restoreOnExit(saved);

        State::WorldStore::GetSingleton().Modify([](State::WorldState& ws) {
            auto& settings = ws.settings.Write();
            settings.enablePlayerPolygamy = true;
            settings.simulateNoSkyrimNet = true;
            settings.revealSecretsInUI = false;
            settings.childTrainingCost = 0;
            settings.childTrainingRequireFaction = false;
        });

        auto& hh = App::HouseholdUseCases::GetSingleton();
        auto& rel = App::RelationshipUseCases::GetSingleton();
        auto& lineage = App::LineageUseCases::GetSingleton();
        auto& props = App::PropertyCoordinator::GetSingleton();
        auto& childInteract = App::ChildInteractionCoordinator::GetSingleton();
        auto& ui = App::GetUiBridgeGateway();

        // 1. Register Breezehome & reset test adult relationships
        (void)hh.RegisterPlayerHouseCell(kBreezehomeLocId, kBreezehomeMarkerId);
        (void)lineage.RemoveChild(kBraithRefId);
        (void)lineage.RemoveChild(kMilaRefId);
        for (const RE::FormID npcId : {
                 kCarlottaRefId, kYsoldaRefId, kMikaelRefId, kAmrenRefId, kSaffirRefId }) {
            (void)rel.UnregisterNPC(npcId);
        }

        // Tier 1: Carlotta married to Player & housed in Breezehome (Rank 0 lead spouse)
        (void)rel.RegisterCandidate(kCarlottaRefId);
        (void)rel.PromoteToMarried(kCarlottaRefId, Foundation::kPlayerRefRawId, /*sendEvent=*/false);
        (void)hh.RegisterTenantInPlayerHouse(kCarlottaRefId, kBreezehomeLocId, /*stayAtHome=*/true);

        // Tier 2: Ysolda divorced from Player
        (void)rel.RegisterCandidate(kYsoldaRefId);
        (void)rel.PromoteToMarried(kYsoldaRefId, Foundation::kPlayerRefRawId, /*sendEvent=*/false);
        (void)rel.PromoteToDivorced(kYsoldaRefId, Foundation::kPlayerRefRawId, /*sendEvent=*/false);

        // Excluded: Mikael pure Candidate; Amren <-> Saffir vanilla NPC-NPC couple
        (void)rel.RegisterCandidate(kMikaelRefId);
        (void)rel.RegisterCandidate(kAmrenRefId);
        (void)rel.RegisterCandidate(kSaffirRefId);
        (void)rel.PromoteToMarried(kAmrenRefId, kSaffirRefId, /*sendEvent=*/false);

        // 2. Spawn temporary (abForcePersist = false) 0xFF actors & register children
        auto* bornChild = SpawnTemporaryTestActor(kBraithBaseNpcId, "SanityBornFF");
        auto* followChild = SpawnTemporaryTestActor(kBraithBaseNpcId, "SanityFollowFF");
        auto* unpersistedFollowChild = SpawnTemporaryTestActor(kBraithBaseNpcId, "SanityUnpersistedFollowFF");
        auto* tempParent = SpawnTemporaryTestActor(kFarmerAdultBaseId, "SanityTempParentFF");
        auto* thirdChild = SpawnTemporaryTestActor(kBraithBaseNpcId, "SanityThirdKidFF");
        auto* guildTrainee = SpawnTemporaryTestActor(kBraithBaseNpcId, "SanityGuildTraineeFF");

        if (bornChild) restoreOnExit.TrackDynamicActor(bornChild->GetFormID());
        if (followChild) restoreOnExit.TrackDynamicActor(followChild->GetFormID());
        if (unpersistedFollowChild) restoreOnExit.TrackDynamicActor(unpersistedFollowChild->GetFormID());
        if (tempParent) restoreOnExit.TrackDynamicActor(tempParent->GetFormID());
        if (thirdChild) restoreOnExit.TrackDynamicActor(thirdChild->GetFormID());
        if (guildTrainee) restoreOnExit.TrackDynamicActor(guildTrainee->GetFormID());

        if (!bornChild || !followChild || !unpersistedFollowChild || !tempParent || !thirdChild || !guildTrainee) {
            MARAS_LOG_ERROR("[SanityScenario8] Failed to spawn temporary 0xFF test actors");
            return result;
        }

        // A. Adopted child #1: Braith (0001A66B) -> eligible for one-time adoption intro (isNewlyAdopted == true)
        (void)lineage.RegisterChildActor(
            kBraithRefId,
            Foundation::kPlayerRefRawId,
            kCarlottaRefId,
            kBreezehomeLocId,
            /*bioMotherID=*/0,
            /*bioFatherID=*/0,
            /*syntheticID=*/0,
            static_cast<std::uint8_t>(Foundation::ChildStage::Child),
            /*explicitIsAdopted=*/std::nullopt,
            /*sendEvent=*/false,
            /*moveParents=*/false);

        // B. Player-born child #2: SanityBornFF (bioFather = Player) -> MUST exclude adoption intro (isNewlyAdopted == false)
        (void)lineage.RegisterChildActor(
            bornChild->GetFormID(),
            Foundation::kPlayerRefRawId,
            kCarlottaRefId,
            kBreezehomeLocId,
            /*bioMotherID=*/kCarlottaRefId,
            /*bioFatherID=*/Foundation::kPlayerRefRawId,
            /*syntheticID=*/0,
            static_cast<std::uint8_t>(Foundation::ChildStage::Child),
            /*explicitIsAdopted=*/std::nullopt,
            /*sendEvent=*/false,
            /*moveParents=*/false);

        // C. Unhoused vanilla non-0xFF child: Mila Valentia (0001A676) under town couple Amren/Saffir -> keeps native schedule (no 0x377 LinkedRef)
        (void)lineage.RegisterChildActor(
            kMilaRefId,
            kAmrenRefId,
            kSaffirRefId,
            /*houseLocationID=*/0,
            /*bioMotherID=*/kSaffirRefId,
            /*bioFatherID=*/kAmrenRefId,
            /*syntheticID=*/0,
            static_cast<std::uint8_t>(Foundation::ChildStage::Child),
            /*explicitIsAdopted=*/std::nullopt,
            /*sendEvent=*/false,
            /*moveParents=*/false);
        PackageReconciler::GetSingleton().ReconcileActor(kMilaRefId);

        // D. Unhoused dynamic 0xFF non-player child of persistent Amren (0001A66A) -> binds 0x377 LinkedRef == Amren & adds Amren at Tier 3
        (void)lineage.RegisterChildActor(
            followChild->GetFormID(),
            kAmrenRefId,
            /*guardianBID=*/0,
            /*houseLocationID=*/0,
            /*bioMotherID=*/0,
            /*bioFatherID=*/kAmrenRefId,
            /*syntheticID=*/0,
            static_cast<std::uint8_t>(Foundation::ChildStage::Child),
            /*explicitIsAdopted=*/std::nullopt,
            /*sendEvent=*/false,
            /*moveParents=*/false);
        PackageReconciler::GetSingleton().ReconcileActor(followChild->GetFormID());

        // E. Unhoused dynamic 0xFF non-player child of non-persistent SanityTempParentFF -> refuses 0x377 LinkedRef cleanly
        (void)lineage.RegisterChildActor(
            unpersistedFollowChild->GetFormID(),
            tempParent->GetFormID(),
            /*guardianBID=*/0,
            /*houseLocationID=*/0,
            /*bioMotherID=*/0,
            /*bioFatherID=*/tempParent->GetFormID(),
            /*syntheticID=*/0,
            static_cast<std::uint8_t>(Foundation::ChildStage::Child),
            /*explicitIsAdopted=*/std::nullopt,
            /*sendEvent=*/false,
            /*moveParents=*/false);
        PackageReconciler::GetSingleton().ReconcileActor(unpersistedFollowChild->GetFormID());

        // F. Physical Stage 3 guild-hall trainee: SanityGuildTraineeFF -> Jorrvaskr (0x0001F896 via 0x377 LinkedRef)
        const RE::FormID guildTraineeId = guildTrainee->GetFormID();
        (void)lineage.RegisterChildActor(
            guildTraineeId,
            Foundation::kPlayerRefRawId,
            kCarlottaRefId,
            kBreezehomeLocId,
            /*bioMotherID=*/kCarlottaRefId,
            /*bioFatherID=*/Foundation::kPlayerRefRawId,
            /*syntheticID=*/0,
            static_cast<std::uint8_t>(Foundation::ChildStage::Child),
            /*explicitIsAdopted=*/std::nullopt,
            /*sendEvent=*/false,
            /*moveParents=*/false);

        if (MARAS::ChildSpawnCoordinator::GetSingleton().HasAdultChildSpawner()) {
            std::string trainReject;
            if (!lineage.SendChildToTraining(guildTraineeId, 1, &trainReject)) {
                MARAS_LOG_ERROR(
                    "[SanityScenario8] SendChildToTraining(SanityGuildTraineeFF -> Jorrvaskr) failed with spawner present: {}",
                    trainReject);
            }
        } else {
            std::string trainReject;
            if (lineage.SendChildToTraining(guildTraineeId, 1, &trainReject) || trainReject.empty()) {
                MARAS_LOG_ERROR(
                    "[SanityScenario8] Expected SendChildToTraining to block with localized message when HasAdultChildSpawner()==false");
            }
            const float trainDay = GetCurrentGameDaySafe();
            State::WorldStore::GetSingleton().Modify([guildTraineeId, trainDay](State::WorldState& ws) {
                const State::ChildId cid{ guildTraineeId };
                if (auto* rec = ws.lineage.Write().FindChildMutable(cid)) {
                    rec->stage = Foundation::ChildStage::Training;
                    rec->trainingClassIndex = 1;
                    rec->trainingLocation = "Jorrvaskr";
                    rec->trainingStartGameDay = trainDay;
                }
                (void)ws.SyncChildHouseholdState(cid);
            });
            FactionReconciler::GetSingleton().ReconcileActor(guildTraineeId);
            PackageReconciler::GetSingleton().ReconcileActor(guildTraineeId);
        }

        // G. Unloaded persistent follower probe (verifies Utils::IsPlayerFollower succeeds while !Is3DLoaded())
        ScopedUnloadedFollowerProbe unloadedFollowerProbe;
        unloadedFollowerProbe.Arm();
        if (const RE::FormID armedId = unloadedFollowerProbe.ArmedActorId(); armedId != 0) {
            auto* armedActor = RE::TESForm::LookupByID<RE::Actor>(armedId);
            if (!armedActor || armedActor->Is3DLoaded() || !Utils::IsPlayerFollower(armedActor)) {
                MARAS_LOG_ERROR(
                    "[SanityScenario8] Unloaded persistent follower probe failed on {:08X}",
                    armedId);
            }
        }

        // Exercise CollectTrackedTemporaryActors directly to verify temporary 0xFF child & physical Stage 3 trainee are collected
        if (const auto preSnap = State::WorldStore::GetSingleton().Snapshot()) {
            const auto tempList = Engine::CollectTrackedTemporaryActors(*preSnap, {});
            const bool hasBornInTempList =
                std::find(tempList.begin(), tempList.end(), bornChild) != tempList.end();
            const bool hasTraineeInTempList =
                std::find(tempList.begin(), tempList.end(), guildTrainee) != tempList.end();
            if (!hasBornInTempList || !hasTraineeInTempList) {
                MARAS_LOG_ERROR(
                    "[SanityScenario8] Expected non-persistent bornChild ({}) & guildTrainee ({}) in CollectTrackedTemporaryActors",
                    hasBornInTempList, hasTraineeInTempList);
            }
        }

        result.preGreetDumpPath = ui.DumpStoredData("s8_pre_greet");
        unloadedFollowerProbe.Restore();

        // Graduate physical Stage 3 SanityGuildTraineeFF -> parks/deletes physical 0xFF ref & re-keys to synthetic Stage 4 Adult
        if (!lineage.CompleteChildTraining(guildTraineeId)) {
            MARAS_LOG_ERROR(
                "[SanityScenario8] CompleteChildTraining failed for physical Stage 3 SanityGuildTraineeFF ({:08X})",
                guildTraineeId);
        }

        // 3. Exercise Welcome-Home Forcegreet lifecycle:
        //    Call 1: Newly adopted + chest intro (Event 2 on Braith, never player-born SanityBornFF)
        //    Call 2 (same day): Blocked by 1-day Welcome Home cooldown (Event 0)
        //    Call 3 (+1.25d): Generic/IDE event (10..17, never repeating 1..3)
        //    Call 4 (+1.25d): Back-to-back anti-repetition (10..17, != Call 3)
        auto* breezehomeLoc = RE::TESForm::LookupByID<RE::BGSLocation>(kBreezehomeLocId);
        const float curDay = GetCurrentGameDaySafe();
        State::WorldStore::GetSingleton().Modify([curDay](State::WorldState& ws) {
            auto& hhTable = ws.household.Write();
            hhTable.SetChildChestIntroduced(false);
            hhTable.SetNameCallingUsedLast(false);
            hhTable.SetLastGenericForcegreetEvent(0);
            hhTable.SetLastWelcomeHomeDay(State::HouseId{ kBreezehomeLocId }, curDay - 5.0f);
        });

        const std::string call1Json =
            childInteract.SelectChildForcegreetEvent(breezehomeLoc, /*hasAnimalCompanion=*/false, 0, 0);
        const std::int32_t call1Ev = JsonService::GetInt(call1Json.c_str(), "eventNumber", -1);
        auto* call1Child = JsonService::GetActor(call1Json.c_str(), "eventChild");
        if (call1Ev != 2 || !call1Child || call1Child->GetFormID() != kBraithRefId) {
            MARAS_LOG_ERROR(
                "[SanityScenario8] Expected Call 1 Welcome-Home event=2 on adopted Braith ({:08X}), got event={} child={:08X}",
                kBraithRefId, call1Ev, call1Child ? call1Child->GetFormID() : 0u);
        }

        const std::string call2Json =
            childInteract.SelectChildForcegreetEvent(breezehomeLoc, /*hasAnimalCompanion=*/false, 0, 0);
        const std::int32_t call2Ev = JsonService::GetInt(call2Json.c_str(), "eventNumber", -1);
        if (call2Ev != 0) {
            MARAS_LOG_ERROR(
                "[SanityScenario8] Expected Call 2 same-day Welcome-Home cooldown event=0, got event={}",
                call2Ev);
        }

        State::WorldStore::GetSingleton().Modify([curDay](State::WorldState& ws) {
            ws.household.Write().SetLastWelcomeHomeDay(State::HouseId{ kBreezehomeLocId }, curDay - 1.25f);
        });
        const std::string call3Json =
            childInteract.SelectChildForcegreetEvent(breezehomeLoc, /*hasAnimalCompanion=*/false, 0, 0);
        const std::int32_t call3Ev = JsonService::GetInt(call3Json.c_str(), "eventNumber", -1);

        State::WorldStore::GetSingleton().Modify([curDay](State::WorldState& ws) {
            ws.household.Write().SetLastWelcomeHomeDay(State::HouseId{ kBreezehomeLocId }, curDay - 1.25f);
        });
        const std::string call4Json =
            childInteract.SelectChildForcegreetEvent(breezehomeLoc, /*hasAnimalCompanion=*/false, 0, 0);
        const std::int32_t call4Ev = JsonService::GetInt(call4Json.c_str(), "eventNumber", -1);

        if (call3Ev < 10 || call3Ev > 17 || call4Ev < 10 || call4Ev > 17 || call4Ev == call3Ev) {
            MARAS_LOG_ERROR(
                "[SanityScenario8] Expected post-cooldown generic/IDE events in [10,17] with anti-repetition, got call3={} call4={}",
                call3Ev, call4Ev);
        }

        // 4. Populate 3 housed children into TTM_ChildrenSandbox (Child001..Child003) & exercise
        //    IDE Hearthfire runtime patcher across 3+ child rotations and Revert()/OnPostLoadGame() reload
        (void)lineage.RegisterChildActor(
            thirdChild->GetFormID(),
            Foundation::kPlayerRefRawId,
            kCarlottaRefId,
            kBreezehomeLocId,
            /*bioMotherID=*/kCarlottaRefId,
            /*bioFatherID=*/Foundation::kPlayerRefRawId,
            /*syntheticID=*/0,
            static_cast<std::uint8_t>(Foundation::ChildStage::Child),
            /*explicitIsAdopted=*/std::nullopt,
            /*sendEvent=*/false,
            /*moveParents=*/false);

        auto* braithActor = RE::TESForm::LookupByID<RE::Actor>(kBraithRefId);
        if (auto* sandboxQuest = fc.GetChildrenSandboxQuest()) {
            if (!sandboxQuest->IsEnabled() || !sandboxQuest->IsRunning()) {
                (void)sandboxQuest->Start();
                if (sandboxQuest->IsEnabled() && sandboxQuest->IsRunning()) {
                    restoreOnExit.MarkStartedSandboxQuest();
                }
            }
            if (sandboxQuest->IsEnabled() && sandboxQuest->IsRunning()) {
                if (braithActor) {
                    ForceSandboxChildSlotAlias(sandboxQuest, 1u, braithActor);
                }
                ForceSandboxChildSlotAlias(sandboxQuest, 2u, bornChild);
                ForceSandboxChildSlotAlias(sandboxQuest, 3u, thirdChild);
                (void)props.FillCustomHouseSandboxAliases(sandboxQuest, kBreezehomeLocId);
            }
        }
        GlobalVarReconciler::GetSingleton().ReconcileGlobals();

        auto& idePatch = Engine::IdeHearthfireRuntimePatch::GetSingleton();
        if (idePatch.IsActive()) {
            idePatch.OnPostLoadGame();
            const std::size_t preRevertPatchedCount = idePatch.GetSanityProbe().patchedBranchInfoCount;

            // Advance 3 consecutive dialogue-close rotations across 3 children (wrapping around Child001..Child003)
            idePatch.OnDialogueClosed();
            idePatch.OnDialogueClosed();
            idePatch.OnDialogueClosed();

            // Simulate quickload/save-reload: Revert() must preserve patchedInfoHeads_ & pointer-bound conditions
            idePatch.Revert();
            if (const auto activeSnap = State::WorldStore::GetSingleton().Snapshot()) {
                idePatch.SyncPlayerChildCount(*activeSnap);
            }
            idePatch.OnPostLoadGame();
            idePatch.OnDialogueClosed();

            const auto postReloadProbe = idePatch.GetSanityProbe();
            if (preRevertPatchedCount > 0 && postReloadProbe.patchedBranchInfoCount != preRevertPatchedCount) {
                MARAS_LOG_ERROR(
                    "[SanityScenario8] patchedBranchInfoCount changed across Revert()/OnPostLoadGame ({} -> {})",
                    preRevertPatchedCount, postReloadProbe.patchedBranchInfoCount);
            }
        }

        result.activeDumpPath = ui.DumpStoredData("s8_active");

        // 5. Clean up all S8 test entities and capture s8_cleanup dump
        restoreOnExit.CleanupRuntimeTestEntities();
        result.cleanupDumpPath = ui.DumpStoredData("s8_cleanup");
        result.ok = (!result.preGreetDumpPath.empty() &&
                     !result.activeDumpPath.empty() &&
                     !result.cleanupDumpPath.empty());

        MARAS_LOG_INFO(
            "[SanityScenario8] Completed S8 children/persistence/IDE checks (call1={}, call2={}, call3={}, call4={}, pre='{}', active='{}', cleanup='{}')",
            call1Ev, call2Ev, call3Ev, call4Ev,
            result.preGreetDumpPath, result.activeDumpPath, result.cleanupDumpPath);
        return result;
    }

}  // namespace MARAS::PapyrusInterface
