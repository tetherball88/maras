#pragma once

#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/IRng.h"
#include "maras/foundation/StrongIds.h"

#include <cstdint>
#include <span>

namespace MARAS::Domain::Household {

    inline constexpr float kOutingStartHour = 9.0f;
    inline constexpr float kOutingLatestStartHour = 17.0f;
    inline constexpr float kOutingEndHour = 19.0f;
    inline constexpr float kOutingMinDurationHours = 2.0f;
    inline constexpr float kOutingMaxDurationHours = 4.0f;
    inline constexpr float kOutingCooldownDays = 0.25f;
    inline constexpr float kOutingHourlyStartChance = 0.28f;

    struct OutingPoiCandidate {
        std::uint32_t markerId{ 0 };
        Foundation::CityPoiCategory category{ Foundation::CityPoiCategory::Market };
        bool isOutdoor{ false };
    };

    struct OutingActorContext {
        Foundation::ActorId spouseId{};
        Foundation::SocialClass socialClass{ Foundation::SocialClass::Middle };
        Foundation::SkillType skillType{ Foundation::SkillType::Warrior };
        Foundation::Temperament temperament{ Foundation::Temperament::Humble };
        float currentGameHour{ 12.0f };
        float currentGameDay{ 0.0f };
        float lastOutingEndGameDay{ -99.0f };
        bool hasActiveOuting{ false };
        float activeOutingEndGameDay{ -1.0f };
    };

    enum class OutingTickAction : std::uint8_t {
        NoChange = 0,
        StartOuting = 1,
        EndOuting = 2
    };

    struct OutingTickDecision {
        OutingTickAction action{ OutingTickAction::NoChange };
        std::uint32_t targetMarkerId{ 0 };
        float endGameDay{ -1.0f };
    };

    [[nodiscard]] float ComputeOutingPoiWeight(
        Foundation::CityPoiCategory category,
        Foundation::SocialClass socialClass,
        Foundation::SkillType skillType,
        Foundation::Temperament temperament) noexcept;

    [[nodiscard]] OutingTickDecision EvaluateSpouseOutingTick(
        const OutingActorContext& ctx,
        std::span<const OutingPoiCandidate> pois,
        Foundation::IRng& rng) noexcept;

}  // namespace MARAS::Domain::Household
