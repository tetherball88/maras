#pragma once

#include "maras/foundation/DomainEnums.h"

#include "RE/Skyrim.h"

#include <cstdint>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace MARAS::Engine {

    struct CityPoi {
        RE::FormID settlementId{ 0 };
        RE::FormID markerId{ 0 };
        RE::FormID locationId{ 0 };
        std::string name{};
        Foundation::CityPoiCategory category{ Foundation::CityPoiCategory::Market };
        bool isOutdoor{ false };
        bool isCurated{ false };
    };

    class CityPoiIndex {
    public:
        static CityPoiIndex& GetSingleton();

        void BuildIndex(std::string_view yamlDir = "Data/SKSE/Plugins/MARAS/cityPois");
        void Clear();

        [[nodiscard]] std::vector<CityPoi> GetPoisForSettlement(RE::FormID settlementId) const;
        [[nodiscard]] std::optional<CityPoi> FindPoiByMarker(RE::FormID markerId) const;

        [[nodiscard]] static const char* CategoryToString(Foundation::CityPoiCategory category) noexcept;
        [[nodiscard]] static std::optional<Foundation::CityPoiCategory> ParseCategory(std::string_view text) noexcept;

    private:
        CityPoiIndex() = default;
        ~CityPoiIndex() = default;
        CityPoiIndex(const CityPoiIndex&) = delete;
        CityPoiIndex& operator=(const CityPoiIndex&) = delete;

        void LoadCuratedYamlFiles(
            std::string_view yamlDir,
            std::unordered_map<RE::FormID, std::vector<CityPoi>>& bySettlement,
            std::unordered_map<RE::FormID, CityPoi>& byMarker);

        mutable std::shared_mutex mutex_{};
        std::unordered_map<RE::FormID, std::vector<CityPoi>> poisBySettlement_{};
        std::unordered_map<RE::FormID, CityPoi> poisByMarker_{};
    };

}  // namespace MARAS::Engine
