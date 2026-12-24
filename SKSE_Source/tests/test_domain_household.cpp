#include "TestHarness.h"

#include "maras/domain/household/ChildForcegreetRules.h"
#include "maras/domain/household/CommuteRules.h"
#include "maras/domain/household/DeceasedQueries.h"
#include "maras/domain/household/HouseholdRules.h"
#include "maras/domain/household/PropertyRules.h"
#include "maras/domain/household/SpouseAssetRules.h"
#include "maras/domain/household/SpouseBuffRules.h"
#include "maras/domain/household/SpouseOutingRules.h"
#include "maras/domain/household/TravelRules.h"
#include "maras/domain/lineage/LineageRules.h"
#include "maras/foundation/IRng.h"
#include "maras/projection/PerspectiveView.h"
#include "maras/state/SpatialActorSnapshot.h"
#include "maras/state/WorldState.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace MARAS::Tests {

    namespace {
        using namespace MARAS::Foundation;
        using namespace MARAS::State;
        using namespace MARAS::Domain::Household;
        using MARAS::Domain::Relationships::BonusCatalog;
        using MARAS::Domain::Relationships::BonusEntry;
        using MARAS::Projection::PerspectiveView;
    }  // namespace

    MARAS_TEST(DomainHousehold, HousesTenantsRelocationAndSharedAssets) {
        WorldState ws{};
        const HouseId breezehome{ 0x00030001u };
        const HouseId proudspire{ 0x00030002u };
        const RefId markerA{ 0x00030010u };
        const RefId markerB{ 0x00030020u };
        const ActorId spouse{ 0x00031001u };
        const ActorId exSpouse{ 0x00031002u };
        const ActorId deadSpouse{ 0x00031003u };
        const ChildId sharedChild{ 0x00032001u };
        const ChildId otherChild{ 0x00032002u };
        const ChildId soleChild{ 0x00032003u };
        const ChildId widowChild{ 0x00032004u };

        MARAS_CHECK(ApplyRegisterHouse(ws, breezehome, markerA, true));
        // Re-registering with null marker preserves existing markerA
        MARAS_CHECK(ApplyRegisterHouse(ws, breezehome, RefId{}, false));
        MARAS_CHECK_EQ(ws.household.Read().FindHouse(breezehome)->markerId, markerA);
        MARAS_CHECK(ApplyRegisterHouse(ws, proudspire, markerB, true));
        ws.relationships.Write().GetOrCreateEdge(ActorId::Player(), spouse).status = RelationshipStatus::Married;
        ws.relationships.Write().GetOrCreateEdge(ActorId::Player(), exSpouse).status = RelationshipStatus::Divorced;
        ws.relationships.Write().GetOrCreateEdge(ActorId::Player(), deadSpouse).status = RelationshipStatus::Married;
        {
            DeceasedActorRecord deadRec{};
            deadRec.refId = deadSpouse.AsRefId();
            deadRec.baseId = BaseId{ deadSpouse.raw() };
            deadRec.deathTimestamp = 3.0f;
            ws.deceased.Write().UpsertRecord(std::move(deadRec));
        }
        MARAS_CHECK(ApplyRegisterTenant(ws, spouse.raw(), breezehome, true, false));
        MARAS_CHECK(ApplyRegisterTenant(ws, sharedChild.raw(), breezehome, true, true));
        MARAS_CHECK(ApplyRegisterTenant(ws, otherChild.raw(), breezehome, true, true));
        MARAS_CHECK(ApplyRegisterTenant(ws, soleChild.raw(), breezehome, true, true));
        MARAS_CHECK(ApplyRegisterTenant(ws, widowChild.raw(), breezehome, true, true));

        ChildRecord scRec{};
        scRec.childId = sharedChild;
        scRec.stage = ChildStage::Child;
        scRec.guardians.Assign(spouse, ActorId::Player());
        ws.lineage.Write().UpsertChild(scRec);

        ChildRecord ocRec{};
        ocRec.childId = otherChild;
        ocRec.stage = ChildStage::Child;
        ocRec.guardians.Assign(ActorId::Player(), exSpouse);
        ws.lineage.Write().UpsertChild(ocRec);

        ChildRecord soleRec{};
        soleRec.childId = soleChild;
        soleRec.stage = ChildStage::Child;
        soleRec.guardians.Assign(ActorId::Player(), ActorId{});
        ws.lineage.Write().UpsertChild(soleRec);

        ChildRecord widowRec{};
        widowRec.childId = widowChild;
        widowRec.stage = ChildStage::Child;
        widowRec.guardians.Assign(ActorId::Player(), deadSpouse);
        ws.lineage.Write().UpsertChild(widowRec);

        // Child with living Married co-guardian is blocked; divorced / sole-player / deceased co-guardian children are eligible
        const auto eligChild = CanRemoveTenant(ws.Snapshot(), sharedChild.raw());
        MARAS_CHECK(eligChild.isChild);
        MARAS_CHECK(!eligChild.eligible);

        const auto eligDivorcedChild = CanRemoveTenant(ws.Snapshot(), otherChild.raw());
        MARAS_CHECK(eligDivorcedChild.isChild);
        MARAS_CHECK(eligDivorcedChild.eligible);

        const auto eligSoleChild = CanRemoveTenant(ws.Snapshot(), soleChild.raw());
        MARAS_CHECK(eligSoleChild.isChild);
        MARAS_CHECK(eligSoleChild.eligible);

        const auto eligWidowChild = CanRemoveTenant(ws.Snapshot(), widowChild.raw());
        MARAS_CHECK(eligWidowChild.isChild);
        MARAS_CHECK(eligWidowChild.eligible);

        const auto eligSpouse = CanRemoveTenant(ws.Snapshot(), spouse.raw());
        MARAS_CHECK(!eligSpouse.isChild);
        MARAS_CHECK(eligSpouse.eligible);

        // Relocating spouse moves sharedChild (guarded by spouse) and skips otherChild
        const auto reloc = ApplyRelocateFamilyUnit(ws, spouse.raw(), proudspire, true);
        MARAS_CHECK(reloc.targetHouseExists);
        MARAS_CHECK_EQ(reloc.movedAdults.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(reloc.movedChildren.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(reloc.movedChildren[0], sharedChild);
        MARAS_CHECK_EQ(ws.household.Read().GetTenantHouse(spouse.raw()), proudspire);
        MARAS_CHECK_EQ(ws.household.Read().GetTenantHouse(sharedChild.raw()), proudspire);
        MARAS_CHECK_EQ(ws.household.Read().GetTenantHouse(otherChild.raw()), breezehome);

        // Shared cells
        const CellId cellA{ 0x00033001u };
        const CellId cellB{ 0x00033002u };
        const auto sharedOut = ApplyShareCellsWithPlayer(ws, spouse, { cellA, cellB });
        MARAS_CHECK(sharedOut.shared);
        MARAS_CHECK_EQ(sharedOut.newlySharedCells.size(), std::size_t{ 2 });
        MARAS_CHECK(IsCellSharedWithPlayer(ws.Snapshot(), cellA));

        const auto stopOut = ApplyStopSharingForSpouse(ws, spouse);
        MARAS_CHECK(stopOut.stopped);
        MARAS_CHECK(!IsCellSharedWithPlayer(ws.Snapshot(), cellA));
    }

    MARAS_TEST(DomainHousehold, DeceasedQueriesAndDynamicActorIsolation) {
        WorldState ws{};
        const ActorId spouse{ 0x00034001u };
        const ActorId dynChildDead{ 0xFF000101u };
        const ActorId dynChildSibling{ 0xFF000102u };
        constexpr BaseId sharedCloneBase{ 0x00039999u };

        DeceasedActorRecord spouseRec{};
        spouseRec.refId = spouse.AsRefId();
        spouseRec.baseId = BaseId{ 0x00034999u };
        spouseRec.deathTimestamp = 12.0f;
        spouseRec.partnersAtDeath.push_back(DeceasedPartnerEntry{
            .partnerBaseId = BaseId{ kPlayerBaseRawId },
            .partnerRefId = ActorId::Player().AsRefId(),
            .partnerName = "Player",
            .statusAtDeath = RelationshipStatus::Married,
            .isPlayer = true
        });
        ws.deceased.Write().UpsertRecord(std::move(spouseRec));

        DeceasedActorRecord deadCloneRec{};
        deadCloneRec.refId = dynChildDead.AsRefId();
        deadCloneRec.baseId = sharedCloneBase;
        deadCloneRec.isChild = true;
        deadCloneRec.deathTimestamp = 15.0f;
        deadCloneRec.childInfo = DeceasedChildMetadata{ .bioMotherBaseId = BaseId{ kPlayerBaseRawId } };
        ws.deceased.Write().UpsertRecord(std::move(deadCloneRec));

        const auto snap = ws.Snapshot();
        MARAS_CHECK(IsDeceased(snap, spouse));
        MARAS_CHECK(IsWidowOrWidower(snap, ActorId::Player()));
        MARAS_CHECK(WasMarriedTo(snap, spouse, ActorId::Player()));
        MARAS_CHECK_EQ(GetDeceasedSpousesOf(snap, ActorId::Player()).size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(GetDeceasedChildrenOf(snap, ActorId::Player()).size(), std::size_t{ 1 });

        // Dynamic 0xFF sibling sharing BaseId must NOT be treated as deceased
        MARAS_CHECK(IsDeceased(snap, dynChildDead, sharedCloneBase));
        MARAS_CHECK(!IsDeceased(snap, dynChildSibling, sharedCloneBase));
    }

    MARAS_TEST(DomainHousehold, AdultChildTravelAndHouseholdBuffEvaluation) {
        WorldState ws{};
        const ActorId mother{ 0x00035001u };
        const ActorId secretBioFather{ 0x00035002u };
        const ChildId adultChild{ 0x00035010u };

        ChildRecord rec{};
        rec.childId = adultChild;
        rec.stage = ChildStage::Adult;
        rec.bioMother = mother;
        rec.bioFather = secretBioFather;
        rec.guardians.Assign(mother, ActorId{});
        rec.paternitySecret.isSecret = true;
        rec.paternitySecret.isSecretForPartner = true;
        rec.paternitySecret.isSecretForBioFather = true;
        ws.lineage.Write().UpsertChild(rec);

        SpatialActorSnapshot spatial{};
        LoadedActorSample momSample{};
        momSample.refId = mother.AsRefId();
        momSample.SetDisplayName("Aela");
        momSample.parentCellId = CellId{ 0x00036001u };
        momSample.currentLocationId = LocationId{ 0x00036101u };

        LoadedActorSample bfSample{};
        bfSample.refId = secretBioFather.AsRefId();
        bfSample.SetDisplayName("Skjor");
        bfSample.parentCellId = CellId{ 0x00036002u };
        bfSample.currentLocationId = LocationId{ 0x00036102u };

        LoadedActorSample childSample{};
        childSample.refId = RefId{ adultChild.raw() };
        childSample.parentCellId = momSample.parentCellId;
        childSample.currentLocationId = momSample.currentLocationId;

        spatial.Clear();
        spatial.SetMetadata(10.0f, 1u);
        spatial.AddSample(momSample);
        spatial.AddSample(bfSample);
        spatial.AddSample(childSample);
        spatial.FinalizeSortAndDedupe();
        const auto spatialPtr = std::make_shared<const SpatialActorSnapshot>(spatial);
        const auto worldSnap = std::make_shared<const WorldStateSnapshot>(ws.Snapshot());
        const auto view = PerspectiveView::ForActor(worldSnap, spatialPtr, ActorId{ adultChild.raw() });

        // Child does not know secret bio father -> only mother is a visit candidate
        const auto familyCands = BuildFamilyVisitCandidates(view, adultChild);
        MARAS_REQUIRE_EQ(familyCands.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(familyCands[0].targetMarkerId, mother.AsRefId());

        DeterministicRng rng{ 42u };
        const auto travelRec = CreateTravelRecord(familyCands[0], 10.0f, false, rng);
        ws.household.Write().UpsertAdultChildTravel(adultChild, travelRec);
        const auto tickOut = EvaluateTravelTick(ws, 10.0f, spatial);
        MARAS_REQUIRE_EQ(tickOut.arrivedChildren.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(tickOut.arrivedChildren[0], adultChild);

        // SpouseBuffRules evaluation
        ActorProfileRecord spouseProf{};
        spouseProf.refId = mother.AsRefId();
        spouseProf.baseId = BaseId{ mother.raw() };
        spouseProf.socialClass = SocialClass::Nobles;
        spouseProf.skillType = SkillType::Ranger;
        spouseProf.isRegisteredAdult = true;
        ws.actors.Write().Upsert(spouseProf);

        RelationshipEdgeRecord edge{};
        edge.pair = CanonicalPairKey(ActorId::Player(), mother);
        edge.status = RelationshipStatus::Married;
        ws.relationships.Write().UpsertEdge(edge);
        ws.affection.Write().SetPermanent(mother, 100);
        ws.hierarchy.Write().SetRank(mother, 0, { mother });

        const float mult = ComputeSpouseMultiplier(ws.Snapshot(), mother);
        MARAS_CHECK(mult > 0.0f);

        BonusCatalog catalog{};
        catalog.SetCategories({
            { "nobles", { BonusEntry{ .name = "SpeechBoost", .description = "", .type = "add", .unit = "%", .value = 10.0f } } },
            { "ranger", { BonusEntry{ .name = "BowBoost", .description = "", .type = "add", .unit = "%", .value = 8.0f } } }
        });
        const auto report = EvaluateHouseholdBuffs(
            ws.Snapshot(), std::array<RefId, 1>{ mother.AsRefId() }, catalog);
        MARAS_CHECK(report.activePermanentCount >= 1);
        MARAS_CHECK(report.activeFollowerCount >= 1);
    }

    MARAS_TEST(DomainHousehold, TravelSelectNextDestinationAvoidsRepeatAndHandlesEmptyPools) {
        struct FixedZeroRng final : public IRng {
            float NextFloat(float minVal = 0.0f, float = 1.0f) override { return minVal; }
            std::int32_t NextInt(std::int32_t minVal, std::int32_t) override { return minVal; }
        } rng{};

        // Empty both -> std::nullopt
        MARAS_CHECK(!SelectNextTravelDestination({}, {}, RefId{}, rng).has_value());

        const RefId innA{ 0x00037001u };
        const RefId innB{ 0x00037002u };
        const TravelDestinationCandidate dInnA{ innA, LocationId{ 0x00037101u }, CellId{ 0x00037201u }, "Bannered Mare", false };
        const TravelDestinationCandidate dInnB{ innB, LocationId{ 0x00037102u }, CellId{ 0x00037202u }, "Sleeping Giant", false };

        // Empty family pool falls back cleanly to inn pool and filters out previousMarkerId
        const auto picked = SelectNextTravelDestination({}, { dInnA, dInnB }, innA, rng);
        MARAS_REQUIRE(picked.has_value());
        MARAS_CHECK_EQ(picked->targetMarkerId, innB);

        // Sole destination still selected even when it equals previousMarkerId
        const auto solePicked = SelectNextTravelDestination({}, { dInnA }, innA, rng);
        MARAS_REQUIRE(solePicked.has_value());
        MARAS_CHECK_EQ(solePicked->targetMarkerId, innA);

        // Empty inn pool falls back to family pool (even if rng roll > kFamilyVisitChancePercent)
        struct HighFloatRng final : public IRng {
            float NextFloat(float, float maxVal = 1.0f) override { return maxVal; }
            std::int32_t NextInt(std::int32_t minVal, std::int32_t) override { return minVal; }
        } highRng{};
        const TravelDestinationCandidate dFam{ RefId{ 0x00037003u }, LocationId{}, CellId{}, "Ysolda", true };
        const auto famFallback = SelectNextTravelDestination({ dFam }, {}, RefId{}, highRng);
        MARAS_REQUIRE(famFallback.has_value());
        MARAS_CHECK(famFallback->isFamilyVisit);
    }

    MARAS_TEST(DomainHousehold, TravelEvaluateTickUnregistersInvalidAdultsAndHandlesArrivalTimeout) {
        WorldState ws{};
        DefaultActorMetadataProvider meta{};

        const ChildId invalidNonAdult{ 0x00038001u };
        const ChildId invalidSynthetic{ 0xFF700001u };
        const ChildId invalidHoused{ 0x00038002u };
        const ChildId invalidMarriedPlayer{ 0x00038003u };
        const ChildId validLocArrival{ 0x00038004u };
        const ChildId validPosArrival{ 0x00038005u };
        const ChildId validTimeout{ 0x00038006u };

        auto addChild = [&](ChildId cid, ChildStage st) {
            ChildRecord r{};
            r.childId = cid;
            r.stage = st;
            ws.lineage.Write().UpsertChild(std::move(r));
        };
        addChild(invalidNonAdult, ChildStage::Child);
        addChild(invalidSynthetic, ChildStage::Adult);
        addChild(invalidHoused, ChildStage::Adult);
        addChild(invalidMarriedPlayer, ChildStage::Adult);
        addChild(validLocArrival, ChildStage::Adult);
        addChild(validPosArrival, ChildStage::Adult);
        addChild(validTimeout, ChildStage::Adult);

        const HouseId house{ 0x00038100u };
        (void)ApplyRegisterHouse(ws, house, RefId{ 0x00038101u }, true);
        (void)ApplyRegisterTenant(ws, invalidHoused.raw(), house, true, true);
        (void)ws.TransitionRelationship(ActorId{ invalidMarriedPlayer.raw() }, ActorId::Player(), RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);

        for (ChildId cid : { invalidNonAdult, invalidSynthetic, invalidHoused, invalidMarriedPlayer }) {
            ws.household.Write().UpsertAdultChildTravel(cid, AdultChildTravelRecord{
                .targetMarkerId = RefId{ 0x00038201u },
                .assignedGameDay = 1.0f,
                .arrivedGameDay = -1.0f,
                .stayDurationDays = 3.0f
            });
        }

        // validLocArrival has assignedGameDay=0 (timeout elapsed), but arrives NOW -> must NOT rotate on arrival tick
        ws.household.Write().UpsertAdultChildTravel(validLocArrival, AdultChildTravelRecord{
            .targetMarkerId = RefId{ 0x00038202u },
            .targetLocationId = LocationId{ 0x00038302u },
            .assignedGameDay = 0.0f,
            .arrivedGameDay = -1.0f,
            .stayDurationDays = 3.0f
        });
        // validPosArrival arrives via distance <= 300 units in same cell
        const RefId markerPos{ 0x00038203u };
        ws.household.Write().UpsertAdultChildTravel(validPosArrival, AdultChildTravelRecord{
            .targetMarkerId = markerPos,
            .assignedGameDay = 15.0f,
            .arrivedGameDay = -1.0f,
            .stayDurationDays = 3.0f
        });
        // validTimeout has never arrived for >= 10 days -> needs rotation
        ws.household.Write().UpsertAdultChildTravel(validTimeout, AdultChildTravelRecord{
            .targetMarkerId = RefId{ 0x00038204u },
            .assignedGameDay = 5.0f,
            .arrivedGameDay = -1.0f,
            .stayDurationDays = 3.0f
        });

        SpatialActorSnapshot spatial{};
        spatial.Clear();
        spatial.SetMetadata(20.0f, 1u);
        spatial.AddSample(LoadedActorSample{
            .refId = RefId{ validLocArrival.raw() },
            .currentLocationId = LocationId{ 0x00038302u }
        });
        spatial.AddSample(LoadedActorSample{
            .refId = RefId{ validPosArrival.raw() },
            .parentCellId = CellId{ 0x00038400u },
            .x = 100.0f, .y = 100.0f, .z = 0.0f
        });
        spatial.AddSample(LoadedActorSample{
            .refId = markerPos,
            .parentCellId = CellId{ 0x00038400u },
            .x = 250.0f, .y = 100.0f, .z = 0.0f  // dist = 150 <= 300
        });
        spatial.FinalizeSortAndDedupe();

        const auto tick1 = EvaluateTravelTick(ws, 20.0f, spatial);
        MARAS_CHECK_EQ(tick1.unregisteredInvalidAdults.size(), std::size_t{ 4 });
        MARAS_CHECK_EQ(tick1.arrivedChildren.size(), std::size_t{ 2 });
        MARAS_REQUIRE_EQ(tick1.childrenNeedingRotation.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(tick1.childrenNeedingRotation[0], validTimeout);

        // Next tick after stayDurationDays (3.0) elapses for validLocArrival & validPosArrival -> both rotate
        const auto tick2 = EvaluateTravelTick(ws, 24.0f, spatial);
        MARAS_CHECK_EQ(tick2.childrenNeedingRotation.size(), std::size_t{ 3 });

        // Busy adult child (player teammate / in combat / in scene / disabled) is skipped by EvaluateTravelTick
        {
            SpatialActorSnapshot busySpatial{};
            busySpatial.Clear();
            busySpatial.SetMetadata(25.0f, 2u);
            LoadedActorSample teammateSample{ .refId = RefId{ validTimeout.raw() } };
            teammateSample.SetFlag(LoadedActorFlags::IsPlayerTeammate, true);
            busySpatial.AddSample(teammateSample);
            busySpatial.FinalizeSortAndDedupe();
            const auto busyTick = EvaluateTravelTick(ws, 25.0f, busySpatial);
            MARAS_CHECK(std::find(
                            busyTick.childrenNeedingRotation.begin(),
                            busyTick.childrenNeedingRotation.end(),
                            validTimeout) == busyTick.childrenNeedingRotation.end());
        }
    }

    MARAS_TEST(DomainHousehold, TravelEligibilityAndUnassignedAdultDiscovery) {
        WorldState ws{};
        DefaultActorMetadataProvider meta{};

        const ChildId newlySpawnedAdult{ 0x00038501u };
        const ChildId nullMarkerAdult{ 0x00038502u };
        const ChildId youngChild{ 0x00038503u };
        const ChildId syntheticAdult{ 0xFF700002u };
        const ChildId deceasedAdult{ 0x00038504u };
        const ChildId housedAdult{ 0x00038505u };
        const ChildId marriedAdult{ 0x00038506u };

        auto addChild = [&](ChildId cid, ChildStage stage) {
            ChildRecord r{};
            r.childId = cid;
            r.stage = stage;
            ws.lineage.Write().UpsertChild(std::move(r));
        };
        addChild(newlySpawnedAdult, ChildStage::Adult);
        addChild(nullMarkerAdult, ChildStage::Adult);
        addChild(youngChild, ChildStage::Child);
        addChild(syntheticAdult, ChildStage::Adult);
        addChild(deceasedAdult, ChildStage::Adult);
        addChild(housedAdult, ChildStage::Adult);
        addChild(marriedAdult, ChildStage::Adult);

        const HouseId house{ 0x00038600u };
        MARAS_REQUIRE(ApplyRegisterHouse(ws, house, RefId{ 0x00038601u }, true));
        MARAS_REQUIRE(ApplyRegisterTenant(ws, housedAdult.raw(), house, true, false));
        (void)ws.TransitionRelationship(
            ActorId{ marriedAdult.raw() },
            ActorId::Player(),
            RelationshipStatus::Married,
            1.0f,
            ActorId::Player(),
            meta);

        DeceasedActorRecord deadRec{};
        deadRec.refId = RefId{ deceasedAdult.raw() };
        deadRec.baseId = BaseId{ 0x00038650u };
        deadRec.deathTimestamp = 5.0f;
        ws.deceased.Write().UpsertRecord(std::move(deadRec));

        ws.household.Write().UpsertAdultChildTravel(deceasedAdult, AdultChildTravelRecord{
            .targetMarkerId = RefId{ 0x00038701u },
            .assignedGameDay = 4.0f,
            .arrivedGameDay = -1.0f,
            .stayDurationDays = 3.0f
        });
        ws.household.Write().UpsertAdultChildTravel(nullMarkerAdult, AdultChildTravelRecord{
            .targetMarkerId = RefId{},
            .assignedGameDay = 0.0f,
            .arrivedGameDay = -1.0f,
            .stayDurationDays = 3.0f
        });

        const auto snap1 = ws.Snapshot();
        MARAS_CHECK(IsTravelEligibleAdultChild(ws, newlySpawnedAdult));
        MARAS_CHECK(IsTravelEligibleAdultChild(snap1, newlySpawnedAdult));
        MARAS_CHECK(IsTravelEligibleAdultChild(ws, nullMarkerAdult));
        MARAS_CHECK(IsTravelEligibleAdultChild(snap1, nullMarkerAdult));
        MARAS_CHECK(!IsTravelEligibleAdultChild(ws, youngChild));
        MARAS_CHECK(!IsTravelEligibleAdultChild(snap1, youngChild));
        MARAS_CHECK(!IsTravelEligibleAdultChild(ws, syntheticAdult));
        MARAS_CHECK(!IsTravelEligibleAdultChild(snap1, syntheticAdult));
        MARAS_CHECK(!IsTravelEligibleAdultChild(ws, deceasedAdult));
        MARAS_CHECK(!IsTravelEligibleAdultChild(snap1, deceasedAdult));
        MARAS_CHECK(!IsTravelEligibleAdultChild(ws, housedAdult));
        MARAS_CHECK(!IsTravelEligibleAdultChild(snap1, housedAdult));
        MARAS_CHECK(!IsTravelEligibleAdultChild(ws, marriedAdult));
        MARAS_CHECK(!IsTravelEligibleAdultChild(snap1, marriedAdult));

        SpatialActorSnapshot spatial{};
        const auto tick1 = EvaluateTravelTick(ws, 10.0f, spatial);
        MARAS_REQUIRE_EQ(tick1.unregisteredInvalidAdults.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(tick1.unregisteredInvalidAdults[0], deceasedAdult);
        MARAS_CHECK_EQ(tick1.childrenNeedingRotation.size(), std::size_t{ 0 });
        MARAS_REQUIRE_EQ(tick1.unassignedEligibleAdults.size(), std::size_t{ 2 });
        MARAS_CHECK_EQ(tick1.unassignedEligibleAdults[0], newlySpawnedAdult);
        MARAS_CHECK_EQ(tick1.unassignedEligibleAdults[1], nullMarkerAdult);

        // Assign valid travel records to newlySpawnedAdult & nullMarkerAdult, then divorce/evict the other two
        ws.household.Write().UpsertAdultChildTravel(newlySpawnedAdult, AdultChildTravelRecord{
            .targetMarkerId = RefId{ 0x00038702u },
            .assignedGameDay = 10.0f,
            .arrivedGameDay = -1.0f,
            .stayDurationDays = 3.0f
        });
        ws.household.Write().UpsertAdultChildTravel(nullMarkerAdult, AdultChildTravelRecord{
            .targetMarkerId = RefId{ 0x00038703u },
            .assignedGameDay = 10.0f,
            .arrivedGameDay = -1.0f,
            .stayDurationDays = 3.0f
        });
        (void)ws.PromoteToDivorced(
            ActorId{ marriedAdult.raw() },
            ActorId::Player(),
            11.0f,
            ActorId::Player(),
            meta);
        MARAS_REQUIRE(ApplyRemoveTenant(ws, housedAdult.raw()));

        const auto snap2 = ws.Snapshot();
        MARAS_CHECK(IsTravelEligibleAdultChild(ws, housedAdult));
        MARAS_CHECK(IsTravelEligibleAdultChild(snap2, housedAdult));
        MARAS_CHECK(IsTravelEligibleAdultChild(ws, marriedAdult));
        MARAS_CHECK(IsTravelEligibleAdultChild(snap2, marriedAdult));

        const auto tick2 = EvaluateTravelTick(ws, 11.0f, spatial);
        MARAS_CHECK_EQ(tick2.unregisteredInvalidAdults.size(), std::size_t{ 0 });
        MARAS_CHECK_EQ(tick2.childrenNeedingRotation.size(), std::size_t{ 0 });
        MARAS_REQUIRE_EQ(tick2.unassignedEligibleAdults.size(), std::size_t{ 2 });
        MARAS_CHECK_EQ(tick2.unassignedEligibleAdults[0], housedAdult);
        MARAS_CHECK_EQ(tick2.unassignedEligibleAdults[1], marriedAdult);
    }

    MARAS_TEST(DomainHousehold, DeceasedQueriesMaskSecretAffairsAndUndiscoveredPaternity) {
        WorldState ws{};
        const ActorId camilla{ 0x00039001u };
        const BaseId camillaBase{ 0x00039101u };
        const ActorId sven{ 0x00039002u };
        const BaseId svenBase{ 0x00039102u };
        const ActorId faendal{ 0x00039003u };
        const BaseId faendalBase{ 0x00039103u };

        DeceasedActorRecord sp{};
        sp.refId = camilla.AsRefId();
        sp.baseId = camillaBase;
        sp.deathTimestamp = 10.0f;
        sp.partnersAtDeath.push_back(DeceasedPartnerEntry{
            .partnerBaseId = svenBase,
            .partnerRefId = sven.AsRefId(),
            .partnerName = "Sven",
            .statusAtDeath = RelationshipStatus::Married
        });
        // Undiscovered secret affair with Faendal: publicStatusAtDeath = Unknown
        sp.partnersAtDeath.push_back(DeceasedPartnerEntry{
            .partnerBaseId = faendalBase,
            .partnerRefId = faendal.AsRefId(),
            .partnerName = "Faendal",
            .statusAtDeath = RelationshipStatus::Lover,
            .isSecretAffair = true,
            .publicStatusAtDeath = RelationshipStatus::Unknown
        });
        // Secret affair with former ex where publicStatusAtDeath = ExDating
        const ActorId exSp{ 0x00039004u };
        const BaseId exBase{ 0x00039104u };
        sp.partnersAtDeath.push_back(DeceasedPartnerEntry{
            .partnerBaseId = exBase,
            .partnerRefId = exSp.AsRefId(),
            .partnerName = "Ex",
            .statusAtDeath = RelationshipStatus::Lover,
            .isSecretAffair = true,
            .publicStatusAtDeath = RelationshipStatus::ExDating
        });
        ws.deceased.Write().UpsertRecord(std::move(sp));

        // Deceased child with undiscovered paternity secret pointing publicly to Player
        const ChildId deadChild{ 0x00039201u };
        DeceasedActorRecord dc{};
        dc.refId = RefId{ deadChild.raw() };
        dc.baseId = BaseId{ deadChild.raw() };
        dc.isChild = true;
        dc.deathTimestamp = 12.0f;
        dc.childInfo = DeceasedChildMetadata{
            .bioMotherBaseId = camillaBase,
            .bioFatherBaseId = faendalBase,
            .publicBioFatherBaseId = BaseId{ kPlayerBaseRawId },
            .hasUndiscoveredPaternitySecret = true
        };
        ws.deceased.Write().UpsertRecord(std::move(dc));

        const auto snap = ws.Snapshot();
        MARAS_CHECK(WasMarriedTo(snap, camilla, sven, camillaBase, svenBase));
        // Faendal is masked completely (Unknown public status)
        MARAS_CHECK(GetDeceasedPartnersOf(snap, faendal, faendalBase).empty());
        // Ex is seen only as Ex (WasExOf true), not active partner
        MARAS_CHECK(WasExOf(snap, camilla, exSp, camillaBase, exBase));
        MARAS_CHECK(GetDeceasedPartnersOf(snap, exSp, exBase).empty());

        // Child paternity masks true bioFather (faendal) and exposes publicBioFather (Player)
        MARAS_CHECK(GetDeceasedChildrenOf(snap, faendal, faendalBase).empty());
        const auto playerDeadChildren = GetDeceasedChildrenOf(snap, ActorId::Player());
        MARAS_REQUIRE_EQ(playerDeadChildren.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(playerDeadChildren[0], deadChild);
        // UnknownFather must never match
        MARAS_CHECK(GetDeceasedChildrenOf(snap, ActorId::UnknownFather()).empty());
    }

    MARAS_TEST(DomainHousehold, HouseholdRelocationAndDivorceTenantEviction) {
        WorldState ws{};
        DefaultActorMetadataProvider meta{};
        const HouseId breezehome{ 0x00039501u };
        const ActorId spouseA{ 0x00039601u };
        const ActorId spouseB{ 0x00039602u };
        const ChildId child{ 0x00039701u };

        ws.settings.Write().enablePlayerPolygamy = true;
        ws.settings.Write().childCustodyPlayerPolicy = ChildCustodyPlayerPolicy::AlwaysWithPlayer;
        (void)ApplyRegisterHouse(ws, breezehome, RefId{ 0x00039502u }, true);
        (void)ws.TransitionRelationship(ActorId::Player(), spouseA, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)ws.TransitionRelationship(ActorId::Player(), spouseB, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)ApplyRegisterTenant(ws, spouseA.raw(), breezehome, true, false);
        (void)ApplyRegisterTenant(ws, spouseB.raw(), breezehome, true, false);
        (void)ApplyRegisterTenant(ws, child.raw(), breezehome, true, true);

        ChildRecord crec{};
        crec.childId = child;
        crec.stage = ChildStage::Child;
        crec.guardians.Assign(ActorId::Player(), spouseA);
        ws.lineage.Write().UpsertChild(std::move(crec));

        // Divorcing spouseA removes spouseA from tenantOrder & clears child guardian if policy demands,
        // while keeping Player-custodied child in breezehome
        (void)ws.BreakupPair(ActorId::Player(), spouseA, RelationshipStatus::Divorced, 10.0f, ActorId::Player(), meta);
        (void)ApplyRemoveTenant(ws, spouseA.raw());
        MARAS_CHECK(ws.household.Read().GetTenantHouse(spouseA.raw()).IsNull());
        MARAS_CHECK_EQ(ws.household.Read().GetTenantHouse(spouseB.raw()), breezehome);
        MARAS_CHECK_EQ(ws.household.Read().GetTenantHouse(child.raw()), breezehome);
    }

    MARAS_TEST(DomainHousehold, SleepPaidAffectionAndRestedBuffPlan) {
        WorldState ws{};
        DefaultActorMetadataProvider meta{};
        const HouseId breezehome{ 0x00039801u };
        const HouseId tavernHouse{ 0x00039899u };
        const ActorId spouse{ 0x00039901u };
        const ActorId lover{ 0x00039902u };
        const ActorId dating{ 0x00039903u };
        const ActorId candidate{ 0x00039904u };
        const ActorId exSpouse{ 0x00039905u };
        const ChildId child{ 0x00039A01u };

        ws.settings.Write().enablePlayerPolygamy = true;
        (void)ApplyRegisterHouse(ws, breezehome, RefId{ 0x00039802u }, true);
        (void)ws.TransitionRelationship(ActorId::Player(), spouse, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)ws.TransitionRelationship(ActorId::Player(), lover, RelationshipStatus::Lover, 1.0f, ActorId::Player(), meta);
        (void)ws.TransitionRelationship(ActorId::Player(), dating, RelationshipStatus::Dating, 1.0f, ActorId::Player(), meta);
        (void)ws.TransitionRelationship(ActorId::Player(), candidate, RelationshipStatus::Candidate, 1.0f, ActorId::Player(), meta);
        (void)ws.TransitionRelationship(ActorId::Player(), exSpouse, RelationshipStatus::Divorced, 1.0f, ActorId::Player(), meta);

        (void)ApplyRegisterTenant(ws, spouse.raw(), breezehome, true, false);
        (void)ApplyRegisterTenant(ws, lover.raw(), breezehome, true, false);
        (void)ApplyRegisterTenant(ws, child.raw(), breezehome, true, true);

        ChildRecord crec{};
        crec.childId = child;
        crec.stage = ChildStage::Child;
        crec.guardians.Assign(ActorId::Player(), spouse);
        ws.lineage.Write().UpsertChild(std::move(crec));

        const auto snap = ws.Snapshot();

        // Same-cell affection eligibility: Married/Engaged/Dating/Lover only, deduplicated
        const std::vector<ActorId> sameCell{
            ActorId::Player(), spouse, spouse, dating, candidate, exSpouse
        };
        const auto paid = EvaluateSleepPaidAffectionPartners(snap, sameCell);
        MARAS_REQUIRE_EQ(paid.size(), std::size_t{ 2 });
        MARAS_CHECK_EQ(paid[0], spouse);
        MARAS_CHECK_EQ(paid[1], dating);

        // Spouse + Child present -> MarriageSleep + AdoptionMale/Female depending on player sex
        const std::vector<std::uint32_t> spouseAndChild{ spouse.raw(), child.raw() };
        const auto spouseMalePlan = EvaluateSleepRestedPlan(snap, breezehome, spouseAndChild, ActorSex::Male);
        MARAS_CHECK_EQ(spouseMalePlan.partnerBuff, PartnerSleepBuff::MarriageSleep);
        MARAS_CHECK_EQ(spouseMalePlan.childBuff, ChildSleepBuff::AdoptionMale);

        const auto spouseFemalePlan = EvaluateSleepRestedPlan(snap, breezehome, spouseAndChild, ActorSex::Female);
        MARAS_CHECK_EQ(spouseFemalePlan.partnerBuff, PartnerSleepBuff::MarriageSleep);
        MARAS_CHECK_EQ(spouseFemalePlan.childBuff, ChildSleepBuff::AdoptionFemale);

        // Lover overrides MarriageSleep to LoversRadiance when also present
        const std::vector<std::uint32_t> spouseLoverPresent{ spouse.raw(), lover.raw() };
        const auto loverPlan = EvaluateSleepRestedPlan(snap, breezehome, spouseLoverPresent, ActorSex::Male);
        MARAS_CHECK_EQ(loverPlan.partnerBuff, PartnerSleepBuff::LoversRadiance);
        MARAS_CHECK_EQ(loverPlan.childBuff, ChildSleepBuff::None);

        // Non-player-house yields None even when partner IDs are present
        const auto tavernPlan = EvaluateSleepRestedPlan(snap, tavernHouse, spouseLoverPresent, ActorSex::Male);
        MARAS_CHECK_EQ(tavernPlan, SleepRestedPlan{});
    }

    MARAS_TEST(DomainHousehold, ChildForcegreetPetAllowanceAndChestRules) {
        struct MinMaxRng final : public IRng {
            bool returnMaxInt{ false };
            float NextFloat(float minVal = 0.0f, float = 1.0f) override { return minVal; }
            std::int32_t NextInt(std::int32_t minVal, std::int32_t maxVal) override {
                return returnMaxInt ? maxVal : minVal;
            }
        };

        WorldState ws{};
        const HouseId breezehome{ 0x0003B001u };
        const ChildId childA{ 0x0003B101u };
        const ChildId childB{ 0x0003B102u };
        const ChildId synChild{ 0xFF700010u };

        (void)ApplyRegisterHouse(ws, breezehome, RefId{ 0x0003B002u }, true);

        ChildHouseholdRecord stA{};
        stA.childId = childA;
        stA.currentHouseId = breezehome;
        stA.isNewlyAdopted = true;
        ChildHouseholdRecord stB{};
        stB.childId = childB;
        stB.currentHouseId = breezehome;
        ChildHouseholdRecord stSyn{};
        stSyn.childId = synChild;
        stSyn.currentHouseId = breezehome;
        stSyn.isNewlyAdopted = true;

        ws.household.Write().UpsertChildState(stA);
        ws.household.Write().UpsertChildState(stB);
        ws.household.Write().UpsertChildState(stSyn);

        MinMaxRng rng{};
        ForcegreetSelectionInput fgIn{};
        fgIn.houseId = breezehome;
        fgIn.currentGameDays = 50.0f;

        // Event 2: newly adopted + chest not yet introduced
        const auto ev2 = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng);
        MARAS_CHECK_EQ(ev2.eventNumber, 2);
        MARAS_CHECK_EQ(ev2.eventChild, childA);
        MARAS_CHECK(ev2.markChestIntroduced);
        MARAS_CHECK(ev2.clearNewlyAdoptedForHouse);

        // Event 1: newly adopted + chest already introduced
        ws.household.Write().SetChildChestIntroduced(true);
        const auto ev1 = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng);
        MARAS_CHECK_EQ(ev1.eventNumber, 1);
        MARAS_CHECK_EQ(ev1.eventChild, childA);
        MARAS_CHECK(!ev1.markChestIntroduced);

        // Event 3: no newly adopted children, chest not introduced -> weighted chest intro
        ws.household.Write().SetChildChestIntroduced(false);
        ws.household.Write().FindChildStateMutable(childA)->isNewlyAdopted = false;
        const auto ev3 = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng);
        MARAS_CHECK_EQ(ev3.eventNumber, 3);
        MARAS_CHECK(!ev3.eventChild.IsNull());
        MARAS_CHECK(ev3.eventChild != synChild);
        MARAS_CHECK(ev3.markChestIntroduced);

        // Event 4: pet adoption when animal companion present & childA not pet-banned
        ws.household.Write().SetChildChestIntroduced(true);
        fgIn.hasAnimalCompanion = true;
        const auto ev4 = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng);
        MARAS_CHECK_EQ(ev4.eventNumber, 4);
        MARAS_CHECK_EQ(ev4.eventChild, childA);

        // Event 5: critter adoption when childA pet-banned (e.g. retry cooldown) & minVal(1) < 10
        ws.household.Write().FindChildStateMutable(childA)->petBanned = true;
        ws.household.Write().FindChildStateMutable(childB)->petId = RefId{ 0x0003B901u };
        const auto ev5 = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng);
        MARAS_CHECK_EQ(ev5.eventNumber, 5);
        MARAS_CHECK_EQ(ev5.eventChild, childA);

        // Event 6 & 7: Name-calling 1 -> then after playedScene1 -> Name-calling 2 -> blocked when nameCallingUsedLast=true
        ws.household.Write().FindChildStateMutable(childA)->critterBanned = true;
        ws.household.Write().FindChildStateMutable(childB)->critterBanned = true;
        const auto ev6 = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng);
        MARAS_CHECK_EQ(ev6.eventNumber, 6);
        MARAS_CHECK_EQ(ev6.sceneChild1, childA);
        MARAS_CHECK_EQ(ev6.sceneChild2, childB);

        ws.household.Write().FindChildStateMutable(childA)->playedScene1 = true;
        const auto ev7 = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng);
        MARAS_CHECK_EQ(ev7.eventNumber, 7);
        MARAS_CHECK_EQ(ev7.sceneChild1, childA);
        MARAS_CHECK_EQ(ev7.sceneChild2, childB);

        // Name-calling suppressed when used last; clears flag on generic 10-13 selection
        ws.household.Write().SetNameCallingUsedLast(true);
        const auto evGeneric = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng);
        MARAS_CHECK(evGeneric.eventNumber >= 10 && evGeneric.eventNumber <= 13);
        MARAS_CHECK(evGeneric.clearNameCallingUsedLast);

        // Fallback helper always returns 10..13 + clears nameCallingUsedLast
        const auto fb = PlanGenericForcegreetFallback(ws.Snapshot(), breezehome, 50.0f, rng);
        MARAS_CHECK(fb.eventNumber >= 10 && fb.eventNumber <= 13);
        MARAS_CHECK(fb.clearNameCallingUsedLast);

        // Physical Stage 1 (BF Infant) is strictly excluded from forcegreet selection
        {
            WorldState infWs{};
            const ChildId physInfant{ 0x0003B199u };
            (void)ApplyRegisterHouse(infWs, breezehome, RefId{ 0x0003B002u }, true);
            ChildRecord infRec{};
            infRec.childId = physInfant;
            infRec.stage = ChildStage::Infant;
            infWs.lineage.Write().UpsertChild(infRec);
            ChildHouseholdRecord infHh{};
            infHh.childId = physInfant;
            infHh.currentHouseId = breezehome;
            infHh.isNewlyAdopted = true;
            infWs.household.Write().UpsertChildState(infHh);

            const auto infPlan = PlanReadyForcegreetEvent(infWs.Snapshot(), fgIn, rng);
            MARAS_CHECK_EQ(infPlan.eventNumber, 0);
            MARAS_CHECK(infPlan.eventChild.IsNull());
            const auto infFb = PlanGenericForcegreetFallback(infWs.Snapshot(), breezehome, 50.0f, rng);
            MARAS_CHECK_EQ(infFb.eventNumber, 0);
            MARAS_CHECK(infFb.eventChild.IsNull());
        }

        // Children born to or presumed born to the Player are excluded from newly-adopted Events 1 & 2
        {
            const ChildId bioByMom{ 0x0003B1A1u };
            const ChildId bioByDad{ 0x0003B1A2u };
            const ChildId presumedChild{ 0x0003B1A3u };
            const ChildId adoptedOrphan{ 0x0003B1A4u };
            const ActorId spouseNpc{ 0x0003B1F0u };
            const ActorId paramourNpc{ 0x0003B1F1u };

            WorldState bioWs{};
            (void)ApplyRegisterHouse(bioWs, breezehome, RefId{ 0x0003B002u }, true);
            bioWs.relationships.Write().GetOrCreateEdge(spouseNpc, ActorId::Player()).status =
                RelationshipStatus::Married;

            auto addChild = [&](ChildId cid, ActorId bioM, ActorId bioF, ActorId presumedF, bool adopted, bool houseNow) {
                ChildRecord lr{};
                lr.childId = cid;
                lr.stage = ChildStage::Child;
                lr.bioMother = bioM;
                lr.bioFather = bioF;
                lr.presumedFather = presumedF;
                lr.isAdopted = adopted;
                lr.guardians.Assign(ActorId::Player(), spouseNpc);
                bioWs.lineage.Write().UpsertChild(lr);
                if (houseNow) {
                    ChildHouseholdRecord hr{};
                    hr.childId = cid;
                    hr.currentHouseId = breezehome;
                    hr.isNewlyAdopted = true;
                    bioWs.household.Write().UpsertChildState(hr);
                }
            };

            addChild(bioByMom, ActorId::Player(), spouseNpc, {}, false, true);
            addChild(bioByDad, spouseNpc, ActorId::Player(), {}, false, true);
            addChild(presumedChild, spouseNpc, paramourNpc, ActorId::Player(), false, true);

            // Even if legacy saves had isNewlyAdopted=true, none of these 3 get Events 1 or 2
            ForcegreetSelectionInput bioIn{};
            bioIn.houseId = breezehome;
            bioIn.currentGameDays = 50.0f;
            bioIn.critterChance = 0;
            bioIn.nameCallingChance = 0;

            const auto chestOnly = PlanReadyForcegreetEvent(bioWs.Snapshot(), bioIn, rng);
            MARAS_CHECK_EQ(chestOnly.eventNumber, 3);
            MARAS_CHECK(!chestOnly.clearNewlyAdoptedForHouse);

            bioWs.household.Write().SetChildChestIntroduced(true);
            const auto normalOnly = PlanReadyForcegreetEvent(bioWs.Snapshot(), bioIn, rng);
            MARAS_CHECK(normalOnly.eventNumber >= 10 && normalOnly.eventNumber <= 13);

            // Adding a genuinely adopted orphan in the same house picks ONLY that orphan for Event 1
            addChild(adoptedOrphan, {}, {}, {}, true, true);
            const auto orphanEv = PlanReadyForcegreetEvent(bioWs.Snapshot(), bioIn, rng);
            MARAS_CHECK_EQ(orphanEv.eventNumber, 1);
            MARAS_CHECK_EQ(orphanEv.eventChild, adoptedOrphan);

            // Relocating an unhoused bio/presumed child into a house does NOT stamp isNewlyAdopted=true
            const ChildId unhousedPresumed{ 0x0003B1A5u };
            addChild(unhousedPresumed, spouseNpc, paramourNpc, ActorId::Player(), false, false);
            const auto reloc = ApplyRelocateFamilyUnit(bioWs, spouseNpc.raw(), breezehome, true);
            MARAS_CHECK(reloc.targetHouseExists);
            MARAS_REQUIRE(bioWs.household.Read().FindChildState(unhousedPresumed) != nullptr);
            MARAS_CHECK(!bioWs.household.Read().FindChildState(unhousedPresumed)->isNewlyAdopted);
        }

        // Pet race suitability
        const std::vector<FormRawId> dogs{ FormRawId{ 0x000131F5u } };
        const std::vector<FormRawId> allowed{ FormRawId{ 0x000131F5u }, FormRawId{ 0x00013205u } };
        const auto dogSuit = EvaluatePetRaceSuitability(FormRawId{ 0x000131F5u }, dogs, allowed);
        MARAS_CHECK(dogSuit.isDog);
        MARAS_CHECK_EQ(dogSuit.suitabilityRank, 3);
        const auto wolfSuit = EvaluatePetRaceSuitability(FormRawId{ 0x0001320Au }, dogs, allowed);
        MARAS_CHECK(!wolfSuit.isDog);
        MARAS_CHECK_EQ(wolfSuit.suitabilityRank, 1);

        // PoorCounter deltas + floor clamping
        MARAS_CHECK_EQ(CalculateAllowancePoorDelta(0), 1);
        MARAS_CHECK_EQ(CalculateAllowancePoorDelta(25), -1);
        MARAS_CHECK_EQ(CalculateAllowancePoorDelta(100), -2);
        MARAS_CHECK_EQ(CalculateAllowancePoorDelta(500), -3);
        MARAS_CHECK_EQ(CalculateAllowancePoorDelta(1000), -5);
        MARAS_CHECK_EQ(ApplyPoorCounterDelta(2, -5), 0);
        MARAS_CHECK_EQ(ApplyPoorCounterDelta(1, 2), 3);

        // Gift tiers + regular gift deduction clamping + luck
        MARAS_CHECK_EQ(SelectChildGiftTier(24).tierIndex, 0);
        MARAS_CHECK_EQ(SelectChildGiftTier(25).tierIndex, 1);
        MARAS_CHECK_EQ(SelectChildGiftTier(50).tierIndex, 2);
        MARAS_CHECK_EQ(SelectChildGiftTier(100).tierIndex, 3);
        MARAS_CHECK_EQ(SelectChildGiftTier(250).tierIndex, 4);
        MARAS_CHECK_EQ(SelectChildGiftTier(500).tierIndex, 5);
        MARAS_CHECK_EQ(SelectChildGiftTier(1000).tierIndex, 6);

        rng.returnMaxInt = true;  // luck -> 2, max deduction clamped to childGold
        const auto regMax = PlanChildRegularGift(60, rng);
        MARAS_CHECK_EQ(regMax.tierIndex, 2);
        MARAS_CHECK_EQ(regMax.count, 2);
        MARAS_CHECK_EQ(regMax.goldDeduction, 60);

        // Chest refill: poorest/<=25 children yield no bonus, richest > 25 yields bonus tier & gold deduction
        rng.returnMaxInt = false;
        const std::vector<std::pair<ChildId, std::int32_t>> lowGold{ { childA, 25 } };
        const auto refillNoBonus = PlanChildChestRefill(lowGold, rng);
        MARAS_CHECK_EQ(refillNoBonus.junkItemCounts.size(), std::size_t{ 3 });
        MARAS_CHECK_EQ(refillNoBonus.tier0025RollCount, 1);
        MARAS_CHECK(!refillNoBonus.hasBonusGift);

        const std::vector<std::pair<ChildId, std::int32_t>> richGold{ { childA, 40 }, { childB, 600 } };
        const auto refillWithBonus = PlanChildChestRefill(richGold, rng);
        MARAS_CHECK(refillWithBonus.hasBonusGift);
        MARAS_CHECK_EQ(refillWithBonus.richestChild, childB);
        MARAS_CHECK_EQ(refillWithBonus.bonusGiftTierIndex, 5);
        MARAS_CHECK(refillWithBonus.bonusGoldDeduction >= 250 && refillWithBonus.bonusGoldDeduction <= 500);
    }

    MARAS_TEST(DomainHousehold, MultiSpouseSharedCellDeltasSleepAdultGuardAndForcegreetTenantFallback) {
        struct ZeroRng final : public IRng {
            float NextFloat(float minVal = 0.0f, float = 1.0f) override { return minVal; }
            std::int32_t NextInt(std::int32_t minVal, std::int32_t) override { return minVal; }
        };

        WorldState ws{};
        DefaultActorMetadataProvider meta{};
        const HouseId breezehome{ 0x0003C001u };
        const CellId sharedCell{ 0x0003C010u };
        const ActorId spouse1{ 0x0003C101u };
        const ActorId spouse2{ 0x0003C102u };
        const ChildId adultChild{ 0x0003C201u };
        const ChildId tenantChild{ 0x0003C202u };

        ws.settings.Write().enablePlayerPolygamy = true;
        for (ActorId id : { spouse1, spouse2 }) {
            ActorProfileRecord p{};
            p.refId = id.AsRefId();
            p.baseId = BaseId{ id.raw() + 0x100u };
            p.isRegisteredAdult = true;
            ws.actors.Write().Upsert(p);
            (void)ws.PromoteToMarried(ActorId::Player(), id, 1.0f, ActorId::Player(), meta);
        }

        // 1. StopSharingForSpouseWithDeltas ref-counts multiple spouses on the same shared cell
        {
            SharedCellRecord cellRec{};
            cellRec.sharedWithPlayer = true;
            cellRec.originalPublicRecorded = true;
            cellRec.originalPublicState = false;
            cellRec.sharingSpouses.insert(spouse1);
            cellRec.sharingSpouses.insert(spouse2);
            ws.household.Write().UpsertSharedCell(sharedCell, cellRec);

            const auto firstStop = ws.StopSharingForSpouseWithDeltas(spouse1);
            MARAS_CHECK(firstStop.changed);
            MARAS_REQUIRE_EQ(firstStop.stoppedSharingSpouses.size(), std::size_t{ 1 });
            MARAS_CHECK_EQ(firstStop.stoppedSharingSpouses[0], spouse1);
            MARAS_CHECK(firstStop.restoredSharedCells.empty());
            MARAS_CHECK(ws.household->IsCellSharedWithPlayer(sharedCell));

            const auto secondStop = ws.StopSharingForSpouseWithDeltas(spouse2);
            MARAS_CHECK(secondStop.changed);
            MARAS_REQUIRE_EQ(secondStop.stoppedSharingSpouses.size(), std::size_t{ 1 });
            MARAS_CHECK_EQ(secondStop.stoppedSharingSpouses[0], spouse2);
            MARAS_REQUIRE_EQ(secondStop.restoredSharedCells.size(), std::size_t{ 1 });
            MARAS_CHECK_EQ(secondStop.restoredSharedCells[0].cellId, sharedCell);
            MARAS_CHECK(!ws.household->IsCellSharedWithPlayer(sharedCell));
        }

        // 2. ComputeSpouseMultiplier excludes deceased spouse from livingMarriedCount
        {
            const float twoLivingMult = ComputeSpouseMultiplier(ws.Snapshot(), spouse1);
            (void)ws.RecordActorDeath(spouse2, 5.0f, false, ActorId{}, meta);
            const float oneLivingMult = ComputeSpouseMultiplier(ws.Snapshot(), spouse1);
            MARAS_CHECK(twoLivingMult > 0.0f);
            MARAS_CHECK(oneLivingMult > twoLivingMult);
        }

        // 3. EvaluateSleepRestedPlan ignores ChildStage::Adult without ChildHouseholdRecord & handles null house
        {
            (void)ApplyRegisterHouse(ws, breezehome, RefId{ 0x0003C002u }, true);
            ChildRecord adultRec{};
            adultRec.childId = adultChild;
            adultRec.stage = ChildStage::Adult;
            adultRec.guardians.Assign(ActorId::Player(), spouse1);
            ws.lineage.Write().UpsertChild(adultRec);
            (void)ApplyRegisterTenant(ws, adultChild.raw(), breezehome, true, false);

            const std::vector<std::uint32_t> onlyAdultChild{ adultChild.raw() };
            const auto adultPlan = EvaluateSleepRestedPlan(
                ws.Snapshot(), breezehome, onlyAdultChild, ActorSex::Male);
            MARAS_CHECK_EQ(adultPlan.partnerBuff, PartnerSleepBuff::None);
            MARAS_CHECK_EQ(adultPlan.childBuff, ChildSleepBuff::None);
            MARAS_CHECK_EQ(
                EvaluateSleepRestedPlan(ws.Snapshot(), HouseId{}, onlyAdultChild, ActorSex::Male),
                SleepRestedPlan{});
        }

        // 4. PlanReadyForcegreetEvent falls back to GetTenantHouse when currentHouseId is null
        {
            ChildHouseholdRecord chRec{};
            chRec.childId = tenantChild;
            chRec.isNewlyAdopted = true;
            ws.household.Write().UpsertChildState(chRec);
            (void)ApplyRegisterTenant(ws, tenantChild.raw(), breezehome, true, true);

            ZeroRng rng{};
            ForcegreetSelectionInput fgIn{};
            fgIn.houseId = breezehome;
            fgIn.currentGameDays = 20.0f;

            const auto plan = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng);
            MARAS_CHECK_EQ(plan.eventNumber, 2);
            MARAS_CHECK_EQ(plan.eventChild, tenantChild);
            MARAS_CHECK(plan.markChestIntroduced);
            MARAS_CHECK(plan.clearNewlyAdoptedForHouse);
        }
    }

    MARAS_TEST(DomainHousehold, ChildAnchoredRelocationAndMarriageSpouseStayAtHome) {
        const HouseId breezehome{ 0x00020098u };
        const HouseId proudspire{ 0x0003D002u };
        const RefId markerA{ 0x0003D010u };
        const RefId markerB{ 0x0003D020u };
        const ActorId serana{ 0x02002B74u };
        const ActorId unrelatedNpc{ 0x0003D100u };
        const ActorId deceasedSpouse{ 0x0003D101u };
        const ChildId newChild{ 0xFF000DEEu };
        const ChildId existingSibling{ 0xFF000DE0u };

        // 1. Child-anchored relocation (moveParents = true) houses unhoused co-parent with stayAtHome = false
        //    and populates changedHouseChildren only for children changing house or lacking homeMarkerId.
        {
            WorldState ws{};
            MARAS_CHECK(ApplyRegisterHouse(ws, breezehome, markerA, true));
            MARAS_CHECK(ApplyRegisterHouse(ws, proudspire, markerB, true));

            ws.relationships.Write().GetOrCreateEdge(serana, ActorId::Player()).status =
                RelationshipStatus::Married;

            ChildRecord newRec{};
            newRec.childId = newChild;
            newRec.stage = ChildStage::Child;
            newRec.guardians.Assign(ActorId::Player(), serana);
            ws.lineage.Write().UpsertChild(newRec);

            ChildRecord sibRec{};
            sibRec.childId = existingSibling;
            sibRec.stage = ChildStage::Child;
            sibRec.guardians.Assign(ActorId::Player(), serana);
            ws.lineage.Write().UpsertChild(sibRec);

            ChildHouseholdRecord sibHh{};
            sibHh.childId = existingSibling;
            sibHh.currentHouseId = breezehome;
            sibHh.homeMarkerId = RefId{ 0xFF000DF0u };
            ws.household.Write().UpsertChildState(sibHh);
            MARAS_CHECK(ApplyRegisterTenant(ws, existingSibling.raw(), breezehome, true, true));

            const auto reloc = ApplyRelocateFamilyUnit(ws, newChild.raw(), breezehome, true);
            MARAS_CHECK(reloc.targetHouseExists);
            MARAS_CHECK(!reloc.ineligibleAdultAnchor);
            MARAS_CHECK_EQ(reloc.movedAdults.size(), std::size_t{ 1 });
            MARAS_CHECK_EQ(reloc.movedAdults[0], serana);
            MARAS_CHECK_EQ(reloc.movedChildren.size(), std::size_t{ 2 });
            MARAS_CHECK_EQ(reloc.changedHouseChildren.size(), std::size_t{ 1 });
            MARAS_CHECK_EQ(reloc.changedHouseChildren[0], newChild);

            MARAS_CHECK_EQ(ws.household.Read().GetTenantHouse(serana.raw()), breezehome);
            MARAS_CHECK(!ws.household.Read().GetTenantStayAtHome(serana.raw()));
            MARAS_CHECK_EQ(ws.household.Read().GetTenantHouse(newChild.raw()), breezehome);
            MARAS_CHECK(ws.household.Read().GetTenantStayAtHome(newChild.raw()));
            MARAS_CHECK_EQ(ws.household.Read().GetTenantHouse(existingSibling.raw()), breezehome);

            // 2. Child-anchored relocation to another house preserves already-housed spouse stayAtHome = true
            MARAS_CHECK(ApplySetTenantStayAtHome(ws, serana.raw(), true));
            const auto reloc2 = ApplyRelocateFamilyUnit(ws, newChild.raw(), proudspire, true);
            MARAS_CHECK(reloc2.targetHouseExists);
            MARAS_CHECK_EQ(reloc2.movedAdults.size(), std::size_t{ 1 });
            MARAS_CHECK_EQ(ws.household.Read().GetTenantHouse(serana.raw()), proudspire);
            MARAS_CHECK(ws.household.Read().GetTenantStayAtHome(serana.raw()));
            MARAS_CHECK_EQ(reloc2.changedHouseChildren.size(), std::size_t{ 2 });
        }

        // 3. Child-anchored relocation with moveParents = false leaves unhoused co-parent unhoused
        {
            WorldState ws{};
            MARAS_CHECK(ApplyRegisterHouse(ws, breezehome, markerA, true));
            ws.relationships.Write().GetOrCreateEdge(serana, ActorId::Player()).status =
                RelationshipStatus::Married;

            ChildRecord newRec{};
            newRec.childId = newChild;
            newRec.stage = ChildStage::Child;
            newRec.guardians.Assign(ActorId::Player(), serana);
            ws.lineage.Write().UpsertChild(newRec);

            const auto reloc = ApplyRelocateFamilyUnit(ws, newChild.raw(), breezehome, false);
            MARAS_CHECK(reloc.targetHouseExists);
            MARAS_CHECK(reloc.movedAdults.empty());
            MARAS_CHECK_EQ(reloc.movedChildren.size(), std::size_t{ 1 });
            MARAS_CHECK(ws.household.Read().GetTenantHouse(serana.raw()).IsNull());
            MARAS_CHECK_EQ(ws.household.Read().GetTenantHouse(newChild.raw()), breezehome);
        }

        // 4. Adult-anchored relocation eligibility & unhoused stayAtHome = true default
        {
            WorldState ws{};
            MARAS_CHECK(ApplyRegisterHouse(ws, breezehome, markerA, true));
            ws.relationships.Write().GetOrCreateEdge(serana, ActorId::Player()).status =
                RelationshipStatus::Married;

            DeceasedActorRecord deadRec{};
            deadRec.refId = deceasedSpouse.AsRefId();
            deadRec.baseId = BaseId{ 0x0003D901u };
            deadRec.deathTimestamp = 5.0f;
            ws.deceased.Write().UpsertRecord(std::move(deadRec));
            ws.relationships.Write().GetOrCreateEdge(deceasedSpouse, ActorId::Player()).status =
                RelationshipStatus::Married;

            const auto unrelatedReloc = ApplyRelocateFamilyUnit(ws, unrelatedNpc.raw(), breezehome, true);
            MARAS_CHECK(unrelatedReloc.targetHouseExists);
            MARAS_CHECK(unrelatedReloc.ineligibleAdultAnchor);
            MARAS_CHECK(unrelatedReloc.movedAdults.empty());
            MARAS_CHECK(ws.household.Read().GetTenantHouse(unrelatedNpc.raw()).IsNull());

            const auto deadReloc = ApplyRelocateFamilyUnit(ws, deceasedSpouse.raw(), breezehome, true);
            MARAS_CHECK(deadReloc.targetHouseExists);
            MARAS_CHECK(deadReloc.ineligibleAdultAnchor);
            MARAS_CHECK(deadReloc.movedAdults.empty());
            MARAS_CHECK(ws.household.Read().GetTenantHouse(deceasedSpouse.raw()).IsNull());

            const auto adultReloc = ApplyRelocateFamilyUnit(ws, serana.raw(), breezehome, true);
            MARAS_CHECK(adultReloc.targetHouseExists);
            MARAS_CHECK(!adultReloc.ineligibleAdultAnchor);
            MARAS_CHECK_EQ(adultReloc.movedAdults.size(), std::size_t{ 1 });
            MARAS_CHECK_EQ(ws.household.Read().GetTenantHouse(serana.raw()), breezehome);
            MARAS_CHECK(ws.household.Read().GetTenantStayAtHome(serana.raw()));
        }

        // 5. EvaluateCustodyOnMarriage auto-houses unhoused new spouse into child's home with stayAtHome = false
        {
            WorldState ws{};
            MARAS_CHECK(ApplyRegisterHouse(ws, breezehome, markerA, true));

            ChildRecord soleChild{};
            soleChild.childId = newChild;
            soleChild.stage = ChildStage::Child;
            soleChild.guardians.Assign(ActorId::Player(), ActorId{});
            ws.lineage.Write().UpsertChild(soleChild);

            ChildHouseholdRecord chState{};
            chState.childId = newChild;
            chState.currentHouseId = breezehome;
            ws.household.Write().UpsertChildState(chState);
            MARAS_CHECK(ApplyRegisterTenant(ws, newChild.raw(), breezehome, true, true));

            ws.relationships.Write().GetOrCreateEdge(serana, ActorId::Player()).status =
                RelationshipStatus::Married;
            DefaultActorMetadataProvider meta{};
            (void)ws.EvaluateCustodyOnMarriage(ActorId::Player(), serana, meta);

            MARAS_CHECK_EQ(ws.household.Read().GetTenantHouse(serana.raw()), breezehome);
            MARAS_CHECK(!ws.household.Read().GetTenantStayAtHome(serana.raw()));
        }
    }

    MARAS_TEST(DomainHousehold, NonSpouseRejectionNewlyHousedStepChildAndTrainingNonBlocking) {
        const HouseId breezehome{ 0x00020098u };
        const HouseId proudspire{ 0x0003E002u };
        const RefId markerA{ 0x0003E010u };
        const RefId markerB{ 0x0003E020u };
        const ActorId spouse{ 0x0003E101u };
        const ActorId datingPartner{ 0x0003E102u };
        const ActorId engagedPartner{ 0x0003E103u };
        const ActorId loverPartner{ 0x0003E104u };
        const ChildId stepChild{ 0xFF000EF1u };
        const ChildId trainingChild{ 0xFF700EF2u };

        // 1. Dating / Engaged / Lover partners without shared living Stage 1-2 children are ineligible for relocation
        {
            WorldState ws{};
            MARAS_CHECK(ApplyRegisterHouse(ws, breezehome, markerA, true));
            ws.relationships.Write().GetOrCreateEdge(datingPartner, ActorId::Player()).status =
                RelationshipStatus::Dating;
            ws.relationships.Write().GetOrCreateEdge(engagedPartner, ActorId::Player()).status =
                RelationshipStatus::Engaged;
            ws.relationships.Write().GetOrCreateEdge(loverPartner, ActorId::Player()).status =
                RelationshipStatus::Lover;

            for (const ActorId p : { datingPartner, engagedPartner, loverPartner }) {
                const auto res = ApplyRelocateFamilyUnit(ws, p.raw(), breezehome, true);
                MARAS_CHECK(res.targetHouseExists);
                MARAS_CHECK(res.ineligibleAdultAnchor);
                MARAS_CHECK(res.movedAdults.empty());
                MARAS_CHECK(ws.household.Read().GetTenantHouse(p.raw()).IsNull());
            }
        }

        // 2. Step-child entering from unhoused spouse is marked newlyHousedChildren once, then not on move
        {
            WorldState ws{};
            MARAS_CHECK(ApplyRegisterHouse(ws, breezehome, markerA, true));
            MARAS_CHECK(ApplyRegisterHouse(ws, proudspire, markerB, true));
            ws.relationships.Write().GetOrCreateEdge(spouse, ActorId::Player()).status =
                RelationshipStatus::Married;

            ChildRecord stepRec{};
            stepRec.childId = stepChild;
            stepRec.stage = ChildStage::Child;
            stepRec.guardians.Assign(ActorId::Player(), spouse);
            ws.lineage.Write().UpsertChild(stepRec);

            const auto firstHouse = ApplyRelocateFamilyUnit(ws, spouse.raw(), breezehome, true);
            MARAS_CHECK(firstHouse.targetHouseExists);
            MARAS_REQUIRE_EQ(firstHouse.newlyHousedChildren.size(), std::size_t{ 1 });
            MARAS_CHECK_EQ(firstHouse.newlyHousedChildren[0], stepChild);
            MARAS_REQUIRE(ws.household.Read().FindChildState(stepChild) != nullptr);
            MARAS_CHECK(ws.household.Read().FindChildState(stepChild)->isNewlyAdopted);
            MARAS_CHECK(ws.household.Read().GetTenantStayAtHome(spouse.raw()));

            // Moving spouse + child to Proudspire later does NOT mark child newlyHousedChildren again
            const auto secondHouse = ApplyRelocateFamilyUnit(ws, spouse.raw(), proudspire, true);
            MARAS_CHECK(secondHouse.newlyHousedChildren.empty());
            MARAS_CHECK_EQ(secondHouse.changedHouseChildren.size(), std::size_t{ 1 });
            MARAS_CHECK_EQ(ws.household.Read().GetTenantHouse(stepChild.raw()), proudspire);
        }

        // 3. Training / Unborn / Adult stages do NOT grant non-married child-tie relocation eligibility
        {
            WorldState ws{};
            MARAS_CHECK(ApplyRegisterHouse(ws, breezehome, markerA, true));
            ws.relationships.Write().GetOrCreateEdge(datingPartner, ActorId::Player()).status =
                RelationshipStatus::Divorced;

            ChildRecord trRec{};
            trRec.childId = trainingChild;
            trRec.stage = ChildStage::Training;
            trRec.guardians.Assign(ActorId::Player(), datingPartner);
            ws.lineage.Write().UpsertChild(trRec);

            const auto res = ApplyRelocateFamilyUnit(ws, datingPartner.raw(), breezehome, true);
            MARAS_CHECK(res.ineligibleAdultAnchor);
            MARAS_CHECK(res.movedAdults.empty());
        }
    }

    MARAS_TEST(DomainHousehold, ExpireChildOrdersSkipsCowCloneWhenUnexpiredAndClearsExpired) {
        WorldState ws{};
        const ChildId childA{ 0x0003E101u };
        const ChildId childB{ 0x0003E102u };

        ChildHouseholdRecord stA{};
        stA.childId = childA;
        stA.currentOrder = 2.0f;
        stA.orderExpiryGameDay = 15.0f;
        ws.household.Write().UpsertChildState(stA);

        ChildHouseholdRecord stB{};
        stB.childId = childB;
        stB.currentOrder = 1.0f;
        stB.orderExpiryGameDay = -1.0f;
        ws.household.Write().UpsertChildState(stB);

        // Freeze HouseholdTable via Snapshot() so any accidental .Write() would detach to a new pointer.
        const auto snapBefore = ws.Snapshot();
        const auto* ptrBefore = snapBefore.household.get();
        MARAS_CHECK(!HasExpiredChildOrders(*snapBefore.household, 14.99f));

        const auto noneExpired = ApplyExpireChildOrders(ws, 14.99f);
        MARAS_CHECK(noneExpired.empty());
        const auto snapMid = ws.Snapshot();
        MARAS_CHECK_EQ(snapMid.household.get(), ptrBefore);

        // Once game day reaches 15.0, childA expires while childB remains untouched.
        MARAS_CHECK(HasExpiredChildOrders(*snapMid.household, 15.0f));
        const auto expired = ApplyExpireChildOrders(ws, 15.0f);
        MARAS_REQUIRE_EQ(expired.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(expired[0], childA);

        const auto snapAfter = ws.Snapshot();
        MARAS_CHECK(snapAfter.household.get() != ptrBefore);
        MARAS_REQUIRE(snapAfter.household->FindChildState(childA) != nullptr);
        MARAS_CHECK_EQ(snapAfter.household->FindChildState(childA)->currentOrder, 0.0f);
        MARAS_CHECK_EQ(snapAfter.household->FindChildState(childA)->orderExpiryGameDay, -1.0f);
        MARAS_REQUIRE(snapAfter.household->FindChildState(childB) != nullptr);
        MARAS_CHECK_EQ(snapAfter.household->FindChildState(childB)->currentOrder, 1.0f);
    }

    MARAS_TEST(DomainHousehold, PlanLoadedCellBedReconciliationHandlesSharedAndUnsharedDivorceCleanup) {
        WorldState ws{};
        const CellId ysoldaHouse{ 0x000165ACu };
        const CellId carlottaHouse{ 0x000165B1u };
        const ActorId ysolda{ 0x0001A69Au };
        const RefId ysoldaBed{ 0x00093B50u };
        const RefId carlottaBed{ 0x00093B60u };
        const RefId untrackedBed{ 0x00093B70u };
        const FormRawId ysoldaHouseFaction{ 0x00093B24u };

        // 1. Active shared cell -> requests public-state check + sharingSpouses furniture sync
        (void)ApplyShareCellsWithPlayer(ws, ysolda, { ysoldaHouse });
        ws.household.Write().SetOriginalBedOwner(ysoldaBed, ysoldaHouseFaction);
        ws.household.Write().SetOriginalBedOwner(carlottaBed, FormRawId{ 0u });

        const std::vector<RefId> ysoldaCellBeds{ ysoldaBed, untrackedBed };
        const auto activePlan = PlanLoadedCellBedReconciliation(ws.Snapshot(), ysoldaHouse, ysoldaCellBeds);
        MARAS_CHECK(activePlan.shouldEnsureCellPublic);
        MARAS_CHECK(activePlan.shouldRecordOriginalPublic);
        MARAS_REQUIRE_EQ(activePlan.sharingSpouses.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(activePlan.sharingSpouses[0], ysolda);
        MARAS_CHECK(activePlan.staleTrackedBedsToRestore.empty());

        // 2. Unloaded divorce stops cell sharing while originalBedOwners retains ysoldaBed;
        //    next time ysoldaHouse loads, PlanLoadedCellBedReconciliation flags ysoldaBed for restore
        //    without touching carlottaBed (different cell) or untrackedBed.
        const auto stopOut = ApplyStopSharingForSpouse(ws, ysolda);
        MARAS_CHECK(stopOut.stopped);

        const auto cleanupPlan = PlanLoadedCellBedReconciliation(ws.Snapshot(), ysoldaHouse, ysoldaCellBeds);
        MARAS_CHECK(!cleanupPlan.shouldEnsureCellPublic);
        MARAS_CHECK(cleanupPlan.sharingSpouses.empty());
        MARAS_REQUIRE_EQ(cleanupPlan.staleTrackedBedsToRestore.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(cleanupPlan.staleTrackedBedsToRestore[0].first, ysoldaBed);
        MARAS_CHECK_EQ(cleanupPlan.staleTrackedBedsToRestore[0].second, ysoldaHouseFaction);

        // 3. Unrelated non-shared cell with no tracked beds produces an empty no-op plan.
        const std::vector<RefId> otherBeds{ untrackedBed };
        const auto noopPlan = PlanLoadedCellBedReconciliation(ws.Snapshot(), CellId{ 0x00099999u }, otherBeds);
        MARAS_CHECK(!noopPlan.shouldEnsureCellPublic);
        MARAS_CHECK(noopPlan.sharingSpouses.empty());
        MARAS_CHECK(noopPlan.staleTrackedBedsToRestore.empty());
    }

    MARAS_TEST(DomainHousehold, PropertyRulesCapacityReadinessFamilyUnitsAndCustomLifecycle) {
        WorldState ws{};
        const HouseId customHouse{ 0x05009100u };
        const HouseId backupHouse{ 0x00018A56u };
        const RefId customMarker{ 0xFF809101u };
        const CellId anchorCell{ 0x05009110u };
        const CellId wingCell{ 0x05009111u };
        const ActorId spouseA{ 0x0001A69Au };
        const ActorId spouseB{ 0x0001A69Bu };
        const ChildId sharedChild{ 0x0003F001u };
        const ChildId soleChild{ 0x0003F002u };

        MARAS_REQUIRE(ApplyRegisterCustomHouse(ws, customHouse, customMarker, anchorCell, true, "  Cliffside Lodge  "));
        MARAS_REQUIRE(ApplyRegisterHouse(ws, backupHouse, RefId{ 0x0001F88Eu }, true));
        MARAS_CHECK_EQ(ws.household->FindHouseMetadata(customHouse)->customName, "Cliffside Lodge");

        MARAS_CHECK(ApplyLinkExtraCell(ws, customHouse, wingCell));
        MARAS_CHECK(!ApplyLinkExtraCell(ws, customHouse, anchorCell));
        MARAS_CHECK(!ApplyLinkExtraCell(ws, customHouse, wingCell));

        HouseCapabilityCache scan{};
        scan.scanned = true;
        scan.adultDoubleBeds = 1;
        scan.adultSingleBeds = 0;
        scan.childBeds = 1;
        scan.nativeChildMarkerMask = ChildMarkerMask::kSandboxHome;
        MARAS_CHECK(ApplyUpdateHouseCapabilityCache(ws, customHouse, scan));

        // 1. Capacity & child readiness tiers
        const auto cap = EvaluateHouseCapacity(scan, 3, 2);
        MARAS_CHECK_EQ(cap.adultSleepSlots, std::uint16_t{ 2 });
        MARAS_CHECK(cap.adultsOverCapacity);
        MARAS_CHECK(cap.childrenOverBedCapacity);
        MARAS_CHECK(!cap.childrenAtSandboxCap);

        CustomChildMarkers noCustom{};
        MARAS_CHECK_EQ(EvaluateChildReadiness(scan, noCustom), ChildReadinessTier::PartialBedsOnly);
        RefId prevMarker{};
        MARAS_CHECK(ApplySetCustomChildMarker(ws, customHouse, ChildMarkerSlot::ChildChest, RefId{ 0x05009120u }, &prevMarker));
        MARAS_CHECK(prevMarker.IsNull());
        MARAS_CHECK_EQ(EvaluateChildReadiness(scan, ws.household->FindHouseMetadata(customHouse)->customChildMarkers),
                       ChildReadinessTier::CustomConfigured);
        MARAS_CHECK(ApplySetCustomChildMarker(ws, customHouse, ChildMarkerSlot::ChildChest, RefId{}, &prevMarker));
        MARAS_CHECK_EQ(prevMarker, RefId{ 0x05009120u });
        MARAS_CHECK_EQ(EvaluateChildReadiness(scan, ws.household->FindHouseMetadata(customHouse)->customChildMarkers),
                       ChildReadinessTier::PartialBedsOnly);
        scan.nativeChildMarkerMask =
            ChildMarkerMask::kSandboxHome | ChildMarkerMask::kSandboxRoom | ChildMarkerMask::kChildChest;
        MARAS_CHECK_EQ(EvaluateChildReadiness(scan, noCustom), ChildReadinessTier::FullHearthfire);

        // 2. Family-unit grouping, evacuation plan & unregister guard
        ws.relationships.Write().GetOrCreateEdge(ActorId::Player(), spouseA).status = RelationshipStatus::Married;
        ws.relationships.Write().GetOrCreateEdge(ActorId::Player(), spouseB).status = RelationshipStatus::Married;

        ChildRecord cShared{};
        cShared.childId = sharedChild;
        cShared.stage = ChildStage::Child;
        cShared.guardians.Assign(ActorId::Player(), spouseA);
        ws.lineage.Write().UpsertChild(cShared);

        ChildRecord cSole{};
        cSole.childId = soleChild;
        cSole.stage = ChildStage::Child;
        cSole.guardians.Assign(ActorId::Player(), ActorId{});
        ws.lineage.Write().UpsertChild(cSole);

        MARAS_CHECK(ApplyRegisterTenant(ws, spouseA.raw(), customHouse, true, false));
        MARAS_CHECK(ApplyRegisterTenant(ws, spouseB.raw(), customHouse, false, false));
        MARAS_CHECK(ApplyRegisterTenant(ws, sharedChild.raw(), customHouse, true, true));
        MARAS_CHECK(ApplyRegisterTenant(ws, soleChild.raw(), customHouse, true, true));
        MARAS_CHECK(ApplySetTenantScheduleMode(ws, spouseB.raw(), TenantScheduleMode::CommuteOffWork));
        MARAS_CHECK(ApplySetTenantScheduleMode(ws, sharedChild.raw(), TenantScheduleMode::CommuteOffWork));
        MARAS_CHECK_EQ(ws.household->GetTenantScheduleMode(spouseB.raw()), TenantScheduleMode::CommuteOffWork);
        MARAS_CHECK_EQ(ws.household->GetTenantScheduleMode(sharedChild.raw()), TenantScheduleMode::StayAtHome);

        const auto units = BuildFamilyUnitsForHouse(ws.Snapshot(), customHouse);
        MARAS_REQUIRE_EQ(units.size(), std::size_t{ 3 });
        MARAS_CHECK_EQ(units[0].spouseId, spouseA);
        MARAS_CHECK(!units[0].canRemoveSpouse);
        MARAS_REQUIRE_EQ(units[0].children.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(units[0].children[0], sharedChild);
        MARAS_CHECK_EQ(units[1].spouseId, spouseB);
        MARAS_CHECK(units[1].canRemoveSpouse);
        MARAS_CHECK(units[2].spouseId.IsNull());
        MARAS_REQUIRE_EQ(units[2].children.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(units[2].children[0], soleChild);

        MARAS_CHECK(!CanUnregisterHouse(ws.Snapshot(), customHouse));
        MARAS_CHECK(!ApplyUnregisterHouse(ws, customHouse));

        const auto evacAnchors = PlanEvacuateHouse(ws.Snapshot(), customHouse, backupHouse);
        MARAS_REQUIRE_EQ(evacAnchors.size(), std::size_t{ 3 });
        for (const auto anchor : evacAnchors) {
            (void)ApplyRelocateFamilyUnit(ws, anchor, backupHouse, true);
        }
        MARAS_CHECK(CanUnregisterHouse(ws.Snapshot(), customHouse));
        MARAS_CHECK(ApplyUnregisterHouse(ws, customHouse));
        MARAS_CHECK(ws.household->FindHouse(customHouse) == nullptr);
        MARAS_CHECK(ws.household->FindHouseMetadata(customHouse) == nullptr);

        // 5. Wire-name parsing for drop/clear custom child marker UI slots
        MARAS_CHECK(ParseChildMarkerSlot("sandbox_home") == ChildMarkerSlot::SandboxHome);
        MARAS_CHECK(ParseChildMarkerSlot("sandbox_room") == ChildMarkerSlot::SandboxRoom);
        MARAS_CHECK(ParseChildMarkerSlot("sandbox_outside") == ChildMarkerSlot::SandboxOutside);
        MARAS_CHECK(ParseChildMarkerSlot("patrol_chores_1") == ChildMarkerSlot::PatrolChores1);
        MARAS_CHECK(ParseChildMarkerSlot("patrol_chores_2") == ChildMarkerSlot::PatrolChores2);
        MARAS_CHECK(ParseChildMarkerSlot("doll_marker") == ChildMarkerSlot::DollMarker);
        MARAS_CHECK(ParseChildMarkerSlot("child_chest", true) == ChildMarkerSlot::ChildChest);
        MARAS_CHECK(!ParseChildMarkerSlot("child_chest", false).has_value());
        MARAS_CHECK(!ParseChildMarkerSlot("unknown_slot").has_value());
    }

    MARAS_TEST(DomainHousehold, CommuteRulesPackageAwareHybridAndRelocationReset) {
        // 1. Work/services packages ALWAYS run untouched even if inside old home cell at night
        MARAS_CHECK_EQ(
            EvaluateCommutePackageDecision({
                .isWorkOrServicesPackage = true,
                .isSleepPackage = false,
                .targetsOldHome = true,
                .hasDistinctWorkPackages = true,
                .gameHour = 21.0f
            }),
            CommutePackageDecision::AllowVanillaRoutine);

        // 2. Sleep packages ALWAYS redirect to the Player House
        MARAS_CHECK_EQ(
            EvaluateCommutePackageDecision({
                .isWorkOrServicesPackage = false,
                .isSleepPackage = true,
                .targetsOldHome = true,
                .hasDistinctWorkPackages = true,
                .gameHour = 14.0f
            }),
            CommutePackageDecision::InterceptToPlayerHome);

        // 3. Old-home lounging with distinct work packages redirects to Player House
        MARAS_CHECK_EQ(
            EvaluateCommutePackageDecision({
                .isWorkOrServicesPackage = false,
                .isSleepPackage = false,
                .targetsOldHome = true,
                .hasDistinctWorkPackages = true,
                .gameHour = 13.0f
            }),
            CommutePackageDecision::InterceptToPlayerHome);

        // 4. Homebody NPC (no distinct work packages) uses 19:00-08:00 fallback window
        MARAS_CHECK_EQ(
            EvaluateCommutePackageDecision({
                .isWorkOrServicesPackage = false,
                .isSleepPackage = false,
                .targetsOldHome = true,
                .hasDistinctWorkPackages = false,
                .gameHour = 13.0f
            }),
            CommutePackageDecision::AllowVanillaRoutine);
        MARAS_CHECK_EQ(
            EvaluateCommutePackageDecision({
                .isWorkOrServicesPackage = false,
                .isSleepPackage = false,
                .targetsOldHome = true,
                .hasDistinctWorkPackages = false,
                .gameHour = 20.5f
            }),
            CommutePackageDecision::InterceptToPlayerHome);
        MARAS_CHECK_EQ(
            EvaluateCommutePackageDecision({
                .isWorkOrServicesPackage = false,
                .isSleepPackage = false,
                .targetsOldHome = true,
                .hasDistinctWorkPackages = false,
                .gameHour = 5.0f
            }),
            CommutePackageDecision::InterceptToPlayerHome);

        // 5. Authentic city packages (tavern/market/temple) always pass through
        MARAS_CHECK_EQ(
            EvaluateCommutePackageDecision({
                .isWorkOrServicesPackage = false,
                .isSleepPackage = false,
                .targetsOldHome = false,
                .hasDistinctWorkPackages = true,
                .gameHour = 20.0f
            }),
            CommutePackageDecision::AllowVanillaRoutine);

        // 6. Moving a CommuteOffWork spouse to a DIFFERENT house resets CommuteOffWork -> StayAtHome
        WorldState ws{};
        constexpr HouseId whiterunHome{ 0x000165A7u };
        constexpr HouseId solitudeHome{ 0x000165A9u };
        constexpr ActorId spouse{ 0x0001A69Au };
        MARAS_CHECK(ApplyRegisterHouse(ws, whiterunHome, RefId{ 0xFF001001u }, true));
        MARAS_CHECK(ApplyRegisterHouse(ws, solitudeHome, RefId{ 0xFF001002u }, true));
        ws.relationships.Write().GetOrCreateEdge(spouse, ActorId::Player()).status =
            RelationshipStatus::Married;
        MARAS_CHECK(ApplyRegisterTenant(ws, spouse.raw(), whiterunHome, true, false));
        MARAS_CHECK(ApplySetTenantScheduleMode(ws, spouse.raw(), TenantScheduleMode::CommuteOffWork));
        MARAS_CHECK_EQ(ws.household->GetTenantScheduleMode(spouse.raw()), TenantScheduleMode::CommuteOffWork);

        // Same house relocation preserves CommuteOffWork
        (void)ApplyRelocateFamilyUnit(ws, spouse.raw(), whiterunHome, true);
        MARAS_CHECK_EQ(ws.household->GetTenantScheduleMode(spouse.raw()), TenantScheduleMode::CommuteOffWork);

        // Cross-house relocation resets CommuteOffWork -> StayAtHome
        (void)ApplyRelocateFamilyUnit(ws, spouse.raw(), solitudeHome, true);
        MARAS_CHECK_EQ(ws.household->GetTenantScheduleMode(spouse.raw()), TenantScheduleMode::StayAtHome);
    }

    MARAS_TEST(DomainHousehold, SpouseOutingRulesWeightsWindowCooldownAndReturn) {
        // Personality weights match SocialClass / SkillType / Temperament
        const float religiousTemple = ComputeOutingPoiWeight(
            Foundation::CityPoiCategory::Temple,
            Foundation::SocialClass::Religious,
            Foundation::SkillType::Mage,
            Foundation::Temperament::Humble);
        const float religiousTavern = ComputeOutingPoiWeight(
            Foundation::CityPoiCategory::Tavern,
            Foundation::SocialClass::Religious,
            Foundation::SkillType::Mage,
            Foundation::Temperament::Humble);
        MARAS_CHECK(religiousTemple > religiousTavern * 4.0f);

        const std::vector<OutingPoiCandidate> pois{
            { 0x0002158Fu, Foundation::CityPoiCategory::Plaza, true },
            { 0x000847A9u, Foundation::CityPoiCategory::Market, true },
            { 0x0001A6C1u, Foundation::CityPoiCategory::Tavern, false }
        };

        // Nighttime hours never start an outing
        Foundation::DeterministicRng rng{ 42u };
        OutingActorContext nightCtx{};
        nightCtx.spouseId = ActorId{ 0x0001A69Au };
        nightCtx.currentGameHour = 21.0f;
        nightCtx.currentGameDay = 10.0f;
        MARAS_CHECK_EQ(EvaluateSpouseOutingTick(nightCtx, pois, rng).action, OutingTickAction::NoChange);

        // Cooldown blocks immediate re-outing
        OutingActorContext cdCtx = nightCtx;
        cdCtx.currentGameHour = 12.0f;
        cdCtx.lastOutingEndGameDay = 9.9f;
        MARAS_CHECK_EQ(EvaluateSpouseOutingTick(cdCtx, pois, rng).action, OutingTickAction::NoChange);

        // Daytime with clear cooldown starts an outing within deterministic attempts and clamps end before 19:00
        OutingActorContext dayCtx = nightCtx;
        dayCtx.currentGameHour = 16.5f;
        dayCtx.lastOutingEndGameDay = 5.0f;
        OutingTickDecision started{};
        for (int attempt = 0; attempt < 30 && started.action != OutingTickAction::StartOuting; ++attempt) {
            started = EvaluateSpouseOutingTick(dayCtx, pois, rng);
        }
        MARAS_REQUIRE_EQ(started.action, OutingTickAction::StartOuting);
        MARAS_CHECK(started.targetMarkerId != 0);
        MARAS_CHECK(started.endGameDay > dayCtx.currentGameDay);
        MARAS_CHECK(started.endGameDay <= dayCtx.currentGameDay + (2.5f / 24.0f) + 0.001f);

        // Active outing ends on duration elapsed OR evening cutoff (19:00)
        OutingActorContext activeCtx = dayCtx;
        activeCtx.hasActiveOuting = true;
        activeCtx.activeOutingEndGameDay = 10.5f;
        activeCtx.currentGameHour = 14.0f;
        MARAS_CHECK_EQ(EvaluateSpouseOutingTick(activeCtx, pois, rng).action, OutingTickAction::NoChange);

        activeCtx.currentGameHour = 19.0f;
        MARAS_CHECK_EQ(EvaluateSpouseOutingTick(activeCtx, pois, rng).action, OutingTickAction::EndOuting);

        activeCtx.currentGameHour = 14.0f;
        activeCtx.currentGameDay = 10.6f;
        MARAS_CHECK_EQ(EvaluateSpouseOutingTick(activeCtx, pois, rng).action, OutingTickAction::EndOuting);
    }

    MARAS_TEST(DomainHousehold, InnDestinationFilteringRankingAndStaleRecovery) {
        // Utility/bath/cellar sub-room name & EditorID checks (zero false positives on real inns)
        MARAS_CHECK(IsNonPublicUtilityInnRoom("shower room"));
        MARAS_CHECK(IsNonPublicUtilityInnRoom("dibellan baths"));
        MARAS_CHECK(IsNonPublicUtilityInnRoom("riften bathhouse"));
        MARAS_CHECK(IsNonPublicUtilityInnRoom("whiterun bannered mare bath"));
        MARAS_CHECK(IsNonPublicUtilityInnRoom("bannered mare basement"));
        MARAS_CHECK(IsNonPublicUtilityInnRoom("sleeping giant cellar"));
        MARAS_CHECK(IsNonPublicUtilityInnRoom("guest room"));
        MARAS_CHECK(IsNonPublicUtilityInnRoom("kic_showerroom"));
        MARAS_CHECK(!IsNonPublicUtilityInnRoom("the bannered mare"));
        MARAS_CHECK(!IsNonPublicUtilityInnRoom("sleeping giant inn"));
        MARAS_CHECK(!IsNonPublicUtilityInnRoom("candlehearth hall"));
        MARAS_CHECK(!IsNonPublicUtilityInnRoom("the ragged flagon"));
        MARAS_CHECK(!IsNonPublicUtilityInnRoom("sabbath tavern"));

        auto makeInn = [](std::uint32_t marker, std::uint32_t loc, std::uint32_t cell,
                          std::string name, bool hasCenter, bool isPub) {
            InnDestinationCellCandidate c{};
            c.markerId = RefId{ marker };
            c.locationId = LocationId{ loc };
            c.cellId = CellId{ cell };
            c.destinationName = name;
            c.isInteriorCell = true;
            c.hasLocTypeInn = true;
            c.isPublicArea = isPub;
            c.hasCenterMarker = hasCenter;
            c.lowerLocationName = name;
            c.lowerCellName = name;
            return c;
        };

        // Shared LocationId: main tavern hall with LocationCenterMarker beats fallback sub-cell appearing earlier
        const auto fallbackSubCell = makeInn(0x67001FDEu, 0x0001F86Du, 0x67000100u, "the bannered mare", false, true);
        const auto mainTavernHall = makeInn(0x0001F88Cu, 0x0001F86Du, 0x0001605Eu, "the bannered mare", true, true);
        const auto showerRoom = makeInn(0x67001FDFu, 0x67000200u, 0x67000201u, "shower room", true, true);
        auto privateNoCenter = makeInn(0x67001FE0u, 0x67000300u, 0x67000301u, "quiet tavern", false, false);
        auto playerHouseInn = makeInn(0x67001FE1u, 0x67000400u, 0x67000401u, "cozy inn", true, true);
        playerHouseInn.isPlayerHouseOrHomestead = true;
        auto offLimitsInn = makeInn(0x67001FE2u, 0x67000500u, 0x67000501u, "locked inn", true, true);
        offLimitsInn.isOffLimitsOrWarnToLeave = true;

        const std::vector<InnDestinationCellCandidate> raw = {
            fallbackSubCell, mainTavernHall, showerRoom, privateNoCenter, playerHouseInn, offLimitsInn
        };
        const auto selected = SelectBestInnTravelDestinations(raw);
        MARAS_REQUIRE_EQ(selected.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(selected[0].targetMarkerId, RefId{ 0x0001F88Cu });
        MARAS_CHECK_EQ(selected[0].targetCellId, CellId{ 0x0001605Eu });

        // Stale non-family destination (e.g. Shower Room persisted in old save) is detected for rotation
        AdultChildTravelRecord staleRec{ .targetMarkerId = RefId{ 0x67001FDFu }, .isFamilyVisit = false };
        AdultChildTravelRecord validRec{ .targetMarkerId = RefId{ 0x0001F88Cu }, .isFamilyVisit = false };
        AdultChildTravelRecord familyRec{ .targetMarkerId = RefId{ 0x0001A675u }, .isFamilyVisit = true };
        MARAS_CHECK(!IsTravelDestinationStillValid(staleRec, selected));
        MARAS_CHECK(IsTravelDestinationStillValid(validRec, selected));
        MARAS_CHECK(IsTravelDestinationStillValid(familyRec, selected));
    }

    MARAS_TEST(DomainHousehold, IdeHearthfireForcegreetAndHouseSpouseSelection) {
        struct ScriptedRng final : public IRng {
            explicit ScriptedRng(std::vector<std::int32_t> seq) : ints(std::move(seq)) {}
            std::vector<std::int32_t> ints{};
            std::size_t idx{ 0 };
            float NextFloat(float minVal = 0.0f, float = 1.0f) override { return minVal; }
            std::int32_t NextInt(std::int32_t minVal, std::int32_t maxVal) override {
                if (idx < ints.size()) {
                    const std::int32_t v = ints[idx++];
                    return std::clamp(v, minVal, maxVal);
                }
                return minVal;
            }
        };

        WorldState ws{};
        DefaultActorMetadataProvider meta{};
        const HouseId breezehome{ 0x0003E001u };
        const HouseId proudspire{ 0x0003E002u };
        const ChildId childA{ 0x0003E101u };
        const ChildId childB{ 0x0003E102u };
        const ActorId spouseLead{ 0x0003E201u };
        const ActorId spouseLocal{ 0x0003E202u };

        ws.settings.Write().enablePlayerPolygamy = true;
        ws.settings.Write().bGlobalBanCritter = true;
        ws.household.Write().SetChildChestIntroduced(true);
        (void)ApplyRegisterHouse(ws, breezehome, RefId{ 0x0003E010u }, true);
        (void)ApplyRegisterHouse(ws, proudspire, RefId{ 0x0003E020u }, true);

        auto addChild = [&](ChildId cid) {
            ChildRecord rec{};
            rec.childId = cid;
            rec.stage = ChildStage::Child;
            rec.guardians.Assign(ActorId::Player(), ActorId{});
            ws.lineage.Write().UpsertChild(rec);
            ChildHouseholdRecord hh{};
            hh.childId = cid;
            hh.currentHouseId = breezehome;
            hh.playedScene1 = true;
            hh.playedScene2 = true;
            ws.household.Write().UpsertChildState(hh);
        };
        addChild(childA);

        ForcegreetSelectionInput fgIn{};
        fgIn.houseId = breezehome;
        fgIn.currentGameDays = 30.0f;
        fgIn.critterChance = 0;
        fgIn.nameCallingChance = 0;
        fgIn.ideHearthfire.enabled = true;

        // 1. Custom-voiced child (hasVanillaChildVoice=false) falls back to vanilla 10..13 (weighted 25 each)
        {
            fgIn.ideHearthfire.childMeta = { { childA, false, false, false } };
            ScriptedRng rng{ { 30 } };  // 1..25=10, 26..50=11
            const auto plan = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng);
            MARAS_CHECK_EQ(plan.eventNumber, 11);
            MARAS_CHECK_EQ(plan.eventChild, childA);
            MARAS_CHECK(plan.sceneChild1.IsNull());
            MARAS_CHECK(plan.sceneChild2.IsNull());
        }

        // 2. Single vanilla-voiced child: Questioning (15) excluded & decremented when cooldown > 1;
        //    eligible when <= 1 (resets to 3), and anti-repetition excludes lastGenericEvent & halves IDE after IDE
        {
            fgIn.ideHearthfire.childMeta = { { childA, true, false, false } };
            fgIn.ideHearthfire.questioningOverused = 3;
            // Pool: 10(25), 11(25), 12(25), 13(25), 14(35) -> total 135; roll=110 selects 14 (Storytelling)
            ScriptedRng rngDec{ { 110 } };
            const auto planDec = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rngDec);
            MARAS_CHECK_EQ(planDec.eventNumber, 14);
            MARAS_CHECK_EQ(planDec.sceneChild1, childA);
            MARAS_CHECK(planDec.sceneChild2.IsNull());
            MARAS_REQUIRE(planDec.nextIdeQuestioningOverused.has_value());
            MARAS_CHECK_EQ(*planDec.nextIdeQuestioningOverused, 2);

            // With questioningOverused=1: pool is 10..13(100), 14(35), 15(35) -> total 170; roll=150 selects 15
            fgIn.ideHearthfire.questioningOverused = 1;
            ScriptedRng rngReset{ { 150 } };
            const auto planReset = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rngReset);
            MARAS_CHECK_EQ(planReset.eventNumber, 15);
            MARAS_CHECK_EQ(planReset.sceneChild1, childA);
            MARAS_REQUIRE(planReset.nextIdeQuestioningOverused.has_value());
            MARAS_CHECK_EQ(*planReset.nextIdeQuestioningOverused, 3);

            // Anti-repetition: after event 14, 14 is excluded and remaining IDE (15) weight halves to 17 (100+17=117)
            ws.household.Write().SetLastGenericForcegreetEvent(14);
            fgIn.ideHearthfire.questioningOverused = 1;
            ScriptedRng rngAfterIde{ { 110 } };  // 1..100=vanilla, 101..117=15 (14 is excluded!)
            const auto planAfterIde = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rngAfterIde);
            MARAS_CHECK_EQ(planAfterIde.eventNumber, 15);
            ws.household.Write().SetLastGenericForcegreetEvent(0);
        }

        // 3. Two vanilla-voiced children: balanced 50/50 pool (10..13=100, 14..17=100),
        //    Tattling (16) excluded when both children share Pensive/Curious faction
        addChild(childB);
        {
            fgIn.ideHearthfire.questioningOverused = 0;
            fgIn.ideHearthfire.childMeta = {
                { childA, true, true, false },
                { childB, true, false, true }
            };
            // Pool: 10(25),11(25),12(25),13(25),14(25),15(25),16(25),17(25) -> 151..175 = 16 (Tattling)
            ScriptedRng rngTattle{ { 160 } };
            const auto planTattle = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rngTattle);
            MARAS_CHECK_EQ(planTattle.eventNumber, 16);
            MARAS_CHECK_EQ(planTattle.sceneChild1, childA);
            MARAS_CHECK_EQ(planTattle.sceneChild2, childB);

            // Both Pensive: 16 omitted from pool -> 10..13(100), 14(25), 15(25), 17(25); roll=160 selects 17 (Banter)
            fgIn.ideHearthfire.childMeta = {
                { childA, true, true, false },
                { childB, true, true, false }
            };
            ScriptedRng rngBanter{ { 160 } };
            const auto planBanter = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rngBanter);
            MARAS_CHECK_EQ(planBanter.eventNumber, 17);
            MARAS_CHECK_EQ(planBanter.sceneChild1, childA);
            MARAS_CHECK_EQ(planBanter.sceneChild2, childB);

            // Vanilla roll (51..75 = 12) keeps empty sceneChild1/2
            ScriptedRng rngVanilla{ { 60 } };
            const auto planVanilla = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rngVanilla);
            MARAS_CHECK_EQ(planVanilla.eventNumber, 12);
            MARAS_CHECK(planVanilla.sceneChild1.IsNull());
            MARAS_CHECK(planVanilla.sceneChild2.IsNull());

            // 1-day per-house Welcome Home cooldown suppresses repeat entry, while newly-adopted bypasses it
            ws.household.Write().SetLastWelcomeHomeDay(breezehome, 29.5f);  // 0.5 days ago < 1.0d
            ScriptedRng rngCd{ { 10 } };
            const auto planBlocked = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rngCd);
            MARAS_CHECK_EQ(planBlocked.eventNumber, 0);

            ws.household.Write().FindChildStateMutable(childA)->isNewlyAdopted = true;
            const auto planBypass = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rngCd);
            MARAS_CHECK_EQ(planBypass.eventNumber, 1);
            ws.household.Write().FindChildStateMutable(childA)->isNewlyAdopted = false;

            // After >= 1.0 day, Welcome Home fires again normally
            ws.household.Write().SetLastWelcomeHomeDay(breezehome, 28.9f);
            ScriptedRng rngReady{ { 10 } };
            const auto planReady = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rngReady);
            MARAS_CHECK_EQ(planReady.eventNumber, 10);
        }

        // 4. SelectIdeHearthfireHouseSpouse: prefers living married spouse housed in houseId, else Rank 0 lead spouse
        {
            MARAS_CHECK(SelectIdeHearthfireHouseSpouse(ws.Snapshot(), breezehome).IsNull());
            (void)ws.PromoteToMarried(ActorId::Player(), spouseLead, 1.0f, ActorId::Player(), meta);
            (void)ws.PromoteToMarried(ActorId::Player(), spouseLocal, 2.0f, ActorId::Player(), meta);
            (void)ApplyRegisterTenant(ws, spouseLead.raw(), proudspire, true, false);
            (void)ApplyRegisterTenant(ws, spouseLocal.raw(), breezehome, true, false);

            MARAS_CHECK_EQ(SelectIdeHearthfireHouseSpouse(ws.Snapshot(), breezehome), spouseLocal);
            MARAS_CHECK_EQ(SelectIdeHearthfireHouseSpouse(ws.Snapshot(), proudspire), spouseLead);
            MARAS_CHECK_EQ(SelectIdeHearthfireHouseSpouse(ws.Snapshot(), HouseId{ 0x0003E999u }), spouseLead);

            // Deceased local spouse falls back to living lead spouse
            (void)ws.RecordActorDeath(spouseLocal, 5.0f, false, ActorId{}, meta);
            MARAS_CHECK_EQ(SelectIdeHearthfireHouseSpouse(ws.Snapshot(), breezehome), spouseLead);
        }

        // 5. CountLivingPlayerHouseholdChildren excludes synthetic, infant/adult, unhoused, and deceased children
        {
            const ChildId adultChild{ 0x0003E103u };
            const ChildId synthChild{ 0xFF700010u };
            ChildRecord adultRec{};
            adultRec.childId = adultChild;
            adultRec.stage = ChildStage::Adult;
            ws.lineage.Write().UpsertChild(adultRec);
            ChildHouseholdRecord adultHh{};
            adultHh.childId = adultChild;
            adultHh.currentHouseId = breezehome;
            ws.household.Write().UpsertChildState(adultHh);

            ChildHouseholdRecord synthHh{};
            synthHh.childId = synthChild;
            synthHh.currentHouseId = breezehome;
            ws.household.Write().UpsertChildState(synthHh);

            MARAS_CHECK_EQ(CountLivingPlayerHouseholdChildren(ws.Snapshot()), 2);
            (void)ws.RecordActorDeath(ActorId{ childB.raw() }, 6.0f, true, ActorId{}, meta);
            MARAS_CHECK_EQ(CountLivingPlayerHouseholdChildren(ws.Snapshot()), 1);
        }

        // 6. RewriteIdeChildPromptAliasTags & IsVanillaFiveCityLocationId
        {
            const auto r1 = RewriteIdeChildPromptAliasTags("How's <Alias.ShortName=Child1> doing?");
            MARAS_CHECK(r1.changed);
            MARAS_CHECK_EQ(r1.matchedChildSlot, 1u);
            MARAS_CHECK_EQ(r1.text, std::string("How's <Alias.ShortName=Child001> doing?"));

            const auto r2 = RewriteIdeChildPromptAliasTags("How's <alias.shortname=child12> doing?");
            MARAS_CHECK(r2.changed);
            MARAS_CHECK_EQ(r2.matchedChildSlot, 12u);
            MARAS_CHECK_EQ(r2.text, std::string("How's <alias.shortname=Child012> doing?"));

            // Already-rewritten or unrelated tags remain untouched
            const auto rSame = RewriteIdeChildPromptAliasTags("How's <Alias.ShortName=Child001> doing?");
            MARAS_CHECK(!rSame.changed);
            MARAS_CHECK_EQ(rSame.matchedChildSlot, 0u);
            MARAS_CHECK_EQ(rSame.text, std::string("How's <Alias.ShortName=Child001> doing?"));

            MARAS_CHECK(IsVanillaFiveCityLocationId(0x00018A56u));
            MARAS_CHECK(IsVanillaFiveCityLocationId(0x00018A5Au));
            MARAS_CHECK(!IsVanillaFiveCityLocationId(0x00018A55u));
            MARAS_CHECK(!IsVanillaFiveCityLocationId(0x00018A5Bu));

            // RenderIdeChildPromptWithName replaces localized and vanilla alias tokens directly with live display name
            MARAS_CHECK_EQ(
                RenderIdeChildPromptWithName("How's <Alias.ShortName=Child1> doing?", "Lucia"),
                std::string("How's Lucia doing?"));
            MARAS_CHECK_EQ(
                RenderIdeChildPromptWithName("Wie geht es <alias=Child002>?", "Sofie"),
                std::string("Wie geht es Sofie?"));

            // SelectRotatedChildSlots: <= 2 leaves extra slot 0 (hidden), 10 children cycle cleanly in pairs
            const std::vector<std::uint32_t> oneChild{ 1u };
            const auto rOne = SelectRotatedChildSlots(oneChild, 2u, 3u);
            MARAS_CHECK_EQ(rOne.size(), 2u);
            MARAS_CHECK_EQ(rOne[0], 1u);
            MARAS_CHECK_EQ(rOne[1], 0u);

            const std::vector<std::uint32_t> tenChildren{ 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u };
            const auto rTen0 = SelectRotatedChildSlots(tenChildren, 2u, 0u);
            const auto rTen1 = SelectRotatedChildSlots(tenChildren, 2u, 1u);
            const auto rTen4 = SelectRotatedChildSlots(tenChildren, 2u, 4u);
            const auto rTen5 = SelectRotatedChildSlots(tenChildren, 2u, 5u);
            MARAS_CHECK_EQ(rTen0[0], 1u);
            MARAS_CHECK_EQ(rTen0[1], 2u);
            MARAS_CHECK_EQ(rTen1[0], 3u);
            MARAS_CHECK_EQ(rTen1[1], 4u);
            MARAS_CHECK_EQ(rTen4[0], 9u);
            MARAS_CHECK_EQ(rTen4[1], 10u);
            MARAS_CHECK_EQ(rTen5[0], 1u);
            MARAS_CHECK_EQ(rTen5[1], 2u);

            // Odd count (3 children) wraps without duplicating the same child on both branches
            const std::vector<std::uint32_t> threeChildren{ 1u, 2u, 3u };
            const auto rThree1 = SelectRotatedChildSlots(threeChildren, 2u, 1u);
            MARAS_CHECK_EQ(rThree1[0], 3u);
            MARAS_CHECK_EQ(rThree1[1], 1u);

            // Deterministic personality faction selection stays within bounds and is repeatable
            const auto pIdxA = SelectDeterministicIdePersonalityIndex(0x03003F5Eu, 5u);
            MARAS_CHECK(pIdxA < 5u);
            MARAS_CHECK_EQ(pIdxA, SelectDeterministicIdePersonalityIndex(0x03003F5Eu, 5u));
            MARAS_CHECK_EQ(SelectDeterministicIdePersonalityIndex(0x03003F5Eu, 0u), 0u);
        }

        // 7. EvaluateIdeHearthfireHealth reports only real breakage, zero false alarms when healthy
        {
            IdeHearthfireHealthProbe healthy{
                .hasChildrenQuest = true,
                .hasStarterScene = true,
                .hasPensiveFaction = true,
                .hasCuriousFaction = true,
                .hasQuestioningOverusedGlobal = true,
                .hasAdoptCritterQuest = true,
                .hasSpouseAlias = true,
                .hasEventChild1Alias = true,
                .hasEventChild2Alias = true,
                .skippedBranchDetails = {}
            };
            MARAS_CHECK(EvaluateIdeHearthfireHealth(healthy).empty());

            IdeHearthfireHealthProbe degraded = healthy;
            degraded.hasStarterScene = false;
            degraded.hasEventChild2Alias = false;
            degraded.skippedBranchDetails.push_back("Skipped branch 0x00081B (direct audio)");
            const auto issues = EvaluateIdeHearthfireHealth(degraded);
            MARAS_CHECK_EQ(issues.size(), std::size_t{ 3 });
        }
    }

    MARAS_TEST(DomainHousehold, ForcegreetPrioritizesVanillaVoicedChildrenWithUniqueVoiceFallback) {
        struct MinRng final : public IRng {
            float NextFloat(float minVal = 0.0f, float = 1.0f) override { return minVal; }
            std::int32_t NextInt(std::int32_t minVal, std::int32_t) override { return minVal; }
        };

        WorldState ws{};
        const HouseId breezehome{ 0x0003C001u };
        const ChildId aventus{ 0x0001B121u };  // Lower FormID -> would be picked first without voice priority
        const ChildId lucia{ 0x0003C102u };    // Vanilla FemaleChild voice
        const ChildId sofie{ 0x0003C103u };    // Vanilla FemaleChild voice

        (void)ApplyRegisterHouse(ws, breezehome, RefId{ 0x0003C002u }, true);
        auto addKid = [&](ChildId cid, bool newlyAdopted) {
            ChildRecord lr{};
            lr.childId = cid;
            lr.stage = ChildStage::Child;
            lr.isAdopted = true;
            ws.lineage.Write().UpsertChild(lr);
            ChildHouseholdRecord hr{};
            hr.childId = cid;
            hr.currentHouseId = breezehome;
            hr.isNewlyAdopted = newlyAdopted;
            ws.household.Write().UpsertChildState(hr);
        };
        addKid(aventus, true);
        addKid(lucia, true);

        MinRng rng{};
        ForcegreetSelectionInput fgIn{};
        fgIn.houseId = breezehome;
        fgIn.currentGameDays = 50.0f;
        fgIn.vanillaVoicedChildren = { lucia };

        // Newly-adopted Event 2: prefers vanilla-voiced Lucia over lower-ID unique-voiced Aventus
        const auto ev2 = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng);
        MARAS_CHECK_EQ(ev2.eventNumber, 2);
        MARAS_CHECK_EQ(ev2.eventChild, lucia);

        // When ONLY Aventus is newly adopted, falls back cleanly to Aventus
        ws.household.Write().FindChildStateMutable(lucia)->isNewlyAdopted = false;
        const auto ev2OnlyUnique = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng);
        MARAS_CHECK_EQ(ev2OnlyUnique.eventNumber, 2);
        MARAS_CHECK_EQ(ev2OnlyUnique.eventChild, aventus);

        // Chest intro (3), Pet (4), Critter (5), Generic (10-13), Fallback: all prefer Lucia while eligible
        ws.household.Write().FindChildStateMutable(aventus)->isNewlyAdopted = false;
        MARAS_CHECK_EQ(PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng).eventChild, lucia);

        ws.household.Write().SetChildChestIntroduced(true);
        fgIn.hasAnimalCompanion = true;
        MARAS_CHECK_EQ(PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng).eventChild, lucia);

        // Once Lucia already has a pet, Pet Event 4 falls back to Aventus
        ws.household.Write().FindChildStateMutable(lucia)->petId = RefId{ 0x0003C901u };
        const auto ev4Fallback = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng);
        MARAS_CHECK_EQ(ev4Fallback.eventNumber, 4);
        MARAS_CHECK_EQ(ev4Fallback.eventChild, aventus);

        // Name-calling Event 6: 1 voiced + 1 unique -> puts Lucia in sceneChild1 (ForceGreet speaker)
        fgIn.hasAnimalCompanion = false;
        fgIn.critterChance = 0;
        fgIn.nameCallingChance = 100;
        const auto ev6Mixed = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng);
        MARAS_CHECK_EQ(ev6Mixed.eventNumber, 6);
        MARAS_CHECK_EQ(ev6Mixed.sceneChild1, lucia);
        MARAS_CHECK_EQ(ev6Mixed.sceneChild2, aventus);

        // With 2 vanilla-voiced kids (Lucia + Sofie) + Aventus -> picks the two vanilla-voiced kids
        addKid(sofie, false);
        fgIn.vanillaVoicedChildren = { lucia, sofie };
        const auto ev6VoicedPair = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng);
        MARAS_CHECK_EQ(ev6VoicedPair.eventNumber, 6);
        MARAS_CHECK(ev6VoicedPair.sceneChild1 != aventus && ev6VoicedPair.sceneChild2 != aventus);

        // Generic (10-13) and PlanGenericForcegreetFallback prefer vanilla-voiced kids; solo unique still works
        fgIn.nameCallingChance = 0;
        const auto evGen = PlanReadyForcegreetEvent(ws.Snapshot(), fgIn, rng);
        MARAS_CHECK(evGen.eventNumber >= 10 && evGen.eventNumber <= 13);
        MARAS_CHECK(evGen.eventChild == lucia || evGen.eventChild == sofie);

        const auto fb = PlanGenericForcegreetFallback(ws.Snapshot(), breezehome, 50.0f, rng, fgIn.vanillaVoicedChildren);
        MARAS_CHECK(fb.eventChild == lucia || fb.eventChild == sofie);

        // Solo unique-voiced household (empty vanillaVoicedChildren) works cleanly across all events
        WorldState soloWs{};
        (void)ApplyRegisterHouse(soloWs, breezehome, RefId{ 0x0003C002u }, true);
        ChildHouseholdRecord soloHr{};
        soloHr.childId = aventus;
        soloHr.currentHouseId = breezehome;
        soloWs.household.Write().UpsertChildState(soloHr);
        soloWs.household.Write().SetChildChestIntroduced(true);
        ForcegreetSelectionInput soloIn{ .houseId = breezehome, .currentGameDays = 50.0f, .critterChance = 0, .nameCallingChance = 0 };
        const auto soloGen = PlanReadyForcegreetEvent(soloWs.Snapshot(), soloIn, rng);
        MARAS_CHECK(soloGen.eventNumber >= 10 && soloGen.eventNumber <= 13);
        MARAS_CHECK_EQ(soloGen.eventChild, aventus);
    }

    MARAS_TEST(DomainHousehold, MarriageCustodyAndRelocateFamilySkipQuestProtectedChildren) {
        struct ProtectMeta final : IActorMetadataProvider {
            std::unordered_set<ChildId> protectedKids{};
            ActorSex GetSex(ActorId a) const noexcept override {
                return a.raw() == 0x00013BBFu ? ActorSex::Male : ActorSex::Female;
            }
            bool IsChildQuestProtected(ChildId c) const noexcept override {
                return protectedKids.contains(c);
            }
        } meta;

        const ActorId balgruuf{ 0x00013BBFu };
        const ChildId nelkir{ 0x0001A67Bu };
        const ChildId safeSibling{ 0x0001B141u };
        const HouseId breezehome{ 0x000165A2u };
        meta.protectedKids.insert(nelkir);

        WorldState ws{};
        (void)ApplyRegisterHouse(ws, breezehome, RefId{ 0x000165B0u }, true);
        for (const ChildId cid : { nelkir, safeSibling }) {
            ChildRecord rec{};
            rec.childId = cid;
            rec.name = (cid == nelkir) ? "Nelkir" : "Lucia";
            rec.stage = ChildStage::Child;
            rec.isAdopted = false;
            rec.bioFather = balgruuf;
            (void)rec.guardians.Assign(balgruuf, ActorId{});
            ws.lineage.Write().UpsertChild(rec);
        }

        // 1. Marrying Balgruuf links safeSibling to Player but leaves quest-protected Nelkir with Balgruuf alone
        (void)ws.PromoteToMarried(ActorId::Player(), balgruuf, 5.0f, ActorId::Player(), meta);
        MARAS_CHECK(!ws.lineage->FindChild(nelkir)->guardians.HasGuardian(ActorId::Player()));
        MARAS_CHECK(ws.household->FindChildState(nelkir) == nullptr);
        MARAS_CHECK(ws.lineage->FindChild(safeSibling)->guardians.HasSameSet(ActorId::Player(), balgruuf));

        // 2. Even if a child already had Player guardianship, ApplyRelocateFamilyUnit skips quest-protected children
        (void)ws.lineage.Write().FindChildMutable(nelkir)->guardians.Assign(ActorId::Player(), balgruuf);
        const auto reloc = ApplyRelocateFamilyUnit(ws, balgruuf.raw(), breezehome, true, meta);
        MARAS_REQUIRE_EQ(reloc.movedAdults.size(), std::size_t{ 1 });
        MARAS_REQUIRE_EQ(reloc.movedChildren.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(reloc.movedChildren[0], safeSibling);
        MARAS_REQUIRE_EQ(reloc.skippedQuestProtectedChildren.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(reloc.skippedQuestProtectedChildren[0], nelkir);
        MARAS_CHECK(ws.household->GetTenantHouse(nelkir.raw()).IsNull());
    }

    MARAS_TEST(DomainHousehold, SolePlayerChildrenRelocateIndependentlyAndFormSeparateHouseUnits) {
        const HouseId breezehome{ 0x0001F86Fu };
        const HouseId proudspire{ 0x00020098u };
        const HouseId lakeview{ 0x0300308Au };
        const ChildId blaise{ 0x03003F54u };
        const ChildId lucia{ 0x03003F5Eu };
        const ChildId sofie{ 0x03004031u };
        const ActorId spouse{ 0x0001A69Au };
        const ChildId spouseChildA{ 0x03004101u };
        const ChildId spouseChildB{ 0x03004102u };

        WorldState ws{};
        MARAS_CHECK(ApplyRegisterHouse(ws, breezehome, RefId{ 0xFF007711u }, true));
        MARAS_CHECK(ApplyRegisterHouse(ws, proudspire, RefId{ 0xFF009308u }, true));
        MARAS_CHECK(ApplyRegisterHouse(ws, lakeview, RefId{ 0xFF008E21u }, true));

        auto addChild = [&](ChildId cid, ActorId coGuardian) {
            ChildRecord rec{};
            rec.childId = cid;
            rec.stage = ChildStage::Child;
            rec.isAdopted = true;
            (void)rec.guardians.Assign(ActorId::Player(), coGuardian);
            ws.lineage.Write().UpsertChild(rec);
        };

        addChild(blaise, ActorId{});
        addChild(lucia, ActorId{});
        addChild(sofie, ActorId{});
        MARAS_CHECK(ApplyRegisterTenant(ws, blaise.raw(), breezehome, true, true));
        MARAS_CHECK(ApplyRegisterTenant(ws, lucia.raw(), breezehome, true, true));

        // 1. Two sole-player children in the same house produce separate units, while evacuation still moves both
        const auto sameHouseUnits = BuildFamilyUnitsForHouse(ws.Snapshot(), breezehome);
        MARAS_REQUIRE_EQ(sameHouseUnits.size(), std::size_t{ 2 });
        MARAS_CHECK(sameHouseUnits[0].spouseId.IsNull());
        MARAS_REQUIRE_EQ(sameHouseUnits[0].children.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(sameHouseUnits[0].children[0], blaise);
        MARAS_CHECK(sameHouseUnits[1].spouseId.IsNull());
        MARAS_REQUIRE_EQ(sameHouseUnits[1].children.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(sameHouseUnits[1].children[0], lucia);

        const auto evacAnchors = PlanEvacuateHouse(ws.Snapshot(), breezehome, proudspire);
        MARAS_REQUIRE_EQ(evacAnchors.size(), std::size_t{ 2 });

        // 2. Relocating Blaise to Proudspire leaves Lucia in Breezehome and Sofie unhoused
        const auto moveBlaise = ApplyRelocateFamilyUnit(ws, blaise.raw(), proudspire, true);
        MARAS_CHECK(moveBlaise.movedAdults.empty());
        MARAS_REQUIRE_EQ(moveBlaise.movedChildren.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(moveBlaise.movedChildren[0], blaise);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(blaise.raw()), proudspire);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(lucia.raw()), breezehome);
        MARAS_CHECK(ws.household->GetTenantHouse(sofie.raw()).IsNull());

        // 3. Assigning unhoused sole-player child Sofie to Lakeview does not drag Blaise or Lucia
        const auto moveSofie = ApplyRelocateFamilyUnit(ws, sofie.raw(), lakeview, true);
        MARAS_REQUIRE_EQ(moveSofie.movedChildren.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(moveSofie.movedChildren[0], sofie);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(blaise.raw()), proudspire);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(lucia.raw()), breezehome);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(sofie.raw()), lakeview);

        // 4. Married spouse + shared children still move together as a single unit without affecting sole children
        ws.relationships.Write().GetOrCreateEdge(spouse, ActorId::Player()).status =
            RelationshipStatus::Married;
        addChild(spouseChildA, spouse);
        addChild(spouseChildB, spouse);
        const auto moveFamily = ApplyRelocateFamilyUnit(ws, spouseChildA.raw(), lakeview, true);
        MARAS_REQUIRE_EQ(moveFamily.movedAdults.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(moveFamily.movedAdults[0], spouse);
        MARAS_REQUIRE_EQ(moveFamily.movedChildren.size(), std::size_t{ 2 });
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(spouse.raw()), lakeview);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(spouseChildA.raw()), lakeview);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(spouseChildB.raw()), lakeview);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(blaise.raw()), proudspire);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(lucia.raw()), breezehome);
    }

    MARAS_TEST(DomainHousehold, FamilyUnitHousingOptOutAllowsIndependentSpouseAndChildRelocation) {
        const HouseId breezehome{ 0x0001F86Fu };
        const HouseId proudspire{ 0x00020098u };
        const HouseId lakeview{ 0x0300308Au };
        const ActorId spouse{ 0x0001A69Au };
        const ChildId blaise{ 0x03003F54u };
        const ChildId lucia{ 0x03003F5Eu };

        WorldState ws{};
        ws.settings.Write().groupFamilyUnitHousing = false;
        MARAS_CHECK(ApplyRegisterHouse(ws, breezehome, RefId{ 0xFF007711u }, true));
        MARAS_CHECK(ApplyRegisterHouse(ws, proudspire, RefId{ 0xFF009308u }, true));
        MARAS_CHECK(ApplyRegisterHouse(ws, lakeview, RefId{ 0xFF008E21u }, true));
        ws.relationships.Write().GetOrCreateEdge(spouse, ActorId::Player()).status =
            RelationshipStatus::Married;

        for (const ChildId cid : { blaise, lucia }) {
            ChildRecord rec{};
            rec.childId = cid;
            rec.stage = ChildStage::Child;
            rec.isAdopted = true;
            (void)rec.guardians.Assign(ActorId::Player(), spouse);
            ws.lineage.Write().UpsertChild(rec);
        }

        MARAS_CHECK(ApplyRegisterTenant(ws, spouse.raw(), breezehome, true, false));
        MARAS_CHECK(ApplyRegisterTenant(ws, blaise.raw(), breezehome, true, true));
        MARAS_CHECK(ApplyRegisterTenant(ws, lucia.raw(), breezehome, true, true));

        // 1. BuildFamilyUnitsForHouse splits spouse and assigned children into independent units when opted out
        const auto splitUnits = BuildFamilyUnitsForHouse(ws.Snapshot(), breezehome);
        MARAS_REQUIRE_EQ(splitUnits.size(), std::size_t{ 3 });
        MARAS_CHECK_EQ(splitUnits[0].spouseId, spouse);
        MARAS_CHECK(splitUnits[0].children.empty());
        MARAS_CHECK(!splitUnits[0].canRemoveSpouse);  // Send Back remains locked while co-parenting children
        MARAS_CHECK(splitUnits[1].spouseId.IsNull());
        MARAS_REQUIRE_EQ(splitUnits[1].children.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(splitUnits[1].children[0], blaise);
        MARAS_CHECK(splitUnits[2].spouseId.IsNull());
        MARAS_REQUIRE_EQ(splitUnits[2].children.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(splitUnits[2].children[0], lucia);

        // 2. Moving Blaise moves ONLY Blaise (spouse and Lucia stay in Breezehome)
        const auto moveBlaise = ApplyRelocateFamilyUnit(ws, blaise.raw(), proudspire, true);
        MARAS_CHECK(moveBlaise.movedAdults.empty());
        MARAS_REQUIRE_EQ(moveBlaise.movedChildren.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(moveBlaise.movedChildren[0], blaise);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(blaise.raw()), proudspire);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(spouse.raw()), breezehome);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(lucia.raw()), breezehome);

        // 3. Moving spouse moves ONLY spouse (Blaise stays in Proudspire, Lucia stays in Breezehome)
        const auto moveSpouse = ApplyRelocateFamilyUnit(ws, spouse.raw(), lakeview, true);
        MARAS_REQUIRE_EQ(moveSpouse.movedAdults.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(moveSpouse.movedAdults[0], spouse);
        MARAS_CHECK(moveSpouse.movedChildren.empty());
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(spouse.raw()), lakeview);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(blaise.raw()), proudspire);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(lucia.raw()), breezehome);

        // 4. SyncChildHouseholdState preserves already-housed child's home while opted out
        (void)ws.SyncChildHouseholdState(blaise);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(blaise.raw()), proudspire);

        // 5. CanRemoveTenant still blocks evicting co-parented child
        MARAS_CHECK(!CanRemoveTenant(ws.Snapshot(), blaise.raw()).eligible);

        // 6. Toggling groupFamilyUnitHousing back ON preserves split houses until next move, which reunites the unit
        ws.settings.Write().groupFamilyUnitHousing = true;
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(spouse.raw()), lakeview);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(blaise.raw()), proudspire);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(lucia.raw()), breezehome);

        const auto reunite = ApplyRelocateFamilyUnit(ws, spouse.raw(), proudspire, true);
        MARAS_REQUIRE_EQ(reunite.movedAdults.size(), std::size_t{ 1 });
        MARAS_REQUIRE_EQ(reunite.movedChildren.size(), std::size_t{ 2 });
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(spouse.raw()), proudspire);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(blaise.raw()), proudspire);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(lucia.raw()), proudspire);
    }

    MARAS_TEST(DomainHousehold, FamilyUnitHousingOptOutPreservesSplitHomesAcrossGuardianAndCustodyTransitions) {
        const HouseId breezehome{ 0x0001F86Fu };
        const HouseId proudspire{ 0x00020098u };
        const HouseId lakeview{ 0x0300308Au };
        const ActorId spouseA{ 0x0001A69Au };
        const ActorId spouseB{ 0x0001A697u };
        const ActorId spouseC{ 0x000A2C94u };
        const ChildId blaise{ 0x03003F54u };
        const ChildId lucia{ 0x03003F5Eu };
        MockFormIdResolver meta{};
        meta.sexes[spouseA] = ActorSex::Female;
        meta.sexes[spouseB] = ActorSex::Female;
        meta.sexes[spouseC] = ActorSex::Female;
        DeterministicRng rng{ 0x1234u };

        WorldState ws{};
        ws.settings.Write().groupFamilyUnitHousing = false;
        ws.settings.Write().childCustodyPlayerPolicy = ChildCustodyPlayerPolicy::AlwaysWithPlayer;
        for (const HouseId h : { breezehome, proudspire, lakeview }) {
            MARAS_CHECK(ApplyRegisterHouse(ws, h, RefId{ 0xFF007000u + (h.raw() & 0xFFFu) }, true));
        }

        auto upsertChild = [&](ChildId cid, ActorId coG) {
            ChildRecord rec{};
            rec.childId = cid;
            rec.stage = ChildStage::Child;
            rec.isAdopted = true;
            (void)rec.guardians.Assign(ActorId::Player(), coG);
            ws.lineage.Write().UpsertChild(rec);
        };

        // 1. Marriage with unhoused spouse keeps sole-player child's house without auto-housing spouse
        upsertChild(blaise, ActorId{});
        MARAS_CHECK(ApplyRegisterTenant(ws, blaise.raw(), proudspire, true, true));
        ws.relationships.Write().GetOrCreateEdge(spouseA, ActorId::Player()).status = RelationshipStatus::Married;
        (void)ws.EvaluateCustodyOnMarriage(ActorId::Player(), spouseA, meta);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(blaise.raw()), proudspire);
        MARAS_CHECK(ws.household->GetTenantHouse(spouseA.raw()).IsNull());

        // 2. Guardian reassignment & ResolveChildHouseholdTargetHouse preserve split house (unhoused child falls back to co-guardian)
        ws.relationships.Write().GetOrCreateEdge(spouseB, ActorId::Player()).status = RelationshipStatus::Married;
        MARAS_CHECK(ApplyRegisterTenant(ws, spouseA.raw(), lakeview, true, false));
        MARAS_CHECK(ApplyRegisterTenant(ws, spouseB.raw(), breezehome, true, false));
        GuardianSlots gSpouseB{};
        (void)gSpouseB.Assign(ActorId::Player(), spouseB);
        MARAS_CHECK_EQ(ResolveChildHouseholdTargetHouse(*ws.household, false, blaise, gSpouseB), proudspire);
        MARAS_CHECK(Domain::Lineage::ApplySetChildGuardiansPair(ws, blaise, ActorId::Player(), spouseB, meta).changed);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(blaise.raw()), proudspire);

        upsertChild(lucia, spouseA);
        MARAS_CHECK_EQ(ResolveChildHouseholdTargetHouse(*ws.household, false, lucia, ws.lineage->FindChild(lucia)->guardians), lakeview);

        // 3. Divorce & Death in polygamy preserve child's split house and keep unhoused co-spouse unhoused
        ws.relationships.Write().GetOrCreateEdge(spouseB, ActorId::Player()).status = RelationshipStatus::Divorced;
        (void)ws.EvaluateCustodyOnDivorce(ActorId::Player(), spouseB, meta, rng);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(blaise.raw()), proudspire);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(spouseA.raw()), lakeview);

        ws.relationships.Write().GetOrCreateEdge(spouseC, ActorId::Player()).status = RelationshipStatus::Married;
        (void)ws.RecordActorDeath(spouseA, 10.0f, false, ActorId{}, meta);
        MARAS_CHECK_EQ(ws.household->GetTenantHouse(blaise.raw()), proudspire);
        MARAS_CHECK(ws.household->GetTenantHouse(spouseC.raw()).IsNull());
    }

}  // namespace MARAS::Tests
