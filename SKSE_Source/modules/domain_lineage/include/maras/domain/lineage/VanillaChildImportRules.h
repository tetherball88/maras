#pragma once

#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldState.h"
#include "maras/state/WorldTables.h"

#include <utility>

namespace MARAS::Domain::Lineage {

    using Foundation::ActorId;
    using Foundation::ActorSex;
    using Foundation::BaseId;
    using Foundation::RefId;

    /**
     * Engine-resolved inputs for a single vanilla/mod BGSRelationship `ParentChild` scan entry.
     * Ref IDs are null when the corresponding actor reference is not yet spawned or indexed.
     */
    struct VanillaChildImportCandidate {
        BaseId childBaseId{};
        RefId childRefId{};
        BaseId parentABaseId{};
        RefId parentARefId{};
        BaseId parentBBaseId{};
        RefId parentBRefId{};
        bool isAdopted{ false };
    };

    /**
     * Pure domain decision produced for a scanned vanilla/mod parent-child record.
     */
    struct VanillaChildImportPlan {
        RefId childRefId{};
        ActorId guardianA{};
        ActorId guardianB{};
        ActorId bioMother{};
        ActorId bioFather{};
        bool isAdopted{ false };
        bool shouldRegisterNow{ false };
        bool shouldDeferPending{ false };
        State::PendingChildEntry pendingEntry{};
    };

    /**
     * Deterministic lookup of an active romantic partner of `parentA` when only one
     * `ParentChild` BGSRelationship record was authored.
     * Preference order: Married > Engaged > Dating > Lover, then lowest ActorId.
     */
    [[nodiscard]] ActorId InferSecondaryParentFromRelationships(
        const State::WorldStateSnapshot& snap,
        ActorId parentA) noexcept;

    /**
     * Assigns `{ bioMother, bioFather }` strictly from actor sex, never slot position.
     * Returns `{ {}, {} }` when `isAdopted` is true.
     */
    [[nodiscard]] std::pair<ActorId, ActorId> AssignBioParentsBySex(
        ActorId parentA,
        ActorSex sexA,
        ActorId parentB,
        ActorSex sexB,
        bool isAdopted) noexcept;

    /**
     * Plans immediate registration and/or pending deferral for a scanned vanilla/mod child:
     * 1. Infers secondary parent from active relationships if parent B is absent.
     * 2. Derives biological mother/father strictly by actor sex (skipped if adopted).
     * 3. Adjusts custodial guardians when parents were divorced during scan due to one parent
     *    already having a non-vanilla main-tier relationship (bio parents remain unchanged).
     * 4. Determines whether to register immediately and whether to store a `PendingChildEntry`.
     */
    [[nodiscard]] VanillaChildImportPlan PlanVanillaChildImport(
        const State::WorldStateSnapshot& snap,
        const VanillaChildImportCandidate& candidate,
        const State::IActorMetadataProvider& meta = State::DefaultActorMetadataProvider{}) noexcept;

}  // namespace MARAS::Domain::Lineage
