#include "maras/app/FamilyLifecycleCoordinator.h"

#include "maras/app/AffectionEventCoordinator.h"
#include "maras/app/AppContext.h"
#include "maras/app/AsyncLlmBatchRunner.h"
#include "maras/app/ChildSpawnCoordinator.h"
#include "maras/app/LineageUseCases.h"
#include "maras/app/PaternityWorkflowCoordinator.h"
#include "maras/app/PersonalHistoryRecorder.h"
#include "maras/app/RelationshipUseCases.h"
#include "maras/domain/lineage/ChildLifecycleRules.h"
#include "maras/domain/lineage/FertilityLifecycleRules.h"
#include "maras/domain/lineage/FertilityRules.h"
#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/ChildSpawnService.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FactionReconciler.h"
#include "maras/engine/JsonService.h"
#include "maras/engine/LocalizationService.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/engine/TrainingCatalogLoader.h"
#include "maras/foundation/EnumUtils.h"
#include "maras/foundation/StringUtils.h"
#include "maras/state/WorldStore.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <vector>

namespace MARAS::App {

    namespace {

        constexpr std::size_t kMaxPromptBirthCouples = 20;
        constexpr std::size_t kMaxPromptTrainingChildren = 10;

        [[nodiscard]] float GetCurrentGameDaysSafe() {
            if (auto* cal = RE::Calendar::GetSingleton()) {
                return cal->GetDaysPassed();
            }
            return 0.0f;
        }

        [[nodiscard]] std::string ResolveActorNameSafe(RE::FormID id) {
            if (id == 0) {
                return {};
            }
            if (id == kPlayerFormID) {
                if (auto* p = RE::PlayerCharacter::GetSingleton()) {
                    const char* n = p->GetName();
                    if (n && n[0] != '\0') {
                        return n;
                    }
                }
                return "Player";
            }
            if (const auto name = SpatialWorldIndex::GetSingleton().GetName(id); !name.empty()) {
                return name;
            }
            if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(id)) {
                const char* n = actor->GetName();
                if (n && n[0] != '\0') {
                    return n;
                }
            }
            return std::format("{:08X}", id);
        }

        [[nodiscard]] std::string FormatParentNamesDisplay(State::ActorId parentA, State::ActorId parentB) {
            const std::string pA = ResolveActorNameSafe(parentA.raw());
            const std::string pB = (parentB != parentA) ? ResolveActorNameSafe(parentB.raw()) : std::string{};
            if (pA.empty()) {
                return pB;
            }
            return pB.empty() ? pA : (pA + " & " + pB);
        }

        [[nodiscard]] std::string ResolveActorSettlementSafe(RE::FormID id) {
            if (id == 0 || id == kPlayerFormID) {
                return {};
            }
            const auto entry = SpatialWorldIndex::GetSingleton().FindByFormID(id);
            if (!entry || entry->editorLocationID == 0) {
                return {};
            }
            if (auto* loc = RE::TESForm::LookupByID<RE::BGSLocation>(entry->editorLocationID)) {
                if (const char* n = loc->GetName(); n && n[0] != '\0') {
                    return n;
                }
            }
            return {};
        }

        [[nodiscard]] std::string DescribeParentForPrompt(const State::WorldStateSnapshot& snap, State::ActorId parentId) {
            if (parentId.IsNull()) {
                return {};
            }
            const std::string name = ResolveActorNameSafe(parentId.raw());
            if (name.empty()) {
                return {};
            }
            std::vector<std::string> traits;
            if (snap.actors) {
                if (const auto* prof = snap.actors->Find(parentId.AsRefId())) {
                    traits.emplace_back(Foundation::SkillTypeToString(prof->skillType));
                    traits.emplace_back(Foundation::SocialClassToString(prof->socialClass));
                }
            }
            if (const std::string locName = ResolveActorSettlementSafe(parentId.raw()); !locName.empty()) {
                traits.push_back(locName);
            }
            if (traits.empty()) {
                return name;
            }
            std::string joined;
            for (std::size_t i = 0; i < traits.size(); ++i) {
                if (i > 0) {
                    joined += ", ";
                }
                joined += traits[i];
            }
            return std::format("{} ({})", name, joined);
        }

        [[nodiscard]] std::string FormatParentsWithContextForPrompt(
            const State::WorldStateSnapshot& snap,
            State::ActorId parentA,
            State::ActorId parentB) {
            const std::string pA = DescribeParentForPrompt(snap, parentA);
            const std::string pB = (parentB != parentA) ? DescribeParentForPrompt(snap, parentB) : std::string{};
            if (pA.empty()) {
                return pB;
            }
            return pB.empty() ? pA : (pA + " & " + pB);
        }

        [[nodiscard]] std::string StatusToPromptString(Foundation::RelationshipStatus s) {
            switch (s) {
                case Foundation::RelationshipStatus::Married: return "married";
                case Foundation::RelationshipStatus::Engaged: return "engaged";
                case Foundation::RelationshipStatus::Dating: return "dating";
                case Foundation::RelationshipStatus::Lover: return "lover";
                default: return "affair";
            }
        }

        [[nodiscard]] std::string ResolveValidationErrorText(Domain::Lineage::ManualChildValidationError err) {
            switch (err) {
                case Domain::Lineage::ManualChildValidationError::SameActor:
                    return Tr("modal.create_child.err_same_actor");
                case Domain::Lineage::ManualChildValidationError::ParentDeceased:
                    return Tr("modal.create_child.err_parent_deceased");
                case Domain::Lineage::ManualChildValidationError::ParentIsChild:
                    return Tr("modal.create_child.err_parent_is_child");
                case Domain::Lineage::ManualChildValidationError::SameSexBiological:
                    return Tr("modal.create_child.err_same_sex");
                case Domain::Lineage::ManualChildValidationError::UnknownSex:
                    return Tr("modal.create_child.err_unknown_sex");
                case Domain::Lineage::ManualChildValidationError::InvalidParents:
                default:
                    return Tr("modal.create_child.err_invalid_parents");
            }
        }

        [[nodiscard]] std::string PickChildNameForParents(RE::FormID motherId, RE::FormID fatherId, bool isFemale) {
            auto& lineage = LineageUseCases::GetSingleton();
            if (auto* motherActor = RE::TESForm::LookupByID<RE::Actor>(motherId)) {
                if (std::string name = lineage.PickRandomChildName(motherActor, isFemale); !name.empty()) {
                    return name;
                }
            }
            if (auto* fatherActor = RE::TESForm::LookupByID<RE::Actor>(fatherId)) {
                if (std::string name = lineage.PickRandomChildName(fatherActor, isFemale); !name.empty()) {
                    return name;
                }
            }
            const std::string raceName = ActorSvc::GetRaceName(motherId);
            if (!raceName.empty()) {
                if (std::string name = lineage.PickRandomChildName(raceName, isFemale); !name.empty()) {
                    return name;
                }
            }
            return lineage.PickRandomChildName("Nord", isFemale);
        }

        [[nodiscard]] std::uint8_t ResolveChildRaceIndexForParents(RE::FormID motherId, RE::FormID fatherId) {
            std::uint8_t raceIdx = ChildSpawnService::ResolveActorFMRRaceIndex(motherId);
            if (raceIdx > 9u && fatherId != 0) {
                raceIdx = ChildSpawnService::ResolveActorFMRRaceIndex(fatherId);
            }
            return (raceIdx <= 9u) ? raceIdx : 255u;
        }

        [[nodiscard]] std::string GetJsonStrSafe(const nlohmann::json& j, std::string_view key) {
            if (!j.is_object()) {
                return {};
            }
            const auto it = j.find(key);
            if (it == j.end() || !it->is_string()) {
                return {};
            }
            return it->get<std::string>();
        }

        [[nodiscard]] RE::FormID ParseHexFormIdSafe(std::string_view hexStr) {
            std::string trimmed = Foundation::StringUtils::TrimStd(hexStr);
            if (trimmed.size() >= 2 && trimmed[0] == '0' && (trimmed[1] == 'x' || trimmed[1] == 'X')) {
                trimmed = trimmed.substr(2);
            }
            if (trimmed.empty() || trimmed.size() > 8) {
                return 0;
            }
            try {
                return static_cast<RE::FormID>(std::stoul(trimmed, nullptr, 16));
            } catch (...) {
                return 0;
            }
        }

        [[nodiscard]] FamilyLifecycleSuggestion BuildBirthSuggestion(
            const Domain::Agency::AutonomousBirthProposal& prop,
            Foundation::RelationshipStatus relStatus) {
            FamilyLifecycleSuggestion s{};
            s.kind = "birth";
            s.motherFormID = prop.motherId.raw();
            s.motherName = ResolveActorNameSafe(prop.motherId.raw());
            s.fatherFormID = prop.fatherId.raw();
            s.fatherName = ResolveActorNameSafe(prop.fatherId.raw());
            s.presumedFatherFormID = prop.presumedFatherId.raw();
            s.isPlayerPartnerSideRelation = prop.isPlayerPartnerSideRelation;
            s.isPhysicalAffair = prop.isPhysicalAffair;
            s.isOpenLover = prop.isOpenLover;
            s.relationshipStatus = StatusToPromptString(relStatus);
            s.reason = prop.reason;
            return s;
        }

        [[nodiscard]] FamilyLifecycleSuggestion BuildTrainingSuggestion(
            const Domain::Agency::FamilyTrainingCandidate& cand,
            std::int32_t classIdx,
            const std::string& reason,
            const Domain::Lineage::TrainingCatalog& cat) {
            FamilyLifecycleSuggestion s{};
            s.kind = "training";
            s.childFormID = cand.childId.raw();
            s.childName = cand.childName;
            s.parentNames = FormatParentNamesDisplay(cand.parentAId, cand.parentBId);
            s.trainingClassIndex = classIdx;
            if (const auto* spec = cat.FindClass(classIdx)) {
                s.trainingClassId = spec->id;
                s.trainingClassName = spec->className;
                s.trainingLocationName = spec->locationName;
            }
            s.reason = reason;
            return s;
        }

    }  // namespace

    FamilyLifecycleCoordinator& FamilyLifecycleCoordinator::GetSingleton() {
        static FamilyLifecycleCoordinator instance;
        return instance;
    }

    void FamilyLifecycleCoordinator::Revert() {
        ClearScanRunning();
        std::lock_guard<std::mutex> lock(manualSuggestionsMutex_);
        lastManualSuggestions_.clear();
    }

    void FamilyLifecycleCoordinator::SetLastFamilyLifecycleDay(float currentGameDay) {
        State::WorldStore::GetSingleton().Modify([currentGameDay](State::WorldState& ws) {
            ws.cooldowns.Write().lastFamilyLifecycleDay = currentGameDay;
        });
    }

    void FamilyLifecycleCoordinator::StoreAndPublishManualSuggestions(
        std::vector<FamilyLifecycleSuggestion> suggestions,
        bool usedLlm) {
        for (std::size_t i = 0; i < suggestions.size(); ++i) {
            suggestions[i].id = std::format("{}_{}", suggestions[i].kind, i);
        }
        {
            std::lock_guard<std::mutex> lock(manualSuggestionsMutex_);
            lastManualSuggestions_ = suggestions;
        }
        GetUiBridgeGateway().SendFamilyLifecycleResults(suggestions, usedLlm);
    }

    void FamilyLifecycleCoordinator::ProcessNativeChildAutoAging(float currentGameDay) {
        if (currentGameDay <= 0.0f) {
            return;
        }

        const auto preSnap = State::WorldStore::GetSingleton().Snapshot();
        if (!preSnap->lineage) {
            return;
        }

        bool anyAutoAging = false;
        for (const auto& [cid, rec] : preSnap->lineage->AllChildren()) {
            (void)cid;
            if (rec.isNativeAutoAging &&
                (rec.stage == Foundation::ChildStage::Unborn || rec.stage == Foundation::ChildStage::Infant)) {
                anyAutoAging = true;
                break;
            }
        }
        if (!anyAutoAging) {
            return;
        }

        const auto meta = LineageUseCases::CaptureWorldActorMetadata(preSnap);
        auto rng = LineageUseCases::MakeEngineRng();

        std::vector<Domain::Lineage::NativeChildAgingTransition> transitions;
        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            transitions = Domain::Lineage::EvaluateNativeChildAutoAging(ws, currentGameDay, *meta, rng);
        });

        if (transitions.empty()) {
            return;
        }

        auto& lineage = LineageUseCases::GetSingleton();
        auto& factions = FactionReconciler::GetSingleton();
        auto& affection = AffectionEventCoordinator::GetSingleton();
        auto& skyrimNet = GetSkyrimNetGateway();
        const bool hasSkyrimNet = skyrimNet.IsAvailable();
        const auto postSnap = State::WorldStore::GetSingleton().Snapshot();
        bool anyBirth = false;

        for (const auto& tr : transitions) {
            const RE::FormID childId = tr.childId.raw();
            if (tr.fromStage == Foundation::ChildStage::Unborn && tr.toStage == Foundation::ChildStage::Infant) {
                anyBirth = true;
                lineage.EvaluateChildBioLineageAtBirth(childId);
                for (const State::ActorId dirty : tr.dirtyActors) {
                    if (!dirty.IsNull() && !dirty.IsPlayer()) {
                        factions.ReconcileActor(dirty.raw());
                    }
                }
                lineage.UpdateChildBothParentsFaction(childId);

                PersonalHistoryRecorder::RecordChildMilestone(childId, "born", tr.childName);
                const auto affTarget = Domain::Lineage::ResolveFertilityAffectionTarget(
                    tr.bioMother, tr.presumedFather, tr.bioFather);
                if (!affTarget.targetActor.IsNull()) {
                    affection.ApplyChildBirthAffection(affTarget.targetActor.raw(), 1);
                }

                MARAS_LOG_INFO("[FamilyLifecycle] Native auto-aging birth: child {:08X} ('{}') born to mother {:08X} & father {:08X}",
                               childId, tr.childName, tr.bioMother.raw(), tr.bioFather.raw());

                if (hasSkyrimNet) {
                    skyrimNet.EmitChildBirth(childId, tr.childName);
                }
                if (tr.evaluateAtBirth) {
                    PaternityWorkflowCoordinator::GetSingleton().EvaluatePaternitySecret(childId);
                }
            } else if (tr.fromStage == Foundation::ChildStage::Infant && tr.toStage == Foundation::ChildStage::Child) {
                PersonalHistoryRecorder::RecordChildMilestone(childId, "grew_child", tr.childName);
                affection.ApplyChildMilestoneForParents(childId, "child");

                MARAS_LOG_INFO("[FamilyLifecycle] Native auto-aging growth: child {:08X} ('{}') reached Stage 2 (Child)",
                               childId, tr.childName);
                if (hasSkyrimNet) {
                    skyrimNet.EmitChildGrewUp(childId, tr.childName);
                }
            }
            if (postSnap && postSnap->lineage) {
                if (const auto* postRec = postSnap->lineage->FindChild(tr.childId)) {
                    GetUiBridgeGateway().OnChildUpdated(*postRec);
                }
            }
        }

        if (anyBirth) {
            lineage.UpdateAllSpousesChildrenFaction();
        }
        GetUiBridgeGateway().SendOverviewData();
    }

    ManualChildCreationResult FamilyLifecycleCoordinator::CommitNativeChildCreation(
        State::ActorId bioMother,
        State::ActorId bioFather,
        Foundation::ChildStage requestedStage,
        std::uint8_t requestedGender,
        std::string_view customName,
        std::optional<bool> secretFromPartnerOverride,
        bool requireNoActiveUnbornOrInfant,
        float currentGameDay) {
        ManualChildCreationResult result{};
        if (bioMother.IsNull() || bioFather.IsNull() || bioMother == bioFather) {
            result.errorMessage = Tr("common.action_rejected_default");
            return result;
        }

        const auto preSnap = State::WorldStore::GetSingleton().Snapshot();
        const State::ActorId otherPartner =
            (preSnap && preSnap->relationships)
                ? preSnap->relationships->FindOtherCommittedPartner(
                      bioMother, bioFather, preSnap->deceased.get())
                : State::ActorId{};

        auto& relUseCases = RelationshipUseCases::GetSingleton();
        if (!bioMother.IsPlayer()) {
            relUseCases.EnsureRegistered(bioMother.raw());
        }
        if (!otherPartner.IsNull() && !otherPartner.IsPlayer()) {
            relUseCases.EnsureRegistered(otherPartner.raw());
        }
        if (!bioFather.IsUnknownFather() && !bioFather.IsPlayer()) {
            relUseCases.EnsureRegistered(bioFather.raw());
        }

        auto rng = LineageUseCases::MakeEngineRng();
        const std::uint8_t gender =
            (requestedGender <= 1u) ? requestedGender : static_cast<std::uint8_t>(rng.NextInt(0, 1));
        const bool isFemale = (gender == 1u);

        std::string childName = Foundation::StringUtils::TrimStd(customName);
        if (childName.empty()) {
            childName = PickChildNameForParents(bioMother.raw(), bioFather.raw(), isFemale);
        }

        const Foundation::ChildStage stage =
            (requestedStage == Foundation::ChildStage::Unborn ||
             requestedStage == Foundation::ChildStage::Infant ||
             requestedStage == Foundation::ChildStage::Child)
                ? requestedStage
                : Foundation::ChildStage::Unborn;

        const std::string fatherName = ResolveActorNameSafe(bioFather.raw());
        const auto* bioRace = ActorSvc::GetRace(bioFather.raw());
        const std::string motherRaceEdid = ActorSvc::GetRaceEditorID(bioMother.raw());
        const std::string presumedRaceEdid =
            !otherPartner.IsNull() ? ActorSvc::GetRaceEditorID(otherPartner.raw()) : std::string{};
        const std::string bioRaceEdid = ActorSvc::GetRaceEditorID(bioFather.raw());

        Domain::Lineage::UnbornChildRegistrationInput input{};
        input.bioMother = bioMother;
        input.bioFather = bioFather;
        input.bioFatherName = fatherName;
        input.bioFatherRaceId = bioRace ? State::FormRawId{ bioRace->GetFormID() } : State::FormRawId{};
        input.motherRaceEditorId = motherRaceEdid;
        input.presumedFatherRaceEditorId = presumedRaceEdid;
        input.bioFatherRaceEditorId = bioRaceEdid;
        input.motherIsWerewolf = ChildSpawnService::IsActorWerewolf(bioMother.raw());
        input.bioFatherIsWerewolf = ChildSpawnService::IsActorWerewolf(bioFather.raw());
        input.conceptionTimestamp = currentGameDay;
        input.initialStage = stage;
        input.customName = childName;
        input.gender = gender;
        input.savedRaceIndex = ResolveChildRaceIndexForParents(bioMother.raw(), bioFather.raw());
        input.isNativeAutoAging = (stage == Foundation::ChildStage::Unborn || stage == Foundation::ChildStage::Infant);
        input.secretFromPartnerOverride = secretFromPartnerOverride;

        const auto metaSnap = State::WorldStore::GetSingleton().Snapshot();
        const auto meta = LineageUseCases::CaptureWorldActorMetadata(
            metaSnap, { bioMother.raw(), otherPartner.raw(), bioFather.raw() });

        Domain::Lineage::UnbornChildRegistrationOutcome outcome{};
        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            if (ws.deceased.Read().IsDeceased(bioMother) || ws.deceased.Read().IsDeceased(bioFather)) {
                return;
            }
            if (requireNoActiveUnbornOrInfant) {
                for (const auto& [cid, existing] : ws.lineage.Read().AllChildren()) {
                    if (!ws.deceased.Read().IsDeceased(State::ActorId{ cid.raw() }) &&
                        existing.bioMother == bioMother &&
                        (existing.stage == Foundation::ChildStage::Unborn ||
                         existing.stage == Foundation::ChildStage::Infant)) {
                        return;
                    }
                }
            }
            outcome = Domain::Lineage::ApplyRegisterUnbornChild(ws, input, *meta, &rng);
            if (!outcome.childId.IsNull()) {
                ws.cooldowns.Write().npcLastConceptionDay[bioMother] = currentGameDay;
            }
        });

        const RE::FormID newChildId = outcome.childId.raw();
        if (newChildId == 0) {
            result.errorMessage = Tr("common.action_rejected_default");
            return result;
        }

        auto& factions = FactionReconciler::GetSingleton();
        for (const State::ActorId dirty : outcome.dirtyActors) {
            if (!dirty.IsNull() && !dirty.IsPlayer()) {
                factions.ReconcileActor(dirty.raw());
            }
        }

        const auto postSnap = State::WorldStore::GetSingleton().Snapshot();
        const State::ChildRecord* postRec =
            (postSnap && postSnap->lineage) ? postSnap->lineage->FindChild(outcome.childId) : nullptr;
        const State::ActorId storedPresumed = postRec ? postRec->presumedFather : State::ActorId{};
        if (postRec) {
            GetUiBridgeGateway().OnChildUpdated(*postRec);
        }

        auto& lineage = LineageUseCases::GetSingleton();
        auto& affection = AffectionEventCoordinator::GetSingleton();
        auto& skyrimNet = GetSkyrimNetGateway();
        const bool hasSkyrimNet = skyrimNet.IsAvailable();
        const auto affTarget = Domain::Lineage::ResolveFertilityAffectionTarget(
            bioMother, storedPresumed, bioFather);

        if (stage == Foundation::ChildStage::Unborn) {
            PersonalHistoryRecorder::RecordChildMilestone(newChildId, "expecting");
            if (!affTarget.targetActor.IsNull()) {
                affection.ApplyPregnancyConceivedAffection(
                    affTarget.targetActor.raw(), affTarget.isPlayerPregnant);
            }
            if (hasSkyrimNet) {
                const RE::FormID partnerForEvent =
                    !otherPartner.IsNull() ? otherPartner.raw() : bioFather.raw();
                skyrimNet.EmitPregnancyAnnounced(
                    bioMother.raw(), partnerForEvent, bioFather.raw(), fatherName, 1);
            }
        } else {
            lineage.EvaluateChildBioLineageAtBirth(newChildId);
            lineage.UpdateChildBothParentsFaction(newChildId);
            lineage.UpdateAllSpousesChildrenFaction();

            PersonalHistoryRecorder::RecordChildMilestone(newChildId, "born", childName);
            if (stage == Foundation::ChildStage::Child) {
                PersonalHistoryRecorder::RecordChildMilestone(newChildId, "grew_child", childName);
            }
            if (!affTarget.targetActor.IsNull()) {
                affection.ApplyChildBirthAffection(affTarget.targetActor.raw(), 1);
            }
            if (hasSkyrimNet) {
                skyrimNet.EmitChildBirth(newChildId, childName);
            }
            if (outcome.evaluateAtBirth) {
                PaternityWorkflowCoordinator::GetSingleton().EvaluatePaternitySecret(newChildId);
            }
        }

        GetUiBridgeGateway().SendOverviewData();

        result.success = true;
        result.childId = newChildId;
        result.childName = childName;
        return result;
    }

    bool FamilyLifecycleCoordinator::ApplyAutonomousBirth(
        const Domain::Agency::AutonomousBirthProposal& proposal,
        float currentGameDay) {
        if (proposal.motherId.IsNull() || proposal.fatherId.IsNull() || proposal.motherId == proposal.fatherId) {
            return false;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        const auto meta = LineageUseCases::CaptureWorldActorMetadata(
            snap, { proposal.motherId.raw(), proposal.fatherId.raw() });
        const auto validation = Domain::Lineage::ValidateManualChildCreation(
            *snap, proposal.motherId, proposal.fatherId, *meta);
        if (!validation.valid) {
            MARAS_LOG_WARN("[FamilyLifecycle] Autonomous birth skipped for {:08X} & {:08X}: parents no longer valid",
                           proposal.motherId.raw(), proposal.fatherId.raw());
            return false;
        }

        const auto eligibleNow = Domain::Agency::FilterEligibleBirthCouples(*snap, currentGameDay, *meta);
        const Domain::Agency::FamilyBirthCandidate* liveCand = nullptr;
        for (const auto& cand : eligibleNow) {
            if (cand.motherId == validation.bioMother && cand.fatherId == validation.bioFather) {
                liveCand = &cand;
                break;
            }
        }
        if (!liveCand) {
            MARAS_LOG_DEBUG("[FamilyLifecycle] Autonomous birth skipped for {:08X} & {:08X}: couple no longer eligible",
                            validation.bioMother.raw(), validation.bioFather.raw());
            return false;
        }

        const bool isSecretFromPartner =
            !liveCand->presumedFatherId.IsNull() && liveCand->isPhysicalAffair;
        const auto res = CommitNativeChildCreation(
            validation.bioMother,
            validation.bioFather,
            Foundation::ChildStage::Unborn,
            /*requestedGender=*/2u,
            /*customName=*/{},
            isSecretFromPartner,
            /*requireNoActiveUnbornOrInfant=*/true,
            currentGameDay);
        if (!res.success) {
            return false;
        }

        MARAS_LOG_INFO(
            "[FamilyLifecycle] Autonomous conception created synthetic Unborn {:08X} ('{}') for {} ({:08X}) & {} ({:08X}) "
            "[sideRelation={}, physicalAffair={}, secretFromPartner={}]",
            res.childId, res.childName,
            ResolveActorNameSafe(validation.bioMother.raw()), validation.bioMother.raw(),
            ResolveActorNameSafe(validation.bioFather.raw()), validation.bioFather.raw(),
            liveCand->isPlayerPartnerSideRelation, liveCand->isPhysicalAffair, isSecretFromPartner);
        return true;
    }

    bool FamilyLifecycleCoordinator::ApplyAutonomousTraining(
        const Domain::Agency::AutonomousTrainingProposal& proposal) {
        const RE::FormID childId = proposal.childId.raw();
        if (childId == 0 || proposal.trainingClassIndex < 0) {
            return false;
        }

        std::string reason;
        const bool ok = LineageUseCases::GetSingleton().SendChildToTraining(
            childId, proposal.trainingClassIndex, &reason);
        if (!ok) {
            MARAS_LOG_WARN("[FamilyLifecycle] Autonomous SendChildToTraining failed for {:08X} (class={}): {}",
                           childId, proposal.trainingClassIndex, reason);
            return false;
        }

        MARAS_LOG_INFO("[FamilyLifecycle] Autonomous training started for child {:08X} (classIdx={}, reason='{}')",
                       childId, proposal.trainingClassIndex, proposal.reason);
        GetUiBridgeGateway().SendOverviewData();
        return true;
    }

    void FamilyLifecycleCoordinator::TryScheduledFamilyLifecycle(float currentGameDay) {
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        const auto gate = Domain::Agency::EvaluateScheduledFamilyLifecycleGate(*snap, currentGameDay);
        if (gate == Domain::Agency::ScheduledFamilyLifecycleGate::SeedBaseline) {
            SetLastFamilyLifecycleDay(currentGameDay);
            MARAS_LOG_DEBUG("[FamilyLifecycle] Seeded baseline lastFamilyLifecycleDay={:.2f}", currentGameDay);
            return;
        }
        if (gate != Domain::Agency::ScheduledFamilyLifecycleGate::Run) {
            return;
        }
        RunFamilyLifecycleScanImpl(currentGameDay, /*autoApply=*/true, /*updateScheduleCooldown=*/true);
    }

    bool FamilyLifecycleCoordinator::RunManualFamilyLifecycleScan(bool autoApply) {
        const float currentGameDay = GetCurrentGameDaysSafe();
        if (runningScan_.load(std::memory_order_acquire)) {
            MARAS_LOG_DEBUG("[FamilyLifecycle] Manual scan skipped: another family scan is already in flight");
            if (!autoApply) {
                StoreAndPublishManualSuggestions({}, false);
            }
            return false;
        }
        RunFamilyLifecycleScanImpl(currentGameDay, autoApply, /*updateScheduleCooldown=*/false);
        return true;
    }

    bool FamilyLifecycleCoordinator::ApplyManualFamilySuggestionById(std::string_view suggestionId) {
        if (suggestionId.empty()) {
            return false;
        }
        std::optional<FamilyLifecycleSuggestion> matched;
        {
            std::lock_guard<std::mutex> lock(manualSuggestionsMutex_);
            for (const auto& s : lastManualSuggestions_) {
                if (s.id == suggestionId) {
                    matched = s;
                    break;
                }
            }
        }
        if (!matched.has_value()) {
            return false;
        }
        if (matched->kind == "birth") {
            return ApplyManualFamilyBirth(matched->motherFormID, matched->fatherFormID, matched->reason);
        }
        if (matched->kind == "training") {
            return ApplyManualFamilyTraining(matched->childFormID, matched->trainingClassIndex, matched->reason);
        }
        return false;
    }

    bool FamilyLifecycleCoordinator::ApplyManualFamilyBirth(
        RE::FormID motherId,
        RE::FormID fatherId,
        const std::string& reason) {
        if (motherId == 0 || fatherId == 0) {
            return false;
        }
        Domain::Agency::AutonomousBirthProposal prop{};
        prop.motherId = State::ActorId{ motherId };
        prop.fatherId = State::ActorId{ fatherId };
        prop.reason = reason;
        return ApplyAutonomousBirth(prop, GetCurrentGameDaysSafe());
    }

    bool FamilyLifecycleCoordinator::ApplyManualFamilyTraining(
        RE::FormID childId,
        std::int32_t trainingClassIndex,
        const std::string& reason) {
        if (childId == 0 || trainingClassIndex < 0) {
            return false;
        }
        Domain::Agency::AutonomousTrainingProposal prop{};
        prop.childId = State::ChildId{ childId };
        prop.trainingClassIndex = trainingClassIndex;
        prop.reason = reason;
        return ApplyAutonomousTraining(prop);
    }

    void FamilyLifecycleCoordinator::RunFamilyLifecycleScanImpl(
        float currentGameDay,
        bool autoApply,
        bool updateScheduleCooldown) {
        if (runningScan_.exchange(true, std::memory_order_acq_rel)) {
            if (!autoApply) {
                StoreAndPublishManualSuggestions({}, false);
            }
            return;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        const auto meta = LineageUseCases::CaptureWorldActorMetadata(snap);
        const auto& catalogLoader = Engine::TrainingCatalogLoader::GetSingleton();
        const auto& catalog = catalogLoader.GetCatalog();

        auto birthCandidates = Domain::Agency::FilterEligibleBirthCouples(*snap, currentGameDay, *meta);
        std::vector<Domain::Agency::FamilyTrainingCandidate> trainingCandidates;
        if (ChildSpawnCoordinator::GetSingleton().HasAdultChildSpawner()) {
            trainingCandidates = Domain::Agency::FilterEligibleTrainingChildren(
                *snap, currentGameDay, catalog, *meta, &catalogLoader.GetAffiliationPort());
        }

        if (birthCandidates.empty() && trainingCandidates.empty()) {
            if (updateScheduleCooldown) {
                SetLastFamilyLifecycleDay(currentGameDay);
            }
            ClearScanRunning();
            MARAS_LOG_DEBUG("[FamilyLifecycle] Family scan on day {:.2f} (autoApply={}): 0 eligible birth/training candidates",
                            currentGameDay, autoApply);
            if (!autoApply) {
                StoreAndPublishManualSuggestions({}, false);
            }
            return;
        }

        auto rng = LineageUseCases::MakeEngineRng();
        const bool useLLM = GetSkyrimNetGateway().IsAvailable() && snap->settings && snap->settings->matchmakingUseLLM;
        if (!useLLM) {
            const auto plan = Domain::Agency::RollAutonomousFamilyEvents(
                birthCandidates,
                trainingCandidates,
                rng,
                /*forcePickWhenAvailable=*/!autoApply);
            if (updateScheduleCooldown) {
                SetLastFamilyLifecycleDay(currentGameDay);
            }
            if (autoApply) {
                if (plan.birth.has_value()) {
                    ApplyAutonomousBirth(*plan.birth, currentGameDay);
                }
                if (plan.training.has_value()) {
                    ApplyAutonomousTraining(*plan.training);
                }
            } else {
                std::vector<FamilyLifecycleSuggestion> suggestions;
                if (plan.birth.has_value()) {
                    Foundation::RelationshipStatus relStatus = Foundation::RelationshipStatus::Married;
                    for (const auto& c : birthCandidates) {
                        if (c.motherId == plan.birth->motherId && c.fatherId == plan.birth->fatherId) {
                            relStatus = c.relationshipStatus;
                            break;
                        }
                    }
                    suggestions.push_back(BuildBirthSuggestion(*plan.birth, relStatus));
                }
                if (plan.training.has_value()) {
                    for (const auto& t : trainingCandidates) {
                        if (t.childId == plan.training->childId) {
                            suggestions.push_back(BuildTrainingSuggestion(
                                t, plan.training->trainingClassIndex, plan.training->reason, catalog));
                            break;
                        }
                    }
                }
                StoreAndPublishManualSuggestions(std::move(suggestions), /*usedLlm=*/false);
            }
            ClearScanRunning();
            return;
        }

        // Sample up to 20 birth couples via weighted draws without replacement so non-Married and
        // higher-FormID couples are not perpetually cut off behind 20+ vanilla Married couples.
        birthCandidates = Domain::Agency::SampleBirthShortlistWeighted(
            birthCandidates, kMaxPromptBirthCouples, rng);
        if (trainingCandidates.size() > kMaxPromptTrainingChildren) {
            trainingCandidates.resize(kMaxPromptTrainingChildren);
        }

        nlohmann::json ctx = nlohmann::json::object();
        ctx["gameDay"] = std::format("{:.1f}", currentGameDay);
        ctx["maxBirths"] = birthCandidates.empty() ? 0 : 1;
        ctx["maxTrainings"] = trainingCandidates.empty() ? 0 : 1;

        std::string birthLines;
        for (const auto& c : birthCandidates) {
            const std::string mName = ResolveActorNameSafe(c.motherId.raw());
            const std::string fName = ResolveActorNameSafe(c.fatherId.raw());
            const std::string bg = FormatParentsWithContextForPrompt(*snap, c.motherId, c.fatherId);
            std::string tag = StatusToPromptString(c.relationshipStatus);
            if (c.isPlayerPartnerSideRelation) {
                tag += c.isPhysicalAffair ? ", side physical affair" : ", open side lover";
            }
            birthLines += std::format(
                "- Mother: {} | Father: {} | Background: {} | Status: {} | Days together: {:.0f} | Existing shared children: {}\n",
                mName, fName, bg, tag, c.daysTogether, c.coupleLivingChildren);
        }
        if (birthLines.empty()) {
            birthLines = "(None eligible this cycle)\n";
        }
        ctx["eligibleBirthCouples"] = birthLines;
        ctx["eligibleBirthCount"] = birthCandidates.size();

        std::string catalogLines;
        if (!trainingCandidates.empty()) {
            for (const auto& spec : catalog.AllClasses()) {
                catalogLines += std::format(
                    "- {}: {} @ {} (discipline: {}{})\n",
                    spec.id,
                    spec.className,
                    spec.locationName,
                    Foundation::SkillTypeToString(spec.mappedSkillType),
                    spec.requiresBeastblood ? ", REQUIRES Beastblood" : "");
            }
        } else {
            catalogLines = "(No eligible children this cycle)\n";
        }
        ctx["trainingCatalog"] = catalogLines;

        std::string trainLines;
        for (const auto& t : trainingCandidates) {
            const std::string parentsStr = FormatParentsWithContextForPrompt(*snap, t.parentAId, t.parentBId);
            std::string guildTies;
            for (const std::int32_t classIdx : t.parentAffiliatedClassIndices) {
                if (const auto* spec = catalog.FindClass(classIdx)) {
                    if (!guildTies.empty()) {
                        guildTies += ", ";
                    }
                    guildTies += spec->id;
                }
            }
            const std::string tiesSegment =
                guildTies.empty() ? std::string{} : std::format(" | Parent guild ties: [{}]", guildTies);
            const std::string daysSegment =
                t.isPreExistingPlacedChild ? std::string("pre-existing") : std::format("{:.0f}", t.daysInStage2);
            trainLines += std::format(
                "- ChildId: {:08X} | Name: {} | Parents: {}{} | Beastblood: {} | Days as child: {}\n",
                t.childId.raw(),
                t.childName,
                parentsStr,
                tiesSegment,
                t.hasBeastblood ? "yes" : "no",
                daysSegment);
        }
        if (trainLines.empty()) {
            trainLines = "(None eligible this cycle)\n";
        }
        ctx["eligibleTrainingChildren"] = trainLines;
        ctx["eligibleTrainingCount"] = trainingCandidates.size();

        struct FamilyScanPayload {
            nlohmann::json contextJson;
            nlohmann::json parsedResponse;
        };

        LlmBatchCallbacks<FamilyScanPayload> callbacks;
        callbacks.submitTask = [](FamilyScanPayload& payload, auto reportDone) -> bool {
            return GetSkyrimNetGateway().SendCustomPromptToLLM(
                "maras_evaluations/maras_family_lifecycle",
                std::string(kLlmVariantMatchmaking),
                payload.contextJson.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace),
                [reportDone = std::move(reportDone)](const char* rawResp, int success) {
                    if (!success || !rawResp) {
                        reportDone(false, false, "LLM request failed for world family lifecycle scan", nullptr);
                        return;
                    }
                    const nlohmann::json parsed = JsonService::ParseLLMJson(rawResp);
                    if (parsed.is_discarded() || !parsed.is_object()) {
                        reportDone(false, true, "Invalid JSON payload from world family lifecycle scan", nullptr);
                        return;
                    }
                    reportDone(true, false, {}, [parsed](FamilyScanPayload& p) {
                        p.parsedResponse = parsed;
                    });
                });
        };
        callbacks.formatFailureLine = [](const FamilyScanPayload&, const std::string& reason) {
            return std::format("World Family Lifecycle: {}", reason);
        };
        callbacks.onAllResolved = [this,
                                   currentGameDay,
                                   autoApply,
                                   updateScheduleCooldown,
                                   birthCandidates = std::move(birthCandidates),
                                   trainingCandidates = std::move(trainingCandidates)](
                                      const std::shared_ptr<LlmBatchState<FamilyScanPayload>>& state) {
            if (updateScheduleCooldown) {
                SetLastFamilyLifecycleDay(currentGameDay);
            }

            const auto& catalogNow = Engine::TrainingCatalogLoader::GetSingleton().GetCatalog();
            bool resolvedBirth = false;
            bool resolvedTraining = false;
            std::vector<FamilyLifecycleSuggestion> suggestions;

            for (const auto& item : state->tasks) {
                if (!item.success || !item.payload.parsedResponse.is_object()) {
                    continue;
                }
                const auto& resp = item.payload.parsedResponse;

                if (!resolvedBirth && resp.contains("births") && resp["births"].is_array()) {
                    for (const auto& entry : resp["births"]) {
                        if (!entry.is_object()) {
                            continue;
                        }
                        const std::string mName = Foundation::StringUtils::TrimStd(GetJsonStrSafe(entry, "mother"));
                        const std::string fName = Foundation::StringUtils::TrimStd(GetJsonStrSafe(entry, "father"));
                        const std::string reason = GetJsonStrSafe(entry, "reason");
                        if (mName.empty() || fName.empty()) {
                            continue;
                        }
                        for (const auto& cand : birthCandidates) {
                            const std::string candM = ResolveActorNameSafe(cand.motherId.raw());
                            const std::string candF = ResolveActorNameSafe(cand.fatherId.raw());
                            if (Foundation::StringUtils::CaseInsensitiveEquals(mName, candM) &&
                                Foundation::StringUtils::CaseInsensitiveEquals(fName, candF)) {
                                Domain::Agency::AutonomousBirthProposal prop{};
                                prop.motherId = cand.motherId;
                                prop.fatherId = cand.fatherId;
                                prop.presumedFatherId = cand.presumedFatherId;
                                prop.isPlayerPartnerSideRelation = cand.isPlayerPartnerSideRelation;
                                prop.isPhysicalAffair = cand.isPhysicalAffair;
                                prop.isOpenLover = cand.isOpenLover;
                                prop.reason = reason;
                                if (autoApply) {
                                    if (ApplyAutonomousBirth(prop, currentGameDay)) {
                                        resolvedBirth = true;
                                    }
                                } else {
                                    suggestions.push_back(BuildBirthSuggestion(prop, cand.relationshipStatus));
                                    resolvedBirth = true;
                                }
                                break;
                            }
                        }
                        if (resolvedBirth) {
                            break;
                        }
                    }
                }

                if (!resolvedTraining && resp.contains("trainings") && resp["trainings"].is_array()) {
                    for (const auto& entry : resp["trainings"]) {
                        if (!entry.is_object()) {
                            continue;
                        }
                        const RE::FormID parsedChildId = ParseHexFormIdSafe(GetJsonStrSafe(entry, "childId"));
                        const std::string childNameStr = Foundation::StringUtils::TrimStd(GetJsonStrSafe(entry, "childName"));
                        const std::string trainingIdStr = Foundation::StringUtils::TrimStd(GetJsonStrSafe(entry, "trainingId"));
                        const std::string reason = GetJsonStrSafe(entry, "reason");
                        if (trainingIdStr.empty()) {
                            continue;
                        }

                        const Domain::Agency::FamilyTrainingCandidate* matchedChild = nullptr;
                        for (const auto& cand : trainingCandidates) {
                            if ((parsedChildId != 0 && cand.childId.raw() == parsedChildId) ||
                                (!childNameStr.empty() && Foundation::StringUtils::CaseInsensitiveEquals(childNameStr, cand.childName))) {
                                matchedChild = &cand;
                                break;
                            }
                        }
                        if (!matchedChild) {
                            continue;
                        }

                        std::int32_t matchedClassIdx = -1;
                        for (const std::int32_t classIdx : matchedChild->eligibleClassIndices) {
                            const auto* spec = catalogNow.FindClass(classIdx);
                            if (spec && (Foundation::StringUtils::CaseInsensitiveEquals(trainingIdStr, spec->id) ||
                                         Foundation::StringUtils::CaseInsensitiveEquals(trainingIdStr, spec->className) ||
                                         Foundation::StringUtils::CaseInsensitiveEquals(trainingIdStr, spec->locationName))) {
                                matchedClassIdx = classIdx;
                                break;
                            }
                        }
                        if (matchedClassIdx < 0) {
                            continue;
                        }

                        if (autoApply) {
                            Domain::Agency::AutonomousTrainingProposal prop{};
                            prop.childId = matchedChild->childId;
                            prop.trainingClassIndex = matchedClassIdx;
                            prop.reason = reason;
                            if (ApplyAutonomousTraining(prop)) {
                                resolvedTraining = true;
                                break;
                            }
                        } else {
                            suggestions.push_back(
                                BuildTrainingSuggestion(*matchedChild, matchedClassIdx, reason, catalogNow));
                            resolvedTraining = true;
                            break;
                        }
                    }
                }
            }

            if (!autoApply) {
                StoreAndPublishManualSuggestions(std::move(suggestions), /*usedLlm=*/true);
            }
            ClearScanRunning();
        };

        RunLlmBatch<FamilyScanPayload>(
            Tr("modal.llm_retry.batch_family_lifecycle"),
            std::string(kLlmVariantMatchmaking),
            { FamilyScanPayload{ std::move(ctx), {} } },
            std::move(callbacks),
            GetSessionEpoch());
    }

    ManualChildCreationResult FamilyLifecycleCoordinator::CreateChildFromDashboard(
        const ManualChildCreationRequest& req) {
        ManualChildCreationResult result{};
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        const auto meta = LineageUseCases::CaptureActorMetadata({ req.parentA, req.parentB });

        const auto validation = Domain::Lineage::ValidateManualChildCreation(
            *snap, State::ActorId{ req.parentA }, State::ActorId{ req.parentB }, *meta);
        if (!validation.valid) {
            result.errorMessage = ResolveValidationErrorText(validation.error);
            MARAS_LOG_WARN("[FamilyLifecycle] CreateChildFromDashboard rejected ({:08X}, {:08X}): {}",
                           req.parentA, req.parentB, result.errorMessage);
            return result;
        }

        const bool isSecretFromPartner =
            validation.motherHasOtherMainPartner &&
            req.secretFromPartner.value_or(validation.isAffairConception);

        result = CommitNativeChildCreation(
            validation.bioMother,
            validation.bioFather,
            req.stage,
            req.gender,
            req.customName,
            isSecretFromPartner,
            /*requireNoActiveUnbornOrInfant=*/false,
            GetCurrentGameDaysSafe());
        if (!result.success) {
            return result;
        }

        MARAS_LOG_INFO(
            "[FamilyLifecycle] Dashboard created synthetic child {:08X} ('{}', stage={}, gender={}) for mother {:08X} & father {:08X} (secretFromPartner={})",
            result.childId, result.childName, static_cast<int>(req.stage), static_cast<int>(req.gender),
            validation.bioMother.raw(), validation.bioFather.raw(), isSecretFromPartner);
        return result;
    }

}  // namespace MARAS::App
