#pragma once

#include "RE/Skyrim.h"
#include "maras/domain/lineage/ChildGrowthRules.h"
#include "maras/engine/MorwhaIntegrationService.h"
#include "maras/state/WorldState.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace MARAS {

    /**
     * ChildRpgSpecBuilder
     * -------------------
     * Shared engine-layer RPG spec resolver for Stage 4 adult children.
     * Used by both the MORWHA spawn/update path (passing real plugin TESClass/combatStyle/outfit/
     * AI/stats/perks/spells/factions via MORWHA_PublicAPI) and the legacy FMR/BF fallback path
     * in ChildVisualReconciler so both paths share identical 3-pillar math and perk qualification.
     */
    class ChildRpgSpecBuilder {
    public:
        [[nodiscard]] static std::int32_t ResolveTrainingClassIndex(const State::ChildRecord& record);

        // Resolves the unmodified plugin RE::TESClass* from the training catalog (safe for MORWHA_ArchetypeParams).
        [[nodiscard]] static RE::TESClass* ResolveRawPluginClass(std::int32_t classIndex);

        [[nodiscard]] static Foundation::SkillType ResolveActorEffectiveSkillType(
            const State::WorldStateSnapshot& worldSnap,
            RE::FormID actorId);

        [[nodiscard]] static std::uint16_t GetEffectiveChildLevel();

        // Computes inherited socialClass, skillType, temperament, and isRegisteredAdult=true.
        [[nodiscard]] static State::ActorProfileRecord BuildAdultActorProfile(
            const State::WorldStateSnapshot& worldSnap,
            const State::ChildRecord& record,
            RE::FormID childId,
            RE::FormID baseNpcId);

        // Evaluates pure Domain::Lineage::ComputeAdultChildRpgBuild with live racial boosts,
        // bio/guardian snapshots, class weights, Daedric blessings, Beastblood, and guardian AI.
        [[nodiscard]] static Domain::Lineage::AdultChildRpgBuild ComputeAdultRpgBuild(
            const State::WorldStateSnapshot& worldSnap,
            const State::ChildRecord& record,
            const RE::TESRace* childRace);

        // Evaluates class perk conditions against `build` (and live actor/npc if provided),
        // merges Daedric blessing perks, and strips lower ranks superseded in a nextPerk chain.
        [[nodiscard]] static std::vector<RE::BGSPerk*> CollectQualifiedAdultPerks(
            RE::Actor* actor,
            const RE::TESNPC* npc,
            const Domain::Lineage::AdultChildRpgBuild& build,
            const State::ChildRecord& record,
            std::size_t* outQualifiedClassCount = nullptr,
            std::size_t* outTotalClassCount = nullptr,
            std::size_t* outBlessingCount = nullptr);

        [[nodiscard]] static std::vector<RE::SpellItem*> CollectAdultSpells(
            const State::ChildRecord& record,
            std::size_t* outClassCount = nullptr,
            std::size_t* outDaedricCount = nullptr);

        [[nodiscard]] static std::vector<MorwhaFactionRankSpec> CollectMorwhaAdultFactions(
            const State::ChildRecord& record);

        // Builds full MORWHA archetype, AI (isProtected=1, isEssential=0), and stats/perks/spells/factions
        // payloads for initial Stage 4 SpawnMortal or GrowUpMortal.
        static void BuildMorwhaAdultSpawnSpecs(
            const State::WorldStateSnapshot& worldSnap,
            const State::ChildRecord& record,
            const RE::TESRace* expectedRace,
            MorwhaArchetypeSpec& outArchetype,
            MorwhaAiSpec& outAi,
            MorwhaStatsSpec& outStats,
            Domain::Lineage::AdultChildRpgBuild* outBuild = nullptr);

        // Pushes exact resolved-race level, HMS, 18 skills, and qualified perks to an existing
        // MORWHA Stage 4 adult via MORWHA_UpdateMortal (used post-spawn and on player level-up).
        static bool SyncMorwhaAdultStatsAndPerks(
            RE::Actor* actor,
            State::ChildRecord& record,
            bool forceSync = false);
    };

}  // namespace MARAS
