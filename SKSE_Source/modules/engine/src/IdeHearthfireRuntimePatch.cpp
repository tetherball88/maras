#include "maras/engine/IdeHearthfireRuntimePatch.h"

#include "maras/domain/household/ChildForcegreetRules.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/LocalizationService.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/StringUtils.h"

#include <RE/B/BGSBaseAlias.h>
#include <RE/B/BGSDialogueBranch.h>
#include <RE/B/BGSLocation.h>
#include <RE/B/BGSRefAlias.h>
#include <RE/I/IFormFactory.h>
#include <RE/T/TESCondition.h>
#include <RE/T/TESTopic.h>
#include <RE/T/TESTopicInfo.h>

#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace MARAS::Engine {

    namespace {

        constexpr std::string_view kIdeHearthfireEsp = "IDE Hearthfire.esp";
        constexpr std::string_view kNumChildrenAdoptedVar = "::numChildrenAdopted_var";

        constexpr std::uint32_t kFallbackByohSpouseAliasId = 1u;
        constexpr std::uint32_t kFallbackByohHomeLocAliasId = 24u;
        constexpr std::uint32_t kFallbackByohChild1AliasId = 0u;
        constexpr std::uint32_t kFallbackByohChild2AliasId = 14u;
        constexpr std::uint32_t kMaxSandboxChildSlots = 20u;

        struct SandboxChildAliasEntry {
            std::uint32_t aliasId{ 0 };
            RE::BGSBaseAlias* alias{ nullptr };
        };

        [[nodiscard]] bool IsNumChildrenAdoptedVarParam(const void* param) noexcept {
            if (!param) {
                return false;
            }
            const char* rawName = static_cast<const char*>(param);
            return rawName[0] != '\0' &&
                   Foundation::StringUtils::CaseInsensitiveEquals(rawName, kNumChildrenAdoptedVar);
        }

        [[nodiscard]] std::optional<std::uint32_t> FindAliasIdByName(
            const RE::TESQuest* quest,
            std::string_view aliasName) noexcept {
            if (!quest) {
                return std::nullopt;
            }
            for (const auto* alias : quest->aliases) {
                if (alias && alias->aliasName.c_str() &&
                    Foundation::StringUtils::CaseInsensitiveEquals(alias->aliasName.c_str(), aliasName)) {
                    return alias->aliasID;
                }
            }
            return std::nullopt;
        }

        [[nodiscard]] RE::BGSBaseAlias* FindAliasByName(
            RE::TESQuest* quest,
            std::string_view aliasName) noexcept {
            if (!quest) {
                return nullptr;
            }
            for (auto* alias : quest->aliases) {
                if (alias && alias->aliasName.c_str() &&
                    Foundation::StringUtils::CaseInsensitiveEquals(alias->aliasName.c_str(), aliasName)) {
                    return alias;
                }
            }
            return nullptr;
        }

        [[nodiscard]] bool HasRefAliasByNameOrId(
            const RE::TESQuest* quest,
            std::string_view aliasName,
            std::uint32_t fallbackId) noexcept {
            if (!quest) {
                return false;
            }
            for (const auto* alias : quest->aliases) {
                const auto* refAlias = skyrim_cast<const RE::BGSRefAlias*>(alias);
                if (!refAlias) {
                    continue;
                }
                if (refAlias->aliasID == fallbackId) {
                    return true;
                }
                if (refAlias->aliasName.c_str() &&
                    Foundation::StringUtils::CaseInsensitiveEquals(refAlias->aliasName.c_str(), aliasName)) {
                    return true;
                }
            }
            return false;
        }

        [[nodiscard]] bool ConditionListReferencesFaction(
            const RE::TESCondition& cond,
            const RE::TESFaction* faction) noexcept {
            if (!faction) {
                return false;
            }
            for (const auto* item = cond.head; item != nullptr; item = item->next) {
                const auto fn = item->data.functionData.function.get();
                if ((fn == RE::FUNCTION_DATA::FunctionID::kGetInFaction ||
                     fn == RE::FUNCTION_DATA::FunctionID::kGetFactionRank) &&
                    item->data.functionData.params[0] == faction) {
                    return true;
                }
            }
            return false;
        }

        [[nodiscard]] bool ConditionListReferencesLocationKeyword(
            const RE::TESCondition& cond,
            const RE::BGSKeyword* keyword) noexcept {
            if (!keyword) {
                return false;
            }
            for (const auto* item = cond.head; item != nullptr; item = item->next) {
                if (item->data.functionData.function.get() == RE::FUNCTION_DATA::FunctionID::kLocationHasKeyword &&
                    item->data.functionData.params[0] == keyword) {
                    return true;
                }
            }
            return false;
        }

        // Patch 1 helper: rewrites GetVMQuestVariable(BYOHRelationshipAdoption, "::numChildrenAdopted_var")
        // into GetGlobalValue(playerChildCountGlobal) while preserving opCode, comparisonValue, and isOR.
        std::size_t RewriteNumChildrenAdoptedConditions(
            RE::TESCondition& cond,
            const RE::TESQuest* byohAdoptionQuest,
            RE::TESGlobal* childCountGlobal) noexcept {
            if (!byohAdoptionQuest || !childCountGlobal) {
                return 0;
            }
            std::size_t rewritten = 0;
            for (auto* item = cond.head; item != nullptr; item = item->next) {
                auto& data = item->data;
                if (data.functionData.function.get() == RE::FUNCTION_DATA::FunctionID::kGetVMQuestVariable &&
                    data.functionData.params[0] == byohAdoptionQuest &&
                    IsNumChildrenAdoptedVarParam(data.functionData.params[1])) {
                    data.functionData.function = RE::FUNCTION_DATA::FunctionID::kGetGlobalValue;
                    data.functionData.params[0] = childCountGlobal;
                    data.functionData.params[1] = nullptr;
                    ++rewritten;
                }
            }
            return rewritten;
        }

        // Patch 2 audio-safety gate: every non-deleted info in a re-parented branch must use ResponseData
        // (SharedInfo) so Skyrim continues resolving .fuz audio from the untouched SharedInfo parent quest.
        [[nodiscard]] bool AreAllBranchTopicsSharedInfoBacked(
            const RE::BSTArray<RE::TESTopic*>& topics,
            RE::FormID& outDirectInfoId) noexcept {
            outDirectInfoId = 0;
            for (const auto* topic : topics) {
                if (!topic || topic->IsDeleted() || !topic->topicInfos) {
                    continue;
                }
                for (std::uint32_t i = 0; i < topic->numTopicInfos; ++i) {
                    const auto* info = topic->topicInfos[i];
                    if (!info || info->IsDeleted() || info->IsIgnored()) {
                        continue;
                    }
                    if (info->dataInfo == nullptr) {
                        outDirectInfoId = info->GetFormID();
                        return false;
                    }
                }
            }
            return true;
        }

        [[nodiscard]] std::uint32_t DetectBranchChildSlotFromConditions(
            const RE::BSTArray<RE::TESTopic*>& topics,
            const std::unordered_map<std::uint32_t, std::uint32_t>& byohChildAliasToSlot) noexcept {
            for (const auto* topic : topics) {
                if (!topic || topic->IsDeleted() || !topic->topicInfos) {
                    continue;
                }
                for (std::uint32_t i = 0; i < topic->numTopicInfos; ++i) {
                    const auto* info = topic->topicInfos[i];
                    if (!info || info->IsDeleted() || info->IsIgnored()) {
                        continue;
                    }
                    for (const auto* item = info->objConditions.head; item != nullptr; item = item->next) {
                        if (item->data.object.get() == RE::CONDITIONITEMOBJECT::kQuestAlias) {
                            if (const auto it = byohChildAliasToSlot.find(item->data.dataID);
                                it != byohChildAliasToSlot.end()) {
                                return it->second;
                            }
                        }
                    }
                }
            }
            return 0u;
        }

        void RewriteReparentedTopicInfoConditions(
            RE::TESTopicInfo* info,
            const RE::TESQuest* byohAdoptionQuest,
            std::uint32_t byohSpouseAliasId,
            std::uint32_t byohHomeLocAliasId,
            std::uint32_t targetSandboxChildAliasId,
            const std::unordered_map<std::uint32_t, std::uint32_t>& byohChildAliasToSlot,
            const std::unordered_map<std::uint32_t, SandboxChildAliasEntry>& sandboxSlotToAlias,
            RE::TESFaction* playerMarriedFaction,
            RE::TESFaction* trackedFaction) {
            if (!info) {
                return;
            }
            const bool alreadyHasTrackedFaction = ConditionListReferencesFaction(info->objConditions, trackedFaction);
            bool splicedTrackedFaction = alreadyHasTrackedFaction;

            RE::TESConditionItem** cursor = &info->objConditions.head;
            while (*cursor != nullptr) {
                RE::TESConditionItem* cur = *cursor;
                auto& data = cur->data;
                const auto fn = data.functionData.function.get();

                // 1. Drop GetInCurrentLocAlias(CurrentHomeLocation): TTM_ChildrenSandbox only runs in player homes
                //    with children, and removing this also enables cell-keyed custom homes.
                if (fn == RE::FUNCTION_DATA::FunctionID::kGetInCurrentLocAlias &&
                    reinterpret_cast<std::uintptr_t>(data.functionData.params[0]) == byohHomeLocAliasId) {
                    *cursor = cur->next;
                    delete cur;
                    continue;
                }

                // 2. Replace GetIsAliasRef(Spouse) with GetInFaction(PlayerMarriedFaction) == 1
                //    OR GetFactionRank(TrackedFaction) == Married.
                if (fn == RE::FUNCTION_DATA::FunctionID::kGetIsAliasRef &&
                    reinterpret_cast<std::uintptr_t>(data.functionData.params[0]) == byohSpouseAliasId &&
                    playerMarriedFaction) {
                    data.object = RE::CONDITIONITEMOBJECT::kSelf;
                    data.runOnRef = RE::ObjectRefHandle{};
                    data.dataID = 0u;
                    data.functionData.function = RE::FUNCTION_DATA::FunctionID::kGetInFaction;
                    data.functionData.params[0] = playerMarriedFaction;
                    data.functionData.params[1] = nullptr;
                    data.flags.global = false;
                    data.flags.usesAliases = false;
                    data.flags.opCode = RE::CONDITION_ITEM_DATA::OpCode::kEqualTo;
                    data.comparisonValue.f = 1.0f;

                    if (!splicedTrackedFaction && trackedFaction) {
                        auto* marasCond = new RE::TESConditionItem();
                        marasCond->data.object = RE::CONDITIONITEMOBJECT::kSelf;
                        marasCond->data.functionData.function = RE::FUNCTION_DATA::FunctionID::kGetFactionRank;
                        marasCond->data.functionData.params[0] = trackedFaction;
                        marasCond->data.functionData.params[1] = nullptr;
                        marasCond->data.flags.global = false;
                        marasCond->data.flags.opCode = RE::CONDITION_ITEM_DATA::OpCode::kEqualTo;
                        marasCond->data.comparisonValue.f =
                            static_cast<float>(static_cast<std::uint8_t>(State::RelationshipStatus::Married));
                        marasCond->data.flags.isOR = data.flags.isOR;

                        data.flags.isOR = true;
                        marasCond->next = cur->next;
                        cur->next = marasCond;
                        splicedTrackedFaction = true;
                        cursor = &marasCond->next;
                        continue;
                    }
                }
                // 3. Replace GetVMQuestVariable(BYOHRelationshipAdoption, "::numChildrenAdopted_var")
                //    with GetDead(QuestAlias Child00N) == 0 so the prompt only appears when that
                //    house actually has a living child in slot N.
                else if (fn == RE::FUNCTION_DATA::FunctionID::kGetVMQuestVariable &&
                         data.functionData.params[0] == byohAdoptionQuest &&
                         IsNumChildrenAdoptedVarParam(data.functionData.params[1])) {
                    data.object = RE::CONDITIONITEMOBJECT::kQuestAlias;
                    data.runOnRef = RE::ObjectRefHandle{};
                    data.dataID = targetSandboxChildAliasId;
                    data.functionData.function = RE::FUNCTION_DATA::FunctionID::kGetDead;
                    data.functionData.params[0] = nullptr;
                    data.functionData.params[1] = nullptr;
                    data.flags.global = false;
                    data.flags.usesAliases = false;
                    data.flags.opCode = RE::CONDITION_ITEM_DATA::OpCode::kEqualTo;
                    data.comparisonValue.f = 0.0f;
                }
                // 4. Remap QuestAlias conditions targeting BYOH Child1..Child20 -> TTM_ChildrenSandbox Child001..Child020.
                else if (data.object.get() == RE::CONDITIONITEMOBJECT::kQuestAlias) {
                    if (const auto slotIt = byohChildAliasToSlot.find(data.dataID);
                        slotIt != byohChildAliasToSlot.end()) {
                        if (const auto sbIt = sandboxSlotToAlias.find(slotIt->second);
                            sbIt != sandboxSlotToAlias.end()) {
                            data.dataID = sbIt->second.aliasId;
                        }
                    }
                }

                cursor = &cur->next;
            }
        }

        // Patch 3 helper: splices `OR LocationHasKeyword(LocTypePlayerHouse) == 1` into any
        // multi-city OR-chain of Skyrim's 5 walled cities (0x018A56..0x018A5A).
        [[nodiscard]] bool SplicePlayerHouseKeywordIntoFiveCityChain(
            RE::TESCondition& cond,
            RE::BGSKeyword* locTypePlayerHouseKw) {
            if (!locTypePlayerHouseKw || ConditionListReferencesLocationKeyword(cond, locTypePlayerHouseKw)) {
                return false;
            }

            std::unordered_set<RE::FormID> matchedCities;
            RE::TESConditionItem* lastCityNode = nullptr;
            for (auto* item = cond.head; item != nullptr; item = item->next) {
                const auto& data = item->data;
                if (data.functionData.function.get() == RE::FUNCTION_DATA::FunctionID::kGetInCurrentLoc &&
                    data.functionData.params[0] != nullptr) {
                    const auto* loc = static_cast<const RE::BGSLocation*>(data.functionData.params[0]);
                    if (Domain::Household::IsVanillaFiveCityLocationId(loc->GetFormID())) {
                        matchedCities.insert(loc->GetFormID());
                        lastCityNode = item;
                    }
                }
            }

            if (matchedCities.size() < 2u || !lastCityNode) {
                return false;
            }

            auto* houseCond = new RE::TESConditionItem();
            houseCond->data.object = lastCityNode->data.object;
            houseCond->data.runOnRef = lastCityNode->data.runOnRef;
            houseCond->data.dataID = lastCityNode->data.dataID;
            houseCond->data.functionData.function = RE::FUNCTION_DATA::FunctionID::kLocationHasKeyword;
            houseCond->data.functionData.params[0] = locTypePlayerHouseKw;
            houseCond->data.functionData.params[1] = nullptr;
            houseCond->data.flags.global = false;
            houseCond->data.flags.usesAliases = lastCityNode->data.flags.usesAliases;
            houseCond->data.flags.opCode = RE::CONDITION_ITEM_DATA::OpCode::kEqualTo;
            houseCond->data.comparisonValue.f = 1.0f;
            houseCond->data.flags.isOR = lastCityNode->data.flags.isOR;

            lastCityNode->data.flags.isOR = true;
            houseCond->next = lastCityNode->next;
            lastCityNode->next = houseCond;
            return true;
        }

    }  // namespace

    IdeHearthfireRuntimePatch& IdeHearthfireRuntimePatch::GetSingleton() {
        static IdeHearthfireRuntimePatch instance;
        return instance;
    }

    bool IdeHearthfireRuntimePatch::InitializeAtDataLoaded() {
        if (initialized_) {
            return active_;
        }
        initialized_ = true;

        auto* dh = RE::TESDataHandler::GetSingleton();
        if (!dh) {
            return false;
        }
        const auto* ideFile = dh->LookupLoadedModByName(kIdeHearthfireEsp);
        if (!ideFile) {
            ideFile = dh->LookupLoadedLightModByName(kIdeHearthfireEsp);
        }
        if (!ideFile) {
            return false;
        }

        auto& fc = FormCache::GetSingleton();
        auto* byohAdoptionQuest = fc.GetBYOHRelationshipAdoptionQuest();
        auto* sandboxQuest = fc.GetChildrenSandboxQuest();
        auto* playerMarriedFaction = fc.GetMarriedFaction();
        auto* trackedFaction = fc.GetTrackedFaction();
        auto* locTypePlayerHouseKw = fc.GetLocTypePlayerHouseKeyword();

        // Create a single process-lifetime unregistered TESGlobal (formID == 0) so save/load/revert
        // never deletes or serializes it while GetGlobalValue reads its live `value` field directly.
        if (!playerChildCountGlobal_) {
            playerChildCountGlobal_ = RE::IFormFactory::Create<RE::TESGlobal>();
            if (playerChildCountGlobal_) {
                playerChildCountGlobal_->type = RE::TESGlobal::Type::kShort;
                playerChildCountGlobal_->value = 0.0f;
            }
        }

        // --- Patch 1: Rewrite `::numChildrenAdopted_var` on all IDE-owned quests & topics ---
        std::size_t rewrittenVarConditions = 0;
        if (byohAdoptionQuest && playerChildCountGlobal_) {
            for (auto* topic : dh->GetFormArray<RE::TESTopic>()) {
                if (!topic || topic->IsDeleted() || !topic->ownerQuest ||
                    topic->ownerQuest->GetFile(0) != ideFile || !topic->topicInfos) {
                    continue;
                }
                for (std::uint32_t i = 0; i < topic->numTopicInfos; ++i) {
                    auto* info = topic->topicInfos[i];
                    if (!info || info->IsDeleted() || info->IsIgnored()) {
                        continue;
                    }
                    rewrittenVarConditions += RewriteNumChildrenAdoptedConditions(
                        info->objConditions, byohAdoptionQuest, playerChildCountGlobal_);
                }
            }
            for (auto* quest : dh->GetFormArray<RE::TESQuest>()) {
                if (!quest || quest->IsDeleted() || quest->GetFile(0) != ideFile) {
                    continue;
                }
                rewrittenVarConditions += RewriteNumChildrenAdoptedConditions(
                    quest->storyManagerConditions, byohAdoptionQuest, playerChildCountGlobal_);
                rewrittenVarConditions += RewriteNumChildrenAdoptedConditions(
                    quest->objConditions, byohAdoptionQuest, playerChildCountGlobal_);
            }
        }

        // --- Patch 2: Re-parent SharedInfo-backed IDE branches off BYOHRelationshipAdoption onto TTM_ChildrenSandbox ---
        std::size_t reparentedBranches = 0;
        std::size_t reparentedTopics = 0;
        std::size_t skippedBranches = 0;
        std::vector<std::string> skippedBranchDetails;

        if (byohAdoptionQuest && sandboxQuest && playerMarriedFaction) {
            const std::uint32_t byohSpouseAliasId =
                FindAliasIdByName(byohAdoptionQuest, "Spouse").value_or(kFallbackByohSpouseAliasId);
            const std::uint32_t byohHomeLocAliasId =
                FindAliasIdByName(byohAdoptionQuest, "CurrentHomeLocation").value_or(kFallbackByohHomeLocAliasId);

            std::unordered_map<std::uint32_t, std::uint32_t> byohChildAliasToSlot;
            for (std::uint32_t slot = 1u; slot <= kMaxSandboxChildSlots; ++slot) {
                const std::string name = std::format("Child{}", slot);
                if (const auto aliasId = FindAliasIdByName(byohAdoptionQuest, name); aliasId.has_value()) {
                    byohChildAliasToSlot[*aliasId] = slot;
                }
            }
            if (!byohChildAliasToSlot.contains(kFallbackByohChild1AliasId)) {
                byohChildAliasToSlot[kFallbackByohChild1AliasId] = 1u;
            }
            if (!byohChildAliasToSlot.contains(kFallbackByohChild2AliasId)) {
                byohChildAliasToSlot[kFallbackByohChild2AliasId] = 2u;
            }

            std::unordered_map<std::uint32_t, SandboxChildAliasEntry> sandboxSlotToAlias;
            for (std::uint32_t slot = 1u; slot <= kMaxSandboxChildSlots; ++slot) {
                const std::string name = std::format("Child{:03}", slot);
                if (auto* alias = FindAliasByName(sandboxQuest, name)) {
                    sandboxSlotToAlias[slot] = SandboxChildAliasEntry{ alias->aliasID, alias };
                }
            }

            // Collect candidate branches first so we never mutate branchedDialogue[0] while iterating it.
            std::vector<RE::BGSDialogueBranch*> candidateBranches;
            for (auto* branch : dh->GetFormArray<RE::BGSDialogueBranch>()) {
                if (!branch || branch->IsDeleted() || branch->GetFile(0) != ideFile) {
                    continue;
                }
                if (branch->quest == byohAdoptionQuest && branch->startingTopic != nullptr) {
                    candidateBranches.push_back(branch);
                }
            }

            auto& srcMap = byohAdoptionQuest->branchedDialogue[0];
            auto& dstMap = sandboxQuest->branchedDialogue[0];

            for (auto* branch : candidateBranches) {
                const auto srcIt = srcMap.find(branch);
                if (srcIt == srcMap.end() || srcIt->second == nullptr || srcIt->second->empty()) {
                    ++skippedBranches;
                    continue;
                }

                auto* topicsArr = srcIt->second;
                RE::FormID directInfoId = 0;
                if (!AreAllBranchTopicsSharedInfoBacked(*topicsArr, directInfoId)) {
                    MARAS_LOG_WARN(
                        "[IdeHearthfireRuntimePatch] Skipping branch {:08X}: topic info {:08X} has direct response audio (not SharedInfo-backed)",
                        branch->GetFormID(), directInfoId);
                    skippedBranchDetails.push_back(std::format(
                        "Skipped dialogue branch {:08X} (info {:08X} uses direct audio; preserved to avoid silent lines)",
                        branch->GetFormID(), directInfoId));
                    ++skippedBranches;
                    continue;
                }

                const char* rawPrompt = branch->startingTopic->GetFullName();
                const auto promptRewrite = Domain::Household::RewriteIdeChildPromptAliasTags(
                    rawPrompt ? std::string_view{ rawPrompt } : std::string_view{});

                std::uint32_t childSlot = promptRewrite.matchedChildSlot;
                if (childSlot == 0u) {
                    childSlot = DetectBranchChildSlotFromConditions(*topicsArr, byohChildAliasToSlot);
                }
                const auto sbIt = sandboxSlotToAlias.find(childSlot);
                if (childSlot == 0u || sbIt == sandboxSlotToAlias.end() || !sbIt->second.alias) {
                    MARAS_LOG_WARN(
                        "[IdeHearthfireRuntimePatch] Skipping branch {:08X}: unable to map child slot {} to TTM_ChildrenSandbox",
                        branch->GetFormID(), childSlot);
                    skippedBranchDetails.push_back(std::format(
                        "Skipped dialogue branch {:08X} (unable to map child slot {} onto TTM_ChildrenSandbox)",
                        branch->GetFormID(), childSlot));
                    ++skippedBranches;
                    continue;
                }

                // Enable StoresText (kStoreName) on the target Child00N alias so <Alias.ShortName=Child00N> resolves.
                sbIt->second.alias->flags.set(RE::BGSBaseAlias::FLAGS::kStoreName);

                if (promptRewrite.changed) {
                    branch->startingTopic->SetFullName(promptRewrite.text.c_str());
                }

                for (auto* topic : *topicsArr) {
                    if (!topic || topic->IsDeleted()) {
                        continue;
                    }
                    topic->ownerQuest = sandboxQuest;
                    if (topic->topicInfos) {
                        for (std::uint32_t i = 0; i < topic->numTopicInfos; ++i) {
                            auto* info = topic->topicInfos[i];
                            if (!info || info->IsDeleted() || info->IsIgnored()) {
                                continue;
                            }
                            RewriteReparentedTopicInfoConditions(
                                info,
                                byohAdoptionQuest,
                                byohSpouseAliasId,
                                byohHomeLocAliasId,
                                sbIt->second.aliasId,
                                byohChildAliasToSlot,
                                sandboxSlotToAlias,
                                playerMarriedFaction,
                                trackedFaction);
                        }
                    }
                    ++reparentedTopics;
                }

                branch->quest = sandboxQuest;
                dstMap.emplace(branch, topicsArr);
                srcMap.erase(branch);
                sandboxQuest->data.flags.set(RE::QuestFlag::kHasDialogueData);
                ++reparentedBranches;
            }
        }

        // --- Patch 3: Splice `OR LocationHasKeyword(LocTypePlayerHouse)` into 5-city IDE banter quests ---
        std::size_t patchedBanterQuests = 0;
        if (locTypePlayerHouseKw) {
            for (auto* quest : dh->GetFormArray<RE::TESQuest>()) {
                if (!quest || quest->IsDeleted() || quest->GetFile(0) != ideFile) {
                    continue;
                }
                if (SplicePlayerHouseKeywordIntoFiveCityChain(quest->storyManagerConditions, locTypePlayerHouseKw)) {
                    ++patchedBanterQuests;
                }
            }
        }

        // --- Health Audit (zero false alarms for harmless upstream fixes) ---
        auto* ideChildrenQuest = fc.GetIdeHearthfireChildrenQuest();
        Domain::Household::IdeHearthfireHealthProbe probe{
            .hasChildrenQuest = (ideChildrenQuest != nullptr),
            .hasStarterScene = (fc.GetIdeHearthfireStarterScene() != nullptr),
            .hasPensiveFaction = (fc.GetIdeHearthfirePensiveFaction() != nullptr),
            .hasCuriousFaction = (fc.GetIdeHearthfireCuriousFaction() != nullptr),
            .hasQuestioningOverusedGlobal = (fc.GetIdeHearthfireQuestioningOverused() != nullptr),
            .hasAdoptCritterQuest = (fc.GetIdeHearthfireAdoptCritterQuest() != nullptr),
            .hasSpouseAlias = HasRefAliasByNameOrId(ideChildrenQuest, "Spouse", 9u),
            .hasEventChild1Alias = HasRefAliasByNameOrId(ideChildrenQuest, "EventChild1", 26u),
            .hasEventChild2Alias = HasRefAliasByNameOrId(ideChildrenQuest, "EventChild2", 27u),
            .skippedBranchDetails = std::move(skippedBranchDetails)
        };
        warnings_.clear();
        if (auto issues = Domain::Household::EvaluateIdeHearthfireHealth(probe); !issues.empty()) {
            for (const auto& issue : issues) {
                MARAS_LOG_WARN("[IdeHearthfireRuntimePatch] Degraded integration point: {}", issue);
            }
            warnings_.push_back(IntegrationWarning{
                .id = "ide_hearthfire",
                .modName = std::string(kIdeHearthfireEsp),
                .details = std::move(issues)
            });
        }

        active_ = true;
        MARAS_LOG_INFO(
            "[IdeHearthfireRuntimePatch] Patched IDE Hearthfire.esp in memory: numChildrenVarRewrites={}, "
            "reparentedBranches={} (topics={}, skipped={}), playerHouseBanterQuests={}, warnings={}",
            rewrittenVarConditions,
            reparentedBranches,
            reparentedTopics,
            skippedBranches,
            patchedBanterQuests,
            warnings_.empty() ? std::size_t{ 0 } : warnings_[0].details.size());
        return true;
    }

    void IdeHearthfireRuntimePatch::SyncPlayerChildCount(const State::WorldStateSnapshot& snap) noexcept {
        if (!active_ || !playerChildCountGlobal_) {
            return;
        }
        const std::int32_t count = Domain::Household::CountLivingPlayerHouseholdChildren(snap);
        playerChildCountGlobal_->value = static_cast<float>(count);
    }

    void IdeHearthfireRuntimePatch::NotifyIfDegradedOnPostLoad() {
        if (!active_ || warnings_.empty() || notifiedThisSession_) {
            return;
        }
        notifiedThisSession_ = true;
        MARAS::QueueHUDMessage(MARAS::TrFmt("hud.integration_degraded", { { "mod", "IDE Hearthfire" } }));
    }

    void IdeHearthfireRuntimePatch::Revert() noexcept {
        if (playerChildCountGlobal_) {
            playerChildCountGlobal_->value = 0.0f;
        }
    }

}  // namespace MARAS::Engine
