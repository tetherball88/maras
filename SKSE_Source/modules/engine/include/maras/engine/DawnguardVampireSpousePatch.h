#pragma once

#include <RE/Skyrim.h>

#include <array>
#include <cstdint>
#include <mutex>
#include <unordered_set>
#include <vector>

namespace MARAS::Engine {

    // Runtime zero-ESP integration for Dawnguard's "The Gift" (DLC1RV06):
    //   1. Makes DLC1RV06 repeatable for polygamy (DLC1RV06DoOnce >= 0) in memory at kDataLoaded.
    //   2. Splices an OR check for M.A.R.A.S Married spouses (GetFactionRank(TTM_TrackedNpcs) == 2)
    //      into DLC1RV06's Spouse alias and DLC1VampireTurnThankTopic (00B53A:Dawnguard.esm),
    //      plus prepends NotInFaction(DLC1PlayerTurnedVampire) on the Spouse alias so turned spouses
    //      are never selected twice.
    //   3. Listens for DLC1RV06 stage 255 completion to apply DLC1PlayerTurnedVampire, vampire spells,
    //      and ActorTypeUndead / Vampire keywords without overriding vanilla ESP records or Papyrus scripts.
    class DawnguardVampireSpousePatch final : public RE::BSTEventSink<RE::TESQuestStageEvent> {
    public:
        static DawnguardVampireSpousePatch& GetSingleton();

        // Patches Dawnguard forms in memory once at kDataLoaded.
        // Returns true if Dawnguard.esm is present and the quest stage sink should be registered.
        bool InitializeAtDataLoaded();

        // Clears transient per-session tracking without mutating engine forms (safe in RevertCallback).
        void Revert() noexcept;

        // Strips any session-added TESNPC keywords from the prior playthrough, then (on loaded saves)
        // restores vampire keywords for spouses already in DLC1PlayerTurnedVampire and captures any
        // in-progress DLC1RV06 Spouse alias.
        void OnPostLoadGame(bool isNewGame);

        // Flushes pending turned-spouse applications and restores vampire keywords when a turned spouse loads.
        void OnActorLoaded(RE::Actor* actor);

        RE::BSEventNotifyControl ProcessEvent(
            const RE::TESQuestStageEvent* event,
            RE::BSTEventSource<RE::TESQuestStageEvent>* eventSource) override;

    private:
        struct AppliedBaseKeyword {
            RE::FormID baseFormID{ 0 };
            RE::BGSKeyword* keyword{ nullptr };
        };

        DawnguardVampireSpousePatch() = default;
        ~DawnguardVampireSpousePatch() override = default;
        DawnguardVampireSpousePatch(const DawnguardVampireSpousePatch&) = delete;
        DawnguardVampireSpousePatch& operator=(const DawnguardVampireSpousePatch&) = delete;

        void ApplyVampireTransformationToSpouse(RE::FormID spouseFormID);
        void ApplyVampireTransformationToActor(RE::Actor* actor);
        void EnsureVampireKeywordsOnActor(RE::Actor* actor);
        void RemoveSessionAppliedKeywords();
        [[nodiscard]] RE::FormID ResolveCurrentQuestSpouseFormID() const;

        bool initialized_{ false };
        RE::TESQuest* dlc1Rv06Quest_{ nullptr };
        RE::TESGlobal* dlc1Rv06DoOnce_{ nullptr };
        RE::TESTopic* vampireTurnThankTopic_{ nullptr };
        RE::TESFaction* playerTurnedVampireFaction_{ nullptr };
        RE::BGSKeyword* actorTypeUndeadKeyword_{ nullptr };
        RE::BGSKeyword* vampireKeyword_{ nullptr };
        std::array<RE::SpellItem*, 8> vampireSpells_{};
        std::uint32_t spouseAliasId_{ 2u };

        mutable std::mutex mutex_;
        RE::FormID activeSpouseFormId_{ 0 };
        std::unordered_set<RE::FormID> pendingTurnedSpouses_;
        std::vector<AppliedBaseKeyword> appliedKeywords_;
    };

}  // namespace MARAS::Engine
