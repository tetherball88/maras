#include "maras/domain/household/ChildForcegreetRules.h"

#include "maras/domain/lineage/LineageRules.h"
#include "maras/state/WorldTables.h"

#include <algorithm>
#include <cctype>
#include <format>

namespace MARAS::Domain::Household {

    namespace {

        [[nodiscard]] std::vector<ChildId> CollectPhysicalHouseChildren(
            const State::WorldStateSnapshot& snap,
            HouseId houseId) {
            std::vector<ChildId> out;
            if (!snap.household) {
                return out;
            }
            for (const auto& [cid, st] : snap.household->AllChildStates()) {
                if (cid.IsNull() || cid.IsSynthetic()) {
                    continue;
                }
                if (snap.lineage) {
                    if (const auto* rec = snap.lineage->FindChild(cid);
                        rec != nullptr && rec->stage != Foundation::ChildStage::Child) {
                        continue;
                    }
                }
                const HouseId effectiveHouse = !st.currentHouseId.IsNull()
                                                   ? st.currentHouseId
                                                   : snap.household->GetTenantHouse(cid.raw());
                if (houseId.IsNull() || effectiveHouse == houseId) {
                    out.push_back(cid);
                }
            }
            std::sort(out.begin(), out.end());
            return out;
        }

        void ShuffleChildren(std::vector<ChildId>& candidates, Foundation::IRng& rng) noexcept {
            for (std::size_t i = candidates.size(); i > 1; --i) {
                const auto j = static_cast<std::size_t>(
                    rng.NextInt(0, static_cast<std::int32_t>(i - 1)));
                std::swap(candidates[i - 1], candidates[j]);
            }
        }

        [[nodiscard]] const IdeHearthfireChildMeta* FindIdeChildMeta(
            const IdeHearthfireInput& ide,
            ChildId childId) noexcept {
            for (const auto& entry : ide.childMeta) {
                if (entry.childId == childId) {
                    return &entry;
                }
            }
            return nullptr;
        }

    }  // namespace

    ForcegreetSelectionPlan PlanReadyForcegreetEvent(
        const State::WorldStateSnapshot& snap,
        const ForcegreetSelectionInput& input,
        Foundation::IRng& rng) {
        ForcegreetSelectionPlan plan{};
        if (!snap.household) {
            return plan;
        }

        const auto houseChildren = CollectPhysicalHouseChildren(snap, input.houseId);
        if (houseChildren.empty()) {
            return plan;
        }

        const bool nameCallingWasLast = snap.household->IsNameCallingUsedLast();
        const bool chestIntroduced = snap.household->IsChildChestIntroduced();

        // EVENTS 1 & 2: Newly adopted child welcomes player home (with/without chest intro)
        {
            std::vector<ChildId> newlyAdopted;
            for (const ChildId cid : houseChildren) {
                const auto* st = snap.household->FindChildState(cid);
                if (st && st->isNewlyAdopted) {
                    newlyAdopted.push_back(cid);
                }
            }
            if (!newlyAdopted.empty()) {
                const ChildId chosen =
                    Lineage::PickWeightedChild(snap, newlyAdopted, input.currentGameDays, rng);
                if (!chosen.IsNull()) {
                    plan.eventChild = chosen;
                    plan.clearNewlyAdoptedForHouse = true;
                    plan.clearNameCallingUsedLast = nameCallingWasLast;
                    if (!chestIntroduced) {
                        plan.eventNumber = 2;
                        plan.markChestIntroduced = true;
                    } else {
                        plan.eventNumber = 1;
                    }
                    return plan;
                }
            }
        }

        // EVENT 3: Child chest tutorial if not yet introduced
        if (!chestIntroduced) {
            const ChildId chosen =
                Lineage::PickWeightedChild(snap, houseChildren, input.currentGameDays, rng);
            if (!chosen.IsNull()) {
                plan.eventNumber = 3;
                plan.eventChild = chosen;
                plan.markChestIntroduced = true;
                plan.clearNameCallingUsedLast = nameCallingWasLast;
                return plan;
            }
        }

        // EVENT 4: Adopt animal companion pet
        const bool globalPetBanned = snap.settings && snap.settings->bGlobalBanPet;
        if (input.hasAnimalCompanion && !globalPetBanned) {
            std::vector<ChildId> petCandidates;
            for (const ChildId cid : houseChildren) {
                const auto* st = snap.household->FindChildState(cid);
                if (st && st->petId.IsNull() &&
                    !Lineage::IsPetBannedForChild(snap, cid, input.currentGameDays)) {
                    petCandidates.push_back(cid);
                }
            }
            if (!petCandidates.empty()) {
                const ChildId chosen =
                    Lineage::PickWeightedChild(snap, petCandidates, input.currentGameDays, rng);
                if (!chosen.IsNull()) {
                    plan.eventNumber = 4;
                    plan.eventChild = chosen;
                    plan.clearNameCallingUsedLast = nameCallingWasLast;
                    return plan;
                }
            }
        }

        // EVENT 5: Adopt wild critter
        const bool globalCritterBanned = snap.settings && snap.settings->bGlobalBanCritter;
        if (!globalCritterBanned) {
            std::vector<ChildId> critterCandidates;
            for (const ChildId cid : houseChildren) {
                const auto* st = snap.household->FindChildState(cid);
                if (st && st->critterId.IsNull() &&
                    !Lineage::IsCritterBannedForChild(snap, cid, input.currentGameDays)) {
                    critterCandidates.push_back(cid);
                }
            }
            if (!critterCandidates.empty() && rng.NextInt(1, 100) < input.critterChance) {
                const ChildId chosen =
                    Lineage::PickWeightedChild(snap, critterCandidates, input.currentGameDays, rng);
                if (!chosen.IsNull()) {
                    plan.eventNumber = 5;
                    plan.eventChild = chosen;
                    plan.clearNameCallingUsedLast = nameCallingWasLast;
                    return plan;
                }
            }
        }

        // EVENTS 6 & 7: Two-child name-calling scenes (caller commits nameCallingUsedLast on quest start)
        if (!nameCallingWasLast) {
            std::vector<ChildId> scene1Children;
            for (const ChildId cid : houseChildren) {
                const auto* st = snap.household->FindChildState(cid);
                if (st && !st->playedScene1) {
                    scene1Children.push_back(cid);
                }
            }
            if (scene1Children.size() >= 2 && rng.NextInt(1, 100) < input.nameCallingChance) {
                if (scene1Children.size() > 2) {
                    ShuffleChildren(scene1Children, rng);
                }
                plan.eventNumber = 6;
                plan.sceneChild1 = scene1Children[0];
                plan.sceneChild2 = scene1Children[1];
                return plan;
            }

            std::vector<ChildId> scene2Children;
            for (const ChildId cid : houseChildren) {
                const auto* st = snap.household->FindChildState(cid);
                if (st && !st->playedScene2) {
                    scene2Children.push_back(cid);
                }
            }
            if (scene2Children.size() >= 2 && rng.NextInt(1, 100) < input.nameCallingChance) {
                if (scene2Children.size() > 2) {
                    ShuffleChildren(scene2Children, rng);
                }
                plan.eventNumber = 7;
                plan.sceneChild1 = scene2Children[0];
                plan.sceneChild2 = scene2Children[1];
                return plan;
            }
        }

        // EVENTS 10-13 (Vanilla Generic) / 14-17 (IDE Hearthfire Storytelling, Questioning, Tattling, Banter)
        if (input.ideHearthfire.enabled) {
            std::vector<ChildId> ideEligible;
            ideEligible.reserve(houseChildren.size());
            for (const ChildId cid : houseChildren) {
                if (const auto* meta = FindIdeChildMeta(input.ideHearthfire, cid);
                    meta != nullptr && meta->hasVanillaChildVoice) {
                    ideEligible.push_back(cid);
                }
            }

            if (!ideEligible.empty()) {
                const std::int32_t vanillaOrIde = rng.NextInt(1, 10);
                if (vanillaOrIde >= 3) {
                    const ChildId firstChild =
                        Lineage::PickWeightedChild(snap, ideEligible, input.currentGameDays, rng);
                    if (!firstChild.IsNull()) {
                        std::vector<ChildId> secondCandidates;
                        secondCandidates.reserve(ideEligible.size() - 1);
                        for (const ChildId cid : ideEligible) {
                            if (cid != firstChild) {
                                secondCandidates.push_back(cid);
                            }
                        }

                        ChildId secondChild{};
                        std::int32_t rolledEvent = 0;
                        if (!secondCandidates.empty()) {
                            secondChild =
                                Lineage::PickWeightedChild(snap, secondCandidates, input.currentGameDays, rng);
                            rolledEvent = rng.NextInt(14, 17);
                        } else {
                            rolledEvent = rng.NextInt(14, 15);
                        }

                        if (rolledEvent == 15 && input.ideHearthfire.questioningOverused > 1) {
                            plan.nextIdeQuestioningOverused = input.ideHearthfire.questioningOverused - 1;
                            rolledEvent = rng.NextInt(10, 14);
                        } else if (rolledEvent == 15 && input.ideHearthfire.questioningOverused == 1) {
                            plan.nextIdeQuestioningOverused = 3;
                        }

                        if (rolledEvent == 16) {
                            const auto* meta1 = FindIdeChildMeta(input.ideHearthfire, firstChild);
                            const auto* meta2 = FindIdeChildMeta(input.ideHearthfire, secondChild);
                            const bool bothPensive = meta1 && meta2 && meta1->isPensive && meta2->isPensive;
                            const bool bothCurious = meta1 && meta2 && meta1->isCurious && meta2->isCurious;
                            if (bothPensive || bothCurious) {
                                rolledEvent = rng.NextInt(10, 14);
                                if (rolledEvent == 14) {
                                    rolledEvent = 17;
                                }
                            }
                        }

                        plan.eventNumber = rolledEvent;
                        plan.eventChild = firstChild;
                        if (rolledEvent >= 14 && rolledEvent <= 17) {
                            plan.sceneChild1 = firstChild;
                            if (rolledEvent == 16 || rolledEvent == 17) {
                                plan.sceneChild2 = secondChild;
                            }
                        }
                        plan.clearNameCallingUsedLast = nameCallingWasLast;
                        return plan;
                    }
                }
            }
        }

        // EVENTS 10-13: Generic weighted fallback
        plan.eventNumber = rng.NextInt(10, 13);
        plan.eventChild = Lineage::PickWeightedChild(snap, houseChildren, input.currentGameDays, rng);
        plan.clearNameCallingUsedLast = nameCallingWasLast;
        return plan;
    }

    ActorId SelectIdeHearthfireHouseSpouse(
        const State::WorldStateSnapshot& snap,
        HouseId houseId) {
        if (!snap.relationships) {
            return ActorId{};
        }

        auto isLivingMarriedToPlayer = [&snap](ActorId actorId) -> bool {
            if (actorId.IsNull() || actorId == ActorId::Player()) {
                return false;
            }
            if (snap.deceased && snap.deceased->IsDeceased(actorId)) {
                return false;
            }
            return snap.relationships->GetStatus(actorId, ActorId::Player()) ==
                   Foundation::RelationshipStatus::Married;
        };

        auto isHousedIn = [&snap, houseId](ActorId actorId) -> bool {
            if (houseId.IsNull() || !snap.household) {
                return false;
            }
            return snap.household->GetTenantHouse(actorId.raw()) == houseId;
        };

        ActorId housedMatch{};
        ActorId fallbackLead{};

        if (snap.hierarchy) {
            for (const ActorId spouseId : snap.hierarchy->Slots()) {
                if (!isLivingMarriedToPlayer(spouseId)) {
                    continue;
                }
                if (fallbackLead.IsNull()) {
                    fallbackLead = spouseId;
                }
                if (housedMatch.IsNull() && isHousedIn(spouseId)) {
                    housedMatch = spouseId;
                    break;
                }
            }
        }

        if (!housedMatch.IsNull()) {
            return housedMatch;
        }

        // Scan relationship table in deterministic ActorId order for any married spouse not in hierarchy
        std::vector<ActorId> extraMarried;
        for (const auto& [pairKey, edge] : snap.relationships->AllEdges()) {
            if (edge.status != Foundation::RelationshipStatus::Married ||
                !pairKey.Contains(ActorId::Player())) {
                continue;
            }
            const ActorId other = pairKey.Other(ActorId::Player());
            if (isLivingMarriedToPlayer(other)) {
                extraMarried.push_back(other);
            }
        }
        std::sort(extraMarried.begin(), extraMarried.end());
        for (const ActorId spouseId : extraMarried) {
            if (fallbackLead.IsNull()) {
                fallbackLead = spouseId;
            }
            if (isHousedIn(spouseId)) {
                return spouseId;
            }
        }

        return fallbackLead;
    }

    std::int32_t CountLivingPlayerHouseholdChildren(
        const State::WorldStateSnapshot& snap) noexcept {
        if (!snap.household) {
            return 0;
        }
        std::int32_t count = 0;
        for (const auto& [cid, st] : snap.household->AllChildStates()) {
            if (cid.IsNull() || cid.IsSynthetic()) {
                continue;
            }
            if (snap.deceased && snap.deceased->IsDeceased(ActorId{ cid.raw() })) {
                continue;
            }
            if (snap.lineage) {
                if (const auto* rec = snap.lineage->FindChild(cid);
                    rec != nullptr && rec->stage != Foundation::ChildStage::Child) {
                    continue;
                }
            }
            const HouseId effectiveHouse = !st.currentHouseId.IsNull()
                                               ? st.currentHouseId
                                               : snap.household->GetTenantHouse(cid.raw());
            if (!effectiveHouse.IsNull()) {
                ++count;
            }
        }
        return count;
    }

    IdeChildPromptRewriteResult RewriteIdeChildPromptAliasTags(std::string_view prompt) {
        IdeChildPromptRewriteResult result{};
        result.text.reserve(prompt.size() + 4);

        auto asciiLower = [](char c) noexcept {
            return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        };
        auto startsWithCI = [&](std::size_t pos, std::string_view prefix) noexcept -> bool {
            if (pos + prefix.size() > prompt.size()) {
                return false;
            }
            for (std::size_t i = 0; i < prefix.size(); ++i) {
                if (asciiLower(prompt[pos + i]) != asciiLower(prefix[i])) {
                    return false;
                }
            }
            return true;
        };

        std::size_t i = 0;
        while (i < prompt.size()) {
            if (prompt[i] == '<') {
                std::size_t eqPos = std::string_view::npos;
                if (startsWithCI(i, "<alias.shortname=")) {
                    eqPos = i + 17;
                } else if (startsWithCI(i, "<alias=")) {
                    eqPos = i + 7;
                }
                if (eqPos != std::string_view::npos && startsWithCI(eqPos, "child")) {
                    const std::size_t numStart = eqPos + 5;
                    std::size_t numEnd = numStart;
                    while (numEnd < prompt.size() &&
                           std::isdigit(static_cast<unsigned char>(prompt[numEnd])) != 0) {
                        ++numEnd;
                    }
                    const std::size_t digitCount = numEnd - numStart;
                    if (digitCount >= 1 && digitCount <= 2 && numEnd < prompt.size() && prompt[numEnd] == '>') {
                        std::uint32_t slot = 0;
                        for (std::size_t d = numStart; d < numEnd; ++d) {
                            slot = slot * 10u + static_cast<std::uint32_t>(prompt[d] - '0');
                        }
                        if (slot >= 1u && slot <= 20u) {
                            result.text.append(prompt.substr(i, eqPos - i));
                            result.text.append(std::format("Child{:03}", slot));
                            result.text.push_back('>');
                            result.changed = true;
                            if (result.matchedChildSlot == 0) {
                                result.matchedChildSlot = slot;
                            }
                            i = numEnd + 1;
                            continue;
                        }
                    }
                }
            }
            result.text.push_back(prompt[i]);
            ++i;
        }
        return result;
    }

    std::string RenderIdeChildPromptWithName(
        std::string_view originalPrompt,
        std::string_view childDisplayName) {
        if (childDisplayName.empty()) {
            return std::string{ originalPrompt };
        }
        std::string out;
        out.reserve(originalPrompt.size() + childDisplayName.size());

        auto asciiLower = [](char c) noexcept {
            return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        };
        auto startsWithCI = [&](std::size_t pos, std::string_view prefix) noexcept -> bool {
            if (pos + prefix.size() > originalPrompt.size()) {
                return false;
            }
            for (std::size_t i = 0; i < prefix.size(); ++i) {
                if (asciiLower(originalPrompt[pos + i]) != asciiLower(prefix[i])) {
                    return false;
                }
            }
            return true;
        };

        std::size_t i = 0;
        while (i < originalPrompt.size()) {
            if (originalPrompt[i] == '<') {
                std::size_t eqPos = std::string_view::npos;
                if (startsWithCI(i, "<alias.shortname=")) {
                    eqPos = i + 17;
                } else if (startsWithCI(i, "<alias=")) {
                    eqPos = i + 7;
                }
                if (eqPos != std::string_view::npos && startsWithCI(eqPos, "child")) {
                    const std::size_t numStart = eqPos + 5;
                    std::size_t numEnd = numStart;
                    while (numEnd < originalPrompt.size() &&
                           std::isdigit(static_cast<unsigned char>(originalPrompt[numEnd])) != 0) {
                        ++numEnd;
                    }
                    const std::size_t digitCount = numEnd - numStart;
                    if (digitCount >= 1 && digitCount <= 3 &&
                        numEnd < originalPrompt.size() && originalPrompt[numEnd] == '>') {
                        out.append(childDisplayName);
                        i = numEnd + 1;
                        continue;
                    }
                }
            }
            out.push_back(originalPrompt[i]);
            ++i;
        }
        return out;
    }

    std::vector<std::uint32_t> SelectRotatedChildSlots(
        std::span<const std::uint32_t> occupiedSlots,
        std::size_t branchSlotCount,
        std::size_t rotationCursor) {
        std::vector<std::uint32_t> assigned(branchSlotCount, 0u);
        if (branchSlotCount == 0 || occupiedSlots.empty()) {
            return assigned;
        }
        if (occupiedSlots.size() <= branchSlotCount) {
            for (std::size_t i = 0; i < occupiedSlots.size(); ++i) {
                assigned[i] = occupiedSlots[i];
            }
            return assigned;
        }
        const std::size_t count = occupiedSlots.size();
        const std::size_t start = (rotationCursor * branchSlotCount) % count;
        for (std::size_t i = 0; i < branchSlotCount; ++i) {
            assigned[i] = occupiedSlots[(start + i) % count];
        }
        return assigned;
    }

    std::size_t SelectDeterministicIdePersonalityIndex(
        std::uint32_t rawChildFormId,
        std::size_t factionCount) noexcept {
        if (factionCount == 0) {
            return 0u;
        }
        const std::uint32_t mixed = (rawChildFormId * 2654435761u) >> 16u;
        return static_cast<std::size_t>(mixed % factionCount);
    }

    bool IsVanillaFiveCityLocationId(std::uint32_t rawFormId) noexcept {
        return rawFormId >= 0x00018A56u && rawFormId <= 0x00018A5Au;
    }

    std::vector<std::string> EvaluateIdeHearthfireHealth(
        const IdeHearthfireHealthProbe& probe) {
        std::vector<std::string> issues;
        if (!probe.hasChildrenQuest) {
            issues.emplace_back(
                "Missing quest aaHFChildren (0x000800) - child welcome-home events & spouse alias sync disabled");
        } else {
            if (!probe.hasSpouseAlias) {
                issues.emplace_back(
                    "Missing Spouse alias on aaHFChildren - house spouse dialogue sync disabled");
            }
            if (!probe.hasEventChild1Alias || !probe.hasEventChild2Alias) {
                issues.emplace_back(
                    "Missing EventChild1/EventChild2 alias(es) on aaHFChildren - child welcome-home events degraded");
            }
        }
        if (!probe.hasStarterScene) {
            issues.emplace_back(
                "Missing scene ChildStarterScene (0x00090E) - two-child banter scenes disabled");
        }
        if (!probe.hasPensiveFaction || !probe.hasCuriousFaction) {
            issues.emplace_back(
                "Missing personality faction(s) aaHFPensive/aaHFCurious - Tattling faction guard degraded");
        }
        if (!probe.hasQuestioningOverusedGlobal) {
            issues.emplace_back(
                "Missing global aaHFQuestioningOverused (0x000B3F) - Questioning cooldown inactive");
        }
        if (!probe.hasAdoptCritterQuest) {
            issues.emplace_back(
                "Missing quest aaHFSceneAdoptCritter (0x000004) - Serana critter reaction disabled");
        }
        for (const auto& detail : probe.skippedBranchDetails) {
            if (!detail.empty()) {
                issues.push_back(detail);
            }
        }
        return issues;
    }

    ForcegreetSelectionPlan PlanGenericForcegreetFallback(
        const State::WorldStateSnapshot& snap,
        HouseId houseId,
        float currentGameDays,
        Foundation::IRng& rng) {
        ForcegreetSelectionPlan plan{};
        if (!snap.household) {
            return plan;
        }
        const auto houseChildren = CollectPhysicalHouseChildren(snap, houseId);
        if (houseChildren.empty()) {
            return plan;
        }
        plan.eventNumber = rng.NextInt(10, 13);
        plan.eventChild = Lineage::PickWeightedChild(snap, houseChildren, currentGameDays, rng);
        plan.clearNameCallingUsedLast = snap.household->IsNameCallingUsedLast();
        return plan;
    }

    PetSuitabilityDecision EvaluatePetRaceSuitability(
        FormRawId petRaceId,
        std::span<const FormRawId> dogRaceIds,
        std::span<const FormRawId> allowedRaceIds) noexcept {
        PetSuitabilityDecision decision{};
        if (petRaceId.IsNull()) {
            return decision;
        }
        decision.isDog = std::find(dogRaceIds.begin(), dogRaceIds.end(), petRaceId) != dogRaceIds.end();
        const bool isAllowed =
            std::find(allowedRaceIds.begin(), allowedRaceIds.end(), petRaceId) != allowedRaceIds.end();
        decision.suitabilityRank = isAllowed ? 3 : 1;
        return decision;
    }

    std::int32_t CalculateAllowancePoorDelta(std::int32_t allowanceAmount) noexcept {
        if (allowanceAmount <= 0) {
            return 1;
        }
        if (allowanceAmount <= 25) {
            return -1;
        }
        if (allowanceAmount <= 100) {
            return -2;
        }
        if (allowanceAmount <= 500) {
            return -3;
        }
        return -5;
    }

    std::int32_t ApplyPoorCounterDelta(std::int32_t currentCounter, std::int32_t delta) noexcept {
        return std::max(0, currentCounter + delta);
    }

    ChildGiftTier SelectChildGiftTier(std::int32_t childGold) noexcept {
        if (childGold < 25) {
            return ChildGiftTier{ 0, 1 };
        }
        if (childGold < 50) {
            return ChildGiftTier{ 1, 25 };
        }
        if (childGold < 100) {
            return ChildGiftTier{ 2, 50 };
        }
        if (childGold < 250) {
            return ChildGiftTier{ 3, 100 };
        }
        if (childGold < 500) {
            return ChildGiftTier{ 4, 250 };
        }
        if (childGold < 1000) {
            return ChildGiftTier{ 5, 500 };
        }
        return ChildGiftTier{ 6, 1000 };
    }

    RegularGiftPlan PlanChildRegularGift(
        std::int32_t childGold,
        Foundation::IRng& rng) noexcept {
        const auto tier = SelectChildGiftTier(childGold);
        const std::int32_t count = (rng.NextInt(0, 100) > 90) ? 2 : 1;
        const std::int32_t half = tier.baseDeduction / 2;
        const std::int32_t ded = half + rng.NextInt(0, half);
        const std::int32_t clamped = std::clamp(ded * count, 0, std::max(0, childGold));
        return RegularGiftPlan{ tier.tierIndex, count, clamped };
    }

    ChestRefillPlan PlanChildChestRefill(
        std::span<const std::pair<ChildId, std::int32_t>> childGolds,
        Foundation::IRng& rng) {
        ChestRefillPlan plan{};

        const std::int32_t junkRolls = rng.NextInt(3, 5);
        plan.junkItemCounts.reserve(static_cast<std::size_t>(junkRolls));
        for (std::int32_t i = 0; i < junkRolls; ++i) {
            plan.junkItemCounts.push_back(rng.NextInt(1, 3));
        }

        plan.tier0025RollCount = rng.NextInt(1, 3);

        ChildId maxChild{};
        std::int32_t maxGold = 0;
        for (const auto& [cid, gold] : childGolds) {
            if (!cid.IsNull() && gold > maxGold) {
                maxGold = gold;
                maxChild = cid;
            }
        }

        if (!maxChild.IsNull() && maxGold > 25) {
            const auto tier = SelectChildGiftTier(maxGold);
            const std::int32_t half = tier.baseDeduction / 2;
            const std::int32_t ded = half + rng.NextInt(0, half);
            plan.hasBonusGift = true;
            plan.richestChild = maxChild;
            plan.bonusGiftTierIndex = tier.tierIndex;
            plan.bonusGoldDeduction = std::clamp(ded, 0, maxGold);
        }

        return plan;
    }

}  // namespace MARAS::Domain::Household
