#include "maras/bridge_papyrus/PapyrusInterface.h"

#include "maras/app/AppContext.h"
#include "maras/app/BanterSceneCoordinator.h"
#include "maras/app/SkyrimNetActionCoordinator.h"
#include "maras/app/SkyrimNetGateway.h"
#include "maras/engine/TaskDispatcher.h"

#include <cstdint>
#include <string>
#include <vector>

namespace MARAS::PapyrusInterface {

    namespace {

        void SuppressNextActionNarration(RE::StaticFunctionTag*, float durationSeconds) {
            App::GetSkyrimNetGateway().SuppressNextActionNarration(durationSeconds);
        }

        void DirectNarration(RE::StaticFunctionTag*,
                             std::string content,
                             RE::Actor* originatorActor,
                             RE::Actor* targetActor,
                             bool exactAudience,
                             std::vector<RE::Actor*> audience) {
            auto& gateway = App::GetSkyrimNetGateway();
            if (!gateway.IsAvailable()) {
                return;
            }
            std::vector<std::uint32_t> audienceIds;
            audienceIds.reserve(audience.size());
            for (RE::Actor* actor : audience) {
                if (actor) {
                    audienceIds.push_back(actor->GetFormID());
                }
            }
            gateway.EmitDirectNarration(
                content,
                originatorActor ? originatorActor->GetFormID() : 0,
                targetActor ? targetActor->GetFormID() : 0,
                exactAudience,
                audienceIds);
        }

        void RegisterPolygamyBlessing(RE::StaticFunctionTag*, RE::Actor* spouse) {
            auto& gateway = App::GetSkyrimNetGateway();
            if (spouse && gateway.IsAvailable()) {
                gateway.EmitPolygamyBlessing(spouse->GetFormID());
            }
        }

        void RegisterProposalDecision(RE::StaticFunctionTag*,
                                      RE::Actor* initiator,
                                      RE::Actor* acceptor,
                                      std::string status,
                                      std::string decision,
                                      bool skipTrigger) {
            auto& gateway = App::GetSkyrimNetGateway();
            if (initiator && acceptor && gateway.IsAvailable()) {
                gateway.EmitProposalDecision(
                    initiator->GetFormID(), acceptor->GetFormID(), status, decision, skipTrigger);
            }
        }

    }  // namespace

    RE::BSScript::LatentStatus ExecuteProposeRelationshipAction(
        RE::BSScript::Internal::VirtualMachine* vm,
        RE::VMStackID stackID,
        RE::StaticFunctionTag*,
        RE::Actor* akActor,
        std::string partnerKey,
        std::string suggestedStatus) {
        if (!vm || !SKSE::GetTaskInterface()) {
            return RE::BSScript::LatentStatus::kFailed;
        }
        const auto expectedEpoch = MARAS::GetSessionEpoch();
        App::SkyrimNetActionCoordinator::GetSingleton().ProposeRelationshipChange(
            akActor,
            std::move(partnerKey),
            std::move(suggestedStatus),
            [expectedEpoch, vm, stackID](bool ok) {
                MARAS::DispatchLatentResult<bool>(
                    expectedEpoch, vm, stackID, ok, "ExecuteProposeRelationshipAction");
            });
        return RE::BSScript::LatentStatus::kStarted;
    }

    RE::BSScript::LatentStatus ExecuteConsiderRelationshipAction(
        RE::BSScript::Internal::VirtualMachine* vm,
        RE::VMStackID stackID,
        RE::StaticFunctionTag*,
        RE::Actor* akActor,
        std::string partnerKey,
        std::string decision,
        std::string status) {
        if (!vm || !SKSE::GetTaskInterface()) {
            return RE::BSScript::LatentStatus::kFailed;
        }
        const auto expectedEpoch = MARAS::GetSessionEpoch();
        App::SkyrimNetActionCoordinator::GetSingleton().ConsiderRelationshipChange(
            akActor,
            std::move(partnerKey),
            std::move(decision),
            std::move(status),
            [expectedEpoch, vm, stackID](bool ok) {
                MARAS::DispatchLatentResult<bool>(
                    expectedEpoch, vm, stackID, ok, "ExecuteConsiderRelationshipAction");
            });
        return RE::BSScript::LatentStatus::kStarted;
    }

    RE::BSScript::LatentStatus ExecuteBreakupRelationshipAction(
        RE::BSScript::Internal::VirtualMachine* vm,
        RE::VMStackID stackID,
        RE::StaticFunctionTag*,
        RE::Actor* akActor,
        std::string partnerKey,
        std::string status) {
        if (!vm || !SKSE::GetTaskInterface()) {
            return RE::BSScript::LatentStatus::kFailed;
        }
        const auto expectedEpoch = MARAS::GetSessionEpoch();
        App::SkyrimNetActionCoordinator::GetSingleton().BreakupRelationship(
            akActor,
            std::move(partnerKey),
            std::move(status),
            [expectedEpoch, vm, stackID](bool ok) {
                MARAS::DispatchLatentResult<bool>(
                    expectedEpoch, vm, stackID, ok, "ExecuteBreakupRelationshipAction");
            });
        return RE::BSScript::LatentStatus::kStarted;
    }

    RE::BSScript::LatentStatus ExecuteSetOpenRelationshipAction(
        RE::BSScript::Internal::VirtualMachine* vm,
        RE::VMStackID stackID,
        RE::StaticFunctionTag*,
        RE::Actor* akActor,
        std::string partnerKey,
        bool isOpen) {
        if (!vm || !SKSE::GetTaskInterface()) {
            return RE::BSScript::LatentStatus::kFailed;
        }
        const auto expectedEpoch = MARAS::GetSessionEpoch();
        App::SkyrimNetActionCoordinator::GetSingleton().SetOpenRelationshipChange(
            akActor,
            std::move(partnerKey),
            isOpen,
            [expectedEpoch, vm, stackID](bool ok) {
                MARAS::DispatchLatentResult<bool>(
                    expectedEpoch, vm, stackID, ok, "ExecuteSetOpenRelationshipAction");
            });
        return RE::BSScript::LatentStatus::kStarted;
    }

    bool ExecuteAnnouncePregnancyAction(
        RE::StaticFunctionTag*,
        RE::Actor* akActor,
        std::string pregnancyKey) {
        return App::SkyrimNetActionCoordinator::GetSingleton().AnnouncePregnancy(
            akActor, pregnancyKey);
    }

    bool ExecuteRevealChildSecretAction(
        RE::StaticFunctionTag*,
        RE::Actor* akActor,
        std::string revealKey) {
        return App::SkyrimNetActionCoordinator::GetSingleton().RevealChildSecret(
            akActor, revealKey);
    }

    bool ExecuteDiscoverChildPaternityAction(
        RE::StaticFunctionTag*,
        RE::Actor* akActor,
        std::string discoveryKey) {
        return App::SkyrimNetActionCoordinator::GetSingleton().DiscoverChildPaternity(
            akActor, discoveryKey);
    }

    bool ExecuteConfessAffairAction(
        RE::StaticFunctionTag*,
        RE::Actor* akActor,
        std::string affairKey) {
        return App::SkyrimNetActionCoordinator::GetSingleton().ConfessAffair(
            akActor, affairKey);
    }

    bool ExecuteExposeAffairAction(
        RE::StaticFunctionTag*,
        RE::Actor* akActor,
        std::string affairKey) {
        return App::SkyrimNetActionCoordinator::GetSingleton().ExposeAffair(
            akActor, affairKey);
    }

    bool ExecuteResolveAffairAction(
        RE::StaticFunctionTag*,
        RE::Actor* akActor,
        std::string affairKey,
        std::string resolution) {
        return App::SkyrimNetActionCoordinator::GetSingleton().ResolveAffair(
            akActor, affairKey, resolution);
    }

    std::string PrepareBanterScene(
        RE::StaticFunctionTag*,
        RE::Actor* akNpc1,
        RE::Actor* akNpc2,
        std::string asForcedScenario,
        bool abHasSexFramework,
        bool abHasBedsNearby) {
        return App::BanterSceneCoordinator::GetSingleton().PrepareBanterScene(
            akNpc1, akNpc2, asForcedScenario, abHasSexFramework, abHasBedsNearby);
    }

    std::string PlanBanterCheatingFallback(
        RE::StaticFunctionTag*,
        RE::Actor* akNpc1,
        RE::Actor* akNpc2,
        bool abHasSexFramework,
        bool abHasBedsNearby) {
        return App::BanterSceneCoordinator::GetSingleton().PlanBanterCheatingFallback(
            akNpc1, akNpc2, abHasSexFramework, abHasBedsNearby);
    }

    int32_t PlanCaughtCheatingSceneIndex(
        RE::StaticFunctionTag*,
        RE::Actor* akCheater,
        RE::Actor* akAffairPartner) {
        return App::BanterSceneCoordinator::GetSingleton().PlanCaughtCheatingSceneIndex(
            akCheater, akAffairPartner);
    }

    void MuteBanterSceneParticipants(
        RE::StaticFunctionTag*,
        RE::Actor* akNpc1,
        RE::Actor* akNpc2,
        RE::Actor* akPartner,
        bool abShouldMutePartner) {
        App::BanterSceneCoordinator::GetSingleton().MuteBanterSceneParticipants(
            akNpc1, akNpc2, akPartner, abShouldMutePartner);
    }

    bool UnMuteBanterSceneParticipants(RE::StaticFunctionTag*) {
        return App::BanterSceneCoordinator::GetSingleton().UnMuteBanterSceneParticipants();
    }

    void RestoreMovedBanterSceneNpcs(RE::StaticFunctionTag*) {
        App::BanterSceneCoordinator::GetSingleton().RestoreMovedBanterSceneNpcs();
    }

    void NotifyBanterSceneStarted(
        RE::StaticFunctionTag*,
        RE::TESForm* akScene,
        int32_t aiSceneKind,
        RE::Actor* akNpc1,
        RE::Actor* akNpc2,
        bool abDeferExposure1,
        bool abDeferExposure2) {
        App::BanterSceneCoordinator::GetSingleton().NotifyBanterSceneStarted(
            akScene, aiSceneKind, akNpc1, akNpc2, abDeferExposure1, abDeferExposure2);
    }

    void NotifyBanterSceneEnded(
        RE::StaticFunctionTag*,
        bool abWasInterruptedByPlayer,
        RE::TESForm* akEndedScene) {
        App::BanterSceneCoordinator::GetSingleton().NotifyBanterSceneEnded(abWasInterruptedByPlayer, akEndedScene);
    }

    void CommitDeferredBanterExposureOnStartFailure(
        RE::StaticFunctionTag*,
        RE::Actor* akNpc1,
        RE::Actor* akNpc2,
        bool abDeferExposure1,
        bool abDeferExposure2,
        bool abIsForced) {
        App::BanterSceneCoordinator::GetSingleton().CommitDeferredBanterExposureOnStartFailure(
            akNpc1, akNpc2, abDeferExposure1, abDeferExposure2, abIsForced);
    }

    void RegisterPapyrusSkyrimNetFunctions(RE::BSScript::IVirtualMachine* vm) {
        if (!vm) {
            return;
        }
        RegisterSynced<SuppressNextActionNarration>(vm, "SuppressNextActionNarration");
        RegisterSynced<DirectNarration>(vm, "DirectNarration");
        RegisterSynced<RegisterPolygamyBlessing>(vm, "RegisterPolygamyBlessing");
        RegisterSynced<RegisterProposalDecision>(vm, "RegisterProposalDecision");
        RegisterLatentLocked<bool, ExecuteProposeRelationshipAction>(vm, "ExecuteProposeRelationshipAction");
        RegisterLatentLocked<bool, ExecuteConsiderRelationshipAction>(vm, "ExecuteConsiderRelationshipAction");
        RegisterLatentLocked<bool, ExecuteBreakupRelationshipAction>(vm, "ExecuteBreakupRelationshipAction");
        RegisterLatentLocked<bool, ExecuteSetOpenRelationshipAction>(vm, "ExecuteSetOpenRelationshipAction");
        RegisterSynced<ExecuteAnnouncePregnancyAction>(vm, "ExecuteAnnouncePregnancyAction");
        RegisterSynced<ExecuteRevealChildSecretAction>(vm, "ExecuteRevealChildSecretAction");
        RegisterSynced<ExecuteDiscoverChildPaternityAction>(vm, "ExecuteDiscoverChildPaternityAction");
        RegisterSynced<ExecuteConfessAffairAction>(vm, "ExecuteConfessAffairAction");
        RegisterSynced<ExecuteExposeAffairAction>(vm, "ExecuteExposeAffairAction");
        RegisterSynced<ExecuteResolveAffairAction>(vm, "ExecuteResolveAffairAction");
        RegisterSynced<PrepareBanterScene>(vm, "PrepareBanterScene");
        RegisterSynced<PlanBanterCheatingFallback>(vm, "PlanBanterCheatingFallback");
        RegisterSynced<PlanCaughtCheatingSceneIndex>(vm, "PlanCaughtCheatingSceneIndex");
        RegisterSynced<MuteBanterSceneParticipants>(vm, "MuteBanterSceneParticipants");
        RegisterSynced<UnMuteBanterSceneParticipants>(vm, "UnMuteBanterSceneParticipants");
        RegisterSynced<RestoreMovedBanterSceneNpcs>(vm, "RestoreMovedBanterSceneNpcs");
        RegisterSynced<NotifyBanterSceneStarted>(vm, "NotifyBanterSceneStarted");
        RegisterSynced<NotifyBanterSceneEnded>(vm, "NotifyBanterSceneEnded");
        RegisterSynced<CommitDeferredBanterExposureOnStartFailure>(vm, "CommitDeferredBanterExposureOnStartFailure");
    }

}  // namespace MARAS::PapyrusInterface
