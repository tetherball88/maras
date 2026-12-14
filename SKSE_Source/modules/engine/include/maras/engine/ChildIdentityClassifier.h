#pragma once

#include "RE/Skyrim.h"

#include <atomic>
#include <unordered_set>

namespace MARAS {

    /**
     * Read-only child race & actor identity classifier.
     *
     * Recognizes standard RACE_DATA::Flag::kChild races and child races/NPCs whose kChild flag
     * was stripped by Playable-Child / Killable-Child mods using direct Skyrim engine facts only,
     * without mutating any TESRace record flags or walking armor/headpart graphs.
     */
    class ChildIdentityClassifier {
    public:
        static ChildIdentityClassifier& GetSingleton() noexcept;

        // Scans loaded TESRace records once at kDataLoaded (after FormCache::Initialize,
        // before SpatialWorldIndex::BuildIndex) and publishes an immutable lock-free lookup set.
        void InitializeAtDataLoaded();

        [[nodiscard]] bool IsEffectiveChildRace(const RE::TESRace* race) const noexcept;
        [[nodiscard]] bool IsEffectiveChild(const RE::TESNPC* base) const noexcept;
        [[nodiscard]] bool IsEffectiveChild(const RE::Actor* actor) const noexcept;
        [[nodiscard]] bool IsAdoptableChildCandidate(
            const RE::TESNPC* base,
            const RE::TESObjectREFR* refr = nullptr) const noexcept;

    private:
        ChildIdentityClassifier() = default;
        ~ChildIdentityClassifier() = default;
        ChildIdentityClassifier(const ChildIdentityClassifier&) = delete;
        ChildIdentityClassifier& operator=(const ChildIdentityClassifier&) = delete;

        [[nodiscard]] bool IsChildVoiceType(const RE::BGSVoiceType* voice) const noexcept;
        [[nodiscard]] bool IsChildClass(const RE::TESClass* npcClass) const noexcept;
        [[nodiscard]] bool EvaluateRaceDirect(const RE::TESRace* race) const noexcept;
        [[nodiscard]] bool EvaluateNpcWithRace(
            const RE::TESNPC* base,
            const RE::TESRace* effectiveRace,
            bool liveInAdoptableFaction) const noexcept;

        std::atomic<bool> initialized_{ false };
        std::unordered_set<RE::FormID> effectiveChildRaceIds_{};

        RE::BGSVoiceType* maleChildVoice_{ nullptr };
        RE::BGSVoiceType* femaleChildVoice_{ nullptr };
        RE::TESClass* childClass_{ nullptr };
        RE::TESFaction* adoptableFaction_{ nullptr };
    };

    [[nodiscard]] inline bool IsEffectiveChildRace(const RE::TESRace* race) noexcept {
        return ChildIdentityClassifier::GetSingleton().IsEffectiveChildRace(race);
    }

    [[nodiscard]] inline bool IsEffectiveChild(const RE::TESNPC* base) noexcept {
        return ChildIdentityClassifier::GetSingleton().IsEffectiveChild(base);
    }

    [[nodiscard]] inline bool IsEffectiveChild(const RE::Actor* actor) noexcept {
        return ChildIdentityClassifier::GetSingleton().IsEffectiveChild(actor);
    }

    [[nodiscard]] inline bool IsAdoptableChildCandidate(
        const RE::TESNPC* base,
        const RE::TESObjectREFR* refr = nullptr) noexcept {
        return ChildIdentityClassifier::GetSingleton().IsAdoptableChildCandidate(base, refr);
    }

}  // namespace MARAS
