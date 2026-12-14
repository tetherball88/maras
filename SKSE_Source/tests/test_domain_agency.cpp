#include "TestHarness.h"

#include "maras/domain/agency/BanterPlanner.h"
#include "maras/domain/agency/EncounterTemplate.h"
#include "maras/domain/agency/FamilyLifecycleRules.h"
#include "maras/domain/agency/MatchmakingRules.h"
#include "maras/domain/agency/MatchmakingValidationRules.h"
#include "maras/domain/agency/NpcCandidateRules.h"
#include "maras/domain/agency/NpcMatchmaker.h"
#include "maras/domain/agency/PartnerAgencyEvaluator.h"
#include "maras/foundation/IRng.h"
#include "maras/state/SpatialActorSnapshot.h"
#include "maras/state/WorldState.h"

#include <array>
#include <vector>

namespace MARAS::Tests {

    namespace {
        using namespace MARAS::Foundation;
        using namespace MARAS::State;
        using namespace MARAS::Domain::Agency;

        void AddAdult(WorldState& ws, ActorId id, Temperament temp = Temperament::Independent) {
            ActorProfileRecord rec{};
            rec.refId = id.AsRefId();
            rec.baseId = BaseId{ id.raw() };
            rec.temperament = temp;
            rec.isRegisteredAdult = true;
            ws.actors.Write().Upsert(std::move(rec));
        }

    }  // namespace

    MARAS_TEST(DomainAgency, MatchmakingRulesAndDeterministicDiceRollProposals) {
        MARAS_CHECK(IsOrientationCompatible(MatchmakingOrientation::Heterosexual, ActorSex::Male, ActorSex::Female));
        MARAS_CHECK(!IsOrientationCompatible(MatchmakingOrientation::Heterosexual, ActorSex::Male, ActorSex::Male));
        MARAS_CHECK(IsOrientationCompatible(MatchmakingOrientation::Homosexual, ActorSex::Female, ActorSex::Female));
        MARAS_CHECK(IsOrientationCompatible(MatchmakingOrientation::Any, ActorSex::Male, ActorSex::Female));

        WorldState ws{};
        ws.settings.Write().matchmakingEnabled = true;
        ws.settings.Write().matchmakingOrientation = MatchmakingOrientation::Heterosexual;
        ws.settings.Write().matchmakingMaxSuggestions = 1;
        ws.settings.Write().diceRollChanceNewDating = 100;
        ws.settings.Write().diceRollChanceNewEngaged = 0;
        ws.settings.Write().diceRollChanceNewLoverAllowed = 0;
        ws.settings.Write().diceRollChanceNewLoverCheating = 0;
        ws.settings.Write().diceRollChanceAdvance = 0;
        ws.settings.Write().diceRollChanceBreakup = 0;
        ws.settings.Write().diceRollChanceOpenClose = 0;

        const ActorId maleA{ 0x00040001u };
        const ActorId femaleB{ 0x00040002u };
        AddAdult(ws, maleA);
        AddAdult(ws, femaleB);

        const std::vector<NpcMatchmakingProfile> npcs{
            NpcMatchmakingProfile{ maleA, "Farkas", ActorSex::Male, SocialClass::Working, SkillType::Warrior, Temperament::Proud },
            NpcMatchmakingProfile{ femaleB, "Ria", ActorSex::Female, SocialClass::Working, SkillType::Warrior, Temperament::Humble }
        };

        MARAS_CHECK(IsEligibleForScheduledMatchmaking(ws.Snapshot(), maleA, 10.0f));
        DeterministicRng rng{ 2026u };
        const auto proposals = GenerateDiceRollProposals(ws.Snapshot(), npcs, 10.0f, rng);
        MARAS_REQUIRE_EQ(proposals.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(proposals[0].slot.action, MatchmakingActionKind::New);
        MARAS_CHECK_EQ(proposals[0].slot.targetStatus, RelationshipStatus::Dating);

        // Cooldown puts actor on cooldown cleanly
        ws.cooldowns.Write().npcLastMatchmakingChangeDay[maleA] = 9.0f;
        MARAS_CHECK(IsNpcOnMatchmakingCooldown(ws.Snapshot(), maleA, 10.0f));
        MARAS_CHECK(!IsEligibleForScheduledMatchmaking(ws.Snapshot(), maleA, 10.0f));
    }

    MARAS_TEST(DomainAgency, PartnerAgencyEvaluationAndHomeArrivalPriority) {
        WorldState ws{};
        const ActorId partner{ 0x00041001u };
        AddAdult(ws, partner, Temperament::Independent);
        DefaultActorMetadataProvider meta{};
        (void)ws.TransitionRelationship(ActorId::Player(), partner, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        ws.affection.Write().SetPermanent(partner, 20);
        ws.affection.Write().SetLastInteractionDay(partner, 1.0f);

        PartnerAgencyInput input{};
        input.partnerId = partner;
        input.partnerName = "Jenassa";
        input.partnerSex = ActorSex::Female;

        ws.settings.Write().playerPartnerCheatingAgencyEnabled = true;
        input.isPregnantWithPlayerChild = true;
        MARAS_CHECK(!IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), input, 30.0f, false));
        MARAS_CHECK(!IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), input, 30.0f, true));

        input.isPregnantWithPlayerChild = false;
        MARAS_CHECK(IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), input, 30.0f, false));
        const float chance = ComputePartnerCheatingChance(ws.Snapshot(), input, 30.0f, 0, 0, true, 2);
        MARAS_CHECK(chance > 0.0f);

        // Expired SuggestOpen pending intent forces exactly ONE affair action (C6: no duplicate SeekSecretAffair)
        ws.relationships.Write().SetPendingIntent(partner, PendingPartnerIntentRecord{
            .type = PartnerIntentType::SuggestOpen,
            .createdGameDay = 10.0f
        });
        DeterministicRng rng{ 55u };
        const auto actions = EvaluatePartnerAgencyActions(ws.Snapshot(), { input }, 30.0f, rng);
        MARAS_REQUIRE_EQ(actions.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(actions[0].type, PartnerAgencyActionType::ExpiredIntentForceSuggestOpenAffair);

        // Home arrival prioritizes active pending forcegreet in same cell ONLY when partner resides at location
        const LocationId partnerHome{ 0x00042010u };
        const LocationId randomDungeon{ 0x00042099u };
        (void)ws.household.Write().RegisterHouse(HouseId{ partnerHome.raw() }, RefId{ 0x00042011u });
        (void)ws.household.Write().AssignTenant(partner.raw(), HouseId{ partnerHome.raw() }, true, false);
        ws.relationships.Write().SetPendingIntent(partner, PendingPartnerIntentRecord{
            .type = PartnerIntentType::SuggestClose,
            .createdGameDay = 29.5f
        });
        SpatialActorSnapshot spatial{};
        LoadedActorSample pSample{};
        pSample.refId = RefId::Player();
        pSample.parentCellId = CellId{ 0x00042001u };
        LoadedActorSample npcSample{};
        npcSample.refId = partner.AsRefId();
        npcSample.parentCellId = CellId{ 0x00042001u };
        spatial.Clear();
        spatial.SetMetadata(30.0f, 1u);
        spatial.AddSample(pSample);
        spatial.AddSample(npcSample);
        spatial.FinalizeSortAndDedupe();

        // Non-home location MUST NOT fire home arrival
        MARAS_CHECK(!EvaluatePartnerHomeArrival(ws.Snapshot(), spatial, randomDungeon, false, 19, 30.0f, rng).has_value());

        const auto arrival = EvaluatePartnerHomeArrival(
            ws.Snapshot(), spatial, partnerHome, false, 19, 30.0f, rng);
        MARAS_REQUIRE(arrival.has_value());
        MARAS_CHECK_EQ(arrival->kind, HomeArrivalKind::PendingIntentForcegreet);
        MARAS_CHECK_EQ(arrival->intentType, PartnerIntentType::SuggestClose);
    }

    MARAS_TEST(DomainAgency, EncounterTemplateRenderingAndBanterPlanner) {
        EncounterTemplateSpec tmpl{};
        tmpl.id = "cheating_talking_letter";
        tmpl.modalTone = "danger";
        tmpl.allowLoverNameToken = false;
        tmpl.modalTitle = "Note from {partner}";
        tmpl.defaults = { "Dear {lover}", "Met at {location}.", "See you, {player}.", "- {partner}" };
        tmpl.variants[Temperament::Romantic].salutation = "My dearest {lover}";

        EncounterTemplateCatalog catalog{};
        catalog.SetTemplate(tmpl);
        const auto* found = catalog.FindTemplate("CHEATING_TALKING_LETTER");
        MARAS_REQUIRE(found != nullptr);

        const auto rendered = RenderEncounterTemplate(
            *found, Temperament::Romantic, "Aela", "Hero", "Whiterun", "Farkas");
        // allowLoverNameToken == false masks {lover} as "someone"
        MARAS_CHECK(rendered.letterBody.find("My dearest someone") != std::string::npos);
        MARAS_CHECK(rendered.letterBody.find("Whiterun") != std::string::npos);
        MARAS_CHECK(rendered.letterBody.find("Farkas") == std::string::npos);

        // BanterPlanner filtering & tier priority
        WorldState ws{};
        ws.settings.Write().enableScenes = true;
        ws.settings.Write().enableScenes_LocTypeInn = true;
        ws.settings.Write().enableScenes_LocTypeTemple = false;

        MARAS_CHECK(IsBanterQualifyingStatus(RelationshipStatus::Married));
        MARAS_CHECK(!IsBanterQualifyingStatus(RelationshipStatus::Divorced));
        MARAS_CHECK(AreAllLocationKeywordsAllowedForScenes(
            ws.Snapshot().settings.operator*(), std::array<std::string_view, 1>{ "LocTypeInn" }));
        MARAS_CHECK(!AreAllLocationKeywordsAllowedForScenes(
            ws.Snapshot().settings.operator*(), std::array<std::string_view, 1>{ "LocTypeTemple" }));

        const ActorId a1{ 0x00043001u };
        const ActorId b1{ 0x00043002u };
        const ActorId ghostPartner{ 0x00043003u };
        AddAdult(ws, a1);
        AddAdult(ws, b1);
        AddAdult(ws, ghostPartner);
        DefaultActorMetadataProvider meta{};
        (void)ws.TransitionRelationship(a1, b1, RelationshipStatus::Married, 1.0f, a1, meta);
        (void)ws.TransitionRelationship(a1, ghostPartner, RelationshipStatus::Lover, 1.0f, a1, meta);

        SpatialActorSnapshot spatial{};
        LoadedActorSample player{};
        player.refId = RefId::Player();
        player.flags = LoadedActorFlags::Is3DLoaded | LoadedActorFlags::HasCurrentProcess;
        LoadedActorSample sA{};
        sA.refId = a1.AsRefId();
        sA.flags = LoadedActorFlags::Is3DLoaded | LoadedActorFlags::HasCurrentProcess | LoadedActorFlags::HasActorTypeNpc;
        LoadedActorSample sB{};
        sB.refId = b1.AsRefId();
        sB.flags = LoadedActorFlags::Is3DLoaded | LoadedActorFlags::HasCurrentProcess | LoadedActorFlags::HasActorTypeNpc;
        LoadedActorSample sGhost{};
        sGhost.refId = ghostPartner.AsRefId();
        sGhost.flags = LoadedActorFlags::Is3DLoaded | LoadedActorFlags::HasCurrentProcess | LoadedActorFlags::HasActorTypeNpc | LoadedActorFlags::IsGhost;
        spatial.Clear();
        spatial.SetMetadata(10.0f, 1u);
        spatial.AddSample(player);
        spatial.AddSample(sA);
        spatial.AddSample(sB);
        spatial.AddSample(sGhost);
        spatial.FinalizeSortAndDedupe();

        const auto cands = FindBanterCoupleCandidates(ws.Snapshot(), spatial, 3000.0f, 10.0f);
        MARAS_REQUIRE_EQ(cands.size(), std::size_t{ 2 });  // (a1,b1)=tier 1; (a1,ghostPartner)=tier 2 (ghost excluded from nearby)
        DeterministicRng rng{ 1u };
        const auto picked = SelectPrioritizedCouple(cands, rng);
        MARAS_REQUIRE(picked.has_value());
        MARAS_CHECK_EQ(picked->tier, 1);
    }

    MARAS_TEST(DomainAgency, AllEncounterTemplatesAndLoverMaskingVariants) {
        EncounterTemplateCatalog catalog{};

        // 1. Open-date away letter permits explicit {lover} token and merges variant overrides cleanly.
        EncounterTemplateSpec openDate{};
        openDate.id = "open_date_away";
        openDate.modalTone = "ai";
        openDate.modalSize = "md";
        openDate.allowLoverNameToken = true;
        openDate.modalTitle = "Note from {partner}";
        openDate.modalSubtitle = "Addressed to {player}";
        openDate.envelopeMessage = "Signed by {partner} before heading to {location}.";
        openDate.defaults = {
            "Dear {player},",
            "Stepped out to meet {lover}.",
            "Find us at {location}.",
            "- {partner}"
        };
        openDate.variants[Temperament::Proud].salutation = "{player},";
        openDate.variants[Temperament::Humble].premise = "Hoping you don't mind my time with {lover}.";

        // 2. Cheating talking & physical letters must ALWAYS mask {lover} across every rendered field.
        EncounterTemplateSpec cheatingTalking{};
        cheatingTalking.id = "cheating_talking_letter";
        cheatingTalking.modalTone = "warning";
        cheatingTalking.allowLoverNameToken = false;
        cheatingTalking.modalTitle = "Half-Burnt Note for {partner} (from {lover})";
        cheatingTalking.modalSubtitle = "Hearth near {location}";
        cheatingTalking.defaults = { "Dear {partner}", "Spoke with {lover}", "Near {location}", "Burned" };
        cheatingTalking.variants[Temperament::Jealous].salutation = "{partner} & {lover},";

        EncounterTemplateSpec cheatingPhysical{};
        cheatingPhysical.id = "cheating_physical_letter";
        cheatingPhysical.modalTone = "danger";
        cheatingPhysical.allowLoverNameToken = false;
        cheatingPhysical.modalTitle = "Charred Letter";
        cheatingPhysical.defaults = { "My {partner}", "Tonight with {lover}", "At {location}", "Charred" };
        cheatingPhysical.variants[Temperament::Independent].clue = "Slip toward {location} away from {player}.";

        catalog.SetTemplate(std::move(openDate));
        catalog.SetTemplate(std::move(cheatingTalking));
        catalog.SetTemplate(std::move(cheatingPhysical));

        const auto* tOpen = catalog.FindTemplate("open_date_away");
        const auto* tTalk = catalog.FindTemplate("CHEATING_TALKING_LETTER");
        const auto* tPhys = catalog.FindTemplate("cheating_physical_letter");
        MARAS_REQUIRE(tOpen != nullptr);
        MARAS_REQUIRE(tTalk != nullptr);
        MARAS_REQUIRE(tPhys != nullptr);

        // Open-date Proud preserves default premise/clue/signOff while replacing salutation
        const auto rOpenProud = RenderEncounterTemplate(
            *tOpen, Temperament::Proud, "Aela", "Dragonborn", "The Bannered Mare", "Farkas");
        MARAS_CHECK(rOpenProud.letterBody.find("Dragonborn,\n\nStepped out to meet Farkas.") != std::string::npos);
        MARAS_CHECK(rOpenProud.letterBody.find("Find us at The Bannered Mare.") != std::string::npos);
        MARAS_CHECK(rOpenProud.letterBody.find("- Aela") != std::string::npos);

        // Open-date Humble overrides premise while falling back to default salutation
        const auto rOpenHumble = RenderEncounterTemplate(
            *tOpen, Temperament::Humble, "Aela", "Dragonborn", "The Bannered Mare", "Farkas");
        MARAS_CHECK(rOpenHumble.letterBody.find("Dear Dragonborn,") != std::string::npos);
        MARAS_CHECK(rOpenHumble.letterBody.find("Hoping you don't mind my time with Farkas.") != std::string::npos);

        // Cheating talking letter never reveals lover name even if {lover} appears in variant or modalTitle
        const auto rTalkJealous = RenderEncounterTemplate(
            *tTalk, Temperament::Jealous, "Camilla", "Hero", "Riverwood Trader", "Sven");
        MARAS_CHECK(rTalkJealous.modalTitle.find("Sven") == std::string::npos);
        MARAS_CHECK(rTalkJealous.modalTitle.find("someone") != std::string::npos);
        MARAS_CHECK(rTalkJealous.letterBody.find("Sven") == std::string::npos);
        MARAS_CHECK(rTalkJealous.letterBody.find("Camilla & someone,") != std::string::npos);

        // Cheating physical letter never reveals lover name and overrides clue cleanly
        const auto rPhysIndep = RenderEncounterTemplate(
            *tPhys, Temperament::Independent, "Mjoll", "Hero", "Riften", "Aerin");
        MARAS_CHECK(rPhysIndep.modalTone == "danger");
        MARAS_CHECK(rPhysIndep.letterBody.find("Aerin") == std::string::npos);
        MARAS_CHECK(rPhysIndep.letterBody.find("Tonight with someone") != std::string::npos);
        MARAS_CHECK(rPhysIndep.letterBody.find("Slip toward Riften away from Hero.") != std::string::npos);
    }

    MARAS_TEST(DomainAgency, PartnerAgencyCheatingImmunitiesMatrix) {
        DefaultActorMetadataProvider meta{};
        auto makeBaseState = [&](ActorId partner) {
            WorldState ws{};
            AddAdult(ws, partner, Temperament::Proud);
            (void)ws.TransitionRelationship(ActorId::Player(), partner, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
            ws.settings.Write().playerPartnerCheatingAgencyEnabled = true;
            ws.settings.Write().playerPartnerCheatingAllowWhenHappy = false;
            ws.settings.Write().playerPartnerCheatingMaxSecretLovers = 1;
            ws.settings.Write().lonelinessThresholdDays = 2;
            ws.settings.Write().multContentNeglectStart = 2.0f;  // content neglect threshold = 4.0 days
            ws.affection.Write().SetPermanent(partner, 40);
            ws.affection.Write().SetLastInteractionDay(partner, 1.0f);
            return ws;
        };

        const ActorId partner{ 0x00044001u };
        const PartnerAgencyInput baseInput{
            .partnerId = partner,
            .partnerName = "Ysolda",
            .partnerSex = ActorSex::Female,
            .isFollowerOrNearPlayer = false,
            .isPregnantWithPlayerChild = false
        };

        // 1. Feature disabled -> blocked
        {
            auto ws = makeBaseState(partner);
            ws.settings.Write().playerPartnerCheatingAgencyEnabled = false;
            MARAS_CHECK(!IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), baseInput, 20.0f));
        }

        // 2. Deceased partner -> blocked
        {
            auto ws = makeBaseState(partner);
            DeceasedActorRecord dead{};
            dead.refId = partner.AsRefId();
            dead.baseId = BaseId{ partner.raw() };
            dead.deathTimestamp = 5.0f;
            ws.deceased.Write().UpsertRecord(std::move(dead));
            MARAS_CHECK(!IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), baseInput, 20.0f));
        }

        // 3. Non-main partner (Lover / Candidate) -> blocked
        {
            WorldState ws{};
            AddAdult(ws, partner);
            ws.settings.Write().playerPartnerCheatingAgencyEnabled = true;
            ws.affection.Write().SetPermanent(partner, 20);
            (void)ws.TransitionRelationship(ActorId::Player(), partner, RelationshipStatus::Lover, 1.0f, ActorId::Player(), meta);
            MARAS_CHECK(!IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), baseInput, 20.0f));
        }

        // 4. Follower or physically near player -> blocked (even with forced bypass)
        {
            auto ws = makeBaseState(partner);
            auto nearInput = baseInput;
            nearInput.isFollowerOrNearPlayer = true;
            MARAS_CHECK(!IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), nearInput, 20.0f, false));
            MARAS_CHECK(!IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), nearInput, 20.0f, true));
        }

        // 5. Matchmaking cooldown -> blocked normally, bypassed by expired SuggestOpen
        {
            auto ws = makeBaseState(partner);
            ws.settings.Write().matchmakingNpcCooldownDays = 14;
            ws.cooldowns.Write().npcLastMatchmakingChangeDay[partner] = 15.0f;
            MARAS_CHECK(!IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), baseInput, 20.0f, false));
            MARAS_CHECK(IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), baseInput, 20.0f, true));
        }

        // 6. Ongoing secret lovers cap (clamped 1..3)
        {
            auto ws = makeBaseState(partner);
            ws.settings.Write().playerPartnerCheatingMaxSecretLovers = 0;  // clamps to 1
            MARAS_CHECK(IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), baseInput, 20.0f));
            (void)ws.RecordCheatingIncident(
                partner, ActorId::Player(), ActorId{ 0x00044011u }, true,
                AffairType::Lover, AffairStatus::Ongoing, AffairStage::Physical, 10.0f);
            MARAS_CHECK(!IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), baseInput, 20.0f));

            // Raise to 99 -> clamps to 3
            ws.settings.Write().playerPartnerCheatingMaxSecretLovers = 99;
            MARAS_CHECK(IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), baseInput, 20.0f));
            (void)ws.RecordCheatingIncident(
                partner, ActorId::Player(), ActorId{ 0x00044012u }, true,
                AffairType::Lover, AffairStatus::Ongoing, AffairStage::Physical, 11.0f);
            MARAS_CHECK(IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), baseInput, 20.0f));
            (void)ws.RecordCheatingIncident(
                partner, ActorId::Player(), ActorId{ 0x00044013u }, true,
                AffairType::Lover, AffairStatus::Ongoing, AffairStage::Physical, 12.0f);
            MARAS_CHECK(!IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), baseInput, 20.0f));
        }

        // 7. Pregnant with player child -> blocked even when forced
        {
            auto ws = makeBaseState(partner);
            auto pregInput = baseInput;
            pregInput.isPregnantWithPlayerChild = true;
            MARAS_CHECK(!IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), pregInput, 20.0f, false));
            MARAS_CHECK(!IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), pregInput, 20.0f, true));
        }

        // 8. Happy tier (>=75) & Content tier (50..74) neglect boundaries
        {
            auto ws = makeBaseState(partner);
            ws.affection.Write().SetPermanent(partner, 80);
            MARAS_CHECK(!IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), baseInput, 20.0f, false));
            MARAS_CHECK(IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), baseInput, 20.0f, true));
            ws.settings.Write().playerPartnerCheatingAllowWhenHappy = true;
            MARAS_CHECK(IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), baseInput, 20.0f, false));

            ws.settings.Write().playerPartnerCheatingAllowWhenHappy = false;
            ws.affection.Write().SetPermanent(partner, 60);
            ws.affection.Write().SetLastInteractionDay(partner, 10.0f);
            // Content neglect start = 4.0 days; 14.0 - 10.0 == 4.0 -> still <= 4.0 -> blocked
            MARAS_CHECK(!IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), baseInput, 14.0f, false));
            // 15.0 - 10.0 == 5.0 > 4.0 -> allowed
            MARAS_CHECK(IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), baseInput, 15.0f, false));
            // Or bypassed even before 4 days
            MARAS_CHECK(IsPartnerAgencyCheatingAllowedByImmunities(ws.Snapshot(), baseInput, 12.0f, true));
        }
    }

    MARAS_TEST(DomainAgency, PartnerAgencyCheatingChanceTemperamentsStagesAndCaps) {
        DefaultActorMetadataProvider meta{};
        const ActorId partner{ 0x00044101u };
        PartnerAgencyInput input{ .partnerId = partner, .partnerName = "Camilla", .partnerSex = ActorSex::Female };

        auto compute = [&](Temperament temp, RelationshipStatus status, int aff, float daysSince,
                           int secretCount, int childrenCount, bool playerCheating, int rank,
                           bool allowHappy = false, int maxCap = 65) {
            WorldState ws{};
            AddAdult(ws, partner, temp);
            (void)ws.TransitionRelationship(ActorId::Player(), partner, status, 1.0f, ActorId::Player(), meta);
            auto& s = ws.settings.Write();
            s.lonelinessThresholdDays = 2;
            s.multNeglectGrowthStart = 1.0f;   // troubled neglect start = 2.0
            s.multContentNeglectStart = 2.0f;  // content neglect start = 4.0
            s.playerPartnerCheatingAllowWhenHappy = allowHappy;
            s.playerPartnerCheatingEnableNeglect = true;
            s.playerPartnerCheatingEnableRevenge = true;
            s.playerPartnerCheatingEnableHierarchy = true;
            s.playerPartnerCheatingEnableChildrenAnchor = true;
            s.playerPartnerCheatingChanceMultiplier = 1.0f;
            s.playerPartnerCheatingMaxRollCap = maxCap;
            ws.affection.Write().SetPermanent(partner, aff);
            ws.affection.Write().SetLastInteractionDay(partner, 10.0f);
            return ComputePartnerCheatingChance(
                ws.Snapshot(), input, 10.0f + daysSince,
                secretCount, childrenCount, playerCheating, rank);
        };

        auto approxEq = [](float a, float b) { return std::fabs(a - b) < 1e-3f; };

        // Dating stage (1.0x), aff=30 (baseAff=18), daysSince=0, rank=0, no children/cheating
        // Humble = 18 * 0.50 = 9.0
        MARAS_CHECK(approxEq(compute(Temperament::Humble, RelationshipStatus::Dating, 30, 0.0f, 0, 0, false, 0), 9.0f));
        // Proud = 18 * 1.20 = 21.6
        MARAS_CHECK(approxEq(compute(Temperament::Proud, RelationshipStatus::Dating, 30, 0.0f, 0, 0, false, 0), 21.6f));
        // Romantic: aff < 50 -> 1.30x => 23.4; aff=60 & daysSince=1 (<=4) -> 6 * 0.75 = 4.5
        MARAS_CHECK(approxEq(compute(Temperament::Romantic, RelationshipStatus::Dating, 30, 0.0f, 0, 0, false, 0), 23.4f));
        MARAS_CHECK(approxEq(compute(Temperament::Romantic, RelationshipStatus::Dating, 60, 1.0f, 0, 0, false, 0), 4.5f));
        // Independent: daysSince=0 -> 18 * 1.0 = 18.0; daysSince=6 (>2 -> bonusNeglect=(6-2)*2.5=10 -> core=28, 1.35x = 37.8)
        MARAS_CHECK(approxEq(compute(Temperament::Independent, RelationshipStatus::Dating, 30, 0.0f, 0, 0, false, 0), 18.0f));
        MARAS_CHECK(approxEq(compute(Temperament::Independent, RelationshipStatus::Dating, 30, 6.0f, 0, 0, false, 0), 37.8f));
        // Jealous: playerCheating=false -> 18 * 0.70 = 12.6; playerCheating=true -> (18+15) * 1.75 = 57.75
        MARAS_CHECK(approxEq(compute(Temperament::Jealous, RelationshipStatus::Dating, 30, 0.0f, 0, 0, false, 0), 12.6f));
        MARAS_CHECK(approxEq(compute(Temperament::Jealous, RelationshipStatus::Dating, 30, 0.0f, 0, 0, true, 0), 57.75f));

        // Stage multipliers on Engaged / Married (0.80x) and Lover (1.25x):
        MARAS_CHECK(approxEq(compute(Temperament::Independent, RelationshipStatus::Married, 30, 0.0f, 0, 0, false, 0), 14.4f));
        MARAS_CHECK(approxEq(compute(Temperament::Independent, RelationshipStatus::Engaged, 30, 0.0f, 0, 0, false, 0), 14.4f));
        MARAS_CHECK(approxEq(compute(Temperament::Independent, RelationshipStatus::Lover, 30, 0.0f, 0, 0, false, 0), 22.5f));

        // Secret lovers decay (1 -> 0.45x, >=2 -> 0.20x):
        MARAS_CHECK(approxEq(compute(Temperament::Independent, RelationshipStatus::Dating, 30, 0.0f, 1, 0, false, 0), 8.1f));
        MARAS_CHECK(approxEq(compute(Temperament::Independent, RelationshipStatus::Dating, 30, 0.0f, 2, 0, false, 0), 3.6f));

        // Hierarchy rank (+4 for rank=1, +8 for rank>=2) & children mitigation (min(12, count*4)):
        // core = 18 + 4 (rank 1) - 8 (2 children) = 14.0
        MARAS_CHECK(approxEq(compute(Temperament::Independent, RelationshipStatus::Dating, 30, 0.0f, 0, 2, false, 1), 14.0f));
        // core = 18 + 8 (rank 2) - 12 (5 children capped at 12) = 14.0
        MARAS_CHECK(approxEq(compute(Temperament::Independent, RelationshipStatus::Dating, 30, 0.0f, 0, 5, false, 2), 14.0f));

        // Max cap clamping & floor at 0 (children mitigation > baseAff)
        MARAS_CHECK(approxEq(compute(Temperament::Jealous, RelationshipStatus::Dating, 10, 10.0f, 0, 0, true, 2, false, 50), 50.0f));
        MARAS_CHECK(approxEq(compute(Temperament::Humble, RelationshipStatus::Dating, 80, 0.0f, 0, 3, false, 0, true), 0.0f));
    }

    MARAS_TEST(DomainAgency, PartnerAgencyExpiredIntentsAndAffairLifecycle) {
        struct FixedZeroRng final : public IRng {
            float NextFloat(float minVal = 0.0f, float = 1.0f) override { return minVal; }
            std::int32_t NextInt(std::int32_t minVal, std::int32_t) override { return minVal; }
        };

        DefaultActorMetadataProvider meta{};
        FixedZeroRng alwaysRollRng{};

        const ActorId p1{ 0x00044201u };
        const ActorId p2{ 0x00044202u };
        const ActorId p3{ 0x00044203u };
        const ActorId p4{ 0x00044204u };
        const ActorId p5{ 0x00044205u };
        const ActorId lover1{ 0x00044211u };
        const ActorId lover3{ 0x00044213u };

        WorldState ws{};
        ws.settings.Write().enablePlayerPolygamy = true;
        ws.settings.Write().playerPartnerCheatingAgencyEnabled = true;
        ws.settings.Write().playerPartnerOpenRelAgencyEnabled = true;
        ws.settings.Write().playerPartnerAgencyEnableForceGreets = true;
        ws.settings.Write().lonelinessThresholdDays = 2;  // TTL = 4, Escalation = 4, MinBreakupAge = 3

        for (auto [pid, temp] : std::array<std::pair<ActorId, Temperament>, 5>{ {
                 { p1, Temperament::Humble },
                 { p2, Temperament::Jealous },
                 { p3, Temperament::Romantic },
                 { p4, Temperament::Independent },
                 { p5, Temperament::Proud } } }) {
            AddAdult(ws, pid, temp);
            (void)ws.TransitionRelationship(ActorId::Player(), pid, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
            ws.affection.Write().SetLastInteractionDay(pid, 28.0f);
        }

        // p1: Expired ConfessTalking intent -> ExpiredIntentConfessEscalatePhysical
        ws.affection.Write().SetPermanent(p1, 40);
        ws.relationships.Write().SetPendingIntent(p1, PendingPartnerIntentRecord{
            .type = PartnerIntentType::ConfessTalking,
            .createdGameDay = 10.0f,
            .relatedLover = lover1
        });

        // p2: Expired SuggestClose intent -> ExpiredIntentSuggestClosePenalty (-12 affection)
        ws.affection.Write().SetPermanent(p2, 40);
        ws.relationships.Write().SetPendingIntent(p2, PendingPartnerIntentRecord{
            .type = PartnerIntentType::SuggestClose,
            .createdGameDay = 10.0f
        });

        // p3: Talking affair past escalation age (>= 4 days) + high affection (75) with Romantic triggers
        // EscalateTalkingToPhysical AND BreakupClosedAffairLover with triggerConfessIntent == true
        ws.affection.Write().SetPermanent(p3, 75);
        (void)ws.RecordCheatingIncident(
            p3, ActorId::Player(), lover3, true,
            AffairType::Lover, AffairStatus::Ongoing, AffairStage::Talking, 5.0f);

        // p4: Closed pair, neglected, Independent -> SuggestOpenIntent + SeekSecretAffair
        ws.affection.Write().SetPermanent(p4, 20);
        ws.affection.Write().SetLastInteractionDay(p4, 1.0f);

        // p5: Open pair, Jealous is SuggestClose; Proud can emit SeekOpenLover & SuggestCloseIntent
        (void)ws.SetPairOpen(ActorId::Player(), p5, true, 5.0f);
        ws.affection.Write().SetPermanent(p5, 80);

        const std::vector<PartnerAgencyInput> inputs{
            { p1, "HumbleSpouse", ActorSex::Female, false, false },
            { p2, "JealousSpouse", ActorSex::Female, false, false },
            { p3, "RomanticSpouse", ActorSex::Female, false, false },
            { p4, "IndepSpouse", ActorSex::Female, false, false },
            { p5, "ProudOpenSpouse", ActorSex::Female, false, false }
        };

        const auto plans = EvaluatePartnerAgencyActions(ws.Snapshot(), inputs, 30.0f, alwaysRollRng);

        auto findPlan = [&](ActorId pid, PartnerAgencyActionType t) -> const PartnerAgencyActionPlan* {
            for (const auto& plan : plans) {
                if (plan.partnerId == pid && plan.type == t) {
                    return &plan;
                }
            }
            return nullptr;
        };

        const auto* p1Exp = findPlan(p1, PartnerAgencyActionType::ExpiredIntentConfessEscalatePhysical);
        MARAS_REQUIRE(p1Exp != nullptr);
        MARAS_CHECK(p1Exp->escalateTalkingToPhysical);
        MARAS_CHECK_EQ(p1Exp->relatedLoverId, lover1);

        const auto* p2Exp = findPlan(p2, PartnerAgencyActionType::ExpiredIntentSuggestClosePenalty);
        MARAS_REQUIRE(p2Exp != nullptr);
        MARAS_CHECK_EQ(p2Exp->permanentAffectionDelta, -12);

        const auto* p3Esc = findPlan(p3, PartnerAgencyActionType::EscalateTalkingToPhysical);
        MARAS_REQUIRE(p3Esc != nullptr);
        MARAS_CHECK_EQ(p3Esc->relatedLoverId, lover3);

        const auto* p3Break = findPlan(p3, PartnerAgencyActionType::BreakupClosedAffairLover);
        MARAS_REQUIRE(p3Break != nullptr);
        MARAS_CHECK(p3Break->triggerConfessIntent);

        MARAS_CHECK(findPlan(p4, PartnerAgencyActionType::SuggestOpenIntent) != nullptr);
        MARAS_CHECK(findPlan(p4, PartnerAgencyActionType::SeekSecretAffair) != nullptr);
        MARAS_CHECK(findPlan(p5, PartnerAgencyActionType::SuggestCloseIntent) != nullptr);
        MARAS_CHECK(findPlan(p5, PartnerAgencyActionType::SeekOpenLover) != nullptr);
        MARAS_CHECK(findPlan(p5, PartnerAgencyActionType::SeekSecretAffair) == nullptr);

        // ConfessAffairIntent when ongoing affair is younger than MinSideLoverAgeForBreakupDays (3.0)
        WorldState wsConf{};
        AddAdult(wsConf, p1, Temperament::Humble);
        (void)wsConf.TransitionRelationship(ActorId::Player(), p1, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        wsConf.settings.Write().playerPartnerAgencyEnableForceGreets = true;
        wsConf.settings.Write().lonelinessThresholdDays = 2;
        wsConf.affection.Write().SetPermanent(p1, 65);
        wsConf.affection.Write().SetLastInteractionDay(p1, 29.0f);
        (void)wsConf.RecordCheatingIncident(
            p1, ActorId::Player(), lover1, true,
            AffairType::Lover, AffairStatus::Ongoing, AffairStage::Physical, 29.5f);
        const auto confPlans = EvaluatePartnerAgencyActions(
            wsConf.Snapshot(), { { p1, "HumbleSpouse", ActorSex::Female, false, false } }, 30.0f, alwaysRollRng);
        bool sawConfessIntent = false;
        for (const auto& plan : confPlans) {
            if (plan.partnerId == p1 && plan.type == PartnerAgencyActionType::ConfessAffairIntent) {
                sawConfessIntent = true;
                MARAS_CHECK(plan.triggerConfessIntent);
            }
        }
        MARAS_CHECK(sawConfessIntent);
    }

    MARAS_TEST(DomainAgency, PartnerAgencyHomeArrivalCooldownAndEventBranching) {
        struct FixedZeroRng final : public IRng {
            float NextFloat(float minVal = 0.0f, float = 1.0f) override { return minVal; }
            std::int32_t NextInt(std::int32_t minVal, std::int32_t) override { return minVal; }
        };

        DefaultActorMetadataProvider meta{};
        FixedZeroRng alwaysRollRng{};
        const ActorId spouse{ 0x00044301u };
        const ActorId lover{ 0x00044302u };
        const LocationId homeA{ 0x00044310u };
        const LocationId homeB{ 0x00044311u };
        const CellId homeCell{ 0x00044320u };
        const CellId otherCell{ 0x00044321u };

        WorldState ws{};
        AddAdult(ws, spouse, Temperament::Romantic);
        (void)ws.TransitionRelationship(ActorId::Player(), spouse, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        ws.settings.Write().playerPartnerAgencyEnableHomeArrivalEvents = true;
        ws.settings.Write().lonelinessThresholdDays = 2;  // TTL = 4.0, HomeArrivalCooldown = 2.0

        SpatialActorSnapshot spatial{};
        auto populateSpatial = [&](CellId spouseCell) {
            spatial.Clear();
            spatial.SetMetadata(30.0f, 1u);
            LoadedActorSample pSample{};
            pSample.refId = RefId::Player();
            pSample.parentCellId = homeCell;
            LoadedActorSample sSample{};
            sSample.refId = spouse.AsRefId();
            sSample.parentCellId = spouseCell;
            spatial.AddSample(pSample);
            spatial.AddSample(sSample);
            spatial.FinalizeSortAndDedupe();
        };

        // 1. Expired pending intent is skipped for PendingIntentForcegreet, falling through to event roll
        //    Requires residence AND an actual active non-player Lover for open-rel scenarios (C4)
        populateSpatial(homeCell);
        (void)ws.household.Write().RegisterHouse(HouseId{ homeA.raw() }, RefId{ 0x00044312u });
        (void)ws.household.Write().RegisterHouse(HouseId{ homeB.raw() }, RefId{ 0x00044313u });
        (void)ws.household.Write().AssignTenant(spouse.raw(), HouseId{ homeA.raw() }, true, false);
        ws.relationships.Write().SetPendingIntent(spouse, PendingPartnerIntentRecord{
            .type = PartnerIntentType::SuggestOpen,
            .createdGameDay = 10.0f  // age 20.0 >= TTL 4.0 -> expired
        });
        (void)ws.SetPairOpen(ActorId::Player(), spouse, true, 5.0f);
        // Open partner with NO side lover must NOT trigger
        MARAS_CHECK(!EvaluatePartnerHomeArrival(ws.Snapshot(), spatial, homeA, false, 20, 30.0f, alwaysRollRng).has_value());
        // Add real open side lover
        AddAdult(ws, lover);
        (void)ws.TransitionRelationship(spouse, lover, RelationshipStatus::Lover, 6.0f, spouse, meta);
        {
            const auto plan = EvaluatePartnerHomeArrival(ws.Snapshot(), spatial, homeA, false, 20, 30.0f, alwaysRollRng);
            MARAS_REQUIRE(plan.has_value());
            MARAS_CHECK_EQ(plan->kind, HomeArrivalKind::OpenDateInHouse);
            MARAS_CHECK_EQ(plan->relatedLoverId, lover);
        }

        // 2. Same Open pair with tavern marker present (50% roll succeeds under FixedZeroRng) OR partner not in cell -> OpenDateLetter
        {
            const auto planTavern = EvaluatePartnerHomeArrival(ws.Snapshot(), spatial, homeA, true, 20, 30.0f, alwaysRollRng);
            MARAS_REQUIRE(planTavern.has_value());
            MARAS_CHECK_EQ(planTavern->kind, HomeArrivalKind::OpenDateLetter);
            MARAS_CHECK_EQ(planTavern->relatedLoverId, lover);

            populateSpatial(otherCell);
            const auto planAwayNoTavern = EvaluatePartnerHomeArrival(ws.Snapshot(), spatial, homeA, false, 20, 30.0f, alwaysRollRng);
            MARAS_CHECK(!planAwayNoTavern.has_value());
            const auto planAway = EvaluatePartnerHomeArrival(ws.Snapshot(), spatial, homeA, true, 20, 30.0f, alwaysRollRng);
            MARAS_REQUIRE(planAway.has_value());
            MARAS_CHECK_EQ(planAway->kind, HomeArrivalKind::OpenDateLetter);
            MARAS_CHECK_EQ(planAway->relatedLoverId, lover);
        }

        // 3. Per-location cooldown blocks homeA; moving spouse to homeB allows homeB
        ws.cooldowns.Write().lastHomeArrivalEventDayByLoc[homeA] = 29.5f;  // elapsed 0.5 < 2.0
        {
            const auto blocked = EvaluatePartnerHomeArrival(ws.Snapshot(), spatial, homeA, true, 20, 30.0f, alwaysRollRng);
            MARAS_CHECK(!blocked.has_value());
            // Spouse still resides at homeA -> homeB blocked until reassigned
            MARAS_CHECK(!EvaluatePartnerHomeArrival(ws.Snapshot(), spatial, homeB, true, 20, 30.0f, alwaysRollRng).has_value());
            (void)ws.household.Write().AssignTenant(spouse.raw(), HouseId{ homeB.raw() }, true, false);
            const auto allowedOtherHome = EvaluatePartnerHomeArrival(ws.Snapshot(), spatial, homeB, true, 20, 30.0f, alwaysRollRng);
            MARAS_REQUIRE(allowedOtherHome.has_value());
            MARAS_CHECK_EQ(allowedOtherHome->kind, HomeArrivalKind::OpenDateLetter);
        }

        // 4. Ongoing Talking vs Physical secret affairs -> Letter (with tavern) and InHouse (partner in cell, no tavern)
        (void)ws.SetPairOpen(ActorId::Player(), spouse, false, 20.0f);
        (void)ws.RecordCheatingIncident(
            spouse, ActorId::Player(), lover, true,
            AffairType::Lover, AffairStatus::Ongoing, AffairStage::Talking, 25.0f);
        {
            const auto talkLetter = EvaluatePartnerHomeArrival(ws.Snapshot(), spatial, homeB, true, 20, 30.0f, alwaysRollRng);
            MARAS_REQUIRE(talkLetter.has_value());
            MARAS_CHECK_EQ(talkLetter->kind, HomeArrivalKind::CheatingTalkingLetter);
            MARAS_CHECK_EQ(talkLetter->relatedLoverId, lover);

            populateSpatial(homeCell);
            const auto talkInHouse = EvaluatePartnerHomeArrival(ws.Snapshot(), spatial, homeB, false, 20, 30.0f, alwaysRollRng);
            MARAS_REQUIRE(talkInHouse.has_value());
            MARAS_CHECK_EQ(talkInHouse->kind, HomeArrivalKind::CheatingTalkingInHouse);
            MARAS_CHECK_EQ(talkInHouse->relatedLoverId, lover);
        }

        (void)ws.RecordCheatingIncident(
            spouse, ActorId::Player(), lover, true,
            AffairType::Lover, AffairStatus::Ongoing, AffairStage::Physical, 29.0f);
        {
            const auto physInHouse = EvaluatePartnerHomeArrival(ws.Snapshot(), spatial, homeB, false, 20, 30.0f, alwaysRollRng);
            MARAS_REQUIRE(physInHouse.has_value());
            MARAS_CHECK_EQ(physInHouse->kind, HomeArrivalKind::CheatingPhysicalInHouse);

            populateSpatial(otherCell);
            const auto physLetter = EvaluatePartnerHomeArrival(ws.Snapshot(), spatial, homeB, true, 20, 30.0f, alwaysRollRng);
            MARAS_REQUIRE(physLetter.has_value());
            MARAS_CHECK_EQ(physLetter->kind, HomeArrivalKind::CheatingPhysicalLetter);
        }
    }

    MARAS_TEST(DomainAgency, MatchmakingOrientationMatrix) {
        MARAS_CHECK(IsOrientationCompatible(MatchmakingOrientation::Any, ActorSex::Unknown, ActorSex::Unknown));
        MARAS_CHECK(!IsOrientationCompatible(MatchmakingOrientation::Heterosexual, ActorSex::Unknown, ActorSex::Female));
        MARAS_CHECK(!IsOrientationCompatible(MatchmakingOrientation::Gay, ActorSex::Unknown, ActorSex::Male));
        MARAS_CHECK(!IsOrientationCompatible(MatchmakingOrientation::Lesbian, ActorSex::Female, ActorSex::Unknown));

        MARAS_CHECK(IsOrientationCompatible(MatchmakingOrientation::Gay, ActorSex::Male, ActorSex::Male));
        MARAS_CHECK(!IsOrientationCompatible(MatchmakingOrientation::Gay, ActorSex::Female, ActorSex::Female));
        MARAS_CHECK(!IsOrientationCompatible(MatchmakingOrientation::Gay, ActorSex::Male, ActorSex::Female));

        MARAS_CHECK(IsOrientationCompatible(MatchmakingOrientation::Lesbian, ActorSex::Female, ActorSex::Female));
        MARAS_CHECK(!IsOrientationCompatible(MatchmakingOrientation::Lesbian, ActorSex::Male, ActorSex::Male));

        MARAS_CHECK(IsOrientationCompatible(MatchmakingOrientation::HeteroAndGay, ActorSex::Male, ActorSex::Female));
        MARAS_CHECK(IsOrientationCompatible(MatchmakingOrientation::HeteroAndGay, ActorSex::Male, ActorSex::Male));
        MARAS_CHECK(!IsOrientationCompatible(MatchmakingOrientation::HeteroAndGay, ActorSex::Female, ActorSex::Female));

        MARAS_CHECK(IsOrientationCompatible(MatchmakingOrientation::HeteroAndLesbian, ActorSex::Male, ActorSex::Female));
        MARAS_CHECK(IsOrientationCompatible(MatchmakingOrientation::HeteroAndLesbian, ActorSex::Female, ActorSex::Female));
        MARAS_CHECK(!IsOrientationCompatible(MatchmakingOrientation::HeteroAndLesbian, ActorSex::Male, ActorSex::Male));
    }

    MARAS_TEST(DomainAgency, MatchmakingRollActionSlotsCapsAndSettingsGates) {
        SettingsData settings{};
        settings.diceRollChanceNewDating = 0;
        settings.diceRollChanceNewEngaged = 0;
        settings.diceRollChanceNewLoverAllowed = 0;
        settings.diceRollChanceNewLoverCheating = 100;
        settings.diceRollChanceAdvance = 0;
        settings.diceRollChanceBreakup = 100;
        settings.diceRollChanceOpenClose = 100;

        // With all three boolean gates disabled, total positive weight is 0 -> empty slots
        settings.matchmakingAllowCheating = false;
        settings.matchmakingAllowBreakups = false;
        settings.matchmakingAllowOpenClose = false;
        DeterministicRng rng{ 101u };
        MARAS_CHECK(RollActionSlots(settings, 5, rng).empty());

        // Enable only Advance with 100 weight and request 6 slots -> capped at 3 per MatchmakingActionKind
        settings.diceRollChanceNewDating = 0;
        settings.diceRollChanceNewLoverCheating = 0;
        settings.diceRollChanceBreakup = 0;
        settings.diceRollChanceOpenClose = 0;
        settings.diceRollChanceAdvance = 100;
        const auto advOnly = RollActionSlots(settings, 6, rng);
        MARAS_REQUIRE_EQ(advOnly.size(), std::size_t{ 3 });
        for (const auto& s : advOnly) {
            MARAS_CHECK_EQ(s.action, MatchmakingActionKind::Advance);
        }

        // Enable NewDating + Advance with maxSlots = 5 and check maxSlots respected
        settings.diceRollChanceNewDating = 50;
        settings.diceRollChanceAdvance = 50;
        const auto mixed = RollActionSlots(settings, 5, rng);
        MARAS_REQUIRE_EQ(mixed.size(), std::size_t{ 5 });
        int newCount = 0;
        int advCount = 0;
        for (const auto& s : mixed) {
            if (s.action == MatchmakingActionKind::New) ++newCount;
            if (s.action == MatchmakingActionKind::Advance) ++advCount;
        }
        MARAS_CHECK(newCount <= 3 && advCount <= 3);
    }

    MARAS_TEST(DomainAgency, MatchmakingFindEligiblePairForSlotAllActionKinds) {
        DefaultActorMetadataProvider meta{};
        DeterministicRng rng{ 303u };

        const ActorId mSingle{ 0x00044401u };
        const ActorId fSingle{ 0x00044402u };
        const ActorId mMarried{ 0x00044403u };
        const ActorId fMarried{ 0x00044404u };
        const std::vector<NpcMatchmakingProfile> npcs{
            { mSingle, "A", ActorSex::Male, SocialClass::Working, SkillType::Warrior, Temperament::Proud },
            { fSingle, "B", ActorSex::Female, SocialClass::Working, SkillType::Mage, Temperament::Humble },
            { mMarried, "C", ActorSex::Male, SocialClass::Working, SkillType::Rogue, Temperament::Independent },
            { fMarried, "D", ActorSex::Female, SocialClass::Working, SkillType::Orator, Temperament::Romantic }
        };

        WorldState ws{};
        for (const auto& p : npcs) {
            AddAdult(ws, p.actorId, p.temperament);
        }
        ws.settings.Write().matchmakingEnabled = true;
        ws.settings.Write().matchmakingOrientation = MatchmakingOrientation::Heterosexual;
        ws.settings.Write().matchmakingAllowCheating = true;
        ws.settings.Write().matchmakingAllowBreakups = true;
        ws.settings.Write().matchmakingAllowOpenClose = true;
        (void)ws.TransitionRelationship(mMarried, fMarried, RelationshipStatus::Married, 1.0f, mMarried, meta);

        // New Lover (cheating=true): only pairs where >=1 side has an exclusive main partner
        {
            const auto prop = FindEligiblePairForSlot(
                ws.Snapshot(), npcs,
                MatchmakingActionSlot{ MatchmakingActionKind::New, RelationshipStatus::Lover, true, false },
                20.0f, rng);
            MARAS_REQUIRE(prop.has_value());
            MARAS_CHECK(
                prop->actorA == mMarried || prop->actorA == fMarried ||
                prop->actorB == mMarried || prop->actorB == fMarried);
        }

        // New Lover (cheating=false): excludes exclusive main partners (mSingle + fSingle only)
        {
            const auto prop = FindEligiblePairForSlot(
                ws.Snapshot(), npcs,
                MatchmakingActionSlot{ MatchmakingActionKind::New, RelationshipStatus::Lover, false, false },
                20.0f, rng);
            MARAS_REQUIRE(prop.has_value());
            MARAS_CHECK(
                (prop->actorA == mSingle && prop->actorB == fSingle) ||
                (prop->actorA == fSingle && prop->actorB == mSingle));
        }

        // OpenClose toggles isOpen false -> true on NPC Married pair, never touches Player pair
        (void)ws.TransitionRelationship(ActorId::Player(), mSingle, RelationshipStatus::Dating, 1.0f, ActorId::Player(), meta);
        {
            const auto propOpen = FindEligiblePairForSlot(
                ws.Snapshot(), npcs,
                MatchmakingActionSlot{ MatchmakingActionKind::OpenClose, RelationshipStatus::Unknown, false, false },
                20.0f, rng);
            MARAS_REQUIRE(propOpen.has_value());
            MARAS_CHECK(!propOpen->actorA.IsPlayer() && !propOpen->actorB.IsPlayer());
            MARAS_CHECK(propOpen->slot.openTarget);
        }

        // Breakup maps Married -> Divorced
        {
            const auto propBreak = FindEligiblePairForSlot(
                ws.Snapshot(), npcs,
                MatchmakingActionSlot{ MatchmakingActionKind::Breakup, RelationshipStatus::Unknown, false, false },
                20.0f, rng);
            MARAS_REQUIRE(propBreak.has_value());
            MARAS_CHECK_EQ(propBreak->slot.targetStatus, RelationshipStatus::Divorced);
        }

        // Advance transitions: Lover without main -> Dating; Dating -> Engaged; Engaged -> Married
        WorldState wsAdv{};
        AddAdult(wsAdv, mSingle);
        AddAdult(wsAdv, fSingle);
        wsAdv.settings.Write().matchmakingEnabled = true;

        (void)wsAdv.TransitionRelationship(mSingle, fSingle, RelationshipStatus::Lover, 1.0f, mSingle, meta);
        auto p1 = FindEligiblePairForSlot(
            wsAdv.Snapshot(), npcs,
            MatchmakingActionSlot{ MatchmakingActionKind::Advance, RelationshipStatus::Unknown, false, false },
            20.0f, rng);
        MARAS_REQUIRE(p1.has_value());
        MARAS_CHECK_EQ(p1->slot.targetStatus, RelationshipStatus::Dating);

        (void)wsAdv.TransitionRelationship(mSingle, fSingle, RelationshipStatus::Dating, 2.0f, mSingle, meta);
        auto p2 = FindEligiblePairForSlot(
            wsAdv.Snapshot(), npcs,
            MatchmakingActionSlot{ MatchmakingActionKind::Advance, RelationshipStatus::Unknown, false, false },
            20.0f, rng);
        MARAS_REQUIRE(p2.has_value());
        MARAS_CHECK_EQ(p2->slot.targetStatus, RelationshipStatus::Engaged);

        (void)wsAdv.TransitionRelationship(mSingle, fSingle, RelationshipStatus::Engaged, 3.0f, mSingle, meta);
        auto p3 = FindEligiblePairForSlot(
            wsAdv.Snapshot(), npcs,
            MatchmakingActionSlot{ MatchmakingActionKind::Advance, RelationshipStatus::Unknown, false, false },
            20.0f, rng);
        MARAS_REQUIRE(p3.has_value());
        MARAS_CHECK_EQ(p3->slot.targetStatus, RelationshipStatus::Married);
    }

    MARAS_TEST(DomainAgency, NpcMatchmakerSkipsDeceasedCooldownsAndPlayerMainPartners) {
        WorldState ws{};
        DefaultActorMetadataProvider meta{};
        DeterministicRng rng{ 404u };

        ws.settings.Write().matchmakingEnabled = true;
        ws.settings.Write().matchmakingOrientation = MatchmakingOrientation::Heterosexual;
        ws.settings.Write().matchmakingMaxSuggestions = 2;
        ws.settings.Write().matchmakingNpcCooldownDays = 14;
        ws.settings.Write().diceRollChanceNewDating = 100;
        ws.settings.Write().diceRollChanceNewEngaged = 0;
        ws.settings.Write().diceRollChanceNewLoverAllowed = 0;
        ws.settings.Write().diceRollChanceNewLoverCheating = 0;
        ws.settings.Write().diceRollChanceAdvance = 0;
        ws.settings.Write().diceRollChanceBreakup = 0;
        ws.settings.Write().diceRollChanceOpenClose = 0;

        const ActorId deadMale{ 0x00044501u };
        const ActorId cooldownFemale{ 0x00044502u };
        const ActorId playerSpouse{ 0x00044503u };
        const ActorId freeMale{ 0x00044504u };
        const ActorId freeFemale{ 0x00044505u };
        for (ActorId id : { deadMale, cooldownFemale, playerSpouse, freeMale, freeFemale }) {
            AddAdult(ws, id);
        }

        DeceasedActorRecord deadRec{};
        deadRec.refId = deadMale.AsRefId();
        deadRec.baseId = BaseId{ deadMale.raw() };
        deadRec.deathTimestamp = 2.0f;
        ws.deceased.Write().UpsertRecord(std::move(deadRec));

        ws.cooldowns.Write().npcLastMatchmakingChangeDay[cooldownFemale] = 19.0f;
        (void)ws.TransitionRelationship(ActorId::Player(), playerSpouse, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);

        const std::vector<NpcMatchmakingProfile> npcs{
            { deadMale, "DeadMale", ActorSex::Male, SocialClass::Working, SkillType::Warrior, Temperament::Proud },
            { cooldownFemale, "CooldownFem", ActorSex::Female, SocialClass::Working, SkillType::Mage, Temperament::Humble },
            { playerSpouse, "PlayerSpouse", ActorSex::Female, SocialClass::Working, SkillType::Rogue, Temperament::Romantic },
            { freeMale, "FreeMale", ActorSex::Male, SocialClass::Working, SkillType::Warrior, Temperament::Proud },
            { freeFemale, "FreeFemale", ActorSex::Female, SocialClass::Working, SkillType::Orator, Temperament::Independent }
        };

        const auto proposals = GenerateDiceRollProposals(ws.Snapshot(), npcs, 20.0f, rng);
        MARAS_REQUIRE(!proposals.empty());
        for (const auto& prop : proposals) {
            MARAS_CHECK(
                (prop.actorA == freeMale && prop.actorB == freeFemale) ||
                (prop.actorA == freeFemale && prop.actorB == freeMale));
        }

        // Same-sex-only pool under Heterosexual setting -> 0 proposals
        const std::vector<NpcMatchmakingProfile> twoMales{ npcs[3], npcs[0] };
        MARAS_CHECK(GenerateDiceRollProposals(ws.Snapshot(), twoMales, 20.0f, rng).empty());
    }

    MARAS_TEST(DomainAgency, BanterSceneSetupAndCheatingFallbacks) {
        DefaultActorMetadataProvider meta{};

        // 1. FindBanterCoupleCandidates detects cheating (cheater, paramour) via InfidelityRules
        //    even when enableScenes_Lover == false and only enableScenes_CheatingDiscovered == true
        {
            WorldState ws{};
            const ActorId cheater{ 0x00045001u };
            const ActorId victim{ 0x00045002u };
            const ActorId paramour{ 0x00045003u };
            AddAdult(ws, cheater);
            AddAdult(ws, victim);
            AddAdult(ws, paramour);
            (void)ws.TransitionRelationship(cheater, victim, RelationshipStatus::Married, 1.0f, cheater, meta);
            (void)ws.TransitionRelationship(cheater, paramour, RelationshipStatus::Lover, 2.0f, cheater, meta);

            ws.settings.Write().enableScenes = true;
            ws.settings.Write().enableScenes_Married = false;
            ws.settings.Write().enableScenes_Lover = false;
            ws.settings.Write().enableScenes_Cheating = false;
            ws.settings.Write().enableScenes_CheatingDiscovered = true;
            ws.settings.Write().enableScenes_CheatingCaught = false;

            SpatialActorSnapshot spatial{};
            LoadedActorSample player{};
            player.refId = RefId::Player();
            player.flags = LoadedActorFlags::Is3DLoaded | LoadedActorFlags::HasCurrentProcess;
            LoadedActorSample sCheater{};
            sCheater.refId = cheater.AsRefId();
            sCheater.flags = LoadedActorFlags::Is3DLoaded | LoadedActorFlags::HasCurrentProcess | LoadedActorFlags::HasActorTypeNpc;
            LoadedActorSample sParamour{};
            sParamour.refId = paramour.AsRefId();
            sParamour.flags = LoadedActorFlags::Is3DLoaded | LoadedActorFlags::HasCurrentProcess | LoadedActorFlags::HasActorTypeNpc;
            spatial.Clear();
            spatial.SetMetadata(10.0f, 1u);
            spatial.AddSample(player);
            spatial.AddSample(sCheater);
            spatial.AddSample(sParamour);
            spatial.FinalizeSortAndDedupe();

            const auto cands = FindBanterCoupleCandidates(ws.Snapshot(), spatial, 3000.0f, 10.0f);
            MARAS_REQUIRE_EQ(cands.size(), std::size_t{ 1 });
            MARAS_CHECK(cands[0].isCheating);
        }

        // 2. Cheating fallback cascades & player-victim forcing
        {
            WorldState ws{};
            const ActorId npcHusb{ 0x00045101u };
            const ActorId npcWife{ 0x00045102u };
            const ActorId npcLover{ 0x00045103u };
            const ActorId playerSpouse{ 0x00045104u };
            const ActorId playerParamour{ 0x00045105u };
            for (ActorId id : { npcHusb, npcWife, npcLover, playerSpouse, playerParamour }) {
                AddAdult(ws, id);
            }
            (void)ws.TransitionRelationship(npcHusb, npcWife, RelationshipStatus::Married, 1.0f, npcHusb, meta);
            (void)ws.TransitionRelationship(npcWife, npcLover, RelationshipStatus::Lover, 2.0f, npcWife, meta);
            (void)ws.affairs.Write().RecordIncident(
                npcWife, npcHusb, npcLover, true, AffairType::Casual, AffairStatus::Ongoing, AffairStage::Physical, 2.0f);
            (void)ws.TransitionRelationship(ActorId::Player(), playerSpouse, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
            (void)ws.TransitionRelationship(playerSpouse, playerParamour, RelationshipStatus::Lover, 2.0f, playerSpouse, meta);
            (void)ws.affairs.Write().RecordIncident(
                playerSpouse, ActorId::Player(), playerParamour, true, AffairType::Casual, AffairStatus::Ongoing, AffairStage::Physical, 2.0f);

            DeterministicRng rng{ 77u };
            CheatingSceneEnvironment fullEnv{
                .hasSexFramework = true,
                .isInterior = true,
                .hasBedsNearby = true,
                .allowCaught = true,
            };

            // Only Caught enabled with beds+interior+framework -> always returns 2
            ws.settings.Write().enableScenes_Cheating = false;
            ws.settings.Write().enableScenes_CheatingDiscovered = false;
            ws.settings.Write().enableScenes_CheatingCaught = true;
            for (int k = 0; k < 5; ++k) {
                MARAS_CHECK_EQ(SelectCheatingSceneKindWithFallbacks(ws.Snapshot(), npcWife, npcLover, fullEnv, rng), 2);
            }

            // allowCaught = false drops to -1 when only Caught is enabled
            auto noCaughtEnv = fullEnv;
            noCaughtEnv.allowCaught = false;
            MARAS_CHECK_EQ(SelectCheatingSceneKindWithFallbacks(ws.Snapshot(), npcWife, npcLover, noCaughtEnv, rng), -1);

            // Discovered enabled -> falls back from Caught (2) to Discovered (1)
            ws.settings.Write().enableScenes_CheatingDiscovered = true;
            MARAS_CHECK_EQ(SelectCheatingSceneKindWithFallbacks(ws.Snapshot(), npcWife, npcLover, noCaughtEnv, rng), 1);

            // Player victim forces CheatingSecret (0): returns -1 if Secret disabled, 0 if enabled
            MARAS_CHECK_EQ(SelectCheatingSceneKindWithFallbacks(ws.Snapshot(), playerSpouse, playerParamour, fullEnv, rng), -1);
            ws.settings.Write().enableScenes_Cheating = true;
            for (int k = 0; k < 5; ++k) {
                MARAS_CHECK_EQ(SelectCheatingSceneKindWithFallbacks(ws.Snapshot(), playerSpouse, playerParamour, fullEnv, rng), 0);
            }

            // Scene setup: swap non-cheating npc1 with cheating npc2, move npc1MainPartner only when type >= 1
            ws.settings.Write().enableScenes_Cheating = false;
            ws.settings.Write().enableScenes_CheatingDiscovered = true;
            ws.settings.Write().enableScenes_CheatingCaught = false;
            const auto plan = PlanBanterSceneSetup(
                ws.Snapshot(),
                BanterSceneSetupInput{ npcLover, npcWife, "", fullEnv },
                rng);
            MARAS_REQUIRE(plan.valid);
            MARAS_CHECK_EQ(plan.sceneKind, BanterSceneKind::CheatingDiscovered);
            MARAS_CHECK(plan.sceneIdx >= 0 && plan.sceneIdx <= 5);
            MARAS_CHECK_EQ(plan.npc1, npcWife);
            MARAS_CHECK_EQ(plan.npc2, npcLover);
            MARAS_CHECK_EQ(plan.npc1MainPartner, npcHusb);
            MARAS_CHECK(plan.shouldExposeNpc1Affair);
            MARAS_CHECK(plan.needsPartnerMove);
            MARAS_CHECK(!plan.shouldSetupSexScene);
        }

        // 3. Dual cheaters (sceneIdx == 4), open-relationship swaps, forced scenarios & player-cheater guard
        {
            WorldState ws{};
            const ActorId sp1{ 0x00045201u };
            const ActorId husb1{ 0x00045202u };
            const ActorId sp2{ 0x00045203u };
            const ActorId husb2{ 0x00045204u };
            for (ActorId id : { sp1, husb1, sp2, husb2 }) {
                AddAdult(ws, id);
            }
            (void)ws.TransitionRelationship(sp1, husb1, RelationshipStatus::Married, 1.0f, sp1, meta);
            (void)ws.TransitionRelationship(sp2, husb2, RelationshipStatus::Married, 1.0f, sp2, meta);
            (void)ws.TransitionRelationship(sp1, sp2, RelationshipStatus::Lover, 2.0f, sp1, meta);

            DeterministicRng rng{ 13u };
            MARAS_CHECK_EQ(SelectCheatingSceneVariantIndex(ws.Snapshot(), sp1, sp2, 0, 2, rng), 4);

            // Player cheating with husb1 (while Player is already married to sp1) should return invalid plan for banter
            (void)ws.TransitionRelationship(ActorId::Player(), sp1, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
            (void)ws.TransitionRelationship(ActorId::Player(), husb1, RelationshipStatus::Lover, 2.0f, ActorId::Player(), meta);
            (void)ws.affairs.Write().RecordIncident(
                ActorId::Player(), sp1, husb1, true, AffairType::Casual, AffairStatus::Ongoing, AffairStage::Physical, 2.0f);
            const auto playerPlan = PlanBanterSceneSetup(
                ws.Snapshot(),
                BanterSceneSetupInput{ ActorId::Player(), husb1, "", CheatingSceneEnvironment{} },
                rng);
            MARAS_CHECK(!playerPlan.valid);

            // Forced physical scenario sets npc1MainPartner = Player, exposes affair, and gates sex scene on hasSexFramework
            const auto forcedPhysWithFramework = PlanBanterSceneSetup(
                ws.Snapshot(),
                BanterSceneSetupInput{ sp1, sp2, "cheating_physical_letter", CheatingSceneEnvironment{ .hasSexFramework = true } },
                rng);
            MARAS_REQUIRE(forcedPhysWithFramework.valid);
            MARAS_CHECK(forcedPhysWithFramework.isForced);
            MARAS_CHECK(forcedPhysWithFramework.shouldExposeNpc1Affair);
            MARAS_CHECK(forcedPhysWithFramework.shouldSetupSexScene);
            MARAS_CHECK_EQ(forcedPhysWithFramework.sceneKind, BanterSceneKind::CheatingSecret);
            MARAS_CHECK_EQ(forcedPhysWithFramework.npc1MainPartner, ActorId::Player());
            MARAS_CHECK_EQ(forcedPhysWithFramework.npc2MainPartner, husb2);

            const auto forcedPhysNoFramework = PlanBanterSceneSetup(
                ws.Snapshot(),
                BanterSceneSetupInput{ sp1, sp2, "cheating_physical_letter", CheatingSceneEnvironment{ .hasSexFramework = false } },
                rng);
            MARAS_REQUIRE(forcedPhysNoFramework.valid);
            MARAS_CHECK(forcedPhysNoFramework.isForced);
            MARAS_CHECK(forcedPhysNoFramework.shouldExposeNpc1Affair);
            MARAS_CHECK(!forcedPhysNoFramework.shouldSetupSexScene);
            MARAS_CHECK_EQ(forcedPhysNoFramework.sceneKind, BanterSceneKind::CheatingSecret);

            // Invalid forced scenario returns invalid plan
            MARAS_CHECK(!PlanBanterSceneSetup(ws.Snapshot(), BanterSceneSetupInput{ sp1, sp2, "unknown_scenario", {} }, rng).valid);

            // Open relationship: single open swaps open partner into npc1 & caps sceneIdx < 4
            WorldState wsOpen{};
            const ActorId openNpc{ 0x00045301u };
            const ActorId openSpouse{ 0x00045302u };
            const ActorId singleLover{ 0x00045303u };
            for (ActorId id : { openNpc, openSpouse, singleLover }) {
                AddAdult(wsOpen, id);
            }
            (void)wsOpen.TransitionRelationship(openNpc, openSpouse, RelationshipStatus::Married, 1.0f, openNpc, meta);
            wsOpen.relationships.Write().GetOrCreateEdge(openNpc, openSpouse).isOpen = true;
            (void)wsOpen.TransitionRelationship(openNpc, singleLover, RelationshipStatus::Lover, 2.0f, openNpc, meta);
            const auto openPlan = PlanBanterSceneSetup(
                wsOpen.Snapshot(),
                BanterSceneSetupInput{ singleLover, openNpc, "", CheatingSceneEnvironment{} },
                rng);
            MARAS_REQUIRE(openPlan.valid);
            MARAS_CHECK_EQ(openPlan.sceneKind, BanterSceneKind::OpenRelationship);
            MARAS_CHECK_EQ(openPlan.npc1, openNpc);
            MARAS_CHECK_EQ(openPlan.npc2, singleLover);
            MARAS_CHECK_EQ(openPlan.npc1MainPartner, openSpouse);
            MARAS_CHECK(openPlan.sceneIdx >= 0 && openPlan.sceneIdx <= 3);
        }
    }

    MARAS_TEST(DomainAgency, DualOpenBanterSetupDisabledGuardAndCooldownEraseActor) {
        struct ZeroRng final : public IRng {
            float NextFloat(float minVal = 0.0f, float = 1.0f) override { return minVal; }
            std::int32_t NextInt(std::int32_t minVal, std::int32_t) override { return minVal; }
        };

        WorldState ws{};
        DefaultActorMetadataProvider meta{};
        const ActorId openA{ 0x00046001u };
        const ActorId openAMain{ 0x00046002u };
        const ActorId openB{ 0x00046003u };
        const ActorId openBMain{ 0x00046004u };
        for (ActorId id : { openA, openAMain, openB, openBMain }) {
            AddAdult(ws, id);
        }

        (void)ws.TransitionRelationship(openA, openAMain, RelationshipStatus::Married, 1.0f, openA, meta);
        (void)ws.SetPairOpen(openA, openAMain, true, 1.0f);
        (void)ws.TransitionRelationship(openB, openBMain, RelationshipStatus::Married, 1.0f, openB, meta);
        (void)ws.SetPairOpen(openB, openBMain, true, 1.0f);
        (void)ws.TransitionRelationship(openA, openB, RelationshipStatus::Lover, 2.0f, openA, meta);

        ZeroRng rng{};
        const auto dualOpenPlan = PlanBanterSceneSetup(
            ws.Snapshot(),
            BanterSceneSetupInput{ openA, openB, "", CheatingSceneEnvironment{} },
            rng);
        MARAS_REQUIRE(dualOpenPlan.valid);
        MARAS_CHECK_EQ(dualOpenPlan.sceneKind, BanterSceneKind::OpenRelationship);
        MARAS_CHECK_EQ(dualOpenPlan.npc1, openB);
        MARAS_CHECK_EQ(dualOpenPlan.npc2, openA);
        MARAS_CHECK_EQ(dualOpenPlan.npc1MainPartner, openBMain);
        MARAS_CHECK_EQ(dualOpenPlan.npc2MainPartner, openAMain);
        MARAS_CHECK_EQ(dualOpenPlan.sceneIdx, 4);

        ws.settings.Write().enableScenes_OpenRelationship = false;
        const auto disabledOpen = PlanBanterSceneSetup(
            ws.Snapshot(),
            BanterSceneSetupInput{ openA, openB, "", CheatingSceneEnvironment{} },
            rng);
        MARAS_CHECK(!disabledOpen.valid);

        // CooldownTable::EraseActor strips target across moved/muted/relationship/couple maps while keeping others
        CooldownTable cd{};
        cd.movedSceneActors[openA] = RefId{ 0xFF00E101u };
        cd.movedSceneActors[openB] = RefId{ 0xFF00E102u };
        cd.skyrimNetMutedActors = { openA, openB, openA };
        cd.npcBrokeupTime[openA] = 10.0f;
        cd.npcBrokeupTime[openB] = 11.0f;
        cd.npcLastTimeSharedIncome[openA] = 12.0f;
        cd.npcLastTimeSharedIncome[openB] = 13.0f;
        cd.npcLastMatchmakingChangeDay[openA] = 14.0f;
        cd.npcLastMatchmakingChangeDay[openB] = 15.0f;
        cd.banterCoupleCooldowns[CanonicalPairKey(openA, openB)] = 20.0f;
        cd.banterCoupleCooldowns[CanonicalPairKey(openB, openBMain)] = 21.0f;

        cd.EraseActor(openA);
        MARAS_CHECK(!cd.movedSceneActors.contains(openA));
        MARAS_CHECK(cd.movedSceneActors.contains(openB));
        MARAS_REQUIRE_EQ(cd.skyrimNetMutedActors.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(cd.skyrimNetMutedActors[0], openB);
        MARAS_CHECK(!cd.npcBrokeupTime.contains(openA));
        MARAS_CHECK(cd.npcBrokeupTime.contains(openB));
        MARAS_CHECK(!cd.npcLastTimeSharedIncome.contains(openA));
        MARAS_CHECK(cd.npcLastTimeSharedIncome.contains(openB));
        MARAS_CHECK(!cd.npcLastMatchmakingChangeDay.contains(openA));
        MARAS_CHECK(cd.npcLastMatchmakingChangeDay.contains(openB));
        MARAS_CHECK(!cd.banterCoupleCooldowns.contains(CanonicalPairKey(openA, openB)));
        MARAS_CHECK(cd.banterCoupleCooldowns.contains(CanonicalPairKey(openB, openBMain)));
    }

    MARAS_TEST(DomainAgency, Wave1MatchmakingPromptStringsAndPartnerAgencyParity) {
        struct ZeroRng final : public IRng {
            float NextFloat(float minVal = 0.0f, float = 1.0f) override { return minVal; }
            std::int32_t NextInt(std::int32_t minVal, std::int32_t) override { return minVal; }
        };

        // 1. Prompt contract strings & unregistered world-adult scheduled eligibility
        MARAS_CHECK_EQ(GetEligibilityCategoryString(true, false), std::string_view("can form main"));
        MARAS_CHECK_EQ(GetEligibilityCategoryString(false, true), std::string_view("secondary only (allowed)"));
        MARAS_CHECK_EQ(GetEligibilityCategoryString(false, false), std::string_view("secondary only (cheating)"));
        MARAS_CHECK_EQ(BuildAllowedActionsString(true, true), std::string("new|advance|breakup|open|close"));
        MARAS_CHECK_EQ(BuildAllowedActionsString(false, false), std::string("new|advance"));
        MARAS_CHECK_EQ(GetBreakupTargetStatus(RelationshipStatus::Married).first, std::string_view("divorced"));
        MARAS_CHECK_EQ(GetBreakupTargetStatus(RelationshipStatus::Engaged).first, std::string_view("jilted"));
        MARAS_CHECK_EQ(GetBreakupTargetStatus(RelationshipStatus::Dating).first, std::string_view("exdating"));
        MARAS_CHECK_EQ(GetBreakupTargetStatus(RelationshipStatus::Lover).first, std::string_view("exlover"));

        WorldState wsElig{};
        const ActorId unregisteredWorldNpc{ 0x00049001u };
        MARAS_CHECK(IsEligibleForScheduledMatchmaking(wsElig.Snapshot(), unregisteredWorldNpc, 10.0f));
        MARAS_CHECK(!IsEligibleForScheduledMatchmaking(wsElig.Snapshot(), ActorId::Player(), 10.0f));
        MARAS_CHECK(!IsEligibleForScheduledMatchmaking(wsElig.Snapshot(), ActorId::UnknownFather(), 10.0f));

        // 2. H1.2 (Secret / wrong-victim affair does NOT trigger revenge) + M6 (Dating/Engaged rank = -1)
        DefaultActorMetadataProvider meta{};
        ZeroRng zeroRng{};
        WorldState wsRev{};
        const ActorId datingPartner{ 0x00049101u };
        const ActorId otherSpouse{ 0x00049102u };
        const ActorId playerParamour{ 0x00049103u };
        AddAdult(wsRev, datingPartner, Temperament::Jealous);
        AddAdult(wsRev, otherSpouse, Temperament::Proud);
        wsRev.settings.Write().enablePlayerPolygamy = true;
        wsRev.settings.Write().playerPartnerCheatingAgencyEnabled = true;
        wsRev.settings.Write().playerPartnerCheatingEnableRevenge = true;
        wsRev.settings.Write().playerPartnerCheatingEnableHierarchy = true;
        wsRev.settings.Write().playerPartnerAgencyEnableForceGreets = false;
        (void)wsRev.TransitionRelationship(ActorId::Player(), datingPartner, RelationshipStatus::Dating, 1.0f, ActorId::Player(), meta);
        (void)wsRev.TransitionRelationship(ActorId::Player(), otherSpouse, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        wsRev.affection.Write().SetPermanent(datingPartner, 30);  // baseAff = 18
        wsRev.affection.Write().SetLastInteractionDay(datingPartner, 10.0f);

        // Secret player affair against datingPartner + discovered affair against OTHER spouse -> NO revenge!
        (void)wsRev.affairs.Write().RecordIncident(
            ActorId::Player(), datingPartner, playerParamour, /*isSecret=*/true,
            AffairType::Casual, AffairStatus::Ongoing, AffairStage::Physical, 9.0f);
        (void)wsRev.affairs.Write().RecordIncident(
            ActorId::Player(), otherSpouse, playerParamour, /*isSecret=*/false,
            AffairType::Casual, AffairStatus::Ongoing, AffairStage::Physical, 9.0f);

        const PartnerAgencyInput dInput{ datingPartner, "DatingJealous", ActorSex::Female, false, false };
        const auto noRevPlans = EvaluatePartnerAgencyActions(wsRev.Snapshot(), { dInput }, 10.0f, zeroRng);
        MARAS_REQUIRE_EQ(noRevPlans.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(noRevPlans[0].type, PartnerAgencyActionType::SeekSecretAffair);
        // Without revenge and with Dating rank=-1 (no +8% hierarchy): 18 * 0.70 (Jealous no-revenge) = 12.6%
        MARAS_CHECK(std::fabs(noRevPlans[0].rolledChance - 12.6f) < 1e-2f);

        // Exposing the affair against datingPartner triggers revenge: (18 + 15) * 1.75 = 57.75%
        (void)wsRev.affairs.Write().ExposeAndResolve(
            ActorId::Player(), playerParamour, datingPartner, AffairResolution::None);
        const auto revPlans = EvaluatePartnerAgencyActions(wsRev.Snapshot(), { dInput }, 10.0f, zeroRng);
        MARAS_REQUIRE_EQ(revPlans.size(), std::size_t{ 1 });
        MARAS_CHECK(std::fabs(revPlans[0].rolledChance - 57.75f) < 1e-2f);

        // 3. H8 (BreakupOpenLover + open Lover edge counting) & M9 (cheatingAgencyEnabled gate)
        WorldState wsOpen{};
        const ActorId openSpouse{ 0x00049201u };
        const ActorId openLover{ 0x00049202u };
        const ActorId closedSpouse{ 0x00049203u };
        const ActorId closedParamour{ 0x00049204u };
        for (ActorId id : { openSpouse, openLover, closedSpouse, closedParamour }) {
            AddAdult(wsOpen, id, Temperament::Independent);
        }
        wsOpen.settings.Write().enablePlayerPolygamy = true;
        wsOpen.settings.Write().playerPartnerOpenRelAgencyEnabled = true;
        wsOpen.settings.Write().playerPartnerCheatingAgencyEnabled = false;  // M9 gate
        wsOpen.settings.Write().playerPartnerCheatingMaxSecretLovers = 1;
        wsOpen.settings.Write().lonelinessThresholdDays = 2;  // minBreakupAge = 3.0d
        (void)wsOpen.TransitionRelationship(ActorId::Player(), openSpouse, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)wsOpen.SetPairOpen(ActorId::Player(), openSpouse, true, 1.0f);
        (void)wsOpen.TransitionRelationship(openSpouse, openLover, RelationshipStatus::Lover, 2.0f, openSpouse, meta);
        (void)wsOpen.TransitionRelationship(ActorId::Player(), closedSpouse, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)wsOpen.RecordCheatingIncident(
            closedSpouse, ActorId::Player(), closedParamour, true,
            AffairType::Lover, AffairStatus::Ongoing, AffairStage::Talking, 2.0f);

        const auto gatedPlans = EvaluatePartnerAgencyActions(
            wsOpen.Snapshot(),
            { { openSpouse, "OpenSpouse", ActorSex::Female, false, false },
              { closedSpouse, "ClosedSpouse", ActorSex::Female, false, false } },
            20.0f,
            zeroRng);
        bool sawOpenBreakup = false;
        bool sawOpenSeek = false;
        bool sawClosedAction = false;
        for (const auto& p : gatedPlans) {
            if (p.partnerId == openSpouse && p.type == PartnerAgencyActionType::BreakupOpenLover) {
                sawOpenBreakup = true;
                MARAS_CHECK_EQ(p.relatedLoverId, openLover);
            }
            if (p.partnerId == openSpouse && p.type == PartnerAgencyActionType::SeekOpenLover) {
                sawOpenSeek = true;
            }
            if (p.partnerId == closedSpouse) {
                sawClosedAction = true;
            }
        }
        MARAS_CHECK(sawOpenBreakup);   // H8: BreakupOpenLover emitted
        MARAS_CHECK(!sawOpenSeek);     // H8: openLovers.size() == 1 hits maxSecretLovers cap (1)
        MARAS_CHECK(!sawClosedAction); // M9: cheating agency disabled blocks escalation & Action A
    }

    MARAS_TEST(DomainAgency, MatchmakingCandidateValidationVerifyFilterAndShortlistChoice) {
        // 1. Action normalization (including legacy open_close hints)
        MARAS_CHECK_EQ(NormalizeMatchmakingAction("open_close", "closed"), std::string("close"));
        MARAS_CHECK_EQ(NormalizeMatchmakingAction("open_close", "open"), std::string("open"));
        MARAS_CHECK_EQ(NormalizeMatchmakingAction("open_close", "", false), std::string("close"));
        MARAS_CHECK_EQ(NormalizeMatchmakingAction("open_close", "", true), std::string("open"));
        MARAS_CHECK_EQ(NormalizeMatchmakingAction("create", "dating"), std::string("new"));

        // 2. H9: Candidate validation — cooldown gate, orientation on new/advance only, breakup/open/close bypass orientation, cheating gate & co-spouse exemption
        WorldState ws;
        const ActorId a{ 0x0001A69A };
        const ActorId b{ 0x000A2C94 };
        const ActorId c{ 0x0001A671 };
        AddAdult(ws, a);
        AddAdult(ws, b);
        AddAdult(ws, c);
        ws.settings.Write().matchmakingOrientation = MatchmakingOrientation::Heterosexual;
        ws.settings.Write().matchmakingNpcCooldownDays = 10;
        ws.settings.Write().matchmakingAllowBreakups = true;
        ws.settings.Write().matchmakingAllowOpenClose = true;
        ws.settings.Write().matchmakingAllowCheating = false;
        ws.cooldowns.Write().npcLastMatchmakingChangeDay[a] = 15.0f;
        DefaultActorMetadataProvider meta{};
        (void)ws.TransitionRelationship(a, b, RelationshipStatus::Married, 1.0f, a, meta);
        const auto snap = ws.Snapshot();

        // Cooldown blocks scheduled (checkCooldown=true), allowed on manual/partner (checkCooldown=false)
        CandidateValidationInput in{};
        in.actorA = a;
        in.actorB = b;
        in.action = "breakup";
        in.currentGameDay = 20.0f;
        in.actorASex = ActorSex::Female;
        in.actorBSex = ActorSex::Female;  // Same-sex pair under HeteroOnly!
        in.checkCooldown = true;
        MARAS_CHECK(!ValidateMatchmakingCandidate(snap, in).valid);
        in.checkCooldown = false;
        const auto brkOut = ValidateMatchmakingCandidate(snap, in);
        MARAS_CHECK(brkOut.valid);
        MARAS_CHECK_EQ(brkOut.normalizedTargetStatus, std::string("divorced"));

        // Open/close also ignore orientation
        in.action = "open";
        in.canOpen = true;
        const auto openOut = ValidateMatchmakingCandidate(snap, in);
        MARAS_CHECK(openOut.valid && openOut.normalizedTargetStatus == "open");

        // Orientation DOES block new/advance
        in.action = "new";
        in.targetStatus = "";
        const auto orientBlocked = ValidateMatchmakingCandidate(snap, in);
        MARAS_CHECK(!orientBlocked.valid);

        // Empty new target defaults to "dating"; exclusive-main lover blocked when cheating disabled
        in.actorB = c;
        in.actorBSex = ActorSex::Male;
        in.targetStatus = "lover";
        const auto cheatBlocked = ValidateMatchmakingCandidate(snap, in);
        MARAS_CHECK(!cheatBlocked.valid);
        ws.settings.Write().matchmakingAllowCheating = true;
        const auto cheatOk = ValidateMatchmakingCandidate(ws.Snapshot(), in);
        MARAS_CHECK(cheatOk.valid && cheatOk.isCheating);

        // Co-spouses of Player are exempt from cheating transition flag
        WorldState wsPoly;
        AddAdult(wsPoly, a);
        AddAdult(wsPoly, b);
        (void)wsPoly.TransitionRelationship(ActorId::Player(), a, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)wsPoly.TransitionRelationship(ActorId::Player(), b, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        MARAS_CHECK(!IsPairCheatingTransition(wsPoly.Snapshot(), a, b, "lover"));

        // 3. H3: Verify batch reducer rejects BOTH failed tasks (!taskSuccess) AND unsuitable verdicts
        const auto failDec = EvaluateVerificationBatchItem(false, /*taskSuccess=*/false, /*evalSuitable=*/true, "HTTP timeout", "", "");
        MARAS_CHECK(failDec.skipped && failDec.skipReason == "HTTP timeout");
        const auto unsuitDec = EvaluateVerificationBatchItem(false, true, false, "", "Clashing morals", "");
        MARAS_CHECK(unsuitDec.skipped && unsuitDec.skipReason == "Clashing morals");
        const auto okPlaceholder = EvaluateVerificationBatchItem(false, true, true, "", "No reason provided", "");
        MARAS_CHECK(!okPlaceholder.skipped && okPlaceholder.memoryToApply.empty());
        const auto okMem = EvaluateVerificationBatchItem(false, true, true, "", "Shared tavern spark", "");
        MARAS_CHECK(!okMem.skipped && okMem.memoryToApply == "Shared tavern spark");

        // 4. C2 & H2: Review modal & Intrigue Mode cheating badge gating
        SettingsData st{};
        st.matchmakingConfirmResults = true;
        st.playerPartnerCheatingConfirmResults = false;
        MARAS_CHECK(ShouldShowMatchmakingReviewModal(/*isPartnerAgency=*/false, /*skip=*/false, st));
        MARAS_CHECK(!ShouldShowMatchmakingReviewModal(/*isPartnerAgency=*/false, /*skip=*/true, st));
        MARAS_CHECK(!ShouldShowMatchmakingReviewModal(/*isPartnerAgency=*/true, /*skip=*/false, st));
        MARAS_CHECK(!ShouldExposeMatchmakingCheatingBadge(/*isCheating=*/true, /*revealSecretsInUI=*/false));
        MARAS_CHECK(ShouldExposeMatchmakingCheatingBadge(/*isCheating=*/true, /*revealSecretsInUI=*/true));

        // 5. C5: ResolvePartnerAgencyCandidate prefers chosenCandidateIndex over name & respects usedCandidates
        const std::vector<ShortlistCandidateRef> shortlist = {
            { ActorId{ 0x101 }, "Faendal", "Town neighbor" },
            { ActorId{ 0x102 }, "Mikael", "Tavern regular" },
            { ActorId{ 0x103 }, "Sven", "Bard" }
        };
        std::unordered_set<ActorId> used{ ActorId{ 0x101 } };
        const auto byIdx = ResolvePartnerAgencyCandidate(/*idx=*/2, "", shortlist, used);
        MARAS_CHECK(byIdx.matchedByIndex && byIdx.actorId == ActorId{ 0x103 } && byIdx.name == "Sven");

        const auto usedIdx = ResolvePartnerAgencyCandidate(/*idx=*/0, "Mikael", shortlist, used);
        MARAS_CHECK(usedIdx.actorId.IsNull() && !usedIdx.needsExternalNameLookup);

        const auto byName = ResolvePartnerAgencyCandidate(-1, "mikael", shortlist, used);
        MARAS_CHECK(!byName.matchedByIndex && byName.actorId == ActorId{ 0x102 });

        const auto extName = ResolvePartnerAgencyCandidate(-1, "Belethor", shortlist, used);
        MARAS_CHECK(extName.actorId.IsNull() && extName.needsExternalNameLookup);
    }

    MARAS_TEST(DomainAgency, ScheduledMatchmakingGatePreventsGameStartFire) {
        WorldState ws{};
        ws.settings.Write().matchmakingEnabled = false;
        ws.settings.Write().matchmakingIntervalDays = 5;
        ws.settings.Write().initialRelationshipScanDone = true;
        MARAS_CHECK_EQ(
            EvaluateScheduledMatchmakingGate(ws.Snapshot(), 10.0f),
            ScheduledMatchmakingGate::SkipDisabled);

        // Before initial relationship scan (e.g. during chargen / alternate-start deferral): never fire or seed
        ws.settings.Write().matchmakingEnabled = true;
        ws.settings.Write().initialRelationshipScanDone = false;
        MARAS_CHECK_EQ(
            EvaluateScheduledMatchmakingGate(ws.Snapshot(), 0.29f),
            ScheduledMatchmakingGate::SkipBeforeInitialScan);
        MARAS_CHECK_EQ(
            EvaluateScheduledMatchmakingGate(ws.Snapshot(), 10.0f),
            ScheduledMatchmakingGate::SkipBeforeInitialScan);

        // Fresh save after initial scan with unseeded lastMatchmakingDay (-1): seed baseline instead of firing
        ws.settings.Write().initialRelationshipScanDone = true;
        MARAS_CHECK_EQ(
            EvaluateScheduledMatchmakingGate(ws.Snapshot(), 1.0f),
            ScheduledMatchmakingGate::SeedBaseline);

        // Within interval: skip
        ws.cooldowns.Write().lastMatchmakingDay = 0.29f;
        MARAS_CHECK_EQ(
            EvaluateScheduledMatchmakingGate(ws.Snapshot(), 1.0f),
            ScheduledMatchmakingGate::SkipCooldown);
        MARAS_CHECK_EQ(
            EvaluateScheduledMatchmakingGate(ws.Snapshot(), 5.0f),
            ScheduledMatchmakingGate::SkipCooldown);

        // Backwards clock reset (e.g. 1.33 -> 0.29): re-seed baseline instead of bypassing cooldown
        ws.cooldowns.Write().lastMatchmakingDay = 1.33f;
        MARAS_CHECK_EQ(
            EvaluateScheduledMatchmakingGate(ws.Snapshot(), 0.29f),
            ScheduledMatchmakingGate::SeedBaseline);

        // Interval elapsed: run
        ws.cooldowns.Write().lastMatchmakingDay = 0.29f;
        MARAS_CHECK_EQ(
            EvaluateScheduledMatchmakingGate(ws.Snapshot(), 5.29f),
            ScheduledMatchmakingGate::Run);
        MARAS_CHECK_EQ(
            EvaluateScheduledMatchmakingGate(ws.Snapshot(), 6.0f),
            ScheduledMatchmakingGate::Run);
    }

    MARAS_TEST(DomainAgency, NpcCandidateRules_FiltersPlaceholdersDisabledHoldingCellsAndDeduplicates) {
        // Built-in EditorID filters
        MARAS_CHECK_EQ(GetBuiltinExcludedEditorIdReason("mycloneactor"), std::string_view("CloneEditorID"));
        MARAS_CHECK_EQ(GetBuiltinExcludedEditorIdReason("deadbandit01"), std::string_view("DeadEditorID"));
        MARAS_CHECK_EQ(GetBuiltinExcludedEditorIdReason("remielplaceholder"), std::string_view("PlaceholderEditorID"));
        MARAS_CHECK_EQ(GetBuiltinExcludedEditorIdReason("dummyspeaker"), std::string_view("DummyEditorID"));
        MARAS_CHECK(GetBuiltinExcludedEditorIdReason("seranadlc1").empty());

        // Built-in Name filters (zero false positives on real names)
        MARAS_CHECK_EQ(GetBuiltinExcludedNameReason("remi placeholder"), std::string_view("PlaceholderName"));
        MARAS_CHECK_EQ(GetBuiltinExcludedNameReason("test cat"), std::string_view("TestNpcName"));
        MARAS_CHECK_EQ(GetBuiltinExcludedNameReason("alrik test-alpha"), std::string_view("TestNpcName"));
        MARAS_CHECK_EQ(GetBuiltinExcludedNameReason("dunmer ghost"), std::string_view("GhostOrShadeName"));
        MARAS_CHECK_EQ(GetBuiltinExcludedNameReason("altrius's ghost"), std::string_view("GhostOrShadeName"));
        MARAS_CHECK_EQ(GetBuiltinExcludedNameReason("katana's shade"), std::string_view("GhostOrShadeName"));
        MARAS_CHECK(GetBuiltinExcludedNameReason("pelinal whitestrake").empty());
        MARAS_CHECK(GetBuiltinExcludedNameReason("ambassador leafshade").empty());
        MARAS_CHECK(GetBuiltinExcludedNameReason("priestess").empty());
        MARAS_CHECK(GetBuiltinExcludedNameReason("galtun bold-thief").empty());

        // Holding / developer cells
        MARAS_CHECK(IsHoldingOrDevCell("qasmoke", "qasmoke"));
        MARAS_CHECK(IsHoldingOrDevCell("wideadbodycleanupcell", ""));
        MARAS_CHECK(IsHoldingOrDevCell("warehousecarry", ""));
        MARAS_CHECK(IsHoldingOrDevCell("aaadeletewhendonetestjeremy", "testtony"));
        MARAS_CHECK(IsHoldingOrDevCell("", "you're not supposed to be here"));
        MARAS_CHECK(IsHoldingOrDevCell("", "holding cell"));
        MARAS_CHECK(IsHoldingOrDevCell("", "sa'chil debug room"));
        MARAS_CHECK(!IsHoldingOrDevCell("whiterunbreezehome", "breezehome"));
        MARAS_CHECK(!IsHoldingOrDevCell("zzzaomactorroom", "actor room"));

        // Built-in race filters (mannequin, InvisibleRace, conflicting keywords, !AllowPcDialog w/ ElderRaceVampire exemption; Daedra allowed)
        MARAS_CHECK_EQ(
            GetBuiltinExcludedRaceReason(NpcRaceCandidateInput{ 0x0010760Au, true, false, true }),
            std::string_view("Mannequin"));
        MARAS_CHECK_EQ(
            GetBuiltinExcludedRaceReason(NpcRaceCandidateInput{ 0x00071E6Au, false, false, true }),
            std::string_view("InvisibleRace"));
        MARAS_CHECK_EQ(
            GetBuiltinExcludedRaceReason(NpcRaceCandidateInput{ 0x1A2B00F5u, false, true, true }),
            std::string_view("NonHumanoidKeyword"));
        MARAS_CHECK_EQ(
            GetBuiltinExcludedRaceReason(NpcRaceCandidateInput{ 0x1A0B07E1u, false, false, false }),
            std::string_view("NoPCDialogueRace"));
        MARAS_CHECK(GetBuiltinExcludedRaceReason(NpcRaceCandidateInput{ 0x000A82BAu, false, false, false }).empty());  // ElderRaceVampire
        MARAS_CHECK(GetBuiltinExcludedRaceReason(NpcRaceCandidateInput{ 0x000131F0u, false, false, true }).empty());   // DremoraRace allowed
        MARAS_CHECK(GetBuiltinExcludedRaceReason(NpcRaceCandidateInput{ 0x00013746u, false, false, true }).empty());   // NordRace

        // Vanilla Daedric Prince VoiceTypes (catches vanilla & mod Daedric voice emitters)
        MARAS_CHECK(IsVanillaDaedricVoiceType(0x0000002Du));  // MaleUniqueMolagBal
        MARAS_CHECK(IsVanillaDaedricVoiceType(0x0000002Eu));  // FemaleUniqueAzura
        MARAS_CHECK(IsVanillaDaedricVoiceType(0x0001CA04u));  // MaleUniqueMehrunesDagon
        MARAS_CHECK(IsVanillaDaedricVoiceType(0x00035817u));  // MaleUniqueHermaeusMora
        MARAS_CHECK(IsVanillaDaedricVoiceType(0x000D87D4u));  // MaleUniqueSheogorath
        MARAS_CHECK(!IsVanillaDaedricVoiceType(0x00013AF0u)); // MaleElfHaughty
        MARAS_CHECK(!IsVanillaDaedricVoiceType(0u));

        // Matchmaking eligibility gates
        MatchmakingRosterCandidateInput base{};
        MARAS_CHECK(IsCandidateEligibleForMatchmakingRoster(base));

        auto disabled = base; disabled.isDisabled = true;
        MARAS_CHECK(!IsCandidateEligibleForMatchmakingRoster(disabled));

        auto summon = base; summon.isSummonable = true;
        MARAS_CHECK(!IsCandidateEligibleForMatchmakingRoster(summon));

        auto holding = base; holding.isInHoldingCell = true;
        MARAS_CHECK(!IsCandidateEligibleForMatchmakingRoster(holding));

        auto hostileUnreg = base; hostileUnreg.isVeryAggressiveOrFrenzied = true;
        MARAS_CHECK(!IsCandidateEligibleForMatchmakingRoster(hostileUnreg));

        auto hostileReg = hostileUnreg; hostileReg.isRegistered = true;
        MARAS_CHECK(IsCandidateEligibleForMatchmakingRoster(hostileReg));

        // Roster deduplication: registered > loaded > lowest FormID, preserving distinct-name order
        const std::vector<MatchmakingRosterDedupKey> roster = {
            { "gore", 0x2B0316B1u, false, false },
            { "lydia", 0x000A2C94u, false, true },
            { "gore", 0x2A00B4B1u, false, true },
            { "madras", 0x1758B975u, false, false },
            { "madras", 0x1735CC2Au, true, false },
            { "gore", 0x2B0C6190u, false, false },
        };
        const auto kept = DeduplicateMatchmakingRosterIndices(roster);
        MARAS_REQUIRE_EQ(kept.size(), std::size_t{ 3 });
        MARAS_CHECK_EQ(kept[0], std::size_t{ 2 });  // loaded Gore wins over unloaded copies
        MARAS_CHECK_EQ(kept[1], std::size_t{ 1 });  // Lydia
        MARAS_CHECK_EQ(kept[2], std::size_t{ 4 });  // registered Madras wins
    }

    MARAS_TEST(DomainAgency, BanterScenePlayerPartnerInterruptAndPromptSelection) {
        DefaultActorMetadataProvider meta{};
        WorldState ws{};
        const ActorId spouse{ 0x00055001u };
        const ActorId lover{ 0x00055002u };
        const ActorId npcA{ 0x00055003u };
        const ActorId npcB{ 0x00055004u };
        AddAdult(ws, spouse);
        AddAdult(ws, lover);
        AddAdult(ws, npcA);
        AddAdult(ws, npcB);
        (void)ws.TransitionRelationship(ActorId::Player(), spouse, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
        (void)ws.TransitionRelationship(spouse, lover, RelationshipStatus::Lover, 2.0f, spouse, meta);
        (void)ws.TransitionRelationship(npcA, npcB, RelationshipStatus::Dating, 2.0f, npcA, meta);

        const auto snap = ws.Snapshot();
        // Only matches scenes involving a Player partner
        const auto nonPlayerMatch = ResolvePlayerPartnerInBanterScene(snap, npcA, npcB);
        MARAS_CHECK(!nonPlayerMatch.hasPlayerPartner);

        const auto spouseMatch = ResolvePlayerPartnerInBanterScene(snap, lover, spouse);
        MARAS_CHECK(spouseMatch.hasPlayerPartner);
        MARAS_CHECK_EQ(spouseMatch.playerPartner, spouse);
        MARAS_CHECK_EQ(spouseMatch.otherActor, lover);

        // Interrupt proximity / grace / LOS / sneak gates
        BanterSceneInterruptInput in{};
        in.isActive = true;
        in.hasPlayerPartner = true;
        in.sceneKind = BanterSceneKind::CheatingSecret;
        in.elapsedSeconds = 3.0f;
        in.sameCell = true;
        in.closestParticipantDistance = 320.0f;
        in.hasLineOfSight = true;

        MARAS_CHECK_EQ(EvaluateBanterScenePlayerInterrupt(in), BanterSceneInterruptOutcome::InterruptAndReact);

        // Non-player-partner scene never interrupts
        auto noPartner = in; noPartner.hasPlayerPartner = false;
        MARAS_CHECK_EQ(EvaluateBanterScenePlayerInterrupt(noPartner), BanterSceneInterruptOutcome::KeepRunning);

        // Grace window prevents frame-0 interruption at cell door
        auto tooEarly = in; tooEarly.elapsedSeconds = 1.0f;
        MARAS_CHECK_EQ(EvaluateBanterScenePlayerInterrupt(tooEarly), BanterSceneInterruptOutcome::KeepRunning);

        // Farther than 400 or blocked LOS (beyond 180) keeps running
        auto tooFar = in; tooFar.closestParticipantDistance = 450.0f;
        MARAS_CHECK_EQ(EvaluateBanterScenePlayerInterrupt(tooFar), BanterSceneInterruptOutcome::KeepRunning);
        auto behindWall = in; behindWall.hasLineOfSight = false; behindWall.closestParticipantDistance = 300.0f;
        MARAS_CHECK_EQ(EvaluateBanterScenePlayerInterrupt(behindWall), BanterSceneInterruptOutcome::KeepRunning);
        auto rightBehind = behindWall; rightBehind.closestParticipantDistance = 160.0f;
        MARAS_CHECK_EQ(EvaluateBanterScenePlayerInterrupt(rightBehind), BanterSceneInterruptOutcome::InterruptAndReact);

        // Sneaking allows eavesdropping until bump distance (<= 150)
        auto sneaking = in; sneaking.playerSneaking = true; sneaking.closestParticipantDistance = 250.0f;
        MARAS_CHECK_EQ(EvaluateBanterScenePlayerInterrupt(sneaking), BanterSceneInterruptOutcome::KeepRunning);
        auto sneakBump = sneaking; sneakBump.closestParticipantDistance = 120.0f;
        MARAS_CHECK_EQ(EvaluateBanterScenePlayerInterrupt(sneakBump), BanterSceneInterruptOutcome::InterruptAndReact);

        // Dialogue, combat, or 3-person NPC confrontation scenes suppress auto-interrupt
        auto inDlg = in; inDlg.playerInDialogue = true;
        MARAS_CHECK_EQ(EvaluateBanterScenePlayerInterrupt(inDlg), BanterSceneInterruptOutcome::KeepRunning);
        auto disc3p = in; disc3p.sceneKind = BanterSceneKind::CheatingDiscovered;
        MARAS_CHECK_EQ(EvaluateBanterScenePlayerInterrupt(disc3p), BanterSceneInterruptOutcome::KeepRunning);
        auto caught3p = in; caught3p.sceneKind = BanterSceneKind::CheatingCaught;
        MARAS_CHECK_EQ(EvaluateBanterScenePlayerInterrupt(caught3p), BanterSceneInterruptOutcome::KeepRunning);

        // Directional infidelity check: spouse is cheating ON Player; open/lover partner with an NPC cheater is NOT
        MARAS_CHECK(IsPartnerCheatingOnPlayerWith(snap, spouse, lover));
        MARAS_CHECK(!IsPartnerCheatingOnPlayerWith(snap, lover, spouse));

        const ActorId openSpouse{ 0x00055005u };
        AddAdult(ws, openSpouse);
        (void)ws.TransitionRelationship(ActorId::Player(), openSpouse, RelationshipStatus::Married, 3.0f, ActorId::Player(), meta);
        ws.relationships.Write().GetOrCreateEdge(ActorId::Player(), openSpouse).isOpen = true;
        // npcA is in a closed Dating relationship with npcB, cheating on npcB with openSpouse
        (void)ws.TransitionRelationship(npcA, openSpouse, RelationshipStatus::Lover, 4.0f, npcA, meta);
        const auto openSnap = ws.Snapshot();
        MARAS_CHECK(!IsPartnerCheatingOnPlayerWith(openSnap, openSpouse, npcA));

        // Prompt key selection: CheatingSecret where only the OTHER actor is cheating on an NPC uses open/partner prompt
        MARAS_CHECK_EQ(
            SelectBanterInterruptPromptKey(BanterSceneKind::CheatingSecret, true, false),
            std::string_view("maras_banter_interrupt_cheating"));
        MARAS_CHECK_EQ(
            SelectBanterInterruptPromptKey(BanterSceneKind::CheatingSecret, false, true),
            std::string_view("maras_banter_interrupt_open"));
        MARAS_CHECK_EQ(
            SelectBanterInterruptPromptKey(BanterSceneKind::CheatingSecret, false, false),
            std::string_view("maras_banter_interrupt_partner"));
        MARAS_CHECK_EQ(
            SelectBanterInterruptPromptKey(BanterSceneKind::OpenRelationship, false, false),
            std::string_view("maras_banter_interrupt_open"));
        MARAS_CHECK_EQ(
            SelectBanterInterruptPromptKey(BanterSceneKind::Lover, false, false),
            std::string_view("maras_banter_interrupt_partner"));
    }

    MARAS_TEST(DomainAgency, FamilyLifecycleBirthCapsPlayerPartnerSideRulesAndTraining) {
        struct SexMeta final : IActorMetadataProvider {
            std::unordered_map<std::uint32_t, ActorSex> sexes;
            std::unordered_set<ChildId> protectedKids;
            ActorSex GetSex(ActorId a) const noexcept override {
                auto it = sexes.find(a.raw());
                return (it != sexes.end()) ? it->second : ActorSex::Unknown;
            }
            bool IsChildQuestProtected(ChildId c) const noexcept override {
                return protectedKids.contains(c);
            }
        } meta;

        const ActorId npcWife{ 0x00056001u };
        const ActorId npcHusb{ 0x00056002u };
        const ActorId playerSpouse{ 0x00056003u };
        const ActorId physicalParamour{ 0x00056004u };
        const ActorId talkingParamour{ 0x00056005u };
        const ActorId openSpouse{ 0x00056006u };
        const ActorId openLover{ 0x00056007u };
        meta.sexes[ActorId::Player().raw()] = ActorSex::Male;
        meta.sexes[npcWife.raw()] = ActorSex::Female;
        meta.sexes[npcHusb.raw()] = ActorSex::Male;
        meta.sexes[playerSpouse.raw()] = ActorSex::Female;
        meta.sexes[physicalParamour.raw()] = ActorSex::Male;
        meta.sexes[talkingParamour.raw()] = ActorSex::Male;
        meta.sexes[openSpouse.raw()] = ActorSex::Female;
        meta.sexes[openLover.raw()] = ActorSex::Male;

        WorldState ws{};
        ws.settings.Write().initialRelationshipScanDone = true;
        ws.settings.Write().enableAutonomousFamilyLifecycle = true;
        ws.settings.Write().autonomousFamilyAllowPlayerPartnerSideChildren = true;
        ws.settings.Write().maxChildrenPerNpcCouple = 2;
        ws.settings.Write().minChildDaysBeforeAutonomousTraining = 21;
        ws.cooldowns.Write().lastFamilyLifecycleDay = 10.0f;

        for (ActorId id : { npcWife, npcHusb, playerSpouse, physicalParamour, talkingParamour, openSpouse, openLover }) {
            AddAdult(ws, id);
        }

        (void)ws.PromoteToMarried(npcWife, npcHusb, 1.0f, npcWife, meta);
        (void)ws.PromoteToMarried(ActorId::Player(), playerSpouse, 1.0f, ActorId::Player(), meta);
        (void)ws.PromoteToMarried(ActorId::Player(), openSpouse, 1.0f, ActorId::Player(), meta);
        ws.relationships.Write().GetOrCreateEdge(ActorId::Player(), openSpouse).isOpen = true;
        (void)ws.TransitionRelationship(openSpouse, openLover, RelationshipStatus::Lover, 2.0f, openSpouse, meta);
        (void)ws.affairs.Write().RecordIncident(
            playerSpouse, ActorId::Player(), physicalParamour, true, AffairType::Casual, AffairStatus::Ongoing, AffairStage::Physical, 2.0f);
        (void)ws.affairs.Write().RecordIncident(
            playerSpouse, ActorId::Player(), talkingParamour, true, AffairType::Casual, AffairStatus::Ongoing, AffairStage::Talking, 2.0f);

        // 1. Gate respects interval and enable toggle
        MARAS_CHECK_EQ(EvaluateScheduledFamilyLifecycleGate(ws.Snapshot(), 20.0f), ScheduledFamilyLifecycleGate::SkipCooldown);
        MARAS_CHECK_EQ(EvaluateScheduledFamilyLifecycleGate(ws.Snapshot(), 25.0f), ScheduledFamilyLifecycleGate::Run);

        // 2. Direct Player pairs excluded; open-lover & Physical affair allowed; Talking affair excluded
        const auto cands = FilterEligibleBirthCouples(ws.Snapshot(), 30.0f, meta);
        auto hasPair = [&](ActorId m, ActorId f) {
            return std::any_of(cands.begin(), cands.end(), [&](const FamilyBirthCandidate& c) {
                return c.motherId == m && c.fatherId == f;
            });
        };
        MARAS_CHECK(hasPair(npcWife, npcHusb));
        MARAS_CHECK(hasPair(playerSpouse, physicalParamour));
        MARAS_CHECK(hasPair(openSpouse, openLover));
        MARAS_CHECK(!hasPair(playerSpouse, talkingParamour));
        MARAS_CHECK(!hasPair(playerSpouse, ActorId::Player()));

        // Disabling autonomousFamilyAllowPlayerPartnerSideChildren excludes both side pairs,
        // while an NPC married couple where one spouse is merely a non-exclusive Lover of Player stays eligible.
        const ActorId loverNpcWife{ 0x0002A008u };
        const ActorId loverNpcHusb{ 0x0002A009u };
        meta.sexes[loverNpcWife.raw()] = ActorSex::Female;
        meta.sexes[loverNpcHusb.raw()] = ActorSex::Male;
        AddAdult(ws, loverNpcWife);
        AddAdult(ws, loverNpcHusb);
        (void)ws.PromoteToMarried(loverNpcWife, loverNpcHusb, 1.0f, loverNpcWife, meta);
        (void)ws.TransitionRelationship(ActorId::Player(), loverNpcWife, RelationshipStatus::Lover, 2.0f, ActorId::Player(), meta);

        ws.settings.Write().autonomousFamilyAllowPlayerPartnerSideChildren = false;
        const auto noSideCands = FilterEligibleBirthCouples(ws.Snapshot(), 30.0f, meta);
        MARAS_REQUIRE_EQ(noSideCands.size(), std::size_t{ 2 });
        MARAS_CHECK(std::any_of(noSideCands.begin(), noSideCands.end(), [&](const auto& c) {
            return c.motherId == loverNpcWife && c.fatherId == loverNpcHusb;
        }));

        // 3. maxChildrenPerNpcCouple counts existing shared living children
        ChildRecord existing1{};
        existing1.childId = ChildId{ 0xFF700101u };
        existing1.name = "NpcKid1";
        existing1.bioMother = npcWife;
        existing1.bioFather = npcHusb;
        existing1.guardians.Assign(npcWife, npcHusb);
        existing1.stage = ChildStage::Child;
        existing1.birthTimestamp = 5.0f;
        ws.lineage.Write().UpsertChild(existing1);

        ChildRecord existing2 = existing1;
        existing2.childId = ChildId{ 0xFF700102u };
        existing2.name = "NpcKid2";
        ws.lineage.Write().UpsertChild(existing2);
        const auto postCapCands = FilterEligibleBirthCouples(ws.Snapshot(), 30.0f, meta);
        MARAS_CHECK(!std::any_of(postCapCands.begin(), postCapCands.end(), [&](const auto& c) {
            return c.motherId == npcWife && c.fatherId == npcHusb;
        }));

        // 4. Training filter includes synthetic Stage 2 NPC kids >= 21d in Stage 2 AND safe vanilla biological kids
        //    (even when ScanExistingRelationships stamped rec.timestamp recently), while excluding quest-protected kids,
        //    newly adopted vanilla orphans < 21d, player-lineage kids, recent MARAS-born Stage 2 promotions,
        //    and all 0x00..0xFE vanilla kids when autonomousFamilyAllowVanillaChildren is false.
        ChildRecord vanillaKid{};
        vanillaKid.childId = ChildId{ 0x0001A66Eu };
        vanillaKid.name = "Mila";
        vanillaKid.bioMother = npcWife;
        vanillaKid.bioFather = npcHusb;
        vanillaKid.guardians.Assign(npcWife, npcHusb);
        vanillaKid.stage = ChildStage::Child;
        vanillaKid.isAdopted = false;
        vanillaKid.birthTimestamp = 0.0f;
        vanillaKid.timestamp = 29;  // Scan-imported 1 day ago: still eligible as pre-existing vanilla bio child
        ws.lineage.Write().UpsertChild(vanillaKid);

        ChildRecord questProtectedKid = vanillaKid;
        questProtectedKid.childId = ChildId{ 0x0001E82Du };
        questProtectedKid.name = "Fjotra";
        meta.protectedKids.insert(questProtectedKid.childId);
        ws.lineage.Write().UpsertChild(questProtectedKid);

        ChildRecord freshAdoptedVanillaKid = vanillaKid;
        freshAdoptedVanillaKid.childId = ChildId{ 0x0001B141u };
        freshAdoptedVanillaKid.name = "Lucia";
        freshAdoptedVanillaKid.isAdopted = true;
        freshAdoptedVanillaKid.timestamp = 25;  // Adopted 5d ago (< 21d) -> waits minChildDaysBeforeAutonomousTraining
        ws.lineage.Write().UpsertChild(freshAdoptedVanillaKid);

        ChildRecord playerKid = existing1;
        playerKid.childId = ChildId{ 0xFF700103u };
        playerKid.name = "PlayerKid";
        playerKid.guardians.Assign(ActorId::Player(), playerSpouse);
        ws.lineage.Write().UpsertChild(playerKid);

        ChildRecord playerBioKid = existing1;
        playerBioKid.childId = ChildId{ 0xFF700104u };
        playerBioKid.name = "PlayerBioKid";
        playerBioKid.bioFather = ActorId::Player();
        playerBioKid.guardians.Assign(npcWife, ActorId{});
        ws.lineage.Write().UpsertChild(playerBioKid);

        ChildRecord freshStage2Kid = existing1;
        freshStage2Kid.childId = ChildId{ 0xFF700105u };
        freshStage2Kid.name = "JustGrewKid";
        freshStage2Kid.birthTimestamp = 5.0f;
        freshStage2Kid.timestamp = 25;  // Entered Stage 2 on day 25 -> only 5d in Stage 2 at day 30
        ws.lineage.Write().UpsertChild(freshStage2Kid);

        ChildRecord soleMotherKid{};
        soleMotherKid.childId = ChildId{ 0xFF700106u };
        soleMotherKid.name = "SoleMotherKid";
        soleMotherKid.bioMother = loverNpcWife;
        soleMotherKid.bioFather = physicalParamour;
        soleMotherKid.paternitySecret.isSecret = true;
        soleMotherKid.paternitySecret.isSecretForBioFather = true;
        soleMotherKid.guardians.Assign(ActorId{}, loverNpcWife);  // Sole guardian in slotB
        soleMotherKid.stage = ChildStage::Child;
        soleMotherKid.birthTimestamp = 2.0f;
        soleMotherKid.timestamp = 8;
        ws.lineage.Write().UpsertChild(soleMotherKid);

        Domain::Lineage::TrainingCatalog catalog{};
        Domain::Lineage::TrainingClassSpec warriorA{};
        warriorA.index = 0;
        warriorA.id = "vanguard";
        warriorA.mappedSkillType = SkillType::Warrior;
        Domain::Lineage::TrainingClassSpec warriorB{};
        warriorB.index = 1;
        warriorB.id = "legion";
        warriorB.mappedSkillType = SkillType::Warrior;
        warriorB.memberFactionKeys = { "ImperialFaction" };
        Domain::Lineage::TrainingClassSpec pack{};
        pack.index = 2;
        pack.id = "pack_hunter";
        pack.requiresBeastblood = true;
        catalog.SetData({ warriorA, warriorB, pack }, {});

        // Default autonomousFamilyAllowVanillaChildren=true -> existing1, existing2, vanillaKid, soleMotherKid (4)
        const auto trainCands = FilterEligibleTrainingChildren(ws.Snapshot(), 30.0f, catalog, meta);
        MARAS_REQUIRE_EQ(trainCands.size(), std::size_t{ 4 });
        const auto vanillaIt = std::find_if(trainCands.begin(), trainCands.end(), [&](const auto& t) {
            return t.childId == vanillaKid.childId;
        });
        MARAS_REQUIRE(vanillaIt != trainCands.end());
        MARAS_CHECK(vanillaIt->isPreExistingPlacedChild);
        MARAS_CHECK(!trainCands[0].isPreExistingPlacedChild);
        MARAS_CHECK(!std::any_of(trainCands.begin(), trainCands.end(), [&](const auto& t) {
            return t.childId == questProtectedKid.childId || t.childId == freshAdoptedVanillaKid.childId;
        }));
        MARAS_CHECK_EQ(trainCands[0].eligibleClassIndices.size(), std::size_t{ 2 });
        MARAS_CHECK_EQ(trainCands[0].topAffinityClassIndices.size(), std::size_t{ 2 });
        const auto soleIt = std::find_if(trainCands.begin(), trainCands.end(), [&](const auto& t) {
            return t.childId == soleMotherKid.childId;
        });
        MARAS_REQUIRE(soleIt != trainCands.end());
        MARAS_CHECK_EQ(soleIt->parentAId, loverNpcWife);
        MARAS_CHECK(soleIt->parentBId.IsNull());

        // Disabling autonomousFamilyAllowVanillaChildren excludes 0x00..0xFE placed children -> 3 synthetic kids left
        ws.settings.Write().autonomousFamilyAllowVanillaChildren = false;
        const auto noVanillaTrainCands = FilterEligibleTrainingChildren(ws.Snapshot(), 30.0f, catalog, meta);
        MARAS_REQUIRE_EQ(noVanillaTrainCands.size(), std::size_t{ 3 });
        MARAS_CHECK(!std::any_of(noVanillaTrainCands.begin(), noVanillaTrainCands.end(), [&](const auto& t) {
            return t.childId == vanillaKid.childId;
        }));
        ws.settings.Write().autonomousFamilyAllowVanillaChildren = true;

        // With parent guild affiliation, parent faction membership narrows topAffinity & records parentAffiliatedClassIndices
        struct StubAffPort final : Domain::Lineage::IParentAffiliationPort {
            ActorId legionParent{};
            bool MatchesNpcKey(ActorId, std::string_view) const override { return false; }
            std::int32_t GetFactionRank(ActorId pid, std::string_view fKey) const override {
                return (pid == legionParent && fKey == "ImperialFaction") ? 1 : -1;
            }
            bool IsQuestCompleted(std::string_view) const override { return false; }
            std::int32_t GetQuestStage(std::string_view) const override { return 0; }
            std::string GetParentDisplayName(ActorId) const override { return {}; }
        } affPort;
        affPort.legionParent = npcHusb;

        const auto affCands = FilterEligibleTrainingChildren(ws.Snapshot(), 30.0f, catalog, meta, &affPort);
        const auto kid1It = std::find_if(affCands.begin(), affCands.end(), [&](const auto& t) {
            return t.childId == existing1.childId;
        });
        MARAS_REQUIRE(kid1It != affCands.end());
        MARAS_REQUIRE_EQ(kid1It->topAffinityClassIndices.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(kid1It->topAffinityClassIndices[0], 1);
        MARAS_REQUIRE_EQ(kid1It->parentAffiliatedClassIndices.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(kid1It->parentAffiliatedClassIndices[0], 1);

        // 5. Weighted shortlist sampling does not starve Dating couples behind 25 Married couples
        std::vector<FamilyBirthCandidate> largePool;
        for (std::uint32_t i = 0; i < 25; ++i) {
            FamilyBirthCandidate mc{};
            mc.motherId = ActorId{ 0x00070000u + i * 2u };
            mc.fatherId = ActorId{ 0x00070001u + i * 2u };
            mc.relationshipStatus = RelationshipStatus::Married;
            mc.weight = 13;
            largePool.push_back(mc);
        }
        FamilyBirthCandidate datingCand{};
        datingCand.motherId = ActorId{ 0x00080000u };
        datingCand.fatherId = ActorId{ 0x00080001u };
        datingCand.relationshipStatus = RelationshipStatus::Dating;
        datingCand.weight = 7;
        largePool.push_back(datingCand);

        DeterministicRng shortlistRng{ 42u };
        bool sawDatingInShortlist = false;
        for (int trial = 0; trial < 20; ++trial) {
            const auto sampled = SampleBirthShortlistWeighted(largePool, 20, shortlistRng);
            MARAS_REQUIRE_EQ(sampled.size(), std::size_t{ 20 });
            if (std::any_of(sampled.begin(), sampled.end(), [&](const auto& c) {
                    return c.motherId == datingCand.motherId;
                })) {
                sawDatingInShortlist = true;
                break;
            }
        }
        MARAS_CHECK(sawDatingInShortlist);

        // 6. Non-SkyrimNet weighted roll & manual forcePickWhenAvailable
        DeterministicRng rng{ 7u };
        const auto forcedPlan = RollAutonomousFamilyEvents(cands, affCands, rng, /*forcePickWhenAvailable=*/true);
        MARAS_REQUIRE(forcedPlan.birth.has_value());
        MARAS_CHECK(!forcedPlan.birth->motherId.IsNull());
        MARAS_REQUIRE(forcedPlan.training.has_value());
        MARAS_CHECK(forcedPlan.training->trainingClassIndex == 0 || forcedPlan.training->trainingClassIndex == 1);
    }

}  // namespace MARAS::Tests
