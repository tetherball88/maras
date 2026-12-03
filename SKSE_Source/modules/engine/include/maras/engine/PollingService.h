#pragma once

#include "maras/engine/EngineLogging.h"

#include <chrono>
#include <cstdint>
#include <unordered_set>

namespace MARAS {

    class PollingService {
    public:
        using FormID = RE::FormID;
        using TimePoint = std::chrono::steady_clock::time_point;

        static PollingService& GetSingleton();

        // Initialize the service and start polling
        // Can be called multiple times (e.g., on game load) to reset state
        void Initialize();

        // Shutdown the service
        void Shutdown();

        // Update loop - call this periodically (e.g., from a game event hook)
        void Update();

        // Get current teammates from SpatialSnapshotStore (exposed for external callers)
        std::unordered_set<FormID> GetCurrentTeammates();

    private:
        PollingService() = default;

        // Polling logic
        void PublishSpatialSnapshot();
        void CheckTeammateChanges();
        void CheckDayChanged();
        void CheckHourChanged();
        void CheckPlayerLevelChanged();
        void SanitizePlayerFactions();

        // Get current in-game day
        float GetCurrentGameDay();

        // Send events
        void SendTeammateChangeEvent(const std::unordered_set<FormID>& added,
                                     const std::unordered_set<FormID>& removed);
        void SendDayChangeEvent(float newDay);

        // Timing
        TimePoint lastFastTick_{};
        TimePoint lastSpatialSnapshot_{};
        TimePoint lastTeammateCheck_{};
        TimePoint lastDayCheck_{};
        TimePoint lastChildOrderCheck_{};

        // State tracking
        std::unordered_set<FormID> previousTeammates_;
        float previousGameDay_ = -1.0f;
        int previousGameHour_ = -1;
        std::uint16_t previousPlayerLevel_ = 0;

        // Intervals (in milliseconds)
        static constexpr std::chrono::milliseconds kSpatialSnapshotInterval{ 500 };   // 2 Hz
        static constexpr std::chrono::milliseconds kTeammateCheckInterval{ 15000 };  // 15 seconds
        static constexpr std::chrono::milliseconds kDayCheckInterval{ 5000 };        // 5 seconds
        static constexpr std::chrono::milliseconds kChildOrderCheckInterval{ 5000 }; // 5 seconds

        bool initialized_ = false;
    };

}  // namespace MARAS
