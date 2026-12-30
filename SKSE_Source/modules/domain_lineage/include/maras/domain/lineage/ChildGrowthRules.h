#pragma once

#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldTables.h"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace MARAS::Domain::Lineage {

    using Foundation::ActorId;
    using Foundation::SkillType;
    using Foundation::SocialClass;

    enum class SkillIndex : std::uint8_t {
        OneHanded = 0,
        TwoHanded = 1,
        Archery = 2,
        Block = 3,
        Smithing = 4,
        HeavyArmor = 5,
        LightArmor = 6,
        Pickpocket = 7,
        Lockpicking = 8,
        Sneak = 9,
        Alchemy = 10,
        Speech = 11,
        Alteration = 12,
        Conjuration = 13,
        Destruction = 14,
        Illusion = 15,
        Restoration = 16,
        Enchanting = 17,
        _Count = 18
    };

    struct SkillGrantSpec {
        SkillIndex skill{ SkillIndex::OneHanded };
        float bonus{ 0.0f };
    };

    struct ParentLineageInput {
        ActorId actorId{};
        std::uint16_t level{ 1 };
        std::array<SkillIndex, 4> signatureSkills{};
    };

    struct AdultChildRpgInput {
        std::uint16_t playerLevel{ 10 };
        std::array<float, 18> racialSkillBoosts{};
        std::array<std::uint8_t, 18> bioSkillBonuses{};
        std::array<std::uint8_t, 18> guardianSkillBonuses{};
        std::span<const SkillGrantSpec> classSkills{};
        std::span<const SkillGrantSpec> daedricSkills{};
        std::array<float, 3> classHmsWeights{ 0.50f, 0.25f, 0.25f };
        std::span<const SkillType> bioParentSkillTypes{};
        float daedricBonusHealth{ 0.0f };
        float daedricBonusMagicka{ 0.0f };
        float daedricBonusStamina{ 0.0f };
        bool hasBeastblood{ false };
        std::span<const float> guardianConfidences{};
        std::span<const float> guardianMoralities{};
        float classMinConfidence{ 2.0f };
        float classMoralityOverride{ -1.0f };
    };

    struct AdultChildRpgBuild {
        std::uint16_t effectiveLevel{ 10 };
        std::array<std::uint8_t, 18> skills{};
        std::uint16_t health{ 100 };
        std::uint16_t magicka{ 100 };
        std::uint16_t stamina{ 100 };
        std::uint8_t aggression{ 1 };  // RE::ACTOR_AGGRESSION::kAggressive
        std::uint8_t confidence{ 2 };  // RE::ACTOR_CONFIDENCE::kAverage
        std::uint8_t assistance{ 2 };  // RE::ACTOR_ASSISTANCE::kHelpsFriends
        std::uint8_t morality{ 3 };    // NoCrime

        bool operator==(const AdultChildRpgBuild&) const = default;
    };

    enum class MorwhaSpawnDonorMode : std::uint8_t {
        ZeroDonorProcedural = 0,
        OneDonorRelative = 1,
        TwoDonorOffspring = 2
    };

    struct MorwhaSpawnPlan {
        MorwhaSpawnDonorMode donorMode{ MorwhaSpawnDonorMode::ZeroDonorProcedural };
        Foundation::FormRawId donorA{};
        Foundation::FormRawId donorB{};
        bool useGrowUpFromChild{ false };
        Foundation::FormRawId growUpSourceChild{};

        bool operator==(const MorwhaSpawnPlan&) const = default;
    };

    struct ChildRaceFallbackPlan {
        std::array<Foundation::FormRawId, 2> sourceActorIds{};
        std::uint32_t savedVanillaRaceLocalId{ 0u };
        std::array<Foundation::FormRawId, 4> parentActorIds{};
        std::uint8_t sourceActorCount{ 0u };
        std::uint8_t parentActorCount{ 0u };

        bool operator==(const ChildRaceFallbackPlan&) const = default;
    };

    [[nodiscard]] std::optional<SkillIndex> ParseSkillIndex(std::string_view rawSkillName);

    [[nodiscard]] std::array<SkillIndex, 4> GetSignatureSkillsForSkillType(SkillType skillType) noexcept;

    [[nodiscard]] std::array<SkillIndex, 4> ResolveSignatureSkillsFromArray(
        const std::array<float, 18>& baseSkills,
        SkillType fallbackSkillType) noexcept;

    [[nodiscard]] std::array<float, 3> GetHMSWeightsForSkillType(SkillType skillType) noexcept;

    [[nodiscard]] int GetSocialClassRankOrder(SocialClass socialClass) noexcept;

    [[nodiscard]] float NormalizeClassSkillWeight(float rawBonus) noexcept;

    [[nodiscard]] std::uint16_t ComputeEffectiveChildLevel(std::uint16_t playerLevel) noexcept;

    [[nodiscard]] std::uint8_t ComputeBioParentSkillBonus(std::uint16_t parentLevel) noexcept;

    [[nodiscard]] std::uint8_t ComputeGuardianSkillBonus(std::uint16_t guardianLevel) noexcept;

    [[nodiscard]] AdultChildRpgBuild ComputeAdultChildRpgBuild(const AdultChildRpgInput& input) noexcept;

    [[nodiscard]] std::int32_t ComputeAdultChildStartingGold(SocialClass socialClass) noexcept;

    [[nodiscard]] MorwhaSpawnPlan PlanMorwhaChildSpawn(
        Foundation::FormRawId bioMotherFormId,
        Foundation::FormRawId bioFatherFormId,
        Foundation::FormRawId parkedChildRefId = {},
        Foundation::FormRawId parkedChildBaseId = {},
        bool isAdultStage = false) noexcept;

    [[nodiscard]] std::uint32_t FmrRaceIndexToVanillaSkyrimRaceLocalId(std::uint8_t fmrRaceIndex) noexcept;

    [[nodiscard]] ChildRaceFallbackPlan PlanChildRaceFallback(const State::ChildRecord& record) noexcept;

    [[nodiscard]] bool ShouldParkPhysicalChildForTraining(
        std::uint32_t childRefId,
        bool morwhaAvailable) noexcept;

    void EvaluateChildBioLineageAtBirth(
        State::ChildRecord& record,
        const ParentLineageInput* bioMother,
        const ParentLineageInput* bioFather) noexcept;

    void EvaluateChildGuardianLineageAtGraduation(
        State::ChildRecord& record,
        const ParentLineageInput* bioMother,
        const ParentLineageInput* bioFather,
        std::span<const ParentLineageInput> guardians,
        std::span<const std::string> completedDaedricBlessingIds);

}  // namespace MARAS::Domain::Lineage
