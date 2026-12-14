#pragma once

#include "RE/Skyrim.h"

#include <atomic>
#include <string>
#include <unordered_set>

namespace MARAS {

    /**
     * Read-only child race & actor identity classifier.
     *
     * Recognizes both standard RACE_DATA::Flag::kChild races and child races whose
     * kChild flag was stripped by Playable-Child / Killable-Child / child overhaul mods,
     * without mutating any TESRace record flags in memory.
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
        [[nodiscard]] bool IsKnownAdultFaceHeadPart(const RE::BGSHeadPart* facePart) const noexcept;
        [[nodiscard]] bool HasAdultBodyOrHeadSignature(const RE::TESRace* race) const noexcept;
        [[nodiscard]] bool DoesArmaTargetCanonicalChildRacesOnly(const RE::TESObjectARMA* arma) const noexcept;
        [[nodiscard]] bool DoesSkinResolveCanonicalChildBodyOnly(
            const RE::TESObjectARMO* skin,
            const RE::TESRace* race) const noexcept;
        [[nodiscard]] bool HasRaceAdultSignature(const RE::TESRace* race) const noexcept;
        [[nodiscard]] bool EvaluateRaceDirect(const RE::TESRace* race) const noexcept;
        [[nodiscard]] bool EvaluateNpcWithRace(
            const RE::TESNPC* base,
            const RE::TESRace* effectiveRace,
            bool liveInAdoptableFaction) const noexcept;

        std::atomic<bool> initialized_{ false };
        std::unordered_set<RE::FormID> effectiveChildRaceIds_{};

        RE::BGSVoiceType* maleChildVoice_{ nullptr };
        RE::BGSVoiceType* femaleChildVoice_{ nullptr };
        RE::TESFaction* adoptableFaction_{ nullptr };
        std::unordered_set<const RE::TESObjectARMO*> canonicalChildCustomSkins_{};
        std::unordered_set<const RE::TESObjectARMO*> sharedAdultSkins_{};
        std::unordered_set<const RE::BGSHeadPart*> adultFaceParts_{};
        std::unordered_set<std::string> adultFaceModels_{};
        std::unordered_set<std::string> adultFaceTris_{};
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
