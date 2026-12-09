#pragma once

#include "maras/state/WorldState.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace MARAS::Domain::Household {

    // Hard Skyrim SE engine limit for RE::BSScript::Array / VirtualMachine::CreateArray.
    inline constexpr std::size_t kMaxPapyrusPersistedActors = 128u;

    struct ActorPersistenceProbe {
        bool isPersistentFlag{ false };
        bool hasPromotedRefExtra{ false };
        bool hasPermanentExternalPromoter{ false };
        bool alreadyPersistedByMaras{ false };
    };

    /**
     * Pure predicate: returns true if a tracked physical actor needs Papyrus array
     * persistence because it is not natively persistent and is not already held by
     * a permanent external quest (e.g. DialogueWhiterun / DialogueRiften).
     */
    [[nodiscard]] constexpr bool ShouldPersistTrackedActor(const ActorPersistenceProbe& probe) noexcept {
        if (probe.hasPermanentExternalPromoter) {
            return false;
        }
        if (probe.alreadyPersistedByMaras) {
            return true;
        }
        if (!probe.isPersistentFlag) {
            return true;
        }
        return probe.hasPromotedRefExtra;
    }

    /**
     * Collects currently tracked, living, non-player, non-synthetic physical actor FormIDs
     * in Player-household scope eligible for temporary-actor persistence, ordered by priority tier
     * (and FormID within each tier):
     *
     *  - Tier 0: Player-household physical children (Player or a married Player spouse is guardian,
     *            or child is assigned to a Player house) and their parked MORWHA `trainingSourceChildId` refs
     *  - Tier 1: Player active partners (`Married`/`Engaged`/`Dating`/`Lover`) and active Player-house tenants
     *  - Tier 2: Player ex-partners (`Divorced`/`Jilted`/`ExDating`/`ExLover`)
     *
     * Auto-imported vanilla NPC-NPC couples, non-player town children, pure unromanced `Candidate`s,
     * deceased actors, Player (`0x14`/`0x07`), synthetic IDs (`0xFF7xxxxx`), and null/sentinel IDs
     * are excluded.
     */
    [[nodiscard]] std::vector<std::uint32_t> CollectTrackedPhysicalActorIds(
        const State::WorldStateSnapshot& snap);

    /**
     * Pure check: returns true if rawId is currently an eligible Player-household physical actor in `snap`.
     */
    [[nodiscard]] bool IsTrackedPhysicalActorInSnapshot(
        const State::WorldStateSnapshot& snap,
        std::uint32_t rawId) noexcept;

    /**
     * Pure cap helper: clamps an already priority-ordered list to `maxCount` (default `kMaxPapyrusPersistedActors`),
     * returning how many lower-priority entries were truncated.
     */
    [[nodiscard]] std::size_t ClampPersistedActorList(
        std::vector<std::uint32_t>& prioritizedIds,
        std::size_t maxCount = kMaxPapyrusPersistedActors) noexcept;

    /**
     * Pure lookup: given newly persisted physical parent/guardian FormIDs, returns sorted FormIDs
     * of living unhoused Stage 1/2 dynamic `0xFF` children whose follow-parent set references any
     * of those newly persisted parents (so PackageReconciler can bind their `0x377` LinkedRefs once
     * Papyrus persistence promotes the parent).
     */
    [[nodiscard]] std::vector<std::uint32_t> CollectDependentDynamicFollowChildren(
        const State::WorldStateSnapshot& snap,
        std::span<const std::uint32_t> newlyPersistedParentIds);

}  // namespace MARAS::Domain::Household
