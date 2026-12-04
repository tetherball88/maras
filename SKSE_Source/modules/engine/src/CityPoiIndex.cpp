#include "maras/engine/CityPoiIndex.h"

#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/FormUtils.h"
#include "maras/foundation/StringUtils.h"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <unordered_set>

namespace MARAS::Engine {

    namespace {

        [[nodiscard]] bool IsSettlementLoc(const RE::BGSLocation* loc, FormCache& fc) noexcept {
            if (!loc) {
                return false;
            }
            if (auto* kw = fc.GetLocTypeCityKeyword(); kw && loc->HasKeyword(kw)) return true;
            if (auto* kw = fc.GetLocTypeTownKeyword(); kw && loc->HasKeyword(kw)) return true;
            if (auto* kw = fc.GetLocTypeSettlementKeyword(); kw && loc->HasKeyword(kw)) return true;
            if (auto* kw = fc.GetLocTypeOrcStrongholdKeyword(); kw && loc->HasKeyword(kw)) return true;
            return false;
        }

        [[nodiscard]] const RE::BGSLocation* FindParentSettlement(const RE::BGSLocation* loc, FormCache& fc) noexcept {
            const RE::BGSLocation* cur = loc;
            int guard = 0;
            while (cur && guard++ < 16) {
                if (IsSettlementLoc(cur, fc)) {
                    return cur;
                }
                cur = cur->parentLoc;
            }
            return nullptr;
        }

        [[nodiscard]] RE::FormID FindCenterMarkerId(const RE::BGSLocation* loc, FormCache& fc) noexcept {
            if (!loc) {
                return 0;
            }
            auto* centerType = fc.GetLocationCenterMarkerRefType();
            if (!centerType) {
                return 0;
            }
            for (const auto& entry : loc->specialRefs) {
                if (entry.type == centerType && entry.refData.refID != 0) {
                    if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(entry.refData.refID)) {
                        if (!ref->IsDeleted() && !ref->IsDisabled()) {
                            return entry.refData.refID;
                        }
                    }
                }
            }
            return 0;
        }

        [[nodiscard]] std::optional<Foundation::CityPoiCategory> ClassifyLocationPoi(
            const RE::BGSLocation* loc,
            FormCache& fc) noexcept {
            if (!loc) {
                return std::nullopt;
            }
            if (auto* kwPh = fc.GetLocTypePlayerHouseKeyword(); kwPh && loc->HasKeyword(kwPh)) {
                return std::nullopt;
            }
            if (auto* kwInn = fc.GetLocTypeInnKeyword(); kwInn && loc->HasKeyword(kwInn)) {
                return Foundation::CityPoiCategory::Tavern;
            }
            if (auto* kwStore = fc.GetLocTypeStoreKeyword(); kwStore && loc->HasKeyword(kwStore)) {
                return Foundation::CityPoiCategory::Shop;
            }
            if (auto* kwTemple = fc.GetLocTypeTempleKeyword(); kwTemple && loc->HasKeyword(kwTemple)) {
                return Foundation::CityPoiCategory::Temple;
            }
            if (auto* kwGuild = fc.GetLocTypeGuildKeyword(); kwGuild && loc->HasKeyword(kwGuild)) {
                return Foundation::CityPoiCategory::Guild;
            }
            if ((fc.GetLocTypeCastleKeyword() && loc->HasKeyword(fc.GetLocTypeCastleKeyword())) ||
                (fc.GetLocTypeStewardsDwellingKeyword() && loc->HasKeyword(fc.GetLocTypeStewardsDwellingKeyword()))) {
                return Foundation::CityPoiCategory::Castle;
            }
            return std::nullopt;
        }

        [[nodiscard]] RE::TESForm* ResolveFormSpec(std::string_view spec) {
            if (spec.empty()) {
                return nullptr;
            }
            const auto pipePos = spec.find('|');
            if (pipePos == std::string_view::npos) {
                return RE::TESForm::LookupByEditorID(std::string{ spec });
            }
            const std::string_view idPart = Foundation::StringUtils::TrimView(spec.substr(0, pipePos));
            const std::string_view pluginPart = Foundation::StringUtils::TrimView(spec.substr(pipePos + 1));
            if (idPart.empty() || pluginPart.empty()) {
                return nullptr;
            }
            RE::FormID localId = 0;
            try {
                localId = static_cast<RE::FormID>(std::stoul(std::string{ idPart }, nullptr, 0));
            } catch (...) {
                return nullptr;
            }
            auto* dh = RE::TESDataHandler::GetSingleton();
            return dh ? dh->LookupForm(localId, pluginPart) : nullptr;
        }

        [[nodiscard]] std::string GetLocationLabel(const RE::BGSLocation* loc) {
            if (!loc) {
                return {};
            }
            if (const char* full = loc->GetFullName(); full && full[0] != '\0') {
                return full;
            }
            if (const char* edid = Utils::GetFormEditorIDCStr(loc); edid && edid[0] != '\0') {
                return edid;
            }
            return {};
        }

    }  // namespace

    CityPoiIndex& CityPoiIndex::GetSingleton() {
        static CityPoiIndex instance;
        return instance;
    }

    const char* CityPoiIndex::CategoryToString(Foundation::CityPoiCategory category) noexcept {
        switch (category) {
            case Foundation::CityPoiCategory::Market: return "market";
            case Foundation::CityPoiCategory::Tavern: return "tavern";
            case Foundation::CityPoiCategory::Shop: return "shop";
            case Foundation::CityPoiCategory::Temple: return "temple";
            case Foundation::CityPoiCategory::Guild: return "guild";
            case Foundation::CityPoiCategory::Pier: return "pier";
            case Foundation::CityPoiCategory::Plaza: return "plaza";
            case Foundation::CityPoiCategory::Castle: return "palace";
            default: return "market";
        }
    }

    std::optional<Foundation::CityPoiCategory> CityPoiIndex::ParseCategory(std::string_view text) noexcept {
        const std::string lower = Foundation::StringUtils::ToLowerStd(Foundation::StringUtils::TrimView(text));
        if (lower == "market") return Foundation::CityPoiCategory::Market;
        if (lower == "tavern" || lower == "inn") return Foundation::CityPoiCategory::Tavern;
        if (lower == "shop" || lower == "store") return Foundation::CityPoiCategory::Shop;
        if (lower == "temple" || lower == "shrine") return Foundation::CityPoiCategory::Temple;
        if (lower == "guild") return Foundation::CityPoiCategory::Guild;
        if (lower == "pier" || lower == "docks" || lower == "harbor") return Foundation::CityPoiCategory::Pier;
        if (lower == "plaza" || lower == "square" || lower == "park") return Foundation::CityPoiCategory::Plaza;
        if (lower == "palace" || lower == "castle" || lower == "keep") return Foundation::CityPoiCategory::Castle;
        return std::nullopt;
    }

    void CityPoiIndex::LoadCuratedYamlFiles(
        std::string_view yamlDir,
        std::unordered_map<RE::FormID, std::vector<CityPoi>>& bySettlement,
        std::unordered_map<RE::FormID, CityPoi>& byMarker) {
        const std::filesystem::path dirPath{ yamlDir };
        std::error_code ec;
        if (!std::filesystem::exists(dirPath, ec) || !std::filesystem::is_directory(dirPath, ec)) {
            return;
        }

        std::vector<std::filesystem::path> files;
        for (const auto& entry : std::filesystem::directory_iterator(dirPath, ec)) {
            if (!entry.is_regular_file(ec)) {
                continue;
            }
            const std::string ext = Foundation::StringUtils::ToLowerStd(entry.path().extension().string());
            if (ext == ".yaml" || ext == ".yml") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());

        std::size_t loadedCount = 0;
        for (const auto& file : files) {
            try {
                const YAML::Node root = YAML::LoadFile(file.string());
                const YAML::Node poisNode = root["pois"];
                if (!poisNode || !poisNode.IsSequence()) {
                    continue;
                }
                for (const auto& node : poisNode) {
                    if (!node.IsMap()) {
                        continue;
                    }
                    const std::string settlementSpec = node["settlement"] ? node["settlement"].as<std::string>() : "";
                    const std::string markerSpec = node["marker"] ? node["marker"].as<std::string>() : "";
                    const std::string name = node["name"] ? node["name"].as<std::string>() : "";
                    const std::string catStr = node["category"] ? node["category"].as<std::string>() : "plaza";
                    const bool isOutdoor = node["isOutdoor"] ? node["isOutdoor"].as<bool>() : true;

                    auto* settlementForm = ResolveFormSpec(settlementSpec);
                    auto* settlementLoc = settlementForm ? settlementForm->As<RE::BGSLocation>() : nullptr;
                    auto* markerForm = ResolveFormSpec(markerSpec);
                    auto* markerRef = markerForm ? markerForm->As<RE::TESObjectREFR>() : nullptr;
                    const auto parsedCat = ParseCategory(catStr);
                    if (!settlementLoc || !markerRef || markerRef->IsDeleted() || !parsedCat.has_value()) {
                        continue;
                    }

                    CityPoi poi{};
                    poi.settlementId = settlementLoc->GetFormID();
                    poi.markerId = markerRef->GetFormID();
                    poi.locationId = settlementLoc->GetFormID();
                    poi.name = !name.empty() ? name : GetLocationLabel(settlementLoc);
                    poi.category = *parsedCat;
                    poi.isOutdoor = isOutdoor;
                    poi.isCurated = true;

                    if (byMarker.contains(poi.markerId)) {
                        continue;
                    }
                    byMarker.emplace(poi.markerId, poi);
                    bySettlement[poi.settlementId].push_back(std::move(poi));
                    ++loadedCount;
                }
            } catch (const std::exception& e) {
                MARAS_LOG_WARN("CityPoiIndex: failed to parse '{}': {}", file.string(), e.what());
            }
        }
        MARAS_LOG_INFO("CityPoiIndex: loaded {} curated city POI(s) from {} file(s)", loadedCount, files.size());
    }

    void CityPoiIndex::BuildIndex(std::string_view yamlDir) {
        auto* dh = RE::TESDataHandler::GetSingleton();
        if (!dh) {
            return;
        }
        auto& fc = FormCache::GetSingleton();

        std::unordered_map<RE::FormID, std::vector<CityPoi>> bySettlement;
        std::unordered_map<RE::FormID, CityPoi> byMarker;

        // 1. Curated YAML POIs first so they take priority and deduplicate against auto-discovered markers
        LoadCuratedYamlFiles(yamlDir, bySettlement, byMarker);

        // 2. Auto-discover indoor/named BGSLocation POIs (Taverns, Shops, Temples, Guilds, Palaces)
        std::size_t autoLocationCount = 0;
        for (auto* loc : dh->GetFormArray<RE::BGSLocation>()) {
            if (!loc) {
                continue;
            }
            const auto catOpt = ClassifyLocationPoi(loc, fc);
            if (!catOpt.has_value()) {
                continue;
            }
            const auto* settlement = FindParentSettlement(loc->parentLoc ? loc->parentLoc : loc, fc);
            if (!settlement || settlement == loc) {
                continue;
            }
            const RE::FormID markerId = FindCenterMarkerId(loc, fc);
            if (markerId == 0 || byMarker.contains(markerId)) {
                continue;
            }

            std::string label = GetLocationLabel(loc);
            if (label.empty()) {
                continue;
            }

            bool isOutdoor = false;
            if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(markerId)) {
                if (auto* cell = ref->GetParentCell()) {
                    isOutdoor = !cell->IsInteriorCell();
                }
            }

            CityPoi poi{};
            poi.settlementId = settlement->GetFormID();
            poi.markerId = markerId;
            poi.locationId = loc->GetFormID();
            poi.name = std::move(label);
            poi.category = *catOpt;
            poi.isOutdoor = isOutdoor;
            poi.isCurated = false;

            byMarker.emplace(markerId, poi);
            bySettlement[poi.settlementId].push_back(std::move(poi));
            ++autoLocationCount;
        }

        // 3. Sort each settlement's POIs stably (curated first, then by category and name)
        for (auto& [sid, list] : bySettlement) {
            (void)sid;
            std::sort(list.begin(), list.end(), [](const CityPoi& a, const CityPoi& b) {
                if (a.isCurated != b.isCurated) return a.isCurated > b.isCurated;
                if (a.category != b.category) return static_cast<int>(a.category) < static_cast<int>(b.category);
                return a.name < b.name;
            });
        }

        const std::size_t settlementCount = bySettlement.size();
        const std::size_t totalPoiCount = byMarker.size();
        {
            std::unique_lock lock(mutex_);
            poisBySettlement_ = std::move(bySettlement);
            poisByMarker_ = std::move(byMarker);
        }

        MARAS_LOG_INFO("CityPoiIndex::BuildIndex: indexed {} POI(s) across {} settlement(s) ({} auto-discovered)",
                       totalPoiCount, settlementCount, autoLocationCount);
    }

    void CityPoiIndex::Clear() {
        std::unique_lock lock(mutex_);
        poisBySettlement_.clear();
        poisByMarker_.clear();
    }

    std::vector<CityPoi> CityPoiIndex::GetPoisForSettlement(RE::FormID settlementId) const {
        if (settlementId == 0) {
            return {};
        }
        std::shared_lock lock(mutex_);
        if (const auto it = poisBySettlement_.find(settlementId); it != poisBySettlement_.end()) {
            return it->second;
        }
        return {};
    }

    std::optional<CityPoi> CityPoiIndex::FindPoiByMarker(RE::FormID markerId) const {
        if (markerId == 0) {
            return std::nullopt;
        }
        std::shared_lock lock(mutex_);
        if (const auto it = poisByMarker_.find(markerId); it != poisByMarker_.end()) {
            return it->second;
        }
        return std::nullopt;
    }

}  // namespace MARAS::Engine
