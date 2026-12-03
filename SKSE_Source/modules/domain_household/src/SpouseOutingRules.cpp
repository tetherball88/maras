#include "maras/domain/household/SpouseOutingRules.h"

#include <algorithm>
#include <cmath>

namespace MARAS::Domain::Household {

    namespace {

        [[nodiscard]] float NormalizeHour(float rawHour) noexcept {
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

    float ComputeOutingPoiWeight(
        Foundation::CityPoiCategory category,
        Foundation::SocialClass socialClass,
        Foundation::SkillType skillType,
        Foundation::Temperament temperament) noexcept {
        float weight = 1.0f;

        // Social Class preferences
        switch (socialClass) {
            case Foundation::SocialClass::Religious:
                if (category == Foundation::CityPoiCategory::Temple) weight *= 3.0f;
                if (category == Foundation::CityPoiCategory::Plaza) weight *= 1.4f;
                break;
            case Foundation::SocialClass::Nobles:
            case Foundation::SocialClass::Rulers:
                if (category == Foundation::CityPoiCategory::Castle) weight *= 2.5f;
                if (category == Foundation::CityPoiCategory::Plaza) weight *= 2.0f;
                if (category == Foundation::CityPoiCategory::Shop) weight *= 1.6f;
                break;
            case Foundation::SocialClass::Wealthy:
                if (category == Foundation::CityPoiCategory::Shop) weight *= 2.2f;
                if (category == Foundation::CityPoiCategory::Plaza) weight *= 1.8f;
                if (category == Foundation::CityPoiCategory::Castle) weight *= 1.5f;
                break;
            case Foundation::SocialClass::Working:
            case Foundation::SocialClass::Poverty:
            case Foundation::SocialClass::Outcast:
                if (category == Foundation::CityPoiCategory::Tavern) weight *= 2.2f;
                if (category == Foundation::CityPoiCategory::Market) weight *= 2.0f;
                if (category == Foundation::CityPoiCategory::Pier) weight *= 1.8f;
                break;
            case Foundation::SocialClass::Middle:
            default:
                if (category == Foundation::CityPoiCategory::Market) weight *= 1.6f;
                if (category == Foundation::CityPoiCategory::Shop) weight *= 1.5f;
                if (category == Foundation::CityPoiCategory::Tavern) weight *= 1.4f;
                break;
        }

        // Skill Type preferences
        switch (skillType) {
            case Foundation::SkillType::Mage:
                if (category == Foundation::CityPoiCategory::Guild) weight *= 2.4f;
                if (category == Foundation::CityPoiCategory::Temple) weight *= 1.5f;
                break;
            case Foundation::SkillType::Craftsman:
                if (category == Foundation::CityPoiCategory::Market) weight *= 2.2f;
                if (category == Foundation::CityPoiCategory::Shop) weight *= 2.0f;
                break;
            case Foundation::SkillType::Rogue:
            case Foundation::SkillType::Ranger:
                if (category == Foundation::CityPoiCategory::Pier) weight *= 2.0f;
                if (category == Foundation::CityPoiCategory::Tavern) weight *= 2.0f;
                break;
            case Foundation::SkillType::Orator:
                if (category == Foundation::CityPoiCategory::Tavern) weight *= 2.0f;
                if (category == Foundation::CityPoiCategory::Plaza) weight *= 2.0f;
                if (category == Foundation::CityPoiCategory::Market) weight *= 1.8f;
                break;
            case Foundation::SkillType::Warrior:
            default:
                if (category == Foundation::CityPoiCategory::Tavern) weight *= 1.6f;
                if (category == Foundation::CityPoiCategory::Castle) weight *= 1.4f;
                break;
        }

        // Temperament preferences
        switch (temperament) {
            case Foundation::Temperament::Romantic:
                if (category == Foundation::CityPoiCategory::Plaza) weight *= 2.0f;
                if (category == Foundation::CityPoiCategory::Pier) weight *= 1.8f;
                break;
            case Foundation::Temperament::Independent:
                if (category == Foundation::CityPoiCategory::Pier) weight *= 1.8f;
                if (category == Foundation::CityPoiCategory::Guild) weight *= 1.6f;
                break;
            case Foundation::Temperament::Proud:
                if (category == Foundation::CityPoiCategory::Castle) weight *= 2.0f;
                if (category == Foundation::CityPoiCategory::Shop) weight *= 1.5f;
                break;
            case Foundation::Temperament::Humble:
                if (category == Foundation::CityPoiCategory::Market) weight *= 1.5f;
                if (category == Foundation::CityPoiCategory::Temple) weight *= 1.5f;
                break;
            case Foundation::Temperament::Jealous:
            default:
                break;
        }

        return weight;
    }

    OutingTickDecision EvaluateSpouseOutingTick(
        const OutingActorContext& ctx,
        std::span<const OutingPoiCandidate> pois,
        Foundation::IRng& rng) noexcept {
        OutingTickDecision decision{};
        const float hour = NormalizeHour(ctx.currentGameHour);

        if (ctx.hasActiveOuting) {
            const bool pastEveningCutoff = (hour < kOutingStartHour || hour >= kOutingEndHour);
            const bool durationElapsed =
                (ctx.activeOutingEndGameDay >= 0.0f && ctx.currentGameDay >= ctx.activeOutingEndGameDay);
            if (pastEveningCutoff || durationElapsed) {
                decision.action = OutingTickAction::EndOuting;
            }
            return decision;
        }

        // Only start daytime outings between 09:00 and 17:00 so they finish before evening (19:00)
        if (hour < kOutingStartHour || hour > kOutingLatestStartHour) {
            return decision;
        }
        if (pois.empty()) {
            return decision;
        }
        if (ctx.lastOutingEndGameDay >= 0.0f &&
            (ctx.currentGameDay - ctx.lastOutingEndGameDay) < kOutingCooldownDays) {
            return decision;
        }

        if (rng.NextFloat(0.0f, 1.0f) >= kOutingHourlyStartChance) {
            return decision;
        }

        float totalWeight = 0.0f;
        for (const auto& poi : pois) {
            if (poi.markerId == 0) {
                continue;
            }
            totalWeight += ComputeOutingPoiWeight(
                poi.category, ctx.socialClass, ctx.skillType, ctx.temperament);
        }
        if (totalWeight <= 0.0f) {
            return decision;
        }

        float roll = rng.NextFloat(0.0f, totalWeight);
        std::uint32_t chosenMarker = 0;
        for (const auto& poi : pois) {
            if (poi.markerId == 0) {
                continue;
            }
            const float w = ComputeOutingPoiWeight(
                poi.category, ctx.socialClass, ctx.skillType, ctx.temperament);
            chosenMarker = poi.markerId;
            if (roll <= w) {
                break;
            }
            roll -= w;
        }
        if (chosenMarker == 0) {
            return decision;
        }

        const float maxAllowedHours = std::max(1.0f, kOutingEndHour - hour);
        const float rawDuration = rng.NextFloat(kOutingMinDurationHours, kOutingMaxDurationHours);
        const float durationHours = std::min(rawDuration, maxAllowedHours);

        decision.action = OutingTickAction::StartOuting;
        decision.targetMarkerId = chosenMarker;
        decision.endGameDay = ctx.currentGameDay + (durationHours / 24.0f);
        return decision;
    }

}  // namespace MARAS::Domain::Household
