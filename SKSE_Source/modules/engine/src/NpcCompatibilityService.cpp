#include "maras/engine/NpcCompatibilityService.h"

#include "maras/engine/ActorService.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/FormUtils.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/foundation/StringUtils.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <fstream>
#include <system_error>
#include <unordered_set>

namespace MARAS::Engine {

    namespace {

        void SyncKeywordOnBase(RE::TESNPC* base, RE::BGSKeyword* kw, bool desired) {
            if (!base || !kw) {
                return;
            }
            const bool has = base->HasKeyword(kw);
            if (desired && !has) {
                (void)base->AddKeyword(kw);
            } else if (!desired && has) {
                (void)base->RemoveKeyword(kw);
            }
        }

        [[nodiscard]] std::uint32_t ComputeLocalFormID(const RE::TESForm* form) noexcept {
            if (!form) {
                return 0;
            }
            const RE::FormID raw = form->GetFormID();
            if (const auto* file = form->GetFile(0)) {
                return file->IsLight() ? (raw & 0x00000FFFu) : (raw & 0x00FFFFFFu);
            }
            return raw;
        }

    }  // namespace

    NpcCompatibilityService& NpcCompatibilityService::GetSingleton() {
        static NpcCompatibilityService instance;
        return instance;
    }

    RE::FormID NpcCompatibilityService::ResolveBaseFormID(RE::FormID npcOrBaseId) {
        if (npcOrBaseId == 0) {
            return 0;
        }
        if (auto* directNpc = RE::TESForm::LookupByID<RE::TESNPC>(npcOrBaseId)) {
            return directNpc->GetFormID();
        }
        if (const RE::FormID indexedBase = SpatialWorldIndex::GetSingleton().GetBaseID(npcOrBaseId);
            indexedBase != 0) {
            return indexedBase;
        }
        if (auto* base = ActorSvc::GetActorBase(npcOrBaseId)) {
            return base->GetFormID();
        }
        return 0;
    }

    std::string NpcCompatibilityService::BuildCanonicalBaseFormKey(RE::FormID baseFormID) {
        auto* npc = RE::TESForm::LookupByID<RE::TESNPC>(baseFormID);
        if (!npc) {
            return {};
        }
        const auto* file = npc->GetFile(0);
        if (!file || file->GetFilename().empty()) {
            return {};
        }
        const std::uint32_t localId = ComputeLocalFormID(npc);
        return std::format("__formData|{}|0x{:X}", file->GetFilename(), localId);
    }

    void NpcCompatibilityService::InitializeAtDataLoaded(const OverrideMap& spouseTypeOverrides) {
        std::unique_lock lock(mutex_);
        externalBaseline_.clear();
        patchEntries_.clear();
        userOverridesByKey_.clear();
        baseIdToUserKey_.clear();
        disabledQuestRules_.clear();

        auto& fc = FormCache::GetSingleton();
        auto* kwIgnoreInit = fc.GetIgnoreInitialDialogueKeyword();
        auto* kwIgnoreProp = fc.GetIgnoreProposeKeyword();
        auto* kwUseVoice = fc.GetUseNpcVoiceInMiscKeyword();

        // 1. Capture external SPID/KID/ESP baseline BEFORE MARAS mutates any TESNPC keywords
        if (auto* dh = RE::TESDataHandler::GetSingleton()) {
            for (auto* npc : dh->GetFormArray<RE::TESNPC>()) {
                if (!npc || npc->IsDeleted() || npc->GetFormID() == 0x00000007u) {
                    continue;
                }
                ExternalKeywordBaseline base{};
                base.ignoreInitialDialogue = kwIgnoreInit && npc->HasKeyword(kwIgnoreInit);
                base.ignoreProposal = kwIgnoreProp && npc->HasKeyword(kwIgnoreProp);
                base.useNpcVoiceInMisc = kwUseVoice && npc->HasKeyword(kwUseVoice);
                if (base.Any()) {
                    externalBaseline_.emplace(npc->GetFormID(), base);
                }
            }
        }

        // 2. Ingest optional compatibility flags from `spousesTypes/*.json`
        for (const auto& [resolvedId, ov] : spouseTypeOverrides) {
            if (!ov.HasAnyCompatibilityOverride()) {
                continue;
            }
            const RE::FormID baseId = ResolveBaseFormID(resolvedId);
            if (baseId == 0) {
                continue;
            }
            auto& dst = patchEntries_[baseId];
            if (ov.ignoreInitialDialogue.has_value()) dst.ignoreInitialDialogue = ov.ignoreInitialDialogue;
            if (ov.ignoreProposal.has_value()) dst.ignoreProposal = ov.ignoreProposal;
            if (ov.useNpcVoiceInMisc.has_value()) dst.useNpcVoiceInMisc = ov.useNpcVoiceInMisc;
            if (!ov.sourceFile.empty()) dst.sourceFile = ov.sourceFile;
        }

        // 3. Load global user overrides from `userNpcCompatibility.json`
        LoadUserConfigLocked();
        initialized_ = true;

        MARAS_LOG_INFO(
            "[NpcCompatibilityService] Initialized (externalSpid={}, patchRules={}, userRules={}, disabledQuests={}, autoCustomVoice={}, autoDialogueExpansion={})",
            externalBaseline_.size(), patchEntries_.size(), userOverridesByKey_.size(), disabledQuestRules_.size(),
            autoSettings_.autoCustomVoiceGreetings, autoSettings_.autoDialogueExpansionGreetings);
    }

    void NpcCompatibilityService::LoadUserConfigLocked() {
        autoSettings_ = CompatibilityAutoSettings{};
        const std::filesystem::path filePath{ kUserConfigRelativePath };
        std::error_code ec;
        if (!std::filesystem::exists(filePath, ec) || !std::filesystem::is_regular_file(filePath, ec)) {
            return;
        }

        nlohmann::json root;
        if (!JsonOverrideLoader::LoadJsonFile(filePath, root, "NpcCompatibilityService") || !root.is_object()) {
            return;
        }

        if (root.contains("autoSettings") && root["autoSettings"].is_object()) {
            const auto& autoObj = root["autoSettings"];
            if (autoObj.contains("autoCustomVoiceGreetings") && autoObj["autoCustomVoiceGreetings"].is_boolean()) {
                autoSettings_.autoCustomVoiceGreetings = autoObj["autoCustomVoiceGreetings"].get<bool>();
            }
            if (autoObj.contains("autoDialogueExpansionGreetings") &&
                autoObj["autoDialogueExpansionGreetings"].is_boolean()) {
                autoSettings_.autoDialogueExpansionGreetings = autoObj["autoDialogueExpansionGreetings"].get<bool>();
            }
        }

        if (root.contains("disabledQuestRules") && root["disabledQuestRules"].is_array()) {
            for (const auto& entry : root["disabledQuestRules"]) {
                if (entry.is_string()) {
                    const std::string trimmed = Foundation::StringUtils::TrimStd(entry.get<std::string>());
                    if (!trimmed.empty()) {
                        disabledQuestRules_.insert(trimmed);
                    }
                }
            }
        }

        if (root.contains("npcOverrides") && root["npcOverrides"].is_object()) {
            for (const auto& [formKey, val] : root["npcOverrides"].items()) {
                if (!val.is_object()) {
                    continue;
                }
                UserNpcCompatibilityEntry entry{};
                entry.canonicalFormKey = formKey;
                if (val.contains("name") && val["name"].is_string()) {
                    entry.displayNameHint = val["name"].get<std::string>();
                }
                if (val.contains("ignoreInitialDialogue") && val["ignoreInitialDialogue"].is_string()) {
                    entry.ignoreInitialDialogue =
                        Domain::Relationships::StringToTriStateOverride(val["ignoreInitialDialogue"].get<std::string>());
                }
                if (val.contains("ignoreProposal") && val["ignoreProposal"].is_string()) {
                    entry.ignoreProposal =
                        Domain::Relationships::StringToTriStateOverride(val["ignoreProposal"].get<std::string>());
                }
                if (val.contains("useNpcVoiceInMisc") && val["useNpcVoiceInMisc"].is_string()) {
                    entry.useNpcVoiceInMisc =
                        Domain::Relationships::StringToTriStateOverride(val["useNpcVoiceInMisc"].get<std::string>());
                }
                if (entry.IsAllInherit()) {
                    continue;
                }

                userOverridesByKey_[formKey] = entry;
                if (const auto resolved = Utils::ParseAndResolveFormKey(formKey, /*logMissingPluginAsError=*/false)) {
                    const RE::FormID baseId = ResolveBaseFormID(*resolved);
                    if (baseId != 0) {
                        baseIdToUserKey_[baseId] = formKey;
                    }
                }
            }
        }
    }

    bool NpcCompatibilityService::SaveUserConfig() const {
        std::shared_lock lock(mutex_);
        return SaveUserConfigLocked();
    }

    bool NpcCompatibilityService::SaveUserConfigLocked() const {
        try {
            const std::filesystem::path filePath{ kUserConfigRelativePath };
            std::error_code ec;
            if (filePath.has_parent_path()) {
                std::filesystem::create_directories(filePath.parent_path(), ec);
            }

            nlohmann::json root = nlohmann::json::object();
            root["schemaVersion"] = 1;
            root["autoSettings"] = {
                { "autoCustomVoiceGreetings", autoSettings_.autoCustomVoiceGreetings },
                { "autoDialogueExpansionGreetings", autoSettings_.autoDialogueExpansionGreetings }
            };

            std::vector<std::string> sortedDisabled(disabledQuestRules_.begin(), disabledQuestRules_.end());
            std::sort(sortedDisabled.begin(), sortedDisabled.end());
            root["disabledQuestRules"] = sortedDisabled;

            nlohmann::json overridesObj = nlohmann::json::object();
            std::vector<std::string> sortedKeys;
            sortedKeys.reserve(userOverridesByKey_.size());
            for (const auto& [k, v] : userOverridesByKey_) {
                if (!v.IsAllInherit()) {
                    sortedKeys.push_back(k);
                }
            }
            std::sort(sortedKeys.begin(), sortedKeys.end());

            for (const auto& key : sortedKeys) {
                const auto& entry = userOverridesByKey_.at(key);
                nlohmann::json item = nlohmann::json::object();
                if (!entry.displayNameHint.empty()) {
                    item["name"] = entry.displayNameHint;
                }
                if (entry.ignoreInitialDialogue != Domain::Relationships::TriStateOverride::Inherit) {
                    item["ignoreInitialDialogue"] =
                        std::string(Domain::Relationships::TriStateOverrideToString(entry.ignoreInitialDialogue));
                }
                if (entry.ignoreProposal != Domain::Relationships::TriStateOverride::Inherit) {
                    item["ignoreProposal"] =
                        std::string(Domain::Relationships::TriStateOverrideToString(entry.ignoreProposal));
                }
                if (entry.useNpcVoiceInMisc != Domain::Relationships::TriStateOverride::Inherit) {
                    item["useNpcVoiceInMisc"] =
                        std::string(Domain::Relationships::TriStateOverrideToString(entry.useNpcVoiceInMisc));
                }
                overridesObj[key] = std::move(item);
            }
            root["npcOverrides"] = std::move(overridesObj);

            std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
            if (!out.is_open()) {
                MARAS_LOG_ERROR("[NpcCompatibilityService] Failed to open '{}' for writing", filePath.string());
                return false;
            }
            out << root.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) << '\n';
            out.flush();
            return out.good();
        } catch (const std::exception& e) {
            MARAS_LOG_ERROR("[NpcCompatibilityService] Failed saving userNpcCompatibility.json: {}", e.what());
            return false;
        }
    }

    CompatibilityAutoSettings NpcCompatibilityService::GetAutoSettings() const {
        std::shared_lock lock(mutex_);
        return autoSettings_;
    }

    bool NpcCompatibilityService::SetAutoSetting(std::string_view key, bool enabled) {
        std::unique_lock lock(mutex_);
        if (key == "autoCustomVoiceGreetings") {
            autoSettings_.autoCustomVoiceGreetings = enabled;
        } else if (key == "autoDialogueExpansionGreetings") {
            autoSettings_.autoDialogueExpansionGreetings = enabled;
        } else {
            return false;
        }
        return SaveUserConfigLocked();
    }

    bool NpcCompatibilityService::IsQuestRuleDisabled(std::string_view ruleKey) const {
        std::shared_lock lock(mutex_);
        return disabledQuestRules_.contains(std::string(ruleKey));
    }

    bool NpcCompatibilityService::SetQuestRuleEnabled(const std::string& ruleKey, bool enabled) {
        if (ruleKey.empty()) {
            return false;
        }
        std::unique_lock lock(mutex_);
        if (enabled) {
            disabledQuestRules_.erase(ruleKey);
        } else {
            disabledQuestRules_.insert(ruleKey);
        }
        return SaveUserConfigLocked();
    }

    bool NpcCompatibilityService::SetNpcFlagOverride(
        RE::FormID npcOrBaseId,
        std::string_view flagName,
        Domain::Relationships::TriStateOverride value) {
        const RE::FormID baseId = ResolveBaseFormID(npcOrBaseId);
        if (baseId == 0) {
            return false;
        }
        const std::string canonicalKey = BuildCanonicalBaseFormKey(baseId);
        if (canonicalKey.empty()) {
            MARAS_LOG_WARN("[NpcCompatibilityService] Cannot persist override for dynamic/fileless base {:08X}", baseId);
            return false;
        }
        std::string displayName = SpatialWorldIndex::GetSingleton().GetName(baseId);
        if (displayName.empty()) {
            if (auto* npc = RE::TESForm::LookupByID<RE::TESNPC>(baseId); npc && npc->GetName()) {
                displayName = npc->GetName();
            }
        }

        std::unique_lock lock(mutex_);
        auto& entry = userOverridesByKey_[canonicalKey];
        entry.canonicalFormKey = canonicalKey;
        if (!displayName.empty()) {
            entry.displayNameHint = displayName;
        }

        if (flagName == "ignoreInitialDialogue") {
            entry.ignoreInitialDialogue = value;
        } else if (flagName == "ignoreProposal") {
            entry.ignoreProposal = value;
        } else if (flagName == "useNpcVoiceInMisc") {
            entry.useNpcVoiceInMisc = value;
        } else {
            return false;
        }

        if (entry.IsAllInherit()) {
            userOverridesByKey_.erase(canonicalKey);
            baseIdToUserKey_.erase(baseId);
        } else {
            baseIdToUserKey_[baseId] = canonicalKey;
        }
        return SaveUserConfigLocked();
    }

    bool NpcCompatibilityService::ResetNpcOverrides(RE::FormID npcOrBaseId) {
        const RE::FormID baseId = ResolveBaseFormID(npcOrBaseId);
        if (baseId == 0) {
            return false;
        }
        std::unique_lock lock(mutex_);
        if (auto it = baseIdToUserKey_.find(baseId); it != baseIdToUserKey_.end()) {
            userOverridesByKey_.erase(it->second);
            baseIdToUserKey_.erase(it);
        } else {
            const std::string key = BuildCanonicalBaseFormKey(baseId);
            if (!key.empty()) {
                userOverridesByKey_.erase(key);
            }
        }
        return SaveUserConfigLocked();
    }

    Domain::Relationships::NpcCompatibilityInputs NpcCompatibilityService::BuildInputsLocked(
        RE::FormID baseFormID,
        bool hasReachedPlayerMarriageLifecycle) const {
        Domain::Relationships::NpcCompatibilityInputs in{};
        in.autoCustomVoiceGreetings = autoSettings_.autoCustomVoiceGreetings;
        in.autoDialogueExpansionGreetings = autoSettings_.autoDialogueExpansionGreetings;
        in.hasReachedPlayerMarriageLifecycle = hasReachedPlayerMarriageLifecycle;

        if (const auto scan = DialogueExpansionScanner::GetSingleton().FindByBaseId(baseFormID)) {
            in.detectedCustomVoice = scan->isCustomVoice;
            in.detectedDialogueExpansion = scan->hasDialogueExpansion;
        }

        if (auto it = externalBaseline_.find(baseFormID); it != externalBaseline_.end()) {
            in.externalIgnoreInitialDialogue = it->second.ignoreInitialDialogue;
            in.externalIgnoreProposal = it->second.ignoreProposal;
            in.externalUseNpcVoiceInMisc = it->second.useNpcVoiceInMisc;
        }

        if (auto it = patchEntries_.find(baseFormID); it != patchEntries_.end()) {
            in.patchIgnoreInitialDialogue = it->second.ignoreInitialDialogue;
            in.patchIgnoreProposal = it->second.ignoreProposal;
            in.patchUseNpcVoiceInMisc = it->second.useNpcVoiceInMisc;
        }

        if (auto keyIt = baseIdToUserKey_.find(baseFormID); keyIt != baseIdToUserKey_.end()) {
            if (auto ovIt = userOverridesByKey_.find(keyIt->second); ovIt != userOverridesByKey_.end()) {
                in.userIgnoreInitialDialogue = ovIt->second.ignoreInitialDialogue;
                in.userIgnoreProposal = ovIt->second.ignoreProposal;
                in.userUseNpcVoiceInMisc = ovIt->second.useNpcVoiceInMisc;
            }
        }

        return in;
    }

    NpcCompatibilityResolvedView NpcCompatibilityService::ResolveNpcView(
        RE::FormID npcOrBaseId,
        bool hasReachedPlayerMarriageLifecycle) const {
        NpcCompatibilityResolvedView view{};
        const RE::FormID baseId = ResolveBaseFormID(npcOrBaseId);
        if (baseId == 0) {
            return view;
        }
        view.baseFormID = baseId;
        auto& idx = SpatialWorldIndex::GetSingleton();
        const RE::FormID refId = idx.GetRefID(baseId);
        view.refFormID = (refId != 0) ? refId : npcOrBaseId;
        view.canonicalFormKey = BuildCanonicalBaseFormKey(baseId);

        if (auto entry = idx.FindByFormID(baseId)) {
            view.displayName = entry->nameDisplay;
            view.originPlugin = entry->pluginName;
        } else if (auto* npc = RE::TESForm::LookupByID<RE::TESNPC>(baseId)) {
            view.displayName = npc->GetName() ? npc->GetName() : "";
            if (const auto* f = npc->GetFile(0); f && !f->GetFilename().empty()) {
                view.originPlugin = std::string(f->GetFilename());
            }
        }

        if (auto scan = DialogueExpansionScanner::GetSingleton().FindByBaseId(baseId)) {
            view.voiceTypeEditorId = scan->voiceTypeEditorId;
            view.voiceTypePlugin = scan->voiceTypePlugin;
            view.isCustomVoice = scan->isCustomVoice;
            view.hasDialogueExpansion = scan->hasDialogueExpansion;
            view.dialogueExpansionPlugin = scan->dialogueExpansionPlugin;
            view.dialogueExpansionLineCount = scan->dialogueExpansionLineCount;
        }

        std::shared_lock lock(mutex_);
        if (auto it = patchEntries_.find(baseId); it != patchEntries_.end()) {
            view.patchSourceFile = it->second.sourceFile;
        }
        if (auto it = externalBaseline_.find(baseId); it != externalBaseline_.end()) {
            view.hasExternalSpidBaseline = it->second.Any();
        }
        const auto inputs = BuildInputsLocked(baseId, hasReachedPlayerMarriageLifecycle);
        view.effective = Domain::Relationships::ResolveEffectiveNpcCompatibility(inputs);
        return view;
    }

    bool NpcCompatibilityService::IsProposalIgnored(
        RE::FormID npcOrBaseId,
        bool hasReachedPlayerMarriageLifecycle) const {
        if (hasReachedPlayerMarriageLifecycle) {
            return false;
        }
        const RE::FormID baseId = ResolveBaseFormID(npcOrBaseId);
        if (baseId == 0) {
            return false;
        }
        std::shared_lock lock(mutex_);
        const auto inputs = BuildInputsLocked(baseId, false);
        return Domain::Relationships::ResolveEffectiveNpcCompatibility(inputs).ignoreProposal.effective;
    }

    std::vector<RE::FormID> NpcCompatibilityService::GetAllManagedBaseIds() const {
        std::unordered_set<RE::FormID> set;
        for (const RE::FormID id : DialogueExpansionScanner::GetSingleton().GetAllDetectedBaseIds()) {
            set.insert(id);
        }
        {
            std::shared_lock lock(mutex_);
            for (const auto& [id, _] : externalBaseline_) set.insert(id);
            for (const auto& [id, _] : patchEntries_) set.insert(id);
            for (const auto& [id, _] : baseIdToUserKey_) set.insert(id);
        }
        std::vector<RE::FormID> out(set.begin(), set.end());
        std::sort(out.begin(), out.end());
        return out;
    }

    void NpcCompatibilityService::ApplyKeywordsOnMainThread(
        RE::FormID baseFormID,
        const Domain::Relationships::EffectiveNpcCompatibility& effective) const {
        auto* npc = RE::TESForm::LookupByID<RE::TESNPC>(baseFormID);
        if (!npc || npc->IsDeleted()) {
            return;
        }
        auto& fc = FormCache::GetSingleton();
        SyncKeywordOnBase(npc, fc.GetIgnoreInitialDialogueKeyword(), effective.ignoreInitialDialogue.effective);
        SyncKeywordOnBase(npc, fc.GetIgnoreProposeKeyword(), effective.ignoreProposal.effective);
        SyncKeywordOnBase(npc, fc.GetUseNpcVoiceInMiscKeyword(), effective.useNpcVoiceInMisc.effective);
    }

    void NpcCompatibilityService::ReconcileAllKeywordsOnLoad(
        const std::function<bool(RE::FormID, RE::FormID)>& hasReachedMarriageFn) const {
        const auto managedBases = GetAllManagedBaseIds();
        auto& idx = SpatialWorldIndex::GetSingleton();
        std::size_t appliedCount = 0;

        for (const RE::FormID baseId : managedBases) {
            const RE::FormID refId = idx.GetRefID(baseId);
            const bool reachedMarriage = hasReachedMarriageFn ? hasReachedMarriageFn(baseId, refId) : false;
            Domain::Relationships::EffectiveNpcCompatibility eff{};
            {
                std::shared_lock lock(mutex_);
                eff = Domain::Relationships::ResolveEffectiveNpcCompatibility(
                    BuildInputsLocked(baseId, reachedMarriage));
            }
            ApplyKeywordsOnMainThread(baseId, eff);
            ++appliedCount;
        }

        MARAS_LOG_INFO("[NpcCompatibilityService] Reconciled compatibility keywords across {} managed NPCs",
                       appliedCount);
    }

}  // namespace MARAS::Engine
