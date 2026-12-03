#pragma once

#include <cstdint>

namespace MARAS::Domain::Household {

    enum class CommutePackageDecision : std::uint8_t {
        AllowVanillaRoutine = 0,
        InterceptToPlayerHome = 1
    };

    struct CommutePackageInput {
        bool isWorkOrServicesPackage{ false };
        bool isSleepPackage{ false };
        bool targetsOldHome{ false };
        bool hasDistinctWorkPackages{ false };
        float gameHour{ 12.0f };
    };

    inline constexpr float kCommuteOffWorkStartHour = 19.0f;
    inline constexpr float kCommuteOffWorkEndHour = 8.0f;

    [[nodiscard]] bool IsCommuteOffWorkWindow(float gameHour) noexcept;

    [[nodiscard]] CommutePackageDecision EvaluateCommutePackageDecision(
        const CommutePackageInput& input) noexcept;

}  // namespace MARAS::Domain::Household
