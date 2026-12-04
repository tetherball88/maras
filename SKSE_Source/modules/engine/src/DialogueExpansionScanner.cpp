#include "maras/engine/DialogueExpansionScanner.h"

#include "maras/engine/EngineLogging.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/foundation/StringUtils.h"

#include <algorithm>
#include <chrono>
#include <unordered_set>

namespace MARAS::Engine {

    namespace {

        constexpr std::size_t kMaxNpcTargetsPerTopicInfo = 4u;

        [[nodiscard]] bool IsExcludedDialogueExpansionPlugin(std::string_view pluginName) noexcept {
            if (pluginName.empty() || DialogueExpansionScanner::IsBethesdaPlugin(pluginName)) {
                return true;
            }
            return Foundation::StringUtils::CaseInsensitiveEquals(pluginName, "TT_MARAS.esp") ||
                   Foundation::StringUtils::CaseInsensitiveEquals(pluginName, "Unofficial Skyrim Special Edition Patch.esp") ||
                   Foundation::StringUtils::CaseInsensitiveEquals(pluginName, "SkyrimNet.esp");
        }

        [[nodiscard]] bool IsPositiveMatch(const RE::CONDITION_ITEM_DATA& data) noexcept {
            if (data.flags.global) {
                return false;
            }
            const float val = data.comparisonValue.f;
            switch (data.flags.opCode) {
                case RE::CONDITION_ITEM_DATA::OpCode::kEqualTo:
                    return val >= 0.5f;
                case RE::CONDITION_ITEM_DATA::OpCode::kNotEqualTo:
                    return val < 0.5f;
                case RE::CONDITION_ITEM_DATA::OpCode::kGreaterThan:
                    return val < 0.5f;
                case RE::CONDITION_ITEM_DATA::OpCode::kGreaterThanOrEqualTo:
                    return val >= 0.5f;
                default:
                    return false;
            }
        }

        [[nodiscard]] bool IsPlausibleFormPointer(const void* ptr) noexcept {
            const auto addr = reinterpret_cast<std::uintptr_t>(ptr);
            // Guard against null, small integer alias/package-data indices (< 0x10000),
            // 0xFFFFFFFF (-1) / misaligned values, and non-user-mode x64 addresses.
            return addr >= 0x10000u && addr < 0x0000800000000000ull &&
                   (addr & (alignof(RE::TESForm) - 1u)) == 0u;
        }

        void CollectDirectNpcTargetsFromCondition(
            const RE::TESCondition& cond,
            const std::unordered_map<std::uint32_t, RE::FormID>& questAliasBaseMap,
            std::vector<RE::FormID>& outBaseIds) {
            for (const auto* item = cond.head; item != nullptr; item = item->next) {
                const auto& data = item->data;
                if (data.object.get() != RE::CONDITIONITEMOBJECT::kSelf) {
                    continue;
                }
                // Package-data conditions store a small integer slot index in params[0] (not a TESForm*),
                // and swapTarget redirects kSelf to the dialogue target (Player) instead of the speaker.
                if (data.flags.usePackData || data.flags.swapTarget) {
                    continue;
                }
                if (!IsPositiveMatch(data)) {
                    continue;
                }

                RE::FormID baseId = 0;
                const auto fn = data.functionData.function.get();
                if (fn == RE::FUNCTION_DATA::FunctionID::kGetIsID) {
                    // When usesAliases is set, params[0] is an integer alias ID, never a TESForm*.
                    if (!data.flags.usesAliases && IsPlausibleFormPointer(data.functionData.params[0])) {
                        const auto* form = static_cast<const RE::TESForm*>(data.functionData.params[0]);
                        if (form->GetFormType() == RE::FormType::NPC) {
                            baseId = form->GetFormID();
                        }
                    }
                } else if (fn == RE::FUNCTION_DATA::FunctionID::kGetIsReference) {
                    if (data.flags.usesAliases) {
                        // Creation Kit "Use Aliases" stores a 32-bit quest alias ID in params[0] instead of TESForm*.
                        if (!questAliasBaseMap.empty()) {
                            const auto aliasId = static_cast<std::uint32_t>(
                                reinterpret_cast<std::uintptr_t>(data.functionData.params[0]));
                            if (auto it = questAliasBaseMap.find(aliasId); it != questAliasBaseMap.end()) {
                                baseId = it->second;
                            }
                        }
                    } else if (IsPlausibleFormPointer(data.functionData.params[0])) {
                        const auto* form = static_cast<const RE::TESForm*>(data.functionData.params[0]);
                        if (const auto* ref = form->As<RE::TESObjectREFR>()) {
                            if (const auto* base = ref->GetBaseObject();
                                base && base->GetFormType() == RE::FormType::NPC) {
                                baseId = base->GetFormID();
                            }
                        }
                    }
                } else if (fn == RE::FUNCTION_DATA::FunctionID::kGetIsAliasRef && !questAliasBaseMap.empty()) {
                    const auto aliasId =
                        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(data.functionData.params[0]));
                    if (auto it = questAliasBaseMap.find(aliasId); it != questAliasBaseMap.end()) {
                        baseId = it->second;
                    }
                }

                if (baseId != 0 && baseId != 0x00000007u &&
                    std::find(outBaseIds.begin(), outBaseIds.end(), baseId) == outBaseIds.end()) {
                    outBaseIds.push_back(baseId);
                }
            }
        }

        void BuildQuestUniqueAliasBaseMap(
            const RE::TESQuest* quest,
            std::unordered_map<std::uint32_t, RE::FormID>& outAliasMap) {
            outAliasMap.clear();
            if (!quest) {
                return;
            }
            for (const auto* baseAlias : quest->aliases) {
                if (!baseAlias) {
                    continue;
                }
                const auto* refAlias = skyrim_cast<const RE::BGSRefAlias*>(baseAlias);
                if (!refAlias) {
                    continue;
                }
                const auto fillType = refAlias->fillType.get();
                RE::FormID npcBaseId = 0;
                if (fillType == RE::BGSBaseAlias::FILL_TYPE::kUniqueActor) {
                    if (const auto* uniqueNpc = refAlias->fillData.uniqueActor.uniqueActor;
                        IsPlausibleFormPointer(uniqueNpc) && uniqueNpc->GetFormType() == RE::FormType::NPC) {
                        npcBaseId = uniqueNpc->GetFormID();
                    }
                } else if (fillType == RE::BGSBaseAlias::FILL_TYPE::kForced) {
                    // Use const ObjectRefHandle::get() so we never invoke the non-const overload that clears handles.
                    const auto& forcedRef = refAlias->fillData.forced.forcedRef;
                    if (forcedRef) {
                        if (auto refPtr = forcedRef.get(); refPtr) {
                            if (const auto* base = refPtr->GetBaseObject();
                                base && base->GetFormType() == RE::FormType::NPC) {
                                npcBaseId = base->GetFormID();
                            }
                        }
                    }
                }
                if (npcBaseId != 0 && npcBaseId != 0x00000007u) {
                    outAliasMap.emplace(refAlias->aliasID, npcBaseId);
                }
            }
        }

    }  // namespace

    DialogueExpansionScanner& DialogueExpansionScanner::GetSingleton() {
        static DialogueExpansionScanner instance;
        return instance;
    }

    bool DialogueExpansionScanner::IsBethesdaPlugin(std::string_view pluginName) noexcept {
        if (pluginName.empty()) {
            return false;
        }
        if (Foundation::StringUtils::CaseInsensitiveEquals(pluginName, "Skyrim.esm") ||
            Foundation::StringUtils::CaseInsensitiveEquals(pluginName, "Update.esm") ||
            Foundation::StringUtils::CaseInsensitiveEquals(pluginName, "Dawnguard.esm") ||
            Foundation::StringUtils::CaseInsensitiveEquals(pluginName, "HearthFires.esm") ||
            Foundation::StringUtils::CaseInsensitiveEquals(pluginName, "Dragonborn.esm")) {
            return true;
        }
        // Official Creation Club plugins follow `cc*.esl` / `cc*.esm`
        return pluginName.size() >= 6 &&
               (pluginName[0] == 'c' || pluginName[0] == 'C') &&
               (pluginName[1] == 'c' || pluginName[1] == 'C') &&
               (Foundation::StringUtils::EndsWith(pluginName, ".esl", false) ||
                Foundation::StringUtils::EndsWith(pluginName, ".esm", false));
    }

    void DialogueExpansionScanner::ScanAtDataLoaded() {
        const auto startTime = std::chrono::steady_clock::now();
        auto* dh = RE::TESDataHandler::GetSingleton();
        if (!dh) {
            MARAS_LOG_ERROR("[DialogueExpansionScanner] TESDataHandler unavailable");
            return;
        }

        auto& worldIndex = SpatialWorldIndex::GetSingleton();
        std::unordered_map<RE::FormID, NpcVoiceExpansionInfo> scanned;
        std::size_t customVoiceCount = 0;

        // 1. Inspect every eligible unique adult humanoid TESNPC's VoiceType
        for (auto* npc : dh->GetFormArray<RE::TESNPC>()) {
            if (!worldIndex.IsValidAdultBaseCandidate(npc)) {
                continue;
            }

            RE::BGSVoiceType* vt = npc->GetVoiceType();
            if (!vt && npc->race) {
                vt = npc->race->defaultVoiceTypes[npc->IsFemale() ? 1 : 0];
            }

            NpcVoiceExpansionInfo info{};
            info.baseFormID = npc->GetFormID();
            if (vt) {
                if (const char* edid = vt->GetFormEditorID(); edid && edid[0] != '\0') {
                    info.voiceTypeEditorId = edid;
                }
                if (const auto* vtFile = vt->GetFile(0); vtFile && !vtFile->GetFilename().empty()) {
                    info.voiceTypePlugin = std::string(vtFile->GetFilename());
                }
                info.isCustomVoice =
                    !info.voiceTypePlugin.empty() && !IsExcludedDialogueExpansionPlugin(info.voiceTypePlugin);
                if (info.isCustomVoice) {
                    ++customVoiceCount;
                }
            }
            scanned.emplace(info.baseFormID, std::move(info));
        }

        // 2. Scan HELL / GBYE topics for non-Bethesda NPC-specific dialogue expansions
        // baseFormID -> (pluginName -> count)
        std::unordered_map<RE::FormID, std::unordered_map<std::string, std::uint32_t>> expansionCounts;
        std::unordered_map<const RE::TESQuest*, std::unordered_map<std::uint32_t, RE::FormID>> questAliasCache;
        std::unordered_map<const RE::TESQuest*, std::vector<RE::FormID>> questTargetCache;
        std::vector<RE::FormID> infoTargets;
        std::size_t scannedTopics = 0;

        for (const auto* topic : dh->GetFormArray<RE::TESTopic>()) {
            if (!topic || topic->IsDeleted() || topic->IsIgnored() || !topic->topicInfos || topic->numTopicInfos == 0) {
                continue;
            }
            const auto subtype = topic->data.subtype.get();
            if (subtype != RE::DIALOGUE_DATA::Subtype::kHello &&
                subtype != RE::DIALOGUE_DATA::Subtype::kGoodBye) {
                continue;
            }
            ++scannedTopics;

            const RE::TESQuest* ownerQuest = topic->ownerQuest;
            if (ownerQuest) {
                if (ownerQuest->IsDeleted() || ownerQuest->IsIgnored()) {
                    continue;
                }
                if (const auto* qFile = ownerQuest->GetFile(0);
                    qFile && Foundation::StringUtils::CaseInsensitiveEquals(qFile->GetFilename(), "TT_MARAS.esp")) {
                    continue;
                }
                if (!questAliasCache.contains(ownerQuest)) {
                    auto& aliasMap = questAliasCache[ownerQuest];
                    BuildQuestUniqueAliasBaseMap(ownerQuest, aliasMap);
                    auto& qTargets = questTargetCache[ownerQuest];
                    CollectDirectNpcTargetsFromCondition(ownerQuest->objConditions, aliasMap, qTargets);
                }
            }

            static const std::unordered_map<std::uint32_t, RE::FormID> kEmptyAliasMap{};
            static const std::vector<RE::FormID> kEmptyTargets{};
            const auto& aliasMap = ownerQuest ? questAliasCache[ownerQuest] : kEmptyAliasMap;
            const auto& questTargets = ownerQuest ? questTargetCache[ownerQuest] : kEmptyTargets;

            for (std::uint32_t i = 0; i < topic->numTopicInfos; ++i) {
                const auto* topicInfo = topic->topicInfos[i];
                if (!topicInfo || topicInfo->IsDeleted() || topicInfo->IsIgnored()) {
                    continue;
                }
                const auto* infoFile = topicInfo->GetFile(0);
                if (!infoFile || IsExcludedDialogueExpansionPlugin(infoFile->GetFilename())) {
                    continue;
                }

                infoTargets.clear();
                CollectDirectNpcTargetsFromCondition(topicInfo->objConditions, aliasMap, infoTargets);
                const std::vector<RE::FormID>& resolvedTargets =
                    !infoTargets.empty() ? infoTargets : questTargets;
                if (resolvedTargets.empty() || resolvedTargets.size() > kMaxNpcTargetsPerTopicInfo) {
                    continue;
                }

                const std::string infoPlugin{ infoFile->GetFilename() };
                for (const RE::FormID baseId : resolvedTargets) {
                    if (scanned.contains(baseId)) {
                        ++expansionCounts[baseId][infoPlugin];
                    }
                }
            }
        }

        std::size_t dialogueExpansionCount = 0;
        for (const auto& [baseId, pluginMap] : expansionCounts) {
            std::string topPlugin;
            std::uint32_t topCount = 0;
            for (const auto& [pluginName, count] : pluginMap) {
                if (count > topCount) {
                    topCount = count;
                    topPlugin = pluginName;
                }
            }
            if (topCount >= kMinDialogueExpansionLines) {
                auto& entry = scanned[baseId];
                entry.hasDialogueExpansion = true;
                entry.dialogueExpansionPlugin = std::move(topPlugin);
                entry.dialogueExpansionLineCount = topCount;
                ++dialogueExpansionCount;
            }
        }

        {
            std::unique_lock lock(mutex_);
            byBaseId_ = std::move(scanned);
        }

        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now() - startTime)
                                   .count();
        MARAS_LOG_INFO(
            "[DialogueExpansionScanner] Scanned {} unique adult NPCs and {} HELL/GBYE topics in {} ms "
            "(customVoice={}, dialogueExpansion={})",
            byBaseId_.size(), scannedTopics, elapsedMs, customVoiceCount, dialogueExpansionCount);
    }

    std::optional<NpcVoiceExpansionInfo> DialogueExpansionScanner::FindByBaseId(RE::FormID baseFormID) const {
        std::shared_lock lock(mutex_);
        if (auto it = byBaseId_.find(baseFormID); it != byBaseId_.end()) {
            return it->second;
        }
        return std::nullopt;
    }

    std::vector<RE::FormID> DialogueExpansionScanner::GetAllDetectedBaseIds() const {
        std::shared_lock lock(mutex_);
        std::vector<RE::FormID> out;
        for (const auto& [baseId, info] : byBaseId_) {
            if (info.isCustomVoice || info.hasDialogueExpansion) {
                out.push_back(baseId);
            }
        }
        return out;
    }

}  // namespace MARAS::Engine
