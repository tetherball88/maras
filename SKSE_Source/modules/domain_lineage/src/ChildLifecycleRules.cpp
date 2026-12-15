#include "maras/domain/lineage/ChildLifecycleRules.h"

#include "maras/domain/lineage/FertilityRules.h"

#include <algorithm>

namespace MARAS::Domain::Lineage {

    namespace {

        [[nodiscard]] bool IsMainPartnerStatus(Foundation::RelationshipStatus status) noexcept {
            return status == Foundation::RelationshipStatus::Married ||
                   status == Foundation::RelationshipStatus::Engaged ||
                   status == Foundation::RelationshipStatus::Dating;
        }

    }  // namespace

    std::vector<NativeChildAgingTransition> EvaluateNativeChildAutoAging(
        State::WorldState& ws,
        float currentGameDay,
        const State::IActorMetadataProvider& meta,
        Foundation::IRng& rng) {
        std::vector<NativeChildAgingTransition> transitions;
        if (currentGameDay <= 0.0f) {
            return transitions;
        }

        const auto& settings = ws.settings.Read();
        const float pregDays = static_cast<float>(std::clamp(
            settings.nativePregnancyDays, State::kMinNativePregnancyDays, State::kMaxNativePregnancyDays));
        const float infancyDays = static_cast<float>(std::clamp(
            settings.nativeInfancyDays, State::kMinNativeInfancyDays, State::kMaxNativeInfancyDays));

        // Collect due child IDs first to avoid mutating while iterating.
        std::vector<ChildId> candidateIds;
        {
            const auto& lineage = ws.lineage.Read();
            const auto& deceased = ws.deceased.Read();
            candidateIds.reserve(lineage.AllChildren().size());
            for (const auto& [cid, rec] : lineage.AllChildren()) {
                if (!rec.isNativeAutoAging) {
                    continue;
                }
                if (deceased.IsDeceased(ActorId{ cid.raw() })) {
                    continue;
                }
                if (rec.stage == ChildStage::Unborn) {
                    const float startDay = rec.conceptionTimestamp > 0.0f
                                               ? rec.conceptionTimestamp
                                               : static_cast<float>(rec.timestamp);
                    if (startDay > 0.0f && (currentGameDay - startDay) >= pregDays) {
                        candidateIds.push_back(cid);
                    }
                } else if (rec.stage == ChildStage::Infant) {
                    const float startDay = rec.birthTimestamp > 0.0f
                                               ? rec.birthTimestamp
                                               : static_cast<float>(rec.timestamp);
                    if (startDay > 0.0f && (currentGameDay - startDay) >= infancyDays) {
                        candidateIds.push_back(cid);
                    }
                }
            }
        }

        if (candidateIds.empty()) {
            return transitions;
        }

        std::sort(candidateIds.begin(), candidateIds.end());

        for (const ChildId cid : candidateIds) {
            const auto* cur = ws.lineage.Read().FindChild(cid);
            if (!cur || !cur->isNativeAutoAging) {
                continue;
            }

            if (cur->stage == ChildStage::Unborn) {
                const ActorId mother = cur->bioMother;
                if (mother.IsNull()) {
                    continue;
                }
                const auto promo = ApplyPromoteUnbornToInfant(
                    ws,
                    mother,
                    currentGameDay,
                    cur->name,
                    cur->bioFather,
                    /*motherIsWerewolf=*/false,
                    /*fatherIsWerewolf=*/false,
                    meta,
                    rng,
                    cid);
                if (!promo.promoted) {
                    continue;
                }
                const auto* post = ws.lineage.Read().FindChild(cid);
                NativeChildAgingTransition tr{};
                tr.childId = cid;
                tr.childName = post ? post->name : std::string{};
                tr.fromStage = ChildStage::Unborn;
                tr.toStage = ChildStage::Infant;
                tr.bioMother = mother;
                tr.bioFather = promo.bioFather;
                tr.presumedFather = promo.presumedFather;
                tr.hasActivePaternitySecret = promo.isSecretForPartner || promo.isSecretForBioFather;
                tr.evaluateAtBirth = promo.evaluateAtBirth;
                tr.dirtyActors = promo.dirtyActors;
                transitions.push_back(std::move(tr));
            } else if (cur->stage == ChildStage::Infant) {
                auto* rec = ws.lineage.Write().FindChildMutable(cid);
                if (!rec) {
                    continue;
                }
                NativeChildAgingTransition tr{};
                tr.childId = cid;
                tr.childName = rec->name;
                tr.fromStage = ChildStage::Infant;
                tr.toStage = ChildStage::Child;
                tr.bioMother = rec->bioMother;
                tr.bioFather = rec->bioFather;
                tr.presumedFather = rec->presumedFather;
                tr.hasActivePaternitySecret =
                    rec->paternitySecret.isSecretForPartner || rec->paternitySecret.isSecretForBioFather;

                rec->stage = ChildStage::Child;
                rec->timestamp = static_cast<std::int32_t>(currentGameDay);
                // Stage 2 reached: native auto-aging is complete (further growth is via Training).
                rec->isNativeAutoAging = false;

                transitions.push_back(std::move(tr));
            }
        }

        return transitions;
    }

    ManualChildCreationValidation ValidateManualChildCreation(
        const State::WorldStateSnapshot& snap,
        ActorId parentA,
        ActorId parentB,
        const State::IActorMetadataProvider& meta) {
        ManualChildCreationValidation out{};

        if (parentA.IsNull() || parentB.IsNull() ||
            parentA.IsUnknownFather() || parentB.IsUnknownFather() ||
            parentA.IsSyntheticChild() || parentB.IsSyntheticChild()) {
            out.error = ManualChildValidationError::InvalidParents;
            return out;
        }
        if (parentA == parentB) {
            out.error = ManualChildValidationError::SameActor;
            return out;
        }
        if (!meta.IsAliveAndValid(parentA) || !meta.IsAliveAndValid(parentB) ||
            (snap.deceased && (snap.deceased->IsDeceased(parentA) || snap.deceased->IsDeceased(parentB)))) {
            out.error = ManualChildValidationError::ParentDeceased;
            return out;
        }
        if (snap.lineage) {
            const auto* childA = snap.lineage->FindChild(ChildId{ parentA.raw() });
            const auto* childB = snap.lineage->FindChild(ChildId{ parentB.raw() });
            if ((childA && childA->stage != ChildStage::Adult) ||
                (childB && childB->stage != ChildStage::Adult)) {
                out.error = ManualChildValidationError::ParentIsChild;
                return out;
            }
        }

        const ActorSex sexA = meta.GetSex(parentA);
        const ActorSex sexB = meta.GetSex(parentB);
        if (sexA == ActorSex::Unknown || sexB == ActorSex::Unknown) {
            out.error = ManualChildValidationError::UnknownSex;
            return out;
        }
        if (sexA == sexB) {
            out.error = ManualChildValidationError::SameSexBiological;
            return out;
        }

        out.bioMother = (sexA == ActorSex::Female) ? parentA : parentB;
        out.bioFather = (sexA == ActorSex::Male) ? parentA : parentB;

        const ActorId motherMain =
            snap.relationships
                ? snap.relationships->FindOtherCommittedPartner(out.bioMother, out.bioFather, snap.deceased.get())
                : ActorId{};
        if (!motherMain.IsNull() && motherMain != out.bioFather) {
            out.presumedFather = motherMain;
            out.motherHasOtherMainPartner = true;
            const bool isOpen = snap.relationships && snap.relationships->IsPairOpen(out.bioMother, motherMain);
            const bool isMainBetweenParents =
                snap.relationships && IsMainPartnerStatus(snap.relationships->GetStatus(out.bioMother, out.bioFather));
            out.isAffairConception = !isOpen && !isMainBetweenParents;
        }

        out.valid = true;
        out.error = ManualChildValidationError::None;
        return out;
    }

}  // namespace MARAS::Domain::Lineage
