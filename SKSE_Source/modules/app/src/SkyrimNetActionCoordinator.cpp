#include "maras/app/SkyrimNetActionCoordinator.h"

#include "maras/app/AffectionEventCoordinator.h"
#include "maras/app/AppContext.h"
#include "maras/app/LineageUseCases.h"
#include "maras/app/PaternityWorkflowCoordinator.h"
#include "maras/app/PersonalHistoryRecorder.h"
#include "maras/app/RelationshipUseCases.h"
#include "maras/domain/lineage/PaternityActionRules.h"
#include "maras/domain/relationships/DialogueAndActionRules.h"
#include "maras/domain/relationships/SkyrimNetActionKeys.h"
#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/EnumUtils.h"
#include "maras/foundation/StringUtils.h"
#include "maras/foundation/StrongIds.h"

#include <algorithm>

namespace MARAS::App {

    namespace {

        namespace StringUtils = Foundation::StringUtils;
        using Domain::Relationships::ActorNameAliasKind;
        using Domain::Relationships::ClassifyActorNameAlias;

        [[nodiscard]] bool IsModalAccepted(std::int32_t modalResult) noexcept {
            return modalResult == 0 || modalResult == 4 || modalResult == 5;
        }

        [[nodiscard]] RE::Actor* LookupActorSafe(RE::FormID actorId) noexcept {
            if (actorId == 0) {
                return nullptr;
            }
            if (actorId == Foundation::kPlayerRefRawId) {
                return RE::PlayerCharacter::GetSingleton();
            }
            if (auto* actor = SpatialWorldIndex::GetSingleton().GetActorFromFormId(actorId)) {
                return actor;
            }
            return RE::TESForm::LookupByID<RE::Actor>(actorId);
        }

        void SuppressSkyrimNetActionNarrationIfAvailable() {
            auto& skyrimNet = GetSkyrimNetGateway();
            if (skyrimNet.IsAvailable()) {
                skyrimNet.SuppressNextActionNarration();
            }
        }

    }  // namespace

    SkyrimNetActionCoordinator& SkyrimNetActionCoordinator::GetSingleton() {
        static SkyrimNetActionCoordinator instance;
        return instance;
    }

    void SkyrimNetActionCoordinator::Revert() noexcept {
        std::lock_guard lock(pendingMutex_);
        pendingNarrations_.clear();
    }

    void SkyrimNetActionCoordinator::TickPendingNarrations(float deltaSeconds) {
        std::vector<PendingProposalNarration> ready;
        {
            std::lock_guard lock(pendingMutex_);
            if (pendingNarrations_.empty()) {
                return;
            }

            const float clampedDelta = (std::max)(0.0f, deltaSeconds);
            std::vector<PendingProposalNarration> remaining;
            remaining.reserve(pendingNarrations_.size());
            for (auto& entry : pendingNarrations_) {
                if (!MARAS::IsSessionEpochCurrent(entry.epoch)) {
                    continue;
                }
                entry.remainingSeconds -= clampedDelta;
                if (entry.remainingSeconds <= 0.0f) {
                    ready.push_back(std::move(entry));
                } else {
                    remaining.push_back(std::move(entry));
                }
            }
            pendingNarrations_ = std::move(remaining);
        }

        if (ready.empty() || !GetSkyrimNetGateway().IsAvailable()) {
            return;
        }

        auto& skyrimNet = GetSkyrimNetGateway();
        for (const auto& entry : ready) {
            if (!MARAS::IsSessionEpochCurrent(entry.epoch)) {
                continue;
            }
            auto* partnerActor = LookupActorSafe(entry.partnerId);
            auto* proposerActor = LookupActorSafe(entry.proposerId);
            if (!partnerActor || !proposerActor ||
                partnerActor->IsDeleted() || proposerActor->IsDeleted() ||
                partnerActor->IsDead() || proposerActor->IsDead()) {
                continue;
            }
            if (!skyrimNet.ShouldTriggerNarration(partnerActor, proposerActor)) {
                continue;
            }
            skyrimNet.EmitDirectNarration(entry.message, entry.partnerId, entry.proposerId);
        }
    }

    RE::Actor* SkyrimNetActionCoordinator::ResolveActorByName(std::string_view name) {
        const std::string playerName = ActorSvc::GetName(Foundation::kPlayerRefRawId);
        switch (ClassifyActorNameAlias(name, playerName)) {
            case ActorNameAliasKind::NoneSentinel:
                return nullptr;
            case ActorNameAliasKind::Player:
                return RE::PlayerCharacter::GetSingleton();
            case ActorNameAliasKind::NamedNpc:
                break;
        }

        const std::string query(StringUtils::TrimView(name));
        const auto entry = SpatialWorldIndex::GetSingleton().FindByName(query);
        if (!entry) {
            return nullptr;
        }
        if (!entry->isUnique) {
            MARAS_LOG_INFO("[SpatialWorldIndex] FindActorByName: '{}' is non-unique NPC (guard/soldier/generic); returning none",
                           query);
            return nullptr;
        }

        const RE::FormID refId = entry->refFormID != 0 ? entry->refFormID : entry->baseFormID;
        return SpatialWorldIndex::GetSingleton().GetActorFromFormId(refId);
    }

    void SkyrimNetActionCoordinator::ProposeRelationshipChange(
        RE::Actor* akActor,
        std::string partnerKey,
        std::string suggestedStatus,
        std::function<void(bool)> onComplete) {
        const auto parsedPartner = Domain::Relationships::ParseActorChoiceKey(partnerKey);
        RE::Actor* partner = parsedPartner ? LookupActorSafe(parsedPartner->raw()) : nullptr;
        if (!akActor || !partner || partner == akActor) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] ProposeRelationshipChange({}): invalid actor or partnerKey '{}'",
                           suggestedStatus, partnerKey);
            if (onComplete) {
                onComplete(false);
            }
            return;
        }

        const RE::FormID akActorId = akActor->GetFormID();
        const RE::FormID partnerId = partner->GetFormID();
        const auto parsedTarget = Foundation::StringToRelationshipStatus(suggestedStatus);
        auto& relSvc = RelationshipUseCases::GetSingleton();
        const auto currentStatus = relSvc.GetRelationshipStatus(akActorId, partnerId);

        if (parsedTarget == Foundation::RelationshipStatus::Unknown || currentStatus == parsedTarget) {
            if (onComplete) {
                onComplete(false);
            }
            return;
        }

        if (!relSvc.IsAvailableForStatus(akActorId, partnerId, suggestedStatus)) {
            MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] ProposeRelationshipChange({}): {} ({:08X}) and {} ({:08X}) not eligible",
                            suggestedStatus, ActorSvc::GetName(akActorId), akActorId,
                            ActorSvc::GetName(partnerId), partnerId);
            if (onComplete) {
                onComplete(false);
            }
            return;
        }

        if (partnerId == Foundation::kPlayerRefRawId) {
            const MARAS::SessionEpoch expectedEpoch = MARAS::GetSessionEpoch();
            GetModalGateway().ShowConfirmationModalWithCallback(
                suggestedStatus.c_str(),
                { akActor },
                { partner },
                "",
                [expectedEpoch,
                 akActorId,
                 partnerId,
                 suggestedStatus,
                 currentStatus,
                 parsedTarget,
                 onComplete](std::int32_t modalResult) {
                    if (!MARAS::IsSessionEpochCurrent(expectedEpoch)) {
                        return;
                    }
                    std::lock_guard lock(MARAS::GetPapyrusMutex());
                    if (!IsModalAccepted(modalResult)) {
                        MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] ProposeRelationshipChange: '{}' declined/blocked (modalResult={})",
                                        suggestedStatus, modalResult);
                        if ((modalResult == 1 || modalResult == 2) && akActorId != 0 && partnerId != 0) {
                            PersonalHistoryRecorder::RecordLifeEventPair(
                                partnerId, State::PersonalHistoryCodes::kProposalDeclined, suggestedStatus,
                                akActorId, State::PersonalHistoryCodes::kProposalRejected, suggestedStatus);
                        }
                        if (onComplete) {
                            onComplete(false);
                        }
                        return;
                    }

                    auto& innerRelSvc = RelationshipUseCases::GetSingleton();
                    if (innerRelSvc.GetRelationshipStatus(akActorId, partnerId) != currentStatus ||
                        !innerRelSvc.IsAvailableForStatus(akActorId, partnerId, suggestedStatus)) {
                        MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] ProposeRelationshipChange({}): state changed while pending; ignoring",
                                        suggestedStatus);
                        if (onComplete) {
                            onComplete(false);
                        }
                        return;
                    }

                    SuppressSkyrimNetActionNarrationIfAvailable();
                    const bool ok = innerRelSvc.PromoteToStatusWith(partnerId, akActorId, parsedTarget, true);
                    if (!ok) {
                        MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] ProposeRelationshipChange: '{}' blocked by relationship rules",
                                        suggestedStatus);
                    }
                    if (onComplete) {
                        onComplete(ok);
                    }
                });
            return;
        }

        auto& skyrimNet = GetSkyrimNetGateway();
        if (!skyrimNet.IsAvailable() || !skyrimNet.ShouldTriggerNarration(partner, akActor)) {
            if (onComplete) {
                onComplete(false);
            }
            return;
        }

        std::string message = Domain::Relationships::BuildNpcProposalNarration(
            ActorSvc::GetName(akActorId),
            ActorSvc::GetName(partnerId),
            suggestedStatus);
        {
            std::lock_guard lock(pendingMutex_);
            pendingNarrations_.push_back(PendingProposalNarration{
                akActorId,
                partnerId,
                std::move(message),
                5.0f,
                MARAS::GetSessionEpoch() });
        }

        if (onComplete) {
            onComplete(true);
        }
    }

    void SkyrimNetActionCoordinator::ConsiderRelationshipChange(
        RE::Actor* akActor,
        std::string partnerKey,
        std::string decision,
        std::string status,
        std::function<void(bool)> onComplete) {
        const auto parsedPartner = Domain::Relationships::ParseActorChoiceKey(partnerKey);
        RE::Actor* partner = parsedPartner ? LookupActorSafe(parsedPartner->raw()) : nullptr;
        const RE::FormID akActorId = akActor ? akActor->GetFormID() : 0;
        const RE::FormID partnerId = partner ? partner->GetFormID() : 0;
        MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] ConsiderRelationshipChange({}): {} ({:08X}) and {} ({:08X}) decision='{}'",
                        status,
                        akActor ? ActorSvc::GetName(akActorId) : "None",
                        akActorId,
                        partner ? ActorSvc::GetName(partnerId) : "None",
                        partnerId,
                        decision);

        if (!akActor || !partner || partner == akActor) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] ConsiderRelationshipChange({}): invalid actor or partnerKey '{}'",
                           status, partnerKey);
            if (onComplete) {
                onComplete(false);
            }
            return;
        }

        const auto parsedTarget = Foundation::StringToRelationshipStatus(status);
        auto& relSvc = RelationshipUseCases::GetSingleton();
        const auto currentStatus = relSvc.GetRelationshipStatus(akActorId, partnerId);

        if (parsedTarget == Foundation::RelationshipStatus::Unknown || currentStatus == parsedTarget) {
            MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] ConsiderRelationshipChange({}): already '{}' or invalid status",
                            status, status);
            if (onComplete) {
                onComplete(false);
            }
            return;
        }

        const std::string_view trimmedDecision = StringUtils::TrimView(decision);
        if (StringUtils::CaseInsensitiveEquals(trimmedDecision, "accept")) {
            if (!relSvc.IsAvailableForStatus(partnerId, akActorId, status)) {
                MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] ConsiderRelationshipChange({}): {} ({:08X}) and {} ({:08X}) not eligible",
                                status, ActorSvc::GetName(partnerId), partnerId,
                                ActorSvc::GetName(akActorId), akActorId);
                if (onComplete) {
                    onComplete(false);
                }
                return;
            }

            const MARAS::SessionEpoch expectedEpoch = MARAS::GetSessionEpoch();
            GetModalGateway().ShowConfirmationModalWithCallback(
                status.c_str(),
                { akActor },
                { partner },
                "",
                [expectedEpoch,
                 akActorId,
                 partnerId,
                 status,
                 currentStatus,
                 parsedTarget,
                 onComplete](std::int32_t modalResult) {
                    if (!MARAS::IsSessionEpochCurrent(expectedEpoch)) {
                        return;
                    }
                    std::lock_guard lock(MARAS::GetPapyrusMutex());
                    if (!IsModalAccepted(modalResult)) {
                        MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] ConsiderRelationshipChange: '{}' declined/blocked (modalResult={})",
                                        status, modalResult);
                        if (onComplete) {
                            onComplete(false);
                        }
                        return;
                    }

                    auto& innerRelSvc = RelationshipUseCases::GetSingleton();
                    if (innerRelSvc.GetRelationshipStatus(akActorId, partnerId) != currentStatus ||
                        !innerRelSvc.IsAvailableForStatus(partnerId, akActorId, status)) {
                        MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] ConsiderRelationshipChange({}): state changed while pending; ignoring",
                                        status);
                        if (onComplete) {
                            onComplete(false);
                        }
                        return;
                    }

                    SuppressSkyrimNetActionNarrationIfAvailable();
                    const bool ok = innerRelSvc.PromoteToStatusWith(partnerId, akActorId, parsedTarget, true);
                    if (!ok) {
                        MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] ConsiderRelationshipChange: '{}' blocked by relationship rules",
                                        status);
                    }
                    if (onComplete) {
                        onComplete(ok);
                    }
                });
            return;
        }

        if (StringUtils::CaseInsensitiveEquals(trimmedDecision, "reject")) {
            if (partnerId == Foundation::kPlayerRefRawId && akActorId != 0) {
                AffectionEventCoordinator::GetSingleton().AdjustPlayerPartnerAffection(
                    akActorId, -15.0f, "proposal_rejected_by_partner");
            }
            if (akActorId != 0 && partnerId != 0) {
                PersonalHistoryRecorder::RecordLifeEventPair(
                    akActorId, State::PersonalHistoryCodes::kProposalDeclined, status,
                    partnerId, State::PersonalHistoryCodes::kProposalRejected, status);
            }
            auto& skyrimNet = GetSkyrimNetGateway();
            if (skyrimNet.IsAvailable()) {
                skyrimNet.SuppressNextActionNarration();
                skyrimNet.EmitProposalDecision(partnerId, akActorId, status, decision, true);
            }
            if (onComplete) {
                onComplete(true);
            }
            return;
        }

        if (onComplete) {
            onComplete(false);
        }
    }

    void SkyrimNetActionCoordinator::BreakupRelationship(
        RE::Actor* akActor,
        std::string partnerKey,
        std::string status,
        std::function<void(bool)> onComplete) {
        const RE::FormID akActorId = akActor ? akActor->GetFormID() : 0;
        MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] BreakupRelationship({}): {} ({:08X}) partnerKey='{}'",
                        status,
                        akActor ? ActorSvc::GetName(akActorId) : "None",
                        akActorId,
                        partnerKey);

        const auto parsedPartner = Domain::Relationships::ParseActorChoiceKey(partnerKey);
        if (!akActor || !parsedPartner) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] BreakupRelationship({}): invalid actor or partnerKey '{}'",
                           status, partnerKey);
            if (onComplete) {
                onComplete(false);
            }
            return;
        }

        const auto requiredCurrent = Domain::Relationships::MapBreakupTargetToRequiredCurrentStatus(status);
        const auto parsedTarget = Foundation::StringToRelationshipStatus(status);
        if (!requiredCurrent || parsedTarget == Foundation::RelationshipStatus::Unknown) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] BreakupRelationship: unknown breakup status '{}'", status);
            if (onComplete) {
                onComplete(false);
            }
            return;
        }

        const RE::FormID partnerId = parsedPartner->raw();
        auto& relSvc = RelationshipUseCases::GetSingleton();
        if (relSvc.GetRelationshipStatus(akActorId, partnerId) != *requiredCurrent) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] BreakupRelationship({}): partner {:08X} does not have required status for {} ({:08X})",
                           status, partnerId, ActorSvc::GetName(akActorId), akActorId);
            if (onComplete) {
                onComplete(false);
            }
            return;
        }

        RE::Actor* partnerActor = LookupActorSafe(partnerId);
        if (!partnerActor) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] BreakupRelationship({}): partner {:08X} could not be resolved for {} ({:08X})",
                           status, partnerId, ActorSvc::GetName(akActorId), akActorId);
            if (onComplete) {
                onComplete(false);
            }
            return;
        }

        if (!relSvc.IsAvailableForStatus(partnerId, akActorId, status)) {
            MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] BreakupRelationship({}): {} ({:08X}) and {} ({:08X}) not eligible",
                            status, ActorSvc::GetName(partnerId), partnerId,
                            ActorSvc::GetName(akActorId), akActorId);
            if (onComplete) {
                onComplete(false);
            }
            return;
        }

        const MARAS::SessionEpoch expectedEpoch = MARAS::GetSessionEpoch();
        const auto reqStatus = *requiredCurrent;
        GetModalGateway().ShowConfirmationModalWithCallback(
            status.c_str(),
            { akActor },
            { partnerActor },
            "",
            [expectedEpoch,
             akActorId,
             partnerId,
             status,
             reqStatus,
             parsedTarget,
             onComplete](std::int32_t modalResult) {
                if (!MARAS::IsSessionEpochCurrent(expectedEpoch)) {
                    return;
                }
                std::lock_guard lock(MARAS::GetPapyrusMutex());
                if (!IsModalAccepted(modalResult)) {
                    MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] BreakupRelationship: '{}' declined/blocked (modalResult={})",
                                    status, modalResult);
                    if (onComplete) {
                        onComplete(false);
                    }
                    return;
                }

                auto& innerRelSvc = RelationshipUseCases::GetSingleton();
                if (innerRelSvc.GetRelationshipStatus(akActorId, partnerId) != reqStatus ||
                    !innerRelSvc.IsAvailableForStatus(partnerId, akActorId, status)) {
                    MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] BreakupRelationship({}): state changed while pending; ignoring",
                                    status);
                    if (onComplete) {
                        onComplete(false);
                    }
                    return;
                }

                SuppressSkyrimNetActionNarrationIfAvailable();
                const bool ok = innerRelSvc.PromoteToStatusWith(partnerId, akActorId, parsedTarget, true);
                if (!ok) {
                    MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] BreakupRelationship: '{}' blocked by relationship rules",
                                    status);
                }
                if (onComplete) {
                    onComplete(ok);
                }
            });
    }

    void SkyrimNetActionCoordinator::SetOpenRelationshipChange(
        RE::Actor* akActor,
        std::string partnerKey,
        bool isOpen,
        std::function<void(bool)> onComplete) {
        const auto parsedPartner = Domain::Relationships::ParseActorChoiceKey(partnerKey);
        RE::Actor* partner = parsedPartner ? LookupActorSafe(parsedPartner->raw()) : nullptr;
        const RE::FormID akActorId = akActor ? akActor->GetFormID() : 0;
        const RE::FormID partnerId = partner ? partner->GetFormID() : 0;
        MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] SetOpenRelationshipChange: {} ({:08X}) and {} ({:08X}) open={}",
                        akActor ? ActorSvc::GetName(akActorId) : "None",
                        akActorId,
                        partner ? ActorSvc::GetName(partnerId) : "None",
                        partnerId,
                        isOpen);

        if (!akActor || !partner || partner == akActor) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] SetOpenRelationshipChange: invalid actor or partnerKey '{}'",
                           partnerKey);
            if (onComplete) {
                onComplete(false);
            }
            return;
        }

        auto& relSvc = RelationshipUseCases::GetSingleton();
        const auto currentStatus = relSvc.GetRelationshipStatus(akActorId, partnerId);
        const bool isEligible = isOpen ? relSvc.CanOpenRelationship(akActorId, partnerId)
                                       : relSvc.CanCloseRelationship(akActorId, partnerId);
        if (relSvc.GetPairIsOpen(akActorId, partnerId) == isOpen || !isEligible) {
            MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] SetOpenRelationshipChange({}): {} ({:08X}) and {} ({:08X}) not eligible",
                            isOpen ? "open" : "close",
                            ActorSvc::GetName(akActorId), akActorId,
                            ActorSvc::GetName(partnerId), partnerId);
            if (onComplete) {
                onComplete(false);
            }
            return;
        }

        const char* actionType = isOpen ? "open_relationship" : "close_relationship";
        const std::string actionTypeStr(actionType);
        const MARAS::SessionEpoch expectedEpoch = MARAS::GetSessionEpoch();

        GetModalGateway().ShowConfirmationModalWithCallback(
            actionType,
            { akActor },
            { partner },
            "",
            [expectedEpoch,
             akActorId,
             partnerId,
             isOpen,
             currentStatus,
             actionTypeStr,
             onComplete](std::int32_t modalResult) {
                if (!MARAS::IsSessionEpochCurrent(expectedEpoch)) {
                    return;
                }
                std::lock_guard lock(MARAS::GetPapyrusMutex());
                if (!IsModalAccepted(modalResult)) {
                    MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] SetOpenRelationshipChange: '{}' declined (modalResult={})",
                                    actionTypeStr, modalResult);
                    if (onComplete) {
                        onComplete(false);
                    }
                    return;
                }

                auto& innerRelSvc = RelationshipUseCases::GetSingleton();
                if (innerRelSvc.GetRelationshipStatus(akActorId, partnerId) != currentStatus ||
                    innerRelSvc.GetPairIsOpen(akActorId, partnerId) == isOpen) {
                    MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] SetOpenRelationshipChange({}): state changed while pending; ignoring",
                                    actionTypeStr);
                    if (onComplete) {
                        onComplete(false);
                    }
                    return;
                }

                SuppressSkyrimNetActionNarrationIfAvailable();
                const bool ok = innerRelSvc.SetPairIsOpen(akActorId, partnerId, isOpen, true);
                if (onComplete) {
                    onComplete(ok);
                }
            });
    }

    bool SkyrimNetActionCoordinator::AnnouncePregnancy(
        RE::Actor* akActor,
        std::string_view pregnancyKey) {
        if (!akActor) {
            return false;
        }

        const RE::FormID akActorId = akActor->GetFormID();
        const auto parsedChildId = Domain::Lineage::ParsePregnancyAnnouncementKey(pregnancyKey);
        if (!parsedChildId.has_value()) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] AnnouncePregnancy: invalid pregnancyKey '{}' for {} ({:08X})",
                           pregnancyKey, ActorSvc::GetName(akActorId), akActorId);
            return false;
        }

        const RE::FormID childID = parsedChildId->raw();
        auto& lineageSvc = LineageUseCases::GetSingleton();
        auto& paternitySvc = PaternityWorkflowCoordinator::GetSingleton();

        if (!MARAS::MatchesActor(lineageSvc.GetBioMother(childID), akActorId)) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] AnnouncePregnancy: {} ({:08X}) is not bio-mother of {:08X}",
                           ActorSvc::GetName(akActorId), akActorId, childID);
            return false;
        }
        if (!paternitySvc.IsPregnancySecretForPartner(childID)) {
            MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] AnnouncePregnancy: partner already aware of pregnancy {:08X}",
                            childID);
            return false;
        }

        SuppressSkyrimNetActionNarrationIfAvailable();
        return paternitySvc.RevealPregnancyToPartner(childID, /*byVisibleBelly=*/false, /*sendEvent=*/true);
    }

    bool SkyrimNetActionCoordinator::RevealChildSecret(
        RE::Actor* akActor,
        std::string_view revealKey) {
        if (!akActor) {
            return false;
        }

        const RE::FormID akActorId = akActor->GetFormID();
        const auto parsed = Domain::Lineage::ParsePaternityRevealKey(revealKey);
        if (!parsed.has_value()) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] RevealChildSecret: invalid revealKey '{}' for {} ({:08X})",
                           revealKey, ActorSvc::GetName(akActorId), akActorId);
            return false;
        }

        const RE::FormID childID = parsed->childId.raw();
        auto& lineageSvc = LineageUseCases::GetSingleton();
        auto& paternitySvc = PaternityWorkflowCoordinator::GetSingleton();

        if (!MARAS::MatchesActor(lineageSvc.GetBioMother(childID), akActorId)) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] RevealChildSecret: {} ({:08X}) is not bio-mother of {:08X}",
                           ActorSvc::GetName(akActorId), akActorId, childID);
            return false;
        }

        MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] RevealChildSecret: {} ({:08X}) child={:08X} target={}",
                        ActorSvc::GetName(akActorId), akActorId, childID, static_cast<int>(parsed->target));

        SuppressSkyrimNetActionNarrationIfAvailable();
        switch (parsed->target) {
            case Domain::Lineage::PaternityRevealTarget::BioFather:
                return paternitySvc.ResolvePaternitySecretForBioFather(
                    childID, /*discoveredByBioFather=*/false, /*sendEvent=*/true);
            case Domain::Lineage::PaternityRevealTarget::PresumedPartner:
                return paternitySvc.ResolvePaternitySecretForPartner(
                    childID, /*discoveredByPartner=*/false, /*sendEvent=*/true);
            case Domain::Lineage::PaternityRevealTarget::Both:
            default:
                return paternitySvc.ResolvePaternitySecret(
                    childID, /*discoveredByPartner=*/false, /*sendEvent=*/true);
        }
    }

    bool SkyrimNetActionCoordinator::DiscoverChildPaternity(
        RE::Actor* akActor,
        std::string_view discoveryKey) {
        if (!akActor) {
            return false;
        }

        const RE::FormID akActorId = akActor->GetFormID();
        const auto parsed = Domain::Lineage::ParsePaternityDiscoveryKey(discoveryKey);
        if (!parsed.has_value()) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] DiscoverChildPaternity: invalid discoveryKey '{}' for {} ({:08X})",
                           discoveryKey, ActorSvc::GetName(akActorId), akActorId);
            return false;
        }

        const RE::FormID childID = parsed->childId.raw();
        auto& lineageSvc = LineageUseCases::GetSingleton();
        auto& paternitySvc = PaternityWorkflowCoordinator::GetSingleton();

        MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] DiscoverChildPaternity: {} ({:08X}) child={:08X} target={}",
                        ActorSvc::GetName(akActorId), akActorId, childID, static_cast<int>(parsed->target));

        switch (parsed->target) {
            case Domain::Lineage::PaternityDiscoveryTarget::PresumedPartner:
                if (!MARAS::MatchesActor(lineageSvc.GetMotherPartner(childID), akActorId) ||
                    !paternitySvc.IsSecretForPartner(childID)) {
                    MARAS_LOG_WARN("[SkyrimNetActionCoordinator] DiscoverChildPaternity: {} ({:08X}) not eligible partner for {:08X}",
                                   ActorSvc::GetName(akActorId), akActorId, childID);
                    return false;
                }
                SuppressSkyrimNetActionNarrationIfAvailable();
                return paternitySvc.ResolvePaternitySecretForPartner(
                    childID, /*discoveredByPartner=*/true, /*sendEvent=*/true);
            case Domain::Lineage::PaternityDiscoveryTarget::BioFather:
                if (!MARAS::MatchesActor(lineageSvc.GetBioFather(childID), akActorId) ||
                    !paternitySvc.IsSecretForBioFather(childID)) {
                    MARAS_LOG_WARN("[SkyrimNetActionCoordinator] DiscoverChildPaternity: {} ({:08X}) not eligible bio-father for {:08X}",
                                   ActorSvc::GetName(akActorId), akActorId, childID);
                    return false;
                }
                SuppressSkyrimNetActionNarrationIfAvailable();
                return paternitySvc.ResolvePaternitySecretForBioFather(
                    childID, /*discoveredByBioFather=*/true, /*sendEvent=*/true);
        }
        return false;
    }

    bool SkyrimNetActionCoordinator::ConfessAffair(
        RE::Actor* akActor,
        std::string_view affairKey) {
        if (!akActor) {
            return false;
        }

        const RE::FormID akActorId = akActor->GetFormID();
        const auto parsed = Domain::Relationships::ParseAffairChoiceKey(affairKey);
        if (!parsed.has_value()) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] ConfessAffair: invalid affairKey '{}' for {} ({:08X})",
                           affairKey, ActorSvc::GetName(akActorId), akActorId);
            return false;
        }

        const RE::FormID victimId = parsed->primaryActor.raw();
        const RE::FormID affairPartnerId = parsed->secondaryActor.raw();
        MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] ConfessAffair: {} ({:08X}) confessing {:08X} to {:08X}",
                        ActorSvc::GetName(akActorId), akActorId, affairPartnerId, victimId);

        SuppressSkyrimNetActionNarrationIfAvailable();
        const bool success = RelationshipUseCases::GetSingleton().SetCheatingDiscovered(
            akActorId, affairPartnerId, "confessed", victimId);
        if (!success) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] ConfessAffair: SetCheatingDiscovered failed (cheater={:08X}, partner={:08X}, victim={:08X})",
                           akActorId, affairPartnerId, victimId);
        }
        return success;
    }

    bool SkyrimNetActionCoordinator::ExposeAffair(
        RE::Actor* akActor,
        std::string_view affairKey) {
        if (!akActor) {
            return false;
        }

        const RE::FormID akActorId = akActor->GetFormID();
        const auto parsed = Domain::Relationships::ParseAffairChoiceKey(affairKey);
        if (!parsed.has_value()) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] ExposeAffair: invalid affairKey '{}' for {} ({:08X})",
                           affairKey, ActorSvc::GetName(akActorId), akActorId);
            return false;
        }

        const RE::FormID victimId = parsed->primaryActor.raw();
        const RE::FormID cheaterId = parsed->secondaryActor.raw();
        MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] ExposeAffair: {} ({:08X}) exposing {:08X} to {:08X}",
                        ActorSvc::GetName(akActorId), akActorId, cheaterId, victimId);

        SuppressSkyrimNetActionNarrationIfAvailable();
        const bool success = RelationshipUseCases::GetSingleton().SetCheatingDiscovered(
            cheaterId, akActorId, "exposed", victimId);
        if (!success) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] ExposeAffair: SetCheatingDiscovered failed (cheater={:08X}, partner={:08X}, victim={:08X})",
                           cheaterId, akActorId, victimId);
        }
        return success;
    }

    bool SkyrimNetActionCoordinator::ResolveAffair(
        RE::Actor* akActor,
        std::string_view affairKey,
        std::string_view resolution) {
        if (!akActor) {
            return false;
        }

        const RE::FormID akActorId = akActor->GetFormID();
        const auto parsed = Domain::Relationships::ParseAffairChoiceKey(affairKey);
        if (!parsed.has_value()) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] ResolveAffair: invalid affairKey '{}' for {} ({:08X})",
                           affairKey, ActorSvc::GetName(akActorId), akActorId);
            return false;
        }

        const RE::FormID otherPartyId = parsed->primaryActor.raw();
        const RE::FormID affairPartnerId = parsed->secondaryActor.raw();
        MARAS_LOG_DEBUG("[SkyrimNetActionCoordinator] ResolveAffair: {} ({:08X}) other={:08X} affairPartner={:08X} res='{}'",
                        ActorSvc::GetName(akActorId), akActorId, otherPartyId, affairPartnerId, resolution);

        RE::FormID cheaterId = akActorId;
        RE::FormID victimId = otherPartyId;
        auto& relSvc = RelationshipUseCases::GetSingleton();
        if (otherPartyId != 0 && relSvc.HasCheatedOn(otherPartyId, akActorId)) {
            cheaterId = otherPartyId;
            victimId = akActorId;
        }

        SuppressSkyrimNetActionNarrationIfAvailable();
        const bool success = relSvc.SetCheatingDiscovered(cheaterId, affairPartnerId, resolution, victimId);
        if (!success) {
            MARAS_LOG_WARN("[SkyrimNetActionCoordinator] ResolveAffair: SetCheatingDiscovered failed (cheater={:08X}, partner={:08X}, victim={:08X}, res='{}')",
                           cheaterId, affairPartnerId, victimId, resolution);
        }
        return success;
    }

}  // namespace MARAS::App
