#pragma once

#include "RE/Skyrim.h"

#include <mutex>
#include <string>
#include <unordered_map>

namespace MARAS::App {

    class SpouseOutingCoordinator {
    public:
        static SpouseOutingCoordinator& GetSingleton();

        void OnHourChanged(float currentGameHour, float currentGameDay);
        void CancelOutingForActor(RE::FormID spouseId);
        void Revert();

        [[nodiscard]] std::string GetActiveOutingName(RE::FormID spouseId) const;
        [[nodiscard]] RE::FormID GetActiveOutingMarker(RE::FormID spouseId) const;

    private:
        struct ActiveOuting {
            RE::FormID markerId{ 0 };
            std::string poiName{};
            float endGameDay{ -1.0f };
        };

        SpouseOutingCoordinator() = default;
        ~SpouseOutingCoordinator() = default;
        SpouseOutingCoordinator(const SpouseOutingCoordinator&) = delete;
        SpouseOutingCoordinator& operator=(const SpouseOutingCoordinator&) = delete;

        mutable std::mutex mutex_{};
        std::unordered_map<RE::FormID, ActiveOuting> activeOutings_{};
        std::unordered_map<RE::FormID, float> lastOutingEndDay_{};
    };

}  // namespace MARAS::App
