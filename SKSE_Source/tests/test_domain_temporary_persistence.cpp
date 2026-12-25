#include "TestHarness.h"

#include "maras/domain/household/TemporaryActorPersistenceRules.h"
#include "maras/state/WorldState.h"

#include <vector>

namespace MARAS::Tests {

    namespace {
        using namespace MARAS::Foundation;
        using namespace MARAS::State;
        using namespace MARAS::Domain::Household;

        void AddEdge(WorldState& ws, std::uint32_t rawA, std::uint32_t rawB, RelationshipStatus status) {
            RelationshipEdgeRecord edge{};
            edge.pair = CanonicalPairKey(ActorId{ rawA }, ActorId{ rawB });
            edge.status = status;
            ws.relationships.Write().UpsertEdge(std::move(edge));
        }
    }  // namespace

    MARAS_TEST(DomainHousehold, TemporaryActorPersistenceProbeRules) {
        // Natively persistent actor (plugin Persistent flag, never promoted, not in list) -> skip
        MARAS_CHECK(!ShouldPersistTrackedActor(ActorPersistenceProbe{
            .isPersistentFlag = true,
            .hasPromotedRefExtra = false,
            .hasPermanentExternalPromoter = false,
            .alreadyPersistedByMaras = false
        }));

        // Vanilla town NPC promoted by a permanent external quest (e.g. DialogueWhiterun) -> skip even if previously held
        MARAS_CHECK(!ShouldPersistTrackedActor(ActorPersistenceProbe{
            .isPersistentFlag = true,
            .hasPromotedRefExtra = true,
            .hasPermanentExternalPromoter = true,
            .alreadyPersistedByMaras = false
        }));
        MARAS_CHECK(!ShouldPersistTrackedActor(ActorPersistenceProbe{
            .isPersistentFlag = true,
            .hasPromotedRefExtra = true,
            .hasPermanentExternalPromoter = true,
            .alreadyPersistedByMaras = true
        }));

        // Temporary actor (no Persistent flag) -> persist
        MARAS_CHECK(ShouldPersistTrackedActor(ActorPersistenceProbe{
            .isPersistentFlag = false,
            .hasPromotedRefExtra = false,
            .hasPermanentExternalPromoter = false,
            .alreadyPersistedByMaras = false
        }));

        // Temporary actor currently promoted ONLY by transient MARAS/adoption quest -> persist
        MARAS_CHECK(ShouldPersistTrackedActor(ActorPersistenceProbe{
            .isPersistentFlag = true,
            .hasPromotedRefExtra = true,
            .hasPermanentExternalPromoter = false,
            .alreadyPersistedByMaras = false
        }));

        // Temporary actor already held in MARAS's Papyrus array (no permanent external owner) -> keep
        MARAS_CHECK(ShouldPersistTrackedActor(ActorPersistenceProbe{
            .isPersistentFlag = true,
            .hasPromotedRefExtra = false,
            .hasPermanentExternalPromoter = false,
            .alreadyPersistedByMaras = true
        }));
    }

    MARAS_TEST(DomainHousehold, CollectTrackedPhysicalActorIdsScopesToPlayerHouseholdAndExcludesTownNpcs) {
        WorldState ws{};

        const std::uint32_t pureCandidateId = 0xFE012001u;
        const std::uint32_t playerExId = 0xFE012002u;
        const std::uint32_t npcCoupleA = 0xFE012003u;
        const std::uint32_t npcCoupleB = 0xFE012004u;
        const std::uint32_t townChildId = 0xFE012005u;
        const std::uint32_t playerSpouseId = 0xFE012010u;
        const std::uint32_t playerLoverId = 0xFE012011u;
        const std::uint32_t deadSpouseId = 0xFE012012u;
        const std::uint32_t tenantOnlyId = 0xFE012013u;
        const std::uint32_t adoptedChildId = 0xFE012020u;
        const std::uint32_t stepChildId = 0xFE012021u;
        const std::uint32_t parkedTrainingChildId = 0xFE012022u;
        const std::uint32_t syntheticChildId = 0xFF700001u;

        // Pure unromanced candidate -> excluded
        ActorProfileRecord candidateProf{};
        candidateProf.refId = RefId{ pureCandidateId };
        candidateProf.baseId = BaseId{ 0xFE012D01u };
        ws.actors.Write().Upsert(candidateProf);
        AddEdge(ws, kPlayerRefRawId, pureCandidateId, RelationshipStatus::Candidate);

        // Vanilla NPC-NPC couple and their non-player town child -> excluded
        AddEdge(ws, npcCoupleA, npcCoupleB, RelationshipStatus::Married);
        ChildRecord townChild{};
        townChild.childId = ChildId{ townChildId };
        townChild.guardians.Assign(ActorId{ npcCoupleA }, ActorId{ npcCoupleB });
        townChild.stage = ChildStage::Child;
        ws.lineage.Write().UpsertChild(townChild);

        // Tier 1: player active partners + household tenant
        AddEdge(ws, kPlayerRefRawId, playerSpouseId, RelationshipStatus::Married);
        AddEdge(ws, kPlayerRefRawId, playerLoverId, RelationshipStatus::Lover);
        AddEdge(ws, kPlayerRefRawId, deadSpouseId, RelationshipStatus::Married);
        DeceasedActorRecord deadRec{};
        deadRec.refId = RefId{ deadSpouseId };
        deadRec.baseId = BaseId{ 0xFE012D12u };
        ws.deceased.Write().UpsertRecord(std::move(deadRec));

        ws.household.Write().RegisterHouse(HouseId{ 0x000165A8u }, RefId{ 0x000165A9u });
        ws.household.Write().AssignTenant(kPlayerRefRawId, HouseId{ 0x000165A8u }, true, false);
        ws.household.Write().AssignTenant(tenantOnlyId, HouseId{ 0x000165A8u }, true, false);

        // Tier 2: player ex
        AddEdge(ws, kPlayerRefRawId, playerExId, RelationshipStatus::Divorced);

        // Tier 0: player adopted child, married spouse's step-child, & parked training source
        ChildRecord adopted{};
        adopted.childId = ChildId{ adoptedChildId };
        adopted.guardians.Assign(ActorId::Player(), ActorId{});
        adopted.stage = ChildStage::Child;
        ws.lineage.Write().UpsertChild(adopted);

        ChildRecord stepChild{};
        stepChild.childId = ChildId{ stepChildId };
        stepChild.guardians.Assign(ActorId{ playerSpouseId }, ActorId{});
        stepChild.stage = ChildStage::Child;
        ws.lineage.Write().UpsertChild(stepChild);

        ChildRecord training{};
        training.childId = ChildId{ syntheticChildId };
        training.guardians.Assign(ActorId::Player(), ActorId{});
        training.stage = ChildStage::Training;
        training.trainingSourceChildId = FormRawId{ parkedTrainingChildId };
        ws.lineage.Write().UpsertChild(training);

        const WorldStateSnapshot snap = ws.Snapshot();
        const auto ids = CollectTrackedPhysicalActorIds(snap);
        const std::vector<std::uint32_t> expected{
            // Tier 0: player household children + parked training source
            adoptedChildId,
            stepChildId,
            parkedTrainingChildId,
            // Tier 1: player active partners + tenants
            playerSpouseId,
            playerLoverId,
            tenantOnlyId,
            // Tier 2: player ex
            playerExId
        };
        MARAS_CHECK(ids == expected);

        MARAS_CHECK(!IsTrackedPhysicalActorInSnapshot(snap, pureCandidateId));
        MARAS_CHECK(!IsTrackedPhysicalActorInSnapshot(snap, npcCoupleA));
        MARAS_CHECK(!IsTrackedPhysicalActorInSnapshot(snap, npcCoupleB));
        MARAS_CHECK(!IsTrackedPhysicalActorInSnapshot(snap, townChildId));
        MARAS_CHECK(!IsTrackedPhysicalActorInSnapshot(snap, deadSpouseId));
        MARAS_CHECK(!IsTrackedPhysicalActorInSnapshot(snap, syntheticChildId));
        MARAS_CHECK(!IsTrackedPhysicalActorInSnapshot(snap, kPlayerRefRawId));
        MARAS_CHECK(IsTrackedPhysicalActorInSnapshot(snap, adoptedChildId));
        MARAS_CHECK(IsTrackedPhysicalActorInSnapshot(snap, stepChildId));
        MARAS_CHECK(IsTrackedPhysicalActorInSnapshot(snap, playerLoverId));
        MARAS_CHECK(IsTrackedPhysicalActorInSnapshot(snap, playerExId));

        // Demoting player partner back to Candidate, graduating child to Adult, & removing child drops retired parked source
        AddEdge(ws, kPlayerRefRawId, playerLoverId, RelationshipStatus::Candidate);
        ws.lineage.Write().FindChildMutable(ChildId{ syntheticChildId })->stage = ChildStage::Adult;
        ws.lineage.Write().EraseChild(ChildId{ adoptedChildId });
        const WorldStateSnapshot afterSnap = ws.Snapshot();
        MARAS_CHECK(!IsTrackedPhysicalActorInSnapshot(afterSnap, playerLoverId));
        MARAS_CHECK(!IsTrackedPhysicalActorInSnapshot(afterSnap, adoptedChildId));
        MARAS_CHECK(!IsTrackedPhysicalActorInSnapshot(afterSnap, parkedTrainingChildId));
    }

    MARAS_TEST(DomainHousehold, ClampPersistedActorListEnforces128PapyrusCapPreservingPriority) {
        std::vector<std::uint32_t> ids;
        ids.reserve(140u);
        for (std::uint32_t i = 0u; i < 140u; ++i) {
            ids.push_back(0xFE010000u + i);
        }

        const std::size_t truncated = ClampPersistedActorList(ids);
        MARAS_CHECK_EQ(truncated, 12u);
        MARAS_CHECK_EQ(ids.size(), kMaxPapyrusPersistedActors);
        MARAS_CHECK_EQ(ids.front(), 0xFE010000u);
        MARAS_CHECK_EQ(ids.back(), 0xFE010000u + 127u);

        // No-op when already <= 128
        MARAS_CHECK_EQ(ClampPersistedActorList(ids), 0u);
        MARAS_CHECK_EQ(ids.size(), kMaxPapyrusPersistedActors);
    }

    MARAS_TEST(DomainHousehold, DynamicNonPlayerChildFollowParentsPersistedAtTier3BelowPlayerTiers) {
        WorldState ws{};

        const std::uint32_t playerExId = 0xFE013001u;
        const std::uint32_t dynNpcChildId = 0xFF001001u;
        const std::uint32_t dynMomId = 0x0001A68Bu;
        const std::uint32_t dynBioDadId = 0x0001A689u;
        const std::uint32_t vanillaChildId = 0x0001A68Cu;
        const std::uint32_t vanillaParentId = 0x0001A68Du;
        const std::uint32_t adultDynChildId = 0xFF001002u;
        const std::uint32_t adultDynParentId = 0x0001A68Eu;
        const std::uint32_t deadDynChildId = 0xFF001003u;
        const std::uint32_t deadDynParentId = 0x0001A68Fu;

        AddEdge(ws, kPlayerRefRawId, playerExId, RelationshipStatus::Divorced);

        // Active Stage 2 dynamic 0xFF non-player child -> guardians & bio parents persisted at Tier 3
        ChildRecord dynChild{};
        dynChild.childId = ChildId{ dynNpcChildId };
        dynChild.guardians.Assign(ActorId{ dynMomId }, ActorId{});
        dynChild.bioMother = ActorId{ dynMomId };
        dynChild.bioFather = ActorId{ dynBioDadId };
        dynChild.stage = ChildStage::Child;
        ws.lineage.Write().UpsertChild(dynChild);

        // Vanilla non-0xFF non-player child -> parent NOT persisted
        ChildRecord vanillaChild{};
        vanillaChild.childId = ChildId{ vanillaChildId };
        vanillaChild.guardians.Assign(ActorId{ vanillaParentId }, ActorId{});
        vanillaChild.stage = ChildStage::Child;
        ws.lineage.Write().UpsertChild(vanillaChild);

        // Stage 4 adult dynamic child -> parent NOT persisted
        ChildRecord adultChild{};
        adultChild.childId = ChildId{ adultDynChildId };
        adultChild.guardians.Assign(ActorId{ adultDynParentId }, ActorId{});
        adultChild.stage = ChildStage::Adult;
        ws.lineage.Write().UpsertChild(adultChild);

        // Deceased dynamic child -> parent NOT persisted
        ChildRecord deadChild{};
        deadChild.childId = ChildId{ deadDynChildId };
        deadChild.guardians.Assign(ActorId{ deadDynParentId }, ActorId{});
        deadChild.stage = ChildStage::Child;
        ws.lineage.Write().UpsertChild(deadChild);
        DeceasedActorRecord deadRec{};
        deadRec.refId = RefId{ deadDynChildId };
        deadRec.baseId = BaseId{ 0x00013BB1u };
        ws.deceased.Write().UpsertRecord(std::move(deadRec));

        const WorldStateSnapshot snap = ws.Snapshot();
        const auto ids = CollectTrackedPhysicalActorIds(snap);
        const std::vector<std::uint32_t> expected{
            // Tier 2: player ex
            playerExId,
            // Tier 3: dynamic 0xFF non-player child follow parents (sorted by ID)
            dynBioDadId,
            dynMomId
        };
        MARAS_CHECK(ids == expected);

        MARAS_CHECK(IsTrackedPhysicalActorInSnapshot(snap, dynMomId));
        MARAS_CHECK(IsTrackedPhysicalActorInSnapshot(snap, dynBioDadId));
        MARAS_CHECK(!IsTrackedPhysicalActorInSnapshot(snap, vanillaParentId));
        MARAS_CHECK(!IsTrackedPhysicalActorInSnapshot(snap, adultDynParentId));
        MARAS_CHECK(!IsTrackedPhysicalActorInSnapshot(snap, deadDynParentId));

        // Dependent dynamic follow-children lookup for newly promoted temporary parents:
        const std::uint32_t unhousedPlayerCoParent = 0xFE013010u;
        const std::uint32_t unhousedDynInfantId = 0xFF001004u;
        const std::uint32_t housedDynChildId = 0xFF001005u;

        ChildRecord unhousedInfant{};
        unhousedInfant.childId = ChildId{ unhousedDynInfantId };
        unhousedInfant.guardians.Assign(ActorId::Player(), ActorId{ unhousedPlayerCoParent });
        unhousedInfant.stage = ChildStage::Infant;
        ws.lineage.Write().UpsertChild(unhousedInfant);

        ws.household.Write().RegisterHouse(HouseId{ 0x000165A8u }, RefId{ 0x000165A9u });
        ChildRecord housedDyn{};
        housedDyn.childId = ChildId{ housedDynChildId };
        housedDyn.guardians.Assign(ActorId::Player(), ActorId{ unhousedPlayerCoParent });
        housedDyn.stage = ChildStage::Child;
        ws.lineage.Write().UpsertChild(housedDyn);
        ws.household.Write().AssignTenant(housedDynChildId, HouseId{ 0x000165A8u }, true, true);

        const std::vector<std::uint32_t> newlyPromoted{
            dynBioDadId, unhousedPlayerCoParent, vanillaParentId, adultDynParentId, deadDynParentId
        };
        const auto dependent = CollectDependentDynamicFollowChildren(ws.Snapshot(), newlyPromoted);
        const std::vector<std::uint32_t> expectedDependent{ dynNpcChildId, unhousedDynInfantId };
        MARAS_CHECK(dependent == expectedDependent);

        // Dynamic 0xFF non-player Stage 3 child training physically at a Skyrim hall stays persisted
        const std::uint32_t npcDynTraineeId = 0xFF001099u;
        ChildRecord npcTrainee{};
        npcTrainee.childId = ChildId{ npcDynTraineeId };
        npcTrainee.guardians.Assign(ActorId{ vanillaParentId }, ActorId{});
        npcTrainee.stage = ChildStage::Training;
        ws.lineage.Write().UpsertChild(npcTrainee);
        MARAS_CHECK(IsTrackedPhysicalActorInSnapshot(ws.Snapshot(), npcDynTraineeId));
    }

}  // namespace MARAS::Tests
