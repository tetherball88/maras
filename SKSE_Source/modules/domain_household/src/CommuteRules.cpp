#include "maras/domain/household/CommuteRules.h"

#include <cmath>

namespace MARAS::Domain::Household {

    namespace {

        [[nodiscard]] float NormalizeGameHour(float rawHour) noexcept {
            if (!std::isfinite(rawHour)) {
                return 12.0f;
            }
            float h = std::fmod(rawHour, 24.0f);
            if (h < 0.0f) {
                h += 24.0f;
            }
            return h;
        }

    }  // namespace

    bool IsCommuteOffWorkWindow(float gameHour) noexcept {
        const float h = NormalizeGameHour(gameHour);
        return h >= kCommuteOffWorkStartHour || h < kCommuteOffWorkEndHour;
    }

    CommutePackageDecision EvaluateCommutePackageDecision(const CommutePackageInput& input) noexcept {
        // Explicit merchant / vendor / services packages always run untouched
        // (essential for shopkeepers like Arcadia or Belethor whose shop shares a cell with their bed).
        if (input.isWorkOrServicesPackage) {
            return CommutePackageDecision::AllowVanillaRoutine;
        }

        // Sleep packages always redirect to the assigned player house in their home city.
        if (input.isSleepPackage) {
            return CommutePackageDecision::InterceptToPlayerHome;
        }

        // Non-work packages targeting their old personal residence:
        // - If they have distinct work/out-of-house packages, treat old-home lounging as off-work -> player house.
        // - If they are a homebody with no distinct work schedule, fall back to the 19:00-08:00 off-work window.
        if (input.targetsOldHome) {
            if (input.hasDistinctWorkPackages || IsCommuteOffWorkWindow(input.gameHour)) {
                return CommutePackageDecision::InterceptToPlayerHome;
            }
            return CommutePackageDecision::AllowVanillaRoutine;
        }

        // Authentic daytime/evening city packages (market, tavern, temple, patrol, forge, etc.) run untouched.
        return CommutePackageDecision::AllowVanillaRoutine;
    }

}  // namespace MARAS::Domain::Household
