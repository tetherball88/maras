#pragma once

#include "RE/Skyrim.h"
#include "maras/domain/agency/BanterPlanner.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/SessionEpoch.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace MARAS::App {

    /**
     * App-layer coordinator for NPC-NPC banter scene preparation, relocation/restoration,
     * caught/fallback planning, player-partner proximity interruption + SkyrimNet reaction,
     * and SkyrimNet mute lifecycle with co-save recovery.
     */
    class BanterSceneCoordinator {
    public:
        [[nodiscard]] static BanterSceneCoordinator& GetSingleton();

        BanterSceneCoordinator(const BanterSceneCoordinator&) = delete;
        BanterSceneCoordinator& operator=(const BanterSceneCoordinator&) = delete;
        BanterSceneCoordinator(BanterSceneCoordinator&&) = delete;
        BanterSceneCoordinator& operator=(BanterSceneCoordinator&&) = delete;

        /**
         * Plans a banter scene, relocates off-cell/scene participants via persistent XMarkers,
         * exposes cheating affairs when appropriate (deferring exposure for player-partner vanilla
         * talking scenes until player catches/hears them), and returns JSON consumed by TTM_NpcsScenes.psc.
         */
        [[nodiscard]] std::string PrepareBanterScene(
            RE::Actor* npc1In,
            RE::Actor* npc2In,
            std::string_view forcedScenario,
            bool hasSexFramework,
            bool hasBedsNearby);

        /**
         * Registers a newly started MARAS vanilla banter scene for proximity interruption when
         * one of the participants is an active romantic partner of the Player.
         */
        void NotifyBanterSceneStarted(
            RE::TESForm* sceneForm,
            std::int32_t sceneKind,
            RE::Actor* npc1,
            RE::Actor* npc2,
            bool deferExposureNpc1,
            bool deferExposureNpc2);

        /**
         * Finalizes active player-partner banter scene tracking after TTM_NpcsScenesEnd unmutes
         * participants, applying deferred cheating exposure and scheduling a spouse->player
         * SkyrimNet reaction when interrupted by the Player.
         */
        void NotifyBanterSceneEnded(
            bool wasInterruptedByPlayer,
            RE::TESForm* endedScene = nullptr);

        /**
         * Commits deferred affair exposure when a CK banter scene fails to enter IsPlaying()
         * after TTM_NpcsScenes rolls back mutes and aliases.
         */
        void CommitDeferredBanterExposureOnStartFailure(
            RE::Actor* npc1,
            RE::Actor* npc2,
            bool deferExposureNpc1,
            bool deferExposureNpc2,
            bool isForced);

        /**
         * Main-thread fast tick (~2 Hz proximity check while a player-partner scene is running,
         * plus delayed post-unmute direct narration dispatch). O(1) atomic no-op when idle.
         */
        void TickActiveScene(float deltaSeconds);

        /**
         * Clears transient active-scene tracking and pending interrupt reactions on save revert.
         */
        void Revert();

        /**
         * Plans a non-caught cheating banter fallback when quick intimate scene setup fails.
         * Returns JSON {"sceneKind": <int>, "sceneIdx": <int>}.
         */
        [[nodiscard]] std::string PlanBanterCheatingFallback(
            RE::Actor* npc1,
            RE::Actor* npc2,
            bool hasSexFramework,
            bool hasBedsNearby);

        /**
         * Plans a variant index for a caught-cheating scene, or -1 if invalid / cheater is player.
         */
        [[nodiscard]] std::int32_t PlanCaughtCheatingSceneIndex(
            RE::Actor* cheater,
            RE::Actor* affairPartner);

        /**
         * Applies SkyrimNet filter faction mutes to active banter participants and records them in 'BNT1'.
         */
        void MuteBanterSceneParticipants(
            RE::Actor* npc1,
            RE::Actor* npc2,
            RE::Actor* npc1Partner,
            bool shouldMutePartner);

        /**
         * Removes all recorded banter SkyrimNet filter faction mutes and clears 'BNT1' muted list.
         * Returns true if at least one actor's mute faction was removed.
         */
        [[nodiscard]] bool UnMuteBanterSceneParticipants();

        /**
         * Removes stale banter mutes loaded from 'BNT1' when SkyrimNet is unavailable or the actor
         * is no longer in an active scene.
         */
        void RecoverStaleMutesOnLoad();

        /**
         * Returns banter-relocated NPCs not currently in the player's cell back to their stored
         * XMarkers, disables/deletes the markers, and erases them from 'BNT1'.
         */
        void RestoreMovedBanterSceneNpcs();

        /**
         * Disables and marks for deletion any retired dynamic 0xFF XMarkers pruned on co-save load
         * or actor unregistration/death.
         */
        void CleanupRetiredSceneMarkers(std::span<const Foundation::RefId> markerIds);

    private:
        struct ActivePlayerPartnerScene {
            RE::FormID sceneFormId{ 0 };
            Domain::Agency::BanterSceneKind sceneKind{ Domain::Agency::BanterSceneKind::None };
            RE::FormID npc1Id{ 0 };
            RE::FormID npc2Id{ 0 };
            RE::FormID playerPartnerId{ 0 };
            RE::FormID otherActorId{ 0 };
            bool deferExposureNpc1{ false };
            bool deferExposureNpc2{ false };
            float elapsedSeconds{ 0.0f };
            float pollCooldown{ 0.0f };
            float interruptWatchdogSeconds{ 0.0f };
            bool interruptDispatched{ false };
            State::SessionEpoch epoch{ 0 };
        };

        struct PendingInterruptReaction {
            RE::FormID spouseId{ 0 };
            RE::FormID otherId{ 0 };
            std::string prompt{};
            float remainingSeconds{ 0.0f };
            State::SessionEpoch epoch{ 0 };
        };

        BanterSceneCoordinator() = default;
        ~BanterSceneCoordinator() = default;

        mutable std::mutex activeSceneMutex_{};
        std::optional<ActivePlayerPartnerScene> activeScene_{};
        std::optional<PendingInterruptReaction> pendingReaction_{};
        std::atomic<bool> hasWork_{ false };
    };

}  // namespace MARAS::App
