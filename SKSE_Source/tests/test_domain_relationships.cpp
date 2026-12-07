#include "TestHarness.h"

#include "maras/domain/relationships/AffectionEventRules.h"
#include "maras/domain/relationships/AffectionRules.h"
#include "maras/domain/relationships/AwwwRules.h"
#include "maras/domain/relationships/BonusesDomain.h"
#include "maras/domain/relationships/DialogueAndActionRules.h"
#include "maras/domain/relationships/GiftAndIntimacyRules.h"
#include "maras/domain/relationships/InfidelityRules.h"
#include "maras/domain/relationships/MarriageDifficultyRules.h"
#include "maras/domain/relationships/NpcCompatibilityRules.h"
#include "maras/domain/relationships/NpcTypeRules.h"
#include "maras/domain/relationships/RelationshipRules.h"
#include "maras/domain/relationships/RelationshipSettlementRules.h"
#include "maras/domain/relationships/SkyrimNetActionKeys.h"
#include "maras/domain/relationships/SpouseHierarchyRules.h"
#include "maras/foundation/IRng.h"
#include "maras/foundation/StringUtils.h"
#include "maras/state/SessionEpoch.h"
#include "maras/state/WorldState.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>

namespace MARAS::Tests {

    namespace {
        using namespace MARAS::Foundation;
        using namespace MARAS::State;
        using namespace MARAS::Domain::Relationships;

        struct StubMetadataProvider final : public IActorMetadataProvider {
            std::unordered_map<ActorId, std::string> names{};
            std::unordered_map<ActorId, bool> alive{};

            std::string GetActorName(ActorId actorId) const override {
                if (const auto it = names.find(actorId); it != names.end()) {
                    return it->second;
                }
                return IActorMetadataProvider::GetActorName(actorId);
            }

            bool IsAliveAndValid(ActorId actorId) const noexcept override {
                if (const auto it = alive.find(actorId); it != alive.end()) {
                    return it->second;
                }
                return true;
            }
        };

        void RegisterAdult(WorldState& ws, ActorId id, Temperament temp = Temperament::Proud) {
            ActorProfileRecord p{};
            p.refId = id.AsRefId();
            p.baseId = BaseId{ id.raw() };
            p.temperament = temp;
            p.isRegisteredAdult = true;
            ws.actors.Write().Upsert(std::move(p));
        }

    }  // namespace

    MARAS_TEST(DomainRelationships, FamilyGuardsAndRelationshipFormationRules) {
        WorldState ws{};
        StubMetadataProvider meta{};
        const ActorId mother{ 0x00011001u };
        const ActorId father{ 0x00011002u };
        const ActorId thirdNpc{ 0x00011003u };
        const ChildId childA{ 0x00011010u };
        const ChildId childB{ 0x00011011u };

        meta.names[mother] = "Ysolda";
        meta.names[father] = "Mikael";
        meta.names[thirdNpc] = "Carlotta";
        meta.names[ActorId{ childA.raw() }] = "Lucia";
        meta.names[ActorId{ childB.raw() }] = "Sofie";

        RegisterAdult(ws, mother);
        RegisterAdult(ws, father);
        RegisterAdult(ws, thirdNpc);

        ChildRecord c1{};
        c1.childId = childA;
        c1.stage = ChildStage::Adult;
        c1.bioMother = mother;
        c1.bioFather = father;
        c1.guardians.Assign(mother, father);
        ws.lineage.Write().UpsertChild(c1);

        ChildRecord c2{};
        c2.childId = childB;
        c2.stage = ChildStage::Adult;
        c2.bioMother = mother;
        c2.bioFather = thirdNpc;
        c2.guardians.Assign(mother, ActorId{});
        ws.lineage.Write().UpsertChild(c2);

        const auto snap0 = ws.Snapshot();
        std::string reason;
        // Self-relationship blocked
        MARAS_CHECK(!CanFormRelationship(snap0, meta, mother, mother, RelationshipStatus::Dating, {}, &reason));
        // Child flag blocked
        RelationshipCheckContext childCtx{};
        childCtx.isChildA = true;
        MARAS_CHECK(!CanFormRelationship(snap0, meta, mother, thirdNpc, RelationshipStatus::Dating, childCtx, &reason));
        // Engine family blocked
        RelationshipCheckContext engineFamCtx{};
        engineFamCtx.areEngineFamily = true;
        engineFamCtx.engineFamilyReason = "Same clan.";
        MARAS_CHECK(!CanFormRelationship(snap0, meta, father, thirdNpc, RelationshipStatus::Married, engineFamCtx, &reason));
        MARAS_CHECK_EQ(reason, "Same clan.");

        // MARAS lineage parent-child and sibling checks
        MARAS_CHECK(AreMarasFamilyMembers(snap0, meta, mother, ActorId{ childA.raw() }, &reason));
        MARAS_CHECK(AreMarasFamilyMembers(snap0, meta, ActorId{ childA.raw() }, ActorId{ childB.raw() }, &reason));
        MARAS_CHECK(!CanFormRelationship(snap0, meta, ActorId{ childA.raw() }, ActorId{ childB.raw() }, RelationshipStatus::Lover, {}, &reason));
        MARAS_CHECK(CanFormRelationship(snap0, meta, ActorId::Player(), mother, RelationshipStatus::Dating, {}, &reason));

        // Monogamy block vs polygamy allowance for Player
        ws.settings.Write().enablePlayerPolygamy = false;
        const auto m1 = ApplyRelationshipTransition(
            ws, ActorId::Player(), mother, RelationshipStatus::Married, 10.0f, ActorId::Player(), meta);
        MARAS_CHECK(m1.allowed);
        MARAS_CHECK_EQ(m1.offlineSyncedAffection, 100);
        MARAS_CHECK(!IsAvailableForStatus(ws.Snapshot(), ActorId::Player(), RelationshipStatus::Dating));
        MARAS_CHECK(!CanFormRelationship(ws.Snapshot(), meta, ActorId::Player(), thirdNpc, RelationshipStatus::Dating, {}, &reason));

        // Auto-open on new main partner when an existing open main partner exists
        ws.settings.Write().enablePlayerPolygamy = true;
        (void)ws.SetPairOpen(ActorId::Player(), mother, true, 11.0f);
        MARAS_CHECK(IsAvailableForStatus(ws.Snapshot(), ActorId::Player(), RelationshipStatus::Married));
        const auto m2 = ApplyRelationshipTransition(
            ws, ActorId::Player(), thirdNpc, RelationshipStatus::Married, 12.0f, ActorId::Player(), meta);
        MARAS_CHECK(m2.allowed);
        MARAS_CHECK(m2.appliedAutoOpen);
        MARAS_CHECK(m2.reconcilePlayerBuffs);
        MARAS_CHECK(ws.relationships.Read().FindEdge(ActorId::Player(), thirdNpc)->isOpen);

        // Divorce resets isOpen & offline affection
        const auto div = ApplyRelationshipTransition(
            ws, ActorId::Player(), thirdNpc, RelationshipStatus::Divorced, 15.0f, ActorId::Player(), meta);
        MARAS_CHECK(div.allowed);
        MARAS_CHECK(div.resetOpenOnBreakup);
        MARAS_CHECK_EQ(div.offlineSyncedAffection, 0);
        MARAS_CHECK(!ws.relationships.Read().FindEdge(ActorId::Player(), thirdNpc)->isOpen);
    }

    MARAS_TEST(DomainRelationships, AutoMarriageBackfillAndReadyCheck) {
        WorldState ws{};
        RelationshipEdgeRecord missingTsEdge{};
        const ActorId npcA{ 0x00012001u };
        const ActorId npcB{ 0x00012002u };
        missingTsEdge.pair = CanonicalPairKey(npcA, npcB);
        missingTsEdge.status = RelationshipStatus::Engaged;
        ws.relationships.Write().UpsertEdge(missingTsEdge);

        const auto pre = CollectAutoMarriageCandidates(ws.Snapshot(), 10.0f, 5.0f);
        MARAS_REQUIRE_EQ(pre.size(), std::size_t{ 1 });
        MARAS_CHECK(pre[0].needsTimestampBackfill);
        MARAS_CHECK(!pre[0].readyForAutoMarriage);

        BackfillMissingEngagementTimestamps(ws, std::array<CanonicalPairKey, 1>{ missingTsEdge.pair }, 10.0f);
        MARAS_CHECK(CollectAutoMarriageCandidates(ws.Snapshot(), 14.0f, 5.0f).empty());

        const auto ready = CollectAutoMarriageCandidates(ws.Snapshot(), 16.0f, 5.0f);
        MARAS_REQUIRE_EQ(ready.size(), std::size_t{ 1 });
        MARAS_CHECK(ready[0].readyForAutoMarriage);
    }

    MARAS_TEST(DomainRelationships, InfidelityDualStageAndOpenCloseResolution) {
        WorldState ws{};
        StubMetadataProvider meta{};
        const ActorId spouse{ 0x00013001u };
        const ActorId paramour{ 0x00013002u };
        const ActorId npcSpouse{ 0x00013003u };
        const ActorId npcParamour{ 0x00013004u };
        RegisterAdult(ws, spouse);
        RegisterAdult(ws, paramour);
        RegisterAdult(ws, npcSpouse);
        RegisterAdult(ws, npcParamour);

        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), spouse, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)ApplyRelationshipTransition(
            ws, npcSpouse, npcParamour, RelationshipStatus::Married, 1.0f, npcSpouse, meta);

        // Set pending ConfessTalking intent before recording physical cheating to test upgrade
        ws.relationships.Write().SetPendingIntent(spouse, PendingPartnerIntentRecord{
            .type = PartnerIntentType::ConfessTalking,
            .createdGameDay = 2.0f,
            .relatedLover = paramour
        });

        // Player-victim affair retains Talking stage when passed Talking
        const auto talkIncident = ApplyRecordCheating(
            ws, spouse, ActorId::Player(), paramour, true,
            AffairType::Lover, AffairStatus::Ongoing, AffairStage::Talking, 3.0f);
        MARAS_CHECK(talkIncident.recorded);
        MARAS_CHECK_EQ(talkIncident.recordedStage, AffairStage::Talking);
        MARAS_CHECK(IsActorCheating(ws.Snapshot(), spouse));
        MARAS_CHECK(IsRelationshipCheating(ws.Snapshot(), spouse, paramour));

        // Recording physical upgrades pending ConfessTalking intent to ConfessPhysical
        const auto physIncident = ApplyRecordCheating(
            ws, spouse, ActorId::Player(), paramour, true,
            AffairType::Lover, AffairStatus::Ongoing, AffairStage::Physical, 4.0f);
        MARAS_CHECK(physIncident.recorded);
        MARAS_CHECK_EQ(physIncident.recordedStage, AffairStage::Physical);
        MARAS_CHECK(physIncident.intentUpgraded);

        // Non-player victim forces AffairStage::Physical even if Talking was passed
        const auto npcIncident = ApplyRecordCheating(
            ws, npcSpouse, npcParamour, paramour, true,
            AffairType::Lover, AffairStatus::Ongoing, AffairStage::Talking, 4.0f);
        MARAS_CHECK(npcIncident.recorded);
        MARAS_CHECK_EQ(npcIncident.recordedStage, AffairStage::Physical);

        // Co-spouses of player are not flagged as cheating with one another when polygamy active
        const ActorId coSpouse{ 0x00013007u };
        RegisterAdult(ws, coSpouse);
        ws.settings.Write().enablePlayerPolygamy = true;
        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), coSpouse, RelationshipStatus::Married, 5.0f, ActorId::Player(), meta);
        MARAS_CHECK(!IsRelationshipCheating(ws.Snapshot(), spouse, coSpouse));

        // Discovery clears secret & marks victims, resolution breaks paramour on Confronted
        const auto disc = ApplyAffairDiscoveryOrResolution(ws, spouse, paramour, "Exposed", ActorId::Player());
        MARAS_CHECK(disc.updated);
        MARAS_CHECK(disc.isDiscovery);
        MARAS_CHECK(!disc.events.empty());

        const auto conf = ApplyAffairDiscoveryOrResolution(ws, spouse, paramour, "Confronted", ActorId::Player());
        MARAS_CHECK(conf.updated);
        MARAS_CHECK_EQ(conf.resolution, AffairResolution::Confronted);
        MARAS_CHECK(std::find(conf.partnersToBreak.begin(), conf.partnersToBreak.end(), paramour) != conf.partnersToBreak.end());

        // Set pair open collects allowedCheatersToRefresh for ongoing player affairs
        const ActorId openSpouse{ 0x00013005u };
        const ActorId openLover{ 0x00013006u };
        RegisterAdult(ws, openSpouse);
        RegisterAdult(ws, openLover);
        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), openSpouse, RelationshipStatus::Married, 6.0f, ActorId::Player(), meta);
        (void)ApplyRecordCheating(
            ws, openSpouse, ActorId::Player(), openLover, true,
            AffairType::Lover, AffairStatus::Ongoing, AffairStage::Physical, 7.0f);
        const auto openOut = ApplySetPairOpen(ws, ActorId::Player(), openSpouse, true, 8.0f);
        MARAS_CHECK(openOut.changed);
        MARAS_CHECK(!openOut.allowedCheatersToRefresh.empty());
    }

    MARAS_TEST(DomainRelationships, AffectionDecayAndDailyAccumulation) {
        WorldState ws{};
        StubMetadataProvider meta{};
        const ActorId romanticSpouse{ 0x00014001u };
        const ActorId indepSpouse{ 0x00014002u };
        RegisterAdult(ws, romanticSpouse, Temperament::Romantic);
        RegisterAdult(ws, indepSpouse, Temperament::Independent);

        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), romanticSpouse, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), indepSpouse, RelationshipStatus::Lover, 1.0f, ActorId::Player(), meta);

        MARAS_CHECK_EQ(GetAffectionThreshold(80), "happy");
        MARAS_CHECK_EQ(GetAffectionThreshold(60), "content");
        MARAS_CHECK_EQ(GetAffectionThreshold(30), "troubled");
        MARAS_CHECK_EQ(GetAffectionThreshold(10), "estranged");

        const auto snap = ws.Snapshot();
        MARAS_CHECK(std::fabs(CalculateLonelinessDecay(snap, romanticSpouse, true, 2) - 6.0f) < 1e-4f);
        const float romanticDecay = CalculateLonelinessDecay(snap, romanticSpouse, false, 2);
        const float loverDecay = CalculateLonelinessDecay(snap, indepSpouse, false, 2);
        MARAS_CHECK(romanticDecay < 0.0f);
        MARAS_CHECK(std::fabs(romanticDecay) > std::fabs(loverDecay));

        ws.affection.Write().SetPermanent(romanticSpouse, 50);
        ws.affection.Write().SetMinMaxForType("gift", -10, 5);
        ws.affection.Write().SetDailyAccumulation(romanticSpouse, "gift", 20.0f);  // clamped to +5
        ws.affection.Write().SetDailyAccumulation(romanticSpouse, "talk", 3.0f);   // unclamped +3
        const auto changes = ApplyDailyAffections(ws, meta);
        MARAS_REQUIRE_EQ(changes.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(changes[0].oldScore, 50);
        MARAS_CHECK_EQ(changes[0].newScore, 58);
        MARAS_CHECK(changes[0].marriedSpouseChanged);
        MARAS_CHECK(ws.affection.Read().AllDaily().empty());
    }

    MARAS_TEST(DomainRelationships, HierarchyRankingDifficultyClassificationAndBonuses) {
        WorldState ws{};
        StubMetadataProvider meta{};
        const ActorId s1{ 0x00015001u };
        const ActorId s2{ 0x00015002u };
        const ActorId s3{ 0x00015003u };
        ws.settings.Write().enablePlayerPolygamy = true;
        for (ActorId id : { s1, s2, s3 }) {
            RegisterAdult(ws, id);
            (void)ApplyRelationshipTransition(
                ws, ActorId::Player(), id, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        }

        const auto a1 = ApplyOnSpouseAdded(ws, s1);
        const auto a2 = ApplyOnSpouseAdded(ws, s2);
        const auto a3 = ApplyOnSpouseAdded(ws, s3);
        MARAS_CHECK_EQ(a1.newSlots[0], s1);
        MARAS_CHECK_EQ(a2.newSlots[1], s2);
        MARAS_CHECK_EQ(a3.newSlots[2], s3);

        // Promote s3 into slot 0 -> swaps with s1
        const auto promote = ApplySetHierarchyRank(ws, s3, 0);
        MARAS_CHECK(promote.validRequest);
        MARAS_CHECK(promote.slotsChanged);
        MARAS_CHECK_EQ(ws.hierarchy.Read().GetRank(s3), 0);
        MARAS_CHECK_EQ(ws.hierarchy.Read().GetRank(s1), 2);

        // Removing middle spouse compacts gap cleanly
        DeceasedActorRecord s1Dead{};
        s1Dead.refId = s1.AsRefId();
        s1Dead.baseId = BaseId{ s1.raw() };
        s1Dead.deathTimestamp = 5.0f;
        ws.deceased.Write().UpsertRecord(std::move(s1Dead));
        const auto removed = ApplyOnSpouseRemoved(ws, s1);
        MARAS_CHECK(removed.slotsChanged);
        MARAS_CHECK_EQ(ws.hierarchy.Read().GetRank(s2), 1);
        MARAS_CHECK_EQ(ws.hierarchy.Read().GetRank(s3), 0);

        // Marriage difficulty config & probability curve
        const auto diffCfg = MarriageDifficultyConfig::CreateDefault();
        MarriageDifficultyInputs highPrestige{};
        highPrestige.npcSocialClass = SocialClass::Rulers;
        highPrestige.isDragonborn = true;
        highPrestige.thaneHoldsCount = 5;
        highPrestige.isGuildLeader = true;
        highPrestige.isDating = true;
        highPrestige.permanentAffection = 90;
        const float prestige = CalculatePlayerPrestige(diffCfg, highPrestige);
        MARAS_CHECK(prestige > 40.0f);
        const auto resHigh = CalculateMarriageSuccessChance(diffCfg, highPrestige);

        MarriageDifficultyInputs lowInputs = highPrestige;
        lowInputs.isDragonborn = false;
        lowInputs.thaneHoldsCount = 0;
        lowInputs.isGuildLeader = false;
        lowInputs.isJilted = true;
        lowInputs.permanentAffection = 10;
        const auto resLow = CalculateMarriageSuccessChance(diffCfg, lowInputs);
        MARAS_CHECK(resHigh.chance > resLow.chance);
        MARAS_CHECK(resHigh.chance > 0.0f && resHigh.chance < 1.0f);

        // NpcTypeRules matrix & skill detection
        MARAS_CHECK_EQ(ComputeTemperament(SocialClass::Nobles, SkillType::Mage), Temperament::Romantic);
        std::array<float, 18> skills{};
        skills[14] = 85.0f;  // Destruction -> Mage
        MARAS_CHECK_EQ(ComputeSkillTypeFromSkills(skills), SkillType::Mage);
        skills[14] = 10.0f;
        skills[11] = 90.0f;  // Speech -> Orator
        MARAS_CHECK_EQ(ComputeSkillTypeFromSkills(skills), SkillType::Orator);

        // BonusCatalog
        BonusCatalog catalog{};
        catalog.SetCategories({
            { "warrior", { BonusEntry{ .name = "Brawn", .description = "+HP", .type = "spell", .unit = "%", .value = 5.0f } } }
        });
        const auto* entry = catalog.GetBonusEntry("warrior", 0);
        MARAS_REQUIRE(entry != nullptr);
        MARAS_CHECK_EQ(entry->name, "Brawn");
        MARAS_CHECK(catalog.GetBonusEntry("warrior", 9) == nullptr);
    }

    MARAS_TEST(DomainRelationships, InfidelityClosingOpenPairBreaksSideLoversAndClearsIntents) {
        WorldState ws{};
        StubMetadataProvider meta{};
        const ActorId a{ 0x00016001u };
        const ActorId b{ 0x00016002u };
        const ActorId c{ 0x00016003u };
        const ActorId d{ 0x00016004u };
        const ActorId sideLover{ 0x00016005u };
        for (ActorId id : { a, b, c, d, sideLover }) {
            RegisterAdult(ws, id);
        }

        // Non-main Lover pair cannot be opened/closed
        (void)ApplyRelationshipTransition(ws, c, sideLover, RelationshipStatus::Lover, 1.0f, c, meta);
        MARAS_CHECK(!CanOpenRelationship(ws.Snapshot(), c, sideLover));
        MARAS_CHECK(!CanCloseRelationship(ws.Snapshot(), c, sideLover));

        // Open Married NPC pair (a, b) with side lovers (a, c) & (b, d)
        (void)ApplyRelationshipTransition(ws, a, b, RelationshipStatus::Married, 1.0f, a, meta);
        MARAS_CHECK(CanOpenRelationship(ws.Snapshot(), a, b));
        const auto opened = ApplySetPairOpen(ws, a, b, true, 2.0f);
        MARAS_CHECK(opened.changed);
        MARAS_CHECK(!opened.wasOpen);
        MARAS_CHECK(CanCloseRelationship(ws.Snapshot(), a, b));

        (void)ApplyRelationshipTransition(ws, a, c, RelationshipStatus::Lover, 3.0f, a, meta);
        (void)ApplyRelationshipTransition(ws, b, d, RelationshipStatus::Lover, 3.0f, b, meta);
        ws.relationships.Write().SetPendingIntent(c, PendingPartnerIntentRecord{
            .type = PartnerIntentType::ConfessTalking,
            .createdGameDay = 4.0f,
            .relatedLover = a
        });

        const auto closed = ApplySetPairOpen(ws, a, b, false, 5.0f);
        MARAS_CHECK(closed.changed);
        MARAS_CHECK(closed.wasOpen);
        MARAS_CHECK_EQ(closed.pairStatus, RelationshipStatus::Married);
        MARAS_CHECK_EQ(closed.brokenLovers.size(), std::size_t{ 2 });
        MARAS_CHECK_EQ(ws.relationships.Read().GetStatus(a, c), RelationshipStatus::ExLover);
        MARAS_CHECK_EQ(ws.relationships.Read().GetStatus(b, d), RelationshipStatus::ExLover);
        MARAS_CHECK_EQ(ws.relationships.Read().GetPendingIntent(c).type, PartnerIntentType::None);
        MARAS_CHECK_EQ(closed.clearedIntents.size(), std::size_t{ 1 });

        // Player-partner SetPairOpen clears Player-partner SuggestClose intent directly
        const ActorId pSpouse{ 0x00016006u };
        RegisterAdult(ws, pSpouse);
        const auto mPl = ApplyRelationshipTransition(ws, ActorId::Player(), pSpouse, RelationshipStatus::Married, 6.0f, ActorId::Player(), meta);
        MARAS_REQUIRE(mPl.allowed);
        (void)ApplySetPairOpen(ws, ActorId::Player(), pSpouse, true, 6.0f);
        ws.relationships.Write().SetPendingIntent(pSpouse, PendingPartnerIntentRecord{
            .type = PartnerIntentType::SuggestClose,
            .createdGameDay = 6.5f
        });
        const auto pClosed = ApplySetPairOpen(ws, ActorId::Player(), pSpouse, false, 7.0f);
        MARAS_CHECK(pClosed.changed);
        MARAS_CHECK_EQ(ws.relationships.Read().GetPendingIntent(pSpouse).type, PartnerIntentType::None);
        MARAS_CHECK_EQ(pClosed.clearedIntents.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(pClosed.clearedIntents[0], pSpouse);
    }

    MARAS_TEST(DomainRelationships, InfidelityAffairDiscoveryResolutionsAllowedAndBreakup) {
        WorldState ws{};
        StubMetadataProvider meta{};
        const ActorId sp1{ 0x00016101u };
        const ActorId sp2{ 0x00016102u };
        const ActorId lover{ 0x00016103u };
        for (ActorId id : { sp1, sp2, lover }) {
            RegisterAdult(ws, id);
        }

        ws.settings.Write().enablePlayerPolygamy = true;
        (void)ApplyRelationshipTransition(ws, ActorId::Player(), sp1, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)ApplyRelationshipTransition(ws, ActorId::Player(), sp2, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);

        // sp1 cheats secretly and holds ConfessTalking -> "Allowed" clears confess intent & queues victim to open
        ws.relationships.Write().SetPendingIntent(sp1, PendingPartnerIntentRecord{
            .type = PartnerIntentType::ConfessTalking,
            .createdGameDay = 2.0f,
            .relatedLover = lover
        });
        (void)ApplyRecordCheating(
            ws, sp1, ActorId::Player(), lover, true, AffairType::Lover, AffairStatus::Ongoing, AffairStage::Talking, 3.0f);

        const auto allowedOut = ApplyAffairDiscoveryOrResolution(ws, sp1, lover, "Allowed", ActorId::Player());
        MARAS_CHECK(allowedOut.updated);
        MARAS_CHECK_EQ(allowedOut.resolution, AffairResolution::Allowed);
        MARAS_REQUIRE_EQ(allowedOut.victimsToOpen.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(allowedOut.victimsToOpen[0], ActorId::Player());
        MARAS_CHECK_EQ(ws.relationships.Read().GetPendingIntent(sp1).type, PartnerIntentType::None);
        MARAS_CHECK(std::find(allowedOut.clearedIntents.begin(), allowedOut.clearedIntents.end(), sp1) != allowedOut.clearedIntents.end());

        // sp2 cheats secretly and holds ConfessPhysical -> "Breakup" clears intent & populates victimsToSplit
        ws.relationships.Write().SetPendingIntent(sp2, PendingPartnerIntentRecord{
            .type = PartnerIntentType::ConfessPhysical,
            .createdGameDay = 4.0f,
            .relatedLover = lover
        });
        (void)ApplyRecordCheating(
            ws, sp2, ActorId::Player(), lover, true, AffairType::Lover, AffairStatus::Ongoing, AffairStage::Physical, 5.0f);

        const auto splitOut = ApplyAffairDiscoveryOrResolution(ws, sp2, lover, "Breakup", ActorId::Player());
        MARAS_CHECK(splitOut.updated);
        MARAS_CHECK_EQ(splitOut.resolution, AffairResolution::Breakup);
        MARAS_REQUIRE_EQ(splitOut.victimsToSplit.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(splitOut.victimsToSplit[0], ActorId::Player());
        MARAS_CHECK_EQ(ws.relationships.Read().GetPendingIntent(sp2).type, PartnerIntentType::None);
    }

    MARAS_TEST(DomainRelationships, InfidelityCleanupActorIntentsAndPolygamyExemption) {
        WorldState ws{};
        StubMetadataProvider meta{};
        const ActorId sp{ 0x00016201u };
        const ActorId paramour{ 0x00016202u };
        const ActorId otherSp{ 0x00016203u };
        for (ActorId id : { sp, paramour, otherSp }) {
            RegisterAdult(ws, id);
        }

        // Player has ongoing affair before enabling polygamy
        (void)ApplyRelationshipTransition(ws, ActorId::Player(), sp, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)ApplyRelationshipTransition(ws, sp, paramour, RelationshipStatus::Lover, 2.0f, sp, meta);
        (void)ApplyRecordCheating(
            ws, sp, ActorId::Player(), paramour, true, AffairType::Lover, AffairStatus::Ongoing, AffairStage::Physical, 3.0f);
        (void)ApplyRecordCheating(
            ws, ActorId::Player(), sp, otherSp, true, AffairType::Dating, AffairStatus::Ongoing, AffairStage::Physical, 3.5f);

        // MarkPlayerCheatingAllowedOnPolygamy transitions player-cheater Ongoing records to Allowed
        MARAS_CHECK_EQ(MarkPlayerCheatingAllowedOnPolygamy(ws), std::size_t{ 1 });
        ws.settings.Write().enablePlayerPolygamy = true;
        MARAS_CHECK(!IsActorCheating(ws.Snapshot(), ActorId::Player()));
        MARAS_CHECK_EQ(MarkCheatingAllowedForPair(ws, ActorId::Player(), sp).size(), std::size_t{ 1 });

        // EvaluateBreakupAffairsAndIntents closes remaining Ongoing affairs & clears player-partner intent
        ws.relationships.Write().SetPendingIntent(sp, PendingPartnerIntentRecord{
            .type = PartnerIntentType::SuggestOpen,
            .createdGameDay = 4.0f
        });
        (void)ApplyRecordCheating(
            ws, sp, ActorId::Player(), paramour, true, AffairType::Lover, AffairStatus::Ongoing, AffairStage::Talking, 5.0f);
        const auto clearedBreak = EvaluateBreakupAffairsAndIntents(ws, ActorId::Player(), sp);
        MARAS_REQUIRE_EQ(clearedBreak.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(clearedBreak[0].partnerId, sp);

        // ApplyCleanupActorIntentsAndThirdPartyAffairs with eraseRecords=false (deceased retention) vs true (unregister)
        (void)ApplyRecordCheating(
            ws, sp, ActorId::Player(), otherSp, false, AffairType::Lover, AffairStatus::Ongoing, AffairStage::Physical, 6.0f);
        ws.relationships.Write().SetPendingIntent(sp, PendingPartnerIntentRecord{
            .type = PartnerIntentType::ConfessPhysical,
            .createdGameDay = 6.0f,
            .relatedLover = otherSp
        });
        const auto deceasedClean = ApplyCleanupActorIntentsAndThirdPartyAffairs(ws, otherSp, false);
        MARAS_CHECK(!deceasedClean.clearedIntents.empty());
        MARAS_CHECK(!deceasedClean.affectedActors.empty());
        const auto* preservedRec = ws.affairs.Read().FindTriple(sp, ActorId::Player(), otherSp);
        MARAS_REQUIRE(preservedRec != nullptr);
        MARAS_CHECK_EQ(preservedRec->affairStatus, AffairStatus::EndedBreakup);

        const auto erasedClean = ApplyCleanupActorIntentsAndThirdPartyAffairs(ws, otherSp, true);
        MARAS_CHECK(!erasedClean.affectedActors.empty());
        MARAS_CHECK(ws.affairs.Read().FindTriple(sp, ActorId::Player(), otherSp) == nullptr);
    }

    MARAS_TEST(DomainRelationships, RelationshipRulesEngagementWhileDatingOtherAndAutoOpenPropagation) {
        WorldState ws{};
        StubMetadataProvider meta{};
        const ActorId npcA{ 0x00016301u };
        const ActorId npcB{ 0x00016302u };
        const ActorId npcC{ 0x00016303u };
        for (ActorId id : { npcA, npcB, npcC }) {
            RegisterAdult(ws, id);
        }

        // Duplicate same-status transition reports skippedDuplicate == true
        const auto d1 = ApplyRelationshipTransition(ws, ActorId::Player(), npcA, RelationshipStatus::Dating, 1.0f, ActorId::Player(), meta);
        MARAS_CHECK(d1.allowed);
        MARAS_CHECK_EQ(d1.offlineSyncedAffection, 80);
        const auto dup = ApplyRelationshipTransition(ws, ActorId::Player(), npcA, RelationshipStatus::Dating, 2.0f, ActorId::Player(), meta);
        MARAS_CHECK(dup.skippedDuplicate);
        MARAS_CHECK(!dup.allowed);

        // Monogamous actor dating A cannot become Engaged to B
        std::string reason;
        ws.settings.Write().enablePlayerPolygamy = false;
        MARAS_CHECK(!CanFormRelationship(ws.Snapshot(), meta, ActorId::Player(), npcB, RelationshipStatus::Engaged, {}, &reason));
        MARAS_CHECK(reason.find("dating") != std::string::npos);
        (void)ApplyRelationshipTransition(ws, npcB, npcC, RelationshipStatus::Dating, 1.0f, npcB, meta);
        MARAS_CHECK(!CanFormRelationship(ws.Snapshot(), meta, npcB, ActorId::Player(), RelationshipStatus::Engaged, {}, &reason));

        // Offline affection sync rules for Lover (>=70, not lowering higher) and Candidate (50)
        ws.affection.Write().SetPermanent(npcB, 90);
        const auto lovHigh = ApplyRelationshipTransition(ws, ActorId::Player(), npcB, RelationshipStatus::Lover, 3.0f, ActorId::Player(), meta);
        MARAS_CHECK(lovHigh.allowed);
        MARAS_CHECK(!lovHigh.offlineSyncedAffection.has_value());
        MARAS_CHECK_EQ(ws.affection.Read().GetPermanent(npcB, 0), 90);

        const auto candReset = ApplyRelationshipTransition(ws, ActorId::Player(), npcB, RelationshipStatus::Candidate, 4.0f, ActorId::Player(), meta);
        MARAS_CHECK(candReset.allowed);
        MARAS_CHECK_EQ(candReset.offlineSyncedAffection, 50);
    }

    MARAS_TEST(DomainRelationships, RelationshipRulesAreMarasFamilyMembersNormalization) {
        WorldState ws{};
        struct NormMeta final : public IActorMetadataProvider {
            BaseId GetActorBaseId(ActorId actorId) const noexcept override {
                if (actorId.raw() == 0x00016401u) return BaseId{ 0x00099401u };
                return BaseId{ actorId.raw() };
            }
        } meta{};

        const ActorId motherRef{ 0x00016401u };
        const BaseId motherBase{ 0x00099401u };
        const ChildId childFromPlayer{ 0x00016410u };
        const ChildId childPlayerHalfSib{ 0x00016411u };
        const ChildId unkChildA{ 0x00016412u };
        const ChildId unkChildB{ 0x00016413u };

        ChildRecord c1{};
        c1.childId = childFromPlayer;
        c1.bioMother = motherRef;
        c1.bioFather = ActorId{ kPlayerBaseRawId };  // BaseId form of Player
        ws.lineage.Write().UpsertChild(c1);

        ChildRecord c2{};
        c2.childId = childPlayerHalfSib;
        c2.bioMother = ActorId{ 0x00016402u };
        c2.bioFather = ActorId::Player();          // RefId form of Player
        ws.lineage.Write().UpsertChild(c2);

        // Unknown fathers with distinct mothers must NOT match as siblings
        ChildRecord u1{};
        u1.childId = unkChildA;
        u1.bioMother = ActorId{ 0x00016403u };
        u1.bioFather = ActorId::UnknownFather();
        ws.lineage.Write().UpsertChild(u1);

        ChildRecord u2{};
        u2.childId = unkChildB;
        u2.bioMother = ActorId{ 0x00016404u };
        u2.bioFather = ActorId::UnknownFather();
        ws.lineage.Write().UpsertChild(u2);

        const auto snap = ws.Snapshot();
        std::string reason;
        // Mother detected via BaseId against RefId child entry
        MARAS_CHECK(AreMarasFamilyMembers(snap, meta, ActorId{ motherBase.raw() }, ActorId{ childFromPlayer.raw() }, &reason));
        // Player RefId matches child stored with kPlayerBaseRawId
        MARAS_CHECK(AreMarasFamilyMembers(snap, meta, ActorId::Player(), ActorId{ childFromPlayer.raw() }, &reason));
        // Half-siblings via kPlayerBaseRawId vs kPlayerRefRawId normalization
        MARAS_CHECK(AreMarasFamilyMembers(snap, meta, ActorId{ childFromPlayer.raw() }, ActorId{ childPlayerHalfSib.raw() }, &reason));
        // UnknownFather children with different mothers are NOT siblings
        MARAS_CHECK(!AreMarasFamilyMembers(snap, meta, ActorId{ unkChildA.raw() }, ActorId{ unkChildB.raw() }, &reason));
    }

    MARAS_TEST(DomainRelationships, AffectionTableDefaultsAndEpochReset) {
        AffectionTable table{};
        table.ResetDefaultMinMax();

        const auto checkBounds = [&](std::string_view key, int expectedMin, int expectedMax) {
            const auto bounds = table.GetMinMaxForType(key);
            MARAS_REQUIRE(bounds.has_value());
            MARAS_CHECK_EQ(bounds->first, expectedMin);
            MARAS_CHECK_EQ(bounds->second, expectedMax);
        };
        checkBounds("intimacy", -22, 22);
        checkBounds("gift", 0, 15);
        checkBounds("dialoguestarted", 0, 5);
        checkBounds("slept", 0, 8);
        checkBounds("promotion", -24, 24);
        checkBounds("loneliness", -16, 6);
        checkBounds("family", 0, 6);

        MARAS_CHECK_EQ(AffectionTable::ClampScore(-5), 0);
        MARAS_CHECK_EQ(AffectionTable::ClampScore(125), 100);
        MARAS_CHECK_EQ(table.GetPermanent(ActorId{ 0x00017001u }, kDefaultAffectionScore), 50);

        SetLegacyMigrationActive(true);
        MARAS_CHECK(IsLegacyMigrationActive());
        (void)BumpSessionEpoch("test_reset");
        MARAS_CHECK(!IsLegacyMigrationActive());
    }

    MARAS_TEST(DomainRelationships, DailyAffectionEventCalculators) {
        const auto nearEq = [](float a, float b) { return std::abs(a - b) < 0.001f; };

        MARAS_CHECK(nearEq(CalculateIntimacyDailyDelta(Temperament::Romantic, 4.0f), 6.0f));
        MARAS_CHECK(nearEq(CalculateIntimacyDailyDelta(Temperament::Jealous, 4.0f), 6.0f));
        MARAS_CHECK(nearEq(CalculateIntimacyDailyDelta(Temperament::Independent, 4.0f), 2.0f));
        MARAS_CHECK(nearEq(CalculateIntimacyDailyDelta(Temperament::Proud, 4.0f), 4.0f));

        // Outcast = 0 => factor = 0.667; Proud non-Romantic keeps 1.0x; Romantic multiplies 1.5x
        MARAS_CHECK(nearEq(
            CalculateGiftDailyDelta(SocialClass::Outcast, Temperament::Proud, 667.0f), 10.0f));
        MARAS_CHECK(nearEq(
            CalculateGiftDailyDelta(SocialClass::Outcast, Temperament::Romantic, 667.0f), 15.0f));

        MARAS_CHECK(nearEq(CalculateDialogueStartedDailyDelta(), 1.0f));

        MARAS_CHECK(nearEq(CalculatePromotionDailyDelta(Temperament::Proud, 2.0f), 24.0f));
        MARAS_CHECK(nearEq(CalculatePromotionDailyDelta(Temperament::Humble, -2.0f), -8.0f));
        MARAS_CHECK(nearEq(CalculatePromotionDailyDelta(Temperament::Romantic, 1.0f), 8.0f));

        MARAS_CHECK(nearEq(CalculateSleptDailyDelta(Temperament::Romantic), 5.0f));
        MARAS_CHECK(nearEq(CalculateSleptDailyDelta(Temperament::Jealous), 4.0f));
        MARAS_CHECK(nearEq(CalculateSleptDailyDelta(Temperament::Independent), 1.0f));
        MARAS_CHECK(nearEq(CalculateSleptDailyDelta(Temperament::Humble), 3.0f));
    }

    MARAS_TEST(DomainRelationships, LifeEventAffectionScalingEligibilityAndClamping) {
        MARAS_CHECK_EQ(ScalePlayerPartnerLifeEventDelta(Temperament::Romantic, 15.0f), 20);
        MARAS_CHECK_EQ(ScalePlayerPartnerLifeEventDelta(Temperament::Proud, 15.0f), 18);
        MARAS_CHECK_EQ(ScalePlayerPartnerLifeEventDelta(Temperament::Independent, 15.0f), 12);
        MARAS_CHECK_EQ(ScalePlayerPartnerLifeEventDelta(Temperament::Humble, 15.0f), 15);

        MARAS_CHECK_EQ(ScalePlayerPartnerLifeEventDelta(Temperament::Jealous, -15.0f), -22);
        MARAS_CHECK_EQ(ScalePlayerPartnerLifeEventDelta(Temperament::Romantic, -15.0f), -18);
        MARAS_CHECK_EQ(ScalePlayerPartnerLifeEventDelta(Temperament::Independent, -15.0f), -10);
        MARAS_CHECK_EQ(ScalePlayerPartnerLifeEventDelta(Temperament::Humble, -15.0f), -12);

        WorldState ws{};
        StubMetadataProvider meta{};
        const ActorId spouse{ 0x00017101u };
        const ActorId exLover{ 0x00017102u };
        const ActorId candidateOnly{ 0x00017103u };
        const ActorId unregistered{ 0x00017104u };
        RegisterAdult(ws, spouse, Temperament::Proud);
        RegisterAdult(ws, exLover, Temperament::Proud);
        RegisterAdult(ws, candidateOnly, Temperament::Humble);

        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), spouse, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), exLover, RelationshipStatus::Lover, 1.0f, ActorId::Player(), meta);
        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), exLover, RelationshipStatus::ExLover, 2.0f, ActorId::Player(), meta);
        ws.affection.Write().SetPermanent(spouse, 95);

        const auto snap = ws.Snapshot();
        MARAS_CHECK(!PlanPlayerPartnerAffectionAdjustment(snap, ActorId{}, 10.0f, "null").has_value());
        MARAS_CHECK(!PlanPlayerPartnerAffectionAdjustment(snap, ActorId::Player(), 10.0f, "player").has_value());
        MARAS_CHECK(!PlanPlayerPartnerAffectionAdjustment(snap, ActorId::UnknownFather(), 10.0f, "unk").has_value());
        MARAS_CHECK(!PlanPlayerPartnerAffectionAdjustment(snap, unregistered, 10.0f, "unreg").has_value());
        MARAS_CHECK(!PlanPlayerPartnerAffectionAdjustment(snap, exLover, 10.0f, "ex").has_value());

        const auto candPlan = PlanPlayerPartnerAffectionAdjustment(snap, candidateOnly, -60.0f, "cand");
        MARAS_REQUIRE(candPlan.has_value());
        MARAS_CHECK_EQ(candPlan->oldScore, 50);
        MARAS_CHECK_EQ(candPlan->appliedDelta, -51);
        MARAS_CHECK_EQ(candPlan->newScore, 0);

        const auto spousePlan = PlanPlayerPartnerAffectionAdjustment(snap, spouse, 20.0f, "clamped");
        MARAS_REQUIRE(spousePlan.has_value());
        MARAS_CHECK_EQ(spousePlan->oldScore, 95);
        MARAS_CHECK_EQ(spousePlan->appliedDelta, 24);
        MARAS_CHECK_EQ(spousePlan->newScore, 100);
    }

    MARAS_TEST(DomainRelationships, AffectionLifeEventPlannersMatrix) {
        WorldState ws{};
        StubMetadataProvider meta{};
        const ActorId indepSpouse{ 0x00017201u };
        const ActorId jealousSpouse{ 0x00017202u };
        const ActorId paramour{ 0x00017203u };
        RegisterAdult(ws, indepSpouse, Temperament::Independent);
        RegisterAdult(ws, jealousSpouse, Temperament::Jealous);
        RegisterAdult(ws, paramour, Temperament::Proud);
        ws.settings.Write().enablePlayerPolygamy = true;
        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), indepSpouse, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), jealousSpouse, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), paramour, RelationshipStatus::Lover, 1.0f, ActorId::Player(), meta);

        const auto snap = ws.Snapshot();

        // Open relationship toggle differs by temperament and direction
        const auto openIndep = PlanOpenRelationshipToggleAffection(snap, ActorId::Player(), indepSpouse, true);
        MARAS_REQUIRE_EQ(openIndep.size(), 1u);
        MARAS_CHECK_EQ(openIndep[0].appliedDelta, 12);
        const auto closeJealous = PlanOpenRelationshipToggleAffection(snap, jealousSpouse, ActorId::Player(), false);
        MARAS_REQUIRE_EQ(closeJealous.size(), 1u);
        MARAS_CHECK_EQ(closeJealous[0].appliedDelta, 20);
        MARAS_CHECK(PlanOpenRelationshipToggleAffection(snap, indepSpouse, jealousSpouse, true).empty());

        // Walk-in affects only jealous player partner
        const auto walkInJealous = PlanOpenRelationshipWalkInAffection(snap, ActorId::Player(), jealousSpouse);
        MARAS_REQUIRE_EQ(walkInJealous.size(), 1u);
        MARAS_CHECK_EQ(walkInJealous[0].appliedDelta, -15);
        MARAS_CHECK(PlanOpenRelationshipWalkInAffection(snap, ActorId::Player(), indepSpouse).empty());
        MARAS_CHECK(PlanOpenRelationshipWalkInAffection(snap, indepSpouse, jealousSpouse).empty());

        // Cheating caught vs affair exposed vs affair resolved
        const auto caughtCheater = PlanCheatingCaughtAffection(snap, indepSpouse, ActorId::Player());
        MARAS_REQUIRE_EQ(caughtCheater.size(), 1u);
        MARAS_CHECK_EQ(caughtCheater[0].partner, indepSpouse);
        MARAS_CHECK_EQ(caughtCheater[0].appliedDelta, -21);
        MARAS_CHECK(PlanCheatingCaughtAffection(snap, indepSpouse, paramour).empty());

        const auto exposedPlayerVictim = PlanAffairExposedAffection(snap, jealousSpouse, ActorId::Player(), paramour);
        MARAS_REQUIRE_EQ(exposedPlayerVictim.size(), 2u);
        MARAS_CHECK_EQ(exposedPlayerVictim[0].partner, jealousSpouse);
        MARAS_CHECK_EQ(exposedPlayerVictim[0].appliedDelta, -75);
        MARAS_CHECK_EQ(exposedPlayerVictim[0].newScore, kTroubledAffectionFloor);
        MARAS_CHECK_EQ(exposedPlayerVictim[1].partner, paramour);
        MARAS_CHECK_EQ(exposedPlayerVictim[1].appliedDelta, -30);
        MARAS_CHECK_EQ(exposedPlayerVictim[1].newScore, 40);  // 70 - 30 = 40 (above floor)

        // Partner-cheated-on-Player penalties floor at troubled (25) when >= 25, never bump up when < 25;
        // Player-cheated-on-partner penalties still drop freely into estranged (< 25).
        ws.affection.Write().SetPermanent(indepSpouse, 39);
        ws.affection.Write().SetPermanent(jealousSpouse, 15);
        ws.affection.Write().SetPermanent(paramour, 35);
        const auto floorSnap = ws.Snapshot();

        const auto caughtAt39 = PlanCheatingCaughtAffection(floorSnap, indepSpouse, ActorId::Player());
        MARAS_REQUIRE_EQ(caughtAt39.size(), 1u);
        MARAS_CHECK_EQ(caughtAt39[0].newScore, kTroubledAffectionFloor);
        MARAS_CHECK_EQ(caughtAt39[0].reason, std::string("cheating_caught_partner_cheated"));

        const auto exposedAt39And35 = PlanAffairExposedAffection(floorSnap, indepSpouse, ActorId::Player(), paramour);
        MARAS_REQUIRE_EQ(exposedAt39And35.size(), 2u);
        MARAS_CHECK_EQ(exposedAt39And35[0].newScore, kTroubledAffectionFloor);
        MARAS_CHECK_EQ(exposedAt39And35[1].newScore, kTroubledAffectionFloor);

        const auto confessedAt39 = PlanAffairConfessedAffection(floorSnap, indepSpouse, ActorId::Player());
        MARAS_REQUIRE_EQ(confessedAt39.size(), 1u);
        MARAS_CHECK_EQ(confessedAt39[0].newScore, kTroubledAffectionFloor);

        const auto caughtAlreadyEstranged = PlanCheatingCaughtAffection(floorSnap, jealousSpouse, ActorId::Player());
        MARAS_REQUIRE_EQ(caughtAlreadyEstranged.size(), 1u);
        MARAS_CHECK_EQ(caughtAlreadyEstranged[0].newScore, 0);  // never bumped upward to 25

        const auto confessedAlreadyEstranged = PlanAffairConfessedAffection(floorSnap, jealousSpouse, ActorId::Player());
        MARAS_REQUIRE_EQ(confessedAlreadyEstranged.size(), 1u);
        MARAS_CHECK_EQ(confessedAlreadyEstranged[0].newScore, 0);

        const auto playerCaughtBySpouse = PlanCheatingCaughtAffection(floorSnap, ActorId::Player(), indepSpouse);
        MARAS_REQUIRE_EQ(playerCaughtBySpouse.size(), 1u);
        MARAS_CHECK_EQ(playerCaughtBySpouse[0].newScore, 15);  // 39 + int(-35 * 0.7) = 15 (not floored)
        MARAS_CHECK_EQ(playerCaughtBySpouse[0].reason, std::string("cheating_caught_player_cheated"));

        // Reason-cue formatting distinguishes spouse self-fault from player-fault and daily drift
        const auto spouseCheatCue = FormatAffectionReasonCue("cheating_caught_partner_cheated", "Serana", "Bjorn", "worsened");
        MARAS_CHECK(spouseCheatCue.isSpouseSelfFault);
        MARAS_CHECK(spouseCheatCue.cue.find("Serana was caught cheating on Bjorn") != std::string::npos);
        MARAS_CHECK(spouseCheatCue.cue.find("not Bjorn's fault") != std::string::npos);

        const auto playerCheatCue = FormatAffectionReasonCue("cheating_caught_player_cheated", "Serana", "Bjorn", "worsened");
        MARAS_CHECK(!playerCheatCue.isSpouseSelfFault);
        MARAS_CHECK(playerCheatCue.cue.find("Serana caught Bjorn cheating") != std::string::npos);

        const auto dailyDropCue = FormatAffectionReasonCue("daily", "Serana", "Bjorn", "worsened");
        MARAS_CHECK(!dailyDropCue.isSpouseSelfFault);
        MARAS_CHECK(dailyDropCue.cue.find("distance") != std::string::npos);

        const auto dailyGainCue = FormatAffectionReasonCue("daily", "Serana", "Bjorn", "improved");
        MARAS_CHECK(dailyGainCue.cue.find("warmth") != std::string::npos);

        const auto birthCue = FormatAffectionReasonCue("child_birth", "Serana", "Bjorn", "improved");
        MARAS_CHECK(birthCue.cue.find("child") != std::string::npos);

        const auto emptyCue = FormatAffectionReasonCue("", "Serana", "Bjorn", "worsened");
        MARAS_CHECK(emptyCue.cue.empty());
        MARAS_CHECK(!emptyCue.isSpouseSelfFault);

        const auto resolvedNpcAllowed = PlanAffairResolvedAffection(snap, indepSpouse, jealousSpouse, "allowed");
        MARAS_CHECK(resolvedNpcAllowed.empty());
        const auto resolvedNpcConfronted = PlanAffairResolvedAffection(snap, indepSpouse, jealousSpouse, "confronted");
        MARAS_CHECK(resolvedNpcConfronted.empty());
    }

    MARAS_TEST(DomainRelationships, AffectionPregnancyPaternityAndChildPlanners) {
        WorldState ws{};
        StubMetadataProvider meta{};
        const ActorId motherSpouse{ 0x00017301u };
        const ActorId bioFatherLover{ 0x00017302u };
        RegisterAdult(ws, motherSpouse, Temperament::Proud);
        RegisterAdult(ws, bioFatherLover, Temperament::Humble);
        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), motherSpouse, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), bioFatherLover, RelationshipStatus::Lover, 1.0f, ActorId::Player(), meta);

        // Secret unborn pregnancy suppresses conceived affection until partner knows
        const ChildId unbornId{ 0xFF001234u };
        ChildRecord unborn{};
        unborn.childId = unbornId;
        unborn.stage = ChildStage::Unborn;
        unborn.bioMother = motherSpouse;
        unborn.bioFather = bioFatherLover;
        unborn.presumedFather = ActorId::Player();
        unborn.paternitySecret.isSecret = true;
        unborn.paternitySecret.isSecretForPartner = true;
        unborn.paternitySecret.isPregnancySecretForPartner = true;
        ws.lineage.Write().UpsertChild(unborn);

        MARAS_CHECK(PlanPregnancyConceivedAffection(ws.Snapshot(), motherSpouse, false).empty());

        unborn.paternitySecret.discoveredByPartner = true;
        unborn.paternitySecret.isPregnancySecretForPartner = false;
        ws.lineage.Write().UpsertChild(unborn);
        const auto conceivedAfterReveal = PlanPregnancyConceivedAffection(ws.Snapshot(), motherSpouse, false);
        MARAS_REQUIRE_EQ(conceivedAfterReveal.size(), 1u);
        MARAS_CHECK_EQ(conceivedAfterReveal[0].appliedDelta, 24);  // 20 * 1.2 (Proud)

        const auto twinsBirth = PlanChildBirthAffection(ws.Snapshot(), motherSpouse, 2);
        MARAS_REQUIRE_EQ(twinsBirth.size(), 1u);
        MARAS_CHECK_EQ(twinsBirth[0].appliedDelta, 42);  // (25 + 10) * 1.2

        const auto adoptedPlan = PlanChildAdoptedAffection(ws.Snapshot(), motherSpouse);
        MARAS_REQUIRE_EQ(adoptedPlan.size(), 1u);
        MARAS_CHECK_EQ(adoptedPlan[0].appliedDelta, 24);  // 20 * 1.2

        // Paternity secret reveal variants: normalized _unannounced + UnknownFather safety + mother_confessed_both
        MARAS_CHECK(PlanPaternitySecretAffection(ws.Snapshot(), unbornId, "remains_secret").empty());
        const auto presumedLearnt = PlanPaternitySecretAffection(
            ws.Snapshot(), unbornId, "presumed_father_learnt_unannounced");
        MARAS_REQUIRE_EQ(presumedLearnt.size(), 1u);
        MARAS_CHECK_EQ(presumedLearnt[0].partner, motherSpouse);
        MARAS_CHECK_EQ(presumedLearnt[0].appliedDelta, -40);

        const ChildId playerMomChild{ 0x00017350u };
        ChildRecord pmChild{};
        pmChild.childId = playerMomChild;
        pmChild.stage = ChildStage::Child;
        pmChild.bioMother = ActorId::Player();
        pmChild.bioFather = bioFatherLover;
        pmChild.presumedFather = motherSpouse;
        pmChild.paternitySecret.isSecret = true;
        pmChild.paternitySecret.isSecretForBioFather = true;
        ws.lineage.Write().UpsertChild(pmChild);

        const auto bothConfessed = PlanPaternitySecretAffection(
            ws.Snapshot(), playerMomChild, "mother_confessed_both_unannounced");
        MARAS_REQUIRE_EQ(bothConfessed.size(), 2u);
        MARAS_CHECK_EQ(bothConfessed[0].partner, motherSpouse);
        MARAS_CHECK_EQ(bothConfessed[0].appliedDelta, -30);
        MARAS_CHECK_EQ(bothConfessed[1].partner, bioFatherLover);
        MARAS_CHECK_EQ(bothConfessed[1].appliedDelta, 15);

        // Child milestone routing respects secret-for-bio-father when mother has no presumed partner
        WorldState wsUnpartneredMom{};
        const ActorId secretDad{ 0x00017381u };
        RegisterAdult(wsUnpartneredMom, secretDad, Temperament::Humble);

        ChildRecord secretBioOnly{};
        const ChildId secretBioChild{ 0x00017360u };
        secretBioOnly.childId = secretBioChild;
        secretBioOnly.stage = ChildStage::Adult;
        secretBioOnly.bioMother = ActorId::Player();
        secretBioOnly.bioFather = secretDad;
        secretBioOnly.paternitySecret.isSecret = true;
        secretBioOnly.paternitySecret.isSecretForBioFather = true;
        wsUnpartneredMom.lineage.Write().UpsertChild(secretBioOnly);
        MARAS_CHECK(PlanChildMilestoneForParents(wsUnpartneredMom.Snapshot(), secretBioChild, "adult").empty());

        secretBioOnly.paternitySecret.discoveredByBioFather = true;
        wsUnpartneredMom.lineage.Write().UpsertChild(secretBioOnly);
        const auto adultMilestone = PlanChildMilestoneForParents(wsUnpartneredMom.Snapshot(), secretBioChild, "adult");
        MARAS_REQUIRE_EQ(adultMilestone.size(), 1u);
        MARAS_CHECK_EQ(adultMilestone[0].partner, secretDad);
        MARAS_CHECK_EQ(adultMilestone[0].appliedDelta, 15);

        // UnknownFather bioFather never causes bogus adjustment even on mother_confessed_both
        ChildRecord unkDadChild{};
        const ChildId unkDadId{ 0x00017370u };
        unkDadChild.childId = unkDadId;
        unkDadChild.stage = ChildStage::Child;
        unkDadChild.bioMother = ActorId::Player();
        unkDadChild.bioFather = ActorId::UnknownFather();
        unkDadChild.presumedFather = motherSpouse;
        ws.lineage.Write().UpsertChild(unkDadChild);
        const auto unkDadPlan = PlanPaternitySecretAffection(ws.Snapshot(), unkDadId, "mother_confessed_both");
        MARAS_REQUIRE_EQ(unkDadPlan.size(), 1u);
        MARAS_CHECK_EQ(unkDadPlan[0].partner, motherSpouse);
    }

    MARAS_TEST(DomainRelationships, Phase3MarriageDifficultySettlementAndTransitionRules) {
        auto approx = [](float a, float b) { return std::fabs(a - b) < 1e-4f; };

        // 1. ComputeLoversLedgerIntimacyBonus (rank 0 gives +6 bugfix)
        MARAS_CHECK(approx(ComputeLoversLedgerIntimacyBonus(0, 0, -1), 0.0f));
        MARAS_CHECK(approx(ComputeLoversLedgerIntimacyBonus(1, 1, -1), 10.0f));
        MARAS_CHECK(approx(ComputeLoversLedgerIntimacyBonus(0, 1, -1), 6.0f));
        MARAS_CHECK(approx(ComputeLoversLedgerIntimacyBonus(0, 0, 0), 6.0f));
        MARAS_CHECK(approx(ComputeLoversLedgerIntimacyBonus(0, 0, 1), 4.0f));
        MARAS_CHECK(approx(ComputeLoversLedgerIntimacyBonus(0, 0, 2), 2.0f));
        MARAS_CHECK(approx(ComputeLoversLedgerIntimacyBonus(0, 0, 3), 0.0f));
        MARAS_CHECK(approx(ComputeLoversLedgerIntimacyBonus(1, 0, 0), 16.0f));

        // 2. ComputeIntimacyAdjustment
        MARAS_CHECK(approx(ComputeIntimacyAdjustment(true, false, false, false, false, 0.0f), 25.0f));
        MARAS_CHECK(approx(ComputeIntimacyAdjustment(true, true, false, false, false, 0.0f), 30.0f));
        MARAS_CHECK(approx(ComputeIntimacyAdjustment(false, false, true, false, false, 0.0f), 15.0f));
        MARAS_CHECK(approx(ComputeIntimacyAdjustment(false, false, true, true, false, 0.0f), 20.0f));
        MARAS_CHECK(approx(ComputeIntimacyAdjustment(false, false, false, false, true, 0.0f), 10.0f));
        MARAS_CHECK(approx(ComputeIntimacyAdjustment(true, true, false, false, false, 16.0f), 14.0f));

        // 3. ComputeNoAiDialogueChances
        {
            const auto allMax = ComputeNoAiDialogueChances(0.1f, true, RelationshipStatus::Candidate, true, true);
            MARAS_CHECK(approx(allMax.datingChance, 100.0f));
            MARAS_CHECK(approx(allMax.loverChance, 100.0f));
            MARAS_CHECK(approx(allMax.marriageChance, 100.0f));

            const auto baseCand = ComputeNoAiDialogueChances(0.5f, false, RelationshipStatus::Candidate, false, false);
            MARAS_CHECK(approx(baseCand.datingChance, 57.5f));
            MARAS_CHECK(approx(baseCand.loverChance, 65.0f));
            MARAS_CHECK(approx(baseCand.marriageChance, 50.0f));

            const auto closedBreakup = ComputeNoAiDialogueChances(0.5f, false, RelationshipStatus::ExDating, true, false);
            MARAS_CHECK(approx(closedBreakup.datingChance, 22.5f * 1.15f));
            MARAS_CHECK(approx(closedBreakup.loverChance, 22.5f * 1.3f));
            MARAS_CHECK(approx(closedBreakup.marriageChance, 22.5f));

            const auto loverBoost = ComputeNoAiDialogueChances(0.5f, false, RelationshipStatus::Lover, false, false);
            MARAS_CHECK(approx(loverBoost.datingChance, 86.25f));
            MARAS_CHECK(approx(loverBoost.loverChance, 65.0f));
            MARAS_CHECK(approx(loverBoost.marriageChance, 60.0f));

            const auto datingBoost = ComputeNoAiDialogueChances(0.5f, false, RelationshipStatus::Dating, false, false);
            MARAS_CHECK(approx(datingBoost.datingChance, 57.5f));
            MARAS_CHECK(approx(datingBoost.loverChance, 65.0f));
            MARAS_CHECK(approx(datingBoost.marriageChance, 75.0f));

            const auto clamped = ComputeNoAiDialogueChances(0.95f, false, RelationshipStatus::Lover, false, false);
            MARAS_CHECK(approx(clamped.datingChance, 100.0f));
            MARAS_CHECK(approx(clamped.loverChance, 100.0f));
            MARAS_CHECK(approx(clamped.marriageChance, 100.0f));

            // Pre-registered adult with no player relationship edge yet (Unknown status) matches Candidate
            const auto preRegAlways = ComputeNoAiDialogueChances(0.1f, true, RelationshipStatus::Unknown, false, false);
            MARAS_CHECK(approx(preRegAlways.datingChance, 100.0f));
            MARAS_CHECK(approx(preRegAlways.loverChance, 100.0f));
            MARAS_CHECK(approx(preRegAlways.marriageChance, 100.0f));

            const auto preRegBase = ComputeNoAiDialogueChances(0.5f, false, RelationshipStatus::Unknown, false, false);
            MARAS_CHECK(approx(preRegBase.datingChance, 57.5f));
            MARAS_CHECK(approx(preRegBase.loverChance, 65.0f));
            MARAS_CHECK(approx(preRegBase.marriageChance, 50.0f));
        }

        // 4. ComputeInitialCandidateAffection
        MARAS_CHECK_EQ(ComputeInitialCandidateAffection(-2), 30);
        MARAS_CHECK_EQ(ComputeInitialCandidateAffection(0), 50);
        MARAS_CHECK_EQ(ComputeInitialCandidateAffection(3), 80);
        MARAS_CHECK_EQ(ComputeInitialCandidateAffection(4), 90);
        MARAS_CHECK_EQ(ComputeInitialCandidateAffection(6), 100);

        // 5. ComputeSpouseIncomeShare
        {
            const auto firstShare = ComputeSpouseIncomeShare(0.5f, -1.0f);
            MARAS_CHECK(firstShare.awarded);
            MARAS_CHECK_EQ(firstShare.goldAmount, 100);
            MARAS_CHECK(approx(firstShare.updatedLastSharedDay, 0.5f));

            const auto tooSoon = ComputeSpouseIncomeShare(10.5f, 10.0f);
            MARAS_CHECK(!tooSoon.awarded);
            MARAS_CHECK_EQ(tooSoon.goldAmount, 0);
            MARAS_CHECK(approx(tooSoon.updatedLastSharedDay, 10.0f));

            const auto threeDays = ComputeSpouseIncomeShare(13.8f, 10.0f);
            MARAS_CHECK(threeDays.awarded);
            MARAS_CHECK_EQ(threeDays.goldAmount, 300);

            const auto capped = ComputeSpouseIncomeShare(25.0f, 10.0f);
            MARAS_CHECK(capped.awarded);
            MARAS_CHECK_EQ(capped.goldAmount, 500);
        }

        // 6. ComputeDivorceSettlement
        {
            const auto cooldown = ComputeDivorceSettlement(11.9f, 5.0f, 5000, 1, 1, 5, 5);
            MARAS_CHECK(cooldown.onCooldown);

            const auto due = ComputeDivorceSettlement(12.0f, 5.0f, 5000, 2, 1, 15, 3);
            MARAS_CHECK(!due.onCooldown);
            MARAS_CHECK_EQ(due.playerWealthShare, 1000);
            MARAS_CHECK_EQ(due.assetsShare, 3200);
            MARAS_CHECK_EQ(due.totalFee, 4300);
            MARAS_CHECK(due.canPayDirectly);

            const auto cannotPay = ComputeDivorceSettlement(20.0f, -1.0f, 200, 1, 0, 0, 0);
            MARAS_CHECK(!cannotPay.onCooldown);
            MARAS_CHECK_EQ(cannotPay.playerWealthShare, 60);
            MARAS_CHECK_EQ(cannotPay.assetsShare, 700);
            MARAS_CHECK_EQ(cannotPay.totalFee, 860);
            MARAS_CHECK(!cannotPay.canPayDirectly);
        }

        // 7. ApplyRelationshipTransition: Candidate affection, permanent floors, and breakup cooldowns
        {
            WorldState ws{};
            StubMetadataProvider meta{};
            const ActorId cand{ 0x00019001u };
            const ActorId cleanEx{ 0x00019002u };
            const ActorId cheatEx{ 0x00019003u };
            const ActorId paramour{ 0x00019004u };
            const ActorId jiltedNpc{ 0x00019005u };
            for (ActorId id : { cand, cleanEx, cheatEx, paramour, jiltedNpc }) {
                RegisterAdult(ws, id);
            }
            ws.settings.Write().enablePlayerPolygamy = true;

            RelationshipCheckContext rank3Ctx{};
            rank3Ctx.playerRelationshipRank = 3;
            const auto candOut = ApplyRelationshipTransition(
                ws, ActorId::Player(), cand, RelationshipStatus::Candidate, 1.0f, ActorId::Player(), meta, rank3Ctx);
            MARAS_CHECK(candOut.allowed);
            MARAS_CHECK_EQ(candOut.offlineSyncedAffection, 80);
            MARAS_CHECK_EQ(ws.affection->GetPermanent(cand), 80);

            ws.affection.Write().SetPermanent(cleanEx, 15);
            const auto dateOut = ApplyRelationshipTransition(
                ws, ActorId::Player(), cleanEx, RelationshipStatus::Dating, 2.0f, ActorId::Player(), meta);
            MARAS_CHECK(dateOut.allowed);
            MARAS_CHECK_EQ(dateOut.offlineSyncedAffection, 80);
            MARAS_CHECK_EQ(ws.affection->GetPermanent(cleanEx), 80);

            // Clean ExDating does NOT apply breakup cooldown
            const auto cleanExOut = ApplyRelationshipTransition(
                ws, ActorId::Player(), cleanEx, RelationshipStatus::ExDating, 3.0f, ActorId::Player(), meta);
            MARAS_CHECK(cleanExOut.allowed);
            MARAS_CHECK(!cleanExOut.appliedBreakupCooldown);
            MARAS_CHECK_EQ(ws.cooldowns->GetBrokeupTime(cleanEx), -1.0f);

            // Cheating Dating -> ExDating DOES apply breakup cooldown
            (void)ApplyRelationshipTransition(
                ws, ActorId::Player(), cheatEx, RelationshipStatus::Dating, 4.0f, ActorId::Player(), meta);
            (void)ApplyRecordCheating(
                ws, cheatEx, ActorId::Player(), paramour, true, AffairType::Lover, AffairStatus::Ongoing, AffairStage::Physical, 4.5f);
            const auto cheatExOut = ApplyRelationshipTransition(
                ws, ActorId::Player(), cheatEx, RelationshipStatus::ExDating, 5.0f, ActorId::Player(), meta);
            MARAS_CHECK(cheatExOut.allowed);
            MARAS_CHECK(cheatExOut.appliedBreakupCooldown);
            MARAS_CHECK(approx(ws.cooldowns->GetBrokeupTime(cheatEx), 5.0f));

            // Engaged sets permanent 100 and Jilted applies breakup cooldown
            ws.affection.Write().SetPermanent(jiltedNpc, 20);
            const auto engOut = ApplyRelationshipTransition(
                ws, ActorId::Player(), jiltedNpc, RelationshipStatus::Engaged, 6.0f, ActorId::Player(), meta);
            MARAS_CHECK_EQ(engOut.offlineSyncedAffection, 100);
            const auto jiltOut = ApplyRelationshipTransition(
                ws, ActorId::Player(), jiltedNpc, RelationshipStatus::Jilted, 7.0f, ActorId::Player(), meta);
            MARAS_CHECK(jiltOut.appliedBreakupCooldown);
            MARAS_CHECK(approx(ws.cooldowns->GetBrokeupTime(jiltedNpc), 7.0f));

            // Lover floor >= 70
            const ActorId loverNpc{ 0x00019006u };
            RegisterAdult(ws, loverNpc);
            ws.affection.Write().SetPermanent(loverNpc, 25);
            const auto loverOut = ApplyRelationshipTransition(
                ws, ActorId::Player(), loverNpc, RelationshipStatus::Lover, 8.0f, ActorId::Player(), meta);
            MARAS_CHECK(loverOut.allowed);
            MARAS_CHECK_EQ(loverOut.offlineSyncedAffection, 70);
            MARAS_CHECK_EQ(ws.affection->GetPermanent(loverNpc), 70);
        }
    }

    MARAS_TEST(DomainRelationships, GiftSessionEvaluationFormatsAndValidates) {
        WorldState ws{};
        StubMetadataProvider meta{};
        const ActorId ysolda{ 0x00019101u };
        const ActorId stranger{ 0x00019102u };
        RegisterAdult(ws, ysolda);

        const std::vector<GiftedItemEntry> items{
            { "Gold Necklace", 1, 200 },
            { "Sweetroll", 3, 10 },
            { "IgnoredEmpty", 0, 999 },
            { "", 2, 50 },
        };

        const auto ok = EvaluateGiftSession(ws.Snapshot(), ysolda, "Dragonborn", "Ysolda", items);
        MARAS_CHECK(ok.valid);
        MARAS_CHECK_EQ(ok.totalGoldValue, 230);
        MARAS_CHECK_EQ(ok.formattedItems, std::string("Gold Necklace,Sweetroll(3)"));
        MARAS_CHECK_EQ(ok.skyrimNetMessage,
                       std::string("Dragonborn gifted Gold Necklace,Sweetroll(3) to Ysolda of total value 230."));

        const auto untracked = EvaluateGiftSession(ws.Snapshot(), stranger, "Dragonborn", "Stranger", items);
        MARAS_CHECK(!untracked.valid);

        const std::vector<GiftedItemEntry> invalidItems{ { "Broken", -1, 50 }, { "", 1, 10 } };
        const auto emptyOut = EvaluateGiftSession(ws.Snapshot(), ysolda, "Dragonborn", "Ysolda", invalidItems);
        MARAS_CHECK(!emptyOut.valid);
    }

    MARAS_TEST(DomainRelationships, IntimateThreadParticipantsAndCompletionAffection) {
        WorldState ws{};
        DefaultActorMetadataProvider meta{};
        const ActorId cheaterSpouse{ 0x00019201u };
        const ActorId paramour{ 0x00019202u };
        const ActorId faithfulDating{ 0x00019203u };
        const ActorId untrackedNpc{ 0x00019204u };

        RegisterAdult(ws, cheaterSpouse);
        RegisterAdult(ws, paramour);
        RegisterAdult(ws, faithfulDating);

        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), cheaterSpouse, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), faithfulDating, RelationshipStatus::Dating, 1.0f, ActorId::Player(), meta);
        (void)ApplyRecordCheating(
            ws, cheaterSpouse, ActorId::Player(), paramour, true, AffairType::Lover, AffairStatus::Ongoing, AffairStage::Physical, 2.0f);

        const auto snap = ws.Snapshot();

        // Non-player thread with cheating potential catches cheaterSpouse for 0x5C4 mid-act faction
        const std::vector<ActorId> npcThread{ cheaterSpouse, paramour };
        const auto cheaterEval = EvaluateIntimateThreadParticipants(snap, npcThread, true);
        MARAS_CHECK(cheaterEval.playerIntimacyPartners.empty());
        MARAS_REQUIRE_EQ(cheaterEval.cheatersCaughtMidAct.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(cheaterEval.cheatersCaughtMidAct[0], cheaterSpouse);

        // Without cheating/open potential flag, mid-act cheater list stays empty
        const auto noFlagEval = EvaluateIntimateThreadParticipants(snap, npcThread, false);
        MARAS_CHECK(noFlagEval.cheatersCaughtMidAct.empty());

        // Player thread extracts tracked non-player participants (deduped) and skips untracked NPC
        const std::vector<ActorId> playerThread{
            ActorId::Player(), faithfulDating, faithfulDating, untrackedNpc
        };
        const auto playerEval = EvaluateIntimateThreadParticipants(snap, playerThread, false);
        MARAS_REQUIRE_EQ(playerEval.playerIntimacyPartners.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(playerEval.playerIntimacyPartners[0], faithfulDating);

        // Completion awards 8.0f foreplay or 15.0f sexual affection to deduplicated tracked partners
        const std::vector<ActorId> recorded{ faithfulDating, untrackedNpc, faithfulDating };
        const auto foreplay = EvaluateIntimateThreadCompletion(snap, recorded, false);
        MARAS_CHECK(std::fabs(foreplay.baseAffection - 8.0f) < 1e-4f);
        MARAS_REQUIRE_EQ(foreplay.eligiblePartners.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(foreplay.eligiblePartners[0], faithfulDating);

        const auto sexOutcome = EvaluateIntimateThreadCompletion(snap, recorded, true);
        MARAS_CHECK(std::fabs(sexOutcome.baseAffection - 15.0f) < 1e-4f);
        MARAS_REQUIRE_EQ(sexOutcome.eligiblePartners.size(), std::size_t{ 1 });
    }

    MARAS_TEST(DomainRelationships, DialogueAndActionRules_AliasHelpersAndTopicOutcomes) {
        using namespace MARAS::Domain::Relationships;
        using MARAS::Foundation::RelationshipStatus;

        MARAS_CHECK_EQ(ClassifyActorNameAlias("", "Dovah"), ActorNameAliasKind::NoneSentinel);
        MARAS_CHECK_EQ(ClassifyActorNameAlias("  None  ", "Dovah"), ActorNameAliasKind::NoneSentinel);
        MARAS_CHECK_EQ(ClassifyActorNameAlias("player", "Dovah"), ActorNameAliasKind::Player);
        MARAS_CHECK_EQ(ClassifyActorNameAlias("Dragonborn", "Dovah"), ActorNameAliasKind::Player);
        MARAS_CHECK_EQ(ClassifyActorNameAlias("the dragonborn", "Dovah"), ActorNameAliasKind::Player);
        MARAS_CHECK_EQ(ClassifyActorNameAlias("dovah", "Dovah"), ActorNameAliasKind::Player);
        MARAS_CHECK_EQ(ClassifyActorNameAlias("Lydia", "Dovah"), ActorNameAliasKind::NamedNpc);

        MARAS_CHECK_EQ(*MapBreakupTargetToRequiredCurrentStatus("ExDating"), RelationshipStatus::Dating);
        MARAS_CHECK_EQ(*MapBreakupTargetToRequiredCurrentStatus("jilted"), RelationshipStatus::Engaged);
        MARAS_CHECK_EQ(*MapBreakupTargetToRequiredCurrentStatus("exlover"), RelationshipStatus::Lover);
        MARAS_CHECK_EQ(*MapBreakupTargetToRequiredCurrentStatus("DIVORCED"), RelationshipStatus::Married);
        MARAS_CHECK(!MapBreakupTargetToRequiredCurrentStatus("married").has_value());

        MARAS_CHECK_EQ(
            BuildNpcProposalNarration("Sven", "Camilla", "engaged"),
            std::string("Sven proposes an engagement relationship to Camilla. Camilla must answer and accept or reject the proposal."));
        MARAS_CHECK_EQ(
            BuildNpcProposalNarration("Vilkas", "Aela", "dating"),
            std::string("Vilkas proposes a dating relationship to Aela. Aela must answer and accept or reject the proposal."));

        MARAS_CHECK_EQ(ParseDivorceResolutionQuestStage("reconcile"), 100);
        MARAS_CHECK_EQ(ParseDivorceResolutionQuestStage(" DIVORCE "), 200);
        MARAS_CHECK_EQ(ParseDivorceResolutionQuestStage("wait"), 0);

        const auto endBreakup = EvaluateDialogueTopicEndOutcome("maras_sex_walkin_cheating_sorry_no_persuade_failure");
        MARAS_CHECK(endBreakup.breakupWithSpeaker);
        MARAS_CHECK_EQ(endBreakup.papyrusSideEffect, DialogueEndSideEffect::None);

        const auto endJoin = EvaluateDialogueTopicEndOutcome("maras_player_caught_cheater_join__persuade_success");
        MARAS_CHECK(!endJoin.breakupWithSpeaker);
        MARAS_CHECK_EQ(endJoin.papyrusSideEffect, DialogueEndSideEffect::AddParticipantSpeakerPlayer);

        const auto endThread = EvaluateDialogueTopicEndOutcome("maras_no_ai_cheating_demand_giveup_stop");
        MARAS_CHECK(endThread.requiresCaughtFactionForSideEffect);
        MARAS_CHECK_EQ(endThread.papyrusSideEffect, DialogueEndSideEffect::EndCaughtCheaterThread);

        const auto candBegin = EvaluateDialogueTopicBeginOutcome("maras_enable_candidate", RelationshipStatus::Unknown);
        MARAS_CHECK(candBegin.registerCandidate);
        MARAS_CHECK_EQ(candBegin.PackPapyrusEffectCode(), 0);

        MARAS_CHECK_EQ(
            *EvaluateDialogueTopicBeginOutcome("maras_breakup", RelationshipStatus::Engaged).promoteSpeakerStatus,
            RelationshipStatus::Jilted);
        MARAS_CHECK_EQ(
            *EvaluateDialogueTopicBeginOutcome("maras_no_ai_cheating_breakup", RelationshipStatus::Married).promoteSpeakerStatus,
            RelationshipStatus::Divorced);
        MARAS_CHECK(!EvaluateDialogueTopicBeginOutcome("maras_breakup", RelationshipStatus::Candidate).promoteSpeakerStatus.has_value());

        const auto intimDemand = EvaluateDialogueTopicBeginOutcome("maras_no_ai_cheating_demand_intimidate_success", RelationshipStatus::Married);
        MARAS_CHECK(std::fabs(intimDemand.affectionDelta - (-20.0f)) < 1e-4f);
        MARAS_CHECK_EQ(intimDemand.cheatingTarget, DialogueCheatingTarget::SpeakerIsCheater);
        MARAS_CHECK_EQ(intimDemand.cheatingStatusOrResolution, std::string_view("confronted"));
        MARAS_CHECK_EQ(intimDemand.PackPapyrusEffectCode(), 200);

        const auto openAgree = EvaluateDialogueTopicBeginOutcome("maras_partner_suggest_open_agree", RelationshipStatus::Married);
        MARAS_CHECK(openAgree.clearPartnerIntent);
        MARAS_CHECK(openAgree.setOpenBeforeAffection);
        MARAS_CHECK(openAgree.setOpenRelationship == true);
        MARAS_CHECK(std::fabs(openAgree.affectionDelta - 10.0f) < 1e-4f);
        MARAS_CHECK_EQ(openAgree.PackPapyrusEffectCode(), 3);

        const auto closePersuade = EvaluateDialogueTopicBeginOutcome("maras_partner_suggest_close_refuse_persuade_success", RelationshipStatus::Married);
        MARAS_CHECK(closePersuade.clearPartnerIntent);
        MARAS_CHECK(!closePersuade.setOpenRelationship.has_value());
        MARAS_CHECK_EQ(closePersuade.PackPapyrusEffectCode(), 104);

        const auto walkinSorry = EvaluateDialogueTopicBeginOutcome("maras_sex_walkin_cheating_sorry_yes", RelationshipStatus::Married);
        MARAS_CHECK_EQ(walkinSorry.cheatingTarget, DialogueCheatingTarget::PlayerIsCheater);
        MARAS_CHECK_EQ(walkinSorry.cheatingStatusOrResolution, std::string_view("confronted"));
        MARAS_CHECK_EQ(walkinSorry.PackPapyrusEffectCode(), 7);

        const auto walkinContinue = EvaluateDialogueTopicBeginOutcome("maras_sex_walkin_cheating_continue", RelationshipStatus::Dating);
        MARAS_CHECK(walkinContinue.breakupWithSpeaker);
        MARAS_CHECK_EQ(walkinContinue.PackPapyrusEffectCode(), 1);

        const auto walkinJoinNo = EvaluateDialogueTopicBeginOutcome("maras_sex_walkin_cheating_join_no", RelationshipStatus::Married);
        MARAS_CHECK(std::fabs(walkinJoinNo.affectionDelta - (-20.0f)) < 1e-4f);
        MARAS_CHECK_EQ(walkinJoinNo.PackPapyrusEffectCode(), 1);

        const auto walkinJoinPersuadeFail =
            EvaluateDialogueTopicBeginOutcome("maras_sex_walkin_cheating_join_no_persuade_failure", RelationshipStatus::Married);
        MARAS_CHECK_EQ(walkinJoinPersuadeFail.PackPapyrusEffectCode(), 1);
        MARAS_CHECK(EvaluateDialogueTopicEndOutcome("maras_sex_walkin_cheating_join_no_persuade_failure").breakupWithSpeaker);

        MARAS_CHECK_EQ(
            EvaluateDialogueTopicBeginOutcome("maras_sex_walkin_cheating_sorry_no_persuade_failure", RelationshipStatus::Married)
                .PackPapyrusEffectCode(),
            1);
        MARAS_CHECK_EQ(
            EvaluateDialogueTopicBeginOutcome("maras_sex_walkin_cheating_sorry_didnt_forgave_persuade_failure", RelationshipStatus::Married)
                .PackPapyrusEffectCode(),
            1);

        const auto walkinJoinYes = EvaluateDialogueTopicBeginOutcome("maras_sex_walkin_cheating_join_yes", RelationshipStatus::Married);
        MARAS_CHECK_EQ(walkinJoinYes.PackPapyrusEffectCode(), 8);
        MARAS_CHECK_EQ(EvaluateDialogueTopicEndOutcome("maras_sex_walkin_cheating_join_yes").papyrusSideEffect, DialogueEndSideEffect::None);
        MARAS_CHECK_EQ(
            EvaluateDialogueTopicBeginOutcome("maras_sex_walkin_cheating_join_no_persuade_success", RelationshipStatus::Married)
                .PackPapyrusEffectCode(),
            108);
        MARAS_CHECK_EQ(
            EvaluateDialogueTopicBeginOutcome("maras_sex_walkin_or_join_yes", RelationshipStatus::Married)
                .PackPapyrusEffectCode(),
            9);
        MARAS_CHECK_EQ(
            EvaluateDialogueTopicBeginOutcome("maras_sex_walkin_or_join_no_persuade_success", RelationshipStatus::Married)
                .PackPapyrusEffectCode(),
            109);

        const auto walkinOrLater = EvaluateDialogueTopicBeginOutcome("maras_sex_walkin_or_later", RelationshipStatus::Married);
        MARAS_CHECK(!walkinOrLater.breakupWithSpeaker);
        MARAS_CHECK_EQ(walkinOrLater.PackPapyrusEffectCode(), 2);

        const auto quickSexEnd = EvaluateDialogueTopicEndOutcome("maras_no_ai_initiate_sex");
        MARAS_CHECK(!quickSexEnd.breakupWithSpeaker);
        MARAS_CHECK_EQ(quickSexEnd.papyrusSideEffect, DialogueEndSideEffect::SetupQuickSexScene);
        MARAS_CHECK_EQ(EvaluateDialogueTopicBeginOutcome("maras_no_ai_initiate_sex", RelationshipStatus::Dating).PackPapyrusEffectCode(), 0);
    }

    MARAS_TEST(DomainRelationships, PostAuditEdgeCasesAffectionDailyChancesSettlementAndIntimacy) {
        WorldState ws{};
        DefaultActorMetadataProvider meta{};
        const ActorId spouse{ 0x00019301u };
        const ActorId datingNpc{ 0x00019302u };
        const ActorId bioDad{ 0x00019303u };
        const ActorId paramour{ 0x00019304u };
        RegisterAdult(ws, spouse, Temperament::Humble);
        RegisterAdult(ws, datingNpc, Temperament::Independent);
        RegisterAdult(ws, bioDad, Temperament::Proud);
        RegisterAdult(ws, paramour, Temperament::Romantic);
        ws.settings.Write().enablePlayerPolygamy = true;

        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), spouse, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), datingNpc, RelationshipStatus::Dating, 1.0f, ActorId::Player(), meta);
        (void)ApplyRelationshipTransition(
            ws, ActorId::Player(), bioDad, RelationshipStatus::Lover, 1.0f, ActorId::Player(), meta);

        // 1. AffectionEventRules: NPC-NPC isolation, remaining paternity outcomes, confession & resolved outcomes
        {
            const auto snap = ws.Snapshot();
            MARAS_CHECK(PlanAffairConfessedAffection(snap, datingNpc, paramour).empty());
            MARAS_CHECK(PlanAffairExposedAffection(snap, datingNpc, paramour, bioDad).empty());

            const auto confessedByPlayer = PlanAffairConfessedAffection(snap, ActorId::Player(), spouse);
            MARAS_REQUIRE_EQ(confessedByPlayer.size(), 1u);
            MARAS_CHECK_EQ(confessedByPlayer[0].appliedDelta, -25);  // int(-30 * 0.85)

            const auto confessedToPlayer = PlanAffairConfessedAffection(snap, spouse, ActorId::Player());
            MARAS_REQUIRE_EQ(confessedToPlayer.size(), 1u);
            MARAS_CHECK_EQ(confessedToPlayer[0].appliedDelta, -17);  // int(-20 * 0.85)

            const auto caughtPlayer = PlanCheatingCaughtAffection(snap, ActorId::Player(), datingNpc);
            MARAS_REQUIRE_EQ(caughtPlayer.size(), 1u);
            MARAS_CHECK_EQ(caughtPlayer[0].appliedDelta, -24);  // int(-35 * 0.7)

            const auto resolvedBreakup = PlanAffairResolvedAffection(snap, ActorId::Player(), spouse, "breakup");
            MARAS_REQUIRE_EQ(resolvedBreakup.size(), 1u);
            MARAS_CHECK_EQ(resolvedBreakup[0].appliedDelta, -17);
            const auto resolvedConfront = PlanAffairResolvedAffection(snap, bioDad, ActorId::Player(), "confronted");
            MARAS_REQUIRE_EQ(resolvedConfront.size(), 1u);
            MARAS_CHECK_EQ(resolvedConfront[0].appliedDelta, 12);  // int(10 * 1.2)
            MARAS_CHECK(PlanAffairResolvedAffection(snap, ActorId::Player(), spouse, "unknown").empty());

            MARAS_CHECK_EQ(PlanChildBirthAffection(snap, spouse, 1)[0].appliedDelta, 25);
            MARAS_CHECK_EQ(PlanChildBirthAffection(snap, spouse, 3)[0].appliedDelta, 45);

            ChildRecord c{};
            const ChildId cid{ 0x00019350u };
            c.childId = cid;
            c.stage = ChildStage::Child;
            c.bioMother = spouse;
            c.bioFather = bioDad;
            c.presumedFather = ActorId::Player();
            c.paternitySecret.isSecret = true;
            c.paternitySecret.isSecretForPartner = true;
            ws.lineage.Write().UpsertChild(c);
            const auto lSnap = ws.Snapshot();

            MARAS_CHECK(PlanPaternitySecretAffection(lSnap, cid, "none").empty());
            MARAS_CHECK(PlanPaternitySecretAffection(lSnap, cid, "mother_confessed_bio").empty());
            MARAS_CHECK(PlanPaternitySecretAffection(lSnap, cid, "bio_father_learnt").empty());
            MARAS_CHECK_EQ(PlanPaternitySecretAffection(lSnap, cid, "mother_confessed_presumed")[0].appliedDelta, -25);
            MARAS_CHECK_EQ(PlanPaternitySecretAffection(lSnap, cid, "mother_confessed_presumed_unannounced")[0].appliedDelta, -25);
            MARAS_CHECK_EQ(PlanPaternitySecretAffection(lSnap, cid, "presumed_father_learnt")[0].appliedDelta, -34);
            MARAS_CHECK_EQ(PlanPaternitySecretAffection(lSnap, cid, "mother_confessed_both")[0].appliedDelta, -25);
            MARAS_CHECK_EQ(PlanPaternitySecretAffection(lSnap, cid, "unexpected_outcome")[0].appliedDelta, -29);  // int(-35 * 0.85)

            // bioFather == Player receiving bio revelation
            ChildRecord pBioChild{};
            const ChildId pBioCid{ 0x00019351u };
            pBioChild.childId = pBioCid;
            pBioChild.stage = ChildStage::Unborn;
            pBioChild.bioMother = spouse;
            pBioChild.bioFather = ActorId::Player();
            pBioChild.presumedFather = paramour;
            pBioChild.paternitySecret.isPregnancySecretForPartner = false;
            ws.lineage.Write().UpsertChild(pBioChild);
            const auto bioLearnt = PlanPaternitySecretAffection(ws.Snapshot(), pBioCid, "bio_father_learnt");
            MARAS_REQUIRE_EQ(bioLearnt.size(), 1u);
            MARAS_CHECK_EQ(bioLearnt[0].appliedDelta, 15);
            MARAS_CHECK_EQ(
                PlanPaternitySecretAffection(ws.Snapshot(), pBioCid, "mother_confessed_both")[0].appliedDelta,
                15);

            // mother_shared_pregnancy_presumed when pregnancy is not hidden for partner
            MARAS_CHECK_EQ(
                PlanPaternitySecretAffection(ws.Snapshot(), cid, "pregnancy_visible_presumed")[0].appliedDelta,
                20);
        }

        // 2. ApplyDailyAffections 50-baseline for uninitialized actor & non-married spouse flag
        {
            WorldState dailyWs{};
            const ActorId baselineDating{ 0x00019310u };
            RegisterAdult(dailyWs, baselineDating, Temperament::Humble);
            (void)dailyWs.TransitionRelationship(
                ActorId::Player(), baselineDating, RelationshipStatus::Dating, 1.0f, ActorId::Player(), meta);
            MARAS_CHECK(!dailyWs.affection->HasPermanent(baselineDating));
            dailyWs.affection.Write().SetDailyAccumulation(baselineDating, "talk", 4.0f);
            const auto changes = ApplyDailyAffections(dailyWs, meta);
            MARAS_REQUIRE_EQ(changes.size(), std::size_t{ 1 });
            MARAS_CHECK_EQ(changes[0].oldScore, 50);
            MARAS_CHECK_EQ(changes[0].newScore, 54);
            MARAS_CHECK(!changes[0].marriedSpouseChanged);
            MARAS_CHECK(dailyWs.affection->AllDaily().empty());
        }

        // 3. ComputeNoAiDialogueChances playerHasClosedMainPair & negative raw clamping
        {
            auto approx = [](float a, float b) { return std::fabs(a - b) < 1e-4f; };
            const auto playerClosed = ComputeNoAiDialogueChances(
                0.5f, false, RelationshipStatus::Candidate, false, true);
            MARAS_CHECK(approx(playerClosed.marriageChance, 30.0f));
            const auto clampedZero = ComputeNoAiDialogueChances(
                -0.5f, false, RelationshipStatus::Divorced, false, false);
            MARAS_CHECK(approx(clampedZero.datingChance, 0.0f));
            MARAS_CHECK(approx(clampedZero.marriageChance, 0.0f));
        }

        // 4. ComputeSpouseIncomeShare & ComputeDivorceSettlement exact boundaries
        {
            const auto firstShare = ComputeSpouseIncomeShare(5.0f, -1.0f);
            MARAS_CHECK(firstShare.awarded);
            MARAS_CHECK_EQ(firstShare.goldAmount, 100);
            const auto tooSoon = ComputeSpouseIncomeShare(5.99f, 5.0f);
            MARAS_CHECK(!tooSoon.awarded);

            const auto exactPay = ComputeDivorceSettlement(20.0f, -1.0f, 142, 0, 0, 0, 0);
            MARAS_CHECK_EQ(exactPay.totalFee, 142);
            MARAS_CHECK(exactPay.canPayDirectly);
            const auto oneShort = ComputeDivorceSettlement(20.0f, -1.0f, 141, 0, 0, 0, 0);
            MARAS_CHECK_EQ(oneShort.totalFee, 142);
            MARAS_CHECK(!oneShort.canPayDirectly);
            const auto negativeInputs = ComputeDivorceSettlement(20.0f, -1.0f, -500, -2, -1, -3, -4);
            MARAS_CHECK_EQ(negativeInputs.totalFee, 100);
            MARAS_CHECK(!negativeInputs.canPayDirectly);
        }

        // 5. ApplyRelationshipTransition duplicate / high-score preservation / open-rel immunity / dialogue end rule
        {
            const auto dupOut = ApplyRelationshipTransition(
                ws, ActorId::Player(), spouse, RelationshipStatus::Married, 2.0f, ActorId::Player(), meta);
            MARAS_CHECK(dupOut.skippedDuplicate);

            const auto blockedMainToLover = ApplyRelationshipTransition(
                ws, ActorId::Player(), datingNpc, RelationshipStatus::Lover, 2.0f, ActorId::Player(), meta);
            MARAS_CHECK(!blockedMainToLover.allowed);

            ws.affection.Write().SetPermanent(datingNpc, 92);
            const auto engagedKeep = ApplyRelationshipTransition(
                ws, ActorId::Player(), datingNpc, RelationshipStatus::Engaged, 2.0f, ActorId::Player(), meta);
            MARAS_CHECK(engagedKeep.allowed);
            MARAS_CHECK_EQ(ws.affection->GetPermanent(datingNpc), 100);

            const ActorId highScoreDating{ 0x00019306u };
            RegisterAdult(ws, highScoreDating, Temperament::Humble);
            ws.affection.Write().SetPermanent(highScoreDating, 92);
            const auto datingKeep = ApplyRelationshipTransition(
                ws, ActorId::Player(), highScoreDating, RelationshipStatus::Dating, 2.0f, ActorId::Player(), meta);
            MARAS_CHECK(datingKeep.allowed);
            MARAS_CHECK_EQ(ws.affection->GetPermanent(highScoreDating), 92);

            const ActorId highScoreLover{ 0x00019305u };
            RegisterAdult(ws, highScoreLover, Temperament::Humble);
            ws.affection.Write().SetPermanent(highScoreLover, 92);
            const auto loverKeep = ApplyRelationshipTransition(
                ws, ActorId::Player(), highScoreLover, RelationshipStatus::Lover, 2.0f, ActorId::Player(), meta);
            MARAS_CHECK(loverKeep.allowed);
            MARAS_CHECK_EQ(ws.affection->GetPermanent(highScoreLover), 92);

            // Open married spouse with side Lover is immune from mid-act cheater detection
            (void)ws.SetPairOpen(ActorId::Player(), spouse, true, 3.0f);
            (void)ws.TransitionRelationship(spouse, paramour, RelationshipStatus::Lover, 3.0f, spouse, meta);
            const std::vector<ActorId> openParticipants{ spouse, paramour };
            const auto openEval = EvaluateIntimateThreadParticipants(ws.Snapshot(), openParticipants, true);
            MARAS_CHECK(openEval.cheatersCaughtMidAct.empty());

            // Divorced sets permanent affection to 0, applies breakup cooldown, and triggers buff sync
            const auto divOut = ApplyRelationshipTransition(
                ws, ActorId::Player(), spouse, RelationshipStatus::Divorced, 4.0f, ActorId::Player(), meta);
            MARAS_CHECK(divOut.allowed);
            MARAS_CHECK(divOut.appliedBreakupCooldown);
            MARAS_CHECK(divOut.reconcilePlayerBuffs);
            MARAS_CHECK_EQ(ws.affection->GetPermanent(spouse), 0);

            const auto didntForgive = EvaluateDialogueTopicEndOutcome(
                "maras_sex_walkin_cheating_sorry_didnt_forgave_persuade_failure");
            MARAS_CHECK(didntForgive.breakupWithSpeaker);
        }
    }

    MARAS_TEST(DomainRelationships, PlayerFamilyBlockedFromCandidateDialogueGiftsAndIntimacy) {
        WorldState ws{};
        StubMetadataProvider meta{};
        const ChildId adultChildId{ 0xFF000701u };
        const ActorId adultChild = adultChildId.AsActorId();
        const ActorId vanillaRelative{ 0x00019401u };
        const ActorId nonRelative{ 0x00019402u };

        RegisterAdult(ws, adultChild);
        RegisterAdult(ws, vanillaRelative);
        RegisterAdult(ws, nonRelative);

        ChildRecord rec{};
        rec.childId = adultChildId;
        rec.stage = ChildStage::Adult;
        rec.bioMother = ActorId::Player();
        ws.lineage.Write().UpsertChild(rec);

        const auto snap0 = ws.Snapshot();
        std::string reason;
        MARAS_CHECK(!CanFormRelationship(snap0, meta, ActorId::Player(), adultChild, RelationshipStatus::Candidate, {}, &reason));
        RelationshipCheckContext engCtx{};
        engCtx.areEngineFamily = true;
        MARAS_CHECK(!CanFormRelationship(snap0, meta, ActorId::Player(), vanillaRelative, RelationshipStatus::Candidate, engCtx, &reason));

        // Demoting a pre-existing active edge to Candidate stays permitted
        (void)ws.TransitionRelationship(ActorId::Player(), adultChild, RelationshipStatus::Dating, 1.0f, ActorId::Player(), meta);
        MARAS_CHECK(CanFormRelationship(ws.Snapshot(), meta, ActorId::Player(), adultChild, RelationshipStatus::Candidate, {}, &reason));

        // No-AI chances zeroed for family even when alwaysSuccessMarriage is true
        const auto zeroChances = ComputeNoAiDialogueChances(0.9f, true, RelationshipStatus::Candidate, false, false, true);
        MARAS_CHECK(zeroChances.datingChance == 0.0f && zeroChances.loverChance == 0.0f && zeroChances.marriageChance == 0.0f);

        // Dialogue begin/end outcomes block romance/sex/join while preserving breakup
        MARAS_CHECK(!EvaluateDialogueTopicBeginOutcome("maras_enable_candidate", RelationshipStatus::Unknown, true).registerCandidate);
        MARAS_CHECK_EQ(EvaluateDialogueTopicEndOutcome("maras_no_ai_initiate_sex", true).papyrusSideEffect, DialogueEndSideEffect::None);
        MARAS_CHECK(!EvaluateDialogueTopicBeginOutcome("maras_no_ai_dating", RelationshipStatus::Candidate, true).promoteSpeakerStatus.has_value());
        MARAS_CHECK(!EvaluateDialogueTopicBeginOutcome("maras_no_ai_lover", RelationshipStatus::Candidate, true).promoteSpeakerStatus.has_value());
        MARAS_CHECK(!EvaluateDialogueTopicBeginOutcome("maras_no_ai_engagement", RelationshipStatus::Candidate, true).promoteSpeakerStatus.has_value());
        MARAS_CHECK_EQ(EvaluateDialogueTopicBeginOutcome("maras_sex_walkin_cheating_join_yes", RelationshipStatus::Married, true).PackPapyrusEffectCode(), 0);
        MARAS_CHECK_EQ(EvaluateDialogueTopicBeginOutcome("maras_sex_walkin_or_join_yes", RelationshipStatus::Married, true).PackPapyrusEffectCode(), 0);
        MARAS_CHECK_EQ(*EvaluateDialogueTopicBeginOutcome("maras_breakup", RelationshipStatus::Dating, true).promoteSpeakerStatus, RelationshipStatus::ExDating);

        // Tracked player status, gifts, and intimate thread evaluation exclude MARAS & engine family
        const auto snap1 = ws.Snapshot();
        MARAS_CHECK(!HasTrackedPlayerStatus(snap1, adultChild, &meta, false));
        MARAS_CHECK(!HasTrackedPlayerStatus(snap1, vanillaRelative, &meta, true));
        MARAS_CHECK(HasTrackedPlayerStatus(snap1, nonRelative, &meta, false));

        const std::vector<GiftedItemEntry> giftItems{ { "Ring", 1, 100 } };
        MARAS_CHECK(!EvaluateGiftSession(snap1, adultChild, "Player", "Child", giftItems, &meta, false).valid);
        MARAS_CHECK(!EvaluateGiftSession(snap1, vanillaRelative, "Player", "Kin", giftItems, &meta, true).valid);

        const std::vector<ActorId> participants{ ActorId::Player(), adultChild, vanillaRelative, nonRelative };
        const std::vector<ActorId> engineFam{ vanillaRelative };
        const auto threadEval = EvaluateIntimateThreadParticipants(snap1, participants, false, engineFam, &meta);
        MARAS_REQUIRE_EQ(threadEval.playerIntimacyPartners.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(threadEval.playerIntimacyPartners[0], nonRelative);

        const auto endEval = EvaluateIntimateThreadCompletion(snap1, participants, true, engineFam, &meta);
        MARAS_REQUIRE_EQ(endEval.eligiblePartners.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(endEval.eligiblePartners[0], nonRelative);
    }

    MARAS_TEST(DomainRelationships, DemoteToCandidateClearsOpenWithoutBreakingSideLovers) {
        WorldState ws{};
        StubMetadataProvider meta{};
        const ActorId a{ 0x00019501u };
        const ActorId b{ 0x00019502u };
        const ActorId loverA{ 0x00019503u };
        const ActorId loverB{ 0x00019504u };
        for (const ActorId id : { a, b, loverA, loverB }) {
            RegisterAdult(ws, id);
        }

        (void)ApplyRelationshipTransition(ws, a, b, RelationshipStatus::Married, 1.0f, a, meta);
        const auto opened = ApplySetPairOpen(ws, a, b, true, 2.0f);
        MARAS_CHECK(opened.changed && !opened.wasOpen);
        // No-op re-open preserves wasOpen == true and changed == false
        const auto noopOpen = ApplySetPairOpen(ws, a, b, true, 2.5f);
        MARAS_CHECK(noopOpen.wasOpen);
        MARAS_CHECK(!noopOpen.changed);

        (void)ApplyRelationshipTransition(ws, a, loverA, RelationshipStatus::Lover, 3.0f, a, meta);
        (void)ApplyRelationshipTransition(ws, b, loverB, RelationshipStatus::Lover, 3.0f, b, meta);

        // Demoting open main pair (a, b) to Candidate resets isOpen=false WITHOUT breaking (a, loverA) or (b, loverB)
        const auto demoted = ApplyRelationshipTransition(ws, a, b, RelationshipStatus::Candidate, 4.0f, a, meta);
        MARAS_REQUIRE(demoted.allowed);
        MARAS_CHECK(demoted.resetOpenOnBreakup);
        MARAS_CHECK(!ws.relationships.Read().IsPairOpen(a, b));
        MARAS_CHECK_EQ(ws.relationships.Read().GetStatus(a, loverA), RelationshipStatus::Lover);
        MARAS_CHECK_EQ(ws.relationships.Read().GetStatus(b, loverB), RelationshipStatus::Lover);
    }

    MARAS_TEST(DomainRelationships, AffairStageWildcardClampAndConfessIntentUpgrade) {
        WorldState ws{};
        StubMetadataProvider meta{};
        const ActorId spouse{ 0x00019601u };
        const ActorId npcVictim{ 0x00019602u };
        const ActorId paramour{ 0x00019603u };
        for (const ActorId id : { spouse, npcVictim, paramour }) {
            RegisterAdult(ws, id);
        }

        // Player-victim Talking affair with ConfessTalking intent -> wildcard SetAffairStage(Physical) upgrades intent
        (void)ApplyRecordCheating(
            ws, spouse, ActorId::Player(), paramour, true,
            AffairType::Lover, AffairStatus::Ongoing, AffairStage::Talking, 1.0f);
        ws.relationships.Write().SetPendingIntent(spouse, PendingPartnerIntentRecord{
            .type = PartnerIntentType::ConfessTalking,
            .createdGameDay = 1.5f,
            .relatedLover = paramour,
        });
        MARAS_CHECK_EQ(GetEffectiveAffairStage(ws.Snapshot(), spouse, ActorId::Player(), ActorId{}), AffairStage::Talking);

        const auto stageOut = ApplySetAffairStage(ws, spouse, ActorId::Player(), ActorId{}, AffairStage::Physical, 2.0f);
        MARAS_CHECK(stageOut.updated);
        MARAS_CHECK(stageOut.intentUpgraded);
        MARAS_CHECK_EQ(stageOut.upgradedLover, paramour);
        MARAS_CHECK_EQ(GetEffectiveAffairStage(ws.Snapshot(), spouse, ActorId::Player(), paramour), AffairStage::Physical);
        MARAS_CHECK_EQ(ws.relationships.Read().GetPendingIntent(spouse).type, PartnerIntentType::ConfessPhysical);

        // Non-player victim always clamps stage to Physical
        (void)ApplyRecordCheating(
            ws, spouse, npcVictim, paramour, true,
            AffairType::Lover, AffairStatus::Ongoing, AffairStage::Talking, 3.0f);
        const auto npcOut = ApplySetAffairStage(ws, spouse, npcVictim, paramour, AffairStage::Talking, 4.0f);
        MARAS_CHECK(npcOut.updated);
        MARAS_CHECK_EQ(npcOut.appliedStage, AffairStage::Physical);
        MARAS_CHECK_EQ(GetEffectiveAffairStage(ws.Snapshot(), spouse, npcVictim, paramour), AffairStage::Physical);
    }

    MARAS_TEST(DomainRelationships, AwwwRules_ParsingAndRefusalPolicy) {
        const auto touchEv = ParseAwwwTouchStartedArgs(
            "v=1;touch=French;rel=spouse;lover=1;held=1;sit=0;futureKey=abc", 2.0f);
        MARAS_CHECK_EQ(touchEv.touch, std::string("french"));
        MARAS_CHECK_EQ(touchEv.rel, std::string("spouse"));
        MARAS_CHECK_EQ(touchEv.lover, true);
        MARAS_CHECK_EQ(touchEv.held, true);
        MARAS_CHECK_EQ(touchEv.sit, false);
        MARAS_CHECK_EQ(touchEv.countThisScene, 2);
        MARAS_CHECK(IsAwwwRomanticTouch(touchEv.touch));
        MARAS_CHECK(IsAwwwRomanticTouch("kiss"));
        MARAS_CHECK(IsAwwwRomanticTouch("peck"));
        MARAS_CHECK(IsAwwwRomanticTouch("lap"));
        MARAS_CHECK(!IsAwwwRomanticTouch("hug"));
        MARAS_CHECK(!IsAwwwRomanticTouch("pat"));

        const auto endEv = ParseAwwwSceneEndedArgs(
            "v=1;end=left;mood=happy;rel=wife;gentle=4;rough=;kisses=2;french=1;pecks=1;chin=1;lap=0;asleep=0;extra=9",
            12.5f);
        MARAS_CHECK_EQ(endEv.endReason, std::string("left"));
        MARAS_CHECK_EQ(endEv.gentle, 4);
        MARAS_CHECK_EQ(endEv.rough, 0);
        MARAS_CHECK_EQ(endEv.kisses, 2);
        MARAS_CHECK_EQ(endEv.french, 1);
        MARAS_CHECK_EQ(endEv.pecks, 1);
        MARAS_CHECK_EQ(endEv.chin, 1);
        MARAS_CHECK_EQ(endEv.asleep, false);
        MARAS_CHECK(std::fabs(endEv.secondsTouched - 12.5f) < 1e-4f);

        WorldState ws{};
        const ActorId partner{ 0x00019701u };
        const ActorId exPartner{ 0x00019702u };
        const ChildId playerChild{ 0xFF000901u };
        RegisterAdult(ws, partner);
        RegisterAdult(ws, exPartner);
        ws.relationships.Write().GetOrCreateEdge(partner, ActorId::Player()).status = RelationshipStatus::Married;
        ws.relationships.Write().GetOrCreateEdge(exPartner, ActorId::Player()).status = RelationshipStatus::Divorced;
        ws.affection.Write().SetPermanent(exPartner, 5);
        ChildRecord ch{};
        ch.childId = playerChild;
        ch.guardians.Assign(ActorId::Player(), partner);
        ch.stage = ChildStage::Adult;
        ws.lineage.Write().UpsertChild(ch);

        // Default affection (50 = content) -> None
        MARAS_CHECK_EQ(ComputeAwwwRefusalPlan(ws.Snapshot(), partner).mode, AwwwRefusalMode::None);

        // Troubled (25-49) -> kisses + lap
        ws.affection.Write().SetPermanent(partner, 35);
        const auto troubledPlan = ComputeAwwwRefusalPlan(ws.Snapshot(), partner);
        MARAS_CHECK_EQ(troubledPlan.mode, AwwwRefusalMode::Troubled);
        MARAS_CHECK_EQ(troubledPlan.refuseWhat, std::string_view("kisses lap"));
        MARAS_CHECK_EQ(troubledPlan.reasonLocKey, std::string_view("hud.awww_refuse_troubled"));

        // Estranged (<25) -> kisses + actions
        ws.affection.Write().SetPermanent(partner, 15);
        const auto estrangedPlan = ComputeAwwwRefusalPlan(ws.Snapshot(), partner);
        MARAS_CHECK_EQ(estrangedPlan.mode, AwwwRefusalMode::Estranged);
        MARAS_CHECK_EQ(estrangedPlan.refuseWhat, std::string_view("kisses actions"));
        MARAS_CHECK_EQ(estrangedPlan.reasonLocKey, std::string_view("hud.awww_refuse_estranged"));

        // Recovered to Content (>=50) -> None
        ws.affection.Write().SetPermanent(partner, 55);
        MARAS_CHECK_EQ(ComputeAwwwRefusalPlan(ws.Snapshot(), partner).mode, AwwwRefusalMode::None);

        // Ex-partner does not need Refuse override (uses AwwwRelationship rank 0 stranger)
        MARAS_CHECK_EQ(ComputeAwwwRefusalPlan(ws.Snapshot(), exPartner).mode, AwwwRefusalMode::None);

        // Blocked player family (MARAS lineage or vanilla engine family) -> kisses + lap
        const auto childPlan = ComputeAwwwRefusalPlan(ws.Snapshot(), playerChild.AsActorId());
        MARAS_CHECK_EQ(childPlan.mode, AwwwRefusalMode::BlockedFamily);
        MARAS_CHECK_EQ(childPlan.refuseWhat, std::string_view("kisses lap"));
        const auto engFamPlan = ComputeAwwwRefusalPlan(ws.Snapshot(), partner, /*isEngineFamilyWithPlayer=*/true);
        MARAS_CHECK_EQ(engFamPlan.mode, AwwwRefusalMode::BlockedFamily);
    }

    MARAS_TEST(DomainRelationships, AwwwRules_SceneEndedAffectionAndRomanticTouchCheating) {
        WorldState ws{};
        const ActorId spouse{ 0x00019801u };
        const ActorId openSpouse{ 0x00019802u };
        const ActorId otherNpc{ 0x00019803u };
        const ActorId npcHusband{ 0x00019804u };
        const ActorId divorcedEx{ 0x00019805u };
        for (const ActorId id : { spouse, openSpouse, otherNpc, npcHusband, divorcedEx }) {
            RegisterAdult(ws, id);
        }

        ws.settings.Write().enablePlayerPolygamy = false;
        ws.relationships.Write().GetOrCreateEdge(spouse, ActorId::Player()).status = RelationshipStatus::Married;
        auto& openEdge = ws.relationships.Write().GetOrCreateEdge(openSpouse, ActorId::Player());
        openEdge.status = RelationshipStatus::Dating;
        openEdge.isOpen = true;
        ws.relationships.Write().GetOrCreateEdge(otherNpc, npcHusband).status = RelationshipStatus::Married;
        ws.relationships.Write().GetOrCreateEdge(divorcedEx, ActorId::Player()).status = RelationshipStatus::Divorced;

        const auto snap = ws.Snapshot();

        // Heavy kissing/gentle scene clamps to +6.0f max base
        const auto lushEv = ParseAwwwSceneEndedArgs("v=1;end=left;gentle=6;kisses=3;french=2;lap=1;asleep=0", 20.0f);
        const auto lushOut = EvaluateAwwwSceneEndedAffection(snap, spouse, lushEv);
        MARAS_CHECK(lushOut.shouldApply && !lushOut.isNegative);
        MARAS_CHECK(std::fabs(lushOut.baseAffection - 6.0f) < 1e-4f);

        // Passive hug/sit >=3s awards +1.0f; quick cancel <3s awards nothing
        MARAS_CHECK(std::fabs(
            EvaluateAwwwSceneEndedAffection(snap, spouse, ParseAwwwSceneEndedArgs("v=1;end=left;asleep=0", 4.0f))
                .baseAffection - 1.0f) < 1e-4f);
        MARAS_CHECK(!EvaluateAwwwSceneEndedAffection(snap, spouse, ParseAwwwSceneEndedArgs("v=1;end=left;asleep=0", 1.0f))
                         .shouldApply);

        // Asleep skips positive gain, but waking into fight still penalizes
        MARAS_CHECK(!EvaluateAwwwSceneEndedAffection(snap, spouse, ParseAwwwSceneEndedArgs("v=1;end=left;kisses=2;asleep=1", 8.0f))
                         .shouldApply);
        const auto fightOut = EvaluateAwwwSceneEndedAffection(snap, spouse, ParseAwwwSceneEndedArgs("v=1;end=fight;asleep=1", 2.0f));
        MARAS_CHECK(fightOut.shouldApply && fightOut.isNegative);
        MARAS_CHECK(std::fabs(fightOut.baseAffection - (-5.0f)) < 1e-4f);

        // Predominantly rough scene penalizes; ex-partners & family are ineligible
        const auto roughOut = EvaluateAwwwSceneEndedAffection(snap, spouse, ParseAwwwSceneEndedArgs("v=1;end=enough;gentle=1;rough=3;asleep=0", 5.0f));
        MARAS_CHECK(roughOut.shouldApply && roughOut.isNegative);
        MARAS_CHECK(std::fabs(roughOut.baseAffection - (-2.0f)) < 1e-4f);
        MARAS_CHECK(!EvaluateAwwwSceneEndedAffection(snap, divorcedEx, lushEv).shouldApply);
        MARAS_CHECK(!EvaluateAwwwSceneEndedAffection(snap, spouse, lushEv, /*isEngineFamilyWithPlayer=*/true).shouldApply);

        // Kissing otherNpc in monogamy flags BOTH Player's closed spouse AND otherNpc's closed npcHusband (not openSpouse)
        const auto monogamyCands = EvaluateAwwwRomanticTouchCheating(snap, otherNpc, "kiss");
        MARAS_REQUIRE_EQ(monogamyCands.size(), std::size_t{ 2 });
        MARAS_CHECK_EQ(monogamyCands[0].cheaterId, ActorId::Player());
        MARAS_CHECK_EQ(monogamyCands[0].victimId, spouse);
        MARAS_CHECK_EQ(monogamyCands[0].affairPartnerId, otherNpc);
        MARAS_CHECK_EQ(monogamyCands[1].cheaterId, otherNpc);
        MARAS_CHECK_EQ(monogamyCands[1].victimId, npcHusband);
        MARAS_CHECK_EQ(monogamyCands[1].affairPartnerId, ActorId::Player());

        // Non-romantic touch ("hug") produces no cheating candidates
        MARAS_CHECK(EvaluateAwwwRomanticTouchCheating(snap, otherNpc, "hug").empty());

        // Enabling player polygamy exempts Player's spouse while still catching otherNpc cheating on npcHusband
        ws.settings.Write().enablePlayerPolygamy = true;
        const auto polyCands = EvaluateAwwwRomanticTouchCheating(ws.Snapshot(), otherNpc, "lap");
        MARAS_REQUIRE_EQ(polyCands.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(polyCands[0].cheaterId, otherNpc);
        MARAS_CHECK_EQ(polyCands[0].victimId, npcHusband);
    }

    MARAS_TEST(DomainRelationships, NpcCompatibilityRules_LayeredPrecedenceProposalBlockAndRetroSync) {
        // 1. Auto custom voice (OFF by default) & dialogue expansion (ON by default) obey global defaults, patches & user overrides
        NpcCompatibilityInputs in{};
        in.detectedCustomVoice = true;
        auto eff = ResolveEffectiveNpcCompatibility(in);
        MARAS_CHECK(!eff.useNpcVoiceInMisc.effective);
        MARAS_CHECK_EQ(eff.useNpcVoiceInMisc.source, CompatibilityFlagSource::None);

        in.patchUseNpcVoiceInMisc = true;
        eff = ResolveEffectiveNpcCompatibility(in);
        MARAS_CHECK(eff.useNpcVoiceInMisc.effective);
        MARAS_CHECK_EQ(eff.useNpcVoiceInMisc.source, CompatibilityFlagSource::Patch);

        in.patchUseNpcVoiceInMisc.reset();
        in.autoCustomVoiceGreetings = true;
        eff = ResolveEffectiveNpcCompatibility(in);
        MARAS_CHECK(eff.useNpcVoiceInMisc.effective);
        MARAS_CHECK_EQ(eff.useNpcVoiceInMisc.source, CompatibilityFlagSource::AutoCustomVoice);

        in.autoCustomVoiceGreetings = false;
        in.detectedDialogueExpansion = true;
        eff = ResolveEffectiveNpcCompatibility(in);
        MARAS_CHECK(eff.useNpcVoiceInMisc.effective);
        MARAS_CHECK_EQ(eff.useNpcVoiceInMisc.source, CompatibilityFlagSource::AutoDialogueExpansion);

        in.userUseNpcVoiceInMisc = TriStateOverride::ForceOff;
        eff = ResolveEffectiveNpcCompatibility(in);
        MARAS_CHECK(!eff.useNpcVoiceInMisc.effective);
        MARAS_CHECK_EQ(eff.useNpcVoiceInMisc.source, CompatibilityFlagSource::UserOverride);

        // 2. Patch ignoreProposal activates before marriage, releases & hides after player marriage lifecycle
        NpcCompatibilityInputs propIn{};
        propIn.patchIgnoreProposal = true;
        auto beforeMarry = ResolveEffectiveNpcCompatibility(propIn);
        MARAS_CHECK(beforeMarry.ignoreProposal.effective);
        MARAS_CHECK(!beforeMarry.ignoreProposalHiddenByMarriage);
        MARAS_CHECK_EQ(beforeMarry.ignoreProposal.source, CompatibilityFlagSource::Patch);

        propIn.hasReachedPlayerMarriageLifecycle = true;
        propIn.userIgnoreProposal = TriStateOverride::ForceOn;  // Marriage lifecycle still releases & hides
        auto afterMarry = ResolveEffectiveNpcCompatibility(propIn);
        MARAS_CHECK(!afterMarry.ignoreProposal.effective);
        MARAS_CHECK(afterMarry.ignoreProposalHiddenByMarriage);
        MARAS_CHECK_EQ(afterMarry.ignoreProposal.source, CompatibilityFlagSource::ReleasedAfterMarriage);

        // 3. CanFormRelationship: ignoreMarasProposal blocks Engaged with Player, allows Dating/Lover/Married
        WorldState ws{};
        StubMetadataProvider meta{};
        const ActorId serana{ 0x0002B740u };
        RegisterAdult(ws, serana);
        RelationshipCheckContext blockedCtx{};
        blockedCtx.ignoreMarasProposalB = true;
        std::string reason;
        MARAS_CHECK(CanFormRelationship(ws.Snapshot(), meta, ActorId::Player(), serana, RelationshipStatus::Dating, blockedCtx));
        MARAS_CHECK(CanFormRelationship(ws.Snapshot(), meta, ActorId::Player(), serana, RelationshipStatus::Lover, blockedCtx));
        MARAS_CHECK(CanFormRelationship(ws.Snapshot(), meta, ActorId::Player(), serana, RelationshipStatus::Married, blockedCtx));
        MARAS_CHECK(!CanFormRelationship(ws.Snapshot(), meta, ActorId::Player(), serana, RelationshipStatus::Engaged, blockedCtx, &reason));
        MARAS_CHECK(!reason.empty());

        // 4. Retroactive marriage sync: allowed before marriage, blocked after Married or Divorced (even if later Dating)
        MARAS_CHECK(CanRetroactivelySyncQuestMarriage(ws.Snapshot(), serana));
        MARAS_CHECK(!HasReachedPlayerMarriageLifecycle(ws.Snapshot(), serana));
        (void)ApplyRelationshipTransition(ws, ActorId::Player(), serana, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        MARAS_CHECK(!CanRetroactivelySyncQuestMarriage(ws.Snapshot(), serana));
        MARAS_CHECK(HasReachedPlayerMarriageLifecycle(ws.Snapshot(), serana));
        (void)ApplyRelationshipTransition(ws, ActorId::Player(), serana, RelationshipStatus::Divorced, 2.0f, ActorId::Player(), meta);
        MARAS_CHECK(!CanRetroactivelySyncQuestMarriage(ws.Snapshot(), serana));
        MARAS_CHECK(HasReachedPlayerMarriageLifecycle(ws.Snapshot(), serana));
        (void)ApplyRelationshipTransition(ws, ActorId::Player(), serana, RelationshipStatus::Dating, 3.0f, ActorId::Player(), meta);
        MARAS_CHECK(!CanRetroactivelySyncQuestMarriage(ws.Snapshot(), serana));
        MARAS_CHECK(HasReachedPlayerMarriageLifecycle(ws.Snapshot(), serana));
    }

    MARAS_TEST(DomainRelationships, GraduatedAdultChildIsNotMinorChild) {
        WorldState ws{};
        StubMetadataProvider meta{};
        const ActorId mother{ 0x0001A675u };
        const ActorId unrelatedNpc{ 0x0001A699u };
        const ActorId youngChild{ 0x0001A676u };
        const ActorId synthGraduated{ 0xFF700001u };
        const ActorId grownStepchild{ 0xFF000C7Du };
        const ActorId grownNpcChild{ 0xFF000C7Eu };
        const ActorId unknownNpc{ 0x00099999u };

        RegisterAdult(ws, mother);
        RegisterAdult(ws, unrelatedNpc);
        RegisterAdult(ws, grownStepchild);
        RegisterAdult(ws, grownNpcChild);

        auto addChild = [&](ActorId id, ChildStage stage, ActorId gA, ActorId gB) {
            ChildRecord rec{};
            rec.childId = ChildId{ id.raw() };
            rec.stage = stage;
            rec.bioMother = gA;
            rec.guardians.Assign(gA, gB);
            ws.lineage.Write().UpsertChild(rec);
        };
        addChild(youngChild, ChildStage::Child, mother, ActorId::Player());
        addChild(synthGraduated, ChildStage::Adult, mother, ActorId::Player());
        addChild(grownStepchild, ChildStage::Adult, mother, ActorId::Player());
        addChild(grownNpcChild, ChildStage::Adult, mother, ActorId{});

        const auto snap = ws.Snapshot();
        MARAS_CHECK(!IsMinorChildActor(snap, ActorId{}, true));
        MARAS_CHECK(!IsMinorChildActor(snap, ActorId::Player(), true));
        MARAS_CHECK(IsMinorChildActor(snap, youngChild, false));
        MARAS_CHECK(IsMinorChildActor(snap, synthGraduated, false));
        MARAS_CHECK(!IsMinorChildActor(snap, grownStepchild, true));
        MARAS_CHECK(!IsMinorChildActor(snap, grownNpcChild, false));
        MARAS_CHECK(IsMinorChildActor(snap, unknownNpc, true));
        MARAS_CHECK(!IsMinorChildActor(snap, unknownNpc, false));

        std::string reason;
        // Stage 2 minor and unspawned synthetic Stage 4 are blocked from adult relationships
        MARAS_CHECK(!CanFormRelationship(snap, meta, youngChild, unrelatedNpc, RelationshipStatus::Dating, {}, &reason));
        MARAS_CHECK(!CanFormRelationship(snap, meta, synthGraduated, unrelatedNpc, RelationshipStatus::Dating, {}, &reason));
        // Spawned Stage 4 adult stepchild can date/marry unrelated NPCs, but stays blocked from Player & bio-mother
        MARAS_CHECK(CanFormRelationship(snap, meta, grownStepchild, unrelatedNpc, RelationshipStatus::Dating, {}, &reason));
        MARAS_CHECK(!CanFormRelationship(snap, meta, grownStepchild, ActorId::Player(), RelationshipStatus::Dating, {}, &reason));
        MARAS_CHECK(!CanFormRelationship(snap, meta, grownStepchild, mother, RelationshipStatus::Dating, {}, &reason));
        // Unrelated NPC's graduated Stage 4 adult child can date/marry both unrelated NPCs and the Player
        MARAS_CHECK(CanFormRelationship(snap, meta, grownNpcChild, unrelatedNpc, RelationshipStatus::Married, {}, &reason));
        MARAS_CHECK(CanFormRelationship(snap, meta, grownNpcChild, ActorId::Player(), RelationshipStatus::Dating, {}, &reason));
    }

    MARAS_TEST(DomainRelationships, RelationshipChangeMemoryCopy_OmitsCandidateAndFormatsTransitions) {
        auto hasNoInternalState = [](const RelationshipChangeMemoryCopy& c) {
            const auto containsBad = [](const std::string& s) {
                const auto low = MARAS::Foundation::StringUtils::ToLowerStd(s);
                return low.find("candidate") != std::string::npos || low.find("unknown") != std::string::npos;
            };
            return !containsBad(c.headline) && !containsBad(c.initiatorRole) &&
                   !containsBad(c.initiatorPerspective) && !containsBad(c.partnerRole) &&
                   !containsBad(c.partnerPerspective);
        };

        // Fresh relationships from Candidate or Unknown never leak 'candidate' / 'unknown'
        const auto dating = BuildRelationshipChangeMemoryCopy(
            "Madras", "Cerebline", RelationshipStatus::Candidate, RelationshipStatus::Dating);
        MARAS_CHECK(hasNoInternalState(dating));
        MARAS_CHECK_EQ(dating.headline, std::string("Madras and Cerebline began dating."));
        MARAS_CHECK_EQ(dating.initiatorRole, std::string("dating"));
        MARAS_CHECK_EQ(dating.initiatorPerspective, std::string("You and Cerebline began dating."));
        MARAS_CHECK_EQ(dating.partnerPerspective, std::string("You and Madras began dating."));

        for (const auto st : { RelationshipStatus::Lover, RelationshipStatus::Engaged, RelationshipStatus::Married }) {
            const auto fromCand = BuildRelationshipChangeMemoryCopy("A", "B", RelationshipStatus::Candidate, st);
            const auto fromUnk = BuildRelationshipChangeMemoryCopy("A", "B", RelationshipStatus::Unknown, st);
            MARAS_CHECK(hasNoInternalState(fromCand));
            MARAS_CHECK(hasNoInternalState(fromUnk));
        }

        // Transitions between real relationship statuses preserve prior status context
        const auto married = BuildRelationshipChangeMemoryCopy(
            "Majni", "Haelga", RelationshipStatus::Engaged, RelationshipStatus::Married);
        MARAS_CHECK(married.headline.find("'engaged'") != std::string::npos);
        MARAS_CHECK(married.headline.find("'married'") != std::string::npos);
        MARAS_CHECK(married.initiatorPerspective.find("previously 'engaged'") != std::string::npos);

        // Breakups preserve real prior status and omit Candidate defensively
        const auto divorced = BuildRelationshipChangeMemoryCopy(
            "Serana", "Bjorn", RelationshipStatus::Married, RelationshipStatus::Divorced);
        MARAS_CHECK_EQ(divorced.initiatorRole, std::string("breakup_initiator"));
        MARAS_CHECK(divorced.headline.find("'married'") != std::string::npos);
        MARAS_CHECK(divorced.headline.find("'divorced'") != std::string::npos);

        const auto defBreakup = BuildRelationshipChangeMemoryCopy(
            "A", "B", RelationshipStatus::Candidate, RelationshipStatus::ExDating);
        MARAS_CHECK(hasNoInternalState(defBreakup));
        MARAS_CHECK(defBreakup.headline.find("'exdating'") != std::string::npos);

        // Secret cheating lover branches (talking vs physical)
        const auto talking = BuildRelationshipChangeMemoryCopy(
            "Serana", "Farkas", RelationshipStatus::Candidate, RelationshipStatus::Lover, true, true);
        MARAS_CHECK(hasNoInternalState(talking));
        MARAS_CHECK_EQ(talking.initiatorRole, std::string("secret_affair_partner"));

        const auto physical = BuildRelationshipChangeMemoryCopy(
            "Serana", "Farkas", RelationshipStatus::Candidate, RelationshipStatus::Lover, true, false);
        MARAS_CHECK(hasNoInternalState(physical));
        MARAS_CHECK_EQ(physical.initiatorRole, std::string("secret_lover"));
    }

    MARAS_TEST(DomainRelationships, ActionDeclineNarration_UsesPlayerNameAndNaturalPhrasing) {
        using MARAS::Domain::Relationships::BuildActionDeclineNarration;

        // Player-NPC confirmations (player in actorB slot)
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("lover", "Bjorn", "Serana", "Bjorn", false, true),
            std::string("Bjorn declined becoming lovers with Serana and wants to explain."));
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("dating", "Bjorn", "Serana", "Bjorn", false, true),
            std::string("Bjorn declined starting to date Serana and wants to explain."));
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("Engaged", "Bjorn", "Serana", "Bjorn", false, true),
            std::string("Bjorn declined getting engaged to Serana and wants to explain."));
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("marry", "Bjorn", "Serana", "Bjorn", false, true),
            std::string("Bjorn declined marrying Serana and wants to explain."));
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("exdating", "Bjorn", "Serana", "Bjorn", false, true),
            std::string("Bjorn declined ending the dating relationship with Serana and wants to explain."));
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("jilted", "Bjorn", "Serana", "Bjorn", false, true),
            std::string("Bjorn declined breaking off the engagement with Serana and wants to explain."));
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("exlover", "Bjorn", "Serana", "Bjorn", false, true),
            std::string("Bjorn declined ending the lover relationship with Serana and wants to explain."));
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("divorced", "Bjorn", "Serana", "Bjorn", false, true),
            std::string("Bjorn declined the divorce with Serana and wants to explain."));
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("low_affection_divorce", "Bjorn", "Serana", "Bjorn", false, true),
            std::string("Bjorn declined the estranged divorce with Serana and wants to explain."));
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("open_relationship", "Bjorn", "Serana", "Bjorn", false, true),
            std::string("Bjorn declined opening the relationship with Serana and wants to explain."));
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("close_relationship", "Bjorn", "Serana", "Bjorn", false, true),
            std::string("Bjorn declined closing the open relationship with Serana and wants to explain."));

        // Player in actorA slot picks actorB as the partner
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("lover", "Bjorn", "Bjorn", "Serana", true, false),
            std::string("Bjorn declined becoming lovers with Serana and wants to explain."));

        // NPC-NPC confirmations name the intervening player and both NPCs clearly
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("lover", "Bjorn", "Serana", "Lydia", false, false),
            std::string("Bjorn objected to Serana and Lydia becoming lovers and wants to explain."));
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("divorced", "Bjorn", "Serana", "Lydia", false, false),
            std::string("Bjorn objected to Serana divorcing Lydia and wants to explain."));
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("open_relationship", "Bjorn", "Serana", "Lydia", false, false),
            std::string("Bjorn objected to Serana and Lydia opening their relationship and wants to explain."));

        // Custom activity override & empty-name / unknown-action fallbacks
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("custom", "Bjorn", "Serana", "Bjorn", false, true, "a midnight duel"),
            std::string("Bjorn declined a midnight duel with Serana and wants to explain."));
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("custom", "Bjorn", "Serana", "Lydia", false, false, "a midnight duel"),
            std::string("Bjorn objected to a midnight duel involving Serana and Lydia and wants to explain."));
        MARAS_CHECK_EQ(
            BuildActionDeclineNarration("", "", "Serana", "Bjorn", false, true),
            std::string("The player declined the action with Serana and wants to explain."));
    }

    MARAS_TEST(DomainRelationships, QuestEventGlobalAndTopicInfoTriggerParsers) {
        // Default operator (>= 1.0) when suffix omitted
        const auto defGlobal = ParseGlobalTriggerExpr("__formData|ksws07_quest.esm|0x002483");
        MARAS_REQUIRE(defGlobal.has_value());
        MARAS_CHECK_EQ(defGlobal->formKey, std::string("__formData|ksws07_quest.esm|0x002483"));
        MARAS_CHECK_EQ(defGlobal->op, GlobalCompareOp::GreaterOrEqual);
        MARAS_CHECK(std::fabs(defGlobal->threshold - 1.0f) < 1e-4f);

        // Explicit operators & whitespace handling
        const auto ge = ParseGlobalTriggerExpr("  __formData|CSV_KarlaRaven.esp|0x066530 >= 1  ");
        MARAS_REQUIRE(ge.has_value());
        MARAS_CHECK_EQ(ge->formKey, std::string("__formData|CSV_KarlaRaven.esp|0x066530"));
        MARAS_CHECK_EQ(ge->op, GlobalCompareOp::GreaterOrEqual);
        MARAS_CHECK_EQ(GlobalCompareOpToString(ge->op), std::string_view{ ">=" });

        const auto eq = ParseGlobalTriggerExpr("__formData|Mod.esp|0x123==2.5");
        MARAS_REQUIRE(eq.has_value());
        MARAS_CHECK_EQ(eq->op, GlobalCompareOp::Equal);
        MARAS_CHECK(std::fabs(eq->threshold - 2.5f) < 1e-4f);

        const auto ne = ParseGlobalTriggerExpr("__formData|Mod.esp|0x123!=0");
        MARAS_REQUIRE(ne.has_value());
        MARAS_CHECK_EQ(ne->op, GlobalCompareOp::NotEqual);

        const auto gt = ParseGlobalTriggerExpr("__formData|Mod.esp|0x123>1");
        MARAS_REQUIRE(gt.has_value());
        MARAS_CHECK_EQ(gt->op, GlobalCompareOp::Greater);

        const auto le = ParseGlobalTriggerExpr("__formData|Mod.esp|0x123<=-1");
        MARAS_REQUIRE(le.has_value());
        MARAS_CHECK_EQ(le->op, GlobalCompareOp::LessOrEqual);
        MARAS_CHECK(std::fabs(le->threshold + 1.0f) < 1e-4f);

        const auto lt = ParseGlobalTriggerExpr("__formData|Mod.esp|0x123<10");
        MARAS_REQUIRE(lt.has_value());
        MARAS_CHECK_EQ(lt->op, GlobalCompareOp::Less);

        // Invalid expressions rejected
        MARAS_CHECK(!ParseGlobalTriggerExpr("").has_value());
        MARAS_CHECK(!ParseGlobalTriggerExpr("notAFormData|Mod.esp|0x1>=1").has_value());
        MARAS_CHECK(!ParseGlobalTriggerExpr("__formData|Mod.esp|0x1>=").has_value());
        MARAS_CHECK(!ParseGlobalTriggerExpr("__formData|Mod.esp|0x1>=abc").has_value());

        // Global evaluation with epsilon tolerance
        MARAS_CHECK(EvaluateGlobalCondition(1.0f, GlobalCompareOp::GreaterOrEqual, 1.0f));
        MARAS_CHECK(EvaluateGlobalCondition(0.99999f, GlobalCompareOp::GreaterOrEqual, 1.0f));
        MARAS_CHECK(!EvaluateGlobalCondition(0.0f, GlobalCompareOp::GreaterOrEqual, 1.0f));
        MARAS_CHECK(EvaluateGlobalCondition(2.0f, GlobalCompareOp::Equal, 2.0f));
        MARAS_CHECK(!EvaluateGlobalCondition(2.0f, GlobalCompareOp::NotEqual, 2.0f));
        MARAS_CHECK(EvaluateGlobalCondition(1.5f, GlobalCompareOp::Greater, 1.0f));
        MARAS_CHECK(!EvaluateGlobalCondition(1.0f, GlobalCompareOp::Greater, 1.0f));
        MARAS_CHECK(EvaluateGlobalCondition(1.0f, GlobalCompareOp::LessOrEqual, 1.0f));
        MARAS_CHECK(EvaluateGlobalCondition(0.5f, GlobalCompareOp::Less, 1.0f));
        MARAS_CHECK(!EvaluateGlobalCondition(1.0f, GlobalCompareOp::Less, 1.0f));

        // TopicInfo specs: default end, explicit :begin / :end (case-insensitive), invalid phase
        const auto tiDefault = ParseTopicInfoTriggerSpec("__formData|CSV_KarlaRaven.esp|0x06633F");
        MARAS_REQUIRE(tiDefault.has_value());
        MARAS_CHECK_EQ(tiDefault->formKey, std::string("__formData|CSV_KarlaRaven.esp|0x06633F"));
        MARAS_CHECK(!tiDefault->onBegin);

        const auto tiBegin = ParseTopicInfoTriggerSpec("  __formData|ksws07_quest.esm|0x002481:BEGIN ");
        MARAS_REQUIRE(tiBegin.has_value());
        MARAS_CHECK_EQ(tiBegin->formKey, std::string("__formData|ksws07_quest.esm|0x002481"));
        MARAS_CHECK(tiBegin->onBegin);

        const auto tiEnd = ParseTopicInfoTriggerSpec("__formData|CSV_Vayne.esp|0x0008B3:end");
        MARAS_REQUIRE(tiEnd.has_value());
        MARAS_CHECK(!tiEnd->onBegin);

        MARAS_CHECK(!ParseTopicInfoTriggerSpec("__formData|Mod.esp|0x123:middle").has_value());
        MARAS_CHECK(!ParseTopicInfoTriggerSpec("bad|Mod.esp|0x123:end").has_value());
    }

    MARAS_TEST(DomainRelationships, IntimateThreadCheatingToggleAndNonConsensualVictimExemptions) {
        using namespace MARAS::Domain::Relationships;
        WorldState ws{};
        StubMetadataProvider meta{};
        const ActorId closedSpouse{ 0x0001A601u };
        const ActorId openSpouse{ 0x0001A602u };
        const ActorId committedAggressor{ 0x0001A603u };
        const ActorId aggressorPartner{ 0x0001A604u };
        const ActorId openPartner{ 0x0001A605u };

        for (const ActorId id : { closedSpouse, openSpouse, committedAggressor, aggressorPartner, openPartner }) {
            RegisterAdult(ws, id);
        }
        (void)ApplyRelationshipTransition(ws, ActorId::Player(), closedSpouse, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)ApplyRelationshipTransition(ws, openPartner, openSpouse, RelationshipStatus::Married, 1.0f, openPartner, meta);
        (void)ws.SetPairOpen(openPartner, openSpouse, true, 1.0f);
        (void)ApplyRelationshipTransition(ws, committedAggressor, aggressorPartner, RelationshipStatus::Married, 1.0f, committedAggressor, meta);
        (void)ApplyRecordCheating(
            ws, closedSpouse, ActorId::Player(), committedAggressor, true, AffairType::Casual, AffairStatus::Ongoing, AffairStage::Physical, 1.5f);

        const std::vector<ActorId> assaultThread{ closedSpouse, openSpouse, committedAggressor };
        const std::vector<ActorId> victims{ closedSpouse, openSpouse };

        // 1. Assaulted partners are excluded from potentialCheaters, openWatchers, 0x5C4 mid-act faction,
        //    and ongoing paramour / open-walkin pairing (so assault victims are never stored as paramours).
        const auto snapDefault = ws.Snapshot();
        const auto targetsWithVictims = EvaluateIntimateThreadRelationshipTargets(snapDefault, assaultThread, victims);
        MARAS_CHECK(targetsWithVictims.potentialCheaters.empty());
        MARAS_CHECK(targetsWithVictims.openRelationshipWatchers.empty());
        MARAS_CHECK(!IsIntimateCheatingPairEligible(snapDefault, closedSpouse, committedAggressor, ActorId::Player(), assaultThread, victims));
        MARAS_CHECK(!IsIntimateCheatingPairEligible(snapDefault, committedAggressor, closedSpouse, aggressorPartner, assaultThread, victims));
        MARAS_CHECK(!IsIntimateOpenRelationshipPairEligible(snapDefault, openSpouse, committedAggressor, openPartner, assaultThread, victims));

        // 1b. In a mixed thread with two non-victim actors plus one victim, non-victim <-> victim interactions remain
        //     excluded from cheating & open walk-ins, while consensual non-victim <-> non-victim interactions remain eligible.
        const std::vector<ActorId> mixedThread{ closedSpouse, committedAggressor, openSpouse };
        const std::vector<ActorId> singleVictim{ closedSpouse };
        const auto mixedTargets = EvaluateIntimateThreadRelationshipTargets(snapDefault, mixedThread, singleVictim);
        MARAS_REQUIRE_EQ(mixedTargets.potentialCheaters.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(mixedTargets.potentialCheaters[0].cheater, committedAggressor);
        MARAS_REQUIRE_EQ(mixedTargets.openRelationshipWatchers.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(mixedTargets.openRelationshipWatchers[0].participant, openSpouse);
        MARAS_CHECK(!IsIntimateCheatingPairEligible(snapDefault, committedAggressor, closedSpouse, aggressorPartner, mixedThread, singleVictim));
        MARAS_CHECK(IsIntimateCheatingPairEligible(snapDefault, committedAggressor, openSpouse, aggressorPartner, mixedThread, singleVictim));
        MARAS_CHECK(!IsIntimateOpenRelationshipPairEligible(snapDefault, openSpouse, closedSpouse, openPartner, mixedThread, singleVictim));
        MARAS_CHECK(IsIntimateOpenRelationshipPairEligible(snapDefault, openSpouse, committedAggressor, openPartner, mixedThread, singleVictim));

        const auto partEvalWithVictims = EvaluateIntimateThreadParticipants(snapDefault, assaultThread, true, {}, &meta, victims);
        MARAS_CHECK(partEvalWithVictims.cheatersCaughtMidAct.empty());

        // 2. Non-consensual thread involving Player (either Player or partner is victim) suppresses intimacy affection partners.
        const std::vector<ActorId> playerThread{ ActorId::Player(), closedSpouse };
        const std::vector<ActorId> playerVictim{ ActorId::Player() };
        const std::vector<ActorId> partnerVictim{ closedSpouse };
        MARAS_CHECK(EvaluateIntimateThreadParticipants(snapDefault, playerThread, false, {}, &meta, playerVictim).playerIntimacyPartners.empty());
        MARAS_CHECK(EvaluateIntimateThreadParticipants(snapDefault, playerThread, false, {}, &meta, partnerVictim).playerIntimacyPartners.empty());

        // 3. Master setting enableIntimateCheatingDetection = false disables cheating targets & 0x5C4 mid-act faction
        //    even on consensual threads, while keeping consensual open-relationship watchers and player intimacy partners intact.
        ws.settings.Write().enableIntimateCheatingDetection = false;
        const auto snapDisabled = ws.Snapshot();
        const auto consensualTargets = EvaluateIntimateThreadRelationshipTargets(snapDisabled, assaultThread);
        MARAS_CHECK(!consensualTargets.HasCheatingPotential());
        MARAS_REQUIRE_EQ(consensualTargets.openRelationshipWatchers.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(consensualTargets.openRelationshipWatchers[0].participant, openSpouse);
        MARAS_CHECK(!IsIntimateCheatingPairEligible(snapDisabled, closedSpouse, committedAggressor, ActorId::Player(), assaultThread));
        MARAS_CHECK(EvaluateIntimateThreadParticipants(snapDisabled, assaultThread, true, {}, &meta).cheatersCaughtMidAct.empty());
        MARAS_REQUIRE_EQ(EvaluateIntimateThreadParticipants(snapDisabled, playerThread, false, {}, &meta).playerIntimacyPartners.size(), std::size_t{ 1 });
    }

    MARAS_TEST(DomainRelationships, SkyrimNetActionKeys_ActorAndAffairRoundTrip) {
        const ActorId player = ActorId::Player();
        const ActorId lydia{ 0x000A2C94u };
        const ActorId ysolda{ 0x0001A69Au };

        MARAS_CHECK_EQ(FormatActorChoiceKey(player), std::string("0x00000014"));
        MARAS_CHECK_EQ(FormatActorChoiceKey(lydia), std::string("0x000A2C94"));
        MARAS_CHECK(FormatActorChoiceKey(ActorId{}).empty());

        const auto parsedLydia = ParseActorChoiceKey("  0x000a2c94  ");
        MARAS_REQUIRE(parsedLydia.has_value());
        MARAS_CHECK_EQ(*parsedLydia, lydia);
        MARAS_CHECK_EQ(*ParseActorChoiceKey("14"), player);
        MARAS_CHECK(!ParseActorChoiceKey("").has_value());
        MARAS_CHECK(!ParseActorChoiceKey("0x00000000").has_value());
        MARAS_CHECK(!ParseActorChoiceKey("0xFF700001").has_value());
        MARAS_CHECK(!ParseActorChoiceKey("0xFFFFFFFE").has_value());
        MARAS_CHECK(!ParseActorChoiceKey("Lydia").has_value());

        const std::string affairKey = FormatAffairChoiceKey(player, ysolda);
        MARAS_CHECK_EQ(affairKey, std::string("0x00000014|0x0001A69A"));
        const auto parsedAffair = ParseAffairChoiceKey(affairKey);
        MARAS_REQUIRE(parsedAffair.has_value());
        MARAS_CHECK_EQ(parsedAffair->primaryActor, player);
        MARAS_CHECK_EQ(parsedAffair->secondaryActor, ysolda);
        MARAS_CHECK(!ParseAffairChoiceKey("0x00000014|0x00000014").has_value());
        MARAS_CHECK(!ParseAffairChoiceKey("0x00000014").has_value());
        MARAS_CHECK(!ParseAffairChoiceKey("0x00000014|0x0001A69A|0x000A2C94").has_value());
    }

}  // namespace MARAS::Tests
