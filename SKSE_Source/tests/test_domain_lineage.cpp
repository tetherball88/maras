#include "TestHarness.h"

#include "maras/domain/lineage/ChildGrowthRules.h"
#include "maras/domain/lineage/ChildIdentityRules.h"
#include "maras/domain/lineage/ChildLifecycleRules.h"
#include "maras/domain/lineage/ChildProfileGuidance.h"
#include "maras/domain/lineage/ChildQuestProtectionRules.h"
#include "maras/domain/lineage/FertilityLifecycleRules.h"
#include "maras/domain/lineage/FertilityRules.h"
#include "maras/domain/lineage/LineageRules.h"
#include "maras/domain/lineage/NamePool.h"
#include "maras/domain/lineage/PaternityActionRules.h"
#include "maras/domain/lineage/TrainingCatalog.h"
#include "maras/domain/lineage/VanillaChildImportRules.h"
#include "maras/foundation/IRng.h"
#include "maras/projection/PerspectiveView.h"
#include "maras/state/SpatialActorSnapshot.h"
#include "maras/state/WorldState.h"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace MARAS::Tests {

    namespace {
        using namespace MARAS::Foundation;
        using namespace MARAS::State;
        using namespace MARAS::Domain::Lineage;
        using MARAS::Projection::PerspectiveView;

        struct StubLineageMeta final : public IActorMetadataProvider {
            std::unordered_map<ActorId, std::string> names{};
            std::unordered_map<ActorId, BaseId> baseIds{};
            std::unordered_map<ActorId, ActorSex> sexes{};

            ActorSex GetSex(ActorId actorId) const noexcept override {
                if (const auto it = sexes.find(actorId); it != sexes.end()) {
                    return it->second;
                }
                return IActorMetadataProvider::GetSex(actorId);
            }

            std::string GetActorName(ActorId actorId) const override {
                if (const auto it = names.find(actorId); it != names.end()) {
                    return it->second;
                }
                return IActorMetadataProvider::GetActorName(actorId);
            }

            BaseId GetActorBaseId(ActorId actorId) const noexcept override {
                if (const auto it = baseIds.find(actorId); it != baseIds.end()) {
                    return it->second;
                }
                return BaseId{ actorId.raw() };
            }
        };

        struct StubAffiliationPort final : public IParentAffiliationPort {
            std::unordered_map<ActorId, std::int32_t> ranks{};
            std::unordered_set<std::string> completedQuests{};
            std::unordered_set<std::string> matchedNpcs{};

            bool MatchesNpcKey(ActorId parentId, std::string_view npcKey) const override {
                return matchedNpcs.contains(std::format("{}:{}", parentId.raw(), npcKey));
            }
            std::int32_t GetFactionRank(ActorId parentId, std::string_view) const override {
                if (const auto it = ranks.find(parentId); it != ranks.end()) {
                    return it->second;
                }
                return -1;
            }
            bool IsQuestCompleted(std::string_view questKey) const override {
                return completedQuests.contains(std::string(questKey));
            }
            std::int32_t GetQuestStage(std::string_view) const override {
                return 0;
            }
            std::string GetParentDisplayName(ActorId parentId) const override {
                return parentId.IsPlayer() ? "Dragonborn" : "MentorParent";
            }
        };

    }  // namespace

    MARAS_TEST(DomainLineage, AdoptionBlockBeastbloodGuardiansAndOrders) {
        std::string reason;
        MARAS_CHECK(IsChildBlockedFromAdoption(
            RefId{ kAventusAretinoRefRawId }, BaseId{}, true, &reason));
        MARAS_CHECK(!reason.empty());
        MARAS_CHECK(!IsChildBlockedFromAdoption(
            RefId{ kAventusAretinoRefRawId }, BaseId{}, false, &reason));

        ChildRecord wwRec{};
        wwRec.childId = ChildId{ 0x00021001u };
        wwRec.name = "AelaJr";
        wwRec.bioMother = ActorId{ 0x00020001u };
        wwRec.bioFather = ActorId{ 0x00020002u };
        EvaluateChildBeastbloodInheritance(wwRec, true, true);
        MARAS_CHECK(wwRec.hasBeastblood);
        MARAS_CHECK(wwRec.beastbloodEvaluated);

        ChildRecord mortalRec{};
        mortalRec.childId = ChildId{ 0x00021002u };
        mortalRec.isAdopted = true;
        EvaluateChildBeastbloodInheritance(mortalRec, false, false);
        MARAS_CHECK(!mortalRec.hasBeastblood);
        MARAS_CHECK(mortalRec.beastbloodEvaluated);

        MARAS_CHECK(IsCompanionRetryCooldownElapsed(0.0f, 5.0f));
        MARAS_CHECK(!IsCompanionRetryCooldownElapsed(10.0f, 20.0f));
        MARAS_CHECK(IsCompanionRetryCooldownElapsed(10.0f, 26.0f));

        WorldState ws{};
        StubLineageMeta meta{};
        const ActorId gB{ 0x00020011u };
        const ChildId cid{ 0x00021010u };

        ChildRegistrationInput input{};
        input.childId = cid;
        input.guardianA = ActorId::Player();
        input.guardianB = gB;
        input.name = "Sissel";
        input.isAdopted = true;
        const auto regOut = ApplyRegisterChild(ws, input, meta);
        MARAS_CHECK(regOut.changed);
        MARAS_CHECK(ws.lineage.Read().FindChild(cid)->guardians.HasSameSet(gB, ActorId::Player()));

        // Orders & expiry (while in player household)
        const auto ord1 = ApplyOrderIssue(ws, cid, 2.0f, 3.0f, 100.0f);
        MARAS_CHECK(ord1.applied);
        MARAS_CHECK_EQ(*ord1.orderToApply, 2.0f);
        const auto expired = ApplyExpiredOrders(ws, 104.0f);
        MARAS_REQUIRE_EQ(expired.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(expired[0], cid);

        const auto remGuard = ApplySetChildGuardian(ws, cid, ActorId::Player(), false, meta);
        MARAS_CHECK(remGuard.changed);
        MARAS_CHECK(ws.lineage.Read().FindChild(cid)->guardians.IsSoleGuardian(gB));

        DeterministicRng rng{ 77u };
        MARAS_CHECK_EQ(PickWeightedChild(ws.Snapshot(), { cid }, 105.0f, rng), cid);

        // SelectForcegreetChildrenByHouse selects only !forcegreetPending physical ChildStage::Child
        const HouseId breezehome{ 0x00021900u };
        ws.household.Write().RegisterHouse(breezehome, RefId{ 0x00021901u }, true);
        const ChildId readyChild{ 0x00021910u };
        const ChildId pendingChild{ 0x00021911u };
        const ChildId infantChild{ 0x00021912u };
        const ChildId adultChild{ 0x00021913u };
        const ChildId synthChild{ 0xFF700190u };
        for (auto [c, stg, fg] : std::array<std::tuple<ChildId, ChildStage, bool>, 5>{ {
                 { readyChild, ChildStage::Child, false },
                 { pendingChild, ChildStage::Child, true },
                 { infantChild, ChildStage::Infant, false },
                 { adultChild, ChildStage::Adult, false },
                 { synthChild, ChildStage::Child, false } } }) {
            ChildRecord lr{};
            lr.childId = c;
            lr.stage = stg;
            ws.lineage.Write().UpsertChild(lr);
            ChildHouseholdRecord hr{};
            hr.childId = c;
            hr.currentHouseId = breezehome;
            hr.forcegreetPending = fg;
            ws.household.Write().UpsertChildState(hr);
        }
        const auto fgCandidates = SelectForcegreetChildrenByHouse(ws.Snapshot(), breezehome, true);
        MARAS_REQUIRE_EQ(fgCandidates.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(fgCandidates[0], readyChild);

        // ApplySetPresumedFather initializes secret on differing father & clears on bioMother/bioFather/0
        const ActorId bioMom{ 0x00021920u };
        const ActorId bioDad{ 0x00021921u };
        const ActorId hub{ 0x00021922u };
        ChildRecord patChild{};
        patChild.childId = ChildId{ 0x00021925u };
        patChild.stage = ChildStage::Child;
        patChild.bioMother = bioMom;
        patChild.bioFather = bioDad;
        ws.lineage.Write().UpsertChild(patChild);

        MARAS_CHECK(ApplySetPresumedFather(ws, SetPresumedFatherInput{
            .childId = patChild.childId,
            .fatherId = hub,
            .currentGameDay = 42.0f,
            .bioFatherName = "Faendal",
            .presumedFatherRaceEditorId = "NordRace",
            .bioFatherRaceEditorId = "WoodElfRace"
        }));
        {
            const auto* r = ws.lineage.Read().FindChild(patChild.childId);
            MARAS_REQUIRE(r != nullptr);
            MARAS_CHECK_EQ(r->presumedFather, hub);
            MARAS_CHECK(r->paternitySecret.isSecret && r->paternitySecret.isSecretForPartner &&
                        r->paternitySecret.isSecretForBioFather && r->paternitySecret.hasPhenotypeMismatch);
            MARAS_CHECK_EQ(r->paternitySecret.bioFatherName, std::string("Faendal"));
        }
        MARAS_CHECK(ApplySetPresumedFather(ws, SetPresumedFatherInput{ .childId = patChild.childId, .fatherId = bioMom }));
        MARAS_CHECK(ws.lineage.Read().FindChild(patChild.childId)->presumedFather.IsNull());
        MARAS_CHECK(!ws.lineage.Read().FindChild(patChild.childId)->paternitySecret.HasActiveSecret());
    }

    MARAS_TEST(DomainLineage, FertilityPhenotypeAndPaternitySecretLifecycle) {
        MARAS_CHECK_EQ(ClassifyPhenotypeTierFromEditorID("NordRace"), PhenotypeTier::PaleHuman);
        MARAS_CHECK_EQ(ClassifyPhenotypeTierFromEditorID("RedguardRace"), PhenotypeTier::Redguard);
        MARAS_CHECK_EQ(ClassifyPhenotypeTierFromEditorID("KhajiitRace"), PhenotypeTier::Khajiit);
        MARAS_CHECK_EQ(ClassifyPhenotypeTierFromEditorID("HighElfRace"), PhenotypeTier::Mer);
        MARAS_CHECK(HasPhenotypeMismatch("NordRace", "KhajiitRace"));
        MARAS_CHECK(!HasPhenotypeMismatch("NordRace", "ImperialRace"));

        WorldState ws{};
        StubLineageMeta meta{};
        DeterministicRng rng{ 99u };
        const ActorId mother{ 0x00022001u };
        const ActorId spouse{ 0x00022002u };
        const ActorId lover{ 0x00022003u };
        meta.names[mother] = "Camilla";
        meta.names[spouse] = "Sven";
        meta.names[lover] = "Faendal";

        (void)ws.TransitionRelationship(mother, spouse, RelationshipStatus::Married, 1.0f, mother, meta);

        UnbornChildRegistrationInput unborn{};
        unborn.bioMother = mother;
        unborn.bioFather = lover;
        unborn.bioFatherName = "Faendal";
        unborn.presumedFatherRaceEditorId = "NordRace";
        unborn.bioFatherRaceEditorId = "WoodElfRace";
        unborn.conceptionTimestamp = 5.0f;

        const auto reg = ApplyRegisterUnbornChild(ws, unborn, meta);
        MARAS_REQUIRE(!reg.childId.IsNull());
        MARAS_CHECK_EQ(reg.presumedFather, spouse);
        MARAS_CHECK(reg.hasSecret);
        MARAS_CHECK(reg.hasPhenotypeMismatch);

        // Reveal pregnancy to partner while still unborn clears pregnancy-only secret flag first
        const auto pregReveal = ApplyRevealPregnancyToPartner(ws, reg.childId, "talk");
        MARAS_CHECK(pregReveal.updated);
        MARAS_CHECK(!ws.lineage.Read().FindChild(reg.childId)->paternitySecret.isPregnancySecretForPartner);
        MARAS_CHECK(ws.lineage.Read().FindChild(reg.childId)->paternitySecret.isSecretForPartner);

        // Promote unborn to infant
        const auto promo = ApplyPromoteUnbornToInfant(
            ws, mother, 20.0f, "ElvenBaby", lover, false, false, meta, rng);
        MARAS_CHECK(promo.promoted);
        MARAS_CHECK(promo.isSecretForPartner);
        MARAS_CHECK(promo.isSecretForBioFather);

        const auto* rec = ws.lineage.Read().FindChild(reg.childId);
        MARAS_REQUIRE(rec != nullptr);
        MARAS_CHECK_EQ(rec->stage, ChildStage::Infant);
        MARAS_CHECK_EQ(rec->name, "ElvenBaby");

        // Daily roll respects phenotype/growth settings and reveals cleanly via ApplyPaternitySecretFallback when triggered
        ws.settings.Write().paternityPhenotypeBaseChance = 100;
        ws.settings.Write().paternityPhenotypeMaxChance = 100;
        ws.settings.Write().paternityNonSkyrimNetRevealChance = 100;
        MARAS_CHECK(EvaluatePaternitySecretDailyRoll(*ws.lineage.Read().FindChild(reg.childId), ws.settings.Read(), 25.0f, rng));

        const auto fallback = ApplyPaternitySecretFallback(ws, reg.childId, 25.0f, meta, rng);
        MARAS_CHECK(fallback.evaluated);
        MARAS_CHECK(fallback.revealed);
        MARAS_CHECK(!ws.lineage.Read().FindChild(reg.childId)->paternitySecret.isSecret);
    }

    MARAS_TEST(DomainLineage, ChildGrowthTrainingCatalogAndNamePool) {
        MARAS_CHECK_EQ(*ParseSkillIndex("Marksman"), SkillIndex::Archery);
        MARAS_CHECK_EQ(*ParseSkillIndex("speechcraft"), SkillIndex::Speech);
        MARAS_CHECK_EQ(ComputeEffectiveChildLevel(5), std::uint16_t{ 10 });
        MARAS_CHECK_EQ(ComputeEffectiveChildLevel(99), std::uint16_t{ 50 });

        ChildRecord child{};
        child.childId = ChildId{ 0x00023001u };
        child.name = "Alessia";
        child.bioMother = ActorId::Player();
        child.guardians.Assign(ActorId::Player(), ActorId{ 0x00023002u });

        ParentLineageInput bioMom{ ActorId::Player(), 30, { SkillIndex::OneHanded, SkillIndex::Block, SkillIndex::HeavyArmor, SkillIndex::Archery } };
        ParentLineageInput guard{ ActorId{ 0x00023002u }, 25, { SkillIndex::Destruction, SkillIndex::Restoration, SkillIndex::Alteration, SkillIndex::Conjuration } };
        const std::array<ParentLineageInput, 2> guards{ bioMom, guard };
        const std::array<std::string, 2> blessings{ "mara_blessing", "azura_blessing" };

        EvaluateChildGuardianLineageAtGraduation(child, &bioMom, nullptr, guards, blessings);
        MARAS_CHECK(child.bioLineageEvaluated);
        MARAS_CHECK(child.guardianLineageEvaluated);
        MARAS_CHECK(child.bioSkillBonuses[static_cast<std::size_t>(SkillIndex::OneHanded)] > 0);
        MARAS_CHECK(child.guardianSkillBonuses[static_cast<std::size_t>(SkillIndex::Destruction)] > 0);
        MARAS_CHECK(!child.daedricBlessingId.empty() && child.daedricBlessingId != "none");

        // TrainingCatalog discounts & requirements
        TrainingCatalog catalog{};
        TrainingClassSpec spec{};
        spec.id = "companions";
        spec.className = "Shield-Sibling";
        spec.locationName = "Jorrvaskr";
        spec.trainingContext = "to spar with the Companions at Jorrvaskr in Whiterun";
        spec.costMultiplier = 1.5f;
        spec.requiresBeastblood = true;
        spec.leaderFactionKeys = { "CompanionsLeader" };
        spec.memberFactionKeys = { "CompanionsMember" };
        catalog.SetData({ spec }, {});

        MARAS_CHECK_EQ(catalog.FindClassByLocation("jorrvaskr"), 0);
        MARAS_REQUIRE(catalog.ResolveClassSpec(0, "") != nullptr);
        MARAS_CHECK_EQ(catalog.ResolveClassSpec(0, "")->trainingContext,
                       std::string("to spar with the Companions at Jorrvaskr in Whiterun"));
        MARAS_REQUIRE(catalog.ResolveClassSpec(-1, "JORRVASKR") != nullptr);
        MARAS_CHECK_EQ(catalog.ResolveClassSpec(-1, "JORRVASKR")->className, std::string("Shield-Sibling"));
        MARAS_CHECK(catalog.ResolveClassSpec(-1, "Unknown Hall") == nullptr);
        MARAS_CHECK_EQ(catalog.GetEffectiveTrainingCost(0, 1000), 1500);
        MARAS_CHECK_EQ(catalog.GetDiscountedTrainingCost(0, 1000, 25), 1125);

        WorldState ws{};
        ws.lineage.Write().UpsertChild(child);
        auto worldSnap = std::make_shared<const WorldStateSnapshot>(ws.Snapshot());
        auto view = PerspectiveView::ForActor(
            worldSnap, std::make_shared<const SpatialActorSnapshot>(), ActorId::Player());
        StubAffiliationPort port{};
        port.ranks[ActorId::Player()] = 0;

        const auto discount = catalog.EvaluateChildTrainingDiscount(child.childId, 0, view, port);
        MARAS_CHECK_EQ(discount.discountPercent, 25);
        MARAS_CHECK(catalog.EvaluatePlayerRequirements(0, true, port));

        // NamePool uniqueness & critter names
        NamePool pool{};
        pool.SetChildNames(
            { { "nord", { "Hakon", "Torvar" } } },
            { { "nord", { "Freya" } } });
        pool.SetCritterNames({ { "fox", { "Pumpkin", "Rusty" } } });
        DeterministicRng rng{ 123u };
        const std::unordered_set<std::string> taken{ "hakon" };
        MARAS_CHECK_EQ(pool.GetRandomChildName("NordRace", false, taken, true, rng), "Torvar");
        const std::string critter = pool.GetRandomCritterName("FoxRace", rng);
        MARAS_CHECK(critter == "Pumpkin" || critter == "Rusty");
    }

    MARAS_TEST(DomainLineage, FertilityUnbornTwinPromotionAndTargetedRemoval) {
        WorldState ws{};
        StubLineageMeta meta{};
        DeterministicRng rng{ 111u };

        const ActorId mother{ 0x00024001u };
        const ActorId sven{ 0x00024002u };
        const ActorId faendal{ 0x00024003u };
        meta.names[mother] = "Camilla";
        meta.names[sven] = "Sven";
        meta.names[faendal] = "Faendal";
        (void)ws.TransitionRelationship(mother, sven, RelationshipStatus::Married, 1.0f, mother, meta);

        // Twin 1 (legitimate with Sven) & Twin 2 (secret with Faendal + phenotype mismatch)
        const auto regSven = ApplyRegisterUnbornChild(ws, UnbornChildRegistrationInput{
            .bioMother = mother,
            .bioFather = sven,
            .bioFatherName = "Sven",
            .presumedFatherRaceEditorId = "NordRace",
            .bioFatherRaceEditorId = "NordRace",
            .conceptionTimestamp = 5.0f
        }, meta);
        MARAS_REQUIRE(!regSven.childId.IsNull());
        MARAS_CHECK(!regSven.hasSecret);

        const auto regFaendal = ApplyRegisterUnbornChild(ws, UnbornChildRegistrationInput{
            .bioMother = mother,
            .bioFather = faendal,
            .bioFatherName = "Faendal",
            .presumedFatherRaceEditorId = "NordRace",
            .bioFatherRaceEditorId = "WoodElfRace",
            .conceptionTimestamp = 6.0f
        }, meta);
        MARAS_REQUIRE(!regFaendal.childId.IsNull());
        MARAS_CHECK(regFaendal.hasSecret);
        MARAS_CHECK(regFaendal.hasPhenotypeMismatch);

        // Promote specifically Faendal's fetus while leaving Sven's twin Unborn
        ws.settings.Write().paternityPhenotypeBirthChance = 100;
        const auto promo = ApplyPromoteUnbornToInfant(
            ws, mother, 20.0f, "Elvenia", faendal, false, false, meta, rng);
        MARAS_REQUIRE(promo.promoted);
        MARAS_CHECK_EQ(promo.childId, regFaendal.childId);
        MARAS_CHECK(promo.evaluateAtBirth);
        MARAS_CHECK_EQ(ws.lineage.Read().GetUnbornOfMother(mother).size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(ws.lineage.Read().FindChild(regSven.childId)->stage, ChildStage::Unborn);
        MARAS_CHECK_EQ(ws.lineage.Read().FindChild(regFaendal.childId)->stage, ChildStage::Infant);

        // Register a third unborn child (from Faendal again) alongside Sven's remaining unborn child
        const auto regFaendal2 = ApplyRegisterUnbornChild(ws, UnbornChildRegistrationInput{
            .bioMother = mother,
            .bioFather = faendal,
            .bioFatherName = "Faendal",
            .conceptionTimestamp = 25.0f
        }, meta);
        MARAS_CHECK_EQ(ws.lineage.Read().GetUnbornOfMother(mother).size(), std::size_t{ 2 });

        // Targeted removal by bioFather removes only Faendal's unborn fetus and reports affected guardians
        std::vector<ActorId> affected;
        const auto removedFaendal = ApplyRemoveUnbornChild(ws, mother, faendal, &affected);
        MARAS_REQUIRE_EQ(removedFaendal.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(removedFaendal[0], regFaendal2.childId);
        MARAS_CHECK(std::find(affected.begin(), affected.end(), mother) != affected.end());
        MARAS_CHECK(std::find(affected.begin(), affected.end(), sven) != affected.end());
        MARAS_CHECK_EQ(ws.lineage.Read().GetUnbornOfMother(mother).size(), std::size_t{ 1 });

        // Wildcard removal (null bioFather) removes remaining unborn children
        const auto removedAll = ApplyRemoveUnbornChild(ws, mother, ActorId{});
        MARAS_REQUIRE_EQ(removedAll.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(removedAll[0], regSven.childId);
        MARAS_CHECK(ws.lineage.Read().GetUnbornOfMother(mother).empty());
    }

    MARAS_TEST(DomainLineage, FertilitySiblingSecretPropagationOnPartnerAndFullResolve) {
        WorldState ws{};
        StubLineageMeta meta{};
        const ActorId mother{ 0x00024101u };
        const ActorId sven{ 0x00024102u };
        const ActorId faendal{ 0x00024103u };
        const ActorId mikael{ 0x00024104u };
        (void)ws.TransitionRelationship(mother, sven, RelationshipStatus::Married, 1.0f, mother, meta);

        const auto fA = ApplyRegisterUnbornChild(ws, UnbornChildRegistrationInput{
            .bioMother = mother, .bioFather = faendal, .conceptionTimestamp = 5.0f
        }, meta);
        const auto fB = ApplyRegisterUnbornChild(ws, UnbornChildRegistrationInput{
            .bioMother = mother, .bioFather = faendal, .conceptionTimestamp = 5.0f
        }, meta);
        const auto fC = ApplyRegisterUnbornChild(ws, UnbornChildRegistrationInput{
            .bioMother = mother, .bioFather = mikael, .conceptionTimestamp = 6.0f
        }, meta);

        // Partner resolves fetus A via confession while still unborn & unannounced
        const auto partnerReveal = ApplyResolvePaternitySecretForPartner(ws, fA.childId, "confess");
        MARAS_CHECK(partnerReveal.updated);
        MARAS_CHECK(partnerReveal.learnedPartner);
        MARAS_CHECK(partnerReveal.wasPregnancySecretForPartner);
        MARAS_CHECK_EQ(partnerReveal.modEventOutcome, "mother_confessed_presumed_unannounced");
        MARAS_CHECK_EQ(partnerReveal.memoryOutcome, "mother_confessed_presumed");

        // All 3 unborn fetuses lose isPregnancySecretForPartner; A & B lose isSecretForPartner, while C keeps it!
        const auto* recA = ws.lineage.Read().FindChild(fA.childId);
        const auto* recB = ws.lineage.Read().FindChild(fB.childId);
        const auto* recC = ws.lineage.Read().FindChild(fC.childId);
        MARAS_REQUIRE(recA && recB && recC);
        MARAS_CHECK(!recA->paternitySecret.isPregnancySecretForPartner);
        MARAS_CHECK(!recB->paternitySecret.isPregnancySecretForPartner);
        MARAS_CHECK(!recC->paternitySecret.isPregnancySecretForPartner);
        MARAS_CHECK(!recA->paternitySecret.isSecretForPartner && recA->paternitySecret.discoveredByPartner);
        MARAS_CHECK(!recB->paternitySecret.isSecretForPartner && recB->paternitySecret.discoveredByPartner);
        MARAS_CHECK(recC->paternitySecret.isSecretForPartner && !recC->paternitySecret.discoveredByPartner);

        // Full resolve on fetus C flips all secret flags for Mikael's fetus
        const auto fullC = ApplyResolvePaternitySecret(ws, fC.childId, "discovered");
        MARAS_CHECK(fullC.updated);
        MARAS_CHECK(fullC.learnedPartner);
        MARAS_CHECK(fullC.learnedBioFather);
        MARAS_CHECK_EQ(fullC.modEventOutcome, "presumed_father_learnt");
        MARAS_CHECK(!ws.lineage.Read().FindChild(fC.childId)->paternitySecret.HasActiveSecret());
    }

    MARAS_TEST(DomainLineage, FertilityResolveForBioFatherAndSetSecretEdgesBypassCooldown) {
        WorldState ws{};
        StubLineageMeta meta{};
        const ActorId mother{ 0x00024201u };
        const ActorId sven{ 0x00024202u };
        const ActorId faendal{ 0x00024203u };
        (void)ws.TransitionRelationship(mother, sven, RelationshipStatus::Married, 1.0f, mother, meta);

        const auto fA = ApplyRegisterUnbornChild(ws, UnbornChildRegistrationInput{
            .bioMother = mother, .bioFather = faendal, .conceptionTimestamp = 12.0f
        }, meta);

        // Partial bio-father reveal clears only bioFather edge; partner & master isSecret remain true
        const auto bioOut = ApplyResolvePaternitySecretForBioFather(ws, fA.childId, "chat");
        MARAS_CHECK(bioOut.updated);
        MARAS_CHECK(bioOut.learnedBioFather);
        MARAS_CHECK(!bioOut.learnedPartner);
        MARAS_CHECK_EQ(bioOut.modEventOutcome, "bio_father_learnt");
        {
            const auto* rec = ws.lineage.Read().FindChild(fA.childId);
            MARAS_CHECK(!rec->paternitySecret.isSecretForBioFather);
            MARAS_CHECK(rec->paternitySecret.discoveredByBioFather);
            MARAS_CHECK(rec->paternitySecret.isSecretForPartner);
            MARAS_CHECK(rec->paternitySecret.isSecret);
        }

        // Resolving partner edge now transitions master isSecret -> false & discovered -> true
        const auto pOut = ApplySetPaternitySecretEdges(ws, fA.childId, std::nullopt, false, std::nullopt, true);
        MARAS_CHECK(pOut.updated);
        MARAS_CHECK(pOut.learnedPartner);
        MARAS_CHECK_EQ(pOut.modEventOutcome, "presumed_father_learnt_unannounced");
        {
            const auto* rec = ws.lineage.Read().FindChild(fA.childId);
            MARAS_CHECK(!rec->paternitySecret.HasActiveSecret());
            MARAS_CHECK(rec->paternitySecret.discovered);
            MARAS_CHECK_EQ(rec->paternitySecret.lastCheckTimestamp, 0.0f);
        }
    }

    MARAS_TEST(DomainLineage, FertilityBioFatherStepInCandidatesFilters) {
        WorldState ws{};
        StubLineageMeta meta{};

        const ActorId singleMother{ 0x00024301u };
        const ActorId partneredMother{ 0x00024302u };
        const ActorId spouse{ 0x00024303u };
        const ActorId eligibleBioFather{ 0x00024304u };
        const ActorId deadBioFather{ 0x00024305u };
        const ActorId partneredBioFather{ 0x00024306u };
        const ActorId bfSpouse{ 0x00024307u };
        const ActorId exBioFather{ 0x00024308u };
        const ActorId activeBioFather{ 0x00024309u };

        (void)ws.TransitionRelationship(partneredMother, spouse, RelationshipStatus::Married, 1.0f, partneredMother, meta);
        (void)ws.TransitionRelationship(partneredBioFather, bfSpouse, RelationshipStatus::Dating, 1.0f, partneredBioFather, meta);
        (void)ws.TransitionRelationship(singleMother, exBioFather, RelationshipStatus::ExLover, 1.0f, singleMother, meta);
        (void)ws.TransitionRelationship(singleMother, activeBioFather, RelationshipStatus::Lover, 1.0f, singleMother, meta);

        // Register candidates on singleMother
        (void)ApplyRegisterUnbornChild(ws, { .bioMother = singleMother, .bioFather = eligibleBioFather }, meta);
        (void)ApplyRegisterUnbornChild(ws, { .bioMother = singleMother, .bioFather = ActorId::UnknownFather() }, meta);
        (void)ApplyRegisterUnbornChild(ws, { .bioMother = singleMother, .bioFather = ActorId::Player() }, meta);
        (void)ApplyRegisterUnbornChild(ws, { .bioMother = singleMother, .bioFather = deadBioFather }, meta);
        (void)ApplyRegisterUnbornChild(ws, { .bioMother = singleMother, .bioFather = partneredBioFather }, meta);
        (void)ApplyRegisterUnbornChild(ws, { .bioMother = singleMother, .bioFather = exBioFather }, meta);
        (void)ApplyRegisterUnbornChild(ws, { .bioMother = singleMother, .bioFather = activeBioFather }, meta);
        (void)ApplyRegisterUnbornChild(ws, { .bioMother = partneredMother, .bioFather = eligibleBioFather }, meta);
        (void)ApplyRegisterUnbornChild(ws, { .bioMother = ActorId::Player(), .bioFather = eligibleBioFather }, meta);

        struct DeadAwareMeta final : public IActorMetadataProvider {
            ActorId deadId{};
            bool IsAliveAndValid(ActorId actorId) const noexcept override { return actorId != deadId; }
        } deadMeta{};
        deadMeta.deadId = deadBioFather;

        // Player & partnered mothers always empty
        MARAS_CHECK(CollectBioFatherStepInCandidates(ws.Snapshot(), ActorId::Player(), deadMeta).empty());
        MARAS_CHECK(CollectBioFatherStepInCandidates(ws.Snapshot(), partneredMother, deadMeta).empty());

        // Single mother collects ONLY eligibleBioFather (filtering UnknownFather, Player, dead, partnered, Ex, Active)
        const auto cands = CollectBioFatherStepInCandidates(ws.Snapshot(), singleMother, deadMeta);
        MARAS_REQUIRE_EQ(cands.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(cands[0], eligibleBioFather);
    }

    MARAS_TEST(DomainLineage, FertilityPaternitySecretFallbackBreakup) {
        struct FixedZeroRng final : public IRng {
            float NextFloat(float minVal = 0.0f, float = 1.0f) override { return minVal; }
            std::int32_t NextInt(std::int32_t minVal, std::int32_t) override { return minVal; }
        };

        StubLineageMeta meta{};
        FixedZeroRng alwaysRollRng{};
        const ActorId lover{ 0x00024499u };

        // Closed Married / Engaged / Dating -> Divorced / Jilted / ExDating on fallback breakup roll
        for (auto [startStatus, expectedBreakup] : std::array<std::pair<RelationshipStatus, RelationshipStatus>, 3>{ {
                 { RelationshipStatus::Married, RelationshipStatus::Divorced },
                 { RelationshipStatus::Engaged, RelationshipStatus::Jilted },
                 { RelationshipStatus::Dating, RelationshipStatus::ExDating } } }) {
            WorldState ws{};
            ws.settings.Write().paternityNonSkyrimNetRevealChance = 100;
            ws.settings.Write().paternityBreakupChance = 50;
            const ActorId mother{ 0x00024401u };
            const ActorId partner{ 0x00024402u };
            (void)ws.TransitionRelationship(mother, partner, startStatus, 1.0f, mother, meta);
            const auto reg = ApplyRegisterUnbornChild(ws, {
                .bioMother = mother, .bioFather = lover, .conceptionTimestamp = 5.0f
            }, meta);

            const auto out = ApplyPaternitySecretFallback(ws, reg.childId, 25.0f, meta, alwaysRollRng);
            MARAS_CHECK(out.evaluated);
            MARAS_CHECK(out.revealed);
            MARAS_CHECK(out.brokeUp);
            MARAS_CHECK_EQ(ws.relationships.Read().GetStatus(mother, partner), expectedBreakup);
        }

        // Open Married -> revealed, but never breaks up
        {
            WorldState ws{};
            ws.settings.Write().paternityNonSkyrimNetRevealChance = 100;
            ws.settings.Write().paternityBreakupChance = 100;
            const ActorId mother{ 0x00024411u };
            const ActorId partner{ 0x00024412u };
            (void)ws.TransitionRelationship(mother, partner, RelationshipStatus::Married, 1.0f, mother, meta);
            (void)ws.SetPairOpen(mother, partner, true, 2.0f);
            const auto reg = ApplyRegisterUnbornChild(ws, {
                .bioMother = mother, .bioFather = lover, .conceptionTimestamp = 5.0f
            }, meta);

            const auto out = ApplyPaternitySecretFallback(ws, reg.childId, 25.0f, meta, alwaysRollRng);
            MARAS_CHECK(out.evaluated);
            MARAS_CHECK(out.revealed);
            MARAS_CHECK(!out.brokeUp);
            MARAS_CHECK_EQ(ws.relationships.Read().GetStatus(mother, partner), RelationshipStatus::Married);
        }
    }

    MARAS_TEST(DomainLineage, FertilityVisualDiscrepancyDescriptionsAllTiers) {
        MARAS_CHECK_EQ(ClassifyPhenotypeTierFromEditorID("ArgonianRace"), PhenotypeTier::Argonian);
        MARAS_CHECK_EQ(ClassifyPhenotypeTierFromEditorID("OrcRace"), PhenotypeTier::Orc);
        MARAS_CHECK_EQ(ClassifyPhenotypeTierFromEditorID("BretonRace"), PhenotypeTier::PaleHuman);
        MARAS_CHECK_EQ(ClassifyPhenotypeTierFromEditorID("ElderRace"), PhenotypeTier::PaleHuman);
        MARAS_CHECK_EQ(ClassifyPhenotypeTierFromEditorID("DarkElfRace"), PhenotypeTier::Mer);
        MARAS_CHECK_EQ(ClassifyPhenotypeTierFromEditorID("CustomAlienRace"), PhenotypeTier::Unknown);
        MARAS_CHECK_EQ(ClassifyPhenotypeTierFromEditorID(""), PhenotypeTier::Unknown);

        MARAS_CHECK_EQ(GetVisualDiscrepancyDescription(PhenotypeTier::PaleHuman, PhenotypeTier::PaleHuman, "Elvenia"), "");
        MARAS_CHECK_EQ(GetVisualDiscrepancyDescription(PhenotypeTier::Unknown, PhenotypeTier::Argonian, "Elvenia"), "");
        MARAS_CHECK(GetVisualDiscrepancyDescription(PhenotypeTier::Argonian, PhenotypeTier::PaleHuman, "Keshu").find("scales") != std::string::npos);
        MARAS_CHECK(GetVisualDiscrepancyDescription(PhenotypeTier::Khajiit, PhenotypeTier::PaleHuman, "J'zargo").find("fur") != std::string::npos);
        MARAS_CHECK(GetVisualDiscrepancyDescription(PhenotypeTier::Orc, PhenotypeTier::PaleHuman, "Ghorbash").find("tusks") != std::string::npos);
        MARAS_CHECK(GetVisualDiscrepancyDescription(PhenotypeTier::Mer, PhenotypeTier::PaleHuman, "Elvenia").find("Elven") != std::string::npos);
        MARAS_CHECK(GetVisualDiscrepancyDescription(PhenotypeTier::Redguard, PhenotypeTier::PaleHuman, "Amren").find("complexion") != std::string::npos);
    }

    MARAS_TEST(DomainLineage, PaternityActionRules_RevealDirectiveAndTargetClassification) {
        using namespace MARAS::Domain::Lineage;
        using MARAS::Foundation::ActorId;

        const auto bothAll = ParsePaternityRevealDirective("  Both  ", "all", "true_paternity");
        MARAS_CHECK(bothAll.isBoth);
        MARAS_CHECK(!bothAll.isPregnancyOnly);
        MARAS_CHECK(bothAll.resolveAllMatches);
        MARAS_CHECK(bothAll.fatherLookupQuery.empty());

        const auto pregOnly = ParsePaternityRevealDirective("Marcurio", "all", "pregnancy_only");
        MARAS_CHECK(!pregOnly.isBoth);
        MARAS_CHECK(pregOnly.isPregnancyOnly);
        MARAS_CHECK(!pregOnly.resolveAllMatches);
        MARAS_CHECK_EQ(pregOnly.fatherLookupQuery, std::string("Marcurio"));

        const auto announcePreg = ParsePaternityRevealDirective("Husband", "Sven Jr", "announce_pregnancy");
        MARAS_CHECK(announcePreg.isPregnancyOnly);
        const auto hidePat = ParsePaternityRevealDirective("targetFather_pregnancy_only", "all", "hide_paternity");
        MARAS_CHECK(hidePat.isPregnancyOnly);
        MARAS_CHECK(!hidePat.resolveAllMatches);

        // Exact ActorId / display-name identity overrides substring matches ("Fabio" contains "bio")
        const auto namedDirective = ParsePaternityRevealDirective("Fabio", "Baby", "true_paternity");
        MARAS_CHECK_EQ(
            ClassifyPaternityRevealTarget(
                namedDirective, ActorId{ 0x101u }, "Fabio",
                ActorId{ 0x202u }, "Vorstag",
                ActorId{ 0x101u }, "Fabio"),
            PaternityRevealTarget::PresumedPartner);
        MARAS_CHECK_EQ(
            ClassifyPaternityRevealTarget(
                namedDirective, ActorId{}, "Fabio",
                ActorId{ 0x202u }, "Vorstag",
                ActorId{ 0x101u }, "Fabio"),
            PaternityRevealTarget::PresumedPartner);
        MARAS_CHECK_EQ(
            ClassifyPaternityRevealTarget(
                namedDirective, ActorId{ 0x202u }, "Vorstag",
                ActorId{ 0x202u }, "Vorstag",
                ActorId{ 0x101u }, "Fabio"),
            PaternityRevealTarget::BioFather);

        // Role substring heuristics & unknown fallback
        const auto heuristicDirective = ParsePaternityRevealDirective("bio father", "Baby", "true_paternity");
        MARAS_CHECK_EQ(
            ClassifyPaternityRevealTarget(
                heuristicDirective, ActorId{}, "the biological father",
                ActorId{ 0x202u }, "Vorstag",
                ActorId{ 0x101u }, "Fabio"),
            PaternityRevealTarget::BioFather);
        MARAS_CHECK_EQ(
            ClassifyPaternityRevealTarget(
                heuristicDirective, ActorId{}, "presumed husband",
                ActorId{ 0x202u }, "Vorstag",
                ActorId{ 0x101u }, "Fabio"),
            PaternityRevealTarget::PresumedPartner);
        MARAS_CHECK_EQ(
            ClassifyPaternityRevealTarget(
                heuristicDirective, ActorId{}, "someone unknown",
                ActorId{ 0x202u }, "Vorstag",
                ActorId{ 0x101u }, "Fabio"),
            PaternityRevealTarget::Both);

        // Discovery target classification (BioFather must not be misclassified when partner edge is also secret)
        MARAS_CHECK_EQ(
            ClassifyPaternityDiscoveryTarget(ActorId{ 0x101u }, ActorId{ 0x101u }, ActorId{ 0x202u }, true),
            PaternityDiscoveryTarget::PresumedPartner);
        MARAS_CHECK_EQ(
            ClassifyPaternityDiscoveryTarget(ActorId{ 0x202u }, ActorId{ 0x101u }, ActorId{ 0x202u }, true),
            PaternityDiscoveryTarget::BioFather);
        MARAS_CHECK_EQ(
            ClassifyPaternityDiscoveryTarget(ActorId{ 0x303u }, ActorId{ 0x101u }, ActorId{ 0x202u }, true),
            PaternityDiscoveryTarget::PresumedPartner);
        MARAS_CHECK_EQ(
            ClassifyPaternityDiscoveryTarget(ActorId{ 0x303u }, ActorId{ 0x101u }, ActorId{ 0x202u }, false),
            PaternityDiscoveryTarget::BioFather);
    }

    MARAS_TEST(DomainLineage, FertilityLifecycleRules_ConceptionBatchLossAndSpawnPlans) {
        // 1. Provider parsing, FMR visible rank window, and BF cycle state actions
        MARAS_CHECK_EQ(ParseFertilityProvider("fmr"), FertilityProvider::Fmr);
        MARAS_CHECK_EQ(ParseFertilityProvider("FertilityMode"), FertilityProvider::Fmr);
        MARAS_CHECK_EQ(ParseFertilityProvider("BF"), FertilityProvider::BeeingFemale);
        MARAS_CHECK_EQ(ParseFertilityProvider("BeeingFemale"), FertilityProvider::BeeingFemale);
        MARAS_CHECK_EQ(ParseFertilityProvider("other"), FertilityProvider::Unknown);

        MARAS_CHECK(!IsFmrVisiblePregnancyRank(0));
        MARAS_CHECK(!IsFmrVisiblePregnancyRank(33));
        MARAS_CHECK(IsFmrVisiblePregnancyRank(34));
        MARAS_CHECK(IsFmrVisiblePregnancyRank(100));
        MARAS_CHECK(!IsFmrVisiblePregnancyRank(101));
        MARAS_CHECK(IsFmrVisiblePregnancyRank(120));

        MARAS_CHECK_EQ(ClassifyBfCycleState(4), BfCycleStateAction::None);
        MARAS_CHECK_EQ(ClassifyBfCycleState(5), BfCycleStateAction::VisibleTrimesterReveal);
        MARAS_CHECK_EQ(ClassifyBfCycleState(6), BfCycleStateAction::VisibleTrimesterReveal);
        MARAS_CHECK_EQ(ClassifyBfCycleState(7), BfCycleStateAction::VisibleTrimesterReveal);
        MARAS_CHECK_EQ(ClassifyBfCycleState(8), BfCycleStateAction::RecoveryDelivery);
        MARAS_CHECK_EQ(ClassifyBfCycleState(9), BfCycleStateAction::None);

        // 2. Conception gating: Unborn blocks both; FMR also blocks on "Newborn" infant whereas BF allows it
        const ActorId mother{ 0x00020100u };
        const ActorId bioFather1{ 0x00020200u };
        const ActorId bioFather2{ 0x00020300u };
        const ActorId bioFatherNtr{ 0x00020400u };
        const ActorId spouse{ 0x00020500u };
        const ChildId unbornConception{ 0xFF700009u };
        const ChildId infantNewborn{ 0xFF700010u };

        WorldState ws{};
        MARAS_CHECK(CanRegisterFertilityConception(ws.Snapshot(), mother, FertilityProvider::Fmr));
        MARAS_CHECK(CanRegisterFertilityConception(ws.Snapshot(), mother, FertilityProvider::BeeingFemale));

        {
            ChildRecord existingUnborn{};
            existingUnborn.childId = unbornConception;
            existingUnborn.bioMother = mother;
            existingUnborn.bioFather = bioFather1;
            existingUnborn.stage = ChildStage::Unborn;
            ws.lineage.Write().UpsertChild(existingUnborn);
        }
        MARAS_CHECK(!CanRegisterFertilityConception(ws.Snapshot(), mother, FertilityProvider::Fmr));
        MARAS_CHECK(!CanRegisterFertilityConception(ws.Snapshot(), mother, FertilityProvider::BeeingFemale));

        ws.lineage.Write().EraseChild(unbornConception);
        {
            ChildRecord newborn{};
            newborn.childId = infantNewborn;
            newborn.bioMother = mother;
            newborn.bioFather = bioFather1;
            newborn.name = "Newborn";
            newborn.stage = ChildStage::Infant;
            ws.lineage.Write().UpsertChild(newborn);
        }
        MARAS_CHECK(HasDuplicateFmrNewbornInfant(ws.lineage.Read(), mother));
        MARAS_CHECK(!CanRegisterFertilityConception(ws.Snapshot(), mother, FertilityProvider::Fmr));
        MARAS_CHECK(CanRegisterFertilityConception(ws.Snapshot(), mother, FertilityProvider::BeeingFemale));

        // 3. Affection & SkyrimNet partner routing
        {
            const auto t1 = ResolveFertilityAffectionTarget(ActorId::Player(), spouse, bioFather1);
            MARAS_CHECK_EQ(t1.targetActor, spouse);
            MARAS_CHECK(t1.isPlayerPregnant);

            const auto t2 = ResolveFertilityAffectionTarget(ActorId::Player(), ActorId{}, bioFather1);
            MARAS_CHECK_EQ(t2.targetActor, bioFather1);
            MARAS_CHECK(t2.isPlayerPregnant);

            const auto t3 = ResolveFertilityAffectionTarget(mother, ActorId::Player(), bioFather1);
            MARAS_CHECK_EQ(t3.targetActor, mother);
            MARAS_CHECK(!t3.isPlayerPregnant);

            const auto t4 = ResolveFertilityAffectionTarget(mother, ActorId{}, ActorId::Player());
            MARAS_CHECK_EQ(t4.targetActor, mother);
            MARAS_CHECK(!t4.isPlayerPregnant);

            const auto t5 = ResolveFertilityAffectionTarget(mother, spouse, ActorId::Player());
            MARAS_CHECK(t5.targetActor.IsNull());

            MARAS_CHECK_EQ(ResolveFertilityEventPartner(spouse, bioFather1), spouse);
            MARAS_CHECK_EQ(ResolveFertilityEventPartner(ActorId{}, bioFather1), bioFather1);
            MARAS_CHECK(ResolveFertilityEventPartner(ActorId{}, ActorId::UnknownFather()).IsNull());
        }

        // 4. Multi-fetus labor session dedup, Baby NTR correction, delivery batch progress & stillbirth flush
        {
            LineageTable lineage{};
            const ChildId unbornA{ 0xFF700020u };
            const ChildId unbornB{ 0xFF700021u };
            const ChildId bornTwinA{ 0xFF700022u };

            ChildRecord u1{};
            u1.childId = unbornA;
            u1.bioMother = mother;
            u1.bioFather = bioFather1;
            u1.stage = ChildStage::Unborn;
            lineage.UpsertChild(u1);

            ChildRecord u2{};
            u2.childId = unbornB;
            u2.bioMother = mother;
            u2.bioFather = bioFather2;
            u2.stage = ChildStage::Unborn;
            lineage.UpsertChild(u2);

            const auto begin1 = ApplyBeginLaborBatch(lineage, mother, 1, 10.0f);
            MARAS_CHECK(begin1.startedNewBatch);
            MARAS_CHECK_EQ(begin1.totalCount, 2);

            const auto begin2 = ApplyBeginLaborBatch(lineage, mother, 2, 10.2f);
            MARAS_CHECK(!begin2.startedNewBatch);
            MARAS_CHECK_EQ(begin2.totalCount, 2);

            // BioFather matching unbornB requires no NTR correction; unmatched bioFatherNtr selects lowest unborn ID
            MARAS_CHECK(ResolveBabyNtrCorrectionTarget(lineage, mother, bioFather2).IsNull());
            MARAS_CHECK_EQ(ResolveBabyNtrCorrectionTarget(lineage, mother, bioFatherNtr), unbornA);

            // Twin A delivered -> 1 unborn remains, batch not yet completed
            lineage.EraseChild(unbornA);
            ChildRecord i1{};
            i1.childId = bornTwinA;
            i1.bioMother = mother;
            i1.bioFather = bioFather1;
            i1.name = "TwinA";
            i1.stage = ChildStage::Infant;
            lineage.UpsertChild(i1);

            const auto step1 = ApplyRecordDeliveredChild(lineage, mother, bornTwinA, true);
            MARAS_CHECK(!step1.batchCompleted);
            MARAS_CHECK_EQ(step1.bornSoFar, 1);
            MARAS_CHECK_EQ(step1.laborTotal, 2);
            MARAS_CHECK_EQ(FindSyntheticInfantForSpawn(lineage, mother, "twina"), bornTwinA);

            // Second fetus lost to stillbirth -> last unborn removed -> popping batch yields TwinA and clears batch
            lineage.EraseChild(unbornB);
            MARAS_CHECK(lineage.GetUnbornOfMother(mother).empty());
            const auto popped = ApplyPopDeliveryBatch(lineage, mother);
            MARAS_REQUIRE(popped.has_value());
            MARAS_REQUIRE_EQ(popped->bornChildIds.size(), std::size_t{ 1 });
            MARAS_CHECK_EQ(popped->bornChildIds[0], bornTwinA);
            MARAS_CHECK(lineage.FindActiveDeliveryBatch(mother) == nullptr);
        }

        // 5. Spawn lineage plan (guardian precedence, bioFather co-spouse fallback, NPC guardian pair)
        {
            MockFormIdResolver resolver{};
            resolver.sexes[ActorId::Player()] = ActorSex::Male;
            resolver.sexes[spouse] = ActorSex::Female;
            resolver.sexes[mother] = ActorSex::Female;
            resolver.sexes[bioFather1] = ActorSex::Male;

            WorldState planWs{};
            (void)planWs.PromoteToMarried(ActorId::Player(), spouse, 5.0f, ActorId::Player(), resolver);
            (void)planWs.PromoteToMarried(mother, bioFather1, 6.0f, mother, resolver);

            // Case A: bioMother == spouse (married to player), no preset guardians -> player child with coSpouse = spouse
            const ChildId playerTwin{ 0xFF700030u };
            ChildRecord recA{};
            recA.childId = playerTwin;
            recA.bioMother = spouse;
            recA.bioFather = ActorId::Player();
            recA.stage = ChildStage::Child;
            planWs.lineage.Write().UpsertChild(recA);
            const auto planA = PlanSpawnedChildLineage(planWs.Snapshot(), playerTwin, spouse, ActorId::Player());
            MARAS_CHECK(planA.isPlayerChild);
            MARAS_CHECK_EQ(planA.coSpouse, spouse);

            // Case B: guardians already cleared/unset on unborn/infant with bioFather == spouse married to player -> coSpouse = spouse
            const auto planB = PlanSpawnedChildLineage(planWs.Snapshot(), ChildId{}, mother, spouse);
            MARAS_CHECK(planB.isPlayerChild);
            MARAS_CHECK_EQ(planB.coSpouse, spouse);

            // Case C: NPC married couple without preset guardians -> non-player child with guardianA = mother, guardianB = bioFather1
            const ChildId npcChild{ 0xFF700031u };
            ChildRecord recC{};
            recC.childId = npcChild;
            recC.bioMother = mother;
            recC.bioFather = bioFather1;
            recC.stage = ChildStage::Child;
            planWs.lineage.Write().UpsertChild(recC);
            const auto planC = PlanSpawnedChildLineage(planWs.Snapshot(), npcChild, mother, bioFather1);
            MARAS_CHECK(!planC.isPlayerChild);
            MARAS_CHECK_EQ(planC.npcGuardianA, mother);
            MARAS_CHECK_EQ(planC.npcGuardianB, bioFather1);
            MARAS_CHECK_EQ(planC.tenantHouseLookupActor, mother);

            // Case D: Preset guardians on synthetic record override bio-parent inference
            ChildRecord recD{};
            recD.childId = ChildId{ 0xFF700032u };
            (void)recD.guardians.Assign(bioFather1, bioFather2);
            recD.bioMother = spouse;
            recD.bioFather = ActorId::Player();
            planWs.lineage.Write().UpsertChild(recD);
            const auto planD = PlanSpawnedChildLineage(planWs.Snapshot(), recD.childId, ActorId{}, ActorId{});
            MARAS_CHECK(!planD.isPlayerChild);
            MARAS_CHECK_EQ(planD.npcGuardianA, bioFather1);
            MARAS_CHECK_EQ(planD.npcGuardianB, bioFather2);
        }

        // 6. Adult graduation source resolution
        {
            LineageTable lineage{};
            const ChildId synKid{ 0xFF700040u };
            const ActorId oldChildActor{ 0x00080010u };
            const ActorId newAdultActor{ 0x00080020u };

            ChildRecord synRec{};
            synRec.childId = synKid;
            synRec.bioMother = mother;
            synRec.bioFather = bioFather1;
            synRec.name = "Alesan";
            synRec.stage = ChildStage::Child;
            lineage.UpsertChild(synRec);

            // Matches synthetic child by mother+name and does not overwrite with adult ID
            const auto g1 = ResolveAdultGraduationSource(
                lineage, newAdultActor, ActorId{}, mother, bioFather2, "Alesan", false);
            MARAS_CHECK_EQ(g1.previousId, synKid);
            MARAS_CHECK_EQ(g1.bioMother, mother);
            MARAS_CHECK_EQ(g1.bioFather, bioFather1);
            MARAS_CHECK(!g1.alreadyAdultSameActor);

            // Unmatched with allowFallbackToAdultId=false stays empty; true falls back to adultActor
            const auto gNoFallback = ResolveAdultGraduationSource(
                lineage, newAdultActor, ActorId{}, mother, bioFather2, "Unknown", false);
            MARAS_CHECK(gNoFallback.previousId.IsNull());

            const auto gFallback = ResolveAdultGraduationSource(
                lineage, newAdultActor, ActorId{}, mother, bioFather2, "Unknown", true);
            MARAS_CHECK_EQ(gFallback.previousId, ChildId{ newAdultActor.raw() });
            MARAS_CHECK(!gFallback.alreadyAdultSameActor);

            // Already-graduated same adult actor sets alreadyAdultSameActor
            ChildRecord adultRec{};
            adultRec.childId = ChildId{ newAdultActor.raw() };
            adultRec.stage = ChildStage::Adult;
            lineage.UpsertChild(adultRec);
            const auto gDup = ResolveAdultGraduationSource(
                lineage, newAdultActor, oldChildActor, mother, ActorId{}, "Alesan", true);
            MARAS_CHECK_EQ(gDup.previousId, ChildId{ newAdultActor.raw() });
            MARAS_CHECK(gDup.alreadyAdultSameActor);
        }
    }

    MARAS_TEST(DomainLineage, FertilityBatchWindowSpawnNullMotherAndPaternityDirectiveEdgeCases) {
        const ActorId mother{ 0x00029001u };
        const ActorId npcFather{ 0x00029002u };
        const ActorId datingPartner{ 0x00029003u };

        // 1. Aborted labor >= 0.5f days starts new batch, empty batch pop returns nullopt
        {
            LineageTable lineage{};
            const auto first = ApplyBeginLaborBatch(lineage, mother, 2, 10.0f);
            MARAS_CHECK(first.startedNewBatch);
            MARAS_CHECK_EQ(first.totalCount, 2);

            const auto sameWindow = ApplyBeginLaborBatch(lineage, mother, 1, 10.3f);
            MARAS_CHECK(!sameWindow.startedNewBatch);

            // Empty bornChildIds yields nullopt when popped
            MARAS_CHECK(!ApplyPopDeliveryBatch(lineage, mother).has_value());
            MARAS_CHECK(lineage.FindActiveDeliveryBatch(mother) == nullptr);

            const auto newAfterExpiry = ApplyBeginLaborBatch(lineage, mother, 3, 10.5f);
            MARAS_CHECK(newAfterExpiry.startedNewBatch);
            MARAS_CHECK_EQ(newAfterExpiry.totalCount, 3);
        }

        // 2. PlanSpawnedChildLineage: null mother + unmarried mother Child vs Adult marriage gate
        {
            WorldState ws{};
            DefaultActorMetadataProvider meta{};
            (void)ws.TransitionRelationship(
                mother, datingPartner, RelationshipStatus::Dating, 1.0f, mother, meta);

            const auto nullMotherPlan = PlanSpawnedChildLineage(
                ws.Snapshot(), ChildId{}, ActorId{}, npcFather, ChildStage::Child);
            MARAS_CHECK(!nullMotherPlan.isPlayerChild);
            MARAS_CHECK_EQ(nullMotherPlan.npcGuardianA, npcFather);
            MARAS_CHECK(nullMotherPlan.npcGuardianB.IsNull());
            MARAS_CHECK_EQ(nullMotherPlan.tenantHouseLookupActor, npcFather);

            const auto datingChildPlan = PlanSpawnedChildLineage(
                ws.Snapshot(), ChildId{}, mother, npcFather, ChildStage::Child);
            MARAS_CHECK_EQ(datingChildPlan.npcGuardianA, mother);
            MARAS_CHECK(datingChildPlan.npcGuardianB.IsNull());

            const auto datingAdultPlan = PlanSpawnedChildLineage(
                ws.Snapshot(), ChildId{}, mother, npcFather, ChildStage::Adult);
            MARAS_CHECK_EQ(datingAdultPlan.npcGuardianA, mother);
            MARAS_CHECK_EQ(datingAdultPlan.npcGuardianB, datingPartner);
        }

        // 3. PaternityActionRules::ParsePaternityRevealDirective role keywords & pregnancy_only guard
        {
            for (const char* kw : { "bio", "biological", "presumed", "assumed", "partner", "both" }) {
                const auto dir = ParsePaternityRevealDirective(kw, "all", "full");
                MARAS_CHECK(dir.fatherLookupQuery.empty());
            }
            const auto npcDir = ParsePaternityRevealDirective("  Brynjolf  ", "all", "full");
            MARAS_CHECK_EQ(npcDir.fatherLookupQuery, std::string("Brynjolf"));
            MARAS_CHECK(npcDir.resolveAllMatches);

            const auto pregOnlyDir = ParsePaternityRevealDirective("partner", "all", "pregnancy_only");
            MARAS_CHECK(pregOnlyDir.isPregnancyOnly);
            MARAS_CHECK(!pregOnlyDir.resolveAllMatches);
        }
    }

    MARAS_TEST(DomainLineage, GuardiansPairAndMarriedPlayerSingleParentGuard) {
        const ActorId spouseA{ 0x00029001u };
        const ActorId spouseB{ 0x00029002u };
        const HouseId breezehome{ 0x00029101u };
        const ChildId cid{ 0x00029201u };

        WorldState ws{};
        DefaultActorMetadataProvider meta{};
        ws.settings.Write().enablePlayerPolygamy = true;
        ws.household.Write().RegisterHouse(breezehome, RefId{ 0x00029111u }, true);
        (void)ws.PromoteToMarried(ActorId::Player(), spouseA, 5.0f, ActorId::Player(), meta);
        (void)ws.PromoteToMarried(ActorId::Player(), spouseB, 8.0f, ActorId::Player(), meta);
        ws.household.Write().AssignTenant(spouseB.raw(), breezehome, true, false);

        ChildRecord rec{};
        rec.childId = cid;
        rec.stage = ChildStage::Child;
        rec.guardians.Assign(ActorId::Player(), spouseA);
        ws.lineage.Write().UpsertChild(rec);

        // Removing spouseA when spouseB is also married reassigns co-guardian to spouseB & inherits house
        const auto remA = ApplySetChildGuardian(ws, cid, spouseA, false, meta);
        MARAS_CHECK(remA.changed);
        MARAS_CHECK(ws.lineage.Read().FindChild(cid)->guardians.HasSameSet(ActorId::Player(), spouseB));
        MARAS_CHECK_EQ(ws.household.Read().GetTenantHouse(cid.raw()), breezehome);

        // Divorcing spouseA leaves spouseB as sole remaining living spouse -> cannot clear spouseB into sole Player
        (void)ws.PromoteToDivorced(ActorId::Player(), spouseA, 12.0f, ActorId::Player(), meta);
        const auto blockedClear = ApplySetChildGuardian(ws, cid, spouseB, false, meta);
        MARAS_CHECK(!blockedClear.changed);
        MARAS_CHECK(ws.lineage.Read().FindChild(cid)->guardians.HasSameSet(ActorId::Player(), spouseB));

        // Atomic pair setter passing (Player, 0) while married auto-fills surviving Lead Spouse (spouseB)
        const auto pairSet = ApplySetChildGuardiansPair(ws, cid, ActorId::Player(), ActorId{}, meta);
        MARAS_CHECK(!pairSet.changed);
        MARAS_CHECK(ws.lineage.Read().FindChild(cid)->guardians.HasSameSet(ActorId::Player(), spouseB));

        // Removing Player themselves still transitions cleanly to sole NPC guardian (spouseB)
        const auto remPlayer = ApplySetChildGuardian(ws, cid, ActorId::Player(), false, meta);
        MARAS_CHECK(remPlayer.changed);
        MARAS_CHECK(ws.lineage.Read().FindChild(cid)->guardians.IsSoleGuardian(spouseB));
        MARAS_CHECK(ws.household.Read().GetTenantHouse(cid.raw()).IsNull());
    }

    MARAS_TEST(DomainLineage, ChildProfileGuidanceTimeCompressionAndExPartnerIsolation) {
        // 1. Stage 2 Child raised by Serana & Bjorn (no presumed father):
        //    Enforces gameplay time-compression, scopes Involved Parties strictly to Serana and Bjorn,
        //    excludes uninvolved ex-partners, and omits Presumed Father rules.
        {
            ChildProfileGuidanceInput input;
            input.stage = ChildStage::Child;
            input.childName = "Alfhild";
            input.raceName = "Nord";
            input.isFemale = true;
            input.isBiologicalChild = true;
            input.motherName = "Serana";
            input.motherRace = "Nord";
            input.motherIsGuardian = true;
            input.bioFatherName = "Bjorn";
            input.bioFatherRace = "Nord";
            input.bioFatherIsGuardian = true;
            input.guardianAName = "Serana";
            input.guardianBName = "Bjorn";
            input.homeLocationName = "Proudspire Manor";

            const std::string guidance = BuildChildProfileGenerationGuidance(input);
            MARAS_CHECK(guidance.find("## Narrative Time & Gameplay Time-Compression Rules (CRITICAL)") != std::string::npos);
            MARAS_CHECK(guidance.find("gameplay time-scale abstractions") != std::string::npos);
            MARAS_CHECK(guidance.find("grew up rapidly in a single day") != std::string::npos);
            MARAS_CHECK(guidance.find("magical or supernatural growth anomaly") != std::string::npos);
            MARAS_CHECK(guidance.find("lacks memories of infancy") != std::string::npos);

            MARAS_CHECK(guidance.find("## Scope of Involved Parties & Exclusion of Uninvolved Ex-Partners (CRITICAL)") != std::string::npos);
            MARAS_CHECK(guidance.find("Serana and Bjorn") != std::string::npos);
            MARAS_CHECK(guidance.find("Exclude Uninvolved Ex-Partners") != std::string::npos);
            MARAS_CHECK(guidance.find("stepfather, stepmother, or guardian") != std::string::npos);
            MARAS_CHECK(guidance.find("Stale Parent Bio Warning") != std::string::npos);
            MARAS_CHECK(guidance.find("post-birth household interactions") != std::string::npos);

            MARAS_CHECK(guidance.find("**Presumed Father (Mother's Partner)**") == std::string::npos);
            MARAS_CHECK(guidance.find("Upbringing Impact**:") == std::string::npos);
            MARAS_CHECK(guidance.find("Paternity Secret & Knowledge Permutation Rules") == std::string::npos);
        }

        // 2. Active paternity secret permutations & role labels when presumed father IS involved
        {
            const std::string bioRoleUnawareBoth =
                ComputeBioFatherRoleLabel(false, true, false, false, false);
            const std::string bioRoleBioKnows =
                ComputeBioFatherRoleLabel(false, true, false, false, true);
            const std::string bioRolePartnerKnows =
                ComputeBioFatherRoleLabel(false, true, false, true, false);
            const std::string bioRoleBothKnowGuard =
                ComputeBioFatherRoleLabel(true, true, false, true, true);
            const std::string bioRoleSingleSecret =
                ComputeBioFatherRoleLabel(false, false, true, true, false);

            MARAS_CHECK(bioRoleUnawareBoth.find("Unaware of Paternity; Presumed Father Also Unaware") != std::string::npos);
            MARAS_CHECK(bioRoleBioKnows.find("Secretly Knows Truth; Presumed Father Unaware") != std::string::npos);
            MARAS_CHECK(bioRolePartnerKnows.find("Unaware of Paternity; Presumed Father Knows") != std::string::npos);
            MARAS_CHECK(bioRoleBothKnowGuard.find("Household Guardian (Paternity Known to Both Fathers)") != std::string::npos);
            MARAS_CHECK(bioRoleSingleSecret.find("Paternity Secret — Unaware of Paternity") != std::string::npos);

            const std::string presRoleUnaware =
                ComputePresumedFatherRoleLabel(true, false, false);
            const std::string presRoleBioKnows =
                ComputePresumedFatherRoleLabel(true, false, true);
            const std::string presRolePartnerKnowsNonGuard =
                ComputePresumedFatherRoleLabel(false, true, false);
            const std::string presRoleBothKnowGuard =
                ComputePresumedFatherRoleLabel(true, true, true);

            MARAS_CHECK(presRoleUnaware.find("Believes Child Is Biologically His; Bio Father Also Unaware") != std::string::npos);
            MARAS_CHECK(presRoleBioKnows.find("Believes Child Is Biologically His; Bio Father Secretly Knows") != std::string::npos);
            MARAS_CHECK(presRolePartnerKnowsNonGuard.find("Non-Custodial; Bio Father Unaware") != std::string::npos);
            MARAS_CHECK(presRoleBothKnowGuard.find("Step-Father Figure (Both Fathers Know True Paternity)") != std::string::npos);

            ChildProfileGuidanceInput secInput;
            secInput.stage = ChildStage::Child;
            secInput.childName = "Bryn";
            secInput.isFemale = false;
            secInput.isBiologicalChild = true;
            secInput.motherName = "Ysolda";
            secInput.motherIsGuardian = true;
            secInput.bioFatherName = "Mikael";
            secInput.presumedFatherName = "Nazeem";
            secInput.presumedFatherIsGuardian = true;
            secInput.motherPresumedRelStatus = "Married";
            secInput.guardianAName = "Ysolda";
            secInput.guardianBName = "Nazeem";
            secInput.hasPresumedFather = true;
            secInput.hasPaternitySecret = true;

            // Permutation 1: Neither knows
            secInput.partnerKnowsPaternity = false;
            secInput.bioFatherKnowsPaternity = false;
            const std::string p1 = BuildChildProfileGenerationGuidance(secInput);
            MARAS_CHECK(p1.find("**Presumed Father (Mother's Partner)**: Nazeem") != std::string::npos);
            MARAS_CHECK(p1.find("Ysolda, Mikael, and Nazeem") != std::string::npos);
            MARAS_CHECK(p1.find("NEITHER Presumed Father (Nazeem) NOR Biological Father (Mikael) Knows") != std::string::npos);

            // Permutation 2: Only bio father knows
            secInput.partnerKnowsPaternity = false;
            secInput.bioFatherKnowsPaternity = true;
            const std::string p2 = BuildChildProfileGenerationGuidance(secInput);
            MARAS_CHECK(p2.find("ONLY Biological Father (Mikael) Knows; Presumed Father (Nazeem) Does NOT Know") != std::string::npos);

            // Permutation 3: Only presumed father knows
            secInput.partnerKnowsPaternity = true;
            secInput.bioFatherKnowsPaternity = false;
            const std::string p3 = BuildChildProfileGenerationGuidance(secInput);
            MARAS_CHECK(p3.find("ONLY Presumed Father (Nazeem) Knows; Biological Father (Mikael) Does NOT Know") != std::string::npos);

            // Permutation 4: Both know
            secInput.partnerKnowsPaternity = true;
            secInput.bioFatherKnowsPaternity = true;
            const std::string p4 = BuildChildProfileGenerationGuidance(secInput);
            MARAS_CHECK(p4.find("BOTH Presumed Father (Nazeem) AND Biological Father (Mikael) Know") != std::string::npos);
        }

        // 3. Stage 4 Adult with Beastblood & pack training: multi-year framing + adult lycanthropy guidance
        {
            ChildProfileGuidanceInput adultInput;
            adultInput.stage = ChildStage::Adult;
            adultInput.childName = "Skorri";
            adultInput.isFemale = false;
            adultInput.isBiologicalChild = true;
            adultInput.hasBeastblood = true;
            adultInput.trainedInWerewolfPack = true;
            adultInput.trainingLocation = "Glenmoril Cove";
            adultInput.trainingClassName = "Pack Hunter";
            adultInput.trainingDescription = "Honed predatory instincts with the pack.";
            adultInput.motherName = "Aela";
            adultInput.motherIsGuardian = true;
            adultInput.bioFatherName = "Dragonborn";
            adultInput.bioFatherIsGuardian = true;
            adultInput.guardianAName = "Aela";
            adultInput.guardianBName = "Dragonborn";

            const std::string guidance = BuildChildProfileGenerationGuidance(adultInput);
            MARAS_CHECK(guidance.find("GROWN YOUNG ADULT son") != std::string::npos);
            MARAS_CHECK(guidance.find("a full childhood followed by years of adolescent training into young adulthood") != std::string::npos);
            MARAS_CHECK(guidance.find("**Completed Adolescent Training**: Pack Hunter training at Glenmoril Cove") != std::string::npos);
            MARAS_CHECK(guidance.find("**LYCANTHROPY / HIRCINE'S BEASTBLOOD**") != std::string::npos);
            MARAS_CHECK(guidance.find("honed through pack training at Glenmoril Cove") != std::string::npos);
        }

        // 4. ComputeChildRecentEventsMaxAgeSeconds boundaries & sentinels
        {
            // Biological child: 1.0 day + 120s buffer = 86520s
            MARAS_CHECK_EQ(
                ComputeChildRecentEventsMaxAgeSeconds(true, false, 10.5f, 10, 11.5f),
                std::int64_t{ 86520 });

            // Adopted child without birthTimestamp: uses registeredTimestampDays + 120s buffer
            MARAS_CHECK_EQ(
                ComputeChildRecentEventsMaxAgeSeconds(false, true, 0.0f, 10, 12.0f),
                std::int64_t{ 172920 });

            // Unset timestamps -> 0 sentinel
            MARAS_CHECK_EQ(
                ComputeChildRecentEventsMaxAgeSeconds(true, false, 0.0f, 0, 20.0f),
                std::int64_t{ 0 });
            MARAS_CHECK_EQ(
                ComputeChildRecentEventsMaxAgeSeconds(false, true, 0.0f, 0, 20.0f),
                std::int64_t{ 0 });

            // Clock earlier than birth/registration -> 0 sentinel
            MARAS_CHECK_EQ(
                ComputeChildRecentEventsMaxAgeSeconds(true, false, 15.0f, 15, 14.0f),
                std::int64_t{ 0 });
        }

        // 5. Inherited childhood bio evolution guidance for Stage 4 Adult
        {
            ChildProfileGuidanceInput evolvedInput;
            evolvedInput.stage = ChildStage::Adult;
            evolvedInput.childName = "Alfhild";
            evolvedInput.isFemale = true;
            evolvedInput.isBiologicalChild = true;
            evolvedInput.hasInheritedChildhoodIdentity = true;
            evolvedInput.trainingLocation = "Jorrvaskr";
            evolvedInput.trainingClassName = "Shield-Brother Vanguard";
            evolvedInput.trainingContext =
                "to spar with the Companions at Jorrvaskr in Whiterun, training in heavy armor and sword-and-shield combat";
            evolvedInput.trainingDescription = "DETACHED_UI_CARD_DESCRIPTION_SHOULD_NOT_APPEAR";

            const std::string guidance = BuildChildProfileGenerationGuidance(evolvedInput);
            MARAS_CHECK(guidance.find("## Inherited Childhood Profile Evolution (CRITICAL)") != std::string::npos);
            MARAS_CHECK(guidance.find("Current Dynamic Bio") != std::string::npos);
            MARAS_CHECK(guidance.find("from a young child into a grown young adult") != std::string::npos);
            MARAS_CHECK(guidance.find("sent away during adolescence to spar with the Companions at Jorrvaskr in Whiterun") != std::string::npos);
            MARAS_CHECK(guidance.find("DETACHED_UI_CARD_DESCRIPTION_SHOULD_NOT_APPEAR") == std::string::npos);
        }

        // 6. FormatTrainingDeparturePhrase variations & fallbacks
        {
            MARAS_CHECK_EQ(
                FormatTrainingDeparturePhrase(
                    "To study elemental Destruction magic at the College of Winterhold.",
                    "College of Winterhold"),
                std::string("to study elemental Destruction magic at the College of Winterhold"));
            MARAS_CHECK_EQ(
                FormatTrainingDeparturePhrase("With the Morag Tong in Balmora", "Balmora"),
                std::string("for training with the Morag Tong in Balmora"));
            MARAS_CHECK_EQ(
                FormatTrainingDeparturePhrase("apprenticing in restoration", "Temple of Kynareth"),
                std::string("for training at Temple of Kynareth (apprenticing in restoration)"));
            MARAS_CHECK_EQ(
                FormatTrainingDeparturePhrase("", "The Bards College"),
                std::string("for training at The Bards College"));
            MARAS_CHECK_EQ(
                FormatTrainingDeparturePhrase("", ""),
                std::string("for training"));
        }
    }

    MARAS_TEST(DomainLineage, ChildStageSeedMemoryRespectsPaternitySecretsAndStage) {
        // 1. Stage 2 biological child with normal parents
        {
            ChildProfileGuidanceInput in;
            in.stage = ChildStage::Child;
            in.childName = "Alfhild";
            in.isBiologicalChild = true;
            in.isAdopted = false;
            in.motherName = "Serana";
            in.motherIsGuardian = true;
            in.bioFatherName = "Bjorn";
            in.bioFatherIsGuardian = true;
            in.guardianAName = "Serana";
            in.guardianBName = "Bjorn";
            in.homeLocationName = "Proudspire Manor";
            in.siblingNames = { "Sven" };

            const ChildSeedMemorySpec mem = BuildChildStageSeedMemory(in);
            MARAS_REQUIRE(mem.shouldCreate);
            MARAS_CHECK_EQ(mem.memoryType, std::string("RELATIONSHIP"));
            MARAS_CHECK_EQ(mem.location, std::string("Proudspire Manor"));
            MARAS_CHECK(mem.content.find("Serana and Bjorn") != std::string::npos);
            MARAS_CHECK(mem.content.find("Sven") != std::string::npos);
            MARAS_CHECK_EQ(mem.tags.size(), std::size_t{ 3 });
        }

        // 2. Stage 2 biological child: single-mother secret from bio father -> NEVER leaks bioFatherName
        {
            ChildProfileGuidanceInput in;
            in.stage = ChildStage::Child;
            in.childName = "Runa";
            in.isBiologicalChild = true;
            in.isAdopted = false;
            in.motherName = "Lydia";
            in.motherIsGuardian = true;
            in.bioFatherName = "Farkas";
            in.bioFatherIsGuardian = false;
            in.guardianAName = "Lydia";
            in.homeLocationName = "Breezehome";
            in.isSingleMotherSecretFromBioFather = true;
            in.bioFatherKnowsPaternity = false;

            const ChildSeedMemorySpec mem = BuildChildStageSeedMemory(in);
            MARAS_REQUIRE(mem.shouldCreate);
            MARAS_CHECK(mem.content.find("Lydia") != std::string::npos);
            MARAS_CHECK(mem.content.find("Farkas") == std::string::npos);
        }

        // 3. Stage 2 biological child: married mother with undiscovered paternity secret -> names presumedFather, NEVER leaks bioFather
        {
            ChildProfileGuidanceInput in;
            in.stage = ChildStage::Child;
            in.childName = "Bryn";
            in.isBiologicalChild = true;
            in.isAdopted = false;
            in.motherName = "Ysolda";
            in.motherIsGuardian = true;
            in.bioFatherName = "Mikael";
            in.presumedFatherName = "Nazeem";
            in.presumedFatherIsGuardian = true;
            in.guardianAName = "Ysolda";
            in.guardianBName = "Nazeem";
            in.hasPresumedFather = true;
            in.hasPaternitySecret = true;
            in.partnerKnowsPaternity = false;
            in.bioFatherKnowsPaternity = false;
            in.homeLocationName = "Whiterun";

            const ChildSeedMemorySpec mem = BuildChildStageSeedMemory(in);
            MARAS_REQUIRE(mem.shouldCreate);
            MARAS_CHECK(mem.content.find("Ysolda") != std::string::npos);
            MARAS_CHECK(mem.content.find("Nazeem") != std::string::npos);
            MARAS_CHECK(mem.content.find("Mikael") == std::string::npos);
        }

        // 4. Stage 2 adopted child -> skipped (covered by adopted custody event)
        {
            ChildProfileGuidanceInput in;
            in.stage = ChildStage::Child;
            in.isAdopted = true;
            in.isBiologicalChild = false;
            MARAS_CHECK(!BuildChildStageSeedMemory(in).shouldCreate);
        }

        // 5. Stage 4 Adult child: trained vs untrained
        {
            ChildProfileGuidanceInput trained;
            trained.stage = ChildStage::Adult;
            trained.trainingClassName = "Arcane Evoker";
            trained.trainingLocation = "College of Winterhold";
            trained.homeLocationName = "Proudspire Manor";
            const ChildSeedMemorySpec mem = BuildChildStageSeedMemory(trained);
            MARAS_REQUIRE(mem.shouldCreate);
            MARAS_CHECK_EQ(mem.memoryType, std::string("SKILL"));
            MARAS_CHECK_EQ(mem.emotion, std::string("proud"));
            MARAS_CHECK_EQ(mem.location, std::string("College of Winterhold"));
            MARAS_CHECK(mem.content.find("Arcane Evoker") != std::string::npos);
            MARAS_CHECK(mem.content.find("College of Winterhold") != std::string::npos);
            MARAS_CHECK(mem.content.find("Proudspire Manor") != std::string::npos);

            ChildProfileGuidanceInput trainedWithContext = trained;
            trainedWithContext.trainingContext =
                "to study elemental Destruction magic and protective wards as an apprentice mage at the College of Winterhold";
            const ChildSeedMemorySpec ctxMem = BuildChildStageSeedMemory(trainedWithContext);
            MARAS_REQUIRE(ctxMem.shouldCreate);
            MARAS_CHECK(ctxMem.content.find("During my youth, I was sent away from home to study elemental Destruction magic") != std::string::npos);
            MARAS_CHECK(ctxMem.content.find("Arcane Evoker training at College of Winterhold") != std::string::npos);

            ChildProfileGuidanceInput untrained;
            untrained.stage = ChildStage::Adult;
            MARAS_CHECK(!BuildChildStageSeedMemory(untrained).shouldCreate);
        }
    }

    MARAS_TEST(DomainLineage, ApplyRemoveChildReturnsErasedFactionSnapshotForEngineRestore) {
        WorldState ws{};
        const ChildId braithId{ 0x0001A66Bu };
        const ActorId ysoldaId{ 0x0001A69Au };

        ChildRegistrationInput reg{};
        reg.childId = braithId;
        reg.guardianA = ActorId::Player();
        reg.guardianB = ysoldaId;
        reg.name = "Braith";
        reg.isAdopted = true;
        const auto regOut = ApplyRegisterChild(ws, reg);
        MARAS_REQUIRE(regOut.changed);

        ChildFactionSnapshotRecord snap{};
        snap.crimeFactionId = FormRawId{ 0x000267EAu };
        snap.factions = {
            FactionRankSnapshotEntry{ FormRawId{ 0x00028172u }, 0 },
            FactionRankSnapshotEntry{ FormRawId{ 0x00051596u }, 0 },
            FactionRankSnapshotEntry{ FormRawId{ 0x0002C6C8u }, 1 },
        };
        ws.household.Write().UpsertChildFactionSnapshot(braithId, snap);
        MARAS_REQUIRE(ws.household.Read().AllChildFactionSnapshots().contains(braithId));

        const auto remOut = ApplyRemoveChild(ws, braithId);
        MARAS_REQUIRE(remOut.changed);
        MARAS_CHECK(!ws.lineage.Read().FindChild(braithId));
        MARAS_CHECK(!ws.household.Read().AllChildFactionSnapshots().contains(braithId));

        MARAS_REQUIRE(remOut.removedFactionSnapshot.has_value());
        MARAS_CHECK_EQ(remOut.removedFactionSnapshot->crimeFactionId.raw(), 0x000267EAu);
        MARAS_REQUIRE_EQ(remOut.removedFactionSnapshot->factions.size(), std::size_t{ 3 });
        MARAS_CHECK_EQ(remOut.removedFactionSnapshot->factions[0].factionId.raw(), 0x00028172u);
        MARAS_CHECK_EQ(remOut.removedFactionSnapshot->factions[2].rank, std::int8_t{ 1 });
    }

    MARAS_TEST(DomainLineage, ClassifyBlockedFertilityMcmClickCoversFmrAndBfActionsOnly) {
        using Domain::Lineage::BlockedFertilityMcmAction;
        using Domain::Lineage::ClassifyBlockedFertilityMcmClick;
        using Domain::Lineage::FertilityProvider;

        // 1. Fertility Mode Reloaded (_JSW_BB_ConfigQuestScript) child spawn/train/orphanage/summon actions
        {
            const auto adopt = ClassifyBlockedFertilityMcmClick("_JSW_BB_ConfigQuestScript", "EXECUTE_ADOPTION");
            MARAS_REQUIRE(adopt.has_value());
            MARAS_CHECK_EQ(adopt->provider, FertilityProvider::Fmr);
            MARAS_CHECK_EQ(adopt->action, BlockedFertilityMcmAction::SpawnYoungChild);

            const auto legacySpawn = ClassifyBlockedFertilityMcmClick("_JSW_BB_ConfigQuestScript", "SPAWN_CHILD_PLAYER_MALE");
            const auto legacyAdopt = ClassifyBlockedFertilityMcmClick("_JSW_BB_ConfigQuestScript", "ADOPT_CHILD_PLAYER");
            const auto legacyDespawn = ClassifyBlockedFertilityMcmClick("_JSW_BB_ConfigQuestScript", "DESPAWN_CHILD_PLAYER");
            MARAS_REQUIRE(legacySpawn.has_value());
            MARAS_REQUIRE(legacyAdopt.has_value());
            MARAS_REQUIRE(legacyDespawn.has_value());
            MARAS_CHECK_EQ(legacySpawn->action, BlockedFertilityMcmAction::SpawnYoungChild);
            MARAS_CHECK_EQ(legacyAdopt->action, BlockedFertilityMcmAction::SpawnYoungChild);
            MARAS_CHECK_EQ(legacyDespawn->action, BlockedFertilityMcmAction::SendToOrphanage);

            const auto train = ClassifyBlockedFertilityMcmClick("_jsw_bb_configquestscript", "send_for_training");
            MARAS_REQUIRE(train.has_value());
            MARAS_CHECK_EQ(train->provider, FertilityProvider::Fmr);
            MARAS_CHECK_EQ(train->action, BlockedFertilityMcmAction::SendToTraining);

            const auto honorhall = ClassifyBlockedFertilityMcmClick("_JSW_BB_ConfigQuestScript", "SEND_TO_HONORHALL");
            MARAS_REQUIRE(honorhall.has_value());
            MARAS_CHECK_EQ(honorhall->action, BlockedFertilityMcmAction::SendToOrphanage);

            const auto summonOne = ClassifyBlockedFertilityMcmClick("_JSW_BB_ConfigQuestScript", "SUMMON_SELECTED_UNSUMMONED");
            const auto summonAll = ClassifyBlockedFertilityMcmClick("_JSW_BB_ConfigQuestScript", "SUMMON_ALL_UNSUMMONED");
            MARAS_REQUIRE(summonOne.has_value());
            MARAS_REQUIRE(summonAll.has_value());
            MARAS_CHECK_EQ(summonOne->action, BlockedFertilityMcmAction::SpawnAdultChild);
            MARAS_CHECK_EQ(summonAll->action, BlockedFertilityMcmAction::SpawnAdultChild);

            const auto dismissOne = ClassifyBlockedFertilityMcmClick("_JSW_BB_ConfigQuestScript", "DISMISS_SELECTED_SUMMONED");
            const auto dismissAll = ClassifyBlockedFertilityMcmClick("_JSW_BB_ConfigQuestScript", "DISMISS_ALL_SUMMONED");
            MARAS_REQUIRE(dismissOne.has_value());
            MARAS_REQUIRE(dismissAll.has_value());
            MARAS_CHECK_EQ(dismissOne->action, BlockedFertilityMcmAction::DismissAdultChild);
            MARAS_CHECK_EQ(dismissAll->action, BlockedFertilityMcmAction::DismissAdultChild);

            // Non-blocked FMR settings, dropdowns, and pregnancy controls pass through untouched
            MARAS_CHECK(!ClassifyBlockedFertilityMcmClick("_JSW_BB_ConfigQuestScript", "ENABLED_TOGGLE").has_value());
            MARAS_CHECK(!ClassifyBlockedFertilityMcmClick("_JSW_BB_ConfigQuestScript", "SELECT_SMALL_CHILD").has_value());
            MARAS_CHECK(!ClassifyBlockedFertilityMcmClick("_JSW_BB_ConfigQuestScript", "SELECT_TRAINING_LOCATION").has_value());
            MARAS_CHECK(!ClassifyBlockedFertilityMcmClick("_JSW_BB_ConfigQuestScript", "PLAYER_GROWTH").has_value());
        }

        // 2. Beeing Female NG (FWSystemConfig) manual grow/hatch actions
        {
            const auto growSel = ClassifyBlockedFertilityMcmClick("FWSystemConfig", "TextGrowSelected");
            const auto growAll = ClassifyBlockedFertilityMcmClick("fwsystemconfig", "textgrowupchildren");
            MARAS_REQUIRE(growSel.has_value());
            MARAS_REQUIRE(growAll.has_value());
            MARAS_CHECK_EQ(growSel->provider, FertilityProvider::BeeingFemale);
            MARAS_CHECK_EQ(growSel->action, BlockedFertilityMcmAction::GrowOrHatchChild);
            MARAS_CHECK_EQ(growAll->provider, FertilityProvider::BeeingFemale);
            MARAS_CHECK_EQ(growAll->action, BlockedFertilityMcmAction::GrowOrHatchChild);

            MARAS_CHECK(!ClassifyBlockedFertilityMcmClick("FWSystemConfig", "ToggleBabyMayCry").has_value());
            MARAS_CHECK(!ClassifyBlockedFertilityMcmClick("FWSystemConfig", "RemoveDeceasedChildren").has_value());
        }

        // 3. Unrelated MCM scripts and empty inputs never match
        MARAS_CHECK(!ClassifyBlockedFertilityMcmClick("SKI_ConfigBase", "EXECUTE_ADOPTION").has_value());
        MARAS_CHECK(!ClassifyBlockedFertilityMcmClick("TTM_MCM", "SEND_FOR_TRAINING").has_value());
        MARAS_CHECK(!ClassifyBlockedFertilityMcmClick("", "EXECUTE_ADOPTION").has_value());
        MARAS_CHECK(!ClassifyBlockedFertilityMcmClick("_JSW_BB_ConfigQuestScript", "").has_value());
    }

    MARAS_TEST(DomainLineage, FertilityChildNamingPromptAndNameResolution) {
        using Domain::Lineage::ClassifyFertilityChildNamingPrompt;
        using Domain::Lineage::ResolveSubmittedChildName;

        const auto sonPrompt = ClassifyFertilityChildNamingPrompt("Name your son");
        MARAS_CHECK(sonPrompt.isChildNamingPrompt);
        MARAS_CHECK(!sonPrompt.isFemale);

        const auto daughterPrompt = ClassifyFertilityChildNamingPrompt("Name your daughter");
        MARAS_CHECK(daughterPrompt.isChildNamingPrompt);
        MARAS_CHECK(daughterPrompt.isFemale);

        const auto unrelatedPrompt = ClassifyFertilityChildNamingPrompt("Enter preset name");
        MARAS_CHECK(!unrelatedPrompt.isChildNamingPrompt);

        const std::vector<std::string> existing{ "Sven", "Freya", "Ragnar II" };

        // Custom typed name trimmed & preserved (including multi-byte UTF-8 Cyrillic)
        MARAS_CHECK_EQ(
            ResolveSubmittedChildName("confirm", "  Оксана \n ", "Freya", existing, "Astrid"),
            std::string("Оксана"));

        // Duplicate name deduplicated cleanly so FMR PlayerChildName check never loops
        MARAS_CHECK_EQ(
            ResolveSubmittedChildName("confirm", "sven", "Hakon", existing, "Torvar"),
            std::string("sven II"));

        // Empty / 'Cancel' input falls back to suggested or random fallback
        MARAS_CHECK_EQ(
            ResolveSubmittedChildName("confirm", "   ", "Hakon", existing, "Torvar"),
            std::string("Hakon"));
        MARAS_CHECK_EQ(
            ResolveSubmittedChildName("confirm", "Cancel", "Torvar", existing, "Bjorn"),
            std::string("Torvar"));

        // Random button prefers randomFallback
        MARAS_CHECK_EQ(
            ResolveSubmittedChildName("random_name", "CustomTyped", "Suggested", existing, "Bjorn"),
            std::string("Bjorn"));
    }

    MARAS_TEST(DomainLineage, UnknownFatherAndBeastbloodReevaluation) {
        StubLineageMeta meta{};
        DeterministicRng rng{ 42u };
        const ActorId mother{ 0x00027001u }, werewolfHusband{ 0x00027002u };
        const ActorId mortalBioFather{ 0x00027003u }, werewolfBioMother{ 0x00027004u };
        meta.names = { { mother, "Serana" }, { werewolfHusband, "Farkas" }, { mortalBioFather, "Bjorn" }, { werewolfBioMother, "Aela" } };
        auto makeMarriedWs = [&]() {
            WorldState ws{};
            (void)ws.TransitionRelationship(mother, werewolfHusband, RelationshipStatus::Married, 1.0f, mother, meta);
            return ws;
        };
        auto regUnknown = [&](WorldState& ws) {
            return ApplyRegisterUnbornChild(ws, { .bioMother = mother, .conceptionTimestamp = 3.0f }, meta);
        };

        // 1. Null bioFather at conception -> UnknownFather (not husband), no Beastblood, partner secret resolves
        {
            auto ws = makeMarriedWs();
            const auto reg = regUnknown(ws);
            const auto* rec = ws.lineage.Read().FindChild(reg.childId);
            MARAS_REQUIRE(rec != nullptr);
            MARAS_CHECK_EQ(rec->bioFather, ActorId::UnknownFather());
            MARAS_CHECK_EQ(rec->presumedFather, werewolfHusband);
            MARAS_CHECK(rec->paternitySecret.isSecret && rec->paternitySecret.isSecretForPartner &&
                        rec->paternitySecret.isPregnancySecretForPartner && !rec->paternitySecret.isSecretForBioFather && !rec->hasBeastblood);
            MARAS_CHECK(ApplyResolvePaternitySecretForPartner(ws, reg.childId, "confess").updated);
            MARAS_CHECK(!rec->paternitySecret.isSecret && rec->paternitySecret.discovered);
        }

        // 2. Promote UnknownFather at birth: husband -> clears secrecy & inherits Beastblood; mortal sire -> sets isSecretForBioFather
        for (const bool husbandIsSire : { true, false }) {
            auto ws = makeMarriedWs();
            const auto reg = regUnknown(ws);
            const ActorId birthSire = husbandIsSire ? werewolfHusband : mortalBioFather;
            const auto promo = ApplyPromoteUnbornToInfant(ws, mother, 12.0f, "Cub", birthSire, husbandIsSire, husbandIsSire, meta, rng);
            MARAS_REQUIRE(promo.promoted);
            const auto* rec = ws.lineage.Read().FindChild(reg.childId);
            MARAS_REQUIRE(rec != nullptr);
            MARAS_CHECK_EQ(rec->bioFather, birthSire);
            MARAS_CHECK_EQ(rec->presumedFather, husbandIsSire ? ActorId{} : werewolfHusband);
            MARAS_CHECK_EQ(rec->paternitySecret.isSecret, !husbandIsSire);
            MARAS_CHECK_EQ(promo.isSecretForPartner, !husbandIsSire);
            MARAS_CHECK_EQ(promo.isSecretForBioFather, !husbandIsSire);
            MARAS_CHECK_EQ(rec->hasBeastblood, husbandIsSire);
            MARAS_CHECK(rec->beastbloodEvaluated);
        }

        // 3. ApplySetBioMother / ApplySetBioFather resets bioSkillBonuses, re-evaluates Beastblood, & manages Baby NTR secrecy
        {
            auto ws = makeMarriedWs();
            const ChildId cid{ 0xFF727010u };
            ChildRecord c{
                .childId = cid, .name = "Alfhild", .isAdopted = false,
                .bioMother = mother, .bioFather = werewolfHusband, .isBiologicalChild = true,
                .stage = ChildStage::Unborn, .hasBeastblood = true, .beastbloodEvaluated = true,
                .bioLineageEvaluated = true
            };
            c.guardians.Assign(mother, werewolfHusband);
            c.bioSkillBonuses[0] = 5;
            ws.lineage.Write().UpsertChild(c);

            MARAS_REQUIRE(ApplySetBioFather(ws, { .childId = cid, .fatherId = mortalBioFather, .fatherName = "Bjorn",
                                                  .presumedFatherRaceEditorId = "NordRace", .bioFatherRaceEditorId = "NordRace",
                                                  .initializePartnerSecretIfDifferent = true }));
            const auto* rec = ws.lineage.Read().FindChild(cid);
            MARAS_REQUIRE(rec != nullptr);
            MARAS_CHECK_EQ(rec->presumedFather, werewolfHusband);
            MARAS_CHECK(rec->paternitySecret.isSecret && rec->paternitySecret.isSecretForPartner &&
                        rec->paternitySecret.isSecretForBioFather && rec->paternitySecret.isPregnancySecretForPartner);
            MARAS_CHECK(!rec->hasBeastblood && rec->beastbloodEvaluated && !rec->bioLineageEvaluated);
            MARAS_CHECK_EQ(rec->bioSkillBonuses[0], std::uint8_t{ 0 });

            MARAS_REQUIRE(ApplySetBioMother(ws, cid, werewolfBioMother, true, false));
            MARAS_REQUIRE(ApplySetBioFather(ws, { .childId = cid, .fatherId = werewolfHusband, .motherIsWerewolf = true, .fatherIsWerewolf = true }));
            MARAS_CHECK(rec->hasBeastblood && rec->presumedFather.IsNull() && !rec->paternitySecret.isSecret);

            MARAS_REQUIRE(ApplySetBioMother(ws, cid, mother, false, true));
            MARAS_REQUIRE(ApplySetBioFather(ws, { .childId = cid, .fatherId = mortalBioFather }));
            MARAS_CHECK(!rec->hasBeastblood && rec->beastbloodEvaluated);
        }

        // 4. ApplyEnsureChildRecord auto-creates a minimal ChildRecord for unregistered physical children
        {
            WorldState ws{};
            const ChildId luciaId{ 0x03003F5Eu };
            const ActorId bjornId{ 0x0002B099u };
            MARAS_CHECK(!ApplyEnsureChildRecord(ws, ChildId{}, "Invalid", 10));
            MARAS_CHECK(!ApplyEnsureChildRecord(ws, ChildId{ 0xFF700099u }, "Synthetic", 10));
            MARAS_CHECK(ws.lineage.Read().FindChild(luciaId) == nullptr);

            MARAS_REQUIRE(ApplyEnsureChildRecord(ws, luciaId, "Lucia", 42));
            MARAS_REQUIRE(ApplySetBioFather(ws, { .childId = luciaId, .fatherId = bjornId, .fatherName = "Bjorn" }));
            const auto* lucia = ws.lineage.Read().FindChild(luciaId);
            MARAS_REQUIRE(lucia != nullptr);
            MARAS_CHECK_EQ(lucia->name, "Lucia");
            MARAS_CHECK_EQ(lucia->timestamp, 42);
            MARAS_CHECK(lucia->stage == ChildStage::Child);
            MARAS_CHECK(!lucia->isAdopted);
            MARAS_CHECK(lucia->isBiologicalChild);
            MARAS_CHECK(!lucia->guardians.HasAnyGuardian());
            MARAS_CHECK(lucia->bioFather == bjornId);

            // Idempotent when record already exists (preserves existing fields)
            MARAS_REQUIRE(ApplyEnsureChildRecord(ws, luciaId, "OtherName", 99));
            MARAS_CHECK_EQ(ws.lineage.Read().FindChild(luciaId)->name, "Lucia");
            MARAS_CHECK_EQ(ws.lineage.Read().FindChild(luciaId)->timestamp, 42);

            // 5. Removing a child or unborn record erases its PersonalHistoryTable subject entries
            ws.personalHistory.Write().Append(luciaId.AsActorId(), PersonalHistoryEntry{
                .kind = PersonalHistoryKind::ChildMilestone, .gameDay = 43.0f, .code = "adopted" });
            MARAS_REQUIRE(ws.personalHistory->HasActor(luciaId.AsActorId()));
            MARAS_REQUIRE(ApplyRemoveChild(ws, luciaId).changed);
            MARAS_CHECK(!ws.personalHistory->HasActor(luciaId.AsActorId()));

            const ActorId motherId{ 0x0001A69Au };
            const ChildId unbornId{ 0xFF700111u };
            ChildRecord unborn{};
            unborn.childId = unbornId;
            unborn.stage = ChildStage::Unborn;
            unborn.bioMother = motherId;
            ws.lineage.Write().UpsertChild(unborn);
            ws.personalHistory.Write().Append(unbornId.AsActorId(), PersonalHistoryEntry{
                .kind = PersonalHistoryKind::ChildMilestone, .gameDay = 44.0f, .code = "expecting" });
            MARAS_REQUIRE(ws.personalHistory->HasActor(unbornId.AsActorId()));
            const auto removedUnborn = ApplyRemoveUnbornChild(ws, motherId, ActorId{}, nullptr);
            MARAS_REQUIRE_EQ(removedUnborn.size(), std::size_t{ 1 });
            MARAS_CHECK(!ws.personalHistory->HasActor(unbornId.AsActorId()));
        }
    }

    MARAS_TEST(DomainLineage, BeeingFemalePhysicalInfantScaleAndNamingRules) {
        // 1. Raw refScale conversion, scale classification & promotion threshold (independent of race height 0.80)
        MARAS_CHECK_EQ(RefScaleRawToFloat(0), 1.0f);
        MARAS_CHECK_EQ(RefScaleRawToFloat(75), 0.75f);
        MARAS_CHECK_EQ(RefScaleRawToFloat(100), 1.0f);

        MARAS_CHECK(IsPhysicalInfantScaledDown(RefScaleRawToFloat(70), false));
        MARAS_CHECK(IsPhysicalInfantScaledDown(RefScaleRawToFloat(75), false));
        MARAS_CHECK(IsPhysicalInfantScaledDown(0.985f, false));
        MARAS_CHECK(IsPhysicalInfantScaledDown(RefScaleRawToFloat(100), true));
        MARAS_CHECK(!IsPhysicalInfantScaledDown(RefScaleRawToFloat(99), false));
        MARAS_CHECK(!IsPhysicalInfantScaledDown(RefScaleRawToFloat(100), false));

        MARAS_CHECK(!ShouldPromotePhysicalInfantToChild(RefScaleRawToFloat(75)));
        MARAS_CHECK(!ShouldPromotePhysicalInfantToChild(0.989f));
        MARAS_CHECK(ShouldPromotePhysicalInfantToChild(RefScaleRawToFloat(99)));
        MARAS_CHECK(ShouldPromotePhysicalInfantToChild(RefScaleRawToFloat(100)));
        MARAS_CHECK(!ShouldPromotePhysicalInfantToChild(std::numeric_limits<float>::quiet_NaN()));

        // 2. Only housed Stage 2 children may run TTM_ChildrenSandbox packages (Infants, Stage 3 trainees,
        //    Stage 4 adults, and unhoused Stage 2 children are blocked synchronously in PackageStartHook).
        MARAS_CHECK(ShouldBlockHouseholdSandboxQuestPackage(ChildStage::Infant, true, "TTM_ChildrenSandbox"));
        MARAS_CHECK(ShouldBlockHouseholdSandboxQuestPackage(ChildStage::Infant, false, "ttm_childrensandbox"));
        MARAS_CHECK(!ShouldBlockHouseholdSandboxQuestPackage(ChildStage::Child, true, "TTM_ChildrenSandbox"));
        MARAS_CHECK(ShouldBlockHouseholdSandboxQuestPackage(ChildStage::Child, false, "TTM_ChildrenSandbox"));
        MARAS_CHECK(ShouldBlockHouseholdSandboxQuestPackage(ChildStage::Training, false, "TTM_ChildrenSandbox"));
        MARAS_CHECK(ShouldBlockHouseholdSandboxQuestPackage(ChildStage::Training, true, "TTM_ChildrenSandbox"));
        MARAS_CHECK(ShouldBlockHouseholdSandboxQuestPackage(ChildStage::Adult, false, "TTM_ChildrenSandbox"));
        MARAS_CHECK(!ShouldBlockHouseholdSandboxQuestPackage(ChildStage::Training, false, "MQ101"));

        // 2. Player-household naming prompt eligibility (respecting bio-father secrecy)
        WorldState ws{};
        StubLineageMeta meta{};
        const ActorId wife{ 0x00031001u };
        const ActorId npcMom{ 0x00031002u };
        const ActorId npcDad{ 0x00031003u };
        (void)ws.TransitionRelationship(wife, ActorId::Player(), RelationshipStatus::Married, 1.0f, wife, meta);
        const auto snap = ws.Snapshot();

        MARAS_CHECK(ShouldPromptBeeingFemaleChildNaming(snap, ActorId::Player(), npcDad, npcDad, false));
        MARAS_CHECK(ShouldPromptBeeingFemaleChildNaming(snap, wife, npcDad, ActorId::Player(), false));
        MARAS_CHECK(ShouldPromptBeeingFemaleChildNaming(snap, wife, npcDad, ActorId{}, false));
        MARAS_CHECK(ShouldPromptBeeingFemaleChildNaming(snap, npcMom, ActorId::Player(), ActorId{}, false));
        MARAS_CHECK(!ShouldPromptBeeingFemaleChildNaming(snap, npcMom, ActorId::Player(), npcDad, true));
        MARAS_CHECK(!ShouldPromptBeeingFemaleChildNaming(snap, npcMom, npcDad, npcDad, false));
    }

    MARAS_TEST(DomainLineage, BeeingFemaleNamingLookupAndDashboardGrowthPlans) {
        WorldState ws{};
        StubLineageMeta meta{};
        const ActorId wife{ 0x00032001u };
        const ActorId npcMom{ 0x00032002u };
        const ActorId npcDad{ 0x00032003u };
        (void)ws.TransitionRelationship(wife, ActorId::Player(), RelationshipStatus::Married, 1.0f, wife, meta);

        const ChildId synthSecret{ 0xFF700101u };
        const ChildId physInfant{ 0xFF000201u };
        const ChildId physChild{ 0xFF000202u };
        const ChildId synthBfUnnamed{ 0xFF700102u };
        const ChildId synthAlreadyRekeyed{ 0xFF700199u };

        ChildRecord secretRec{
            .childId = synthSecret, .name = "Canis", .bioMother = npcMom, .bioFather = ActorId::Player(),
            .presumedFather = npcDad, .stage = ChildStage::Infant, .gender = 1
        };
        secretRec.paternitySecret.isSecret = true;
        secretRec.paternitySecret.isSecretForBioFather = true;
        ws.lineage.Write().UpsertChild(secretRec);

        ChildRecord physInfRec{
            .childId = physInfant, .name = "Astrid", .bioMother = wife, .bioFather = ActorId::Player(),
            .stage = ChildStage::Infant, .gender = 1
        };
        ws.lineage.Write().UpsertChild(physInfRec);

        ChildRecord stage2Rec{
            .childId = physChild, .name = "astrid", .bioMother = wife, .bioFather = ActorId::Player(),
            .stage = ChildStage::Child, .gender = 1
        };
        ws.lineage.Write().UpsertChild(stage2Rec);

        ChildRecord bfUnnamedRec{
            .childId = synthBfUnnamed, .name = "Newborn", .bioMother = wife, .bioFather = ActorId::Player(),
            .stage = ChildStage::Infant, .gender = 2
        };
        ws.lineage.Write().UpsertChild(bfUnnamedRec);

        const auto snap = ws.Snapshot();

        // 1. Record-based naming prompt respects undiscovered bio-father secrecy
        MARAS_CHECK(!ShouldPromptBeeingFemaleChildNamingForRecord(snap, synthSecret));
        MARAS_CHECK(ShouldPromptBeeingFemaleChildNamingForRecord(snap, physInfant));
        ws.lineage.Write().FindChildMutable(synthSecret)->paternitySecret.discovered = true;
        MARAS_CHECK(ShouldPromptBeeingFemaleChildNamingForRecord(ws.Snapshot(), synthSecret));

        // 2. Existing names for duplicate check exclude self, "Newborn", and case-insensitive duplicates
        const auto existing = CollectExistingChildNamesForNaming(ws.lineage.Read(), synthSecret);
        MARAS_REQUIRE_EQ(existing.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(existing[0], "Astrid");

        // 3. Re-keyed infant target lookup resolves physical infant when synthetic ID was replaced
        MARAS_CHECK_EQ(ResolveNamingTargetChildId(ws.lineage.Read(), synthSecret, npcMom, "Canis"), synthSecret);
        MARAS_CHECK_EQ(ResolveNamingTargetChildId(ws.lineage.Read(), synthAlreadyRekeyed, wife, "astrid"), physInfant);
        MARAS_CHECK_EQ(ResolveNamingTargetChildId(ws.lineage.Read(), synthAlreadyRekeyed, npcMom, "astrid"), synthAlreadyRekeyed);

        // 4. Physical infant collection excludes synthetic infants and Stage 2 children
        const auto physIds = CollectPhysicalInfantIds(ws.lineage.Read());
        MARAS_REQUIRE_EQ(physIds.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(physIds[0], physInfant);

        // 5. Dashboard infant growth eligibility & plan
        MARAS_CHECK(CanGrowInfantFromDashboard(ChildStage::Infant, true, false));
        MARAS_CHECK(CanGrowInfantFromDashboard(ChildStage::Infant, false, true));
        MARAS_CHECK(!CanGrowInfantFromDashboard(ChildStage::Infant, false, false));
        MARAS_CHECK(!CanGrowInfantFromDashboard(ChildStage::Child, true, true));

        const auto planPhys = PlanDashboardInfantGrowth(ws.lineage.Read(), physInfant, true);
        MARAS_CHECK_EQ(planPhys.mode, DashboardInfantGrowthMode::PromotePhysicalInPlace);

        const auto planSynthBf = PlanDashboardInfantGrowth(ws.lineage.Read(), synthBfUnnamed, true, false);
        MARAS_CHECK_EQ(planSynthBf.mode, DashboardInfantGrowthMode::PromoteSyntheticAndSpawn);
        MARAS_CHECK(planSynthBf.needsGenderRoll);
        MARAS_CHECK(planSynthBf.needsNameFallback);
        MARAS_CHECK(planSynthBf.removeCarriedBfBabyItem);
        MARAS_CHECK(!planSynthBf.removeCarriedFmrBabyItem);

        const auto planSynthFmr = PlanDashboardInfantGrowth(ws.lineage.Read(), synthBfUnnamed, false, true);
        MARAS_CHECK_EQ(planSynthFmr.mode, DashboardInfantGrowthMode::PromoteSyntheticAndSpawn);
        MARAS_CHECK(!planSynthFmr.removeCarriedBfBabyItem);
        MARAS_CHECK(planSynthFmr.removeCarriedFmrBabyItem);

        const auto planSynthNoFertility = PlanDashboardInfantGrowth(ws.lineage.Read(), synthBfUnnamed, false, false);
        MARAS_CHECK_EQ(planSynthNoFertility.mode, DashboardInfantGrowthMode::None);

        const auto planStage2 = PlanDashboardInfantGrowth(ws.lineage.Read(), physChild, true);
        MARAS_CHECK_EQ(planStage2.mode, DashboardInfantGrowthMode::None);
    }

    MARAS_TEST(DomainLineage, BeeingFemaleUnbornReconciliationAndSpawnMatching) {
        // 1. CollectExternalFertilityUnbornMothers excludes native auto-aging & born children
        LineageTable lineage{};
        const ActorId moddedMom{ 0xFE012345u };
        const ActorId nativeMom{ 0x00033001u };
        const ActorId dadA{ 0x00033002u };
        const ActorId dadB{ 0x00033003u };

        lineage.UpsertChild(ChildRecord{
            .childId = ChildId{ 0xFF700201u }, .name = "Unborn1", .bioMother = moddedMom,
            .bioFather = dadA, .conceptionTimestamp = 10.0f, .stage = ChildStage::Unborn,
            .isNativeAutoAging = false });
        lineage.UpsertChild(ChildRecord{
            .childId = ChildId{ 0xFF700202u }, .name = "Unborn2", .bioMother = moddedMom,
            .bioFather = dadB, .conceptionTimestamp = 12.0f, .stage = ChildStage::Unborn,
            .isNativeAutoAging = false });
        lineage.UpsertChild(ChildRecord{
            .childId = ChildId{ 0xFF700203u }, .name = "NativeUnborn", .bioMother = nativeMom,
            .bioFather = dadA, .conceptionTimestamp = 8.0f, .stage = ChildStage::Unborn,
            .isNativeAutoAging = true });

        const auto mothers = CollectExternalFertilityUnbornMothers(lineage);
        MARAS_REQUIRE_EQ(mothers.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(mothers[0], moddedMom);
        MARAS_CHECK_EQ(GetEarliestExternalUnbornConceptionDay(lineage, moddedMom), 10.0f);
        MARAS_CHECK_EQ(GetEarliestExternalUnbornConceptionDay(lineage, nativeMom), 0.0f);

        // 2. ClassifyBfUnbornReconciliation covers trimesters, postpartum, returned-to-cycle births & stale clears
        MARAS_CHECK_EQ(ClassifyBfUnbornReconciliation(5, 1, 0.0f, 10.0f, 15.0f, false),
                       BfCycleStateAction::VisibleTrimesterReveal);
        MARAS_CHECK_EQ(ClassifyBfUnbornReconciliation(8, 0, 0.0f, 10.0f, 20.0f, false),
                       BfCycleStateAction::RecoveryDelivery);
        MARAS_CHECK_EQ(ClassifyBfUnbornReconciliation(1, 0, 19.98f, 10.0f, 25.0f, false),
                       BfCycleStateAction::RecoveryDelivery);
        MARAS_CHECK_EQ(ClassifyBfUnbornReconciliation(2, 0, 0.0f, 10.0f, 25.0f, true),
                       BfCycleStateAction::RecoveryDelivery);
        // BabySpawn == 0 off-screen delivery leaves FW.BornChildTime == 0.0 while incrementing FW.NumBirth
        MARAS_CHECK_EQ(ClassifyBfUnbornReconciliation(1, 0, 0.0f, 10.0f, 25.0f, false, true),
                       BfCycleStateAction::RecoveryDelivery);
        MARAS_CHECK_EQ(ClassifyBfUnbornReconciliation(1, 0, 5.0f, 10.0f, 10.2f, false),
                       BfCycleStateAction::None);
        MARAS_CHECK_EQ(ClassifyBfUnbornReconciliation(1, 0, 5.0f, 10.0f, 11.0f, false),
                       BfCycleStateAction::ClearStaleUnborn);
        MARAS_CHECK_EQ(ClassifyBfUnbornReconciliation(0, 0, 5.0f, 10.0f, 15.0f, false),
                       BfCycleStateAction::None);
        MARAS_CHECK_EQ(ClassifyBfUnbornReconciliation(1, 1, 20.0f, 10.0f, 25.0f, true),
                       BfCycleStateAction::None);
        MARAS_CHECK_EQ(ClassifyBfUnbornReconciliation(4, 1, 0.0f, 10.0f, 11.0f, false),
                       BfCycleStateAction::None);

        // 3. FindSyntheticInfantForSpawn resolves renamed infants by bioFather and mother fallback
        const ChildId twinA{ 0xFF700210u };
        const ChildId twinB{ 0xFF700211u };
        const ChildId otherMomInfant{ 0xFF700212u };
        lineage.UpsertChild(ChildRecord{
            .childId = twinA, .name = "Freya", .bioMother = moddedMom,
            .bioFather = dadA, .stage = ChildStage::Infant });
        lineage.UpsertChild(ChildRecord{
            .childId = twinB, .name = "Bjorn", .bioMother = moddedMom,
            .bioFather = dadB, .stage = ChildStage::Infant });
        lineage.UpsertChild(ChildRecord{
            .childId = otherMomInfant, .name = "DefaultBFName", .bioMother = nativeMom,
            .bioFather = dadA, .stage = ChildStage::Infant });

        MARAS_CHECK_EQ(FindSyntheticInfantForSpawn(lineage, moddedMom, "bjorn", dadA), twinB);
        MARAS_CHECK_EQ(FindSyntheticInfantForSpawn(lineage, moddedMom, "DefaultBFName", dadB), twinB);
        MARAS_CHECK_EQ(FindSyntheticInfantForSpawn(lineage, moddedMom, "DefaultBFName", ActorId{}), twinA);
        MARAS_CHECK_EQ(FindSyntheticInfantForSpawn(lineage, ActorId{ 0x00033099u }, "DefaultBFName"), otherMomInfant);

        // Native auto-aging Stage 1 infants are strictly isolated from external spawn/death matching
        const ActorId playerMom = ActorId::Player();
        const ChildId nativePlayerInfant{ 0xFF700213u };
        lineage.UpsertChild(ChildRecord{
            .childId = nativePlayerInfant, .name = "NativeBaby", .bioMother = playerMom,
            .bioFather = dadA, .stage = ChildStage::Infant, .isNativeAutoAging = true });
        MARAS_CHECK(FindSyntheticInfantForSpawn(lineage, playerMom, "Newborn").IsNull());
        MARAS_CHECK(FindSyntheticInfantForSpawn(lineage, ActorId{}, "NativeBaby").IsNull());

        // FMR wanderer (childIndex == -1) skips still-carrying mothers, native auto-aging infants, and unrelated town couples
        WorldState fmrWs{};
        const ActorId spouseMom{ 0x0001A69Au };
        const ActorId townMom{ 0x0001A66Cu };
        const ChildId playerCarriedNewborn{ 0xFF700220u };
        const ChildId spouseMaturedNewborn{ 0xFF700221u };
        const ChildId townCoupleNewborn{ 0xFF700222u };
        fmrWs.relationships.Write().GetOrCreateEdge(ActorId::Player(), spouseMom).status =
            RelationshipStatus::Married;
        fmrWs.lineage.Write().UpsertChild(ChildRecord{
            .childId = nativePlayerInfant, .name = "Newborn", .bioMother = playerMom,
            .bioFather = dadA, .birthTimestamp = 1.0f, .stage = ChildStage::Infant, .isNativeAutoAging = true });
        fmrWs.lineage.Write().UpsertChild(ChildRecord{
            .childId = playerCarriedNewborn, .name = "Newborn", .bioMother = playerMom,
            .bioFather = dadA, .birthTimestamp = 5.0f, .stage = ChildStage::Infant, .isNativeAutoAging = false });
        fmrWs.lineage.Write().UpsertChild(ChildRecord{
            .childId = spouseMaturedNewborn, .name = "Newborn", .bioMother = spouseMom,
            .bioFather = dadB, .birthTimestamp = 4.0f, .stage = ChildStage::Infant, .isNativeAutoAging = false });
        fmrWs.lineage.Write().UpsertChild(ChildRecord{
            .childId = townCoupleNewborn, .name = "Newborn", .bioMother = townMom,
            .bioFather = dadA, .birthTimestamp = 2.0f, .stage = ChildStage::Infant, .isNativeAutoAging = false });

        const auto nbMothers = CollectExternalFertilityNewbornMothers(fmrWs.lineage.Read());
        MARAS_REQUIRE_EQ(nbMothers.size(), std::size_t{ 3 });
        const auto fmrSnap = fmrWs.Snapshot();
        const std::array<ActorId, 1> playerStillCarrying{ playerMom };
        MARAS_CHECK_EQ(FindFmrWandererInfantForSpawn(fmrSnap, playerStillCarrying), spouseMaturedNewborn);
        const std::array<ActorId, 2> bothStillCarrying{ playerMom, spouseMom };
        MARAS_CHECK(FindFmrWandererInfantForSpawn(fmrSnap, bothStillCarrying).IsNull());

        // 4. ClassifyFmrUnbornReconciliation covers visible pregnancy, missed birth, and stale clears
        MARAS_CHECK_EQ(ClassifyFmrUnbornReconciliation(true, 10.0f, 0.0f, 0.0f, 20, 10.0f, 15.0f),
                       FmrUnbornReconciliationAction::None);
        MARAS_CHECK_EQ(ClassifyFmrUnbornReconciliation(true, 10.0f, 0.0f, 0.0f, 50, 10.0f, 15.0f),
                       FmrUnbornReconciliationAction::VisiblePregnancyReveal);
        MARAS_CHECK_EQ(ClassifyFmrUnbornReconciliation(true, 0.0f, 20.0f, 0.0f, 0, 10.0f, 21.0f),
                       FmrUnbornReconciliationAction::PromoteToInfant);
        MARAS_CHECK_EQ(ClassifyFmrUnbornReconciliation(true, 0.0f, 0.0f, 19.98f, 0, 10.0f, 21.0f),
                       FmrUnbornReconciliationAction::PromoteToInfant);
        MARAS_CHECK_EQ(ClassifyFmrUnbornReconciliation(true, 0.0f, 0.0f, 5.0f, 0, 10.0f, 10.2f),
                       FmrUnbornReconciliationAction::None);
        MARAS_CHECK_EQ(ClassifyFmrUnbornReconciliation(true, 0.0f, 0.0f, 5.0f, 0, 10.0f, 11.0f),
                       FmrUnbornReconciliationAction::ClearStaleUnborn);
        MARAS_CHECK_EQ(ClassifyFmrUnbornReconciliation(false, 0.0f, 0.0f, 0.0f, -1, 10.0f, 10.2f),
                       FmrUnbornReconciliationAction::None);
        MARAS_CHECK_EQ(ClassifyFmrUnbornReconciliation(false, 0.0f, 0.0f, 0.0f, -1, 10.0f, 11.0f),
                       FmrUnbornReconciliationAction::ClearStaleUnborn);
    }

    MARAS_TEST(DomainLineage, EffectiveChildRaceAndNpcIdentityRules) {
        // 1. Standard kChild race flag and all canonical Skyrim.esm child race FormIDs (even when kChild is stripped)
        MARAS_CHECK(IsEffectiveChildRaceRecord({ .hasChildFlag = true }));
        for (const std::uint32_t id : {
                 kImperialRaceChildSkyrimLocalId,
                 kRedguardRaceChildSkyrimLocalId,
                 kNordRaceChildSkyrimLocalId,
                 kBretonRaceChildSkyrimLocalId,
                 kBretonRaceChildVampireSkyrimLocalId }) {
            MARAS_CHECK(IsCanonicalSkyrimChildRaceLocalId(id));
            MARAS_CHECK(IsEffectiveChildRaceRecord({ .ownSkyrimLocalId = id }));
        }
        MARAS_CHECK(!IsCanonicalSkyrimChildRaceLocalId(kNordAdultRaceSkyrimLocalId));
        MARAS_CHECK(IsCanonicalSkyrimAdultRaceLocalId(kNordAdultRaceSkyrimLocalId));
        MARAS_CHECK(IsCanonicalSkyrimAdultRaceLocalId(kElderAdultRaceSkyrimLocalId));
        MARAS_CHECK(!IsEffectiveChildRaceRecord({
            .ownSkyrimLocalId = kNordAdultRaceSkyrimLocalId,
            .maleHeight = 0.80f,
            .femaleHeight = 0.80f,
            .hasDefaultChildVoice = true
        }));

        // 2. Stripped custom child races require juvenile stature plus MaleChild/FemaleChild
        //    default voice OR chargen preset NPC child voice (e.g. RS Beast playable child races)
        MARAS_CHECK(IsEffectiveChildRaceRecord({
            .maleHeight = 0.80f, .femaleHeight = 0.80f, .hasDefaultChildVoice = true
        }));
        MARAS_CHECK(IsEffectiveChildRaceRecord({
            .maleHeight = 0.80f, .femaleHeight = 0.80f, .hasChargenPresetChildVoice = true
        }));
        MARAS_CHECK(!IsEffectiveChildRaceRecord({
            .maleHeight = 1.00f, .femaleHeight = 1.00f, .hasDefaultChildVoice = true
        }));
        MARAS_CHECK(!IsEffectiveChildRaceRecord({
            .maleHeight = 1.00f, .femaleHeight = 1.00f, .hasChargenPresetChildVoice = true
        }));
        MARAS_CHECK(!IsEffectiveChildRaceRecord({
            .ownSkyrimLocalId = kNordAdultRaceSkyrimLocalId,
            .maleHeight = 0.80f,
            .femaleHeight = 0.80f,
            .hasChargenPresetChildVoice = true
        }));
        MARAS_CHECK(!IsEffectiveChildRaceRecord({
            .maleHeight = 0.78f, .femaleHeight = 0.78f, .hasDefaultChildVoice = false
        }));
        MARAS_CHECK(!IsEffectiveChildRaceRecord({
            .maleHeight = 0.0f, .femaleHeight = 0.80f, .hasDefaultChildVoice = true
        }));

        // 3. Structural humanoid gate rejects creatures/animals/summons even with kChild or child voice
        MARAS_CHECK(!IsEffectiveChildRaceRecord({
            .hasChildFlag = true, .hasFaceGenHead = false, .isNonHumanoidCreatureOrAnimal = true
        }));
        MARAS_CHECK(!IsEffectiveChildRaceRecord({
            .hasHumanoidRigOrNpcKeyword = false,
            .isNonHumanoidCreatureOrAnimal = true,
            .maleHeight = 0.75f,
            .femaleHeight = 0.75f,
            .hasDefaultChildVoice = true
        }));

        // 4. NPC-level identity rules (Player & non-humanoids excluded; canonical adult races like Hroki
        //    with Child class or child voice require BYOHRelationshipAdoptableFaction)
        MARAS_CHECK(!IsEffectiveChildNpcRecord({
            .isPlayer = true, .isEffectiveChildRace = true, .hasChildClass = true, .hasChildVoice = true, .isInAdoptableFaction = true
        }));
        MARAS_CHECK(!IsEffectiveChildNpcRecord({
            .isHumanoidRace = false, .isEffectiveChildRace = true, .hasChildClass = true, .hasChildVoice = true
        }));
        MARAS_CHECK(IsEffectiveChildNpcRecord({ .isEffectiveChildRace = true }));
        MARAS_CHECK(IsEffectiveChildNpcRecord({ .hasChildClass = true }));
        MARAS_CHECK(IsEffectiveChildNpcRecord({ .hasChildVoice = true }));
        MARAS_CHECK(!IsEffectiveChildNpcRecord({ .isCanonicalAdultRace = true, .hasChildClass = true }));
        MARAS_CHECK(!IsEffectiveChildNpcRecord({ .isCanonicalAdultRace = true, .hasChildVoice = true }));
        MARAS_CHECK(IsEffectiveChildNpcRecord({
            .isCanonicalAdultRace = true, .hasChildClass = true, .isInAdoptableFaction = true
        }));
        MARAS_CHECK(IsEffectiveChildNpcRecord({
            .isCanonicalAdultRace = true, .hasChildVoice = true, .isInAdoptableFaction = true
        }));
        MARAS_CHECK(IsEffectiveChildNpcRecord({ .isInAdoptableFaction = true }));
        MARAS_CHECK(!IsEffectiveChildNpcRecord({}));
    }

    MARAS_TEST(DomainLineage, MorwhaSpawnPlanningAndAdultRpgBuildRules) {
        // 1. Adult RPG build math (3-pillar skills, HMS blend + Beastblood, guardian AI + overrides)
        const std::array<SkillGrantSpec, 2> classSkills{ {
            { SkillIndex::OneHanded, 30.0f },  // normalized 3.0 -> +30.0
            { SkillIndex::Block, 2.0f },       // normalized 2.0 -> +20.0
        } };
        const std::array<SkillGrantSpec, 1> daedricSkills{ {
            { SkillIndex::OneHanded, 10.0f },
        } };
        const std::array<SkillType, 2> bioSkillTypes{ SkillType::Warrior, SkillType::Mage };
        const std::array<float, 2> guardConfs{ 3.0f, 4.0f };  // avg 3.5 -> rounds to 4
        const std::array<float, 2> guardMorals{ 2.0f, 3.0f }; // avg 2.5 -> rounds to 3

        AdultChildRpgInput in{};
        in.playerLevel = 20;
        in.racialSkillBoosts[static_cast<std::size_t>(SkillIndex::OneHanded)] = 10.0f;
        in.bioSkillBonuses[static_cast<std::size_t>(SkillIndex::OneHanded)] = 15;
        in.guardianSkillBonuses[static_cast<std::size_t>(SkillIndex::OneHanded)] = 12;
        in.classSkills = classSkills;
        in.daedricSkills = daedricSkills;
        in.classHmsWeights = { 0.50f, 0.25f, 0.25f };
        in.bioParentSkillTypes = bioSkillTypes;
        in.daedricBonusHealth = 25.0f;
        in.hasBeastblood = true;
        in.guardianConfidences = guardConfs;
        in.guardianMoralities = guardMorals;
        in.classMinConfidence = 2.0f;
        in.classMoralityOverride = 0.0f;

        const AdultChildRpgBuild build = ComputeAdultChildRpgBuild(in);
        MARAS_CHECK_EQ(build.effectiveLevel, std::uint16_t{ 20 });
        // At lvl 20 (levelFactor = 0.25): pointsPerWeight = 5 + 11 * 0.25 = 7.75
        // OneHanded = 15 + 10 (racial) + 15 (bio) + 12 (guardian) + 6.0*7.75 (class) + 10 (daedric) = 108.5 -> clamped 100
        MARAS_CHECK_EQ(build.skills[static_cast<std::size_t>(SkillIndex::OneHanded)], std::uint8_t{ 100 });
        // Block = 15 + 2.0*7.75 = 30.5 -> rounds to 31; untouched skill stays 15
        MARAS_CHECK_EQ(build.skills[static_cast<std::size_t>(SkillIndex::Block)], std::uint8_t{ 31 });
        MARAS_CHECK_EQ(build.skills[static_cast<std::size_t>(SkillIndex::Alchemy)], std::uint8_t{ 15 });
        // Beastblood (+25 H, +50 S) + Daedric (+25 H) + 160 HMS pool distributed across blended weights
        MARAS_CHECK(build.health > 200u);
        MARAS_CHECK(build.stamina > 170u);
        MARAS_CHECK(build.magicka >= 100u);
        MARAS_CHECK_EQ(build.confidence, std::uint8_t{ 4 });
        MARAS_CHECK_EQ(build.morality, std::uint8_t{ 0 });  // classMoralityOverride applied

        // Starting gold by SocialClass
        MARAS_CHECK_EQ(ComputeAdultChildStartingGold(SocialClass::Poverty), 25);
        MARAS_CHECK_EQ(ComputeAdultChildStartingGold(SocialClass::Working), 50);
        MARAS_CHECK_EQ(ComputeAdultChildStartingGold(SocialClass::Middle), 100);
        MARAS_CHECK_EQ(ComputeAdultChildStartingGold(SocialClass::Wealthy), 250);
        MARAS_CHECK_EQ(ComputeAdultChildStartingGold(SocialClass::Nobles), 500);

        // 2. MORWHA donor planning & GrowUpMortal selection
        const FormRawId mom{ 0x0001A694u };
        const FormRawId dad{ 0x00013BABu };
        const FormRawId parkedRef{ 0xFF800123u };
        const FormRawId parkedBase{ 0x05000888u };
        const FormRawId unknownDad{ Foundation::kUnknownFatherRawId };

        const auto twoParentYoung = PlanMorwhaChildSpawn(mom, dad, {}, {}, false);
        MARAS_CHECK_EQ(twoParentYoung.donorMode, MorwhaSpawnDonorMode::TwoDonorOffspring);
        MARAS_CHECK_EQ(twoParentYoung.donorA, mom);
        MARAS_CHECK_EQ(twoParentYoung.donorB, dad);
        MARAS_CHECK(!twoParentYoung.useGrowUpFromChild);

        const auto oneParentYoung = PlanMorwhaChildSpawn(mom, unknownDad, {}, {}, false);
        MARAS_CHECK_EQ(oneParentYoung.donorMode, MorwhaSpawnDonorMode::OneDonorRelative);
        MARAS_CHECK_EQ(oneParentYoung.donorA, mom);
        MARAS_CHECK(oneParentYoung.donorB.IsNull());

        const auto zeroParentYoung = PlanMorwhaChildSpawn({}, unknownDad, {}, {}, false);
        MARAS_CHECK_EQ(zeroParentYoung.donorMode, MorwhaSpawnDonorMode::ZeroDonorProcedural);

        const auto adultWithParkedRef = PlanMorwhaChildSpawn(mom, dad, parkedRef, parkedBase, true);
        MARAS_CHECK(adultWithParkedRef.useGrowUpFromChild);
        MARAS_CHECK_EQ(adultWithParkedRef.growUpSourceChild, parkedRef);

        const auto adultWithParkedBaseOnly = PlanMorwhaChildSpawn(mom, dad, {}, parkedBase, true);
        MARAS_CHECK(adultWithParkedBaseOnly.useGrowUpFromChild);
        MARAS_CHECK_EQ(adultWithParkedBaseOnly.growUpSourceChild, parkedBase);

        const auto adultNoParked = PlanMorwhaChildSpawn(mom, dad, {}, {}, true);
        MARAS_CHECK(!adultNoParked.useGrowUpFromChild);
        MARAS_CHECK_EQ(adultNoParked.donorMode, MorwhaSpawnDonorMode::TwoDonorOffspring);

        // 3. FMR race index mapping & training park eligibility
        MARAS_CHECK_EQ(FmrRaceIndexToVanillaSkyrimRaceLocalId(0), 0x00013740u);  // Argonian
        MARAS_CHECK_EQ(FmrRaceIndexToVanillaSkyrimRaceLocalId(6), 0x00013746u);  // Nord
        MARAS_CHECK_EQ(FmrRaceIndexToVanillaSkyrimRaceLocalId(9), 0x00013749u);  // Bosmer
        MARAS_CHECK_EQ(FmrRaceIndexToVanillaSkyrimRaceLocalId(255), 0u);

        MARAS_CHECK(!ShouldParkPhysicalChildForTraining(0u, true));
        MARAS_CHECK(!ShouldParkPhysicalChildForTraining(0xFF700001u, true));  // synthetic ID
        MARAS_CHECK(!ShouldParkPhysicalChildForTraining(0x0001B141u, false)); // MORWHA unavailable
        MARAS_CHECK(ShouldParkPhysicalChildForTraining(0x0001B141u, true));   // physical vanilla
        MARAS_CHECK(ShouldParkPhysicalChildForTraining(0xFF800100u, true));   // physical dynamic
    }

    MARAS_TEST(DomainLineage, ChildProfileGuidanceMorwhaHeritageAndSecretMasking) {
        // 1. Open lineage (no paternity secret): full loreName + Tier-2 hybrid guidance emitted
        {
            ChildProfileGuidanceInput in{};
            in.stage = ChildStage::Adult;
            in.childName = "Zira";
            in.motherName = "Borgakh";
            in.motherRace = "Orc";
            in.bioFatherName = "Kharjo";
            in.bioFatherRace = "Khajiit";
            in.hasMixedHeritage = true;
            in.chimeraTier = 2;
            in.heritagePrimaryRace = "Orsimer";
            in.heritageSecondaryRace = "Khajiit";
            in.heritageLineageLabel = "Orsimer-Khajiit";
            in.heritageLoreName = "Ohmes-kin";
            in.childKnowsTrueBioFather = true;

            const std::string g = BuildChildProfileGenerationGuidance(in);
            MARAS_CHECK(g.find("MIXED-HERITAGE LINEAGE (Ohmes-kin)") != std::string::npos);
            MARAS_CHECK(g.find("Ohmes-kin") != std::string::npos);
            MARAS_CHECK(g.find("cross-lineage hybrid") != std::string::npos);
        }

        // 2. Undiscovered paternity secret from different-race bio-father: loreName strictly concealed
        {
            ChildProfileGuidanceInput in{};
            in.stage = ChildStage::Child;
            in.childName = "Hakon";
            in.motherName = "Camilla";
            in.motherRace = "Imperial";
            in.presumedFatherName = "Sven";
            in.presumedFatherRace = "Nord";
            in.bioFatherName = "Kharjo";
            in.bioFatherRace = "Khajiit";
            in.hasPresumedFather = true;
            in.hasPaternitySecret = true;
            in.partnerKnowsPaternity = false;
            in.childKnowsTrueBioFather = false;
            in.hasMixedHeritage = true;
            in.chimeraTier = 2;
            in.heritagePrimaryRace = "Imperial";
            in.heritageSecondaryRace = "Khajiit";
            in.heritageLineageLabel = "Imperial-Khajiit";
            in.heritageLoreName = "Ohmes-kin";

            const std::string g = BuildChildProfileGenerationGuidance(in);
            MARAS_CHECK(g.find("SUBTLE MIXED-HERITAGE APPEARANCE (PATERNITY SECRET") != std::string::npos);
            MARAS_CHECK(g.find("Ohmes-kin") == std::string::npos);
            MARAS_CHECK(g.find("appearance` ONLY") != std::string::npos);
        }

        // 3. Undiscovered paternity secret where secondary race already matches presumed father (High Elf <-> Altmer)
        {
            ChildProfileGuidanceInput in{};
            in.stage = ChildStage::Child;
            in.childName = "Lyra";
            in.motherName = "Ysolda";
            in.motherRace = "Nord";
            in.presumedFatherName = "Taarie";
            in.presumedFatherRace = "High Elf";
            in.bioFatherName = "Ondolemar";
            in.bioFatherRace = "High Elf";
            in.hasPresumedFather = true;
            in.hasPaternitySecret = true;
            in.partnerKnowsPaternity = false;
            in.childKnowsTrueBioFather = false;
            in.hasMixedHeritage = true;
            in.chimeraTier = 1;
            in.heritagePrimaryRace = "Nord";
            in.heritageSecondaryRace = "Altmer";
            in.heritageLineageLabel = "Nord-Altmer";
            in.heritageLoreName = "Half-Altmer";

            const std::string g = BuildChildProfileGenerationGuidance(in);
            MARAS_CHECK(g.find("MIXED-HERITAGE LINEAGE (Half-Altmer)") != std::string::npos);
        }

        // 4. Discovered paternity secret: full mixed-heritage loreName emitted
        {
            ChildProfileGuidanceInput in{};
            in.stage = ChildStage::Adult;
            in.childName = "Hakon";
            in.motherName = "Camilla";
            in.motherRace = "Imperial";
            in.presumedFatherName = "Sven";
            in.presumedFatherRace = "Nord";
            in.bioFatherName = "Kharjo";
            in.bioFatherRace = "Khajiit";
            in.hasPresumedFather = true;
            in.hasPaternitySecret = true;
            in.partnerKnowsPaternity = true;
            in.childKnowsTrueBioFather = true;
            in.hasMixedHeritage = true;
            in.chimeraTier = 1;
            in.heritagePrimaryRace = "Imperial";
            in.heritageSecondaryRace = "Khajiit";
            in.heritageLineageLabel = "Imperial-Khajiit";
            in.heritageLoreName = "Ohmes-kin";

            const std::string g = BuildChildProfileGenerationGuidance(in);
            MARAS_CHECK(g.find("MIXED-HERITAGE LINEAGE (Ohmes-kin)") != std::string::npos);
        }
    }

    MARAS_TEST(DomainLineage, VanillaChildImport_SingleAndPairedParents) {
        WorldState ws{};
        StubLineageMeta meta{};
        const RefId milaRef{ 0x0001A679u };
        const BaseId milaBase{ 0x00013BA9u };
        const RefId carlottaRef{ 0x0001A678u };
        const BaseId carlottaBase{ 0x00013BA8u };
        const RefId fatherRef{ 0x0001A601u };
        const BaseId fatherBase{ 0x00013B01u };
        const RefId loverRef{ 0x0001A602u };

        meta.sexes[ActorId{ carlottaRef.raw() }] = ActorSex::Female;
        meta.sexes[ActorId{ fatherRef.raw() }] = ActorSex::Male;
        meta.baseIds[ActorId{ fatherRef.raw() }] = fatherBase;

        // 1. Single mother + child both spawned (Carlotta <-> Mila)
        {
            const auto plan = PlanVanillaChildImport(
                ws.Snapshot(),
                VanillaChildImportCandidate{
                    .childBaseId = milaBase, .childRefId = milaRef,
                    .parentABaseId = carlottaBase, .parentARefId = carlottaRef,
                    .isAdopted = false },
                meta);
            MARAS_CHECK(plan.shouldRegisterNow);
            MARAS_CHECK(!plan.shouldDeferPending);
            MARAS_CHECK_EQ(plan.guardianA, ActorId{ carlottaRef.raw() });
            MARAS_CHECK(plan.guardianB.IsNull());
            MARAS_CHECK_EQ(plan.bioMother, ActorId{ carlottaRef.raw() });
            MARAS_CHECK(plan.bioFather.IsNull());
        }

        // 2. Reversed slot order (father in slot A, mother in slot B): bio parents strictly by sex
        {
            const auto plan = PlanVanillaChildImport(
                ws.Snapshot(),
                VanillaChildImportCandidate{
                    .childBaseId = milaBase, .childRefId = milaRef,
                    .parentABaseId = fatherBase, .parentARefId = fatherRef,
                    .parentBBaseId = carlottaBase, .parentBRefId = carlottaRef,
                    .isAdopted = false },
                meta);
            MARAS_CHECK(plan.shouldRegisterNow);
            MARAS_CHECK_EQ(plan.bioMother, ActorId{ carlottaRef.raw() });
            MARAS_CHECK_EQ(plan.bioFather, ActorId{ fatherRef.raw() });
        }

        // 3. Single authored parent with Married + Lover partners: infers Married spouse deterministically
        {
            ws.relationships.Write().GetOrCreateEdge(ActorId{ carlottaRef.raw() }, ActorId{ loverRef.raw() }).status =
                RelationshipStatus::Lover;
            ws.relationships.Write().GetOrCreateEdge(ActorId{ carlottaRef.raw() }, ActorId{ fatherRef.raw() }).status =
                RelationshipStatus::Married;
            const auto plan = PlanVanillaChildImport(
                ws.Snapshot(),
                VanillaChildImportCandidate{
                    .childBaseId = milaBase, .childRefId = milaRef,
                    .parentABaseId = carlottaBase, .parentARefId = carlottaRef,
                    .isAdopted = false },
                meta);
            MARAS_CHECK(plan.shouldRegisterNow);
            MARAS_CHECK(!plan.shouldDeferPending);
            MARAS_CHECK_EQ(plan.guardianA, ActorId{ carlottaRef.raw() });
            MARAS_CHECK_EQ(plan.guardianB, ActorId{ fatherRef.raw() });
            MARAS_CHECK_EQ(plan.bioMother, ActorId{ carlottaRef.raw() });
            MARAS_CHECK_EQ(plan.bioFather, ActorId{ fatherRef.raw() });
        }

        // 4. Adopted child clears bioMother/bioFather; unknown-sex slot A doesn't steal bioMother from female slot B
        {
            const auto [adoptM, adoptF] = AssignBioParentsBySex(
                ActorId{ carlottaRef.raw() }, ActorSex::Female, ActorId{ fatherRef.raw() }, ActorSex::Male, true);
            MARAS_CHECK(adoptM.IsNull());
            MARAS_CHECK(adoptF.IsNull());

            const auto [mixM, mixF] = AssignBioParentsBySex(
                ActorId{ fatherRef.raw() }, ActorSex::Unknown, ActorId{ carlottaRef.raw() }, ActorSex::Female, false);
            MARAS_CHECK_EQ(mixM, ActorId{ carlottaRef.raw() });
            MARAS_CHECK_EQ(mixF, ActorId{ fatherRef.raw() });
        }
    }

    MARAS_TEST(DomainLineage, VanillaChildImport_DivorceAndPendingDeferral) {
        WorldState ws{};
        StubLineageMeta meta{};
        const RefId childRef{ 0x0002A001u };
        const BaseId childBase{ 0x0002B001u };
        const RefId motherRef{ 0x0002A010u };
        const BaseId motherBase{ 0x0002B010u };
        const RefId fatherRef{ 0x0002A020u };
        const BaseId fatherBase{ 0x0002B020u };

        meta.sexes[ActorId{ motherRef.raw() }] = ActorSex::Female;
        meta.sexes[ActorId{ fatherRef.raw() }] = ActorSex::Male;
        meta.sexes[ActorId{ fatherBase.raw() }] = ActorSex::Male;

        // 1. Divorced parents where parent B (father) has non-vanilla main-tier commitment (Married to Player)
        {
            auto& divorced = ws.relationships.Write().GetOrCreateEdge(
                ActorId{ motherRef.raw() }, ActorId{ fatherRef.raw() });
            divorced.status = RelationshipStatus::Divorced;
            divorced.originalStatus = RelationshipStatus::Married;

            auto& playerEdge = ws.relationships.Write().GetOrCreateEdge(
                ActorId::Player(), ActorId{ fatherRef.raw() });
            playerEdge.status = RelationshipStatus::Married;
            playerEdge.originalStatus = RelationshipStatus::Unknown;

            const auto plan = PlanVanillaChildImport(
                ws.Snapshot(),
                VanillaChildImportCandidate{
                    .childBaseId = childBase, .childRefId = childRef,
                    .parentABaseId = motherBase, .parentARefId = motherRef,
                    .parentBBaseId = fatherBase, .parentBRefId = fatherRef,
                    .isAdopted = false },
                meta);
            MARAS_CHECK(plan.shouldRegisterNow);
            MARAS_CHECK(!plan.shouldDeferPending);
            MARAS_CHECK_EQ(plan.guardianA, ActorId{ fatherRef.raw() });
            MARAS_CHECK(plan.guardianB.IsNull());
            MARAS_CHECK_EQ(plan.bioMother, ActorId{ motherRef.raw() });
            MARAS_CHECK_EQ(plan.bioFather, ActorId{ fatherRef.raw() });
        }

        // 2. Unspawned child -> deferred only (not registered yet)
        {
            const auto plan = PlanVanillaChildImport(
                ws.Snapshot(),
                VanillaChildImportCandidate{
                    .childBaseId = childBase, .childRefId = {},
                    .parentABaseId = motherBase, .parentARefId = motherRef,
                    .parentBBaseId = fatherBase, .parentBRefId = {},
                    .isAdopted = false },
                meta);
            MARAS_CHECK(!plan.shouldRegisterNow);
            MARAS_CHECK(plan.shouldDeferPending);
            MARAS_CHECK_EQ(plan.pendingEntry.childBaseId, childBase);
            MARAS_CHECK_EQ(plan.pendingEntry.parentARefId, motherRef);
            MARAS_CHECK_EQ(plan.pendingEntry.parentBBaseId, fatherBase);
            MARAS_CHECK(plan.pendingEntry.parentBRefId.IsNull());
        }

        // 3. Spawned child + spawned mother + unspawned father -> registers now AND defers pending for father
        {
            const auto plan = PlanVanillaChildImport(
                ws.Snapshot(),
                VanillaChildImportCandidate{
                    .childBaseId = childBase, .childRefId = childRef,
                    .parentABaseId = motherBase, .parentARefId = motherRef,
                    .parentBBaseId = fatherBase, .parentBRefId = {},
                    .isAdopted = false },
                meta);
            MARAS_CHECK(plan.shouldRegisterNow);
            MARAS_CHECK(plan.shouldDeferPending);
            MARAS_CHECK_EQ(plan.guardianA, ActorId{ motherRef.raw() });
            MARAS_CHECK(plan.guardianB.IsNull());
            MARAS_CHECK_EQ(plan.bioMother, ActorId{ motherRef.raw() });
            MARAS_CHECK_EQ(plan.bioFather, ActorId{ fatherBase.raw() });
            MARAS_CHECK_EQ(plan.pendingEntry.childRefId, childRef);
            MARAS_CHECK_EQ(plan.pendingEntry.parentBBaseId, fatherBase);
        }
    }

    MARAS_TEST(DomainLineage, NativeChildAutoAgingAndManualChildValidation) {
        struct SexMeta final : IActorMetadataProvider {
            std::unordered_map<std::uint32_t, ActorSex> sexes;
            ActorSex GetSex(ActorId a) const noexcept override {
                auto it = sexes.find(a.raw());
                return (it != sexes.end()) ? it->second : ActorSex::Unknown;
            }
        } meta;

        const ActorId mother{ 0x0002B001u };
        const ActorId husband{ 0x0002B002u };
        const ActorId paramour{ 0x0002B003u };
        const ActorId otherFemale{ 0x0002B004u };
        meta.sexes[mother.raw()] = ActorSex::Female;
        meta.sexes[husband.raw()] = ActorSex::Male;
        meta.sexes[paramour.raw()] = ActorSex::Male;
        meta.sexes[otherFemale.raw()] = ActorSex::Female;

        WorldState ws{};
        ws.settings.Write().nativePregnancyDays = 7;
        ws.settings.Write().nativeInfancyDays = 7;
        (void)ws.PromoteToMarried(mother, husband, 1.0f, mother, meta);

        // 1. Manual validation resolves sex regardless of argument order & flags affair with presumed father
        const auto vOk = ValidateManualChildCreation(ws.Snapshot(), paramour, mother, meta);
        MARAS_CHECK(vOk.valid);
        MARAS_CHECK_EQ(vOk.bioMother, mother);
        MARAS_CHECK_EQ(vOk.bioFather, paramour);
        MARAS_CHECK_EQ(vOk.presumedFather, husband);
        MARAS_CHECK(vOk.motherHasOtherMainPartner);
        MARAS_CHECK(vOk.isAffairConception);

        const auto vSameSex = ValidateManualChildCreation(ws.Snapshot(), mother, otherFemale, meta);
        MARAS_CHECK(!vSameSex.valid);
        MARAS_CHECK_EQ(vSameSex.error, ManualChildValidationError::SameSexBiological);

        // 2. Native auto-aging advances Unborn -> Infant -> Child and leaves FMR child untouched
        const ChildId nativeKid = ws.lineage.Write().AllocateSyntheticChildId();
        const ChildId fmrKid = ws.lineage.Write().AllocateSyntheticChildId();
        {
            ChildRecord c1{};
            c1.childId = nativeKid;
            c1.name = "NativeKid";
            c1.bioMother = mother;
            c1.bioFather = husband;
            c1.stage = ChildStage::Unborn;
            c1.conceptionTimestamp = 10.0f;
            c1.isNativeAutoAging = true;
            ws.lineage.Write().UpsertChild(c1);

            ChildRecord c2 = c1;
            c2.childId = fmrKid;
            c2.name = "FmrKid";
            c2.isNativeAutoAging = false;
            ws.lineage.Write().UpsertChild(c2);
        }

        DeterministicRng rng{ 123u };
        MARAS_CHECK(EvaluateNativeChildAutoAging(ws, 16.0f, meta, rng).empty());

        const auto birthTr = EvaluateNativeChildAutoAging(ws, 17.0f, meta, rng);
        MARAS_REQUIRE_EQ(birthTr.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(birthTr[0].childId, nativeKid);
        MARAS_CHECK_EQ(birthTr[0].toStage, ChildStage::Infant);
        MARAS_CHECK_EQ(ws.lineage.Read().FindChild(nativeKid)->stage, ChildStage::Infant);
        MARAS_CHECK(ws.lineage.Read().FindChild(nativeKid)->guardians.HasSameSet(mother, husband));
        MARAS_CHECK_EQ(ws.lineage.Read().FindChild(fmrKid)->stage, ChildStage::Unborn);

        const auto childTr = EvaluateNativeChildAutoAging(ws, 24.0f, meta, rng);
        MARAS_REQUIRE_EQ(childTr.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(childTr[0].toStage, ChildStage::Child);
        MARAS_CHECK_EQ(ws.lineage.Read().FindChild(nativeKid)->stage, ChildStage::Child);
        MARAS_CHECK_EQ(ws.lineage.Read().FindChild(nativeKid)->timestamp, 24);
        MARAS_CHECK(!ws.lineage.Read().FindChild(nativeKid)->isNativeAutoAging);

        // 2b. Multi-month native durations (e.g., 9-month 270d pregnancy + 180d infancy) are honored without 60d cap
        ws.settings.Write().nativePregnancyDays = 270;
        ws.settings.Write().nativeInfancyDays = 180;
        const ChildId longPregKid = ws.lineage.Write().AllocateSyntheticChildId();
        {
            ChildRecord lp{};
            lp.childId = longPregKid;
            lp.name = "LongPregKid";
            lp.bioMother = mother;
            lp.bioFather = husband;
            lp.stage = ChildStage::Unborn;
            lp.conceptionTimestamp = 100.0f;
            lp.isNativeAutoAging = true;
            ws.lineage.Write().UpsertChild(lp);
        }
        MARAS_CHECK(EvaluateNativeChildAutoAging(ws, 165.0f, meta, rng).empty());
        const auto longBirthTr = EvaluateNativeChildAutoAging(ws, 370.0f, meta, rng);
        MARAS_REQUIRE_EQ(longBirthTr.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(longBirthTr[0].childId, longPregKid);
        MARAS_CHECK_EQ(longBirthTr[0].toStage, ChildStage::Infant);
        MARAS_CHECK(EvaluateNativeChildAutoAging(ws, 450.0f, meta, rng).empty());
        const auto longChildTr = EvaluateNativeChildAutoAging(ws, 550.0f, meta, rng);
        MARAS_REQUIRE_EQ(longChildTr.size(), std::size_t{ 1 });
        MARAS_CHECK_EQ(longChildTr[0].childId, longPregKid);
        MARAS_CHECK_EQ(longChildTr[0].toStage, ChildStage::Child);
        ws.settings.Write().nativePregnancyDays = 7;
        ws.settings.Write().nativeInfancyDays = 7;

        // 3. Two-edge paternity secret + pre-birth Dating breakup clears stale presumedFather while keeping bioFather secret
        const ActorId datingMother{ 0x0002B005u };
        const ActorId boyfriend{ 0x0002B006u };
        meta.sexes[datingMother.raw()] = ActorSex::Female;
        meta.sexes[boyfriend.raw()] = ActorSex::Male;
        (void)ws.TransitionRelationship(datingMother, boyfriend, RelationshipStatus::Dating, 28.0f, datingMother, meta);

        const auto affairReg = ApplyRegisterUnbornChild(
            ws,
            UnbornChildRegistrationInput{
                .bioMother = datingMother,
                .bioFather = paramour,
                .conceptionTimestamp = 30.0f,
                .customName = "AffairBaby",
                .gender = 1u,
                .isNativeAutoAging = true
            },
            meta,
            &rng);
        const auto* preBirthAffair = ws.lineage.Read().FindChild(affairReg.childId);
        MARAS_REQUIRE(preBirthAffair != nullptr);
        MARAS_CHECK_EQ(preBirthAffair->presumedFather, boyfriend);
        MARAS_CHECK(preBirthAffair->paternitySecret.isSecretForPartner);
        MARAS_CHECK(preBirthAffair->paternitySecret.isSecretForBioFather);
        MARAS_CHECK(preBirthAffair->paternitySecret.isPregnancySecretForPartner);

        (void)ws.relationships.Write().EraseEdge(datingMother, boyfriend);
        const auto divBirth = EvaluateNativeChildAutoAging(ws, 38.0f, meta, rng);
        MARAS_REQUIRE_EQ(divBirth.size(), std::size_t{ 1 });
        MARAS_CHECK(!divBirth[0].evaluateAtBirth);
        const auto* postDivBirth = ws.lineage.Read().FindChild(affairReg.childId);
        MARAS_REQUIRE(postDivBirth != nullptr);
        MARAS_CHECK(postDivBirth->presumedFather.IsNull());
        MARAS_CHECK(!postDivBirth->paternitySecret.isSecretForPartner);
        MARAS_CHECK(postDivBirth->paternitySecret.isSecretForBioFather);

        // 4. Polygamous mother married to two husbands: Husband #2 child is legitimate (no false presumedFather)
        ws.settings.Write().enablePlayerPolygamy = true;
        meta.sexes[ActorId::Player().raw()] = ActorSex::Female;
        const ActorId spouse1{ 0x0002B011u };
        const ActorId spouse2{ 0x0002B012u };
        meta.sexes[spouse1.raw()] = ActorSex::Male;
        meta.sexes[spouse2.raw()] = ActorSex::Male;
        (void)ws.PromoteToMarried(ActorId::Player(), spouse1, 2.0f, ActorId::Player(), meta);
        (void)ws.PromoteToMarried(ActorId::Player(), spouse2, 3.0f, ActorId::Player(), meta);

        const auto polyVal = ValidateManualChildCreation(ws.Snapshot(), ActorId::Player(), spouse2, meta);
        MARAS_CHECK(polyVal.valid);
        MARAS_CHECK(polyVal.presumedFather.IsNull());
        MARAS_CHECK(!polyVal.motherHasOtherMainPartner);
        MARAS_CHECK(!polyVal.isAffairConception);

        const auto polyReg = ApplyRegisterUnbornChild(
            ws,
            UnbornChildRegistrationInput{
                .bioMother = ActorId::Player(),
                .bioFather = spouse2,
                .conceptionTimestamp = 40.0f,
                .initialStage = ChildStage::Unborn,
                .isNativeAutoAging = true
            },
            meta,
            &rng);
        const auto* polyChild = ws.lineage.Read().FindChild(polyReg.childId);
        MARAS_REQUIRE(polyChild != nullptr);
        MARAS_CHECK(polyChild->presumedFather.IsNull());
        MARAS_CHECK(!polyChild->paternitySecret.isSecret);
        MARAS_CHECK(polyChild->guardians.HasSameSet(ActorId::Player(), spouse2));
    }

    MARAS_TEST(DomainLineage, ChildQuestProtectionRules_VanillaAndModdedQuests) {
        ChildQuestStateSnapshot quests{};

        // 1. Babette & Helgi remain permanently protected even after all quests complete
        quests.db01Completed = true;
        quests.t01Completed = true;
        quests.da08Completed = true;
        quests.mq101Completed = true;
        quests.solitudeFreeform03Completed = true;
        quests.allowAdoptFjotraAfterQuest = true;
        const auto babette = EvaluateChildQuestProtection(true, kBabetteBaseLocalId, kBabetteRefLocalId, quests);
        MARAS_CHECK(babette.isProtected);
        MARAS_CHECK(babette.isPermanent);
        MARAS_CHECK_EQ(babette.code, ChildQuestProtectionReasonCode::BabetteDarkBrotherhood);
        const auto helgi = EvaluateChildQuestProtection(true, 0u, kHelgiRefLocalId, quests);
        MARAS_CHECK(helgi.isProtected);
        MARAS_CHECK(helgi.isPermanent);

        // 2. Aventus (DB01 Stage 0 pre-start & active -> blocked; completed -> unlocked)
        quests.db01Completed = false;
        MARAS_CHECK_EQ(
            EvaluateChildQuestProtection(true, kAventusBaseLocalId, kAventusRefLocalId, quests).code,
            ChildQuestProtectionReasonCode::AventusInnocenceLost);
        quests.db01Completed = true;
        MARAS_CHECK(!EvaluateChildQuestProtection(true, kAventusBaseLocalId, kAventusRefLocalId, quests).isProtected);

        // 3. Fjotra: pre-T01 blocked, post-T01 default blocked as Sybil, post-T01 + setting unlocked
        quests.t01Completed = false;
        quests.allowAdoptFjotraAfterQuest = true;
        MARAS_CHECK_EQ(
            EvaluateChildQuestProtection(true, kFjotraBaseLocalId, kFjotraRefLocalId, quests).code,
            ChildQuestProtectionReasonCode::FjotraHeartOfDibella);
        quests.t01Completed = true;
        quests.allowAdoptFjotraAfterQuest = false;
        MARAS_CHECK_EQ(
            EvaluateChildQuestProtection(true, kFjotraBaseLocalId, kFjotraRefLocalId, quests).code,
            ChildQuestProtectionReasonCode::FjotraSybilOfDibella);
        quests.allowAdoptFjotraAfterQuest = true;
        MARAS_CHECK(!EvaluateChildQuestProtection(true, kFjotraBaseLocalId, kFjotraRefLocalId, quests).isProtected);

        // 4. Nelkir/Frothar/Dagny (DA08), Haming (MQ101), Svari (SolitudeFreeform03), Braith/Lars (active-only)
        quests.da08Completed = false;
        quests.mq101Completed = false;
        quests.solitudeFreeform03Completed = false;
        MARAS_CHECK(EvaluateChildQuestProtection(true, kNelkirBaseLocalId, 0u, quests).isProtected);
        MARAS_CHECK(EvaluateChildQuestProtection(true, 0u, kFrotharRefLocalId, quests).isProtected);
        MARAS_CHECK(EvaluateChildQuestProtection(true, kDagnyBaseLocalId, kDagnyRefLocalId, quests).isProtected);
        MARAS_CHECK(EvaluateChildQuestProtection(true, kHamingBaseLocalId, kHamingRefLocalId, quests).isProtected);
        MARAS_CHECK(EvaluateChildQuestProtection(true, kSvariBaseLocalId, kSvariRefLocalId, quests).isProtected);
        MARAS_CHECK(!EvaluateChildQuestProtection(true, kBraithBaseLocalId, kBraithRefLocalId, quests).isProtected);
        quests.freeformWhiterun01ActiveUncompleted = true;
        MARAS_CHECK(EvaluateChildQuestProtection(true, kBraithBaseLocalId, kBraithRefLocalId, quests).isProtected);
        MARAS_CHECK(EvaluateChildQuestProtection(true, kLarsBaseLocalId, kLarsRefLocalId, quests).isProtected);

        // 5. Non-Skyrim.esm collision safety + active external mod quest alias + promoted quest filter
        MARAS_CHECK(!EvaluateChildQuestProtection(false, kBabetteBaseLocalId, kBabetteRefLocalId, quests).isProtected);
        const auto modProt = EvaluateChildQuestProtection(
            false, 0x000810u, 0x000811u, quests, "WyrmstoothIntro (Wyrmstooth.esp)", "wyrmstooth.esp|0012ab");
        MARAS_CHECK(modProt.isProtected);
        MARAS_CHECK_EQ(modProt.code, ChildQuestProtectionReasonCode::ActiveModQuest);
        MARAS_CHECK_EQ(modProt.activeQuestKey, "wyrmstooth.esp|0012ab");
        quests.protectChildrenInModdedQuests = false;
        MARAS_CHECK(!EvaluateChildQuestProtection(
                         false, 0x000810u, 0x000811u, quests, "WyrmstoothIntro (Wyrmstooth.esp)", "wyrmstooth.esp|0012ab")
                         .isProtected);
        quests.protectChildrenInModdedQuests = true;

        MARAS_CHECK(ShouldIgnorePromotedQuestForChildProtection("Skyrim.esm", "DialogueWhiterun"));
        MARAS_CHECK(ShouldIgnorePromotedQuestForChildProtection("IDE Hearthfire.esp", "aaHFChildren"));
        MARAS_CHECK(!ShouldIgnorePromotedQuestForChildProtection("AlternatePerspective.esp", "AP_HelgenIntro"));
        MARAS_CHECK_EQ(FormatCanonicalModQuestKey("AnnaNPC.esp", 0x0012ABu), "annanpc.esp|0012ab");

        // 6. Structural promoted-quest classifier: banter/ambient/VR-disabled skipped; objectives/packages/reserved protected
        PromotedModQuestCandidate banter{};
        banter.originPluginName = "AnnaNPC.esp";
        banter.questEditorId = "AnnaVanillaBanter";
        banter.isQuestEnabled = true;
        banter.isQuestRunning = true;
        banter.isQuestCompleted = false;
        banter.isStartGameEnabled = true;
        banter.hasQuestType = false;
        banter.hasObjectives = false;
        banter.aliasFoundForActor = true;
        MARAS_CHECK(!ShouldPromotedModQuestProtectChild(banter));

        // Stopped/disabled quest on Skyrim VR (IsRunning=true, IsEnabled=false) must never block
        PromotedModQuestCandidate vrStopped = banter;
        vrStopped.isQuestEnabled = false;
        vrStopped.hasObjectives = true;
        MARAS_CHECK(!ShouldPromotedModQuestProtectChild(vrStopped));

        // Alias with AI package override or Reserved/QuestObject flag protects even without objectives
        PromotedModQuestCandidate pkgControlled = banter;
        pkgControlled.aliasHasPackages = true;
        MARAS_CHECK(ShouldPromotedModQuestProtectChild(pkgControlled));

        PromotedModQuestCandidate reservedAlias = banter;
        reservedAlias.aliasIsReserved = true;
        MARAS_CHECK(ShouldPromotedModQuestProtectChild(reservedAlias));

        // Real story quest with objectives protects even when StartGameEnabled or passive alias
        PromotedModQuestCandidate storyQuest = banter;
        storyQuest.originPluginName = "Wyrmstooth.esp";
        storyQuest.questEditorId = "WTMainQuest";
        storyQuest.hasQuestType = true;
        storyQuest.hasObjectives = true;
        MARAS_CHECK(ShouldPromotedModQuestProtectChild(storyQuest));
    }

    MARAS_TEST(DomainLineage, RetiredPlacedChildSource_SkipsDuplicateVanillaScanImport) {
        const BaseId milaBase{ 0x00013BA8u };
        const RefId milaRef{ 0x0001A66Eu };
        const BaseId carlottaBase{ 0x00013BA1u };
        const RefId carlottaRef{ 0x0001A66Du };

        WorldState ws{};
        ChildRecord grownMila{};
        grownMila.childId = ChildId{ 0xFF001234u };  // Spawned Stage 4 Adult actor
        grownMila.name = "Mila Valentia";
        grownMila.stage = ChildStage::Adult;
        grownMila.bioMother = ActorId{ carlottaRef.raw() };
        grownMila.trainingSourceChildId = FormRawId{ milaRef.raw() };
        grownMila.trainingSourceBaseNpcId = FormRawId{ milaBase.raw() };
        ws.lineage.Write().UpsertChild(grownMila);

        MARAS_CHECK(ws.lineage->IsRetiredPlacedChildSource(milaRef.raw()));
        MARAS_CHECK(ws.lineage->IsRetiredPlacedChildSource(milaBase.raw()));
        MARAS_CHECK(!ws.lineage->IsRetiredPlacedChildSource(0xFF001234u));

        VanillaChildImportCandidate cand{};
        cand.childBaseId = milaBase;
        cand.childRefId = milaRef;
        cand.parentABaseId = carlottaBase;
        cand.parentARefId = carlottaRef;
        cand.isAdopted = false;

        const auto skipped = PlanVanillaChildImport(ws.Snapshot(), cand);
        MARAS_CHECK(!skipped.shouldRegisterNow);
        MARAS_CHECK(!skipped.shouldDeferPending);

        // In-place MORWHA adult upgrade (childId == milaRef, stage == Adult) is also skipped by scan import
        ws.lineage.Write().EraseChild(grownMila.childId);
        grownMila.childId = ChildId{ milaRef.raw() };
        grownMila.trainingSourceChildId = {};
        grownMila.trainingSourceBaseNpcId = {};
        ws.lineage.Write().UpsertChild(grownMila);
        MARAS_CHECK(!ws.lineage->IsRetiredPlacedChildSource(milaRef.raw()));

        const auto skippedInPlace = PlanVanillaChildImport(ws.Snapshot(), cand);
        MARAS_CHECK(!skippedInPlace.shouldRegisterNow);
        MARAS_CHECK(!skippedInPlace.shouldDeferPending);
    }

    MARAS_TEST(DomainLineage, PlanFmrChildGrowUpTarget_RecoversMissingNewbornAndAvoidsDuplicates) {
        using Domain::Lineage::FmrGrowUpTargetAction;
        using Domain::Lineage::PlanFmrChildGrowUpTarget;

        const ActorId mother{ 0x0001A697u };
        const ActorId husband{ 0x0001A698u };

        // 1. Existing "Newborn" Infant -> PromoteExistingNewborn
        {
            WorldState ws{};
            ChildRecord nb{};
            nb.childId = ChildId{ 0xFF700001u };
            nb.name = "Newborn";
            nb.stage = ChildStage::Infant;
            nb.bioMother = mother;
            ws.lineage.Write().UpsertChild(nb);

            const auto plan = PlanFmrChildGrowUpTarget(ws.Snapshot(), mother, "Freya", false);
            MARAS_CHECK_EQ(plan.action, FmrGrowUpTargetAction::PromoteExistingNewborn);
            MARAS_CHECK_EQ(plan.existingChildId, nb.childId);
        }

        // 2. Already promoted (synthetic or already re-keyed physical child) with the same name -> idempotent None
        {
            WorldState ws{};
            ChildRecord existing{};
            existing.childId = ChildId{ 0xFF700002u };
            existing.name = "Freya";
            existing.stage = ChildStage::Child;
            existing.bioMother = mother;
            ws.lineage.Write().UpsertChild(existing);

            const auto plan = PlanFmrChildGrowUpTarget(ws.Snapshot(), mother, "Freya", false);
            MARAS_CHECK_EQ(plan.action, FmrGrowUpTargetAction::None);

            WorldState wsPhysical{};
            ChildRecord spawned{};
            spawned.childId = ChildId{ 0xFF001234u };
            spawned.name = "Freya";
            spawned.stage = ChildStage::Child;
            spawned.bioMother = mother;
            wsPhysical.lineage.Write().UpsertChild(spawned);

            const auto physicalPlan = PlanFmrChildGrowUpTarget(wsPhysical.Snapshot(), mother, "freya", false);
            MARAS_CHECK_EQ(physicalPlan.action, FmrGrowUpTargetAction::None);
        }

        // 3. Missed FMR_BabyBirth but Unborn exists -> PromoteExistingUnborn
        {
            WorldState ws{};
            ChildRecord unborn{};
            unborn.childId = ChildId{ 0xFF700003u };
            unborn.name = "Unborn Child";
            unborn.stage = ChildStage::Unborn;
            unborn.bioMother = mother;
            ws.lineage.Write().UpsertChild(unborn);

            const auto plan = PlanFmrChildGrowUpTarget(ws.Snapshot(), mother, "Sven", false);
            MARAS_CHECK_EQ(plan.action, FmrGrowUpTargetAction::PromoteExistingUnborn);
            MARAS_CHECK_EQ(plan.existingChildId, unborn.childId);
        }

        // 4. Neither Newborn nor Unborn exists -> CreateFallbackChild with appropriate father
        {
            WorldState ws{};
            StubLineageMeta meta{};
            (void)ws.TransitionRelationship(
                mother, husband, RelationshipStatus::Married, 1.0f, mother, meta);

            // NPC-NPC growth without explicit fatherHint -> husband is both presumedFather and bioFather
            const auto npcNpcMarriedPlan = PlanFmrChildGrowUpTarget(ws.Snapshot(), mother, "", true);
            MARAS_CHECK_EQ(npcNpcMarriedPlan.action, FmrGrowUpTargetAction::CreateFallbackChild);
            MARAS_CHECK_EQ(npcNpcMarriedPlan.presumedFather, husband);
            MARAS_CHECK_EQ(npcNpcMarriedPlan.bioFather, husband);

            // PlayerChildAdd (!isNpcNpc) for an NPC mother married to another NPC -> Player is affair bioFather
            const auto affairPlayerChildPlan = PlanFmrChildGrowUpTarget(ws.Snapshot(), mother, "Hakon", false);
            MARAS_CHECK_EQ(affairPlayerChildPlan.action, FmrGrowUpTargetAction::CreateFallbackChild);
            MARAS_CHECK_EQ(affairPlayerChildPlan.presumedFather, husband);
            MARAS_CHECK_EQ(affairPlayerChildPlan.bioFather, ActorId::Player());

            // Unmarried NPC mother on PlayerChildAdd -> falls back to Player as bioFather
            WorldState wsSingle{};
            const auto singleNpcPlan = PlanFmrChildGrowUpTarget(wsSingle.Snapshot(), mother, "Astrid", false);
            MARAS_CHECK_EQ(singleNpcPlan.action, FmrGrowUpTargetAction::CreateFallbackChild);
            MARAS_CHECK_EQ(singleNpcPlan.bioFather, ActorId::Player());

            // Player mother with partner -> partner is presumedFather & bioFather; with no partner -> UnknownFather
            WorldState wsPlayerMarried{};
            (void)wsPlayerMarried.TransitionRelationship(
                ActorId::Player(), husband, RelationshipStatus::Married, 1.0f, ActorId::Player(), meta);
            const auto playerMarriedPlan = PlanFmrChildGrowUpTarget(
                wsPlayerMarried.Snapshot(), ActorId::Player(), "Eirik", false);
            MARAS_CHECK_EQ(playerMarriedPlan.action, FmrGrowUpTargetAction::CreateFallbackChild);
            MARAS_CHECK_EQ(playerMarriedPlan.presumedFather, husband);
            MARAS_CHECK_EQ(playerMarriedPlan.bioFather, husband);

            const auto playerMotherPlan = PlanFmrChildGrowUpTarget(
                wsSingle.Snapshot(), ActorId::Player(), "Bjorn", false);
            MARAS_CHECK_EQ(playerMotherPlan.action, FmrGrowUpTargetAction::CreateFallbackChild);
            MARAS_CHECK_EQ(playerMotherPlan.bioFather, ActorId::UnknownFather());
        }
    }

    MARAS_TEST(DomainLineage, ResolveRegisteredChildIsAdoptedPreservesGraduatedAdoptedSynthetic) {
        // Graduated adopted child (FF700xxx -> spawned adult): preserves preExistingIsAdopted == true
        MARAS_CHECK(ResolveRegisteredChildIsAdopted(
            std::nullopt, /*hasSyntheticSourceId=*/true, /*hasPreExistingSyntheticRecord=*/true,
            /*preExistingIsAdopted=*/true, /*hasAnyGuardian=*/true, /*anyGuardianIsBioParent=*/false));

        // Biological synthetic child promoted to Stage 2 / Stage 4: preserves preExistingIsAdopted == false
        // even when current custodial guardians are non-biological step-guardians
        MARAS_CHECK(!ResolveRegisteredChildIsAdopted(
            std::nullopt, /*hasSyntheticSourceId=*/true, /*hasPreExistingSyntheticRecord=*/true,
            /*preExistingIsAdopted=*/false, /*hasAnyGuardian=*/true, /*anyGuardianIsBioParent=*/false));

        // Unmatched synthetic source ID from fertility spawner defaults to biological (false)
        MARAS_CHECK(!ResolveRegisteredChildIsAdopted(
            std::nullopt, /*hasSyntheticSourceId=*/true, /*hasPreExistingSyntheticRecord=*/false,
            /*preExistingIsAdopted=*/true, /*hasAnyGuardian=*/true, /*anyGuardianIsBioParent=*/false));

        // Explicit override always wins
        MARAS_CHECK(ResolveRegisteredChildIsAdopted(true, true, true, false, false, true));
        MARAS_CHECK(!ResolveRegisteredChildIsAdopted(false, false, false, true, true, false));

        // Direct non-synthetic registration infers adoption iff guarded by non-bio parents
        MARAS_CHECK(ResolveRegisteredChildIsAdopted(std::nullopt, false, false, false, true, false));
        MARAS_CHECK(!ResolveRegisteredChildIsAdopted(std::nullopt, false, false, false, true, true));
        MARAS_CHECK(!ResolveRegisteredChildIsAdopted(std::nullopt, false, false, false, false, false));

        // Adopted orphan graduated to Stage 4 Adult: profile guidance frames adoptive upbringing and
        // omits phantom biological-parent profile inspection / biological-father impact rules
        ChildProfileGuidanceInput adoptedAdult{};
        adoptedAdult.stage = ChildStage::Adult;
        adoptedAdult.childName = "Lucia";
        adoptedAdult.raceName = "Imperial";
        adoptedAdult.isFemale = true;
        adoptedAdult.isAdopted = true;
        adoptedAdult.isBiologicalChild = false;
        adoptedAdult.hasInheritedChildhoodIdentity = true;
        adoptedAdult.guardianAName = "Leif";
        adoptedAdult.homeLocationName = "Breezehome";
        adoptedAdult.trainingLocation = "Jorrvaskr";
        adoptedAdult.trainingClassName = "Shield-Brother Vanguard";

        const std::string adoptedGuidance = BuildChildProfileGenerationGuidance(adoptedAdult);
        MARAS_CHECK(adoptedGuidance.find("who was adopted and raised in this playthrough") != std::string::npos);
        MARAS_CHECK(adoptedGuidance.find("who was born and raised in this playthrough") == std::string::npos);
        MARAS_CHECK(adoptedGuidance.find("Custodial Household Guardians (Adoptive Upbringing)**: Leif") != std::string::npos);
        MARAS_CHECK(adoptedGuidance.find("Pre-Adoption Origins & Physical Appearance (Adopted Child") != std::string::npos);
        MARAS_CHECK(adoptedGuidance.find("rendered character profiles of the biological parents below") == std::string::npos);
        MARAS_CHECK(adoptedGuidance.find("Biological Father's Impact") == std::string::npos);
    }

    MARAS_TEST(DomainLineage, PlanChildRaceFallbackPrioritizesSourceAndSavedRaceAndExcludesAdoptiveGuardians) {
        // 1. Adopted child parked/re-keyed to synthetic ID (e.g. Lucia Imperial adopted by Argonian + Altmer):
        //    resolves from trainingSourceChildId -> trainingSourceBaseNpcId -> savedRaceIndex,
        //    and NEVER falls back to adoptive guardians.
        ChildRecord adoptedLucia{};
        adoptedLucia.childId = ChildId{ 0xFF700001u };
        adoptedLucia.isAdopted = true;
        adoptedLucia.guardians.Assign(ActorId::Player(), ActorId{ 0x0001A693u });
        adoptedLucia.trainingSourceChildId = FormRawId{ 0x03003F5Eu };
        adoptedLucia.trainingSourceBaseNpcId = FormRawId{ 0x03003F5Du };
        adoptedLucia.savedRaceIndex = 4u;  // Imperial

        const auto adoptedPlan = PlanChildRaceFallback(adoptedLucia);
        MARAS_REQUIRE_EQ(adoptedPlan.sourceActorCount, 2u);
        MARAS_CHECK_EQ(adoptedPlan.sourceActorIds[0].raw(), 0x03003F5Eu);
        MARAS_CHECK_EQ(adoptedPlan.sourceActorIds[1].raw(), 0x03003F5Du);
        MARAS_CHECK_EQ(adoptedPlan.savedVanillaRaceLocalId, 0x00013744u);
        MARAS_CHECK_EQ(adoptedPlan.parentActorCount, 0u);

        // 2. Adopted child with no parked source and no savedRaceIndex still excludes adoptive guardians
        ChildRecord adoptedNoSource{};
        adoptedNoSource.childId = ChildId{ 0xFF700002u };
        adoptedNoSource.isAdopted = true;
        adoptedNoSource.guardians.Assign(ActorId::Player(), ActorId{ 0x0001A693u });
        adoptedNoSource.savedRaceIndex = 255u;

        const auto emptyAdoptedPlan = PlanChildRaceFallback(adoptedNoSource);
        MARAS_CHECK_EQ(emptyAdoptedPlan.sourceActorCount, 0u);
        MARAS_CHECK_EQ(emptyAdoptedPlan.savedVanillaRaceLocalId, 0u);
        MARAS_CHECK_EQ(emptyAdoptedPlan.parentActorCount, 0u);

        // 3. Biological child keeps bioMother -> bioFather -> deduped non-adopted guardians
        //    after sourceActorIds and savedRaceIndex, skipping UnknownFather & self
        ChildRecord bioChild{};
        bioChild.childId = ChildId{ 0xFF700003u };
        bioChild.isAdopted = false;
        bioChild.isBiologicalChild = true;
        bioChild.bioMother = ActorId{ 0x0001A697u };
        bioChild.bioFather = ActorId::UnknownFather();
        bioChild.guardians.Assign(ActorId{ 0x0001A697u }, ActorId::Player());
        bioChild.savedRaceIndex = 3u;  // High Elf

        const auto bioPlan = PlanChildRaceFallback(bioChild);
        MARAS_CHECK_EQ(bioPlan.sourceActorCount, 0u);
        MARAS_CHECK_EQ(bioPlan.savedVanillaRaceLocalId, 0x00013743u);
        MARAS_REQUIRE_EQ(bioPlan.parentActorCount, 2u);
        MARAS_CHECK_EQ(bioPlan.parentActorIds[0].raw(), 0x0001A697u);
        MARAS_CHECK_EQ(bioPlan.parentActorIds[1].raw(), Foundation::kPlayerRefRawId);

        // 4. Active undiscovered paternity secret masks bioFather and falls back to presumedFather / guardians;
        //    once discovered, bioFather is restored.
        ChildRecord secretChild{};
        secretChild.childId = ChildId{ 0xFF700004u };
        secretChild.isAdopted = false;
        secretChild.isBiologicalChild = true;
        secretChild.stage = ChildStage::Unborn;
        secretChild.bioMother = ActorId{ 0xFF001111u };
        secretChild.bioFather = ActorId{ 0x0001B07Du };       // Secret affair paramour
        secretChild.presumedFather = ActorId{ 0x0001A693u };  // Deceived husband
        secretChild.guardians.Assign(ActorId{ 0xFF001111u }, ActorId{ 0x0001A693u });
        secretChild.paternitySecret.isSecret = true;
        secretChild.paternitySecret.isSecretForPartner = true;

        const auto maskedPlan = PlanChildRaceFallback(secretChild);
        MARAS_REQUIRE_EQ(maskedPlan.parentActorCount, 2u);
        MARAS_CHECK_EQ(maskedPlan.parentActorIds[0].raw(), 0xFF001111u);
        MARAS_CHECK_EQ(maskedPlan.parentActorIds[1].raw(), 0x0001A693u);

        secretChild.paternitySecret.discoveredByPartner = true;
        const auto discoveredPlan = PlanChildRaceFallback(secretChild);
        MARAS_REQUIRE_EQ(discoveredPlan.parentActorCount, 3u);
        MARAS_CHECK_EQ(discoveredPlan.parentActorIds[0].raw(), 0xFF001111u);
        MARAS_CHECK_EQ(discoveredPlan.parentActorIds[1].raw(), 0x0001B07Du);
        MARAS_CHECK_EQ(discoveredPlan.parentActorIds[2].raw(), 0x0001A693u);
    }

}  // namespace MARAS::Tests
