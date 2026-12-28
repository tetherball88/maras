#include "maras/domain/lineage/FertilityLifecycleRules.h"

#include "maras/foundation/StringUtils.h"

#include <algorithm>
#include <cmath>

namespace MARAS::Domain::Lineage {

    namespace {
        [[nodiscard]] bool RecordMatchesMother(const State::ChildRecord& rec, ActorId motherId) noexcept {
            if (motherId.IsNull()) {
                return true;
            }
            return rec.guardians.HasGuardian(motherId) || rec.bioMother == motherId;
        }

        [[nodiscard]] bool IsRealFatherId(ActorId id) noexcept {
            return !id.IsNull() && !id.IsUnknownFather();
        }

        [[nodiscard]] bool AreMarried(
            const State::WorldStateSnapshot& snap,
            ActorId a,
            ActorId b) noexcept {
            return snap.relationships && !a.IsNull() && !b.IsNull() &&
                   snap.relationships->GetStatus(a, b) == Foundation::RelationshipStatus::Married;
        }

        [[nodiscard]] bool IsMarriedToPlayer(
            const State::WorldStateSnapshot& snap,
            ActorId npcId) noexcept {
            return !npcId.IsNull() && !npcId.IsPlayer() && AreMarried(snap, ActorId::Player(), npcId);
        }

        [[nodiscard]] bool ContainsChildId(const std::vector<ChildId>& ids, ChildId target) noexcept {
            return std::find(ids.begin(), ids.end(), target) != ids.end();
        }
    }  // namespace

    FertilityProvider ParseFertilityProvider(std::string_view raw) noexcept {
        if (Foundation::StringUtils::CaseInsensitiveEquals(raw, "FMR") ||
            Foundation::StringUtils::CaseInsensitiveEquals(raw, "FertilityMode")) {
            return FertilityProvider::Fmr;
        }
        if (Foundation::StringUtils::CaseInsensitiveEquals(raw, "BF") ||
            Foundation::StringUtils::CaseInsensitiveEquals(raw, "BeeingFemale")) {
            return FertilityProvider::BeeingFemale;
        }
        return FertilityProvider::Unknown;
    }

    BfCycleStateAction ClassifyBfCycleState(std::int32_t currentState) noexcept {
        if (currentState == 5 || currentState == 6 || currentState == 7) {
            return BfCycleStateAction::VisibleTrimesterReveal;
        }
        if (currentState == 8) {
            return BfCycleStateAction::RecoveryDelivery;
        }
        return BfCycleStateAction::None;
    }

    BfCycleStateAction ClassifyBfUnbornReconciliation(
        std::int32_t currentState,
        std::int32_t bfNumChilds,
        float lastBornGameDay,
        float earliestConceptionGameDay,
        float currentGameDay,
        bool hasActiveDeliveryBatch,
        bool bfBirthCountIncreased) noexcept {
        if (const auto direct = ClassifyBfCycleState(currentState);
            direct != BfCycleStateAction::None) {
            return direct;
        }

        if (currentState < 0 || currentState >= 4 || bfNumChilds > 0) {
            return BfCycleStateAction::None;
        }

        // Mother returned to a non-pregnant cycle state (0..3) with no active fetuses in BF.
        // Promote to Infant if labor had started, BF recorded a birth timestamp on/after conception,
        // or BF's lifetime FW.NumBirth counter increased since conception (covers BabySpawn == 0).
        constexpr float kBirthClockToleranceDays = 0.05f;
        const bool birthRecordedSinceConception =
            lastBornGameDay > 0.0f &&
            (earliestConceptionGameDay <= 0.0f ||
             lastBornGameDay >= earliestConceptionGameDay - kBirthClockToleranceDays);
        if (hasActiveDeliveryBatch || birthRecordedSinceConception || bfBirthCountIncreased) {
            return BfCycleStateAction::RecoveryDelivery;
        }

        // Active non-pregnant cycle state (1..3) with no birth recorded and >=12 in-game hours
        // since conception (avoids racing right after conception before BF writes state 4).
        constexpr float kStaleUnbornGraceDays = 0.5f;
        if (currentState >= 1 && currentState <= 3 &&
            earliestConceptionGameDay > 0.0f &&
            currentGameDay >= earliestConceptionGameDay + kStaleUnbornGraceDays) {
            return BfCycleStateAction::ClearStaleUnborn;
        }

        return BfCycleStateAction::None;
    }

    FmrUnbornReconciliationAction ClassifyFmrUnbornReconciliation(
        bool isTrackedInFmr,
        float fmrLastConception,
        float fmrBabyAdded,
        float fmrLastBirth,
        std::int32_t fmrImmersiveRank,
        float earliestConceptionGameDay,
        float currentGameDay) noexcept {
        constexpr float kBirthClockToleranceDays = 0.05f;
        constexpr float kStaleUnbornGraceDays = 0.5f;

        if (!isTrackedInFmr) {
            if (earliestConceptionGameDay > 0.0f &&
                currentGameDay >= earliestConceptionGameDay + kStaleUnbornGraceDays) {
                return FmrUnbornReconciliationAction::ClearStaleUnborn;
            }
            return FmrUnbornReconciliationAction::None;
        }

        if (fmrLastConception > 0.0f) {
            if (IsFmrVisiblePregnancyRank(fmrImmersiveRank)) {
                return FmrUnbornReconciliationAction::VisiblePregnancyReveal;
            }
            return FmrUnbornReconciliationAction::None;
        }

        const bool birthRecordedSinceConception =
            fmrBabyAdded > 0.0f ||
            (fmrLastBirth > 0.0f &&
             (earliestConceptionGameDay <= 0.0f ||
              fmrLastBirth >= earliestConceptionGameDay - kBirthClockToleranceDays));
        if (birthRecordedSinceConception) {
            return FmrUnbornReconciliationAction::PromoteToInfant;
        }

        if (earliestConceptionGameDay > 0.0f &&
            currentGameDay >= earliestConceptionGameDay + kStaleUnbornGraceDays) {
            return FmrUnbornReconciliationAction::ClearStaleUnborn;
        }

        return FmrUnbornReconciliationAction::None;
    }

    std::vector<ActorId> CollectExternalFertilityUnbornMothers(
        const State::LineageTable& lineage) {
        std::vector<ActorId> mothers;
        for (const auto& [cid, rec] : lineage.AllChildren()) {
            if (rec.stage != ChildStage::Unborn || rec.isNativeAutoAging || rec.bioMother.IsNull()) {
                continue;
            }
            if (std::find(mothers.begin(), mothers.end(), rec.bioMother) == mothers.end()) {
                mothers.push_back(rec.bioMother);
            }
        }
        std::sort(mothers.begin(), mothers.end());
        return mothers;
    }

    bool HasExternalFertilityUnbornForMother(
        const State::LineageTable& lineage,
        ActorId motherId) noexcept {
        if (motherId.IsNull()) {
            return false;
        }
        for (const auto& [cid, rec] : lineage.AllChildren()) {
            if (rec.stage == ChildStage::Unborn && !rec.isNativeAutoAging && rec.bioMother == motherId) {
                return true;
            }
        }
        return false;
    }

    float GetEarliestExternalUnbornConceptionDay(
        const State::LineageTable& lineage,
        ActorId motherId) noexcept {
        if (motherId.IsNull()) {
            return 0.0f;
        }
        float earliest = 0.0f;
        for (const auto& [cid, rec] : lineage.AllChildren()) {
            if (rec.stage != ChildStage::Unborn || rec.isNativeAutoAging || rec.bioMother != motherId) {
                continue;
            }
            const float day = rec.conceptionTimestamp > 0.0f
                                  ? rec.conceptionTimestamp
                                  : static_cast<float>(rec.timestamp);
            if (day > 0.0f && (earliest <= 0.0f || day < earliest)) {
                earliest = day;
            }
        }
        return earliest;
    }

    std::vector<ActorId> CollectExternalFertilityNewbornMothers(
        const State::LineageTable& lineage) {
        std::vector<ActorId> mothers;
        for (const auto& [cid, rec] : lineage.AllChildren()) {
            if (!cid.IsSynthetic() || rec.stage != ChildStage::Infant ||
                rec.isNativeAutoAging || rec.bioMother.IsNull()) {
                continue;
            }
            if (!rec.name.empty() && !Foundation::StringUtils::CaseInsensitiveEquals(rec.name, "Newborn")) {
                continue;
            }
            if (std::find(mothers.begin(), mothers.end(), rec.bioMother) == mothers.end()) {
                mothers.push_back(rec.bioMother);
            }
        }
        std::sort(mothers.begin(), mothers.end());
        return mothers;
    }

    ChildId FindFmrWandererInfantForSpawn(
        const State::WorldStateSnapshot& snap,
        std::span<const ActorId> stillCarryingMothers) noexcept {
        if (!snap.lineage) {
            return ChildId{};
        }
        auto isStillCarrying = [&](ActorId motherId) noexcept -> bool {
            return !motherId.IsNull() &&
                   std::find(stillCarryingMothers.begin(), stillCarryingMothers.end(), motherId) !=
                       stillCarryingMothers.end();
        };
        auto isPlayerInvolved = [&](const State::ChildRecord& rec) noexcept -> bool {
            if (rec.bioMother.IsPlayer() || rec.bioFather.IsPlayer() ||
                rec.presumedFather.IsPlayer() || rec.guardians.HasGuardian(ActorId::Player())) {
                return true;
            }
            if (snap.relationships && !rec.bioMother.IsNull()) {
                const auto status = snap.relationships->GetStatus(ActorId::Player(), rec.bioMother);
                if (Foundation::IsRomanticOrExStatus(status)) {
                    return true;
                }
            }
            return false;
        };

        ChildId bestId{};
        float bestBirthDay = 0.0f;
        bool hasBestBirthDay = false;

        for (const auto& [cid, rec] : snap.lineage->AllChildren()) {
            if (!cid.IsSynthetic() || rec.stage != ChildStage::Infant || rec.isNativeAutoAging) {
                continue;
            }
            if (!rec.name.empty() && !Foundation::StringUtils::CaseInsensitiveEquals(rec.name, "Newborn")) {
                continue;
            }
            if (isStillCarrying(rec.bioMother) || !isPlayerInvolved(rec)) {
                continue;
            }

            const bool hasDay = rec.birthTimestamp > 0.0f;
            if (bestId.IsNull()) {
                bestId = cid;
                bestBirthDay = rec.birthTimestamp;
                hasBestBirthDay = hasDay;
                continue;
            }
            if (hasDay != hasBestBirthDay) {
                if (hasDay) {
                    bestId = cid;
                    bestBirthDay = rec.birthTimestamp;
                    hasBestBirthDay = true;
                }
                continue;
            }
            if ((hasDay && rec.birthTimestamp < bestBirthDay) ||
                ((!hasDay || rec.birthTimestamp == bestBirthDay) && cid < bestId)) {
                bestId = cid;
                bestBirthDay = rec.birthTimestamp;
            }
        }
        return bestId;
    }

    std::optional<BlockedFertilityMcmClick> ClassifyBlockedFertilityMcmClick(
        std::string_view configScriptName,
        std::string_view optionStateName) noexcept {
        if (configScriptName.empty() || optionStateName.empty()) {
            return std::nullopt;
        }

        using Foundation::StringUtils::CaseInsensitiveEquals;

        if (CaseInsensitiveEquals(configScriptName, "_JSW_BB_ConfigQuestScript")) {
            if (CaseInsensitiveEquals(optionStateName, "EXECUTE_ADOPTION") ||
                CaseInsensitiveEquals(optionStateName, "SPAWN_CHILD_PLAYER_MALE") ||
                CaseInsensitiveEquals(optionStateName, "SPAWN_CHILD_PLAYER_FEMALE") ||
                CaseInsensitiveEquals(optionStateName, "SPAWN_CHILD_PLAYER_ALL") ||
                CaseInsensitiveEquals(optionStateName, "ADOPT_CHILD_PLAYER")) {
                return BlockedFertilityMcmClick{
                    .provider = FertilityProvider::Fmr,
                    .action = BlockedFertilityMcmAction::SpawnYoungChild,
                };
            }
            if (CaseInsensitiveEquals(optionStateName, "SEND_FOR_TRAINING")) {
                return BlockedFertilityMcmClick{
                    .provider = FertilityProvider::Fmr,
                    .action = BlockedFertilityMcmAction::SendToTraining,
                };
            }
            if (CaseInsensitiveEquals(optionStateName, "SEND_TO_HONORHALL") ||
                CaseInsensitiveEquals(optionStateName, "DESPAWN_CHILD_PLAYER")) {
                return BlockedFertilityMcmClick{
                    .provider = FertilityProvider::Fmr,
                    .action = BlockedFertilityMcmAction::SendToOrphanage,
                };
            }
            if (CaseInsensitiveEquals(optionStateName, "SUMMON_SELECTED_UNSUMMONED") ||
                CaseInsensitiveEquals(optionStateName, "SUMMON_ALL_UNSUMMONED")) {
                return BlockedFertilityMcmClick{
                    .provider = FertilityProvider::Fmr,
                    .action = BlockedFertilityMcmAction::SpawnAdultChild,
                };
            }
            if (CaseInsensitiveEquals(optionStateName, "DISMISS_SELECTED_SUMMONED") ||
                CaseInsensitiveEquals(optionStateName, "DISMISS_ALL_SUMMONED")) {
                return BlockedFertilityMcmClick{
                    .provider = FertilityProvider::Fmr,
                    .action = BlockedFertilityMcmAction::DismissAdultChild,
                };
            }
            return std::nullopt;
        }

        if (CaseInsensitiveEquals(configScriptName, "FWSystemConfig")) {
            if (CaseInsensitiveEquals(optionStateName, "TextGrowSelected") ||
                CaseInsensitiveEquals(optionStateName, "TextGrowUpChildren")) {
                return BlockedFertilityMcmClick{
                    .provider = FertilityProvider::BeeingFemale,
                    .action = BlockedFertilityMcmAction::GrowOrHatchChild,
                };
            }
            return std::nullopt;
        }

        return std::nullopt;
    }

    FertilityChildNamingPromptInfo ClassifyFertilityChildNamingPrompt(
        std::string_view promptText) noexcept {
        FertilityChildNamingPromptInfo info{};
        if (promptText.empty()) {
            return info;
        }
        if (!Foundation::StringUtils::Contains(promptText, "Name your")) {
            return info;
        }
        info.isChildNamingPrompt = true;
        info.isFemale = Foundation::StringUtils::Contains(promptText, "daughter");
        return info;
    }

    namespace {
        [[nodiscard]] std::string SanitizeChildNameInput(std::string_view raw) {
            constexpr std::size_t kMaxBytes = 48;
            std::string cleaned;
            cleaned.reserve(std::min(raw.size(), kMaxBytes));
            bool prevSpace = true;
            for (const unsigned char ch : raw) {
                if (ch < 0x20 || ch == 0x7F) {
                    if (!prevSpace) {
                        cleaned.push_back(' ');
                        prevSpace = true;
                    }
                    continue;
                }
                if (ch == ' ') {
                    if (!prevSpace) {
                        cleaned.push_back(' ');
                        prevSpace = true;
                    }
                    continue;
                }
                cleaned.push_back(static_cast<char>(ch));
                prevSpace = false;
            }
            while (!cleaned.empty() && cleaned.back() == ' ') {
                cleaned.pop_back();
            }
            if (cleaned.size() > kMaxBytes) {
                std::size_t cut = kMaxBytes;
                while (cut > 0 && (static_cast<unsigned char>(cleaned[cut]) & 0xC0u) == 0x80u) {
                    --cut;
                }
                cleaned.resize(cut);
                while (!cleaned.empty() && cleaned.back() == ' ') {
                    cleaned.pop_back();
                }
            }
            if (Foundation::StringUtils::CaseInsensitiveEquals(cleaned, "Cancel")) {
                cleaned.clear();
            }
            return cleaned;
        }

        [[nodiscard]] bool IsNameTaken(
            std::string_view candidate,
            std::span<const std::string> existingNames) noexcept {
            for (const auto& existing : existingNames) {
                if (Foundation::StringUtils::CaseInsensitiveEquals(existing, candidate)) {
                    return true;
                }
            }
            return false;
        }
    }  // namespace

    bool IsPhysicalInfantScaledDown(
        float actorRefScale,
        bool isStillGrowingFlag) noexcept {
        if (isStillGrowingFlag) {
            return true;
        }
        return std::isfinite(actorRefScale) && actorRefScale > 0.0f &&
               actorRefScale < kPhysicalInfantFullScaleThreshold;
    }

    bool ShouldPromotePhysicalInfantToChild(float actorRefScale) noexcept {
        return std::isfinite(actorRefScale) && actorRefScale >= kPhysicalInfantFullScaleThreshold;
    }

    bool ShouldBlockHouseholdSandboxQuestPackage(
        ChildStage stage,
        bool isHousedPlayerChild,
        std::string_view questEditorId) noexcept {
        constexpr std::string_view kSandboxPrefix = "TTM_ChildrenSandbox";
        if ((stage == ChildStage::Child && isHousedPlayerChild) ||
            questEditorId.size() < kSandboxPrefix.size()) {
            return false;
        }
        return Foundation::StringUtils::CaseInsensitiveEquals(
            questEditorId.substr(0, kSandboxPrefix.size()), kSandboxPrefix);
    }

    bool ShouldPromptBeeingFemaleChildNaming(
        const State::WorldStateSnapshot& snap,
        ActorId motherId,
        ActorId bioFatherId,
        ActorId presumedFatherId,
        bool isSecretForBioFather) noexcept {
        if (motherId.IsPlayer() || presumedFatherId.IsPlayer()) {
            return true;
        }
        if (bioFatherId.IsPlayer() && !isSecretForBioFather) {
            return true;
        }
        if (!motherId.IsNull() && IsMarriedToPlayer(snap, motherId)) {
            return true;
        }
        return false;
    }

    bool ShouldPromptBeeingFemaleChildNamingForRecord(
        const State::WorldStateSnapshot& snap,
        ChildId childId,
        ActorId motherHint,
        ActorId bioFatherHint) noexcept {
        const State::ChildRecord* rec =
            (snap.lineage && !childId.IsNull()) ? snap.lineage->FindChild(childId) : nullptr;
        const ActorId motherId =
            (rec && !rec->bioMother.IsNull()) ? rec->bioMother : motherHint;
        const ActorId bioFatherId =
            (rec && !rec->bioFather.IsNull()) ? rec->bioFather : bioFatherHint;
        const ActorId presumedFatherId = rec ? rec->presumedFather : ActorId{};
        const bool secretForBioFather =
            rec != nullptr && rec->paternitySecret.isSecretForBioFather && !rec->paternitySecret.discovered;
        return ShouldPromptBeeingFemaleChildNaming(
            snap, motherId, bioFatherId, presumedFatherId, secretForBioFather);
    }

    std::vector<std::string> CollectExistingChildNamesForNaming(
        const State::LineageTable& lineage,
        ChildId excludeChildId) {
        std::vector<std::string> names;
        for (const auto& [cid, rec] : lineage.AllChildren()) {
            if (cid == excludeChildId || rec.name.empty()) {
                continue;
            }
            if (Foundation::StringUtils::CaseInsensitiveEquals(rec.name, "Newborn")) {
                continue;
            }
            if (!IsNameTaken(rec.name, names)) {
                names.push_back(rec.name);
            }
        }
        std::sort(names.begin(), names.end());
        return names;
    }

    ChildId ResolveNamingTargetChildId(
        const State::LineageTable& lineage,
        ChildId initialChildId,
        ActorId motherId,
        std::string_view initialName) {
        if (initialChildId.IsNull() || lineage.FindChild(initialChildId) != nullptr) {
            return initialChildId;
        }
        if (motherId.IsNull()) {
            return initialChildId;
        }

        std::vector<ChildId> matches;
        for (const auto& [cid, rec] : lineage.AllChildren()) {
            if (!cid.IsSynthetic() &&
                rec.stage == ChildStage::Infant &&
                RecordMatchesMother(rec, motherId) &&
                Foundation::StringUtils::CaseInsensitiveEquals(rec.name, initialName)) {
                matches.push_back(cid);
            }
        }
        if (matches.empty()) {
            return initialChildId;
        }
        std::sort(matches.begin(), matches.end());
        return matches.front();
    }

    std::vector<ChildId> CollectPhysicalInfantIds(const State::LineageTable& lineage) {
        std::vector<ChildId> out;
        for (const auto& [cid, rec] : lineage.AllChildren()) {
            if (!cid.IsSynthetic() && rec.stage == ChildStage::Infant) {
                out.push_back(cid);
            }
        }
        std::sort(out.begin(), out.end());
        return out;
    }

    DashboardInfantGrowthPlan PlanDashboardInfantGrowth(
        const State::LineageTable& lineage,
        ChildId childId,
        bool hasBeeingFemale,
        bool hasFmr) noexcept {
        DashboardInfantGrowthPlan plan{};
        if (childId.IsNull()) {
            return plan;
        }
        const auto* rec = lineage.FindChild(childId);
        if (!rec || rec->stage != ChildStage::Infant) {
            return plan;
        }

        const bool isPhysical = !childId.IsSynthetic();
        if (!CanGrowInfantFromDashboard(rec->stage, isPhysical, hasBeeingFemale || hasFmr)) {
            return plan;
        }

        plan.bioMother = rec->bioMother;
        plan.bioFather = rec->bioFather;
        plan.existingGender = rec->gender;

        if (isPhysical) {
            plan.mode = DashboardInfantGrowthMode::PromotePhysicalInPlace;
            return plan;
        }

        plan.mode = DashboardInfantGrowthMode::PromoteSyntheticAndSpawn;
        plan.needsGenderRoll = (rec->gender != 0 && rec->gender != 1);
        plan.needsNameFallback =
            rec->name.empty() || Foundation::StringUtils::CaseInsensitiveEquals(rec->name, "Newborn");
        plan.removeCarriedBfBabyItem = hasBeeingFemale && !rec->bioMother.IsNull();
        plan.removeCarriedFmrBabyItem = !hasBeeingFemale && hasFmr && !rec->bioMother.IsNull();
        return plan;
    }

    std::string ResolveSubmittedChildName(
        std::string_view buttonId,
        std::string_view typedName,
        std::string_view suggestedName,
        std::span<const std::string> existingNames,
        std::string_view randomFallback) noexcept {
        const bool useRandom =
            Foundation::StringUtils::CaseInsensitiveEquals(buttonId, "random_name");

        std::string candidate;
        if (useRandom) {
            candidate = SanitizeChildNameInput(randomFallback);
            if (candidate.empty()) {
                candidate = SanitizeChildNameInput(suggestedName);
            }
            if (candidate.empty()) {
                candidate = SanitizeChildNameInput(typedName);
            }
        } else {
            candidate = SanitizeChildNameInput(typedName);
            if (candidate.empty()) {
                candidate = SanitizeChildNameInput(suggestedName);
            }
            if (candidate.empty()) {
                candidate = SanitizeChildNameInput(randomFallback);
            }
        }

        if (candidate.empty()) {
            candidate = "Child";
        }

        if (!IsNameTaken(candidate, existingNames)) {
            return candidate;
        }

        constexpr std::array<std::string_view, 3> kRomanSuffixes{ " II", " III", " IV" };
        for (const std::string_view suffix : kRomanSuffixes) {
            std::string attempt = candidate + std::string(suffix);
            if (!IsNameTaken(attempt, existingNames)) {
                return attempt;
            }
        }
        for (int n = 2; n < 200; ++n) {
            std::string attempt = candidate + " " + std::to_string(n);
            if (!IsNameTaken(attempt, existingNames)) {
                return attempt;
            }
        }
        return candidate;
    }

    ChildId FindSyntheticChildByName(
        const State::LineageTable& lineage,
        ActorId motherId,
        std::string_view name,
        std::optional<ChildStage> requiredStage) {
        std::vector<ChildId> candidates;
        candidates.reserve(lineage.Size());
        for (const auto& [cid, rec] : lineage.AllChildren()) {
            if (!cid.IsSynthetic()) {
                continue;
            }
            if (requiredStage.has_value() && rec.stage != *requiredStage) {
                continue;
            }
            if (!RecordMatchesMother(rec, motherId)) {
                continue;
            }
            candidates.push_back(cid);
        }
        std::sort(candidates.begin(), candidates.end());

        // Pass 1: exact (case-insensitive) name match
        if (!name.empty()) {
            for (const ChildId cid : candidates) {
                const auto* rec = lineage.FindChild(cid);
                if (rec && Foundation::StringUtils::CaseInsensitiveEquals(rec->name, name)) {
                    return cid;
                }
            }
            return ChildId{};
        }

        // Pass 2: empty name with mother provided -> first matching synthetic child
        if (!motherId.IsNull() && !candidates.empty()) {
            return candidates.front();
        }

        return ChildId{};
    }

    ChildId FindSyntheticInfantForSpawn(
        const State::LineageTable& lineage,
        ActorId motherId,
        std::string_view name,
        ActorId bioFatherId) {
        auto collectExternalInfants = [&](ActorId filterMother) {
            std::vector<ChildId> out;
            for (const auto& [cid, rec] : lineage.AllChildren()) {
                if (!cid.IsSynthetic() || rec.stage != ChildStage::Infant || rec.isNativeAutoAging) {
                    continue;
                }
                if (!RecordMatchesMother(rec, filterMother)) {
                    continue;
                }
                out.push_back(cid);
            }
            std::sort(out.begin(), out.end());
            return out;
        };

        if (!motherId.IsNull()) {
            const auto motherInfants = collectExternalInfants(motherId);
            if (!name.empty()) {
                for (const ChildId cid : motherInfants) {
                    const auto* rec = lineage.FindChild(cid);
                    if (rec && Foundation::StringUtils::CaseInsensitiveEquals(rec->name, name)) {
                        return cid;
                    }
                }
            }
            if (!motherInfants.empty()) {
                if (IsRealFatherId(bioFatherId)) {
                    for (const ChildId cid : motherInfants) {
                        if (const auto* rec = lineage.FindChild(cid); rec && rec->bioFather == bioFatherId) {
                            return cid;
                        }
                    }
                }
                return motherInfants.front();
            }
        }

        if (!name.empty()) {
            for (const ChildId cid : collectExternalInfants(ActorId{})) {
                const auto* rec = lineage.FindChild(cid);
                if (rec && Foundation::StringUtils::CaseInsensitiveEquals(rec->name, name)) {
                    return cid;
                }
            }
        }
        return ChildId{};
    }

    bool HasDuplicateFmrNewbornInfant(const State::LineageTable& lineage, ActorId motherId) {
        if (motherId.IsNull()) {
            return false;
        }
        return !FindSyntheticChildByName(lineage, motherId, "Newborn", ChildStage::Infant).IsNull();
    }

    bool CanRegisterFertilityConception(
        const State::WorldStateSnapshot& snap,
        ActorId motherId,
        FertilityProvider provider) {
        if (motherId.IsNull() || !snap.lineage) {
            return false;
        }
        if (!snap.lineage->GetUnbornOfMother(motherId).empty()) {
            return false;
        }
        if (provider == FertilityProvider::Fmr) {
            if (!FindSyntheticChildByName(*snap.lineage, motherId, "Newborn").IsNull()) {
                return false;
            }
        }
        return true;
    }

    FertilityAffectionTarget ResolveFertilityAffectionTarget(
        ActorId motherId,
        ActorId presumedFatherId,
        ActorId bioFatherId) noexcept {
        FertilityAffectionTarget out{};
        if (motherId.IsNull()) {
            return out;
        }

        if (motherId.IsPlayer()) {
            out.isPlayerPregnant = true;
            if (IsRealFatherId(presumedFatherId)) {
                out.targetActor = presumedFatherId;
            } else if (IsRealFatherId(bioFatherId)) {
                out.targetActor = bioFatherId;
            }
            return out;
        }

        out.isPlayerPregnant = false;
        if (presumedFatherId.IsPlayer()) {
            out.targetActor = motherId;
        } else if (presumedFatherId.IsNull() && bioFatherId.IsPlayer()) {
            out.targetActor = motherId;
        }
        return out;
    }

    ActorId ResolveFertilityEventPartner(ActorId presumedFatherId, ActorId bioFatherId) noexcept {
        if (IsRealFatherId(presumedFatherId)) {
            return presumedFatherId;
        }
        if (IsRealFatherId(bioFatherId)) {
            return bioFatherId;
        }
        return ActorId{};
    }

    BeginLaborBatchOutcome ApplyBeginLaborBatch(
        State::LineageTable& lineage,
        ActorId motherId,
        std::int32_t reportedChildCount,
        float currentGameDay) {
        BeginLaborBatchOutcome out{};
        if (motherId.IsNull()) {
            return out;
        }

        if (const auto* existing = lineage.FindActiveDeliveryBatch(motherId);
            existing && existing->laborTotal > 0 && currentGameDay >= existing->laborStartGameDay &&
            (currentGameDay - existing->laborStartGameDay) < 0.5f) {
            out.startedNewBatch = false;
            out.totalCount = existing->laborTotal;
            return out;
        }

        const auto unbornCount = static_cast<std::int32_t>(lineage.GetUnbornOfMother(motherId).size());
        const std::int32_t total = std::max({ 1, reportedChildCount, unbornCount });

        State::ActiveDeliveryBatch batch{};
        batch.laborTotal = total;
        batch.laborStartGameDay = currentGameDay;
        lineage.UpsertActiveDeliveryBatch(motherId, std::move(batch));

        out.startedNewBatch = true;
        out.totalCount = total;
        return out;
    }

    ChildId ResolveBabyNtrCorrectionTarget(
        const State::LineageTable& lineage,
        ActorId motherId,
        ActorId bioFatherId) {
        if (motherId.IsNull() || !IsRealFatherId(bioFatherId)) {
            return ChildId{};
        }

        std::vector<ChildId> unbornIds = lineage.GetUnbornOfMother(motherId);
        if (unbornIds.empty()) {
            return ChildId{};
        }
        std::sort(unbornIds.begin(), unbornIds.end());

        for (const ChildId cid : unbornIds) {
            if (const auto* rec = lineage.FindChild(cid); rec && rec->bioFather == bioFatherId) {
                return ChildId{};
            }
        }
        return unbornIds.front();
    }

    bool ApplyAppendBornToDeliveryBatch(
        State::LineageTable& lineage,
        ActorId motherId,
        ChildId childId) {
        if (motherId.IsNull() || childId.IsNull()) {
            return false;
        }

        State::ActiveDeliveryBatch batch{};
        if (const auto* existing = lineage.FindActiveDeliveryBatch(motherId)) {
            batch = *existing;
        }
        if (!ContainsChildId(batch.bornChildIds, childId)) {
            batch.bornChildIds.push_back(childId);
        }
        lineage.UpsertActiveDeliveryBatch(motherId, std::move(batch));
        return true;
    }

    RecordDeliveredChildOutcome ApplyRecordDeliveredChild(
        State::LineageTable& lineage,
        ActorId motherId,
        ChildId childId,
        bool fromUnborn) {
        RecordDeliveredChildOutcome out{};
        if (motherId.IsNull() || childId.IsNull()) {
            return out;
        }

        (void)ApplyAppendBornToDeliveryBatch(lineage, motherId, childId);

        const auto remaining = static_cast<std::int32_t>(lineage.GetUnbornOfMother(motherId).size());
        if (!fromUnborn || remaining == 0) {
            if (auto popped = ApplyPopDeliveryBatch(lineage, motherId)) {
                out.batchCompleted = true;
                out.completedChildIds = std::move(popped->bornChildIds);
                out.bornSoFar = static_cast<std::int32_t>(out.completedChildIds.size());
                out.laborTotal = std::max(popped->laborTotal, out.bornSoFar);
            }
            return out;
        }

        if (auto* active = lineage.FindActiveDeliveryBatchMutable(motherId)) {
            out.bornSoFar = static_cast<std::int32_t>(active->bornChildIds.size());
            out.laborTotal = std::max(active->laborTotal, out.bornSoFar + remaining);
            active->laborTotal = out.laborTotal;
        }
        return out;
    }

    std::optional<State::ActiveDeliveryBatch> ApplyPopDeliveryBatch(
        State::LineageTable& lineage,
        ActorId motherId) {
        if (motherId.IsNull()) {
            return std::nullopt;
        }
        const auto* existing = lineage.FindActiveDeliveryBatch(motherId);
        if (!existing) {
            return std::nullopt;
        }
        State::ActiveDeliveryBatch copy = *existing;
        lineage.EraseActiveDeliveryBatch(motherId);
        if (copy.bornChildIds.empty()) {
            return std::nullopt;
        }
        return copy;
    }

    SpawnedChildLineagePlan PlanSpawnedChildLineage(
        const State::WorldStateSnapshot& snap,
        ChildId syntheticOrExistingId,
        ActorId bioMotherHint,
        ActorId bioFatherHint,
        ChildStage stage) noexcept {
        SpawnedChildLineagePlan plan{};
        ActorId guardianA{};
        ActorId guardianB{};
        ActorId bioMother = bioMotherHint;
        ActorId bioFather = bioFatherHint;
        ActorId motherPartner{};

        if (!syntheticOrExistingId.IsNull() && snap.lineage) {
            if (const auto* rec = snap.lineage->FindChild(syntheticOrExistingId)) {
                guardianA = rec->guardians.slotA;
                guardianB = rec->guardians.slotB;
                if (!rec->bioMother.IsNull()) {
                    bioMother = rec->bioMother;
                }
                if (!rec->bioFather.IsNull()) {
                    bioFather = rec->bioFather;
                }
                motherPartner = !rec->presumedFather.IsNull()
                    ? rec->presumedFather
                    : (snap.relationships ? snap.relationships->GetPrimaryPartner(rec->bioMother) : ActorId{});
            }
        }
        if (motherPartner.IsNull() && !bioMother.IsNull() && snap.relationships) {
            motherPartner = snap.relationships->GetPrimaryPartner(bioMother);
        }

        plan.bioMother = bioMother;
        plan.bioFather = bioFather;
        plan.presumedFather = motherPartner;

        bool isPlayerChild = false;
        if (!guardianA.IsNull() || !guardianB.IsNull()) {
            if (guardianA.IsPlayer() || guardianB.IsPlayer()) {
                isPlayerChild = true;
            } else if (IsMarriedToPlayer(snap, guardianA) || IsMarriedToPlayer(snap, guardianB)) {
                isPlayerChild = true;
            }
        } else {
            if (bioMother.IsPlayer() || bioFather.IsPlayer()) {
                isPlayerChild = true;
            } else if (IsMarriedToPlayer(snap, bioMother) || IsMarriedToPlayer(snap, bioFather)) {
                isPlayerChild = true;
            }
        }

        plan.isPlayerChild = isPlayerChild;
        if (isPlayerChild) {
            if (IsMarriedToPlayer(snap, guardianA)) {
                plan.coSpouse = guardianA;
            } else if (IsMarriedToPlayer(snap, guardianB)) {
                plan.coSpouse = guardianB;
            } else if (IsMarriedToPlayer(snap, bioMother)) {
                plan.coSpouse = bioMother;
            } else if (IsMarriedToPlayer(snap, bioFather)) {
                plan.coSpouse = bioFather;
            }
        } else {
            if (!guardianA.IsNull() || !guardianB.IsNull()) {
                plan.npcGuardianA = guardianA;
                plan.npcGuardianB = guardianB;
            } else {
                ActorId secondary = !motherPartner.IsNull()
                    ? motherPartner
                    : ((!bioFather.IsNull() && !bioFather.IsUnknownFather()) ? bioFather : ActorId{});
                if (secondary == bioMother) {
                    secondary = ActorId{};
                }
                if (!bioMother.IsNull()) {
                    plan.npcGuardianA = bioMother;
                    if (!secondary.IsNull() &&
                        (stage == ChildStage::Adult ||
                         (!motherPartner.IsNull() && AreMarried(snap, bioMother, motherPartner)))) {
                        plan.npcGuardianB = secondary;
                    }
                } else if (!secondary.IsNull()) {
                    plan.npcGuardianA = secondary;
                }
            }
            plan.tenantHouseLookupActor = !plan.npcGuardianA.IsNull() ? plan.npcGuardianA : bioMother;
        }

        return plan;
    }

    AdultGraduationPlan ResolveAdultGraduationSource(
        const State::LineageTable& lineage,
        ActorId adultActorId,
        ActorId oldChildActorId,
        ActorId motherHintId,
        ActorId fatherHintId,
        std::string_view childName,
        bool allowFallbackToAdultId) {
        AdultGraduationPlan plan{};

        if (!oldChildActorId.IsNull() && lineage.FindChild(ChildId{ oldChildActorId.raw() }) != nullptr) {
            plan.previousId = ChildId{ oldChildActorId.raw() };
        }
        if (plan.previousId.IsNull() && !adultActorId.IsNull() &&
            lineage.FindChild(ChildId{ adultActorId.raw() }) != nullptr) {
            plan.previousId = ChildId{ adultActorId.raw() };
        }
        if (plan.previousId.IsNull() && !childName.empty()) {
            if (!motherHintId.IsNull()) {
                plan.previousId = FindSyntheticChildByName(lineage, motherHintId, childName);
            }
            if (plan.previousId.IsNull()) {
                plan.previousId = FindSyntheticChildByName(lineage, ActorId{}, childName);
            }
        }
        if (plan.previousId.IsNull() && allowFallbackToAdultId && !adultActorId.IsNull()) {
            plan.previousId = ChildId{ adultActorId.raw() };
        }

        if (!plan.previousId.IsNull()) {
            if (const auto* rec = lineage.FindChild(plan.previousId)) {
                plan.previousStage = rec->stage;
                plan.bioMother = rec->bioMother;
                plan.bioFather = rec->bioFather;
            }
        }
        if (plan.bioMother.IsNull()) {
            plan.bioMother = motherHintId;
        }
        if (plan.bioFather.IsNull()) {
            plan.bioFather = fatherHintId;
        }

        plan.alreadyAdultSameActor = !adultActorId.IsNull() &&
            plan.previousId.raw() == adultActorId.raw() &&
            plan.previousStage == ChildStage::Adult;

        return plan;
    }

    FmrGrowUpTargetPlan PlanFmrChildGrowUpTarget(
        const State::WorldStateSnapshot& snap,
        ActorId motherId,
        std::string_view childName,
        bool isNpcNpc,
        ActorId fatherHint) noexcept {
        FmrGrowUpTargetPlan plan{};
        if (motherId.IsNull() || !snap.lineage) {
            return plan;
        }

        // 1. Standard path: promote the mother's synthetic "Newborn" Infant record.
        ChildId newbornCid = FindSyntheticChildByName(
            *snap.lineage, motherId, "Newborn", ChildStage::Infant);
        if (newbornCid.IsNull()) {
            newbornCid = FindSyntheticChildByName(*snap.lineage, motherId, "Newborn");
        }
        if (!newbornCid.IsNull()) {
            plan.action = FmrGrowUpTargetAction::PromoteExistingNewborn;
            plan.existingChildId = newbornCid;
            return plan;
        }

        // 2. Idempotency guard: if a born child (synthetic or already re-keyed to a physical actor)
        //    with this exact name already exists for this mother (e.g., SyncMcmForceGrowth or
        //    prior spawn/migration ran before FMR_ChildGrewUpWithMother), skip.
        if (!childName.empty()) {
            for (const auto& [cid, rec] : snap.lineage->AllChildren()) {
                (void)cid;
                if (rec.stage == ChildStage::Unborn) {
                    continue;
                }
                if (RecordMatchesMother(rec, motherId) &&
                    Foundation::StringUtils::CaseInsensitiveEquals(rec.name, childName)) {
                    return plan;
                }
            }
        }

        // 3. Recovery path A: FMR_BabyBirth was missed, but an Unborn record exists for mother.
        if (const auto unborn = snap.lineage->GetUnbornOfMother(motherId); !unborn.empty()) {
            plan.action = FmrGrowUpTargetAction::PromoteExistingUnborn;
            plan.existingChildId = unborn.front();
            return plan;
        }

        // 4. Recovery path B: Neither Newborn nor Unborn exists (e.g., birth preceded MARAS
        //    tracking or FMR_BabyBirth did not fire) — register a Stage 2 child directly.
        plan.action = FmrGrowUpTargetAction::CreateFallbackChild;
        if (snap.relationships) {
            plan.presumedFather = snap.relationships->GetPrimaryPartner(motherId);
        }
        if (IsRealFatherId(fatherHint)) {
            plan.bioFather = fatherHint;
        } else if (!isNpcNpc && motherId != ActorId::Player()) {
            // FMR_ChildGrewUpWithMother (PlayerChildAdd) only fires for an NPC mother when
            // LastFatherRef == Player or she is married to the Player; even when she is partnered
            // to another NPC (affair pregnancy), the Player is the biological father.
            plan.bioFather = ActorId::Player();
        } else if (IsRealFatherId(plan.presumedFather)) {
            plan.bioFather = plan.presumedFather;
        } else {
            plan.bioFather = ActorId::UnknownFather();
        }
        return plan;
    }

}  // namespace MARAS::Domain::Lineage
