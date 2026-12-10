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

        [[nodiscard]] bool IsVanillaVoicedChild(
            ChildId cid,
            std::span<const ChildId> vanillaVoicedChildren) noexcept {
            return std::find(vanillaVoicedChildren.begin(), vanillaVoicedChildren.end(), cid) !=
                   vanillaVoicedChildren.end();
        }

        [[nodiscard]] std::vector<ChildId> PreferVanillaVoicedCandidates(
            const std::vector<ChildId>& candidates,
            std::span<const ChildId> vanillaVoicedChildren) {
            if (vanillaVoicedChildren.empty() || candidates.size() <= 1) {
                return candidates;
            }
            std::vector<ChildId> voiced;
            voiced.reserve(candidates.size());
            for (const ChildId cid : candidates) {
                if (IsVanillaVoicedChild(cid, vanillaVoicedChildren)) {
                    voiced.push_back(cid);
                }
            }
            return voiced.empty() ? candidates : voiced;
        }

        [[nodiscard]] std::pair<ChildId, ChildId> SelectScenePairPreferringVanillaVoiced(
            std::vector<ChildId>& candidates,
            std::span<const ChildId> vanillaVoicedChildren,
            Foundation::IRng& rng) {
            if (!vanillaVoicedChildren.empty()) {
                std::vector<ChildId> voiced;
                std::vector<ChildId> other;
                voiced.reserve(candidates.size());
                other.reserve(candidates.size());
                for (const ChildId cid : candidates) {
                    if (IsVanillaVoicedChild(cid, vanillaVoicedChildren)) {
                        voiced.push_back(cid);
                    } else {
                        other.push_back(cid);
                    }
                }
                if (voiced.size() >= 2) {
                    if (voiced.size() > 2) {
                        ShuffleChildren(voiced, rng);
                    }
                    return { voiced[0], voiced[1] };
                }
                if (voiced.size() == 1 && !other.empty()) {
                    if (other.size() > 1) {
                        ShuffleChildren(other, rng);
                    }
                    return { voiced[0], other[0] };
                }
            }
            if (candidates.size() > 2) {
                ShuffleChildren(candidates, rng);
            }
            return { candidates[0], candidates[1] };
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

    bool IsChildEligibleForAdoptionIntroGreeting(
        const State::ChildRecord* record) noexcept {
        if (!record) {
            return true;
        }
        return !record->bioMother.IsPlayer() &&
               !record->bioFather.IsPlayer() &&
               !record->presumedFather.IsPlayer();
    }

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
        // Excludes children born to or presumed born to the player.
        {
            std::vector<ChildId> newlyAdopted;
            for (const ChildId cid : houseChildren) {
                const auto* st = snap.household->FindChildState(cid);
                const auto* lineageRec = snap.lineage ? snap.lineage->FindChild(cid) : nullptr;
                if (st && st->isNewlyAdopted && IsChildEligibleForAdoptionIntroGreeting(lineageRec)) {
                    newlyAdopted.push_back(cid);
                }
            }
            if (!newlyAdopted.empty()) {
                const auto preferred =
                    PreferVanillaVoicedCandidates(newlyAdopted, input.vanillaVoicedChildren);
                const ChildId chosen =
                    Lineage::PickWeightedChild(snap, preferred, input.currentGameDays, rng);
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
            const auto preferred =
                PreferVanillaVoicedCandidates(houseChildren, input.vanillaVoicedChildren);
            const ChildId chosen =
                Lineage::PickWeightedChild(snap, preferred, input.currentGameDays, rng);
            if (!chosen.IsNull()) {
                plan.eventNumber = 3;
                plan.eventChild = chosen;
                plan.markChestIntroduced = true;
                plan.clearNameCallingUsedLast = nameCallingWasLast;
                return plan;
            }
        }

        // Welcome Home 1-day per-house cooldown (matching vanilla Hearthfire's WelcomeHomeDelay = 1).
        // Events 1-3 above (newly adopted welcome & first chest tutorial) intentionally bypass it.
        if (!input.houseId.IsNull()) {
            if (const auto lastDay = snap.household->GetLastWelcomeHomeDay(input.houseId);
                lastDay.has_value() &&
                input.currentGameDays >= *lastDay &&
                (input.currentGameDays - *lastDay) < kWelcomeHomeCooldownDays) {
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
                const auto preferred =
                    PreferVanillaVoicedCandidates(petCandidates, input.vanillaVoicedChildren);
                const ChildId chosen =
                    Lineage::PickWeightedChild(snap, preferred, input.currentGameDays, rng);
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
                const auto preferred =
                    PreferVanillaVoicedCandidates(critterCandidates, input.vanillaVoicedChildren);
                const ChildId chosen =
                    Lineage::PickWeightedChild(snap, preferred, input.currentGameDays, rng);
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
                const auto [c1, c2] =
                    SelectScenePairPreferringVanillaVoiced(scene1Children, input.vanillaVoicedChildren, rng);
                plan.eventNumber = 6;
                plan.sceneChild1 = c1;
                plan.sceneChild2 = c2;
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
                const auto [c1, c2] =
                    SelectScenePairPreferringVanillaVoiced(scene2Children, input.vanillaVoicedChildren, rng);
                plan.eventNumber = 7;
                plan.sceneChild1 = c1;
                plan.sceneChild2 = c2;
                return plan;
            }
        }

        // EVENTS 10-13 (Vanilla Generic) + 14-17 (IDE Hearthfire Storytelling, Questioning, Tattling, Banter)
        // Balanced weighted pool (~50/50 with 2+ eligible kids, ~41/59 with 1 kid) with anti-repetition:
        // - The exact last generic/IDE event (10-17) is excluded so nothing repeats back-to-back.
        // - After any IDE event (14-17), remaining IDE weights are halved so vanilla greetings weave back in.
        // - IDE Questioning (15) also honors aaHFQuestioningOverused (2-visit cooldown after firing).
        // - IDE Tattling (16) requires a non-same-faction (not both Pensive, not both Curious) child pair.
        const std::int32_t lastGenericEvent = snap.household->GetLastGenericForcegreetEvent();
        const bool lastWasIde = (lastGenericEvent >= 14 && lastGenericEvent <= 17);

        std::vector<ChildId> ideEligible;
        if (input.ideHearthfire.enabled) {
            ideEligible.reserve(houseChildren.size());
            for (const ChildId cid : houseChildren) {
                if (const auto* meta = FindIdeChildMeta(input.ideHearthfire, cid);
                    meta != nullptr && meta->hasVanillaChildVoice) {
                    ideEligible.push_back(cid);
                }
            }
        }

        auto isValidTattlingPair = [&](ChildId a, ChildId b) noexcept -> bool {
            if (a.IsNull() || b.IsNull() || a == b) {
                return false;
            }
            const auto* meta1 = FindIdeChildMeta(input.ideHearthfire, a);
            const auto* meta2 = FindIdeChildMeta(input.ideHearthfire, b);
            const bool bothPensive = meta1 && meta2 && meta1->isPensive && meta2->isPensive;
            const bool bothCurious = meta1 && meta2 && meta1->isCurious && meta2->isCurious;
            return !bothPensive && !bothCurious;
        };

        bool hasValidTattlingPair = false;
        if (ideEligible.size() >= 2) {
            for (std::size_t i = 0; i < ideEligible.size() && !hasValidTattlingPair; ++i) {
                for (std::size_t j = i + 1; j < ideEligible.size(); ++j) {
                    if (isValidTattlingPair(ideEligible[i], ideEligible[j])) {
                        hasValidTattlingPair = true;
                        break;
                    }
                }
            }
        }

        struct WeightedEvent {
            std::int32_t eventNumber{ 0 };
            std::int32_t weight{ 0 };
        };
        std::vector<WeightedEvent> pool;
        pool.reserve(8);

        for (std::int32_t ev = 10; ev <= 13; ++ev) {
            if (ev != lastGenericEvent) {
                pool.push_back(WeightedEvent{ ev, 25 });
            }
        }

        if (!ideEligible.empty()) {
            const std::int32_t baseIdeWeight = (ideEligible.size() >= 2) ? 25 : 35;
            const std::int32_t ideWeight = lastWasIde ? std::max(1, baseIdeWeight / 2) : baseIdeWeight;

            if (lastGenericEvent != 14) {
                pool.push_back(WeightedEvent{ 14, ideWeight });
            }
            if (input.ideHearthfire.questioningOverused > 1) {
                plan.nextIdeQuestioningOverused = input.ideHearthfire.questioningOverused - 1;
            } else if (lastGenericEvent != 15) {
                pool.push_back(WeightedEvent{ 15, ideWeight });
            }
            if (ideEligible.size() >= 2) {
                if (lastGenericEvent != 16 && hasValidTattlingPair) {
                    pool.push_back(WeightedEvent{ 16, ideWeight });
                }
                if (lastGenericEvent != 17) {
                    pool.push_back(WeightedEvent{ 17, ideWeight });
                }
            }
        }

        std::int32_t totalWeight = 0;
        for (const auto& entry : pool) {
            totalWeight += entry.weight;
        }

        std::int32_t chosenEvent = 10;
        if (totalWeight > 0) {
            std::int32_t roll = rng.NextInt(1, totalWeight);
            for (const auto& entry : pool) {
                if (roll <= entry.weight) {
                    chosenEvent = entry.eventNumber;
                    break;
                }
                roll -= entry.weight;
            }
        } else {
            chosenEvent = rng.NextInt(10, 13);
        }

        if (chosenEvent >= 14 && chosenEvent <= 17 && !ideEligible.empty()) {
            if (chosenEvent == 15) {
                plan.nextIdeQuestioningOverused = 3;
            }

            ChildId firstChild{};
            ChildId secondChild{};
            if (chosenEvent == 16) {
                // Collect children that have at least one valid non-same-faction tattling partner
                std::vector<ChildId> validFirsts;
                for (const ChildId cid : ideEligible) {
                    for (const ChildId other : ideEligible) {
                        if (isValidTattlingPair(cid, other)) {
                            validFirsts.push_back(cid);
                            break;
                        }
                    }
                }
                firstChild = Lineage::PickWeightedChild(snap, validFirsts, input.currentGameDays, rng);
                std::vector<ChildId> validPartners;
                for (const ChildId other : ideEligible) {
                    if (isValidTattlingPair(firstChild, other)) {
                        validPartners.push_back(other);
                    }
                }
                if (!validPartners.empty()) {
                    secondChild = Lineage::PickWeightedChild(snap, validPartners, input.currentGameDays, rng);
                }
            } else {
                firstChild = Lineage::PickWeightedChild(snap, ideEligible, input.currentGameDays, rng);
                if (chosenEvent == 17) {
                    std::vector<ChildId> partners;
                    partners.reserve(ideEligible.size() - 1);
                    for (const ChildId other : ideEligible) {
                        if (other != firstChild) {
                            partners.push_back(other);
                        }
                    }
                    if (!partners.empty()) {
                        secondChild = Lineage::PickWeightedChild(snap, partners, input.currentGameDays, rng);
                    }
                }
            }

            if (!firstChild.IsNull()) {
                plan.eventNumber = chosenEvent;
                plan.eventChild = firstChild;
                plan.sceneChild1 = firstChild;
                if (chosenEvent == 16 || chosenEvent == 17) {
                    plan.sceneChild2 = secondChild;
                }
                plan.clearNameCallingUsedLast = nameCallingWasLast;
                return plan;
            }
        }

        // EVENTS 10-13: Vanilla generic (prefer vanilla-voiced children when present)
        const auto preferredGeneric =
            PreferVanillaVoicedCandidates(houseChildren, input.vanillaVoicedChildren);
        plan.eventNumber = (chosenEvent >= 10 && chosenEvent <= 13) ? chosenEvent : rng.NextInt(10, 13);
        plan.eventChild = Lineage::PickWeightedChild(snap, preferredGeneric, input.currentGameDays, rng);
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
        Foundation::IRng& rng,
        std::span<const ChildId> vanillaVoicedChildren) {
        ForcegreetSelectionPlan plan{};
        if (!snap.household) {
            return plan;
        }
        const auto houseChildren = CollectPhysicalHouseChildren(snap, houseId);
        if (houseChildren.empty()) {
            return plan;
        }
        const auto preferred = PreferVanillaVoicedCandidates(houseChildren, vanillaVoicedChildren);
        plan.eventNumber = rng.NextInt(10, 13);
        plan.eventChild = Lineage::PickWeightedChild(snap, preferred, currentGameDays, rng);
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
