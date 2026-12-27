#include "maras/app/FertilityLifecycleCoordinator.h"

#include "maras/app/AffectionEventCoordinator.h"
#include "maras/app/AppContext.h"
#include "maras/app/ChildSkyrimNetSuccession.h"
#include "maras/app/FertilityChildNamingCoordinator.h"
#include "maras/app/HouseholdUseCases.h"
#include "maras/app/LineageUseCases.h"
#include "maras/app/PaternityWorkflowCoordinator.h"
#include "maras/app/PersonalHistoryRecorder.h"
#include "maras/domain/lineage/FertilityLifecycleRules.h"
#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FactionReconciler.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/LocalizationService.h"
#include "maras/engine/NamePoolLoader.h"
#include "maras/engine/PackageReconciler.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/StringUtils.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/SessionEpoch.h"
#include "maras/state/WorldStore.h"

#include <algorithm>

namespace MARAS::App {

    namespace {
        [[nodiscard]] RE::Actor* ResolveActorForm(RE::FormID id) {
            if (!HasPhysicalActor(id)) {
                return nullptr;
            }
            if (id == kPlayerFormID) {
                return RE::PlayerCharacter::GetSingleton();
            }
            if (auto* indexed = SpatialWorldIndex::GetSingleton().GetActorFromFormId(id)) {
                return indexed;
            }
            return RE::TESForm::LookupByID<RE::Actor>(id);
        }

        [[nodiscard]] bool IsFemaleActor(RE::Actor* actor) noexcept {
            const auto* base = actor ? actor->GetActorBase() : nullptr;
            return base && (base->GetSex() == RE::SEX::kFemale);
        }
    }  // namespace

    FertilityLifecycleCoordinator& FertilityLifecycleCoordinator::GetSingleton() {
        static FertilityLifecycleCoordinator instance;
        return instance;
    }

    std::string FertilityLifecycleCoordinator::PickNpcChildNameForParents(
        RE::Actor* mother,
        RE::Actor* father,
        bool isFemale) const {
        auto& pool = Engine::NamePoolLoader::GetSingleton();
        if (!pool.IsChildLoaded()) {
            (void)pool.LoadChildNamesFromFile();
        }
        RE::Actor* raceSource = mother;
        if (father && Utils::RandomFloat(0.0f, 1.0f) < 0.5f) {
            raceSource = father;
        }
        std::string picked = raceSource ? pool.GetRandomChildName(raceSource, isFemale, true) : "";
        if (picked.empty() && mother && raceSource != mother) {
            picked = pool.GetRandomChildName(mother, isFemale, true);
        }
        return picked;
    }

    void FertilityLifecycleCoordinator::FinalizeCompletedDeliveryBatch(
        RE::FormID motherId,
        const std::vector<Foundation::ChildId>& bornChildIds) {
        if (motherId == 0 || bornChildIds.empty()) {
            return;
        }

        const RE::FormID firstChildId = bornChildIds.front().raw();
        const auto& lineage = LineageUseCases::GetSingleton();
        const RE::FormID bioFatherId = lineage.GetBioFather(firstChildId);
        const RE::FormID presumedFatherId = lineage.GetMotherPartner(firstChildId);

        const auto affTarget = Domain::Lineage::ResolveFertilityAffectionTarget(
            State::ActorId{ motherId },
            State::ActorId{ presumedFatherId },
            State::ActorId{ bioFatherId });
        if (!affTarget.targetActor.IsNull()) {
            AffectionEventCoordinator::GetSingleton().ApplyChildBirthAffection(
                affTarget.targetActor.raw(),
                static_cast<std::int32_t>(bornChildIds.size()));
        }

        auto& sn = GetSkyrimNetGateway();
        if (sn.IsAvailable()) {
            if (bornChildIds.size() > 1) {
                std::vector<std::uint32_t> rawIds;
                rawIds.reserve(bornChildIds.size());
                for (const auto cid : bornChildIds) {
                    rawIds.push_back(cid.raw());
                }
                sn.EmitChildBirthBatch(motherId, rawIds);
            } else {
                const std::string childName = lineage.GetChildName(firstChildId);
                sn.EmitChildBirth(firstChildId, childName);
            }
        }
    }

    void FertilityLifecycleCoordinator::ApplyGrowUpTransition(
        RE::FormID childId,
        const std::string& childName,
        std::int32_t gender) {
        if (childId == 0) {
            return;
        }

        auto& lineage = LineageUseCases::GetSingleton();
        if (gender >= 0 && gender <= 255) {
            lineage.SetChildGender(childId, static_cast<std::uint8_t>(gender));
        }
        if (!childName.empty()) {
            lineage.UpdateChildName(childId, childName);
        }
        lineage.SetChildStage(childId, Foundation::ChildStage::Child);
        PersonalHistoryRecorder::RecordChildMilestone(childId, "grew_child", childName);

        MARAS_LOG_DEBUG(
            "[Fertility] Child grew up from Newborn to '{}' (ID {:08X}, gender={})",
            childName, childId, gender);

        AffectionEventCoordinator::GetSingleton().ApplyChildMilestoneForParents(childId, "child");

        auto& sn = GetSkyrimNetGateway();
        if (sn.IsAvailable()) {
            sn.EmitChildGrewUp(childId, childName);
        }
    }

    void FertilityLifecycleCoordinator::OnConception(
        std::string_view provider,
        RE::Actor* mother,
        const std::vector<RE::Actor*>& bioFathers,
        std::int32_t trackingOrChildCount,
        float currentGameDay) {
        const auto prov = Domain::Lineage::ParseFertilityProvider(provider);
        if (prov == Domain::Lineage::FertilityProvider::Unknown || !mother) {
            return;
        }

        const RE::FormID motherId = mother->GetFormID();
        const State::ActorId motherActorId{ motherId };
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage || !snap->actors || !snap->relationships) {
            return;
        }

        if (!Domain::Lineage::CanRegisterFertilityConception(*snap, motherActorId, prov)) {
            MARAS_LOG_DEBUG(
                "[Fertility] Mother {:08X} ('{}') already pregnant/carrying newborn for {}, skipping conception.",
                motherId, ActorSvc::GetName(motherId), provider);
            return;
        }

        const RE::FormID presumedFatherId = snap->relationships->GetPrimaryPartner(motherActorId).raw();
        auto& pw = PaternityWorkflowCoordinator::GetSingleton();

        if (prov == Domain::Lineage::FertilityProvider::Fmr) {
            RE::Actor* bioFather = bioFathers.empty() ? nullptr : bioFathers.front();
            const RE::FormID bioFatherId = bioFather ? bioFather->GetFormID() : 0;
            const RE::FormID unbornId = pw.RegisterUnbornChild(motherId, bioFatherId, currentGameDay, true);
            const std::string bioFatherName = bioFather ? ActorSvc::GetName(bioFatherId) : "Unknown";

            MARAS_LOG_INFO(
                "[Fertility][FMR] {} ({:08X}) conceived unborn child {:08X} (index={}, bioFather={}, presumedFather={})",
                ActorSvc::GetName(motherId),
                motherId,
                unbornId,
                trackingOrChildCount,
                bioFatherName,
                presumedFatherId != 0 ? ActorSvc::GetName(presumedFatherId) : "None");

            PersonalHistoryRecorder::RecordChildMilestone(unbornId, "expecting");

            const auto affTarget = Domain::Lineage::ResolveFertilityAffectionTarget(
                motherActorId,
                State::ActorId{ presumedFatherId },
                State::ActorId{ bioFatherId });
            if (!affTarget.targetActor.IsNull()) {
                AffectionEventCoordinator::GetSingleton().ApplyPregnancyConceivedAffection(
                    affTarget.targetActor.raw(), affTarget.isPlayerPregnant);
            }

            auto& sn = GetSkyrimNetGateway();
            if (sn.IsAvailable()) {
                sn.EmitPregnancyAnnounced(
                    motherId,
                    presumedFatherId,
                    bioFatherId,
                    bioFatherName,
                    1);
            }
            return;
        }

        // Beeing Female NG: multi-fetus per-child father list
        std::int32_t nonNullFatherCount = 0;
        for (RE::Actor* candidate : bioFathers) {
            if (candidate) {
                ++nonNullFatherCount;
            }
        }
        const std::int32_t childCount =
            (trackingOrChildCount > 0)
                ? trackingOrChildCount
                : std::max<std::int32_t>(1, nonNullFatherCount);

        RE::FormID fallbackFatherId = 0;
        for (RE::Actor* candidate : bioFathers) {
            if (candidate) {
                fallbackFatherId = candidate->GetFormID();
                break;
            }
        }

        for (std::int32_t i = 0; i < childCount; ++i) {
            RE::FormID fetusFatherId = 0;
            if (static_cast<std::size_t>(i) < bioFathers.size() && bioFathers[static_cast<std::size_t>(i)] != nullptr) {
                fetusFatherId = bioFathers[static_cast<std::size_t>(i)]->GetFormID();
            } else {
                fetusFatherId = fallbackFatherId;
            }

            const bool evaluateStepIn = (i == childCount - 1);
            const RE::FormID unbornId = pw.RegisterUnbornChild(motherId, fetusFatherId, currentGameDay, evaluateStepIn);
            if (unbornId != 0) {
                PersonalHistoryRecorder::RecordChildMilestone(unbornId, "expecting");
            }
            MARAS_LOG_DEBUG(
                "[Fertility][BF] {} ({:08X}) conceived fetus #{}/{} (unborn={:08X}, bioFather={:08X}, presumed={:08X})",
                ActorSvc::GetName(motherId),
                motherId,
                i + 1,
                childCount,
                unbornId,
                fetusFatherId,
                presumedFatherId);
        }

        const RE::FormID primaryBioFatherId =
            (!bioFathers.empty() && bioFathers.front() != nullptr)
                ? bioFathers.front()->GetFormID()
                : fallbackFatherId;

        const auto affTarget = Domain::Lineage::ResolveFertilityAffectionTarget(
            motherActorId,
            State::ActorId{ presumedFatherId },
            State::ActorId{ primaryBioFatherId });
        if (!affTarget.targetActor.IsNull()) {
            AffectionEventCoordinator::GetSingleton().ApplyPregnancyConceivedAffection(
                affTarget.targetActor.raw(), affTarget.isPlayerPregnant);
        }

        auto& sn = GetSkyrimNetGateway();
        if (sn.IsAvailable()) {
            const std::string bioFatherName =
                primaryBioFatherId != 0 ? ActorSvc::GetName(primaryBioFatherId) : "";
            sn.EmitPregnancyAnnounced(
                motherId,
                presumedFatherId,
                primaryBioFatherId,
                bioFatherName,
                childCount);
        }
    }

    void FertilityLifecycleCoordinator::OnProgressStatus(
        std::string_view provider,
        RE::Actor* mother,
        std::int32_t stageOrRank,
        float currentGameDay) {
        const auto prov = Domain::Lineage::ParseFertilityProvider(provider);
        if (prov == Domain::Lineage::FertilityProvider::Unknown || !mother) {
            return;
        }

        const RE::FormID motherId = mother->GetFormID();
        auto& pw = PaternityWorkflowCoordinator::GetSingleton();

        if (prov == Domain::Lineage::FertilityProvider::Fmr) {
            if (Domain::Lineage::IsFmrVisiblePregnancyRank(stageOrRank)) {
                const RE::FormID unbornId = pw.FindUnbornChild(motherId);
                if (unbornId != 0 && pw.IsPregnancySecretForPartner(unbornId)) {
                    MARAS_LOG_INFO(
                        "[Fertility][FMR] {} ({:08X}) reached visible pregnancy stage (rank={}), revealing pregnancy to partner.",
                        ActorSvc::GetName(motherId), motherId, stageOrRank);
                    pw.RevealPregnancyToPartner(unbornId, true);
                }
            }
            return;
        }

        switch (Domain::Lineage::ClassifyBfCycleState(stageOrRank)) {
            case Domain::Lineage::BfCycleStateAction::VisibleTrimesterReveal: {
                const RE::FormID unbornId = pw.FindUnbornChild(motherId);
                if (unbornId != 0 && pw.IsPregnancySecretForPartner(unbornId)) {
                    MARAS_LOG_INFO(
                        "[Fertility][BF] {} ({:08X}) reached visible pregnancy state ({}), revealing pregnancy to partner.",
                        ActorSvc::GetName(motherId), motherId, stageOrRank);
                    pw.RevealPregnancyToPartner(unbornId, true);
                }
                break;
            }
            case Domain::Lineage::BfCycleStateAction::RecoveryDelivery: {
                struct RecoveryBornEntry {
                    RE::FormID childId{ 0 };
                    std::string initialName{};
                    bool isFemale{ false };
                    bool promptNaming{ false };
                };
                std::vector<RecoveryBornEntry> recoveryBorn;

                if (!pw.GetUnbornChildren(motherId).empty()) {
                    auto& pool = Engine::NamePoolLoader::GetSingleton();
                    if (!pool.IsChildLoaded()) {
                        (void)pool.LoadChildNamesFromFile();
                    }

                    auto& lineage = LineageUseCases::GetSingleton();
                    while (!pw.GetUnbornChildren(motherId).empty()) {
                        const bool isFemale = (Utils::RandomFloat(0.0f, 1.0f) < 0.5f);
                        std::string childName = pool.GetRandomChildName(mother, isFemale, true);
                        if (childName.empty()) {
                            childName = "Newborn";
                        }
                        const RE::FormID childId = pw.PromoteUnbornToInfant(motherId, currentGameDay, childName);
                        if (childId == 0) {
                            break;
                        }
                        lineage.SetChildGender(childId, isFemale ? 1 : 0);
                        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                            (void)Domain::Lineage::ApplyAppendBornToDeliveryBatch(
                                ws.lineage.Write(), State::ActorId{ motherId }, State::ChildId{ childId });
                        });

                        bool promptNaming = false;
                        if (const auto snap = State::WorldStore::GetSingleton().Snapshot(); snap) {
                            promptNaming = Domain::Lineage::ShouldPromptBeeingFemaleChildNamingForRecord(
                                *snap, State::ChildId{ childId }, State::ActorId{ motherId });
                        }

                        recoveryBorn.push_back(RecoveryBornEntry{
                            .childId = childId,
                            .initialName = childName,
                            .isFemale = isFemale,
                            .promptNaming = promptNaming,
                        });
                        MARAS_LOG_INFO(
                            "[Fertility][BF] {} ({:08X}) gave birth without spawned baby actor/item (ID {:08X}, name='{}', sex={})",
                            ActorSvc::GetName(motherId), motherId, childId, childName, isFemale ? 1 : 0);
                    }
                }

                std::optional<State::ActiveDeliveryBatch> completed{};
                State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                    completed = Domain::Lineage::ApplyPopDeliveryBatch(
                        ws.lineage.Write(), State::ActorId{ motherId });
                });

                std::vector<RecoveryBornEntry> toPrompt;
                for (auto& entry : recoveryBorn) {
                    if (entry.promptNaming) {
                        toPrompt.push_back(std::move(entry));
                    }
                }

                if (!toPrompt.empty()) {
                    const auto completedIds =
                        completed ? completed->bornChildIds : std::vector<Foundation::ChildId>{};
                    auto& naming = FertilityChildNamingCoordinator::GetSingleton();
                    for (std::size_t idx = 0; idx < toPrompt.size(); ++idx) {
                        const bool isLast = (idx + 1 == toPrompt.size());
                        std::function<void(const std::string&)> onNamed;
                        if (isLast && !completedIds.empty()) {
                            onNamed = [motherId, completedIds](const std::string&) {
                                FertilityLifecycleCoordinator::GetSingleton().FinalizeCompletedDeliveryBatch(
                                    motherId, completedIds);
                            };
                        }
                        naming.PromptBeeingFemaleChildNaming(
                            toPrompt[idx].childId,
                            motherId,
                            toPrompt[idx].isFemale,
                            std::move(toPrompt[idx].initialName),
                            std::move(onNamed));
                    }
                } else if (completed && !completed->bornChildIds.empty()) {
                    FinalizeCompletedDeliveryBatch(motherId, completed->bornChildIds);
                }
                break;
            }
            case Domain::Lineage::BfCycleStateAction::ClearStaleUnborn:
            case Domain::Lineage::BfCycleStateAction::None:
            default:
                break;
        }
    }

    void FertilityLifecycleCoordinator::ReconcileBeeingFemaleUnbornState(
        RE::Actor* mother,
        std::int32_t currentState,
        std::int32_t bfNumChilds,
        float lastBornGameDay,
        float currentGameDay,
        bool bfBirthCountIncreased) {
        if (!mother) {
            return;
        }

        const RE::FormID motherId = mother->GetFormID();
        const State::ActorId motherActorId{ motherId };
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage ||
            !Domain::Lineage::HasExternalFertilityUnbornForMother(*snap->lineage, motherActorId)) {
            return;
        }

        const float earliestConception =
            Domain::Lineage::GetEarliestExternalUnbornConceptionDay(*snap->lineage, motherActorId);
        const bool hasActiveDeliveryBatch =
            snap->lineage->FindActiveDeliveryBatch(motherActorId) != nullptr;

        const auto action = Domain::Lineage::ClassifyBfUnbornReconciliation(
            currentState,
            bfNumChilds,
            lastBornGameDay,
            earliestConception,
            currentGameDay,
            hasActiveDeliveryBatch,
            bfBirthCountIncreased);

        switch (action) {
            case Domain::Lineage::BfCycleStateAction::VisibleTrimesterReveal:
                OnProgressStatus("bf", mother, currentState, currentGameDay);
                break;
            case Domain::Lineage::BfCycleStateAction::RecoveryDelivery:
                MARAS_LOG_INFO(
                    "[Fertility][BF] Reconciling completed pregnancy for {} ({:08X}) (state={}, numChilds={}, lastBorn={:.3f}, conception={:.3f}, batch={}, birthCountUp={}).",
                    ActorSvc::GetName(motherId),
                    motherId,
                    currentState,
                    bfNumChilds,
                    lastBornGameDay,
                    earliestConception,
                    hasActiveDeliveryBatch,
                    bfBirthCountIncreased);
                OnProgressStatus("bf", mother, 8, currentGameDay);
                break;
            case Domain::Lineage::BfCycleStateAction::ClearStaleUnborn: {
                const bool removed =
                    PaternityWorkflowCoordinator::GetSingleton().RemoveUnbornChild(motherId, 0, false);
                if (removed) {
                    MARAS_LOG_INFO(
                        "[Fertility][BF] Cleared stale unborn record(s) for {} ({:08X}) after BF returned to non-pregnant state {} with no birth recorded (conception={:.3f}, now={:.3f}).",
                        ActorSvc::GetName(motherId),
                        motherId,
                        currentState,
                        earliestConception,
                        currentGameDay);
                    GetUiBridgeGateway().SendOverviewData();
                    GetUiBridgeGateway().SendNPCDetail(motherId);
                }
                break;
            }
            case Domain::Lineage::BfCycleStateAction::None:
            default:
                break;
        }
    }

    void FertilityLifecycleCoordinator::ReconcileFmrUnbornState(
        RE::Actor* mother,
        bool isTrackedInFmr,
        float fmrLastConception,
        float fmrBabyAdded,
        float fmrLastBirth,
        std::int32_t fmrImmersiveRank,
        RE::Actor* fmrLastFather,
        float currentGameDay) {
        if (!mother) {
            return;
        }

        const RE::FormID motherId = mother->GetFormID();
        const State::ActorId motherActorId{ motherId };
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage ||
            !Domain::Lineage::HasExternalFertilityUnbornForMother(*snap->lineage, motherActorId)) {
            return;
        }

        const float earliestConception =
            Domain::Lineage::GetEarliestExternalUnbornConceptionDay(*snap->lineage, motherActorId);

        const auto action = Domain::Lineage::ClassifyFmrUnbornReconciliation(
            isTrackedInFmr,
            fmrLastConception,
            fmrBabyAdded,
            fmrLastBirth,
            fmrImmersiveRank,
            earliestConception,
            currentGameDay);

        switch (action) {
            case Domain::Lineage::FmrUnbornReconciliationAction::VisiblePregnancyReveal:
                OnProgressStatus("fmr", mother, fmrImmersiveRank, currentGameDay);
                break;
            case Domain::Lineage::FmrUnbornReconciliationAction::PromoteToInfant:
                MARAS_LOG_INFO(
                    "[Fertility][FMR] Reconciling completed pregnancy for {} ({:08X}) (babyAdded={:.3f}, lastBirth={:.3f}, conception={:.3f}).",
                    ActorSvc::GetName(motherId),
                    motherId,
                    fmrBabyAdded,
                    fmrLastBirth,
                    earliestConception);
                OnBirth("fmr", mother, fmrLastFather, "Newborn", 2, currentGameDay);
                break;
            case Domain::Lineage::FmrUnbornReconciliationAction::ClearStaleUnborn: {
                const bool removed =
                    PaternityWorkflowCoordinator::GetSingleton().RemoveUnbornChild(motherId, 0, false);
                if (removed) {
                    MARAS_LOG_INFO(
                        "[Fertility][FMR] Cleared stale unborn record(s) for {} ({:08X}) after FMR showed no active pregnancy or birth (tracked={}, conception={:.3f}, now={:.3f}).",
                        ActorSvc::GetName(motherId),
                        motherId,
                        isTrackedInFmr,
                        earliestConception,
                        currentGameDay);
                    GetUiBridgeGateway().SendOverviewData();
                    GetUiBridgeGateway().SendNPCDetail(motherId);
                }
                break;
            }
            case Domain::Lineage::FmrUnbornReconciliationAction::None:
            default:
                break;
        }
    }

    std::vector<RE::Actor*> FertilityLifecycleCoordinator::GetExternalFertilityUnbornMothers() const {
        std::vector<RE::Actor*> result;
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage) {
            return result;
        }
        const auto motherIds = Domain::Lineage::CollectExternalFertilityUnbornMothers(*snap->lineage);
        result.reserve(motherIds.size());
        for (const State::ActorId mid : motherIds) {
            if (RE::Actor* actor = ResolveActorForm(mid.raw()); actor && !actor->IsDeleted()) {
                result.push_back(actor);
            }
        }
        return result;
    }

    std::vector<RE::Actor*> FertilityLifecycleCoordinator::GetExternalFertilityNewbornMothers() const {
        std::vector<RE::Actor*> result;
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage) {
            return result;
        }
        const auto motherIds = Domain::Lineage::CollectExternalFertilityNewbornMothers(*snap->lineage);
        result.reserve(motherIds.size());
        for (const State::ActorId mid : motherIds) {
            if (RE::Actor* actor = ResolveActorForm(mid.raw()); actor && !actor->IsDeleted()) {
                result.push_back(actor);
            }
        }
        return result;
    }

    std::int32_t FertilityLifecycleCoordinator::PromoteFmrWandererInfantForSpawn(
        RE::Actor* childActor,
        const std::string& childName,
        const std::vector<RE::Actor*>& stillCarryingMothers) {
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage) {
            return 0;
        }

        std::vector<State::ActorId> excluded;
        excluded.reserve(stillCarryingMothers.size());
        for (RE::Actor* m : stillCarryingMothers) {
            if (m && !m->IsDeleted()) {
                excluded.emplace_back(m->GetFormID());
            }
        }

        const State::ChildId infantCid =
            Domain::Lineage::FindFmrWandererInfantForSpawn(*snap, excluded);
        if (infantCid.IsNull()) {
            return 0;
        }

        std::string resolvedName = childName;
        if (resolvedName.empty() && childActor) {
            if (const char* disp = childActor->GetDisplayFullName(); disp && *disp) {
                resolvedName = disp;
            }
        }
        std::int32_t sex = -1;
        if (childActor) {
            if (const auto* base = childActor->GetActorBase()) {
                sex = (base->GetSex() == RE::SEX::kFemale) ? 1 : 0;
            }
        }

        ApplyGrowUpTransition(infantCid.raw(), resolvedName, sex);
        return static_cast<std::int32_t>(infantCid.raw());
    }

    void FertilityLifecycleCoordinator::TriggerExternalFertilityUnbornReconciliationIfNeeded() const {
        const auto& cache = FormCache::GetSingleton();
        const bool hasBf = cache.HasBeeingFemale();
        const bool hasFmr = !hasBf && cache.HasFmr();
        if (!hasBf && !hasFmr) {
            return;
        }
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage ||
            Domain::Lineage::CollectExternalFertilityUnbornMothers(*snap->lineage).empty()) {
            return;
        }
        if (auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton()) {
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> nullCb;
            auto args = RE::MakeFunctionArguments();
            const char* scriptName = hasBf ? "TTM_ServiceFertilityBF" : "TTM_ServiceFertilityFMR";
            vm->DispatchStaticCall(scriptName, "ReconcileUnbornMothers", args, nullCb);
        }
    }

    void FertilityLifecycleCoordinator::OnLaborStarted(
        RE::Actor* mother,
        std::int32_t childCount,
        RE::Actor* fallbackFather,
        float currentGameDay) {
        if (!mother) {
            return;
        }

        const RE::FormID motherId = mother->GetFormID();
        Domain::Lineage::BeginLaborBatchOutcome outcome{};
        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            outcome = Domain::Lineage::ApplyBeginLaborBatch(
                ws.lineage.Write(),
                State::ActorId{ motherId },
                childCount,
                currentGameDay);
        });

        if (!outcome.startedNewBatch) {
            MARAS_LOG_INFO(
                "[Fertility][BF] Mother {} ({:08X}) labor event continues ongoing labor ({} children).",
                ActorSvc::GetName(motherId), motherId, outcome.totalCount);
            return;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        RE::FormID presumedFatherId =
            (snap && snap->relationships)
                ? snap->relationships->GetPrimaryPartner(State::ActorId{ motherId }).raw()
                : 0;
        if (presumedFatherId == 0 && fallbackFather) {
            presumedFatherId = fallbackFather->GetFormID();
        }

        MARAS_LOG_INFO(
            "[Fertility][BF] Mother {} ({:08X}) entered labor (count={}).",
            ActorSvc::GetName(motherId), motherId, outcome.totalCount);

        auto& sn = GetSkyrimNetGateway();
        if (sn.IsAvailable()) {
            sn.EmitLaborStarted(motherId, presumedFatherId, outcome.totalCount);
        }
    }

    void FertilityLifecycleCoordinator::OnBirth(
        std::string_view provider,
        RE::Actor* mother,
        RE::Actor* bioFather,
        const std::string& childName,
        std::int32_t babySex,
        float currentGameDay) {
        const auto prov = Domain::Lineage::ParseFertilityProvider(provider);
        if (prov == Domain::Lineage::FertilityProvider::Unknown || !mother) {
            return;
        }

        const RE::FormID motherId = mother->GetFormID();
        const RE::FormID initialBioFatherId = bioFather ? bioFather->GetFormID() : 0;
        const std::string effectiveName = childName.empty() ? "Newborn" : childName;
        auto& pw = PaternityWorkflowCoordinator::GetSingleton();
        auto& lineage = LineageUseCases::GetSingleton();

        if (prov == Domain::Lineage::FertilityProvider::Fmr) {
            const RE::FormID unbornId = pw.FindUnbornChild(motherId);
            RE::FormID childId = 0;
            if (unbornId != 0) {
                childId = pw.PromoteUnbornToInfant(motherId, currentGameDay, effectiveName, initialBioFatherId);
            } else {
                const auto snap = State::WorldStore::GetSingleton().Snapshot();
                if (snap && snap->lineage &&
                    Domain::Lineage::HasDuplicateFmrNewbornInfant(*snap->lineage, State::ActorId{ motherId })) {
                    MARAS_LOG_WARN(
                        "[Fertility][FMR] Mother {} ({:08X}) already has an active infant. Skipping duplicate birth registration.",
                        ActorSvc::GetName(motherId), motherId);
                    return;
                }
                const RE::FormID presumedFatherId =
                    (snap && snap->relationships)
                        ? snap->relationships->GetPrimaryPartner(State::ActorId{ motherId }).raw()
                        : 0;
                childId = pw.RegisterFertilityChild(
                    0, motherId, presumedFatherId, initialBioFatherId, 0.0f, currentGameDay, effectiveName);
            }

            if (childId == 0) {
                return;
            }

            const RE::FormID effectiveBioFatherId =
                initialBioFatherId != 0 ? initialBioFatherId : lineage.GetBioFather(childId);
            const RE::FormID presumedFatherId = lineage.GetMotherPartner(childId);

            MARAS_LOG_INFO(
                "[Fertility][FMR] Promoted/registered newborn {:08X} for mother {} ({:08X}) (bioFather={:08X}, presumedFather={:08X}).",
                childId, ActorSvc::GetName(motherId), motherId, effectiveBioFatherId, presumedFatherId);

            PersonalHistoryRecorder::RecordChildMilestone(childId, "born", effectiveName);

            const auto affTarget = Domain::Lineage::ResolveFertilityAffectionTarget(
                State::ActorId{ motherId },
                State::ActorId{ presumedFatherId },
                State::ActorId{ effectiveBioFatherId });
            if (!affTarget.targetActor.IsNull()) {
                AffectionEventCoordinator::GetSingleton().ApplyChildBirthAffection(affTarget.targetActor.raw(), 1);
            }

            auto& sn = GetSkyrimNetGateway();
            if (sn.IsAvailable()) {
                sn.EmitChildBirth(childId, effectiveName);
            }
            return;
        }

        // Beeing Female NG: match unborn by father (correcting Baby NTR if needed), promote, batch
        const std::int32_t normalizedSex = (babySex == 0 || babySex == 1) ? babySex : 2;
        RE::FormID childId = 0;
        bool fromUnborn = false;

        if (const auto snap = State::WorldStore::GetSingleton().Snapshot(); snap && snap->lineage) {
            if (!snap->lineage->GetUnbornOfMother(State::ActorId{ motherId }).empty()) {
                const auto correctionTarget = Domain::Lineage::ResolveBabyNtrCorrectionTarget(
                    *snap->lineage, State::ActorId{ motherId }, State::ActorId{ initialBioFatherId });
                if (!correctionTarget.IsNull() && initialBioFatherId != 0) {
                    lineage.SetBioFather(
                        correctionTarget.raw(),
                        initialBioFatherId,
                        /*initializePartnerSecretIfDifferent=*/true);
                }
                childId = pw.PromoteUnbornToInfant(motherId, currentGameDay, effectiveName, initialBioFatherId);
                fromUnborn = (childId != 0);
            }
        }

        if (childId == 0) {
            const auto snap = State::WorldStore::GetSingleton().Snapshot();
            const RE::FormID presumedFatherId =
                (snap && snap->relationships)
                    ? snap->relationships->GetPrimaryPartner(State::ActorId{ motherId }).raw()
                    : 0;
            childId = pw.RegisterFertilityChild(
                0, motherId, presumedFatherId, initialBioFatherId, 0.0f, currentGameDay, effectiveName);
        }

        if (childId == 0) {
            return;
        }

        lineage.SetChildGender(childId, static_cast<std::uint8_t>(normalizedSex));

        const RE::FormID effectiveBioFatherId =
            initialBioFatherId != 0 ? initialBioFatherId : lineage.GetBioFather(childId);

        MARAS_LOG_INFO(
            "[Fertility][BF] Born newborn {:08X} ('{}', sex={}) for mother {} ({:08X}) (bioFather={:08X}).",
            childId, effectiveName, normalizedSex, ActorSvc::GetName(motherId), motherId, effectiveBioFatherId);

        PersonalHistoryRecorder::RecordChildMilestone(childId, "born", effectiveName);

        Domain::Lineage::RecordDeliveredChildOutcome outcome{};
        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            outcome = Domain::Lineage::ApplyRecordDeliveredChild(
                ws.lineage.Write(),
                State::ActorId{ motherId },
                State::ChildId{ childId },
                fromUnborn);
        });

        bool promptNaming = false;
        if (const auto snap = State::WorldStore::GetSingleton().Snapshot(); snap) {
            promptNaming = Domain::Lineage::ShouldPromptBeeingFemaleChildNamingForRecord(
                *snap, State::ChildId{ childId }, State::ActorId{ motherId }, State::ActorId{ effectiveBioFatherId });
        }

        if (outcome.batchCompleted) {
            if (promptNaming) {
                auto completedIds = outcome.completedChildIds;
                FertilityChildNamingCoordinator::GetSingleton().PromptBeeingFemaleChildNaming(
                    childId,
                    motherId,
                    normalizedSex == 1,
                    effectiveName,
                    [motherId, completedIds = std::move(completedIds)](const std::string&) {
                        FertilityLifecycleCoordinator::GetSingleton().FinalizeCompletedDeliveryBatch(
                            motherId, completedIds);
                    });
            } else {
                FinalizeCompletedDeliveryBatch(motherId, outcome.completedChildIds);
            }
        } else {
            if (promptNaming) {
                FertilityChildNamingCoordinator::GetSingleton().PromptBeeingFemaleChildNaming(
                    childId,
                    motherId,
                    normalizedSex == 1,
                    effectiveName);
            }
            if (auto& sn = GetSkyrimNetGateway(); sn.IsAvailable()) {
                sn.EmitLaborProgress(motherId, outcome.bornSoFar, outcome.laborTotal);
            }
        }
    }

    void FertilityLifecycleCoordinator::OnPregnancyLoss(
        std::string_view provider,
        RE::Actor* mother,
        RE::Actor* bioFather,
        const std::string& reason,
        bool requireRemovedRecord) {
        const auto prov = Domain::Lineage::ParseFertilityProvider(provider);
        if (prov == Domain::Lineage::FertilityProvider::Unknown || !mother) {
            return;
        }

        const RE::FormID motherId = mother->GetFormID();
        RE::FormID bioFatherId = bioFather ? bioFather->GetFormID() : 0;
        const std::string lossReason = reason.empty() ? "miscarriage" : reason;

        auto& pw = PaternityWorkflowCoordinator::GetSingleton();
        auto& lineage = LineageUseCases::GetSingleton();

        if (bioFatherId == 0) {
            if (const RE::FormID unbornId = pw.FindUnbornChild(motherId); unbornId != 0) {
                bioFatherId = lineage.GetBioFather(unbornId);
            }
        }

        const bool filterByFather =
            (prov == Domain::Lineage::FertilityProvider::BeeingFemale && lossReason == "stillbirth" && bioFatherId != 0);
        const RE::FormID filterFatherArg = filterByFather ? bioFatherId : 0;

        bool wasSecretPregnancy = false;
        bool wasSecretForBioFather = false;
        if (const auto preLossSnap = State::WorldStore::GetSingleton().Snapshot(); preLossSnap && preLossSnap->lineage) {
            for (const auto cid : preLossSnap->lineage->GetUnbornOfMother(State::ActorId{ motherId })) {
                if (const auto* unbornRec = preLossSnap->lineage->FindChild(cid)) {
                    if (unbornRec->paternitySecret.isPregnancySecretForPartner &&
                        !unbornRec->paternitySecret.discovered &&
                        !unbornRec->paternitySecret.discoveredByPartner) {
                        wasSecretPregnancy = true;
                    }
                    if (unbornRec->paternitySecret.isSecretForBioFather &&
                        !unbornRec->paternitySecret.discovered &&
                        !unbornRec->paternitySecret.discoveredByBioFather) {
                        wasSecretForBioFather = true;
                    }
                }
            }
        }

        const bool preserveDeliveryBatch = (prov == Domain::Lineage::FertilityProvider::BeeingFemale);
        bool removed = false;
        if (requireRemovedRecord || pw.IsNPCPregnant(motherId) || pw.FindUnbornChild(motherId) != 0) {
            removed = pw.RemoveUnbornChild(motherId, filterFatherArg, preserveDeliveryBatch);
        }

        if (!requireRemovedRecord || removed) {
            MARAS_LOG_INFO(
                "[Fertility] Pregnancy lost for {} ({:08X}, reason='{}').",
                ActorSvc::GetName(motherId), motherId, lossReason);

            const auto snap = State::WorldStore::GetSingleton().Snapshot();
            const RE::FormID presumedFatherId =
                (snap && snap->relationships)
                    ? snap->relationships->GetPrimaryPartner(State::ActorId{ motherId }).raw()
                    : 0;

            const auto lossSecrecy = wasSecretPregnancy
                ? State::PersonalHistorySecrecy::PrivateSecret
                : State::PersonalHistorySecrecy::Public;
            PersonalHistoryRecorder::RecordLifeEvent(motherId, "pregnancy_lost", 0, lossReason, {}, lossSecrecy);
            if (!wasSecretPregnancy && presumedFatherId != 0 && presumedFatherId != motherId) {
                PersonalHistoryRecorder::RecordLifeEvent(
                    presumedFatherId, "pregnancy_lost", motherId, lossReason, {}, State::PersonalHistorySecrecy::Public);
            }
            if (!wasSecretPregnancy && !wasSecretForBioFather &&
                bioFatherId != 0 && bioFatherId != motherId && bioFatherId != presumedFatherId) {
                PersonalHistoryRecorder::RecordLifeEvent(
                    bioFatherId, "pregnancy_lost", motherId, lossReason, {}, State::PersonalHistorySecrecy::Public);
            }

            const auto affTarget = Domain::Lineage::ResolveFertilityAffectionTarget(
                State::ActorId{ motherId },
                State::ActorId{ presumedFatherId },
                State::ActorId{ bioFatherId });
            if (!affTarget.targetActor.IsNull()) {
                AffectionEventCoordinator::GetSingleton().ApplyPregnancyLostAffection(
                    affTarget.targetActor.raw(), lossReason);
            }

            auto& sn = GetSkyrimNetGateway();
            if (sn.IsAvailable()) {
                const auto eventPartner = Domain::Lineage::ResolveFertilityEventPartner(
                    State::ActorId{ presumedFatherId }, State::ActorId{ bioFatherId });
                sn.EmitPregnancyLost(motherId, eventPartner.raw(), lossReason);
            }
        }

        if (prov == Domain::Lineage::FertilityProvider::BeeingFemale &&
            pw.GetUnbornChildren(motherId).empty()) {
            std::optional<State::ActiveDeliveryBatch> completed{};
            State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                completed = Domain::Lineage::ApplyPopDeliveryBatch(
                    ws.lineage.Write(), State::ActorId{ motherId });
            });
            if (completed && !completed->bornChildIds.empty()) {
                FinalizeCompletedDeliveryBatch(motherId, completed->bornChildIds);
            }
        }
    }

    void FertilityLifecycleCoordinator::OnBabyDeath(
        std::string_view provider,
        RE::Actor* mother,
        const std::string& cause) {
        const auto prov = Domain::Lineage::ParseFertilityProvider(provider);
        if (prov == Domain::Lineage::FertilityProvider::Unknown || !mother) {
            return;
        }

        const RE::FormID motherId = mother->GetFormID();
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage) {
            return;
        }

        const auto infantCid = Domain::Lineage::FindSyntheticInfantForSpawn(
            *snap->lineage, State::ActorId{ motherId }, "Newborn");
        if (infantCid.IsNull()) {
            MARAS_LOG_DEBUG(
                "[Fertility] OnBabyDeath ({}) for mother {} ({:08X}, cause='{}') found no synthetic Infant.",
                provider,
                ActorSvc::GetName(motherId),
                motherId,
                cause);
            return;
        }

        const RE::FormID infantId = infantCid.raw();
        MARAS_LOG_INFO(
            "[Fertility] Infant {:08X} of mother {} ({:08X}) died (provider={}, cause='{}').",
            infantId,
            ActorSvc::GetName(motherId),
            motherId,
            provider,
            cause);
        (void)LineageUseCases::GetSingleton().RecordActorDeath(infantId, 0, false);
    }

    void FertilityLifecycleCoordinator::OnChildGrewUp(
        RE::Actor* mother,
        const std::string& childName,
        std::int32_t gender,
        bool isNpcNpc,
        RE::Actor* fatherHint) {
        if (!mother) {
            MARAS_LOG_WARN("[Fertility][FMR] OnChildGrewUp called with no mother.");
            return;
        }

        const RE::FormID motherId = mother->GetFormID();
        const RE::FormID fatherHintId = fatherHint ? fatherHint->GetFormID() : 0;
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage) {
            return;
        }

        const auto growPlan = Domain::Lineage::PlanFmrChildGrowUpTarget(
            *snap,
            State::ActorId{ motherId },
            childName,
            isNpcNpc,
            State::ActorId{ fatherHintId });

        if (growPlan.action == Domain::Lineage::FmrGrowUpTargetAction::None) {
            MARAS_LOG_DEBUG(
                "[Fertility][FMR] OnChildGrewUp skipped for mother {} ({:08X}) ('{}') — already registered or invalid.",
                ActorSvc::GetName(motherId), motherId, childName);
            return;
        }

        std::int32_t resolvedGender = gender;
        std::string resolvedName = childName;
        if (isNpcNpc) {
            if (resolvedGender < 0 || resolvedGender > 1) {
                resolvedGender = (Utils::RandomFloat(0.0f, 1.0f) < 0.5f) ? 0 : 1;
            }
            if (resolvedName.empty()) {
                RE::Actor* effectiveFather = fatherHint;
                if (!effectiveFather && !growPlan.existingChildId.IsNull()) {
                    const RE::FormID bioFatherId =
                        LineageUseCases::GetSingleton().GetBioFather(growPlan.existingChildId.raw());
                    effectiveFather = ResolveActorForm(bioFatherId);
                }
                if (!effectiveFather && !growPlan.bioFather.IsNull() &&
                    !growPlan.bioFather.IsUnknownFather()) {
                    effectiveFather = ResolveActorForm(growPlan.bioFather.raw());
                }
                resolvedName = PickNpcChildNameForParents(mother, effectiveFather, resolvedGender == 1);
                if (resolvedName.empty()) {
                    resolvedName = (resolvedGender == 1) ? "Daughter" : "Son";
                }
            }
        }

        RE::FormID targetChildId = growPlan.existingChildId.raw();
        auto& pw = PaternityWorkflowCoordinator::GetSingleton();
        if (growPlan.action == Domain::Lineage::FmrGrowUpTargetAction::PromoteExistingUnborn) {
            const float currentGameDay = []() {
                if (auto* cal = RE::Calendar::GetSingleton()) {
                    return cal->GetDaysPassed();
                }
                return 0.0f;
            }();
            targetChildId = pw.PromoteUnbornToInfant(motherId, currentGameDay, "Newborn", fatherHintId);
            MARAS_LOG_INFO(
                "[Fertility][FMR] Recovered missing newborn by promoting Unborn {:08X} -> Infant {:08X} for mother {} ({:08X}) ('{}').",
                growPlan.existingChildId.raw(),
                targetChildId,
                ActorSvc::GetName(motherId),
                motherId,
                resolvedName);
        } else if (growPlan.action == Domain::Lineage::FmrGrowUpTargetAction::CreateFallbackChild) {
            const std::string fallbackName = resolvedName.empty() ? "Newborn" : resolvedName;
            targetChildId = pw.RegisterFertilityChild(
                0,
                motherId,
                growPlan.presumedFather.raw(),
                growPlan.bioFather.raw(),
                0.0f,
                0.0f,
                fallbackName);
            MARAS_LOG_INFO(
                "[Fertility][FMR] Newborn synthetic record for mother {} ({:08X}) ('{}') was missing — created fallback child {:08X} (bioFather={:08X}, presumedFather={:08X}).",
                ActorSvc::GetName(motherId),
                motherId,
                fallbackName,
                targetChildId,
                growPlan.bioFather.raw(),
                growPlan.presumedFather.raw());
        }

        if (targetChildId == 0) {
            MARAS_LOG_WARN(
                "[Fertility][FMR] Failed to resolve or create child record for mother {} ({:08X}) ('{}').",
                ActorSvc::GetName(motherId), motherId, resolvedName);
            return;
        }

        ApplyGrowUpTransition(targetChildId, resolvedName, resolvedGender);
    }

    void FertilityLifecycleCoordinator::OnChildGrewUpActor(
        RE::Actor* childActor,
        const std::string& childName) {
        if (!childActor) {
            return;
        }

        const RE::FormID childId = childActor->GetFormID();
        const std::string resolvedName = childName.empty() ? ActorSvc::GetName(childId) : childName;
        PersonalHistoryRecorder::RecordChildMilestone(childId, "grew_child", resolvedName);
        AffectionEventCoordinator::GetSingleton().ApplyChildMilestoneForParents(childId, "child");

        auto& sn = GetSkyrimNetGateway();
        if (sn.IsAvailable()) {
            sn.EmitChildGrewUp(childId, resolvedName);
        }
    }

    void FertilityLifecycleCoordinator::OnChildSentToTraining(
        const std::string& childName,
        const std::string& trainingLocation,
        const std::string& className) {
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage) {
            return;
        }

        const auto childCid = Domain::Lineage::FindSyntheticChildByName(*snap->lineage, State::ActorId{}, childName);
        if (childCid.IsNull()) {
            return;
        }

        const RE::FormID childId = childCid.raw();
        auto& lineage = LineageUseCases::GetSingleton();
        lineage.SetChildTrainingLocation(childId, trainingLocation);
        const auto entry = lineage.GetChildEntry(childId);
        if (entry && entry->stage != Foundation::ChildStage::Training) {
            lineage.SetChildStage(childId, Foundation::ChildStage::Training);
        }

        MARAS_LOG_INFO(
            "[Fertility][FMR] Child '{}' ({:08X}) sent to training at '{}' ({}).",
            childName, childId, trainingLocation, className);

        PersonalHistoryRecorder::RecordChildMilestone(childId, "sent_to_training", trainingLocation, className);
        AffectionEventCoordinator::GetSingleton().ApplyChildMilestoneForParents(childId, "training");

        auto& sn = GetSkyrimNetGateway();
        if (sn.IsAvailable()) {
            sn.EmitChildSentToTraining(childId, childName, trainingLocation);
        }
    }

    void FertilityLifecycleCoordinator::OnChildFinishedTraining(const std::string& childName) {
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage) {
            return;
        }

        const auto childCid = Domain::Lineage::FindSyntheticChildByName(*snap->lineage, State::ActorId{}, childName);
        if (childCid.IsNull()) {
            return;
        }

        const RE::FormID childId = childCid.raw();
        auto& lineage = LineageUseCases::GetSingleton();
        const auto entry = lineage.GetChildEntry(childId);
        if (!entry || entry->stage == Foundation::ChildStage::Adult) {
            return;
        }

        lineage.SetChildStage(childId, Foundation::ChildStage::Adult);
        MARAS_LOG_INFO(
            "[Fertility][FMR] Child '{}' ({:08X}) finished training, became adult.",
            childName, childId);

        PersonalHistoryRecorder::RecordChildMilestone(
            childId, "became_adult", entry->trainingLocation,
            std::string(lineage.GetTrainingClassName(entry->trainingClassIndex)));
        AffectionEventCoordinator::GetSingleton().ApplyChildMilestoneForParents(childId, "adult");

        auto& sn = GetSkyrimNetGateway();
        if (sn.IsAvailable()) {
            sn.EmitChildBecameAdult(childId, childName);
        }
    }

    void FertilityLifecycleCoordinator::OnAdultChildSpawned(
        std::string_view provider,
        RE::Actor* adultActor,
        RE::Actor* oldChildActor,
        RE::Actor* motherHint,
        RE::Actor* fatherHint,
        const std::string& childName,
        bool allowFallbackToAdultId,
        bool fireEvent) {
        const auto prov = Domain::Lineage::ParseFertilityProvider(provider);
        if (prov == Domain::Lineage::FertilityProvider::Unknown || !adultActor) {
            return;
        }

        const RE::FormID adultId = adultActor->GetFormID();
        const std::string resolvedName = childName.empty() ? ActorSvc::GetName(adultId) : childName;
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage) {
            return;
        }

        const auto plan = Domain::Lineage::ResolveAdultGraduationSource(
            *snap->lineage,
            State::ActorId{ adultId },
            State::ActorId{ oldChildActor ? oldChildActor->GetFormID() : 0 },
            State::ActorId{ motherHint ? motherHint->GetFormID() : 0 },
            State::ActorId{ fatherHint ? fatherHint->GetFormID() : 0 },
            resolvedName,
            allowFallbackToAdultId);

        if (plan.previousId.IsNull() || plan.alreadyAdultSameActor) {
            return;
        }

        MARAS_LOG_INFO(
            "[Fertility] Promoting child record {:08X} -> adult actor '{}' ({:08X})",
            plan.previousId.raw(), resolvedName, adultId);

        auto& lineage = LineageUseCases::GetSingleton();
        lineage.RegisterChildActor(
            adultId,
            0,
            0,
            0,
            plan.bioMother.raw(),
            plan.bioFather.raw(),
            static_cast<std::int32_t>(plan.previousId.raw()),
            static_cast<std::uint8_t>(Foundation::ChildStage::Adult),
            std::nullopt,
            true);

        if (fireEvent && plan.previousStage != Foundation::ChildStage::Adult) {
            AffectionEventCoordinator::GetSingleton().ApplyChildMilestoneForParents(adultId, "adult");
            auto& sn = GetSkyrimNetGateway();
            if (sn.IsAvailable()) {
                sn.EmitChildBecameAdult(adultId, resolvedName);
            }
        }
    }

    std::int32_t FertilityLifecycleCoordinator::FindInfantForSpawn(
        RE::Actor* mother,
        const std::string& childName,
        RE::Actor* bioFather) const {
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage) {
            return 0;
        }
        const auto cid = Domain::Lineage::FindSyntheticInfantForSpawn(
            *snap->lineage,
            State::ActorId{ mother ? mother->GetFormID() : 0 },
            childName,
            State::ActorId{ bioFather ? bioFather->GetFormID() : 0 });
        return static_cast<std::int32_t>(cid.raw());
    }

    std::int32_t FertilityLifecycleCoordinator::ResolveFertilitySpawnSyntheticId(
        RE::Actor* childActor,
        RE::Actor* bioMother,
        RE::Actor* bioFather,
        std::int32_t existingSyntheticId,
        float dob,
        const std::string& childName) {
        if (!childActor) {
            return 0;
        }
        if (existingSyntheticId != 0) {
            return existingSyntheticId;
        }

        const RE::FormID bioMotherId = bioMother ? bioMother->GetFormID() : 0;
        const RE::FormID bioFatherId = bioFather ? bioFather->GetFormID() : 0;
        if (bioMotherId == 0) {
            return 0;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        const RE::FormID presumedFatherId =
            (snap && snap->relationships)
                ? snap->relationships->GetPrimaryPartner(State::ActorId{ bioMotherId }).raw()
                : 0;

        const std::string resolvedName =
            childName.empty() ? ActorSvc::GetName(childActor->GetFormID()) : childName;

        const RE::FormID createdId = PaternityWorkflowCoordinator::GetSingleton().RegisterFertilityChild(
            0, bioMotherId, presumedFatherId, bioFatherId, dob, dob, resolvedName);
        return static_cast<std::int32_t>(createdId);
    }

    bool FertilityLifecycleCoordinator::RegisterNpcFertilityChildSpawn(
        RE::Actor* childActor,
        std::int32_t childId,
        RE::Actor* bioMother,
        RE::Actor* bioFather,
        std::int32_t stage,
        bool isMigrating) {
        if (!childActor) {
            return false;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage || !snap->relationships) {
            return false;
        }

        const auto clampedStageVal = std::clamp<std::int32_t>(
            stage,
            static_cast<std::int32_t>(Foundation::ChildStage::Infant),
            static_cast<std::int32_t>(Foundation::ChildStage::Adult));
        const auto childStage = static_cast<Foundation::ChildStage>(clampedStageVal);

        const auto plan = Domain::Lineage::PlanSpawnedChildLineage(
            *snap,
            State::ChildId{ static_cast<RE::FormID>(childId) },
            State::ActorId{ bioMother ? bioMother->GetFormID() : 0 },
            State::ActorId{ bioFather ? bioFather->GetFormID() : 0 },
            childStage);

        if (plan.isPlayerChild) {
            return false;
        }

        const RE::FormID houseLoc = (stage < 4 && !plan.tenantHouseLookupActor.IsNull())
            ? HouseholdUseCases::GetSingleton().GetTenantHouseFormID(plan.tenantHouseLookupActor.raw())
            : 0;
        const auto clampedStage = static_cast<std::uint8_t>(clampedStageVal);

        LineageUseCases::GetSingleton().RegisterChildActor(
            childActor->GetFormID(),
            plan.npcGuardianA.raw(),
            plan.npcGuardianB.raw(),
            houseLoc,
            plan.bioMother.raw(),
            plan.bioFather.raw(),
            childId,
            clampedStage,
            std::nullopt,
            !isMigrating);

        childActor->EvaluatePackage();
        MARAS_LOG_INFO(
            "[Fertility] Registered NPC spawned child '{}' ({:08X}) from ID {:08X} (guardians={:08X},{:08X}).",
            ActorSvc::GetName(childActor->GetFormID()),
            childActor->GetFormID(),
            static_cast<RE::FormID>(childId),
            plan.npcGuardianA.raw(),
            plan.npcGuardianB.raw());
        return true;
    }

    RE::Actor* FertilityLifecycleCoordinator::GetFertilitySpawnCoSpouse(
        std::int32_t childId,
        RE::Actor* bioMother,
        RE::Actor* bioFather) const {
        if (childId == 0 && !bioMother && !bioFather) {
            return nullptr;
        }
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage || !snap->relationships) {
            return nullptr;
        }

        const auto plan = Domain::Lineage::PlanSpawnedChildLineage(
            *snap,
            State::ChildId{ static_cast<RE::FormID>(childId) },
            State::ActorId{ bioMother ? bioMother->GetFormID() : 0 },
            State::ActorId{ bioFather ? bioFather->GetFormID() : 0 });
        if (plan.coSpouse.IsNull()) {
            return nullptr;
        }
        return ResolveActorForm(plan.coSpouse.raw());
    }

    std::int32_t FertilityLifecycleCoordinator::MigrateCompletedFmrNpcChild(
        RE::Actor* mother,
        RE::Actor* father,
        float conceptionTime,
        float birthTime) {
        if (!mother) {
            return 0;
        }

        const RE::FormID motherId = mother->GetFormID();
        const RE::FormID fatherId = father ? father->GetFormID() : 0;
        const std::string placeholderName = ActorSvc::GetName(motherId) + "'s Child";

        const RE::FormID childId = PaternityWorkflowCoordinator::GetSingleton().RegisterFertilityChild(
            0, motherId, 0, fatherId, conceptionTime, birthTime, placeholderName);
        if (childId == 0) {
            return 0;
        }

        const std::int32_t gender = (Utils::RandomFloat(0.0f, 1.0f) < 0.5f) ? 0 : 1;
        std::string childName = PickNpcChildNameForParents(mother, father, gender == 1);
        if (childName.empty()) {
            childName = placeholderName;
        }

        auto& lineage = LineageUseCases::GetSingleton();
        lineage.SetChildStage(childId, Foundation::ChildStage::Child);
        lineage.SetChildGender(childId, static_cast<std::uint8_t>(gender));
        lineage.UpdateChildName(childId, childName);

        MARAS_LOG_INFO(
            "[Fertility][FMR] Migrated completed NPC-NPC birth: mother={} ({:08X}), father={:08X}, child='{}' ({:08X}).",
            ActorSvc::GetName(motherId), motherId, fatherId, childName, childId);

        return static_cast<std::int32_t>(childId);
    }

    void FertilityLifecycleCoordinator::ShowBlockedFertilityMcmModal(
        Domain::Lineage::BlockedFertilityMcmClick blockedClick,
        std::string_view optionStateName) {
        using Domain::Lineage::BlockedFertilityMcmAction;
        using Domain::Lineage::FertilityProvider;

        const std::string providerName =
            (blockedClick.provider == FertilityProvider::Fmr)
                ? MARAS::TrOr("modal.fertility_mcm_blocked.provider_fmr", "Fertility Mode Reloaded")
                : MARAS::TrOr("modal.fertility_mcm_blocked.provider_bf", "Beeing Female NG");

        std::string_view msgKey = "modal.fertility_mcm_blocked.msg_spawn_young";
        std::string_view msgFallback =
            "Spawning young children into your household is managed through the M.A.R.A.S. Dashboard rather than the {mod} MCM. Your MCM click was blocked so your child's lineage, home assignment, and genetics stay intact.";

        switch (blockedClick.action) {
            case BlockedFertilityMcmAction::SpawnYoungChild:
                break;
            case BlockedFertilityMcmAction::SendToTraining:
                msgKey = "modal.fertility_mcm_blocked.msg_send_training";
                msgFallback =
                    "Sending children to adolescent training is managed through the M.A.R.A.S. Dashboard rather than the {mod} MCM. Your MCM click was blocked (no gold was spent) so your child can use M.A.R.A.S.'s training paths, parent discounts, and RPG progression.";
                break;
            case BlockedFertilityMcmAction::SendToOrphanage:
                msgKey = "modal.fertility_mcm_blocked.msg_send_orphanage";
                msgFallback =
                    "Child custody and household management are handled through the M.A.R.A.S. Dashboard rather than the {mod} MCM. Your MCM click was blocked so your child record is not deleted.";
                break;
            case BlockedFertilityMcmAction::SpawnAdultChild:
                msgKey = "modal.fertility_mcm_blocked.msg_spawn_adult";
                msgFallback =
                    "Spawning grown adult children is managed through the M.A.R.A.S. Dashboard rather than the {mod} MCM. Your MCM click was blocked so your adult child receives their M.A.R.A.S. visual genetics, class perks, and AI routines.";
                break;
            case BlockedFertilityMcmAction::DismissAdultChild:
                msgKey = "modal.fertility_mcm_blocked.msg_dismiss_adult";
                msgFallback =
                    "Grown adult children are managed as independent NPCs and followers by M.A.R.A.S. rather than the {mod} MCM. Your MCM click was blocked so the actor is not disabled.";
                break;
            case BlockedFertilityMcmAction::GrowOrHatchChild:
                msgKey = "modal.fertility_mcm_blocked.msg_grow_or_hatch";
                msgFallback =
                    "Growing children and graduating them to adulthood are managed through the M.A.R.A.S. Dashboard rather than the {mod} MCM. Your MCM click was blocked so your child's training and lineage progression stay intact.";
                break;
        }

        ModalRequest req{};
        req.modalType = "generic";
        req.tone = ModalTone::Warning;
        req.size = ModalSize::Md;
        req.defaultCancelButtonIndex = 1;
        req.title = MARAS::TrOr("modal.fertility_mcm_blocked.title", "Managed by M.A.R.A.S.");
        req.subtitle = MARAS::TrFmtOr(
            "modal.fertility_mcm_blocked.subtitle",
            "{mod} — Child Management",
            { { "mod", providerName } });
        req.message = MARAS::TrFmtOr(msgKey, msgFallback, { { "mod", providerName } });

        req.controls.push_back(ModalControl::MakeInfoBox(
            "use_maras_dashboard",
            MARAS::TrOr("modal.fertility_mcm_blocked.infobox_label", "Use M.A.R.A.S. Dashboard Instead"),
            MARAS::TrOr(
                "modal.fertility_mcm_blocked.infobox_body",
                "Open the M.A.R.A.S. Dashboard -> Children tab to spawn young children into a home, send children to training, or spawn graduated adult children."),
            ModalTone::Default));

        req.buttons.push_back(ModalButton::Make(
            "open_dashboard",
            MARAS::TrOr("modal.fertility_mcm_blocked.btn_open_dashboard", "Open M.A.R.A.S. Dashboard"),
            ModalButtonVariant::Primary));
        req.buttons.push_back(ModalButton::Make(
            "close",
            MARAS::TrOr("modal.fertility_mcm_blocked.btn_close", "OK"),
            ModalButtonVariant::Secondary));

        MARAS_LOG_DEBUG(
            "[Fertility] Enqueued blocked MCM alert modal for {} state '{}'",
            providerName,
            optionStateName);

        const State::SessionEpoch expectedEpoch = State::GetSessionEpoch();
        GetModalGateway().ShowModal(std::move(req), [expectedEpoch](const ModalResponse& resp) {
            if (resp.aborted || resp.buttonId != "open_dashboard") {
                return;
            }
            MARAS::AddEpochTask(expectedEpoch, "FertilityLifecycleCoordinator::OpenDashboardFromMcmAlert", []() {
                GetUiBridgeGateway().ShowDashboard();
            });
        });
    }

    void FertilityLifecycleCoordinator::CheckPhysicalInfantsGrowth(float /*currentGameDay*/) {
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage) {
            return;
        }

        const auto physicalInfants = Domain::Lineage::CollectPhysicalInfantIds(*snap->lineage);
        if (physicalInfants.empty()) {
            return;
        }

        auto* filterFac = FormCache::GetSingleton().GetSkyrimNetFilterFaction();
        for (const State::ChildId cid : physicalInfants) {
            const RE::FormID childId = cid.raw();
            auto* actor = ResolveActorForm(childId);
            if (!actor || actor->IsDeleted() || actor->IsDead()) {
                continue;
            }

            const float refScale =
                Domain::Lineage::RefScaleRawToFloat(actor->GetReferenceRuntimeData().refScale);
            if (Domain::Lineage::ShouldPromotePhysicalInfantToChild(refScale)) {
                MARAS_LOG_INFO(
                    "[Fertility][BF] Physical infant {:08X} ('{}') reached normal refScale ({:.3f}); promoting to Stage 2 Young Child",
                    childId,
                    ActorSvc::GetName(childId),
                    refScale);
                (void)PromotePhysicalInfantToChild(childId, /*forceSnapScale=*/false);
            } else {
                actor->AllowPCDialogue(false);
                if (filterFac && !actor->IsInFaction(filterFac)) {
                    Utils::AddToFaction(childId, filterFac, 0);
                }
            }
        }
    }

    bool FertilityLifecycleCoordinator::PromotePhysicalInfantToChild(
        RE::FormID childId,
        bool forceSnapScale) {
        if (childId == 0 || IsSyntheticChildID(childId)) {
            return false;
        }

        auto& lineage = LineageUseCases::GetSingleton();
        auto existingOpt = lineage.GetChildEntry(childId);
        if (!existingOpt || existingOpt->stage != Foundation::ChildStage::Infant) {
            return false;
        }

        RE::Actor* actor = ResolveActorForm(childId);
        if (forceSnapScale && actor && !actor->IsDeleted()) {
            actor->SetScale(1.0f);
            if (auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton()) {
                RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> nullCb;
                RE::Actor* actorArg = actor;
                auto args = RE::MakeFunctionArguments(std::move(actorArg));
                vm->DispatchStaticCall("TTM_ServiceFertilityBF", "FinishInfantGrowth", args, nullCb);
            }
        }

        if (!lineage.SetChildStage(childId, Foundation::ChildStage::Child)) {
            return false;
        }

        lineage.InitializeAndApplyChildVisualsAndRPG(childId);

        State::ChildRecord rec = *existingOpt;
        if (auto refreshed = lineage.GetChildEntry(childId)) {
            rec = *refreshed;
        }

        const std::uint64_t resolvedUuid = ResolveAndLinkSpawnedChildIdentity(
            childId, Foundation::ChildStage::Child, rec.skyrimNetUuid, 0, rec.name);
        if (resolvedUuid != 0 && resolvedUuid != rec.skyrimNetUuid) {
            State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                if (auto* mutableRec = ws.lineage.Write().FindChildMutable(State::ChildId{ childId })) {
                    mutableRec->skyrimNetUuid = resolvedUuid;
                }
            });
        }

        FactionReconciler::GetSingleton().ReconcileActor(childId);
        PackageReconciler::GetSingleton().ReconcileActor(childId);

        if (GetSkyrimNetGateway().IsAvailable()) {
            GetSkyrimNetGateway().RequestChildProfileUpdate(childId, Foundation::ChildStage::Child);
        }

        const std::string resolvedName =
            rec.name.empty() ? ActorSvc::GetName(childId) : rec.name;
        if (actor && !actor->IsDeleted()) {
            actor->AllowPCDialogue(true);
            OnChildGrewUpActor(actor, resolvedName);
        } else {
            PersonalHistoryRecorder::RecordChildMilestone(childId, "grew_child", resolvedName);
            AffectionEventCoordinator::GetSingleton().ApplyChildMilestoneForParents(childId, "child");
            if (auto& sn = GetSkyrimNetGateway(); sn.IsAvailable()) {
                sn.EmitChildGrewUp(childId, resolvedName);
            }
        }

        MARAS_LOG_INFO(
            "[Fertility][BF] Promoted physical infant {:08X} ('{}') -> Stage 2 Young Child (forceSnapScale={})",
            childId,
            resolvedName,
            forceSnapScale);

        GetUiBridgeGateway().SendOverviewData();
        GetUiBridgeGateway().SendNPCDetail(childId);
        return true;
    }

    bool FertilityLifecycleCoordinator::GrowInfantFromDashboard(RE::FormID childId) {
        if (childId == 0) {
            return false;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage) {
            return false;
        }

        const auto& cache = FormCache::GetSingleton();
        const bool hasBeeingFemale = cache.HasBeeingFemale();
        const bool hasFmr = cache.HasFmr();
        const auto plan = Domain::Lineage::PlanDashboardInfantGrowth(
            *snap->lineage, State::ChildId{ childId }, hasBeeingFemale, hasFmr);

        if (plan.mode == Domain::Lineage::DashboardInfantGrowthMode::None) {
            MARAS_LOG_WARN(
                "[Fertility] GrowInfantFromDashboard ignored for {:08X}: not eligible for manual infant growth",
                childId);
            return false;
        }

        if (plan.mode == Domain::Lineage::DashboardInfantGrowthMode::PromotePhysicalInPlace) {
            return PromotePhysicalInfantToChild(childId, /*forceSnapScale=*/true);
        }

        const auto* rec = snap->lineage->FindChild(State::ChildId{ childId });
        const std::string originalName = rec ? rec->name : std::string{};

        const std::int32_t gender =
            plan.needsGenderRoll ? ((Utils::RandomFloat(0.0f, 1.0f) < 0.5f) ? 0 : 1)
                                 : static_cast<std::int32_t>(plan.existingGender);
        std::string childName = originalName;
        if (plan.needsNameFallback) {
            RE::Actor* motherActor =
                !plan.bioMother.IsNull() ? ResolveActorForm(plan.bioMother.raw()) : nullptr;
            RE::Actor* fatherActor =
                (!plan.bioFather.IsNull() && !plan.bioFather.IsUnknownFather())
                    ? ResolveActorForm(plan.bioFather.raw())
                    : nullptr;
            childName = PickNpcChildNameForParents(motherActor, fatherActor, gender == 1);
            if (childName.empty()) {
                childName = (gender == 1) ? "Daughter" : "Son";
            }
        }

        if (plan.removeCarriedBfBabyItem) {
            if (RE::Actor* motherActor = ResolveActorForm(plan.bioMother.raw())) {
                if (auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton()) {
                    RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> nullCb;
                    RE::BSFixedString nameArg(originalName.c_str());
                    auto args = RE::MakeFunctionArguments(std::move(motherActor), std::move(nameArg));
                    vm->DispatchStaticCall("TTM_ServiceFertilityBF", "RemoveCarriedBabyItem", args, nullCb);
                }
            }
        } else if (plan.removeCarriedFmrBabyItem) {
            if (RE::Actor* motherActor = ResolveActorForm(plan.bioMother.raw())) {
                if (auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton()) {
                    RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> nullCb;
                    auto args = RE::MakeFunctionArguments(std::move(motherActor));
                    vm->DispatchStaticCall("TTM_ServiceFertilityFMR", "RemoveCarriedBabyItem", args, nullCb);
                }
            }
        }

        ApplyGrowUpTransition(childId, childName, gender);

        const std::string childIdStr = std::format("{:08X}", childId);
        const float childIdFloat = static_cast<float>(static_cast<std::int32_t>(childId));
        EmitModCallbackEvent(
            "maras_spawn_synthetic_child",
            childIdStr,
            childIdFloat,
            RE::FormID{ 0 });

        MARAS_LOG_INFO(
            "[Fertility] Manual early growth triggered from Dashboard for synthetic infant {:08X} ('{}', gender={})",
            childId,
            childName,
            gender);
        return true;
    }

}  // namespace MARAS::App
