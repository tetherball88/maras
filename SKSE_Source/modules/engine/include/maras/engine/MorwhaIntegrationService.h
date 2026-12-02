#pragma once

#include "RE/Skyrim.h"
#include "maras/domain/lineage/ChildGrowthRules.h"

#include <array>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace MARAS {

    inline constexpr RE::FormID kMorwhaClearFormId = 0xFFFFFFFFu;

    enum class MorwhaAgeBracket : std::uint8_t {
        Auto = 0,
        YoungAdult = 1,
        Mature = 2,
        MiddleAged = 3,
        Elder = 4,
        Child = 5
    };

    struct MorwhaFactionRankSpec {
        RE::FormID factionFormId{ 0 };
        std::int8_t rank{ 0 };
    };

    struct MorwhaArchetypeSpec {
        RE::FormID voiceTypeFormId{ 0 };
        RE::FormID npcClassFormId{ 0 };
        RE::FormID combatStyleFormId{ 0 };
        RE::FormID defaultOutfitFormId{ 0 };
        RE::FormID sleepOutfitFormId{ 0 };
        RE::FormID crimeFactionFormId{ 0 };
        RE::FormID faceTextureSetFormId{ 0 };
    };

    struct MorwhaAiSpec {
        std::int8_t aggression{ -1 };
        std::int8_t confidence{ -1 };
        std::int8_t assistance{ -1 };
        std::int8_t morality{ -1 };
        std::int8_t isProtected{ -1 };
        std::int8_t isEssential{ -1 };
    };

    struct MorwhaStatsSpec {
        std::uint16_t level{ 0 };
        std::uint16_t calcLevelMin{ 0 };
        std::uint16_t calcLevelMax{ 0 };
        std::int8_t autoCalcStats{ -1 };
        std::int8_t pcLevelMult{ -1 };
        std::uint16_t health{ 0 };
        std::uint16_t magicka{ 0 };
        std::uint16_t stamina{ 0 };
        std::array<std::uint8_t, 18> skills{};
        bool replacePerks{ false };
        bool replaceSpells{ false };
        bool replaceFactions{ false };
        std::vector<RE::FormID> perkFormIds{};
        std::vector<RE::FormID> spellFormIds{};
        std::vector<MorwhaFactionRankSpec> factions{};
    };

    struct MorwhaSpawnRequest {
        Domain::Lineage::MorwhaSpawnDonorMode donorMode{ Domain::Lineage::MorwhaSpawnDonorMode::ZeroDonorProcedural };
        std::int8_t targetSex{ -1 };  // 0=Male, 1=Female, -1=Random
        MorwhaAgeBracket ageBracket{ MorwhaAgeBracket::Auto };
        bool forcePersist{ true };
        RE::FormID anchorRefFormId{ 0 };
        RE::FormID raceFormId{ 0 };
        RE::FormID donorAFormId{ 0 };
        RE::FormID donorBFormId{ 0 };
        std::uint64_t seed{ 0 };
        std::string displayName{};
        std::string slotKeyPrefix{};
        std::optional<MorwhaArchetypeSpec> archetype{};
        std::optional<MorwhaAiSpec> ai{};
        std::optional<MorwhaStatsSpec> stats{};
    };

    struct MorwhaGrowUpRequest {
        RE::FormID childFormId{ 0 };
        RE::FormID anchorRefFormId{ 0 };
        RE::FormID parentAFormId{ 0 };
        RE::FormID parentBFormId{ 0 };
        RE::FormID raceFormId{ 0 };
        MorwhaAgeBracket ageBracket{ MorwhaAgeBracket::YoungAdult };
        bool replaceChild{ true };
        bool forcePersist{ true };
        std::uint64_t seed{ 0 };
        std::string displayName{};
        std::string slotKeyPrefix{};
        std::optional<MorwhaArchetypeSpec> archetype{};
        std::optional<MorwhaAiSpec> ai{};
        std::optional<MorwhaStatsSpec> stats{};
    };

    struct MorwhaUpdateRequest {
        RE::FormID targetActorFormId{ 0 };
        MorwhaAgeBracket ageBracket{ MorwhaAgeBracket::Auto };
        std::int8_t forcePersist{ -1 };
        bool refreshOutfit{ false };
        std::string displayName{};
        std::optional<MorwhaArchetypeSpec> archetype{};
        std::optional<MorwhaAiSpec> ai{};
        std::optional<MorwhaStatsSpec> stats{};
    };

    struct MorwhaSpawnOutcome {
        bool success{ false };
        RE::FormID actorFormId{ 0 };
        RE::FormID baseNpcFormId{ 0 };
        RE::FormID resolvedRaceFormId{ 0 };
        std::uint8_t resolvedSex{ 0 };
        MorwhaAgeBracket resolvedAgeBracket{ MorwhaAgeBracket::YoungAdult };
        std::string slotKey{};
    };

    struct MorwhaHeritageSnapshot {
        bool isMorwhaMortal{ false };
        bool isMixedHeritage{ false };
        std::uint8_t chimeraTier{ 0 };  // 0=None, 1=Tier1Dominant, 2=Tier2Hybrid
        RE::FormID primaryRaceFormId{ 0 };
        RE::FormID secondaryRaceFormId{ 0 };
        std::string primaryRace{};
        std::string secondaryRace{};
        std::string groupPair{};
        std::string racePair{};
        std::string lineageLabel{};
        std::string loreName{};
    };

    /**
     * MorwhaIntegrationService
     * ------------------------
     * Optional zero-link runtime client for MORWHA.dll Public C ABI v1.
     * Binds exports lazily via GetModuleHandleW(L"MORWHA.dll") + GetProcAddress and
     * exposes clean MARAS C++ request/outcome structs for child/adult spawning,
     * GrowUpMortal maturation, in-place RPG/name sync, and heritage queries.
     */
    class MorwhaIntegrationService {
    public:
        static MorwhaIntegrationService& GetSingleton();

        MorwhaIntegrationService(const MorwhaIntegrationService&) = delete;
        MorwhaIntegrationService& operator=(const MorwhaIntegrationService&) = delete;

        // Returns true if MORWHA.dll v1 is loaded and MORWHA_IsReady() reports true.
        [[nodiscard]] bool IsAvailable();

        // Returns true if targetFormId (live Actor or base TESNPC) is registered with MORWHA.
        [[nodiscard]] bool IsMorwhaMortal(RE::FormID targetFormId);

        // Queries MORWHA mixed-heritage / lore-name metadata for a live Actor or base TESNPC.
        [[nodiscard]] std::optional<MorwhaHeritageSnapshot> QueryHeritage(RE::FormID targetFormId);

        // Main-thread world spawn calls into MORWHA.dll.
        [[nodiscard]] MorwhaSpawnOutcome SpawnMortal(const MorwhaSpawnRequest& request);
        [[nodiscard]] MorwhaSpawnOutcome GrowUpMortal(const MorwhaGrowUpRequest& request);
        [[nodiscard]] bool UpdateMortal(const MorwhaUpdateRequest& request);
        [[nodiscard]] bool UpdateMortalDisplayName(RE::FormID targetActorFormId, std::string_view newName);

    private:
        MorwhaIntegrationService() = default;
        ~MorwhaIntegrationService() = default;

        bool EnsureBound();

        struct ApiTable;
        std::once_flag bindOnce_{};
        bool bound_{ false };
        ApiTable* api_{ nullptr };
    };

}  // namespace MARAS
