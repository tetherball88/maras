#include "maras/engine/IdeHearthfireRuntimePatch.h"

#include "maras/domain/household/ChildForcegreetRules.h"
#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/DeferredActorResolver.h"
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

#include <algorithm>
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

        struct ReparentRewriteStats {
            std::size_t homeLocRemoved{ 0 };
            std::size_t spouseRewrites{ 0 };
            std::size_t numChildrenVarRewrites{ 0 };
            std::size_t childAliasRemaps{ 0 };
        };

        [[nodiscard]] std::string FormatConditionParamPreview(const void* param) {
            const auto addr = reinterpret_cast<std::uintptr_t>(param);
            if (addr < 0x10000u) {
                return std::format("0x{:X}", addr);
            }
            const auto* bytes = static_cast<const unsigned char*>(param);
            std::string printable;
            printable.reserve(40);
            bool allPrintable = true;
            for (std::size_t i = 0; i < 40; ++i) {
                if (bytes[i] == '\0') {
                    break;
                }
                if (bytes[i] < 0x20u || bytes[i] > 0x7Eu) {
                    allPrintable = false;
                    break;
                }
                printable.push_back(static_cast<char>(bytes[i]));
            }
            if (allPrintable && !printable.empty()) {
                return std::format("0x{:X}(\"{}\")", addr, printable);
            }
            return std::format(
                "0x{:X}(bytes={:02X} {:02X} {:02X} {:02X} {:02X} {:02X} {:02X} {:02X})",
                addr, bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5], bytes[6], bytes[7]);
        }

        [[nodiscard]] bool IsNumChildrenAdoptedVarParam(const void* param) noexcept {
            const auto addr = reinterpret_cast<std::uintptr_t>(param);
            if (addr < 0x10000u) {
                return false;
            }
            // In Skyrim SE/AE, kGetVMQuestVariable's CIS2 (kVMScriptVar) parameter is stored as a
            // heap-allocated RE::BSFixedString* whose first 8 bytes hold the pooled StringCache const char*.
            const auto* fixedStr = static_cast<const RE::BSFixedString*>(param);
            const char* rawName = fixedStr->c_str();
            const auto strAddr = reinterpret_cast<std::uintptr_t>(rawName);
            if (strAddr < 0x10000u || rawName[0] == '\0') {
                return false;
            }
            return Foundation::StringUtils::CaseInsensitiveEquals(rawName, kNumChildrenAdoptedVar);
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
            RE::TESGlobal* childCountGlobal,
            RE::FormID ownerFormId) noexcept {
            if (!byohAdoptionQuest || !childCountGlobal) {
                return 0;
            }
            std::size_t rewritten = 0;
            for (auto* item = cond.head; item != nullptr; item = item->next) {
                auto& data = item->data;
                if (data.functionData.function.get() == RE::FUNCTION_DATA::FunctionID::kGetVMQuestVariable) {
                    if (data.functionData.params[0] == byohAdoptionQuest &&
                        IsNumChildrenAdoptedVarParam(data.functionData.params[1])) {
                        data.functionData.function = RE::FUNCTION_DATA::FunctionID::kGetGlobalValue;
                        data.functionData.params[0] = childCountGlobal;
                        data.functionData.params[1] = nullptr;
                        ++rewritten;
                    } else if (data.functionData.params[0] == byohAdoptionQuest ||
                               reinterpret_cast<std::uintptr_t>(data.functionData.params[0]) ==
                                   byohAdoptionQuest->GetFormID()) {
                        MARAS_LOG_DEBUG(
                            "[IdeHearthfireRuntimePatch] Unmatched GetVMQuestVariable on {:08X}: p0=0x{:X} (byoh=0x{:X}/{:08X}), p1={}",
                            ownerFormId,
                            reinterpret_cast<std::uintptr_t>(data.functionData.params[0]),
                            reinterpret_cast<std::uintptr_t>(byohAdoptionQuest),
                            byohAdoptionQuest->GetFormID(),
                            FormatConditionParamPreview(data.functionData.params[1]));
                    }
                }
            }
            return rewritten;
        }

        // Patch 2 audio-safety gate: every non-deleted info in a re-parented branch must use ResponseData
        // (SharedInfo) so Skyrim continues resolving .fuz audio from the untouched SharedInfo parent quest.
        // Fails closed (returns false with outInspectedInfos == 0) if no topic infos are accessible.
        [[nodiscard]] bool AreAllBranchTopicsSharedInfoBacked(
            const RE::BSTArray<RE::TESTopic*>& topics,
            RE::FormID& outDirectInfoId,
            std::size_t& outInspectedInfos) noexcept {
            outDirectInfoId = 0;
            outInspectedInfos = 0;
            for (const auto* topic : topics) {
                if (!topic || topic->IsDeleted() || !topic->topicInfos) {
                    continue;
                }
                for (std::uint32_t i = 0; i < topic->numTopicInfos; ++i) {
                    const auto* info = topic->topicInfos[i];
                    if (!info || info->IsDeleted() || info->IsIgnored()) {
                        continue;
                    }
                    ++outInspectedInfos;
                    if (info->dataInfo == nullptr) {
                        outDirectInfoId = info->GetFormID();
                        return false;
                    }
                }
            }
            return outInspectedInfos > 0;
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

        template <typename RecordBindingFn>
        void RewriteReparentedTopicInfoConditions(
            RE::TESTopicInfo* info,
            const RE::TESQuest* byohAdoptionQuest,
            std::uint32_t byohSpouseAliasId,
            std::uint32_t byohHomeLocAliasId,
            std::uint32_t originalChildSlot,
            std::uint32_t targetSandboxChildAliasId,
            const std::unordered_map<std::uint32_t, std::uint32_t>& byohChildAliasToSlot,
            const std::unordered_map<std::uint32_t, std::uint32_t>& sandboxSlotToAliasId,
            RE::TESFaction* playerMarriedFaction,
            RE::TESFaction* trackedFaction,
            ReparentRewriteStats& stats,
            RecordBindingFn&& recordSlotBinding) {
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
                    static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(data.functionData.params[0])) ==
                        byohHomeLocAliasId) {
                    *cursor = cur->next;
                    delete cur;
                    ++stats.homeLocRemoved;
                    continue;
                }

                // 2. Replace GetIsAliasRef(Spouse) with GetInFaction(PlayerMarriedFaction) == 1
                //    OR GetFactionRank(TrackedFaction) == Married.
                if (fn == RE::FUNCTION_DATA::FunctionID::kGetIsAliasRef &&
                    static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(data.functionData.params[0])) ==
                        byohSpouseAliasId &&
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
                    ++stats.spouseRewrites;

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
                else if (fn == RE::FUNCTION_DATA::FunctionID::kGetVMQuestVariable) {
                    if (data.functionData.params[0] == byohAdoptionQuest &&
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
                        recordSlotBinding(cur, originalChildSlot);
                        ++stats.numChildrenVarRewrites;
                    } else if (byohAdoptionQuest &&
                               (data.functionData.params[0] == byohAdoptionQuest ||
                                reinterpret_cast<std::uintptr_t>(data.functionData.params[0]) ==
                                    byohAdoptionQuest->GetFormID())) {
                        MARAS_LOG_DEBUG(
                            "[IdeHearthfireRuntimePatch] Unmatched reparented GetVMQuestVariable on {:08X}: p0=0x{:X} (byoh=0x{:X}/{:08X}), p1={}",
                            info->GetFormID(),
                            reinterpret_cast<std::uintptr_t>(data.functionData.params[0]),
                            reinterpret_cast<std::uintptr_t>(byohAdoptionQuest),
                            byohAdoptionQuest->GetFormID(),
                            FormatConditionParamPreview(data.functionData.params[1]));
                    }
                }
                // 4. Remap QuestAlias conditions targeting BYOH Child1..Child20 -> TTM_ChildrenSandbox Child001..Child020
                //    and record the exact TESConditionItem* pointers so subsequent child-slot rotations never merge
                //    primary and sibling conditions.
                else if (data.object.get() == RE::CONDITIONITEMOBJECT::kQuestAlias) {
                    if (const auto slotIt = byohChildAliasToSlot.find(data.dataID);
                        slotIt != byohChildAliasToSlot.end()) {
                        const std::uint32_t byohSlot = slotIt->second;
                        if (byohSlot == originalChildSlot) {
                            data.dataID = targetSandboxChildAliasId;
                            recordSlotBinding(cur, byohSlot);
                            ++stats.childAliasRemaps;
                        } else if (const auto sbIt = sandboxSlotToAliasId.find(byohSlot);
                            sbIt != sandboxSlotToAliasId.end()) {
                            data.dataID = sbIt->second;
                            recordSlotBinding(cur, byohSlot);
                            ++stats.childAliasRemaps;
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
        // Note: Like Patch 2, most IDE-owned quest CUST topicInfos are lazy-loaded when their
        // quest starts or loads from a save, so we retain ideQuestIds_ + ideOwnedTopics_ and
        // re-scan newly loaded topicInfos in SyncIdeOwnedTopicInfos() on PostLoadGame & QuestStarted.
        ideFile_ = ideFile;
        byohAdoptionQuest_ = byohAdoptionQuest;
        sandboxQuest_ = sandboxQuest;
        playerMarriedFaction_ = playerMarriedFaction;
        trackedFaction_ = trackedFaction;
        ideQuestIds_.clear();
        ideOwnedTopics_.clear();
        patch1ScannedInfoHeads_.clear();
        reparentedBranches_.clear();
        patchedInfoHeads_.clear();
        byohChildAliasToSlot_.clear();
        sandboxSlotToAliasId_.clear();

        std::size_t rewrittenVarConditions = 0;
        std::size_t scannedIdeTopics = 0;
        std::size_t seenIdeTopicsTotal = 0;
        if (byohAdoptionQuest && playerChildCountGlobal_) {
            std::unordered_set<RE::TESTopic*> allSeenIdeTopics;
            auto collectTopic = [this, &allSeenIdeTopics](RE::TESTopic* topic) {
                if (!topic || topic->IsDeleted()) {
                    return;
                }
                if (allSeenIdeTopics.insert(topic).second) {
                    ideOwnedTopics_.push_back(topic);
                }
            };

            // Collect topics directly from IDE-owned quests (covers Misc/HELO, Combat, Service,
            // Scene, and branched dialogue even when TESDataHandler::GetFormArray<TESTopic> omits them).
            for (auto* quest : dh->GetFormArray<RE::TESQuest>()) {
                if (!quest || quest->IsDeleted() || quest->GetFile(0) != ideFile) {
                    continue;
                }
                ideQuestIds_.insert(quest->GetFormID());
                rewrittenVarConditions += RewriteNumChildrenAdoptedConditions(
                    quest->storyManagerConditions, byohAdoptionQuest, playerChildCountGlobal_, quest->GetFormID());
                rewrittenVarConditions += RewriteNumChildrenAdoptedConditions(
                    quest->objConditions, byohAdoptionQuest, playerChildCountGlobal_, quest->GetFormID());

                for (const auto& branchMap : quest->branchedDialogue) {
                    for (const auto& [branch, topicsArr] : branchMap) {
                        if (!topicsArr) {
                            continue;
                        }
                        for (auto* topic : *topicsArr) {
                            collectTopic(topic);
                        }
                    }
                }
                for (const auto& topicList : quest->topics) {
                    for (auto* topic : topicList) {
                        collectTopic(topic);
                    }
                }
            }

            // Also check global TESTopic array for any IDE-owned topic whose ownerQuest is IDE-owned.
            for (auto* topic : dh->GetFormArray<RE::TESTopic>()) {
                if (!topic || topic->IsDeleted() || !topic->ownerQuest ||
                    topic->ownerQuest->GetFile(0) != ideFile) {
                    continue;
                }
                collectTopic(topic);
            }

            seenIdeTopicsTotal = ideOwnedTopics_.size();
            for (auto* topic : ideOwnedTopics_) {
                if (!topic || topic->IsDeleted() || !topic->topicInfos || topic->numTopicInfos == 0) {
                    continue;
                }
                ++scannedIdeTopics;
                for (std::uint32_t i = 0; i < topic->numTopicInfos; ++i) {
                    auto* info = topic->topicInfos[i];
                    if (!info || info->IsDeleted() || info->IsIgnored()) {
                        continue;
                    }
                    rewrittenVarConditions += RewriteNumChildrenAdoptedConditions(
                        info->objConditions, byohAdoptionQuest, playerChildCountGlobal_, info->GetFormID());
                    patch1ScannedInfoHeads_[info] = info->objConditions.head;
                }
            }
        }

        // --- Patch 2: Re-parent IDE branches off BYOHRelationshipAdoption onto TTM_ChildrenSandbox ---
        // Note: Skyrim SE lazy-loads CUST topicInfos from firstFileOffset when the owning quest starts
        // or loads from a save. We transfer the branches, rewrite prompts, and enable kStoreName here;
        // ResponseData audio verification and condition rewriting run in SyncReparentedBranchTopicInfos()
        // as soon as topicInfos load (with automatic rollback if any info uses direct non-SharedInfo audio).

        std::size_t reparentedBranches = 0;
        std::size_t reparentedTopics = 0;
        std::size_t skippedBranches = 0;
        std::vector<std::string> skippedBranchDetails;

        if (byohAdoptionQuest && sandboxQuest && playerMarriedFaction) {
            byohSpouseAliasId_ =
                FindAliasIdByName(byohAdoptionQuest, "Spouse").value_or(kFallbackByohSpouseAliasId);
            byohHomeLocAliasId_ =
                FindAliasIdByName(byohAdoptionQuest, "CurrentHomeLocation").value_or(kFallbackByohHomeLocAliasId);

            for (std::uint32_t slot = 1u; slot <= kMaxSandboxChildSlots; ++slot) {
                const std::string name = std::format("Child{}", slot);
                if (const auto aliasId = FindAliasIdByName(byohAdoptionQuest, name); aliasId.has_value()) {
                    byohChildAliasToSlot_[*aliasId] = slot;
                }
            }
            if (!byohChildAliasToSlot_.contains(kFallbackByohChild1AliasId)) {
                byohChildAliasToSlot_[kFallbackByohChild1AliasId] = 1u;
            }
            if (!byohChildAliasToSlot_.contains(kFallbackByohChild2AliasId)) {
                byohChildAliasToSlot_[kFallbackByohChild2AliasId] = 2u;
            }

            std::unordered_map<std::uint32_t, SandboxChildAliasEntry> sandboxSlotToAlias;
            for (std::uint32_t slot = 1u; slot <= kMaxSandboxChildSlots; ++slot) {
                const std::string name = std::format("Child{:03}", slot);
                if (auto* alias = FindAliasByName(sandboxQuest, name)) {
                    sandboxSlotToAlias[slot] = SandboxChildAliasEntry{ alias->aliasID, alias };
                    sandboxSlotToAliasId_[slot] = alias->aliasID;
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

                // If topicInfos are already loaded at kDataLoaded, enforce SharedInfo audio safety upfront.
                RE::FormID directInfoId = 0;
                std::size_t inspectedInfos = 0;
                const bool preVerified = AreAllBranchTopicsSharedInfoBacked(*topicsArr, directInfoId, inspectedInfos);
                if (inspectedInfos > 0 && !preVerified) {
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
                std::string originalPrompt = rawPrompt ? std::string{ rawPrompt } : std::string{};
                const auto promptRewrite = Domain::Household::RewriteIdeChildPromptAliasTags(originalPrompt);

                std::uint32_t childSlot = promptRewrite.matchedChildSlot;
                if (childSlot == 0u) {
                    childSlot = DetectBranchChildSlotFromConditions(*topicsArr, byohChildAliasToSlot_);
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

                std::string appliedPrompt = originalPrompt;
                if (promptRewrite.changed) {
                    branch->startingTopic->SetFullName(promptRewrite.text.c_str());
                    appliedPrompt = promptRewrite.text;
                }

                for (auto* topic : *topicsArr) {
                    if (!topic || topic->IsDeleted()) {
                        continue;
                    }
                    topic->ownerQuest = sandboxQuest;
                    ++reparentedTopics;
                }

                branch->quest = sandboxQuest;
                dstMap.emplace(branch, topicsArr);
                srcMap.erase(branch);
                sandboxQuest->data.flags.set(RE::QuestFlag::kHasDialogueData);

                reparentedBranches_.push_back(ReparentedBranchRecord{
                    .branch = branch,
                    .topicsArr = topicsArr,
                    .originalChildSlot = childSlot,
                    .defaultSandboxAliasId = sbIt->second.aliasId,
                    .activeSandboxAliasId = sbIt->second.aliasId,
                    .originalPrompt = std::move(originalPrompt),
                    .lastAppliedPrompt = std::move(appliedPrompt),
                    .audioVerified = (inspectedInfos > 0 && preVerified),
                    .rolledBack = false
                });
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
        std::size_t warningCount = 0;
        {
            std::lock_guard lock(mutex_);
            warnings_.clear();
            if (auto issues = Domain::Household::EvaluateIdeHearthfireHealth(probe); !issues.empty()) {
                for (const auto& issue : issues) {
                    MARAS_LOG_WARN("[IdeHearthfireRuntimePatch] Degraded integration point: {}", issue);
                }
                warningCount = issues.size();
                warnings_.push_back(IntegrationWarning{
                    .id = "ide_hearthfire",
                    .modName = std::string(kIdeHearthfireEsp),
                    .details = std::move(issues)
                });
            }
        }

        active_ = true;
        (void)SyncReparentedBranchTopicInfos("DataLoaded");

        MARAS_LOG_INFO(
            "[IdeHearthfireRuntimePatch] Patched IDE Hearthfire.esp in memory: numChildrenVarRewrites={} (topicsWithInfos={}/{}), "
            "reparentedBranches={} (topics={}, skipped={}; conditions deferred until quest dialogue loads), "
            "playerHouseBanterQuests={}, warnings={}",
            rewrittenVarConditions,
            scannedIdeTopics,
            seenIdeTopicsTotal,
            reparentedBranches,
            reparentedTopics,
            skippedBranches,
            patchedBanterQuests,
            warningCount);
        return true;
    }

    void IdeHearthfireRuntimePatch::AppendWarningLocked(std::string detail) {
        if (warnings_.empty()) {
            warnings_.push_back(IntegrationWarning{
                .id = "ide_hearthfire",
                .modName = std::string(kIdeHearthfireEsp),
                .details = { std::move(detail) }
            });
            return;
        }
        auto& details = warnings_[0].details;
        if (std::find(details.begin(), details.end(), detail) == details.end()) {
            details.push_back(std::move(detail));
        }
    }

    void IdeHearthfireRuntimePatch::RollbackBranchToByoh(
        ReparentedBranchRecord& rec,
        const std::string& warningDetail) {
        if (rec.rolledBack || !rec.branch || !rec.topicsArr || !byohAdoptionQuest_ || !sandboxQuest_) {
            return;
        }
        for (auto* topic : *rec.topicsArr) {
            if (topic && !topic->IsDeleted()) {
                topic->ownerQuest = byohAdoptionQuest_;
            }
        }
        if (rec.branch->startingTopic && !rec.originalPrompt.empty()) {
            rec.branch->startingTopic->SetFullName(rec.originalPrompt.c_str());
        }
        rec.branch->quest = byohAdoptionQuest_;
        byohAdoptionQuest_->branchedDialogue[0].emplace(rec.branch, rec.topicsArr);
        sandboxQuest_->branchedDialogue[0].erase(rec.branch);
        rec.rolledBack = true;

        MARAS_LOG_WARN("[IdeHearthfireRuntimePatch] Rolled back branch {:08X}: {}",
                       rec.branch->GetFormID(), warningDetail);
        {
            std::lock_guard lock(mutex_);
            AppendWarningLocked(warningDetail);
        }
        NotifyIfDegradedOnPostLoad();
    }

    bool IdeHearthfireRuntimePatch::SyncReparentedBranchTopicInfos(const char* trigger) {
        if (!active_ || !sandboxQuest_ || !byohAdoptionQuest_ || reparentedBranches_.empty()) {
            return false;
        }

        // Re-assert kHasDialogueData in case an existing save deserialized pre-patch quest flags.
        sandboxQuest_->data.flags.set(RE::QuestFlag::kHasDialogueData);

        std::size_t infosPatched = 0;
        std::size_t topicsWithInfos = 0;
        std::size_t topicsTotal = 0;
        ReparentRewriteStats stats{};

        for (auto& rec : reparentedBranches_) {
            if (rec.rolledBack || !rec.branch || !rec.topicsArr) {
                continue;
            }
            std::size_t branchLoadedTopics = 0;
            for (const auto* topic : *rec.topicsArr) {
                if (!topic || topic->IsDeleted()) {
                    continue;
                }
                ++topicsTotal;
                if (topic->topicInfos && topic->numTopicInfos > 0) {
                    ++branchLoadedTopics;
                    ++topicsWithInfos;
                }
            }
            if (branchLoadedTopics == 0) {
                continue;
            }

            if (!rec.audioVerified) {
                RE::FormID directInfoId = 0;
                std::size_t inspectedInfos = 0;
                const bool safe = AreAllBranchTopicsSharedInfoBacked(*rec.topicsArr, directInfoId, inspectedInfos);
                if (inspectedInfos > 0 && !safe) {
                    RollbackBranchToByoh(
                        rec,
                        std::format(
                            "Rolled back dialogue branch {:08X} (info {:08X} uses direct audio; preserved to avoid silent lines)",
                            rec.branch->GetFormID(), directInfoId));
                    continue;
                }
                if (inspectedInfos > 0) {
                    rec.audioVerified = true;
                }
            }

            for (auto* topic : *rec.topicsArr) {
                if (!topic || topic->IsDeleted() || !topic->topicInfos) {
                    continue;
                }
                for (std::uint32_t i = 0; i < topic->numTopicInfos; ++i) {
                    auto* info = topic->topicInfos[i];
                    if (!info || info->IsDeleted() || info->IsIgnored()) {
                        continue;
                    }
                    if (const auto it = patchedInfoHeads_.find(info);
                        it != patchedInfoHeads_.end() && it->second == info->objConditions.head) {
                        continue;
                    }
                    std::erase_if(rec.slotConditionBindings, [info](const ChildSlotConditionBinding& b) noexcept {
                        return b.ownerInfo == info;
                    });
                    RewriteReparentedTopicInfoConditions(
                        info,
                        byohAdoptionQuest_,
                        byohSpouseAliasId_,
                        byohHomeLocAliasId_,
                        rec.originalChildSlot,
                        rec.activeSandboxAliasId,
                        byohChildAliasToSlot_,
                        sandboxSlotToAliasId_,
                        playerMarriedFaction_,
                        trackedFaction_,
                        stats,
                        [&rec, info](RE::TESConditionItem* item, std::uint32_t byohSlot) {
                            rec.slotConditionBindings.push_back(ChildSlotConditionBinding{
                                .ownerInfo = info,
                                .item = item,
                                .originalByohSlot = byohSlot
                            });
                        });
                    patchedInfoHeads_[info] = info->objConditions.head;
                    ++infosPatched;
                }
            }
        }

        if (infosPatched > 0) {
            MARAS_LOG_INFO(
                "[IdeHearthfireRuntimePatch] Patched reparented branch topicInfos ({}): infosPatched={}, "
                "varRewrites={}, spouseRewrites={}, homeLocRemoved={}, aliasRemaps={}",
                trigger ? trigger : "unknown",
                infosPatched,
                stats.numChildrenVarRewrites,
                stats.spouseRewrites,
                stats.homeLocRemoved,
                stats.childAliasRemaps);
            if (!trigger || std::string_view{ trigger } != "RefreshBindings") {
                RefreshActiveHouseChildBindingsOnMainThread(/*advanceRotation=*/false);
            }
        } else if (sandboxQuest_->IsEnabled() && sandboxQuest_->IsRunning() &&
                   topicsTotal > 0 && topicsWithInfos < topicsTotal) {
            MARAS_LOG_DEBUG(
                "[IdeHearthfireRuntimePatch] SyncReparentedBranchTopicInfos ({}): sandboxRunning=true, topicsWithInfos={}/{}",
                trigger ? trigger : "unknown",
                topicsWithInfos,
                topicsTotal);
        }
        return topicsWithInfos == topicsTotal && topicsTotal > 0;
    }

    bool IdeHearthfireRuntimePatch::SyncIdeOwnedTopicInfos(const char* trigger) {
        if (!active_ || !byohAdoptionQuest_ || !playerChildCountGlobal_ || ideOwnedTopics_.empty()) {
            return false;
        }
        std::size_t topicsTotal = 0;
        std::size_t topicsWithInfos = 0;
        std::size_t infosScanned = 0;
        std::size_t rewrittenVarConditions = 0;

        for (auto* topic : ideOwnedTopics_) {
            if (!topic || topic->IsDeleted()) {
                continue;
            }
            ++topicsTotal;
            if (!topic->topicInfos || topic->numTopicInfos == 0) {
                continue;
            }
            ++topicsWithInfos;
            for (std::uint32_t i = 0; i < topic->numTopicInfos; ++i) {
                auto* info = topic->topicInfos[i];
                if (!info || info->IsDeleted() || info->IsIgnored()) {
                    continue;
                }
                if (const auto it = patch1ScannedInfoHeads_.find(info);
                    it != patch1ScannedInfoHeads_.end() && it->second == info->objConditions.head) {
                    continue;
                }
                rewrittenVarConditions += RewriteNumChildrenAdoptedConditions(
                    info->objConditions, byohAdoptionQuest_, playerChildCountGlobal_, info->GetFormID());
                patch1ScannedInfoHeads_[info] = info->objConditions.head;
                ++infosScanned;
            }
        }

        if (rewrittenVarConditions > 0) {
            MARAS_LOG_INFO(
                "[IdeHearthfireRuntimePatch] Patched lazy-loaded IDE topicInfos ({}): varRewrites={}, infosScanned={}, topicsWithInfos={}/{}",
                trigger ? trigger : "unknown",
                rewrittenVarConditions,
                infosScanned,
                topicsWithInfos,
                topicsTotal);
        } else if (infosScanned > 0) {
            MARAS_LOG_DEBUG(
                "[IdeHearthfireRuntimePatch] Scanned {} lazy-loaded IDE topicInfo(s) ({}): varRewrites=0, topicsWithInfos={}/{}",
                infosScanned,
                trigger ? trigger : "unknown",
                topicsWithInfos,
                topicsTotal);
        }
        return topicsWithInfos == topicsTotal && topicsTotal > 0;
    }

    void IdeHearthfireRuntimePatch::RefreshActiveHouseChildBindings(bool advanceRotation) {
        if (!active_ || !sandboxQuest_ || reparentedBranches_.empty()) {
            return;
        }
        if (!DeferredActorResolver::GetSingleton().IsOnMainThread()) {
            MARAS::AddCurrentEpochTask("IdeHearthfire::RefreshActiveHouseChildBindings", [advanceRotation]() {
                IdeHearthfireRuntimePatch::GetSingleton().RefreshActiveHouseChildBindings(advanceRotation);
            });
            return;
        }
        (void)SyncReparentedBranchTopicInfos("RefreshBindings");
        RefreshActiveHouseChildBindingsOnMainThread(advanceRotation);
    }

    void IdeHearthfireRuntimePatch::RefreshActiveHouseChildBindingsOnMainThread(bool advanceRotation) {
        if (!active_ || !sandboxQuest_ || reparentedBranches_.empty()) {
            return;
        }

        struct OccupiedChildSlot {
            std::uint32_t slot{ 0 };
            std::uint32_t aliasId{ 0 };
            RE::Actor* actor{ nullptr };
        };

        auto& fc = FormCache::GetSingleton();
        const auto personalityFactions = fc.GetIdeHearthfirePersonalityFactions();

        std::vector<OccupiedChildSlot> occupied;
        occupied.reserve(kMaxSandboxChildSlots);
        std::vector<std::uint32_t> occupiedSlotNums;
        occupiedSlotNums.reserve(kMaxSandboxChildSlots);

        for (std::uint32_t slot = 1u; slot <= kMaxSandboxChildSlots; ++slot) {
            const auto sbIt = sandboxSlotToAliasId_.find(slot);
            if (sbIt == sandboxSlotToAliasId_.end()) {
                continue;
            }
            const auto handle = sandboxQuest_->GetAliasedRef(sbIt->second);
            if (!handle) {
                continue;
            }
            auto ref = handle.get();
            auto* actor = ref ? ref->As<RE::Actor>() : nullptr;
            if (!actor || actor->IsDeleted() || actor->IsDead()) {
                continue;
            }

            // Ensure every household child (including Fertility-born / custom children) has an IDE
            // personality faction so Aela/Aranea/Rayya/future-NPC responses always have matching lines,
            // while never overwriting or double-assigning any faction already from IDE Hearthfire.esp.
            if (ideFile_ && !personalityFactions.empty()) {
                bool hasAnyIdeFaction = false;
                actor->VisitFactions([this, actor, &hasAnyIdeFaction](RE::TESFaction* fac, std::int8_t rank) {
                    if (fac && rank >= 0 && fac->GetFile(0) == ideFile_ && actor->IsInFaction(fac)) {
                        hasAnyIdeFaction = true;
                        return true;
                    }
                    return false;
                });
                if (!hasAnyIdeFaction) {
                    const std::size_t idx = Domain::Household::SelectDeterministicIdePersonalityIndex(
                        actor->GetFormID(), personalityFactions.size());
                    if (auto* chosen = personalityFactions[idx]) {
                        Utils::AddToFaction(actor, chosen, 0);
                        // Mirror IDE Hearthfire's patchless cross-mod signal: aaHFPensive children also receive
                        // IvarsteadKlimmekHouseFaction (0x00084410:Skyrim.esm) so standalone FDE mods detect them.
                        if (chosen == fc.GetIdeHearthfirePensiveFaction()) {
                            if (auto* klimmekFac = fc.GetIvarsteadKlimmekHouseFaction()) {
                                Utils::AddToFaction(actor, klimmekFac, 0);
                            }
                        }
                        MARAS_LOG_DEBUG(
                            "[IdeHearthfireRuntimePatch] Assigned IDE personality faction '{}' ({:08X}) to child {:08X} ('{}')",
                            chosen->GetFormEditorID() ? chosen->GetFormEditorID() : "",
                            chosen->GetFormID(),
                            actor->GetFormID(),
                            actor->GetDisplayFullName() ? actor->GetDisplayFullName() : "");
                    }
                }
            }

            occupied.push_back(OccupiedChildSlot{ slot, sbIt->second, actor });
            occupiedSlotNums.push_back(slot);
        }

        std::size_t maxBranchSlot = 0;
        for (const auto& rec : reparentedBranches_) {
            if (!rec.rolledBack && rec.originalChildSlot > maxBranchSlot) {
                maxBranchSlot = rec.originalChildSlot;
            }
        }
        if (maxBranchSlot == 0) {
            return;
        }

        if (advanceRotation && occupied.size() > maxBranchSlot) {
            ++childRotationCursor_;
        }

        const auto rotatedSlots = Domain::Household::SelectRotatedChildSlots(
            occupiedSlotNums, maxBranchSlot, childRotationCursor_);

        std::unordered_map<std::uint32_t, const OccupiedChildSlot*> slotLookup;
        slotLookup.reserve(occupied.size());
        for (const auto& entry : occupied) {
            slotLookup[entry.slot] = &entry;
        }

        auto resolveRotatedAliasIdForSlot = [&](std::uint32_t byohSlot, std::uint32_t fallbackAliasId) noexcept {
            if (byohSlot >= 1u && byohSlot <= rotatedSlots.size()) {
                const std::uint32_t rotatedSlot = rotatedSlots[byohSlot - 1u];
                if (rotatedSlot != 0u) {
                    if (const auto occIt = slotLookup.find(rotatedSlot);
                        occIt != slotLookup.end() && occIt->second != nullptr) {
                        return occIt->second->aliasId;
                    }
                }
            }
            if (const auto sbIt = sandboxSlotToAliasId_.find(byohSlot); sbIt != sandboxSlotToAliasId_.end()) {
                return sbIt->second;
            }
            return fallbackAliasId;
        };

        std::string debugBindings;
        bool anyPromptOrAliasChanged = false;

        for (auto& rec : reparentedBranches_) {
            if (rec.rolledBack || !rec.branch || !rec.topicsArr || rec.originalChildSlot == 0) {
                continue;
            }

            const std::uint32_t targetSlot =
                (rec.originalChildSlot - 1u < rotatedSlots.size()) ? rotatedSlots[rec.originalChildSlot - 1u] : 0u;
            const auto occIt = (targetSlot != 0u) ? slotLookup.find(targetSlot) : slotLookup.end();

            const std::uint32_t newAliasId =
                resolveRotatedAliasIdForSlot(rec.originalChildSlot, rec.defaultSandboxAliasId);
            std::string renderedPrompt;
            std::string childNameForLog;

            if (occIt != slotLookup.end() && occIt->second && occIt->second->actor) {
                const char* rawName = occIt->second->actor->GetDisplayFullName();
                if (!rawName || rawName[0] == '\0') {
                    rawName = occIt->second->actor->GetName();
                }
                const std::string_view nameView = rawName ? std::string_view{ rawName } : std::string_view{};
                renderedPrompt = Domain::Household::RenderIdeChildPromptWithName(rec.originalPrompt, nameView);
                childNameForLog = std::string{ nameView };
            } else {
                renderedPrompt = Domain::Household::RewriteIdeChildPromptAliasTags(rec.originalPrompt).text;
            }

            for (auto& binding : rec.slotConditionBindings) {
                if (!binding.item) {
                    continue;
                }
                const std::uint32_t desiredAliasId =
                    resolveRotatedAliasIdForSlot(binding.originalByohSlot, rec.defaultSandboxAliasId);
                if (binding.item->data.dataID != desiredAliasId) {
                    binding.item->data.dataID = desiredAliasId;
                    anyPromptOrAliasChanged = true;
                }
            }
            if (rec.activeSandboxAliasId != newAliasId) {
                rec.activeSandboxAliasId = newAliasId;
                anyPromptOrAliasChanged = true;
            }

            if (rec.branch->startingTopic && !renderedPrompt.empty() && renderedPrompt != rec.lastAppliedPrompt) {
                rec.branch->startingTopic->SetFullName(renderedPrompt.c_str());
                rec.lastAppliedPrompt = renderedPrompt;
                anyPromptOrAliasChanged = true;
            }

            if (!debugBindings.empty()) {
                debugBindings.append(", ");
            }
            if (targetSlot != 0u) {
                debugBindings.append(std::format("branch{}=Child{:03}('{}')",
                                                 rec.originalChildSlot, targetSlot, childNameForLog));
            } else {
                debugBindings.append(std::format("branch{}=<hidden>", rec.originalChildSlot));
            }
        }

        if (anyPromptOrAliasChanged && !occupied.empty()) {
            MARAS_LOG_DEBUG(
                "[IdeHearthfireRuntimePatch] Bound house child prompts (children={}, cursor={}): {}",
                occupied.size(), childRotationCursor_, debugBindings);
        }
    }

    void IdeHearthfireRuntimePatch::OnDialogueClosed() {
        if (!active_ || !sandboxQuest_ || !sandboxQuest_->IsEnabled() || !sandboxQuest_->IsRunning() ||
            reparentedBranches_.empty()) {
            return;
        }
        RefreshActiveHouseChildBindings(/*advanceRotation=*/true);
    }

    void IdeHearthfireRuntimePatch::SyncPlayerChildCount(const State::WorldStateSnapshot& snap) noexcept {
        if (!active_ || !playerChildCountGlobal_) {
            return;
        }
        const std::int32_t count = Domain::Household::CountLivingPlayerHouseholdChildren(snap);
        playerChildCountGlobal_->value = static_cast<float>(count);
    }

    void IdeHearthfireRuntimePatch::OnPostLoadGame() {
        if (!active_) {
            return;
        }
        if (!DeferredActorResolver::GetSingleton().IsOnMainThread()) {
            MARAS::AddCurrentEpochTask("IdeHearthfire::OnPostLoadGame", []() {
                IdeHearthfireRuntimePatch::GetSingleton().OnPostLoadGame();
            });
            return;
        }
        (void)SyncIdeOwnedTopicInfos("PostLoadGame");
        (void)SyncReparentedBranchTopicInfos("PostLoadGame");
        NotifyIfDegradedOnPostLoad();
    }

    void IdeHearthfireRuntimePatch::NotifyIfDegradedOnPostLoad() {
        if (!active_) {
            return;
        }
        {
            std::lock_guard lock(mutex_);
            if (warnings_.empty() || notifiedThisSession_) {
                return;
            }
            notifiedThisSession_ = true;
        }
        MARAS::QueueHUDMessage(MARAS::TrFmt("hud.integration_degraded", { { "mod", "IDE Hearthfire" } }));
    }

    RE::BSEventNotifyControl IdeHearthfireRuntimePatch::ProcessEvent(
        const RE::TESQuestStartStopEvent* a_event,
        RE::BSTEventSource<RE::TESQuestStartStopEvent>*) {
        if (!active_ || !a_event || !a_event->started) {
            return RE::BSEventNotifyControl::kContinue;
        }
        const bool isSandboxQuest = (sandboxQuest_ && a_event->formID == sandboxQuest_->GetFormID());
        const bool isIdeQuest = ideQuestIds_.contains(a_event->formID);
        if (!isSandboxQuest && !isIdeQuest) {
            return RE::BSEventNotifyControl::kContinue;
        }

        // TESQuestStartStopEvent often fires synchronously on a Papyrus VM worker thread during Quest.Start();
        // always marshal condition/topic/faction mutations onto the SKSE main thread.
        MARAS::AddCurrentEpochTask("IdeHearthfire::OnQuestStarted", [isSandboxQuest, isIdeQuest]() {
            auto& self = IdeHearthfireRuntimePatch::GetSingleton();
            if (isIdeQuest && !self.SyncIdeOwnedTopicInfos("IdeQuestStarted")) {
                MARAS::AddCurrentEpochTask("IdeHearthfire::SyncIdeTopicsPostStart", []() {
                    (void)IdeHearthfireRuntimePatch::GetSingleton().SyncIdeOwnedTopicInfos("IdeQuestStartedDeferred");
                });
            }
            if (isSandboxQuest && !self.SyncReparentedBranchTopicInfos("QuestStarted")) {
                MARAS::AddCurrentEpochTask("IdeHearthfire::SyncTopicInfosPostStart", []() {
                    (void)IdeHearthfireRuntimePatch::GetSingleton().SyncReparentedBranchTopicInfos("QuestStartedDeferred");
                });
            }
        });
        return RE::BSEventNotifyControl::kContinue;
    }

    void IdeHearthfireRuntimePatch::Revert() noexcept {
        if (playerChildCountGlobal_) {
            playerChildCountGlobal_->value = 0.0f;
        }
        childRotationCursor_ = 0;
        // Intentionally preserve patchedInfoHeads_ and patch1ScannedInfoHeads_: TESTopicInfo::objConditions
        // stay patched in process memory across save loads, so clearing them would re-run BYOH->MARAS alias
        // remapping onto already-patched MARAS alias IDs.
    }

    IdeHearthfireSanityProbe IdeHearthfireRuntimePatch::GetSanityProbe() const {
        IdeHearthfireSanityProbe probe{};
        probe.modLoaded = FormCache::GetSingleton().HasIdeHearthfire();
        probe.patchActive = active_;
        {
            std::lock_guard lock(mutex_);
            for (const auto& w : warnings_) {
                probe.warningCount += w.details.size();
            }
        }
        if (!active_) {
            return probe;
        }

        probe.playerChildCountGlobalValue = playerChildCountGlobal_ ? playerChildCountGlobal_->value : -1.0f;
        probe.ideQuestCount = ideQuestIds_.size();
        probe.ideOwnedTopicCount = ideOwnedTopics_.size();
        probe.patch1ScannedInfoCount = patch1ScannedInfoHeads_.size();
        probe.patchedBranchInfoCount = patchedInfoHeads_.size();
        probe.rotationCursor = childRotationCursor_;

        for (const auto& rec : reparentedBranches_) {
            if (!rec.rolledBack) {
                ++probe.reparentedBranchCount;
            }
            std::unordered_set<std::uint32_t> distinctSlots;
            std::unordered_set<std::uint32_t> distinctAliases;
            std::size_t validBindings = 0;
            for (const auto& b : rec.slotConditionBindings) {
                if (!b.item) {
                    continue;
                }
                ++validBindings;
                distinctSlots.insert(b.originalByohSlot);
                distinctAliases.insert(b.item->data.dataID);
            }
            probe.branches.push_back(IdeHearthfireBranchProbe{
                .originalChildSlot = rec.originalChildSlot,
                .activeSandboxAliasId = rec.activeSandboxAliasId,
                .lastAppliedPrompt = rec.lastAppliedPrompt,
                .slotBindingCount = validBindings,
                .distinctSlotCount = distinctSlots.size(),
                .distinctBoundAliasCount = distinctAliases.size(),
                .audioVerified = rec.audioVerified,
                .rolledBack = rec.rolledBack
            });
        }
        return probe;
    }

}  // namespace MARAS::Engine
