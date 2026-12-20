#include "maras/engine/SpatialWorldIndex.h"

#include "maras/domain/agency/NpcCandidateRules.h"
#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/ChildIdentityClassifier.h"
#include "maras/engine/DeferredActorResolver.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/FormUtils.h"
#include "maras/engine/NPCIndexReportWriter.h"
#include "maras/engine/ProcessUtils.h"
#include "maras/foundation/StringUtils.h"
#include "maras/state/SpatialActorSnapshot.h"
#include "maras/state/WorldStore.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace MARAS {

    namespace {
        constexpr RE::FormID kKeywordDwelling = 0x000130DC;
        constexpr RE::FormID kKeywordHouse = 0x0001CB85;
        constexpr RE::FormID kLocationCenterMarker = 0x0001BDF1;
        constexpr std::uint32_t kFurnitureCanSleepMask =
            static_cast<std::uint32_t>(RE::TESFurniture::ActiveMarker::kCanSleep);
        constexpr const char* kDefaultRaceName = "Unknown";

        RE::Actor* ValidateCachedActor(RE::Actor* cached) {
            if (!cached) return nullptr;
            const auto formId = cached->GetFormID();
            if (formId == 0 || IsSyntheticChildID(formId)) return nullptr;
            auto* form = RE::TESForm::LookupByID(formId);
            if (form != cached || form->IsDeleted() || cached->IsDead()) return nullptr;
            return cached;
        }

        bool IsHumanoidActor(RE::TESNPC* base) {
            if (!base) return false;
            if (base->HasKeywordString("ActorTypeNPC")) {
                return true;
            }
            if (auto* race = base->GetRace(); race && race->HasKeywordString("ActorTypeNPC")) {
                return true;
            }
            return false;
        }

        bool HasNonHumanoidActorTypeKeyword(RE::TESNPC* base, RE::TESRace* race) {
            static constexpr std::array<const char*, 5> kNonHumanoidKeywords = {
                "ActorTypeCreature",
                "ActorTypeGhost",
                "ActorTypeAnimal",
                "ActorTypeDragon",
                "ActorTypeDwarven",
            };
            for (const char* kw : kNonHumanoidKeywords) {
                if ((base && base->HasKeywordString(kw)) ||
                    (race && race->HasKeywordString(kw))) {
                    return true;
                }
            }
            return false;
        }

        bool IsHomeLocation(
            RE::BGSLocation* location,
            const RE::BGSKeyword* kwDwelling,
            const RE::BGSKeyword* kwHouse) {
            if (!location) return false;
            if (kwDwelling && location->HasKeyword(kwDwelling)) return true;
            if (kwHouse && location->HasKeyword(kwHouse)) return true;
            return false;
        }

        bool IsShareableHouseDoor(RE::TESObjectREFR& doorRef) {
            const auto lock = doorRef.GetLock();
            if (!lock || (!lock->key && !lock->IsLocked())) {
                return false;
            }
            const auto lvl = lock->GetLockLevel(&doorRef);
            return lvl != RE::LOCK_LEVEL::kRequiresKey;
        }

        bool IsBed(RE::TESFurniture* furniture) {
            if (!furniture) return false;
            if ((furniture->GetFormFlags() & RE::TESFurniture::RecordFlags::kChildCanUse) != 0) {
                return false;
            }
            const auto flags = furniture->furnFlags.underlying();
            return (flags & kFurnitureCanSleepMask) != 0;
        }

        bool IsChildNpcBase(const RE::TESNPC* base) {
            return IsEffectiveChild(base);
        }

        bool IsNpcBaseInFaction(const RE::TESNPC* base, const RE::TESFaction* faction) {
            if (!base || !faction) return false;
            for (const auto& fr : base->factions) {
                if (fr.faction == faction && fr.rank >= 0) {
                    return true;
                }
            }
            return false;
        }

        void AppendUniqueNpcBase(std::vector<RE::TESNPC*>& list, RE::TESNPC* npcBase) {
            if (!npcBase || npcBase->IsDeleted() || IsChildNpcBase(npcBase)) {
                return;
            }
            if (std::find(list.begin(), list.end(), npcBase) == list.end()) {
                list.push_back(npcBase);
            }
        }

        RE::TESNPC* ResolveAdultNpcBaseFromForm(RE::FormID formId) {
            if (formId == 0 || IsSyntheticChildID(formId)) {
                return nullptr;
            }
            auto* form = RE::TESForm::LookupByID(formId);
            if (!form || form->IsDeleted()) {
                return nullptr;
            }
            RE::TESNPC* base = form->As<RE::TESNPC>();
            if (!base) {
                if (auto* actor = form->As<RE::Actor>()) {
                    base = actor->GetActorBase();
                } else if (auto* refr = form->As<RE::TESObjectREFR>()) {
                    if (auto* baseObj = refr->GetBaseObject(); baseObj && !baseObj->IsDeleted()) {
                        base = baseObj->As<RE::TESNPC>();
                    }
                }
            }
            return (base && !base->IsDeleted() && !IsChildNpcBase(base)) ? base : nullptr;
        }

        void CollectBedOwnerBaseIds(
            RE::FormID bedFormId,
            RE::TESForm* ownerForm,
            std::span<RE::TESNPC* const> adultResidents,
            const RE::TESFaction* playerFaction,
            std::vector<std::pair<RE::FormID, RE::FormID>>& outOwnerBaseToBed) {
            if (bedFormId == 0 || !ownerForm || ownerForm->IsDeleted() || ownerForm == playerFaction) {
                return;
            }
            if (auto* npcOwner = ownerForm->As<RE::TESNPC>()) {
                if (!IsChildNpcBase(npcOwner)) {
                    outOwnerBaseToBed.emplace_back(npcOwner->GetFormID(), bedFormId);
                }
                return;
            }
            if (auto* facOwner = ownerForm->As<RE::TESFaction>()) {
                for (RE::TESNPC* residentBase : adultResidents) {
                    if (IsNpcBaseInFaction(residentBase, facOwner)) {
                        outOwnerBaseToBed.emplace_back(residentBase->GetFormID(), bedFormId);
                    }
                }
            }
        }

        std::string GetFormDisplayName(const RE::TESForm* form) {
            if (!form) return {};
            if (const auto* refr = form->As<RE::TESObjectREFR>(); refr && !refr->IsDeleted()) {
                if (const char* n = const_cast<RE::TESObjectREFR*>(refr)->GetDisplayFullName();
                    n && n[0] != '\0' && std::strcmp(n, "None") != 0) {
                    return n;
                }
            }
            if (const auto* full = form->As<RE::TESFullName>()) {
                const char* n = full->GetFullName();
                if (n && n[0] != '\0') {
                    return n;
                }
            }
            return Utils::GetFormEditorID(form);
        }

        bool IsHoldingCell(const RE::TESObjectCELL* cell) {
            if (!cell) return false;
            const std::string cellEdid = Foundation::StringUtils::ToLowerStd(Utils::GetFormEditorID(cell));
            const char* rawName = cell->GetName();
            const std::string cellName = (rawName && rawName[0] != '\0')
                ? Foundation::StringUtils::ToLowerStd(rawName)
                : std::string{};
            return Domain::Agency::IsHoldingOrDevCell(cellEdid, cellName);
        }

        std::string GetFormNameForLog(const RE::TESForm* form) {
            if (!form) return "(null)";
            if (auto name = GetFormDisplayName(form); !name.empty()) {
                return name;
            }
            return std::to_string(form->GetFormID());
        }

        std::string FormatFormID(RE::FormID formID) {
            return fmt::format("0x{:08X}", formID);
        }

        std::string FormatFormIDList(const std::vector<RE::FormID>& formIDs) {
            std::ostringstream ss;
            for (std::size_t i = 0; i < formIDs.size(); ++i) {
                if (i) ss << ", ";
                ss << FormatFormID(formIDs[i]);
            }
            return ss.str();
        }
    }  // namespace

    SpatialWorldIndex& SpatialWorldIndex::GetSingleton() {
        static SpatialWorldIndex instance;
        return instance;
    }

    bool SpatialWorldIndex::MatchesExclusionRule(
        std::string_view value,
        const std::unordered_set<std::string>& exactSet,
        const std::vector<std::string>& patterns) {
        if (value.empty()) return false;
        if (exactSet.contains(std::string(value))) {
            return true;
        }
        for (const auto& pattern : patterns) {
            if (Foundation::StringUtils::MatchesPattern(value, pattern)) {
                return true;
            }
        }
        return false;
    }

    bool SpatialWorldIndex::IsExcludedName(std::string_view lowerName) const {
        return MatchesExclusionRule(lowerName, m_excludeExactNames, m_excludeNamePatterns);
    }

    std::string SpatialWorldIndex::GetEditorIDExclusionReason(std::string_view lowerEdid) const {
        if (lowerEdid.empty()) return "";
        if (const auto builtin = Domain::Agency::GetBuiltinExcludedEditorIdReason(lowerEdid); !builtin.empty()) {
            return std::string(builtin);
        }
        if (m_excludeExactEditorIDs.contains(std::string(lowerEdid))) return "INI_ExcludeExactEditorID";
        for (const auto& pattern : m_excludeEditorIDPatterns) {
            if (Foundation::StringUtils::MatchesPattern(lowerEdid, pattern)) {
                return "INI_ExcludeEditorIDPattern";
            }
        }
        return "";
    }

    bool SpatialWorldIndex::IsExcludedEditorID(std::string_view lowerEdid) const {
        return !GetEditorIDExclusionReason(lowerEdid).empty();
    }

    bool SpatialWorldIndex::IsExcludedOriginPlugin(RE::TESForm* form) const {
        if (!form || (m_excludeExactPlugins.empty() && m_excludePluginPatterns.empty())) return false;
        const auto* file = form->GetFile(0);
        if (!file || !file->fileName || *file->fileName == '\0') return false;
        const std::string fileNameLower = Foundation::StringUtils::ToLowerStd(file->fileName);
        return MatchesExclusionRule(fileNameLower, m_excludeExactPlugins, m_excludePluginPatterns);
    }

    bool SpatialWorldIndex::IsValidNPCCandidate(
        RE::TESNPC* base,
        RE::TESObjectREFR* refr,
        std::string* outReason) const {
        auto setReason = [&](std::string_view r) {
            if (outReason) *outReason = std::string(r);
        };

        if (!base) {
            setReason("NullBase");
            return false;
        }

        const RE::FormID baseID = base->GetFormID();
        const RE::FormID refID = refr ? refr->GetFormID() : 0;

        if (baseID == 0 || baseID == kPlayerBaseID || baseID == kPlayerRefID) {
            setReason("PlayerOrNullFormID");
            return false;
        }

        const bool isAdoptableChild = IsAdoptableChildCandidate(base, refr);

        if (refID != 0 && (refID == kPlayerRefID || refID == kPlayerBaseID ||
                           ((refID >> 24) == 0xFF && (IsSyntheticChildID(refID) || !isAdoptableChild)))) {
            setReason("PlayerOrDynamicRefID");
            return false;
        }

        if (refr) {
            if (refr->IsDeleted()) {
                setReason("DeletedReference");
                return false;
            }
            if (auto* actor = refr->As<RE::Actor>(); actor && actor->IsDead()) {
                setReason("DeadActor");
                return false;
            }
            if (refr->extraList.HasType(RE::ExtraDataType::kLeveledCreature)) {
                setReason("LeveledSpawn");
                return false;
            }
            if (auto* baseObj = refr->GetBaseObject(); baseObj && baseObj->GetFormType() == RE::FormType::LeveledNPC) {
                setReason("LeveledPlacedReference");
                return false;
            }
        }

        const bool isExplicitlyExcluded =
            m_iniExcludeForms.contains(baseID) || (refID != 0 && m_iniExcludeForms.contains(refID));
        if (isExplicitlyExcluded) {
            setReason("INI_ExcludeFormID");
            return false;
        }

        if (!IsHumanoidActor(base)) {
            setReason("NonHumanoid");
            return false;
        }

        const char* nameStr = base->GetFullName();
        if (!nameStr || nameStr[0] == '\0' || std::strcmp(nameStr, "None") == 0) {
            nameStr = base->GetName();
        }
        if (!nameStr || nameStr[0] == '\0' || std::strcmp(nameStr, "None") == 0) {
            setReason("NoName");
            return false;
        }

        const bool isExplicitlyIncluded =
            m_iniIncludeForms.contains(baseID) || (refID != 0 && m_iniIncludeForms.contains(refID));
        if (isExplicitlyIncluded) {
            return true;
        }

        if (base->IsGhost()) {
            setReason("Ghost");
            return false;
        }
        if (base->IsPreset()) {
            setReason("ChargenPreset");
            return false;
        }
        if (base->IsSummonable()) {
            setReason("Summonable");
            return false;
        }
        if (const auto aggr = base->GetAggressionLevel();
            aggr == RE::ACTOR_AGGRESSION::kVeryAggressive || aggr == RE::ACTOR_AGGRESSION::kFrenzied) {
            setReason("VeryAggressiveOrFrenzied");
            return false;
        }
        {
            RE::TESRace* race = base->GetRace();
            const Domain::Agency::NpcRaceCandidateInput raceIn{
                .raceFormId = race ? race->GetFormID() : 0u,
                .isMannequin = Utils::IsMannequin(base),
                .hasNonHumanoidActorType = HasNonHumanoidActorTypeKeyword(base, race),
                .allowsPcDialogue = !race || race->data.flags.any(RE::RACE_DATA::Flag::kAllowPCDialogue),
            };
            if (const auto raceReason = Domain::Agency::GetBuiltinExcludedRaceReason(raceIn);
                !raceReason.empty()) {
                setReason(raceReason);
                return false;
            }
        }
        if (const auto* voice = base->GetVoiceType();
            voice && Domain::Agency::IsVanillaDaedricVoiceType(voice->GetFormID())) {
            setReason("DaedricVoiceType");
            return false;
        }

        const std::string nameLower = Foundation::StringUtils::ToLowerStd(nameStr);
        if (IsExcludedName(nameLower)) {
            const std::string reason =
                m_excludeExactNames.contains(nameLower) ? "INI_ExcludeExactName" : "INI_ExcludeNamePattern";
            setReason(reason);
            return false;
        }
        if (const auto builtinNameReason = Domain::Agency::GetBuiltinExcludedNameReason(nameLower);
            !builtinNameReason.empty()) {
            setReason(builtinNameReason);
            return false;
        }

        const std::string bEdidStr = Utils::GetFormEditorID(base);
        if (!bEdidStr.empty()) {
            const std::string bEdidReason = GetEditorIDExclusionReason(Foundation::StringUtils::ToLowerStd(bEdidStr));
            if (!bEdidReason.empty()) {
                setReason(bEdidReason);
                return false;
            }
        }

        if (refr) {
            const std::string rEdidStr = Utils::GetFormEditorID(refr);
            if (!rEdidStr.empty()) {
                const std::string rEdidReason = GetEditorIDExclusionReason(Foundation::StringUtils::ToLowerStd(rEdidStr));
                if (!rEdidReason.empty()) {
                    setReason(rEdidReason);
                    return false;
                }
            }
            if (IsHoldingCell(refr->GetParentCell())) {
                setReason("HoldingOrDevCell");
                return false;
            }
        }

        if (IsExcludedOriginPlugin(base)) {
            const auto* file = base->GetFile(0);
            const std::string pluginName = (file && file->fileName) ? file->fileName : "Plugin";
            setReason("INI_ExcludePlugin(" + pluginName + ")");
            return false;
        }
        if (refr && IsExcludedOriginPlugin(refr)) {
            const auto* file = refr->GetFile(0);
            const std::string pluginName = (file && file->fileName) ? file->fileName : "Plugin";
            setReason("INI_ExcludePlugin(" + pluginName + ")");
            return false;
        }

        if (base->IsUnique() || isAdoptableChild) {
            return true;
        }

        setReason((refr && refr->IsPersistent()) ? "NonUniquePersistent" : "NonUniqueNonPersistent");
        return false;
    }

    bool SpatialWorldIndex::IsValidAdultBaseCandidate(RE::TESNPC* base) const {
        if (!base || base->IsDeleted() || IsEffectiveChild(base)) {
            return false;
        }
        std::shared_lock lock(m_mutex);
        return IsValidNPCCandidate(base, nullptr);
    }

    void SpatialWorldIndex::LoadOverridesLocked() {
        const std::string iniPath = "Data/SKSE/Plugins/MARAS/npc_index_overrides.ini";
        std::ifstream file(iniPath);
        if (!file.is_open()) {
            MARAS_LOG_INFO("SpatialWorldIndex: No overrides INI found at '{}'", iniPath);
            m_excludeExactNames.clear();
            m_excludeNamePatterns.clear();
            m_excludeExactEditorIDs.clear();
            m_excludeEditorIDPatterns.clear();
            m_excludeExactPlugins.clear();
            m_excludePluginPatterns.clear();
            m_iniIncludeForms.clear();
            m_iniExcludeForms.clear();
            return;
        }

        std::unordered_set<std::string> excludeExactNames;
        std::vector<std::string> excludeNamePatterns;
        std::unordered_set<std::string> excludeExactEditorIDs;
        std::vector<std::string> excludeEditorIDPatterns;
        std::unordered_set<std::string> excludeExactPlugins;
        std::vector<std::string> excludePluginPatterns;
        std::unordered_set<RE::FormID> iniIncludeForms;
        std::unordered_set<RE::FormID> iniExcludeForms;

        std::string currentSection;
        std::string line;

        while (std::getline(file, line)) {
            std::string trimmed = Foundation::StringUtils::TrimStd(line);
            if (trimmed.empty() || trimmed[0] == ';' || trimmed[0] == '#') {
                continue;
            }

            if (trimmed.front() == '[' && trimmed.back() == ']') {
                currentSection = Foundation::StringUtils::ToLowerStd(trimmed.substr(1, trimmed.length() - 2));
                if (currentSection != "include" && currentSection != "exclude" &&
                    currentSection != "excludenames" && currentSection != "excludeeditorids" &&
                    currentSection != "excludeplugins") {
                    MARAS_LOG_WARN("SpatialWorldIndex: Unrecognized section [{}] in overrides INI", currentSection);
                }
                continue;
            }

            const auto commentPos = trimmed.find_first_of(";#");
            if (commentPos != std::string::npos) {
                trimmed = Foundation::StringUtils::TrimStd(trimmed.substr(0, commentPos));
                if (trimmed.empty()) continue;
            }

            if (trimmed.length() >= 2 &&
                ((trimmed.front() == '"' && trimmed.back() == '"') ||
                 (trimmed.front() == '\'' && trimmed.back() == '\''))) {
                trimmed = trimmed.substr(1, trimmed.length() - 2);
            }

            if (currentSection == "excludenames") {
                const std::string lowerStr = Foundation::StringUtils::ToLowerStd(trimmed);
                if (lowerStr.find('*') != std::string::npos || lowerStr.find('?') != std::string::npos) {
                    excludeNamePatterns.push_back(lowerStr);
                } else {
                    excludeExactNames.insert(lowerStr);
                }
                continue;
            }

            if (currentSection == "excludeeditorids") {
                const std::string lowerStr = Foundation::StringUtils::ToLowerStd(trimmed);
                if (lowerStr.find('*') != std::string::npos || lowerStr.find('?') != std::string::npos) {
                    excludeEditorIDPatterns.push_back(lowerStr);
                } else {
                    excludeExactEditorIDs.insert(lowerStr);
                }
                continue;
            }

            if (currentSection == "excludeplugins") {
                const std::string lowerStr = Foundation::StringUtils::ToLowerStd(trimmed);
                if (lowerStr.find('*') != std::string::npos || lowerStr.find('?') != std::string::npos) {
                    excludePluginPatterns.push_back(lowerStr);
                } else {
                    excludeExactPlugins.insert(lowerStr);
                    if (!lowerStr.ends_with(".esp") && !lowerStr.ends_with(".esm") && !lowerStr.ends_with(".esl")) {
                        excludeExactPlugins.insert(lowerStr + ".esp");
                        excludeExactPlugins.insert(lowerStr + ".esm");
                        excludeExactPlugins.insert(lowerStr + ".esl");
                    }
                }
                continue;
            }

            RE::FormID resolvedFormID = 0;

            if (trimmed.starts_with("__formData|")) {
                if (const auto opt = Utils::ParseAndResolveFormKey(trimmed)) {
                    resolvedFormID = *opt;
                }
            } else if (trimmed.find('|') != std::string::npos) {
                const auto pipePos = trimmed.find('|');
                const std::string pluginName = trimmed.substr(0, pipePos);
                const std::string hexID = trimmed.substr(pipePos + 1);
                if (const auto optHex = Utils::HexStringToFormID(hexID)) {
                    if (auto* form = Utils::LookupForm<RE::TESForm>(*optHex, pluginName, "SpatialWorldIndex")) {
                        resolvedFormID = form->GetFormID();
                    }
                }
            } else if (trimmed.starts_with("0x") || trimmed.starts_with("0X")) {
                if (const auto opt = Utils::HexStringToFormID(trimmed)) {
                    resolvedFormID = *opt;
                }
            } else {
                if (auto* form = RE::TESForm::LookupByEditorID(trimmed)) {
                    resolvedFormID = form->GetFormID();
                }
            }

            if (resolvedFormID != 0) {
                if (currentSection == "include") {
                    iniIncludeForms.insert(resolvedFormID);
                    MARAS_LOG_DEBUG("SpatialWorldIndex: INI include rule added for FormID 0x{:08X}", resolvedFormID);
                } else if (currentSection == "exclude") {
                    iniExcludeForms.insert(resolvedFormID);
                    MARAS_LOG_DEBUG("SpatialWorldIndex: INI exclude rule added for FormID 0x{:08X}", resolvedFormID);
                }
            } else {
                MARAS_LOG_WARN("SpatialWorldIndex: Failed to resolve INI entry '{}' in section [{}]",
                               trimmed, currentSection);
            }
        }

        m_excludeExactNames = std::move(excludeExactNames);
        m_excludeNamePatterns = std::move(excludeNamePatterns);
        m_excludeExactEditorIDs = std::move(excludeExactEditorIDs);
        m_excludeEditorIDPatterns = std::move(excludeEditorIDPatterns);
        m_excludeExactPlugins = std::move(excludeExactPlugins);
        m_excludePluginPatterns = std::move(excludePluginPatterns);
        m_iniIncludeForms = std::move(iniIncludeForms);
        m_iniExcludeForms = std::move(iniExcludeForms);

        MARAS_LOG_INFO("SpatialWorldIndex: Loaded INI overrides: {} includes, {} excludes, {} exact name filters, {} name patterns, {} exact editorID filters, {} editorID patterns",
                       m_iniIncludeForms.size(), m_iniExcludeForms.size(), m_excludeExactNames.size(),
                       m_excludeNamePatterns.size(), m_excludeExactEditorIDs.size(), m_excludeEditorIDPatterns.size());
    }

    void SpatialWorldIndex::ClearNpcIndexLocked() {
        m_entriesByRef.clear();
        m_baseToRefMap.clear();
        m_nameToRefMap.clear();
        m_loadedActors.clear();
        m_allNames.clear();
        m_runtimeNameOverrides.clear();
        m_dynamicRuntimeRefs.clear();
        m_excludeExactNames.clear();
        m_excludeNamePatterns.clear();
        m_excludeExactEditorIDs.clear();
        m_excludeEditorIDPatterns.clear();
        m_excludeExactPlugins.clear();
        m_excludePluginPatterns.clear();
        m_iniIncludeForms.clear();
        m_iniExcludeForms.clear();
        m_indexBuilt.store(false, std::memory_order_release);
    }

    void SpatialWorldIndex::BuildIndex() {
        BuildNpcIndex();
        std::unique_lock lock(m_mutex);
        BuildHomeCellIndexLocked();
        BuildInnDestinationIndexLocked();
    }

    void SpatialWorldIndex::BuildNpcIndex() {
        bool shouldDumpReport = false;
        if (const auto worldSnap = State::WorldStore::GetSingleton().Snapshot(); worldSnap && worldSnap->settings) {
            shouldDumpReport = (worldSnap->settings->logLevel <= 1);
        }

        std::vector<UniqueNPCInfo> uniqueBaseNPCs;
        std::vector<UpgradedRefInfo> upgradedUniqueRefs;
        std::vector<ExcludedNPCInfo> excludedUnique;
        std::vector<ExcludedNPCInfo> excludedNonUnique;

        {
            std::unique_lock lock(m_mutex);

            const auto startTime = std::chrono::steady_clock::now();
            const char* edidProvider = Utils::HasNativeEditorIdFix()
                ? "NativeEditorIDFix"
                : (Utils::HasPo3TweaksEditorIdCache() ? "po3_Tweaks fallback" : "none (native-only)");
            MARAS_LOG_INFO("SpatialWorldIndex: Building centralized NPC index (EditorID provider: {})...",
                           edidProvider);

            m_entriesByRef.clear();
            m_baseToRefMap.clear();
            m_nameToRefMap.clear();
            m_loadedActors.clear();
            m_allNames.clear();
            m_runtimeNameOverrides.clear();
            m_dynamicRuntimeRefs.clear();

            LoadOverridesLocked();

            auto* dataHandler = RE::TESDataHandler::GetSingleton();
            if (!dataHandler) {
                MARAS_LOG_ERROR("SpatialWorldIndex: TESDataHandler is null, aborting NPC index build");
                return;
            }

            const auto& npcArray = dataHandler->GetFormArray<RE::TESNPC>();
            for (auto* npc : npcArray) {
                if (!npc) continue;

                const RE::FormID baseID = npc->GetFormID();
                const std::string edidStr = Utils::GetFormEditorID(npc);
                const char* nameStr = npc->GetFullName();
                if (!nameStr || nameStr[0] == '\0' || std::strcmp(nameStr, "None") == 0) {
                    nameStr = npc->GetName();
                }
                const std::string nameDisplay =
                    (nameStr && nameStr[0] != '\0' && std::strcmp(nameStr, "None") != 0) ? nameStr : "(No Name)";
                const bool isChild = IsEffectiveChild(npc);
                const bool isUnique = npc->IsUnique();

                std::string reason;
                if (!IsValidNPCCandidate(npc, nullptr, shouldDumpReport ? &reason : nullptr)) {
                    if (shouldDumpReport) {
                        if (isUnique) {
                            excludedUnique.push_back({ nameDisplay, edidStr, baseID, reason, isChild });
                        } else {
                            excludedNonUnique.push_back({ nameDisplay, edidStr, baseID, reason, isChild });
                        }
                    }
                    continue;
                }

                const std::string nameLower = Foundation::StringUtils::ToLowerStd(nameDisplay);
                const std::string raceName =
                    (npc->race && npc->race->GetFullName()) ? npc->race->GetFullName() : kDefaultRaceName;

                NPCEntry entry;
                entry.baseFormID = baseID;
                entry.refFormID = baseID;  // Will be upgraded to placed RefID below
                entry.editorID = edidStr;
                entry.nameDisplay = nameDisplay;
                entry.staticNameDisplay = nameDisplay;
                entry.nameLower = nameLower;
                entry.isChild = isChild;
                entry.isUnique = isUnique;
                entry.sex = static_cast<std::uint8_t>(npc->GetSex());
                entry.raceName = raceName;
                entry.crimeFactionID = npc->crimeFaction ? npc->crimeFaction->GetFormID() : 0;

                const auto* originFile = npc->GetFile(0);
                entry.pluginName = (originFile && originFile->fileName) ? originFile->fileName : "";

                m_entriesByRef[baseID] = entry;
                m_baseToRefMap[baseID] = baseID;
                if (shouldDumpReport) {
                    uniqueBaseNPCs.push_back({
                        entry.nameDisplay,
                        entry.editorID,
                        baseID,
                        entry.raceName,
                        entry.sex == 1 ? "Female" : "Male",
                        entry.isChild
                    });
                }
            }

            MARAS_LOG_INFO("SpatialWorldIndex: Phase 1 complete: {} unique/included base forms indexed",
                           m_entriesByRef.size());

            int persistentResolvedCount = 0;
            auto resolveBaseFormIDs = [&](RE::TESObjectCELL* cell) {
                if (!cell || IsHoldingCell(cell)) return;
                cell->ForEachReference([&](RE::TESObjectREFR* ref) -> RE::BSContainer::ForEachResult {
                    if (!ref) return RE::BSContainer::ForEachResult::kContinue;

                    RE::TESNPC* base = nullptr;
                    if (auto* actor = ref->As<RE::Actor>()) {
                        base = actor->GetActorBase();
                    } else if (auto* baseObj = ref->GetBaseObject()) {
                        base = baseObj->As<RE::TESNPC>();
                    }
                    if (!base) return RE::BSContainer::ForEachResult::kContinue;

                    const RE::FormID baseID = base->GetFormID();
                    const RE::FormID refID = ref->GetFormID();

                    if (!IsValidNPCCandidate(base, ref)) {
                        return RE::BSContainer::ForEachResult::kContinue;
                    }

                    const bool refDisabled = ref->IsDisabled();
                    auto it = m_entriesByRef.find(baseID);
                    if (it != m_entriesByRef.end()) {
                        bool shouldUpgrade = false;
                        if (it->second.refFormID == baseID) {
                            shouldUpgrade = true;
                        } else {
                            auto* prevRefr = RE::TESForm::LookupByID<RE::TESObjectREFR>(it->second.refFormID);
                            const bool prevDisabled = prevRefr ? prevRefr->IsDisabled() : it->second.isInitiallyDisabled;
                            if (prevDisabled && !refDisabled) {
                                shouldUpgrade = true;
                            } else if (prevDisabled == refDisabled && ref->IsPersistent() &&
                                       (!prevRefr || !prevRefr->IsPersistent())) {
                                shouldUpgrade = true;
                            }
                        }

                        if (shouldUpgrade) {
                            it->second.refFormID = refID;
                            it->second.isInitiallyDisabled = refDisabled;
                            it->second.placementCellID = cell->GetFormID();
                            RE::BGSLocation* loc = ref->GetEditorLocation();
                            if (!loc) loc = cell->GetLocation();
                            if (loc) it->second.editorLocationID = loc->GetFormID();
                            m_baseToRefMap[baseID] = refID;
                            ++persistentResolvedCount;
                            if (shouldDumpReport) {
                                const char* cellName = cell->GetName();
                                upgradedUniqueRefs.push_back({
                                    it->second.nameDisplay,
                                    it->second.editorID,
                                    baseID,
                                    refID,
                                    (cellName && cellName[0]) ? cellName : "Interior / Worldspace Persistent"
                                });
                            }
                        }
                    } else {
                        const char* nameStr = base->GetFullName();
                        if (!nameStr || nameStr[0] == '\0' || std::strcmp(nameStr, "None") == 0) {
                            nameStr = base->GetName();
                        }
                        const std::string nameDisplay =
                            (nameStr && nameStr[0] != '\0' && std::strcmp(nameStr, "None") != 0) ? nameStr : "(No Name)";
                        const std::string nameLower = Foundation::StringUtils::ToLowerStd(nameDisplay);
                        const std::string edidStr = Utils::GetFormEditorID(base);
                        const bool isChild = IsEffectiveChild(base);
                        const std::string raceName =
                            (base->race && base->race->GetFullName()) ? base->race->GetFullName() : kDefaultRaceName;

                        NPCEntry entry;
                        entry.baseFormID = baseID;
                        entry.refFormID = refID;
                        entry.editorID = edidStr;
                        entry.nameDisplay = nameDisplay;
                        entry.staticNameDisplay = nameDisplay;
                        entry.nameLower = nameLower;
                        entry.isChild = isChild;
                        entry.isUnique = base->IsUnique();
                        entry.isInitiallyDisabled = refDisabled;
                        entry.placementCellID = cell->GetFormID();
                        RE::BGSLocation* loc = ref->GetEditorLocation();
                        if (!loc) loc = cell->GetLocation();
                        entry.editorLocationID = loc ? loc->GetFormID() : 0;
                        entry.crimeFactionID = base->crimeFaction ? base->crimeFaction->GetFormID() : 0;
                        entry.sex = static_cast<std::uint8_t>(base->GetSex());
                        entry.raceName = raceName;

                        const auto* originFile = base->GetFile(0);
                        entry.pluginName = (originFile && originFile->fileName) ? originFile->fileName : "";

                        m_entriesByRef[baseID] = entry;
                        m_baseToRefMap[baseID] = refID;
                        ++persistentResolvedCount;
                        if (shouldDumpReport) {
                            const char* cellName = cell->GetName();
                            upgradedUniqueRefs.push_back({
                                entry.nameDisplay,
                                entry.editorID,
                                baseID,
                                refID,
                                (cellName && cellName[0]) ? cellName : "Interior / Worldspace Persistent (Non-Unique)"
                            });
                        }
                    }

                    return RE::BSContainer::ForEachResult::kContinue;
                });
            };

            const auto& worldspaces = dataHandler->GetFormArray<RE::TESWorldSpace>();
            for (auto* worldspace : worldspaces) {
                if (!worldspace || !worldspace->persistentCell) continue;
                resolveBaseFormIDs(worldspace->persistentCell);
            }

            for (auto* cell : dataHandler->interiorCells) {
                if (!cell) continue;
                resolveBaseFormIDs(cell);
            }

            MARAS_LOG_INFO("SpatialWorldIndex: Phase 1.5 & 1.6 complete: {} base FormIDs upgraded to placed references",
                           persistentResolvedCount);

            std::unordered_map<RE::FormID, NPCEntry> finalEntriesByRef;
            std::unordered_map<RE::FormID, RE::FormID> finalBaseToRefMap;
            finalEntriesByRef.reserve(m_entriesByRef.size());
            finalBaseToRefMap.reserve(m_entriesByRef.size());
            m_nameToRefMap.reserve(m_entriesByRef.size());
            m_allNames.reserve(m_entriesByRef.size());

            std::unordered_set<std::string> uniqueNames;
            for (const auto& [origKey, entry] : m_entriesByRef) {
                (void)origKey;
                if (entry.refFormID == 0 || entry.refFormID == entry.baseFormID) {
                    auto* form = RE::TESForm::LookupByID(entry.refFormID);
                    if (!form ||
                        (form->GetFormType() != RE::FormType::ActorCharacter &&
                         form->GetFormType() != RE::FormType::Reference)) {
                        continue;
                    }
                }

                const RE::FormID primaryKey = entry.refFormID;
                finalEntriesByRef[primaryKey] = entry;
                if (entry.baseFormID != 0) {
                    finalBaseToRefMap[entry.baseFormID] = primaryKey;
                }
                m_nameToRefMap[entry.nameLower].push_back(primaryKey);
                if (uniqueNames.insert(entry.nameLower).second) {
                    m_allNames.push_back(entry.nameLower);
                }
            }

            m_entriesByRef = std::move(finalEntriesByRef);
            m_baseToRefMap = std::move(finalBaseToRefMap);

            ProcessUtils::ForEachLoadedActor([this](RE::Actor* actor) {
                IndexLoadedActorLocked(actor);
                return false;
            });

            m_indexBuilt.store(true, std::memory_order_release);
            const std::size_t childCount = GetChildCountLocked();
            const std::size_t adultCount = m_entriesByRef.size() >= childCount ? (m_entriesByRef.size() - childCount) : 0;
            const auto endTime = std::chrono::steady_clock::now();
            const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime).count();
            MARAS_LOG_INFO("SpatialWorldIndex: NPC build complete in {} ms — {} total indexed NPCs ({} children, {} adults, {} currently loaded)",
                           elapsedMs, m_entriesByRef.size(), childCount, adultCount, m_loadedActors.size());
        }

        // Write promotions report outside m_mutex so readers/writers are never blocked on file I/O.
        if (shouldDumpReport) {
            NPCIndexReportWriter::WriteReport(
                std::move(uniqueBaseNPCs),
                std::move(upgradedUniqueRefs),
                std::move(excludedUnique),
                std::move(excludedNonUnique));
        }
    }

    void SpatialWorldIndex::BuildHomeCellIndex() {
        std::unique_lock lock(m_mutex);
        BuildHomeCellIndexLocked();
    }

    void SpatialWorldIndex::BuildHomeCellIndexLocked() {
        m_homeCells.clear();
        m_actorsWithHome.clear();
        m_bedsWithOwners.clear();

        const auto start = std::chrono::high_resolution_clock::now();

        auto* dataHandler = RE::TESDataHandler::GetSingleton();
        if (!dataHandler) {
            MARAS_LOG_WARN("SpatialWorldIndex: TESDataHandler not available for HomeCellIndex");
            return;
        }

        const auto* kwDwelling = RE::TESForm::LookupByID<RE::BGSKeyword>(kKeywordDwelling);
        const auto* kwHouse = RE::TESForm::LookupByID<RE::BGSKeyword>(kKeywordHouse);

        std::size_t scanned = 0;

        for (auto* cell : dataHandler->interiorCells) {
            if (!cell) continue;

            auto* location = cell->GetLocation();
            if (!IsHomeLocation(location, kwDwelling, kwHouse)) continue;

            HomeCellData hdata;
            if (!ScanHomeCellLocked(cell, hdata)) continue;

            m_homeCells[cell->GetFormID()] = std::move(hdata);
            ++scanned;
        }

        const auto end = std::chrono::high_resolution_clock::now();
        const auto dur = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
        MARAS_LOG_INFO("SpatialWorldIndex: built home cell index for {} cells in {} ms", scanned, dur);
    }

    bool SpatialWorldIndex::ScanHomeCellLocked(RE::TESObjectCELL* cell, HomeCellData& outData) {
        if (!cell) return false;
        const RE::FormID cellId = cell->GetFormID();

        bool hasPersistentActor = false;
        static RE::BGSLocationRefType* kLocationCenterLCRT =
            RE::TESForm::LookupByID<RE::BGSLocationRefType>(kLocationCenterMarker);

        bool foundCenterMarker = false;
        std::vector<RE::TESObjectREFR*> candidateBeds;
        std::vector<RE::TESNPC*> adultResidents;

        cell->ForEachReference([&](RE::TESObjectREFR* ref) {
            if (!ref || ref->IsDeleted() || ref->IsDisabled()) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            auto* base = ref->GetBaseObject();
            if (!base) return RE::BSContainer::ForEachResult::kContinue;

            if (base->formType == RE::FormType::Door) {
                if (IsShareableHouseDoor(*ref)) {
                    outData.doors.push_back(ref->GetFormID());
                }
            }

            if (base->formType == RE::FormType::Furniture) {
                if (auto* furn = base->As<RE::TESFurniture>(); furn && IsBed(furn)) {
                    candidateBeds.push_back(ref);
                }
            }

            if (auto* lrt = ref->extraList.GetByType<RE::ExtraLocationRefType>()) {
                if (lrt->locRefType == kLocationCenterLCRT) {
                    outData.centerMarker = ref->GetFormID();
                    foundCenterMarker = true;
                }
            }

            if (!foundCenterMarker && !outData.centerMarker) {
                outData.centerMarker = ref->GetFormID();
            }

            if (ref->IsPersistent() && base->formType == RE::FormType::NPC) {
                hasPersistentActor = true;
                ProcessActorHomeLocked(ref->GetFormID(), cellId);
                AppendUniqueNpcBase(adultResidents, base->As<RE::TESNPC>());
            }

            return RE::BSContainer::ForEachResult::kContinue;
        });

        if (hasPersistentActor) {
            RE::TESForm* cellOwner = cell->GetOwner();
            const auto* playerFaction = FormCache::GetSingleton().GetPlayerFaction();
            std::vector<std::pair<RE::FormID, RE::FormID>> ownerBaseToBed;
            for (auto* bedRef : candidateBeds) {
                RE::TESForm* ownerForm = bedRef->extraList.GetOwner();
                if (!ownerForm) {
                    ownerForm = cellOwner;
                }
                CollectBedOwnerBaseIds(
                    bedRef->GetFormID(),
                    ownerForm,
                    adultResidents,
                    playerFaction,
                    ownerBaseToBed);
            }
            for (const auto& [ownerBaseId, bedFormId] : ownerBaseToBed) {
                AddUniqueBedOwnerLocked(ownerBaseId, bedFormId);
            }
            if (!outData.centerMarker) {
                MARAS_LOG_WARN("SpatialWorldIndex: Cell {:08X} '{}' has persistent actors but NO center marker found",
                               cellId, GetFormNameForLog(cell));
            }
        }

        return hasPersistentActor;
    }

    void SpatialWorldIndex::AddUniqueBedOwnerLocked(RE::FormID ownerBaseFormId, RE::FormID bedFormId) {
        if (ownerBaseFormId == 0 || bedFormId == 0) return;
        auto& beds = m_bedsWithOwners[ownerBaseFormId];
        if (std::find(beds.begin(), beds.end(), bedFormId) == beds.end()) {
            beds.push_back(bedFormId);
        }
    }

    void SpatialWorldIndex::ProcessActorHomeLocked(RE::FormID actorFormId, RE::FormID cellId) {
        if (!m_actorsWithHome.contains(actorFormId)) {
            ActorHomeData adata;
            adata.homeCell = cellId;
            m_actorsWithHome.emplace(actorFormId, std::move(adata));
        }
    }

    void SpatialWorldIndex::BuildInnDestinationIndex() {
        std::unique_lock lock(m_mutex);
        BuildInnDestinationIndexLocked();
    }

    void SpatialWorldIndex::BuildInnDestinationIndexLocked() {
        m_innDestinations.clear();

        auto* dataHandler = RE::TESDataHandler::GetSingleton();
        if (!dataHandler) {
            MARAS_LOG_WARN("SpatialWorldIndex: TESDataHandler unavailable during BuildInnDestinationIndex");
            return;
        }

        auto& fc = FormCache::GetSingleton();
        auto* kwInn = fc.GetLocTypeInnKeyword();
        if (!kwInn) {
            MARAS_LOG_WARN("SpatialWorldIndex: LocTypeInn keyword unavailable");
            return;
        }

        auto* kwPlayerHouse = fc.GetLocTypePlayerHouseKeyword();
        auto* kwHomestead = fc.GetBYOHLocTypeHomesteadKeyword();
        auto* kwDungeon = fc.GetLocTypeDungeonKeyword();
        auto* centerLCRT = fc.GetLocationCenterMarkerRefType();
        auto* xMarkerStatic = fc.GetXMarkerStatic();

        std::vector<Domain::Household::InnDestinationCellCandidate> rawCandidates;

        for (auto* cell : dataHandler->interiorCells) {
            if (!cell || cell->IsDeleted() || !cell->IsInteriorCell()) continue;

            auto* location = cell->GetLocation();
            if (!location || !location->HasKeyword(kwInn)) continue;

            const RE::FormID locID = location->GetFormID();
            if (locID == 0) continue;

            RE::FormID centerMarkerID = 0;
            if (centerLCRT) {
                for (const auto& special : location->specialRefs) {
                    if (special.type == centerLCRT && special.refData.refID != 0) {
                        if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(special.refData.refID);
                            ref && !ref->IsDeleted() && !ref->IsDisabled() && ref->GetParentCell() == cell) {
                            centerMarkerID = ref->GetFormID();
                            break;
                        }
                    }
                }
            }

            RE::FormID xMarkerFallbackID = 0;
            RE::FormID anyPersistentFallbackID = 0;

            if (centerMarkerID == 0) {
                cell->ForEachReference([&](RE::TESObjectREFR* ref) {
                    if (!ref || ref->IsDisabled() || ref->IsDeleted()) {
                        return RE::BSContainer::ForEachResult::kContinue;
                    }
                    if (centerLCRT) {
                        if (auto* lrt = ref->extraList.GetByType<RE::ExtraLocationRefType>()) {
                            if (lrt->locRefType == centerLCRT) {
                                centerMarkerID = ref->GetFormID();
                                return RE::BSContainer::ForEachResult::kStop;
                            }
                        }
                    }
                    if (ref->IsPersistent()) {
                        if (xMarkerFallbackID == 0 && xMarkerStatic && ref->GetBaseObject() == xMarkerStatic) {
                            xMarkerFallbackID = ref->GetFormID();
                        }
                        if (anyPersistentFallbackID == 0) {
                            anyPersistentFallbackID = ref->GetFormID();
                        }
                    }
                    return RE::BSContainer::ForEachResult::kContinue;
                });
            }

            const RE::FormID chosenMarkerID =
                (centerMarkerID != 0) ? centerMarkerID
                                      : ((xMarkerFallbackID != 0) ? xMarkerFallbackID : anyPersistentFallbackID);
            if (chosenMarkerID == 0) continue;

            const std::string locName = GetFormDisplayName(location);
            const std::string cellName = GetFormDisplayName(cell);
            std::string innName = !locName.empty() ? locName : (!cellName.empty() ? cellName : std::string("Local Inn"));

            Domain::Household::InnDestinationCellCandidate cand{};
            cand.markerId = Domain::Household::RefId{ chosenMarkerID };
            cand.locationId = Domain::Household::LocationId{ locID };
            cand.cellId = Domain::Household::CellId{ cell->GetFormID() };
            cand.destinationName = std::move(innName);
            cand.isInteriorCell = cell->IsInteriorCell();
            cand.hasLocTypeInn = true;
            cand.isPlayerHouseOrHomestead =
                (kwPlayerHouse && location->HasKeyword(kwPlayerHouse)) ||
                (kwHomestead && location->HasKeyword(kwHomestead));
            cand.isDungeon = (kwDungeon && location->HasKeyword(kwDungeon));
            cand.isOffLimitsOrWarnToLeave =
                ((cell->GetFormFlags() & RE::TESObjectCELL::RecordFlags::kOffLimits) != 0) ||
                cell->cellFlags.all(RE::TESObjectCELL::Flag::kWarnToLeave);
            cand.isPublicArea = cell->cellFlags.all(RE::TESObjectCELL::Flag::kPublicArea);
            cand.isHoldingOrDevCell = IsHoldingCell(cell);
            cand.hasCenterMarker = (centerMarkerID != 0);
            cand.isFallbackMarkerXMarker = (centerMarkerID == 0 && xMarkerFallbackID != 0);
            cand.lowerLocationName = Foundation::StringUtils::ToLowerStd(locName);
            cand.lowerCellName = Foundation::StringUtils::ToLowerStd(cellName);
            cand.lowerLocationEdid = Foundation::StringUtils::ToLowerStd(Utils::GetFormEditorIDCStr(location));
            cand.lowerCellEdid = Foundation::StringUtils::ToLowerStd(Utils::GetFormEditorIDCStr(cell));
            rawCandidates.push_back(std::move(cand));
        }

        m_innDestinations = Domain::Household::SelectBestInnTravelDestinations(rawCandidates);

        MARAS_LOG_INFO("SpatialWorldIndex: Indexed {} Inn/Tavern destinations across Skyrim (from {} LocTypeInn interior cell(s))",
                       m_innDestinations.size(), rawCandidates.size());
    }

    bool SpatialWorldIndex::UpdateEntryDisplayNameLocked(
        NPCEntry& entry,
        std::string_view newDisplayName,
        std::string* outPreviousName) {
        if (newDisplayName.empty() || newDisplayName == "None") {
            return false;
        }
        if (entry.nameDisplay == newDisplayName) {
            return false;
        }

        if (outPreviousName) {
            *outPreviousName = entry.nameDisplay;
        }

        const std::string oldLower = entry.nameLower;
        std::string newLower = Foundation::StringUtils::ToLowerStd(newDisplayName);

        if (newLower != oldLower) {
            if (const auto oldIt = m_nameToRefMap.find(oldLower); oldIt != m_nameToRefMap.end()) {
                std::erase(oldIt->second, entry.refFormID);
                if (oldIt->second.empty()) {
                    m_nameToRefMap.erase(oldIt);
                    std::erase(m_allNames, oldLower);
                }
            }

            auto& newBucket = m_nameToRefMap[newLower];
            if (newBucket.empty()) {
                m_allNames.push_back(newLower);
            }
            if (std::find(newBucket.begin(), newBucket.end(), entry.refFormID) == newBucket.end()) {
                newBucket.push_back(entry.refFormID);
            }
        }

        entry.nameDisplay.assign(newDisplayName.data(), newDisplayName.size());
        entry.nameLower = std::move(newLower);

        if (!m_dynamicRuntimeRefs.contains(entry.refFormID) &&
            !entry.staticNameDisplay.empty() &&
            entry.nameDisplay != entry.staticNameDisplay) {
            m_runtimeNameOverrides.insert(entry.refFormID);
        } else {
            m_runtimeNameOverrides.erase(entry.refFormID);
        }
        return true;
    }

    void SpatialWorldIndex::EvictDynamicRuntimeEntriesLocked() {
        if (m_dynamicRuntimeRefs.empty()) {
            return;
        }
        const auto dynamicRefs = std::move(m_dynamicRuntimeRefs);
        m_dynamicRuntimeRefs.clear();
        for (const RE::FormID refID : dynamicRefs) {
            m_runtimeNameOverrides.erase(refID);
            const auto it = m_entriesByRef.find(refID);
            if (it == m_entriesByRef.end()) {
                continue;
            }
            if (!it->second.nameLower.empty()) {
                if (const auto nameIt = m_nameToRefMap.find(it->second.nameLower);
                    nameIt != m_nameToRefMap.end()) {
                    std::erase(nameIt->second, refID);
                    if (nameIt->second.empty()) {
                        m_nameToRefMap.erase(nameIt);
                        std::erase(m_allNames, it->second.nameLower);
                    }
                }
            }
            if (it->second.baseFormID != 0) {
                if (const auto baseIt = m_baseToRefMap.find(it->second.baseFormID);
                    baseIt != m_baseToRefMap.end() && baseIt->second == refID) {
                    m_baseToRefMap.erase(baseIt);
                }
            }
            m_entriesByRef.erase(it);
        }
    }

    void SpatialWorldIndex::IndexLoadedActorLocked(RE::Actor* actor) {
        if (!actor || actor->IsDisabled()) return;
        auto* base = actor->GetActorBase();
        if (!base) return;

        if (!IsValidNPCCandidate(base, actor)) {
            return;
        }

        const RE::FormID refID = actor->GetFormID();
        const RE::FormID baseID = base->GetFormID();
        const char* displayName = actor->GetDisplayFullName();
        if (!displayName || displayName[0] == '\0' || std::strcmp(displayName, "None") == 0) return;

        auto it = m_entriesByRef.find(refID);
        std::string lowerName;
        if (it == m_entriesByRef.end()) {
            lowerName = Foundation::StringUtils::ToLowerStd(displayName);
            const bool isExplicitlyIncluded =
                m_iniIncludeForms.contains(baseID) || m_iniIncludeForms.contains(refID);
            if (!isExplicitlyIncluded &&
                (IsExcludedName(lowerName) || !Domain::Agency::GetBuiltinExcludedNameReason(lowerName).empty())) {
                return;
            }
        }

        m_loadedActors[refID] = actor;
        if ((refID >> 24) != 0xFFu || !m_baseToRefMap.contains(baseID)) {
            m_baseToRefMap[baseID] = refID;
        }

        if (it != m_entriesByRef.end()) {
            it->second.observedEnabledInSession = true;
            std::string prevName;
            if (UpdateEntryDisplayNameLocked(it->second, displayName, &prevName)) {
                MARAS_LOG_DEBUG("SpatialWorldIndex: Updated runtime display name for {:08X} ('{}' -> '{}')",
                                refID, prevName, it->second.nameDisplay);
            }
            if (!it->second.isChild && IsEffectiveChild(actor)) {
                it->second.isChild = true;
            }
            if (auto* cell = actor->GetParentCell()) {
                const char* cname = cell->GetName();
                it->second.currentCell = (cname && cname[0]) ? cname : "";
                if (it->second.placementCellID == 0) {
                    it->second.placementCellID = cell->GetFormID();
                }
                if (it->second.editorLocationID == 0) {
                    RE::BGSLocation* loc = actor->GetEditorLocation();
                    if (!loc) loc = cell->GetLocation();
                    if (loc) it->second.editorLocationID = loc->GetFormID();
                }
                if (it->second.crimeFactionID == 0 && base->crimeFaction) {
                    it->second.crimeFactionID = base->crimeFaction->GetFormID();
                }
            }
        } else {
            const bool isDynamicRuntimeRef = ((refID >> 24) == 0xFFu);
            std::string staticBaseName;
            if (isDynamicRuntimeRef) {
                staticBaseName = displayName;
            } else {
                const char* baseNameStr = base->GetFullName();
                if (!baseNameStr || baseNameStr[0] == '\0' || std::strcmp(baseNameStr, "None") == 0) {
                    baseNameStr = base->GetName();
                }
                staticBaseName =
                    (baseNameStr && baseNameStr[0] != '\0' && std::strcmp(baseNameStr, "None") != 0)
                        ? std::string(baseNameStr)
                        : std::string(displayName);
            }

            NPCEntry entry;
            entry.refFormID = refID;
            entry.baseFormID = baseID;
            entry.editorID = Utils::GetFormEditorID(base);
            entry.nameDisplay = displayName;
            entry.staticNameDisplay = std::move(staticBaseName);
            entry.nameLower = lowerName;
            entry.isChild = IsEffectiveChild(actor);
            entry.isUnique = base->IsUnique();
            entry.isInitiallyDisabled = false;
            entry.observedEnabledInSession = true;
            entry.sex = static_cast<std::uint8_t>(base->GetSex());
            const auto* race = actor->GetRace();
            entry.raceName = (race && race->GetFullName()) ? race->GetFullName() : kDefaultRaceName;

            const auto* originFile = base->GetFile(0);
            entry.pluginName = (originFile && originFile->fileName) ? originFile->fileName : "";

            if (auto* cell = actor->GetParentCell()) {
                const char* cname = cell->GetName();
                entry.currentCell = (cname && cname[0]) ? cname : "";
                entry.placementCellID = cell->GetFormID();
                RE::BGSLocation* loc = actor->GetEditorLocation();
                if (!loc) loc = cell->GetLocation();
                entry.editorLocationID = loc ? loc->GetFormID() : 0;
            }
            if (entry.editorLocationID == 0) {
                if (auto* loc = actor->GetEditorLocation()) {
                    entry.editorLocationID = loc->GetFormID();
                }
            }
            if (base->crimeFaction) {
                entry.crimeFactionID = base->crimeFaction->GetFormID();
            }

            if (isDynamicRuntimeRef) {
                m_dynamicRuntimeRefs.insert(refID);
            } else if (entry.nameDisplay != entry.staticNameDisplay) {
                m_runtimeNameOverrides.insert(refID);
            }

            m_entriesByRef[refID] = entry;

            auto& refList = m_nameToRefMap[lowerName];
            if (refList.empty()) {
                m_allNames.push_back(lowerName);
            }
            if (std::find(refList.begin(), refList.end(), refID) == refList.end()) {
                refList.push_back(refID);
            }

            MARAS_LOG_INFO("SpatialWorldIndex: Dynamically indexed actor '{}' (Base ID 0x{:08X} -> Ref ID 0x{:08X}) in cell '{}'",
                           entry.nameDisplay, baseID, refID, entry.currentCell);
        }
    }

    void SpatialWorldIndex::RegisterLoadedActor(RE::Actor* actor) {
        if (!actor) return;
        std::unique_lock lock(m_mutex);
        IndexLoadedActorLocked(actor);
    }

    void SpatialWorldIndex::RegisterLoadedActors(std::span<RE::Actor* const> actors) {
        if (actors.empty()) return;
        std::unique_lock lock(m_mutex);
        for (RE::Actor* actor : actors) {
            if (actor) {
                IndexLoadedActorLocked(actor);
            }
        }
    }

    void SpatialWorldIndex::SyncLoadedActorDisplayNames(const State::SpatialActorSnapshot& snapshot) {
        std::vector<std::pair<RE::FormID, std::string>> updates;
        std::vector<std::pair<RE::FormID, std::string>> truncatedProbes;
        {
            std::shared_lock lock(m_mutex);
            for (const auto& sample : snapshot.AllSamples()) {
                if (sample.refId.IsNull() || sample.IsPlayer() || sample.IsDeleted()) {
                    continue;
                }
                const auto liveName = sample.DisplayNameView();
                if (liveName.empty() || liveName == "None") {
                    continue;
                }
                const auto it = m_entriesByRef.find(sample.refId.raw());
                if (it == m_entriesByRef.end()) {
                    continue;
                }
                if (sample.IsDisplayNameTruncated()) {
                    truncatedProbes.emplace_back(sample.refId.raw(), it->second.nameDisplay);
                } else if (it->second.nameDisplay != liveName) {
                    updates.emplace_back(sample.refId.raw(), std::string(liveName));
                }
            }
        }

        if (!truncatedProbes.empty() && DeferredActorResolver::GetSingleton().IsOnMainThread()) {
            for (const auto& [refID, indexedName] : truncatedProbes) {
                if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(refID); actor && !actor->IsDeleted()) {
                    if (const char* fullLiveName = actor->GetDisplayFullName();
                        fullLiveName && fullLiveName[0] != '\0' &&
                        std::strcmp(fullLiveName, "None") != 0 &&
                        indexedName != fullLiveName) {
                        updates.emplace_back(refID, std::string(fullLiveName));
                    }
                }
            }
        }

        if (updates.empty()) {
            return;
        }

        std::unique_lock lock(m_mutex);
        for (const auto& [refID, newName] : updates) {
            if (const auto it = m_entriesByRef.find(refID); it != m_entriesByRef.end()) {
                std::string prevName;
                if (UpdateEntryDisplayNameLocked(it->second, newName, &prevName)) {
                    MARAS_LOG_INFO("SpatialWorldIndex: Updated runtime display name for {:08X} ('{}' -> '{}')",
                                   refID, prevName, it->second.nameDisplay);
                }
            }
        }
    }

    void SpatialWorldIndex::RefreshIndex() {
        if (!m_indexBuilt.load(std::memory_order_acquire)) {
            BuildNpcIndex();
            return;
        }

        // Snapshot indexed refs outside m_mutex before probing persistent actors via LookupByID
        // so runtime display-name overrides (e.g. SetDisplayName / ExtraTextDisplayData) are picked up
        // on save load even for persistent NPCs currently in other cells.
        std::vector<std::pair<RE::FormID, std::string>> indexedRefs;
        {
            std::shared_lock lock(m_mutex);
            indexedRefs.reserve(m_entriesByRef.size());
            for (const auto& [refID, entry] : m_entriesByRef) {
                indexedRefs.emplace_back(refID, entry.nameDisplay);
            }
        }

        std::vector<std::pair<RE::FormID, std::string>> runtimeRenamed;
        for (const auto& [refID, indexedName] : indexedRefs) {
            if (refID == 0 || IsSyntheticChildID(refID)) {
                continue;
            }
            if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(refID); actor && !actor->IsDeleted()) {
                if (const char* liveName = actor->GetDisplayFullName();
                    liveName && liveName[0] != '\0' && std::strcmp(liveName, "None") != 0 &&
                    indexedName != liveName) {
                    runtimeRenamed.emplace_back(refID, std::string(liveName));
                }
            }
        }

        std::unique_lock lock(m_mutex);

        std::size_t renamedCount = 0;
        for (const auto& [refID, newName] : runtimeRenamed) {
            if (const auto it = m_entriesByRef.find(refID); it != m_entriesByRef.end()) {
                if (UpdateEntryDisplayNameLocked(it->second, newName)) {
                    ++renamedCount;
                }
            }
        }

        std::size_t evicted = 0;
        for (auto it = m_loadedActors.begin(); it != m_loadedActors.end();) {
            if (!ValidateCachedActor(it->second)) {
                it = m_loadedActors.erase(it);
                ++evicted;
            } else {
                ++it;
            }
        }

        ProcessUtils::ForEachLoadedActor([this](RE::Actor* actor) {
            IndexLoadedActorLocked(actor);
            return false;
        });

        MARAS_LOG_INFO("SpatialWorldIndex: Refreshed index ({} loaded actors, {} stale evicted, {} runtime renames applied)",
                       m_loadedActors.size(), evicted, renamedCount);
    }

    void SpatialWorldIndex::ClearLoadedActors() {
        std::unique_lock lock(m_mutex);
        m_loadedActors.clear();
        EvictDynamicRuntimeEntriesLocked();
        for (auto& [_, entry] : m_entriesByRef) {
            entry.observedEnabledInSession = false;
        }
        if (!m_runtimeNameOverrides.empty()) {
            const auto overrides = std::move(m_runtimeNameOverrides);
            m_runtimeNameOverrides.clear();
            for (const RE::FormID refID : overrides) {
                if (const auto it = m_entriesByRef.find(refID);
                    it != m_entriesByRef.end() && !it->second.staticNameDisplay.empty()) {
                    const std::string staticName = it->second.staticNameDisplay;
                    (void)UpdateEntryDisplayNameLocked(it->second, staticName);
                }
            }
        }
        MARAS_LOG_INFO("SpatialWorldIndex: Cleared cached loaded actor pointers on pre-load");
    }

    void SpatialWorldIndex::ClearIndex() {
        std::unique_lock lock(m_mutex);
        ClearNpcIndexLocked();
        MARAS_LOG_INFO("SpatialWorldIndex: NPC index cleared");
    }

    void SpatialWorldIndex::Revert() {
        std::unique_lock lock(m_mutex);
        ClearNpcIndexLocked();
        m_homeCells.clear();
        m_actorsWithHome.clear();
        m_bedsWithOwners.clear();
        m_innDestinations.clear();
        MARAS_LOG_INFO("SpatialWorldIndex: Reverted all index data");
    }

    const NPCEntry* SpatialWorldIndex::FindByNameLocked(std::string_view searchTerm, NPCFilter filter) const {
        if (searchTerm.empty()) return nullptr;

        const std::string lowerSearch = Foundation::StringUtils::ToLowerStd(searchTerm);

        auto pickBestRef = [&](const std::vector<RE::FormID>& refIDs) -> const NPCEntry* {
            const NPCEntry* best = nullptr;
            int bestRank = -1;
            for (const RE::FormID refID : refIDs) {
                const auto entryIt = m_entriesByRef.find(refID);
                if (entryIt == m_entriesByRef.end() || !PassesFilter(entryIt->second, filter)) {
                    continue;
                }
                const int rank = m_loadedActors.contains(refID)
                    ? 2
                    : (!entryIt->second.IsKnownDisabledFallback() ? 1 : 0);
                if (rank > bestRank) {
                    best = &entryIt->second;
                    bestRank = rank;
                    if (bestRank == 2) {
                        break;
                    }
                }
            }
            return best;
        };

        // 1. Exact match in name map (prefer loaded > enabled > initially-disabled)
        if (const auto exactIt = m_nameToRefMap.find(lowerSearch); exactIt != m_nameToRefMap.end()) {
            if (const auto* best = pickBestRef(exactIt->second)) {
                return best;
            }
        }

        // 2. Fuzzy match with Levenshtein distance
        constexpr int kMaxFuzzyDist = 3;
        if (const auto fuzzy = Foundation::StringUtils::FuzzyFind(lowerSearch, m_allNames, kMaxFuzzyDist)) {
            if (const auto nameIt = m_nameToRefMap.find(fuzzy.match); nameIt != m_nameToRefMap.end()) {
                if (const auto* best = pickBestRef(nameIt->second)) {
                    return best;
                }
            }
        }

        // 3. Deterministic forward-substring match
        const NPCEntry* bestSubstringEntry = nullptr;
        for (const auto& [refID, entry] : m_entriesByRef) {
            (void)refID;
            if (!PassesFilter(entry, filter)) continue;
            if (entry.nameLower.find(lowerSearch) != std::string::npos) {
                if (!bestSubstringEntry) {
                    bestSubstringEntry = &entry;
                } else {
                    const bool candPrefix = entry.nameLower.starts_with(lowerSearch);
                    const bool bestPrefix = bestSubstringEntry->nameLower.starts_with(lowerSearch);
                    if (candPrefix != bestPrefix) {
                        if (candPrefix) bestSubstringEntry = &entry;
                    } else if (entry.nameLower.length() != bestSubstringEntry->nameLower.length()) {
                        if (entry.nameLower.length() < bestSubstringEntry->nameLower.length()) {
                            bestSubstringEntry = &entry;
                        }
                    } else if (entry.nameLower != bestSubstringEntry->nameLower) {
                        if (entry.nameLower < bestSubstringEntry->nameLower) bestSubstringEntry = &entry;
                    } else if (entry.refFormID < bestSubstringEntry->refFormID) {
                        bestSubstringEntry = &entry;
                    }
                }
            }
        }
        if (bestSubstringEntry) {
            return bestSubstringEntry;
        }

        // 4. Snapshot scan fallback across latest published 2 Hz SpatialActorSnapshot
        const auto spatialSnap = State::SpatialSnapshotStore::GetSingleton().Snapshot();
        RE::FormID bestLiveRefID = 0;
        int bestLiveDist = kMaxFuzzyDist + 1;
        const int searchLen = static_cast<int>(lowerSearch.length());

        if (spatialSnap) {
            for (const auto& sample : spatialSnap->AllSamples()) {
                if (sample.refId.IsNull() || sample.IsDeleted() || sample.IsDead()) continue;
                const auto displayName = sample.DisplayNameView();
                if (displayName.empty()) continue;

                const std::string lowerName = Foundation::StringUtils::ToLowerStd(displayName);

                if (lowerName == lowerSearch) {
                    bestLiveRefID = sample.refId.raw();
                    bestLiveDist = 0;
                    break;
                }

                if (lowerName.find(lowerSearch) != std::string::npos) {
                    if (1 < bestLiveDist) {
                        bestLiveDist = 1;
                        bestLiveRefID = sample.refId.raw();
                    }
                    continue;
                }

                const int nameLen = static_cast<int>(lowerName.length());
                const int lenDiff = std::abs(searchLen - nameLen);
                if (lenDiff >= bestLiveDist) {
                    continue;
                }

                const int dist = Foundation::StringUtils::LevenshteinDistance(lowerSearch, lowerName);
                if (dist < bestLiveDist) {
                    bestLiveDist = dist;
                    bestLiveRefID = sample.refId.raw();
                }
            }
        }

        if (bestLiveRefID != 0 && bestLiveDist <= kMaxFuzzyDist) {
            const auto it = m_entriesByRef.find(bestLiveRefID);
            if (it != m_entriesByRef.end() && PassesFilter(it->second, filter)) {
                return &it->second;
            }
        }

        return nullptr;
    }

    std::optional<NPCEntry> SpatialWorldIndex::FindByName(std::string_view searchTerm, NPCFilter filter) const {
        std::shared_lock lock(m_mutex);
        if (const auto* entry = FindByNameLocked(searchTerm, filter)) {
            return *entry;
        }
        return std::nullopt;
    }

    RE::Actor* SpatialWorldIndex::FindActorByName(std::string_view searchTerm, NPCFilter filter) const {
        if (searchTerm.empty()) return nullptr;

        const std::string lowerSearch = Foundation::StringUtils::ToLowerStd(searchTerm);
        std::vector<RE::FormID> loadedExactCandidates;
        RE::FormID fallbackRefID = 0;

        {
            std::shared_lock lock(m_mutex);
            if (const auto exactIt = m_nameToRefMap.find(lowerSearch); exactIt != m_nameToRefMap.end()) {
                for (const RE::FormID refID : exactIt->second) {
                    if (!m_loadedActors.contains(refID)) {
                        continue;
                    }
                    const auto entryIt = m_entriesByRef.find(refID);
                    if (entryIt != m_entriesByRef.end() && PassesFilter(entryIt->second, filter)) {
                        loadedExactCandidates.push_back(refID);
                    }
                }
            }

            if (const auto* entry = FindByNameLocked(searchTerm, filter)) {
                fallbackRefID = entry->refFormID;
            }
        }

        for (const RE::FormID refID : loadedExactCandidates) {
            if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(refID);
                actor && !actor->IsDeleted() && !actor->IsDead()) {
                return actor;
            }
        }

        if (fallbackRefID != 0) {
            return GetActorFromFormId(fallbackRefID);
        }

        return nullptr;
    }

    RE::Actor* SpatialWorldIndex::FindActorByNameNear(
        std::string_view searchTerm,
        RE::Actor* nearActor,
        bool allowSelf,
        NPCFilter filter) const {
        if (!nearActor) {
            return FindActorByName(searchTerm, filter);
        }

        const RE::FormID nearRefId = nearActor->GetFormID();
        const auto spatialSnap = State::SpatialSnapshotStore::GetSingleton().Snapshot();
        const State::LoadedActorSample* nearSample =
            (spatialSnap && nearRefId != 0) ? spatialSnap->Find(State::RefId{ nearRefId }) : nullptr;

        if (!nearSample && !nearActor->GetParentCell()) {
            return FindActorByName(searchTerm, filter);
        }

        if (searchTerm.empty() || !spatialSnap) return nullptr;

        const std::string lowerSearch = Foundation::StringUtils::ToLowerStd(searchTerm);
        constexpr int kMaxDist = 3;
        float nearX = 0.0f;
        float nearY = 0.0f;
        float nearZ = 0.0f;
        if (nearSample) {
            nearX = nearSample->x;
            nearY = nearSample->y;
            nearZ = nearSample->z;
        } else {
            const auto nearPos = nearActor->GetPosition();
            nearX = nearPos.x;
            nearY = nearPos.y;
            nearZ = nearPos.z;
        }

        struct Candidate {
            RE::FormID refID;
            int nameScore;
            float distSq;
        };

        std::vector<Candidate> candidates;

        for (const auto& sample : spatialSnap->AllSamples()) {
            if (sample.refId.IsNull() || sample.IsDeleted() || sample.IsDead()) continue;
            if (!allowSelf && sample.refId.raw() == nearRefId) continue;

            const auto displayName = sample.DisplayNameView();
            if (displayName.empty()) continue;

            if (filter == NPCFilter::AdultOnly && sample.IsChild()) continue;
            if (filter == NPCFilter::ChildOnly && !sample.IsChild()) continue;

            const std::string lowerName = Foundation::StringUtils::ToLowerStd(displayName);
            int nameScore = -1;

            if (lowerName == lowerSearch) {
                nameScore = 0;
            } else if (lowerName.find(lowerSearch) != std::string::npos ||
                       (lowerName.length() >= 4 && lowerSearch.find(lowerName) != std::string::npos)) {
                nameScore = 1;
            } else {
                const int dist = Foundation::StringUtils::LevenshteinDistance(lowerSearch, lowerName);
                if (dist <= kMaxDist) {
                    nameScore = 2 + dist;
                }
            }

            if (nameScore >= 0) {
                const float dx = sample.x - nearX;
                const float dy = sample.y - nearY;
                const float dz = sample.z - nearZ;
                candidates.push_back({ sample.refId.raw(), nameScore, dx * dx + dy * dy + dz * dz });
            }
        }

        if (candidates.empty()) return nullptr;

        std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
            if (a.nameScore != b.nameScore) return a.nameScore < b.nameScore;
            if (a.distSq != b.distSq) return a.distSq < b.distSq;
            return a.refID < b.refID;
        });

        for (const auto& c : candidates) {
            if (auto* actor = GetActorFromFormId(c.refID)) {
                return actor;
            }
        }
        return nullptr;
    }

    std::optional<NPCEntry> SpatialWorldIndex::FindByFormID(RE::FormID formID) const {
        if (formID == 0 || IsSyntheticChildID(formID)) return std::nullopt;
        std::shared_lock lock(m_mutex);

        if (const auto it = m_entriesByRef.find(formID); it != m_entriesByRef.end()) {
            return it->second;
        }

        if (const auto mapIt = m_baseToRefMap.find(formID); mapIt != m_baseToRefMap.end()) {
            if (const auto refIt = m_entriesByRef.find(mapIt->second); refIt != m_entriesByRef.end()) {
                return refIt->second;
            }
        }

        return std::nullopt;
    }

    RE::FormID SpatialWorldIndex::GetRefIDLocked(RE::FormID formID) const {
        if (formID == 0) return 0;
        if (formID == kPlayerBaseID || formID == kPlayerRefID) return kPlayerRefID;
        if (IsSyntheticChildID(formID)) return formID;

        if (const auto it = m_entriesByRef.find(formID); it != m_entriesByRef.end() && it->second.refFormID != 0) {
            return it->second.refFormID;
        }

        if (const auto mapIt = m_baseToRefMap.find(formID); mapIt != m_baseToRefMap.end() && mapIt->second != 0) {
            return mapIt->second;
        }

        return 0;
    }

    RE::FormID SpatialWorldIndex::GetRefID(RE::FormID formID) const {
        if (formID == 0) return 0;
        if (formID == kPlayerBaseID || formID == kPlayerRefID) return kPlayerRefID;
        if (IsSyntheticChildID(formID)) return formID;

        {
            std::shared_lock lock(m_mutex);
            if (const RE::FormID mapped = GetRefIDLocked(formID); mapped != 0) {
                return mapped;
            }
        }

        if (auto* form = RE::TESForm::LookupByID(formID)) {
            if (form->As<RE::TESObjectREFR>()) {
                return formID;
            }
            if (form->As<RE::TESNPC>()) {
                return 0;
            }
        }

        return 0;
    }

    RE::FormID SpatialWorldIndex::GetBaseIDLocked(RE::FormID formID) const {
        if (formID == 0) return 0;
        if (formID == kPlayerRefID || formID == kPlayerBaseID) return kPlayerBaseID;
        if (IsSyntheticChildID(formID)) return 0;

        if (const auto it = m_entriesByRef.find(formID); it != m_entriesByRef.end() && it->second.baseFormID != 0) {
            return it->second.baseFormID;
        }

        if (m_baseToRefMap.contains(formID)) {
            return formID;
        }

        return 0;
    }

    RE::FormID SpatialWorldIndex::GetBaseID(RE::FormID formID) const {
        if (formID == 0) return 0;
        if (formID == kPlayerRefID || formID == kPlayerBaseID) return kPlayerBaseID;
        if (IsSyntheticChildID(formID)) return 0;

        {
            std::shared_lock lock(m_mutex);
            if (const RE::FormID mapped = GetBaseIDLocked(formID); mapped != 0) {
                return mapped;
            }
        }

        if (auto* form = RE::TESForm::LookupByID(formID)) {
            if (form->As<RE::TESNPC>()) {
                return formID;
            }
            if (auto* refr = form->As<RE::TESObjectREFR>()) {
                if (auto* baseObj = refr->GetBaseObject()) {
                    return baseObj->GetFormID();
                }
            }
        }

        return 0;
    }

    std::string SpatialWorldIndex::GetName(RE::FormID formID) const {
        if (formID == 0 || IsSyntheticChildID(formID)) return {};
        const bool onMainThread = DeferredActorResolver::GetSingleton().IsOnMainThread();
        const auto spatialSnap = State::SpatialSnapshotStore::GetSingleton().Snapshot();

        if (formID == kPlayerRefID || formID == kPlayerBaseID) {
            std::string_view truncatedPlayerName{};
            if (spatialSnap) {
                if (const auto* sample = spatialSnap->Find(State::RefId{ kPlayerRefID })) {
                    const auto nameView = sample->DisplayNameView();
                    if (!nameView.empty() && nameView != "None") {
                        if (!sample->IsDisplayNameTruncated()) {
                            return std::string(nameView);
                        }
                        truncatedPlayerName = nameView;
                    }
                }
            }
            if (onMainThread) {
                if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                    if (const char* name = player->GetDisplayFullName();
                        name && name[0] != '\0' && std::strcmp(name, "None") != 0) {
                        return name;
                    }
                }
            }
            if (auto* player = RE::PlayerCharacter::GetSingleton(); player && player->GetActorBase()) {
                if (const char* baseName = player->GetActorBase()->GetFullName();
                    baseName && baseName[0] != '\0' && std::strcmp(baseName, "None") != 0) {
                    if (truncatedPlayerName.empty() || std::string_view(baseName).starts_with(truncatedPlayerName)) {
                        return baseName;
                    }
                }
            }
            if (!truncatedPlayerName.empty()) {
                return std::string(truncatedPlayerName);
            }
            return "Player";
        }

        RE::FormID resolvedRefID = formID;
        std::string cachedName;
        {
            std::shared_lock lock(m_mutex);
            if (const auto it = m_entriesByRef.find(formID); it != m_entriesByRef.end()) {
                resolvedRefID = it->second.refFormID != 0 ? it->second.refFormID : formID;
                cachedName = it->second.nameDisplay;
            } else if (const auto mapIt = m_baseToRefMap.find(formID); mapIt != m_baseToRefMap.end()) {
                resolvedRefID = mapIt->second;
                if (const auto refIt = m_entriesByRef.find(mapIt->second); refIt != m_entriesByRef.end()) {
                    cachedName = refIt->second.nameDisplay;
                }
            }
        }

        std::string_view truncatedSnapName{};
        if (spatialSnap) {
            if (const auto* sample = spatialSnap->Find(State::RefId{ resolvedRefID })) {
                const auto nameView = sample->DisplayNameView();
                if (!nameView.empty() && nameView != "None") {
                    if (!sample->IsDisplayNameTruncated()) {
                        return std::string(nameView);
                    }
                    truncatedSnapName = nameView;
                }
            }
        }

        if (onMainThread) {
            if (auto* form = RE::TESForm::LookupByID(resolvedRefID); form && !form->IsDeleted()) {
                if (auto* refr = form->As<RE::TESObjectREFR>()) {
                    if (const char* liveName = refr->GetDisplayFullName();
                        liveName && liveName[0] != '\0' && std::strcmp(liveName, "None") != 0) {
                        return liveName;
                    }
                }
            }
        }

        if (!cachedName.empty() &&
            (truncatedSnapName.empty() || std::string_view(cachedName).starts_with(truncatedSnapName))) {
            return cachedName;
        }
        if (!truncatedSnapName.empty()) {
            return std::string(truncatedSnapName);
        }
        if (!cachedName.empty()) {
            return cachedName;
        }

        if (onMainThread) {
            if (auto* form = RE::TESForm::LookupByID(formID)) {
                return GetFormDisplayName(form);
            }
        } else if (auto* form = RE::TESForm::LookupByID(formID); form && !form->IsDeleted()) {
            if (const auto* full = form->As<RE::TESFullName>()) {
                if (const char* n = full->GetFullName(); n && n[0] != '\0' && std::strcmp(n, "None") != 0) {
                    return n;
                }
            } else if (const auto* refr = form->As<RE::TESObjectREFR>()) {
                if (const auto* baseObj = refr->GetBaseObject()) {
                    if (const auto* baseFull = baseObj->As<RE::TESFullName>()) {
                        if (const char* n = baseFull->GetFullName();
                            n && n[0] != '\0' && std::strcmp(n, "None") != 0) {
                            return n;
                        }
                    }
                }
            }
        }
        return {};
    }

    RE::Actor* SpatialWorldIndex::GetActorFromFormId(RE::FormID formID) const {
        if (formID == 0 || IsSyntheticChildID(formID)) return nullptr;

        RE::FormID mappedRefID = 0;
        bool hasLoadedRef = false;
        {
            std::shared_lock lock(m_mutex);
            hasLoadedRef = m_loadedActors.contains(formID);
            mappedRefID = GetRefIDLocked(formID);
        }

        if (hasLoadedRef) {
            if (auto* loadedActor = RE::TESForm::LookupByID<RE::Actor>(formID);
                loadedActor && !loadedActor->IsDeleted() && !loadedActor->IsDead()) {
                return loadedActor;
            }
        }

        auto* form = RE::TESForm::LookupByID(formID);
        if (!form && mappedRefID != 0 && mappedRefID != formID && !IsSyntheticChildID(mappedRefID)) {
            form = RE::TESForm::LookupByID(mappedRefID);
        }

        if (!form || form->IsDeleted()) return nullptr;

        if (auto* actor = form->As<RE::Actor>()) return actor;

        if (form->As<RE::TESNPC>()) {
            if (mappedRefID != 0 && mappedRefID != formID && !IsSyntheticChildID(mappedRefID)) {
                if (auto* refForm = RE::TESForm::LookupByID<RE::Actor>(mappedRefID); refForm && !refForm->IsDeleted()) {
                    return refForm;
                }
            }

            if (const auto spatialSnap = State::SpatialSnapshotStore::GetSingleton().Snapshot()) {
                for (const auto& sample : spatialSnap->AllSamples()) {
                    if (sample.refId.IsNull() || sample.IsDeleted()) continue;
                    if (sample.baseId.raw() == formID) {
                        if (auto* refActor = RE::TESForm::LookupByID<RE::Actor>(sample.refId.raw());
                            refActor && !refActor->IsDeleted()) {
                            return refActor;
                        }
                    }
                }
            }
        }

        return nullptr;
    }

    bool SpatialWorldIndex::IsLoadedActor(RE::FormID refFormID) const {
        if (refFormID == 0) return false;
        std::shared_lock lock(m_mutex);
        return m_loadedActors.contains(refFormID);
    }

    std::vector<NPCEntry> SpatialWorldIndex::SearchBySubstring(
        std::string_view query,
        std::size_t maxResults,
        NPCFilter filter) const {
        std::vector<NPCEntry> results;
        if (query.empty()) return results;

        std::shared_lock lock(m_mutex);
        const std::string queryLower = Foundation::StringUtils::ToLowerStd(query);
        std::unordered_set<RE::FormID> addedForms;

        for (const auto& [refID, entry] : m_entriesByRef) {
            if (!PassesFilter(entry, filter)) continue;
            if (entry.nameLower.find(queryLower) != std::string::npos) {
                if (addedForms.insert(refID).second) {
                    results.push_back(entry);
                }
            }
        }

        std::sort(results.begin(), results.end(), [&queryLower](const NPCEntry& a, const NPCEntry& b) {
            const bool aPrefix = a.nameLower.starts_with(queryLower);
            const bool bPrefix = b.nameLower.starts_with(queryLower);
            if (aPrefix != bPrefix) return aPrefix > bPrefix;
            if (a.nameLower.length() != b.nameLower.length()) return a.nameLower.length() < b.nameLower.length();
            return a.nameLower < b.nameLower;
        });

        if (results.size() > maxResults) {
            results.resize(maxResults);
        }

        return results;
    }

    std::vector<NPCEntry> SpatialWorldIndex::GetAllEntries(NPCFilter filter) const {
        std::shared_lock lock(m_mutex);
        std::vector<NPCEntry> result;
        result.reserve(m_entriesByRef.size());

        for (const auto& [refID, entry] : m_entriesByRef) {
            (void)refID;
            if (PassesFilter(entry, filter)) {
                result.push_back(entry);
            }
        }

        return result;
    }

    nlohmann::json SpatialWorldIndex::DumpIndexJson() const {
        std::shared_lock lock(m_mutex);
        nlohmann::json root;

        const auto now = std::chrono::system_clock::now();
        const auto inTimeT = std::chrono::system_clock::to_time_t(now);
        std::tm tm{};
        localtime_s(&tm, &inTimeT);
        std::ostringstream ssTime;
        ssTime << std::put_time(&tm, "%Y-%m-%d %H:%M:%S");

        const std::size_t childCount = GetChildCountLocked();
        const std::size_t adultCount =
            m_entriesByRef.size() >= childCount ? (m_entriesByRef.size() - childCount) : 0;

        nlohmann::json meta;
        meta["dumpTimestamp"] = ssTime.str();
        meta["totalNPCs"] = m_entriesByRef.size();
        meta["adultCount"] = adultCount;
        meta["childCount"] = childCount;
        meta["loadedCount"] = m_loadedActors.size();
        meta["homeCellCount"] = m_homeCells.size();
        meta["innDestinationCount"] = m_innDestinations.size();
        meta["indexBuilt"] = m_indexBuilt.load(std::memory_order_acquire);
        root["meta"] = meta;

        nlohmann::json iniOverrides;
        iniOverrides["excludeExactNames"] =
            std::vector<std::string>(m_excludeExactNames.begin(), m_excludeExactNames.end());
        iniOverrides["excludeNamePatterns"] = m_excludeNamePatterns;
        iniOverrides["excludeExactEditorIDs"] =
            std::vector<std::string>(m_excludeExactEditorIDs.begin(), m_excludeExactEditorIDs.end());
        iniOverrides["excludeEditorIDPatterns"] = m_excludeEditorIDPatterns;
        iniOverrides["excludeExactPlugins"] =
            std::vector<std::string>(m_excludeExactPlugins.begin(), m_excludeExactPlugins.end());
        iniOverrides["excludePluginPatterns"] = m_excludePluginPatterns;

        std::vector<std::string> includeFormsHex;
        includeFormsHex.reserve(m_iniIncludeForms.size());
        for (const auto f : m_iniIncludeForms) {
            includeFormsHex.push_back(fmt::format("0x{:08X}", f));
        }
        iniOverrides["iniIncludeForms"] = includeFormsHex;

        std::vector<std::string> excludeFormsHex;
        excludeFormsHex.reserve(m_iniExcludeForms.size());
        for (const auto f : m_iniExcludeForms) {
            excludeFormsHex.push_back(fmt::format("0x{:08X}", f));
        }
        iniOverrides["iniExcludeForms"] = excludeFormsHex;
        root["iniOverrides"] = iniOverrides;

        nlohmann::json baseToRefJson = nlohmann::json::object();
        for (const auto& [baseID, refID] : m_baseToRefMap) {
            baseToRefJson[fmt::format("0x{:08X}", baseID)] = fmt::format("0x{:08X}", refID);
        }
        root["baseToRefMap"] = baseToRefJson;

        std::vector<NPCEntry> sortedEntries;
        sortedEntries.reserve(m_entriesByRef.size());
        for (const auto& [_, entry] : m_entriesByRef) {
            sortedEntries.push_back(entry);
        }
        std::sort(sortedEntries.begin(), sortedEntries.end(), [](const NPCEntry& a, const NPCEntry& b) {
            const int cmp = Foundation::StringUtils::CaseInsensitiveCompare(a.nameDisplay, b.nameDisplay);
            if (cmp != 0) return cmp < 0;
            return a.baseFormID < b.baseFormID;
        });

        nlohmann::json entriesJson = nlohmann::json::array();
        for (const auto& entry : sortedEntries) {
            nlohmann::json item;
            item["name"] = entry.nameDisplay;
            item["refFormId"] = fmt::format("0x{:08X}", entry.refFormID);
            item["baseFormId"] = fmt::format("0x{:08X}", entry.baseFormID);
            item["editorId"] = entry.editorID;
            item["gender"] = (entry.sex == 0 ? "male" : "female");
            item["race"] = entry.raceName;
            item["isChild"] = entry.isChild;
            item["isUnique"] = entry.isUnique;
            item["pluginName"] = entry.pluginName;
            item["currentCell"] = entry.currentCell;
            item["placementCellId"] = fmt::format("0x{:08X}", entry.placementCellID);
            item["editorLocationId"] = fmt::format("0x{:08X}", entry.editorLocationID);
            item["crimeFactionId"] = fmt::format("0x{:08X}", entry.crimeFactionID);
            item["isLoaded"] = m_loadedActors.contains(entry.refFormID);
            entriesJson.push_back(item);
        }
        root["entries"] = entriesJson;

        std::vector<std::pair<RE::FormID, RE::Actor*>> loadedSnapshot;
        loadedSnapshot.reserve(m_loadedActors.size());
        for (const auto& [refID, actor] : m_loadedActors) {
            if (refID != 0 && actor != nullptr) {
                loadedSnapshot.emplace_back(refID, actor);
            }
        }
        lock.unlock();

        nlohmann::json loadedJson = nlohmann::json::array();
        for (const auto& [refID, cachedActor] : loadedSnapshot) {
            auto* form = RE::TESForm::LookupByID(refID);
            if (!form || form != cachedActor) {
                continue;
            }
            RE::Actor* actor = ValidateCachedActor(cachedActor);
            if (!actor) {
                continue;
            }
            nlohmann::json lActor;
            lActor["name"] = actor->GetDisplayFullName();
            lActor["refFormId"] = fmt::format("0x{:08X}", actor->GetFormID());
            if (auto* base = actor->GetActorBase()) {
                lActor["baseFormId"] = fmt::format("0x{:08X}", base->GetFormID());
            }
            if (auto* cell = actor->GetParentCell()) {
                lActor["cell"] = cell->GetName();
            }
            lActor["isDead"] = actor->IsDead();
            lActor["isDisabled"] = actor->IsDisabled();
            const auto pos = actor->GetPosition();
            lActor["position"] = { { "x", pos.x }, { "y", pos.y }, { "z", pos.z } };
            loadedJson.push_back(lActor);
        }
        root["meta"]["loadedCount"] = loadedJson.size();
        root["loadedActors"] = loadedJson;

        return root;
    }

    bool SpatialWorldIndex::IsHomeCell(RE::FormID cellFormID) const {
        if (cellFormID == 0) return false;
        std::shared_lock lock(m_mutex);
        return m_homeCells.contains(cellFormID);
    }

    std::vector<Foundation::RefId> SpatialWorldIndex::RefreshHomeCellBeds(
        RE::TESObjectCELL* cell,
        const std::unordered_map<Foundation::RefId, Foundation::FormRawId>& savedOriginalBedOwners) {
        std::vector<Foundation::RefId> loadedBedRefs;
        if (!cell) {
            return loadedBedRefs;
        }

        const RE::FormID cellId = cell->GetFormID();
        if (cellId == 0) {
            return loadedBedRefs;
        }

        bool isKnownHomeCell = false;
        std::vector<RE::FormID> indexedResidentIds;
        {
            std::shared_lock lock(m_mutex);
            isKnownHomeCell = m_homeCells.contains(cellId);
            if (isKnownHomeCell) {
                for (const auto& [actorId, homeData] : m_actorsWithHome) {
                    if (homeData.homeCell == cellId) {
                        indexedResidentIds.push_back(actorId);
                    }
                }
            }
        }

        // Gather resident base forms and bed references on the main thread outside m_mutex.
        std::vector<RE::TESNPC*> adultResidents;
        adultResidents.reserve(indexedResidentIds.size());
        for (const RE::FormID residentId : indexedResidentIds) {
            AppendUniqueNpcBase(adultResidents, ResolveAdultNpcBaseFromForm(residentId));
        }

        std::vector<RE::TESObjectREFR*> candidateBeds;
        cell->ForEachReference([&](RE::TESObjectREFR* ref) {
            if (!ref || ref->IsDeleted() || ref->IsDisabled()) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            auto* base = ref->GetBaseObject();
            if (!base) {
                return RE::BSContainer::ForEachResult::kContinue;
            }
            if (ref->IsPersistent() && base->formType == RE::FormType::NPC) {
                AppendUniqueNpcBase(adultResidents, base->As<RE::TESNPC>());
            } else if (base->formType == RE::FormType::Furniture) {
                if (auto* furn = base->As<RE::TESFurniture>(); furn && IsBed(furn)) {
                    candidateBeds.push_back(ref);
                    loadedBedRefs.emplace_back(ref->GetFormID());
                }
            }
            return RE::BSContainer::ForEachResult::kContinue;
        });

        if (!isKnownHomeCell || candidateBeds.empty()) {
            return loadedBedRefs;
        }

        RE::TESForm* cellOwner = cell->GetOwner();
        const auto* playerFaction = FormCache::GetSingleton().GetPlayerFaction();
        std::vector<std::pair<RE::FormID, RE::FormID>> discoveredOwnerBeds;
        discoveredOwnerBeds.reserve(candidateBeds.size());

        for (RE::TESObjectREFR* bedRef : candidateBeds) {
            const RE::FormID bedFormId = bedRef->GetFormID();
            RE::TESForm* ownerForm = nullptr;
            if (const auto savedIt = savedOriginalBedOwners.find(Foundation::RefId{ bedFormId });
                savedIt != savedOriginalBedOwners.end()) {
                if (!savedIt->second.IsNull()) {
                    ownerForm = RE::TESForm::LookupByID(savedIt->second.raw());
                } else {
                    ownerForm = cellOwner;
                }
            } else {
                ownerForm = bedRef->extraList.GetOwner();
                if (!ownerForm) {
                    ownerForm = cellOwner;
                }
            }

            CollectBedOwnerBaseIds(
                bedFormId,
                ownerForm,
                adultResidents,
                playerFaction,
                discoveredOwnerBeds);
        }

        if (!discoveredOwnerBeds.empty()) {
            std::unique_lock lock(m_mutex);
            for (const auto& [ownerBaseId, bedFormId] : discoveredOwnerBeds) {
                AddUniqueBedOwnerLocked(ownerBaseId, bedFormId);
            }
        }

        return loadedBedRefs;
    }

    RE::FormID SpatialWorldIndex::GetNpcHome(RE::Actor* npc) const {
        return npc ? GetNpcHome(npc->GetFormID()) : 0;
    }

    RE::FormID SpatialWorldIndex::GetNpcHome(RE::FormID actorFormID) const {
        if (actorFormID == 0) return 0;
        std::shared_lock lock(m_mutex);
        if (const auto it = m_actorsWithHome.find(actorFormID); it != m_actorsWithHome.end()) {
            return it->second.homeCell;
        }
        return 0;
    }

    RE::FormID SpatialWorldIndex::GetNpcOriginalHouseCenterMarker(RE::Actor* npc) const {
        return npc ? GetNpcOriginalHouseCenterMarker(npc->GetFormID()) : 0;
    }

    RE::FormID SpatialWorldIndex::GetNpcOriginalHouseCenterMarker(RE::FormID actorFormID) const {
        if (actorFormID == 0) return 0;

        RE::FormID cellId = 0;
        RE::FormID markerId = 0;
        {
            std::shared_lock lock(m_mutex);
            const auto homeIt = m_actorsWithHome.find(actorFormID);
            if (homeIt == m_actorsWithHome.end() || homeIt->second.homeCell == 0) {
                MARAS_LOG_DEBUG("GetNpcOriginalHouseCenterMarker: NPC {:08X} has no home cell", actorFormID);
                return 0;
            }
            cellId = homeIt->second.homeCell;

            const auto cellIt = m_homeCells.find(cellId);
            if (cellIt == m_homeCells.end()) {
                MARAS_LOG_DEBUG("GetNpcOriginalHouseCenterMarker: Cell {:08X} not found in index", cellId);
                return 0;
            }
            markerId = cellIt->second.centerMarker;
        }

        MARAS_LOG_DEBUG("GetNpcOriginalHouseCenterMarker: NPC {:08X} -> Cell {:08X} -> Marker {:08X}",
                        actorFormID, cellId, markerId);
        return markerId;
    }

    std::vector<RE::FormID> SpatialWorldIndex::GetNpcBeds(RE::Actor* npc) const {
        return npc ? GetNpcBeds(npc->GetFormID()) : std::vector<RE::FormID>{};
    }

    std::vector<RE::FormID> SpatialWorldIndex::GetNpcBeds(RE::FormID actorFormID) const {
        if (actorFormID == 0 || actorFormID == kUnknownFatherFormID || IsSyntheticChildID(actorFormID)) {
            return {};
        }

        RE::FormID indexedBaseID = 0;
        {
            std::shared_lock lock(m_mutex);
            if (const auto it = m_entriesByRef.find(actorFormID); it != m_entriesByRef.end() && it->second.baseFormID != 0) {
                indexedBaseID = it->second.baseFormID;
            } else if (m_baseToRefMap.contains(actorFormID)) {
                indexedBaseID = actorFormID;
            } else {
                indexedBaseID = GetBaseIDLocked(actorFormID);
            }
            if (indexedBaseID != 0) {
                if (const auto bedIt = m_bedsWithOwners.find(indexedBaseID); bedIt != m_bedsWithOwners.end()) {
                    return bedIt->second;
                }
                return {};
            }
        }

        RE::FormID resolvedBaseID = 0;
        if (auto* form = RE::TESForm::LookupByID(actorFormID); form && !form->IsDeleted()) {
            if (form->As<RE::TESNPC>()) {
                resolvedBaseID = form->GetFormID();
            } else if (auto* actor = form->As<RE::Actor>()) {
                if (auto* base = actor->GetActorBase(); base && !base->IsDeleted()) {
                    resolvedBaseID = base->GetFormID();
                }
            } else if (auto* refr = form->As<RE::TESObjectREFR>()) {
                if (auto* baseObj = refr->GetBaseObject(); baseObj && !baseObj->IsDeleted()) {
                    if (auto* npc = baseObj->As<RE::TESNPC>()) {
                        resolvedBaseID = npc->GetFormID();
                    }
                }
            }
        }

        if (resolvedBaseID == 0 && (actorFormID & 0xFF000000u) != 0xFF000000u) {
            const RE::FormID fallbackBaseID = GetBaseID(actorFormID);
            if (fallbackBaseID != 0 && fallbackBaseID != actorFormID && HasPhysicalActor(fallbackBaseID)) {
                resolvedBaseID = fallbackBaseID;
            }
        }

        if (resolvedBaseID == 0) {
            return {};
        }

        std::shared_lock lock(m_mutex);
        if (const auto it = m_bedsWithOwners.find(resolvedBaseID); it != m_bedsWithOwners.end()) {
            return it->second;
        }
        return {};
    }

    std::vector<RE::FormID> SpatialWorldIndex::GetCellDoors(RE::FormID cellFormID) const {
        std::shared_lock lock(m_mutex);
        if (const auto it = m_homeCells.find(cellFormID); it != m_homeCells.end()) {
            return it->second.doors;
        }
        return {};
    }

    void SpatialWorldIndex::LogIndex() const {
        std::map<RE::FormID, HomeCellData> homeCellsCopy;
        std::unordered_map<RE::FormID, std::vector<RE::FormID>> actorsByCell;
        std::map<RE::FormID, std::vector<RE::FormID>> bedsWithOwnersCopy;

        {
            std::shared_lock lock(m_mutex);
            homeCellsCopy = m_homeCells;
            for (const auto& [actorId, homeData] : m_actorsWithHome) {
                actorsByCell[homeData.homeCell].push_back(actorId);
            }
            bedsWithOwnersCopy = m_bedsWithOwners;
        }

        MARAS_LOG_INFO("SpatialWorldIndex: home cell index ({} cells, {} actors, {} bed owners)",
                       homeCellsCopy.size(), actorsByCell.size(), bedsWithOwnersCopy.size());

        std::unordered_map<RE::FormID, std::vector<RE::FormID>> bedsByCell;
        for (const auto& [ownerId, bedList] : bedsWithOwnersCopy) {
            (void)ownerId;
            for (const auto bedRefId : bedList) {
                if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(bedRefId)) {
                    if (auto* parentCell = ref->GetParentCell()) {
                        bedsByCell[parentCell->GetFormID()].push_back(bedRefId);
                    }
                }
            }
        }

        for (const auto& [cellId, cellData] : homeCellsCopy) {
            auto* cell = RE::TESForm::LookupByID<RE::TESObjectCELL>(cellId);
            const std::string cellName = GetFormNameForLog(cell);
            const std::string locStr = GetLocationInfo(cell);
            const std::string doorsStr = FormatFormIDList(cellData.doors);
            const std::string actorsStr = actorsByCell.contains(cellId) ? FormatFormIDList(actorsByCell.at(cellId)) : "";
            const std::string bedsStr = bedsByCell.contains(cellId) ? FormatFormIDList(bedsByCell.at(cellId)) : "";
            const std::string markerStr = cellData.centerMarker ? FormatFormID(cellData.centerMarker) : "(none)";

            MARAS_LOG_INFO("Cell {:08X} '{}' loc={} marker={} doors=[{}] actors=[{}] beds=[{}]",
                           cellId, cellName, locStr, markerStr, doorsStr, actorsStr, bedsStr);
        }

        MARAS_LOG_INFO("SpatialWorldIndex: actor to beds mapping ({} actors with beds):", bedsWithOwnersCopy.size());
        for (const auto& [actorId, bedList] : bedsWithOwnersCopy) {
            MARAS_LOG_INFO("  Actor {:08X} has beds=[{}]", actorId, FormatFormIDList(bedList));
        }
        if (bedsWithOwnersCopy.empty()) {
            MARAS_LOG_INFO("  (no beds with owners found)");
        }
    }

    std::string SpatialWorldIndex::GetLocationInfo(const RE::TESObjectCELL* cell) const {
        if (!cell) return "(no cell)";
        const auto* loc = cell->GetLocation();
        if (!loc) return "(no location)";

        const std::string lname = GetFormNameForLog(loc);
        const char* ledid = Utils::GetFormEditorIDCStr(loc);

        std::ostringstream ss;
        ss << "name='" << lname << "' edid='" << ((ledid && ledid[0] != '\0') ? ledid : "(no edid)") << "'";
        return ss.str();
    }

    std::vector<Domain::Household::TravelDestinationCandidate> SpatialWorldIndex::GetInnDestinations() const {
        std::shared_lock lock(m_mutex);
        return m_innDestinations;
    }

}  // namespace MARAS
