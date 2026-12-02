#include "maras/engine/ChildRpgSpecBuilder.h"

#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/ChildVisualReconciler.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/FormUtils.h"
#include "maras/engine/NPCTypeDeterminer.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/engine/TrainingCatalogLoader.h"
#include "maras/foundation/StringUtils.h"
#include "maras/state/WorldStore.h"

#include <RE/B/BGSOutfit.h>
#include <RE/B/BGSPerk.h>
#include <RE/S/SpellItem.h>
#include <RE/T/TESClass.h>
#include <RE/T/TESCombatStyle.h>
#include <RE/T/TESCondition.h>
#include <RE/T/TESGlobal.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace MARAS {

    namespace {

        template <typename T>
        [[nodiscard]] T* ResolveFormKey(std::string_view rawKey, std::string_view context) {
            const std::string_view trimmed = Foundation::StringUtils::TrimView(rawKey);
            if (trimmed.empty()) {
                return nullptr;
            }
            if (trimmed.starts_with("__formData|")) {
                const auto parsed = Utils::ParseFormKey(trimmed);
                if (!parsed.isValid) {
                    return nullptr;
                }
                return Utils::LookupForm<T>(parsed.localFormID, parsed.pluginName, context);
            }
            if (const auto pipePos = trimmed.find('|'); pipePos != std::string_view::npos) {
                const std::string_view plugin = Foundation::StringUtils::TrimView(trimmed.substr(0, pipePos));
                const std::string_view hexStr = Foundation::StringUtils::TrimView(trimmed.substr(pipePos + 1));
                if (const auto formIdOpt = Utils::HexStringToFormID(hexStr); !plugin.empty() && formIdOpt.has_value()) {
                    return Utils::LookupForm<T>(*formIdOpt, plugin, context);
                }
                return nullptr;
            }
            if (const auto formIdOpt = Utils::HexStringToFormID(trimmed); formIdOpt.has_value()) {
                return RE::TESForm::LookupByID<T>(*formIdOpt);
            }
            return nullptr;
        }

        [[nodiscard]] RE::Actor* LookupActorPtr(RE::FormID formId) {
            if (formId == 0 || formId == kUnknownFatherFormID || IsSyntheticChildID(formId)) {
                return nullptr;
            }
            if (Utils::MatchesActor(formId, kPlayerFormID)) {
                return RE::PlayerCharacter::GetSingleton();
            }
            if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(formId)) {
                return actor;
            }
            return SpatialWorldIndex::GetSingleton().GetActorFromFormId(formId);
        }

        [[nodiscard]] Foundation::SocialClass GetSocialClassFromWorld(
            const State::WorldStateSnapshot& worldSnap,
            RE::FormID actorId) {
            if (const auto* prof = worldSnap.actors->Find(State::RefId{ actorId })) {
                return prof->socialClass;
            }
            return NPCTypeDeterminer::DetermineSocialClass(actorId, {});
        }

        [[nodiscard]] bool EvaluatePerkComparison(
            float lhs,
            RE::CONDITION_ITEM_DATA::OpCode op,
            float rhs) noexcept {
            switch (op) {
                case RE::CONDITION_ITEM_DATA::OpCode::kEqualTo:
                    return std::abs(lhs - rhs) < 0.001f;
                case RE::CONDITION_ITEM_DATA::OpCode::kNotEqualTo:
                    return std::abs(lhs - rhs) >= 0.001f;
                case RE::CONDITION_ITEM_DATA::OpCode::kGreaterThan:
                    return lhs > (rhs - 0.001f);
                case RE::CONDITION_ITEM_DATA::OpCode::kGreaterThanOrEqualTo:
                    return lhs >= (rhs - 0.001f);
                case RE::CONDITION_ITEM_DATA::OpCode::kLessThan:
                    return lhs < (rhs + 0.001f);
                case RE::CONDITION_ITEM_DATA::OpCode::kLessThanOrEqualTo:
                    return lhs <= (rhs + 0.001f);
                default:
                    return lhs >= (rhs - 0.001f);
            }
        }

        [[nodiscard]] bool DoesBuildMeetPerkRequirements(
            RE::Actor* actor,
            const RE::TESNPC* npc,
            const Domain::Lineage::AdultChildRpgBuild& build,
            const RE::BGSPerk* perk) {
            if (!perk) {
                return false;
            }
            const std::uint16_t actorLevel =
                (npc && npc->actorData.level > 0) ? std::max(build.effectiveLevel, npc->actorData.level)
                                                  : build.effectiveLevel;
            if (perk->data.level > 0 && actorLevel < static_cast<std::uint16_t>(perk->data.level)) {
                return false;
            }

            auto getSkillOrStat = [&](RE::ActorValue av) -> float {
                float val = 0.0f;
                const int sIdx = static_cast<int>(av) - static_cast<int>(RE::ActorValue::kOneHanded);
                if (sIdx >= 0 && sIdx < 18) {
                    val = static_cast<float>(build.skills[static_cast<std::size_t>(sIdx)]);
                    if (npc && sIdx < RE::TESNPC::Skills::kTotal) {
                        val = std::max(val, static_cast<float>(npc->playerSkills.values[sIdx]));
                    }
                } else if (av == RE::ActorValue::kHealth) {
                    val = static_cast<float>(build.health);
                } else if (av == RE::ActorValue::kMagicka) {
                    val = static_cast<float>(build.magicka);
                } else if (av == RE::ActorValue::kStamina) {
                    val = static_cast<float>(build.stamina);
                }
                if (actor) {
                    if (auto* avOwner = actor->AsActorValueOwner()) {
                        val = std::max(val, avOwner->GetBaseActorValue(av));
                        val = std::max(val, avOwner->GetActorValue(av));
                    }
                }
                return val;
            };

            bool inOrGroup = false;
            bool orGroupAccum = false;
            for (const auto* item = perk->perkConditions.head; item != nullptr; item = item->next) {
                if (item->data.object != RE::CONDITIONITEMOBJECT::kSelf) {
                    continue;
                }
                const auto fn = item->data.functionData.function.get();
                bool isRelevant = false;
                bool itemResult = true;

                const float targetVal = (item->data.flags.global && item->data.comparisonValue.g)
                                            ? item->data.comparisonValue.g->value
                                            : item->data.comparisonValue.f;

                if (fn == RE::FUNCTION_DATA::FunctionID::kGetBaseActorValue ||
                    fn == RE::FUNCTION_DATA::FunctionID::kGetActorValue ||
                    fn == RE::FUNCTION_DATA::FunctionID::kGetPermanentActorValue) {
                    const auto rawAV = static_cast<std::int32_t>(
                        reinterpret_cast<std::uintptr_t>(item->data.functionData.params[0]));
                    if (rawAV >= 0 && rawAV < static_cast<std::int32_t>(RE::ActorValue::kTotal)) {
                        isRelevant = true;
                        const float actualVal = getSkillOrStat(static_cast<RE::ActorValue>(rawAV));
                        itemResult = EvaluatePerkComparison(actualVal, item->data.flags.opCode, targetVal);
                    }
                } else if (fn == RE::FUNCTION_DATA::FunctionID::kGetLevel) {
                    isRelevant = true;
                    itemResult = EvaluatePerkComparison(
                        static_cast<float>(actorLevel), item->data.flags.opCode, targetVal);
                }

                if (!isRelevant) {
                    continue;
                }

                if (item->data.flags.isOR) {
                    inOrGroup = true;
                    orGroupAccum = orGroupAccum || itemResult;
                } else {
                    const bool groupResult = inOrGroup ? (orGroupAccum || itemResult) : itemResult;
                    inOrGroup = false;
                    orGroupAccum = false;
                    if (!groupResult) {
                        return false;
                    }
                }
            }
            if (inOrGroup && !orGroupAccum) {
                return false;
            }
            return true;
        }

        [[nodiscard]] bool IsEarlierRankInPerkChain(const RE::BGSPerk* lower, const RE::BGSPerk* higher) noexcept {
            if (!lower || !higher || lower == higher) {
                return false;
            }
            int hopGuard = 0;
            for (const RE::BGSPerk* cur = lower->nextPerk; cur != nullptr && hopGuard < 16;
                 cur = cur->nextPerk, ++hopGuard) {
                if (cur == higher) {
                    return true;
                }
            }
            return false;
        }

    }  // namespace

    std::int32_t ChildRpgSpecBuilder::ResolveTrainingClassIndex(const State::ChildRecord& record) {
        const auto& catalog = Engine::TrainingCatalogLoader::GetSingleton().GetCatalog();
        std::int32_t trainIdx = record.trainingClassIndex;
        if (!catalog.IsValidClassIndex(trainIdx) && !record.trainingLocation.empty()) {
            trainIdx = catalog.FindClassByLocation(record.trainingLocation);
        }
        if (!catalog.IsValidClassIndex(trainIdx)) {
            trainIdx = (catalog.GetClassCount() > 1) ? 1 : 0;
        }
        return catalog.IsValidClassIndex(trainIdx) ? trainIdx : -1;
    }

    RE::TESClass* ChildRpgSpecBuilder::ResolveRawPluginClass(std::int32_t classIndex) {
        const auto* spec = Engine::TrainingCatalogLoader::GetSingleton().GetCatalog().FindClass(classIndex);
        if (!spec) {
            return nullptr;
        }
        for (const auto& key : spec->classKeys) {
            if (auto* c = ResolveFormKey<RE::TESClass>(key, "adult child raw npcClass")) {
                return c;
            }
        }
        return nullptr;
    }

    Foundation::SkillType ChildRpgSpecBuilder::ResolveActorEffectiveSkillType(
        const State::WorldStateSnapshot& worldSnap,
        RE::FormID actorId) {
        if (actorId == 0 || actorId == kUnknownFatherFormID) {
            return Foundation::SkillType::Warrior;
        }
        if (Utils::MatchesActor(actorId, kPlayerFormID)) {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* avOwner = player ? player->AsActorValueOwner() : nullptr;
            if (!avOwner) {
                return Foundation::SkillType::Warrior;
            }
            const float warriorScore = avOwner->GetBaseActorValue(RE::ActorValue::kOneHanded) +
                                       avOwner->GetBaseActorValue(RE::ActorValue::kTwoHanded) +
                                       avOwner->GetBaseActorValue(RE::ActorValue::kHeavyArmor) +
                                       avOwner->GetBaseActorValue(RE::ActorValue::kBlock);
            const float mageScore = avOwner->GetBaseActorValue(RE::ActorValue::kDestruction) +
                                    avOwner->GetBaseActorValue(RE::ActorValue::kConjuration) +
                                    avOwner->GetBaseActorValue(RE::ActorValue::kRestoration) +
                                    avOwner->GetBaseActorValue(RE::ActorValue::kAlteration);
            const float rogueScore = avOwner->GetBaseActorValue(RE::ActorValue::kSneak) +
                                     avOwner->GetBaseActorValue(RE::ActorValue::kPickpocket) +
                                     avOwner->GetBaseActorValue(RE::ActorValue::kLockpicking) +
                                     avOwner->GetBaseActorValue(RE::ActorValue::kLightArmor);
            const float rangerScore = avOwner->GetBaseActorValue(RE::ActorValue::kArchery) * 2.0f +
                                      avOwner->GetBaseActorValue(RE::ActorValue::kLightArmor) +
                                      avOwner->GetBaseActorValue(RE::ActorValue::kSneak);
            const float craftScore = avOwner->GetBaseActorValue(RE::ActorValue::kSmithing) +
                                     avOwner->GetBaseActorValue(RE::ActorValue::kEnchanting) +
                                     avOwner->GetBaseActorValue(RE::ActorValue::kAlchemy) * 1.5f;
            const float oratorScore = avOwner->GetBaseActorValue(RE::ActorValue::kSpeech) * 2.0f +
                                      avOwner->GetBaseActorValue(RE::ActorValue::kIllusion) * 1.5f;

            Foundation::SkillType bestType = Foundation::SkillType::Warrior;
            float bestScore = warriorScore;
            auto checkCandidate = [&](Foundation::SkillType candidate, float score) {
                if (score > bestScore) {
                    bestScore = score;
                    bestType = candidate;
                }
            };
            checkCandidate(Foundation::SkillType::Mage, mageScore);
            checkCandidate(Foundation::SkillType::Rogue, rogueScore);
            checkCandidate(Foundation::SkillType::Ranger, rangerScore);
            checkCandidate(Foundation::SkillType::Craftsman, craftScore);
            checkCandidate(Foundation::SkillType::Orator, oratorScore);
            return bestType;
        }
        if (const auto* prof = worldSnap.actors->Find(State::RefId{ actorId })) {
            return prof->skillType;
        }
        return NPCTypeDeterminer::DetermineSkillType(actorId, {});
    }

    std::uint16_t ChildRpgSpecBuilder::GetEffectiveChildLevel() {
        auto* player = RE::PlayerCharacter::GetSingleton();
        const std::uint16_t playerLevel = player ? player->GetLevel() : 10u;
        return Domain::Lineage::ComputeEffectiveChildLevel(playerLevel);
    }

    State::ActorProfileRecord ChildRpgSpecBuilder::BuildAdultActorProfile(
        const State::WorldStateSnapshot& worldSnap,
        const State::ChildRecord& record,
        RE::FormID childId,
        RE::FormID baseNpcId) {
        Foundation::SocialClass inheritedSocialClass = Foundation::SocialClass::Poverty;
        bool foundGuardian = false;
        Foundation::SkillType guardianFallbackSkillType = Foundation::SkillType::Warrior;

        for (const RE::FormID gId : { record.guardians.slotA.raw(), record.guardians.slotB.raw() }) {
            if (gId == 0) {
                continue;
            }
            Foundation::SocialClass gSocialClass = Foundation::SocialClass::Middle;
            if (Utils::MatchesActor(gId, kPlayerFormID)) {
                gSocialClass = (!worldSnap.household->AllHouses().empty())
                                   ? Foundation::SocialClass::Wealthy
                                   : Foundation::SocialClass::Middle;
            } else {
                gSocialClass = GetSocialClassFromWorld(worldSnap, gId);
            }

            if (!foundGuardian ||
                Domain::Lineage::GetSocialClassRankOrder(gSocialClass) >
                    Domain::Lineage::GetSocialClassRankOrder(inheritedSocialClass)) {
                inheritedSocialClass = gSocialClass;
            }
            if (!foundGuardian) {
                guardianFallbackSkillType = ResolveActorEffectiveSkillType(worldSnap, gId);
            }
            foundGuardian = true;
        }

        const auto& catalog = Engine::TrainingCatalogLoader::GetSingleton().GetCatalog();
        const std::int32_t trainIdx = ResolveTrainingClassIndex(record);
        const auto* classSpec = catalog.FindClass(trainIdx);
        const Foundation::SkillType childSkillType =
            (catalog.IsValidClassIndex(record.trainingClassIndex) && classSpec)
                ? classSpec->mappedSkillType
                : guardianFallbackSkillType;
        const Foundation::Temperament childTemperament =
            NPCTypeDeterminer::ComputeTemperament(inheritedSocialClass, childSkillType);

        State::ActorProfileRecord profileRec{};
        if (const auto* existingProf = worldSnap.actors->Find(State::RefId{ childId })) {
            profileRec = *existingProf;
        }
        profileRec.refId = State::RefId{ childId };
        profileRec.baseId = State::BaseId{ baseNpcId };
        profileRec.socialClass = inheritedSocialClass;
        profileRec.skillType = childSkillType;
        profileRec.temperament = childTemperament;
        profileRec.isRegisteredAdult = true;
        return profileRec;
    }

    Domain::Lineage::AdultChildRpgBuild ChildRpgSpecBuilder::ComputeAdultRpgBuild(
        const State::WorldStateSnapshot& worldSnap,
        const State::ChildRecord& record,
        const RE::TESRace* childRace) {
        Domain::Lineage::AdultChildRpgInput in{};
        auto* player = RE::PlayerCharacter::GetSingleton();
        in.playerLevel = player ? player->GetLevel() : 10u;

        if (childRace) {
            for (const auto& boost : childRace->data.skillBoosts) {
                const int sIdx = static_cast<int>(boost.skill.get()) - static_cast<int>(RE::ActorValue::kOneHanded);
                if (sIdx >= 0 && sIdx < 18) {
                    in.racialSkillBoosts[static_cast<std::size_t>(sIdx)] += static_cast<float>(boost.bonus);
                }
            }
        }

        in.bioSkillBonuses = record.bioSkillBonuses;
        in.guardianSkillBonuses = record.guardianSkillBonuses;
        in.hasBeastblood = record.hasBeastblood;

        const auto& catalog = Engine::TrainingCatalogLoader::GetSingleton().GetCatalog();
        const std::int32_t trainIdx = ResolveTrainingClassIndex(record);
        const auto* classSpec = catalog.FindClass(trainIdx);
        if (classSpec) {
            in.classSkills = classSpec->skills;
            in.classHmsWeights = classSpec->hmsWeights;
            in.classMinConfidence = classSpec->minConfidence;
            in.classMoralityOverride = classSpec->moralityOverride;
        }

        if (const auto* chosenBlessing = catalog.FindDaedricBlessingById(record.daedricBlessingId)) {
            in.daedricSkills = chosenBlessing->skills;
            in.daedricBonusHealth = chosenBlessing->bonusHealth;
            in.daedricBonusMagicka = chosenBlessing->bonusMagicka;
            in.daedricBonusStamina = chosenBlessing->bonusStamina;
        }

        std::vector<Foundation::SkillType> bioTypes;
        bioTypes.reserve(2);
        for (const RE::FormID bioParentId : { record.bioMother.raw(), record.bioFather.raw() }) {
            if (bioParentId == 0 || bioParentId == kUnknownFatherFormID) {
                continue;
            }
            bioTypes.push_back(ResolveActorEffectiveSkillType(worldSnap, bioParentId));
        }
        in.bioParentSkillTypes = bioTypes;

        std::vector<float> guardConfs;
        std::vector<float> guardMorals;
        guardConfs.reserve(2);
        guardMorals.reserve(2);
        for (const RE::FormID gId : { record.guardians.slotA.raw(), record.guardians.slotB.raw() }) {
            if (gId == 0 || Utils::MatchesActor(gId, kPlayerFormID)) {
                continue;
            }
            if (auto* gActor = LookupActorPtr(gId)) {
                if (auto* gAV = gActor->AsActorValueOwner()) {
                    guardConfs.push_back(gAV->GetBaseActorValue(RE::ActorValue::kConfidence));
                    guardMorals.push_back(gAV->GetBaseActorValue(RE::ActorValue::kMorality));
                }
            }
        }
        in.guardianConfidences = guardConfs;
        in.guardianMoralities = guardMorals;

        return Domain::Lineage::ComputeAdultChildRpgBuild(in);
    }

    std::vector<RE::BGSPerk*> ChildRpgSpecBuilder::CollectQualifiedAdultPerks(
        RE::Actor* actor,
        const RE::TESNPC* npc,
        const Domain::Lineage::AdultChildRpgBuild& build,
        const State::ChildRecord& record,
        std::size_t* outQualifiedClassCount,
        std::size_t* outTotalClassCount,
        std::size_t* outBlessingCount) {
        const auto& catalog = Engine::TrainingCatalogLoader::GetSingleton().GetCatalog();
        const std::int32_t trainIdx = ResolveTrainingClassIndex(record);

        std::vector<RE::BGSPerk*> qualifiedPerks;
        qualifiedPerks.reserve(24);
        auto addUnique = [&](RE::BGSPerk* perk) {
            if (!perk) return;
            if (std::find(qualifiedPerks.begin(), qualifiedPerks.end(), perk) == qualifiedPerks.end()) {
                qualifiedPerks.push_back(perk);
            }
        };

        const auto allClassPerks = ChildVisualReconciler::GetSingleton().GetClassPerks(trainIdx);
        for (auto* perk : allClassPerks) {
            if (DoesBuildMeetPerkRequirements(actor, npc, build, perk)) {
                addUnique(perk);
            }
        }
        const std::size_t qualifiedClassCount = qualifiedPerks.size();

        if (const auto* chosenBlessing = catalog.FindDaedricBlessingById(record.daedricBlessingId)) {
            for (const auto& pkKey : chosenBlessing->perkKeys) {
                if (auto* perk = ResolveFormKey<RE::BGSPerk>(pkKey, "Daedric blessing perk")) {
                    addUnique(perk);
                }
            }
        }
        const std::size_t blessingCount = qualifiedPerks.size() - qualifiedClassCount;

        if (outQualifiedClassCount) *outQualifiedClassCount = qualifiedClassCount;
        if (outTotalClassCount) *outTotalClassCount = allClassPerks.size();
        if (outBlessingCount) *outBlessingCount = blessingCount;

        std::vector<RE::BGSPerk*> activeTargetPerks;
        activeTargetPerks.reserve(qualifiedPerks.size());
        for (auto* candidate : qualifiedPerks) {
            bool superseded = false;
            for (auto* other : qualifiedPerks) {
                if (IsEarlierRankInPerkChain(candidate, other)) {
                    superseded = true;
                    break;
                }
            }
            if (!superseded) {
                activeTargetPerks.push_back(candidate);
            }
        }
        return activeTargetPerks;
    }

    std::vector<RE::SpellItem*> ChildRpgSpecBuilder::CollectAdultSpells(
        const State::ChildRecord& record,
        std::size_t* outClassCount,
        std::size_t* outDaedricCount) {
        const auto& catalog = Engine::TrainingCatalogLoader::GetSingleton().GetCatalog();
        const std::int32_t trainIdx = ResolveTrainingClassIndex(record);

        std::vector<RE::SpellItem*> spells;
        auto addUnique = [&](RE::SpellItem* sp) -> bool {
            if (!sp) return false;
            if (std::find(spells.begin(), spells.end(), sp) != spells.end()) {
                return false;
            }
            spells.push_back(sp);
            return true;
        };

        std::size_t classAdded = 0;
        for (auto* sp : ChildVisualReconciler::GetSingleton().GetClassSpells(trainIdx)) {
            if (addUnique(sp)) {
                ++classAdded;
            }
        }

        std::size_t daedricAdded = 0;
        if (const auto* chosenBlessing = catalog.FindDaedricBlessingById(record.daedricBlessingId)) {
            for (const auto& spKey : chosenBlessing->spellKeys) {
                if (auto* sp = ResolveFormKey<RE::SpellItem>(spKey, "Daedric blessing spell")) {
                    if (addUnique(sp)) {
                        ++daedricAdded;
                    }
                }
            }
        }

        if (record.hasBeastblood) {
            auto& fc = FormCache::GetSingleton();
            (void)addUnique(fc.GetWerewolfImmunitySpell());
            (void)addUnique(fc.GetWerewolfChangeSpell());
        }

        if (outClassCount) *outClassCount = classAdded;
        if (outDaedricCount) *outDaedricCount = daedricAdded;
        return spells;
    }

    std::vector<MorwhaFactionRankSpec> ChildRpgSpecBuilder::CollectMorwhaAdultFactions(
        const State::ChildRecord& record) {
        std::vector<MorwhaFactionRankSpec> out;
        auto& fc = FormCache::GetSingleton();

        if (auto* fac = fc.GetPotentialFollowerFaction()) {
            out.push_back({ fac->GetFormID(), 0 });
        }
        if (auto* fac = fc.GetCurrentFollowerFaction()) {
            out.push_back({ fac->GetFormID(), -1 });
        }
        if (record.hasBeastblood) {
            if (auto* fac = fc.GetPlayerWerewolfFaction()) {
                out.push_back({ fac->GetFormID(), 0 });
            }
            const auto& catalog = Engine::TrainingCatalogLoader::GetSingleton().GetCatalog();
            const std::int32_t trainIdx = ResolveTrainingClassIndex(record);
            if (const auto* classSpec = catalog.FindClass(trainIdx)) {
                const std::string lowerId = Foundation::StringUtils::ToLowerStd(classSpec->id);
                if (lowerId == "pack_berserker") {
                    if (auto* fac = fc.GetCompanionsCircleFaction()) {
                        out.push_back({ fac->GetFormID(), 0 });
                    }
                } else if (lowerId == "pack_hunter") {
                    if (auto* fac = fc.GetFrostmoonWerewolvesFaction()) {
                        out.push_back({ fac->GetFormID(), 0 });
                    }
                }
            }
        }
        return out;
    }

    void ChildRpgSpecBuilder::BuildMorwhaAdultSpawnSpecs(
        const State::WorldStateSnapshot& worldSnap,
        const State::ChildRecord& record,
        const RE::TESRace* expectedRace,
        MorwhaArchetypeSpec& outArchetype,
        MorwhaAiSpec& outAi,
        MorwhaStatsSpec& outStats,
        Domain::Lineage::AdultChildRpgBuild* outBuild) {
        const std::int32_t trainIdx = ResolveTrainingClassIndex(record);
        auto& reconciler = ChildVisualReconciler::GetSingleton();

        outArchetype = {};
        if (auto* rawClass = ResolveRawPluginClass(trainIdx)) {
            outArchetype.npcClassFormId = rawClass->GetFormID();
        }
        if (auto* cs = reconciler.GetCombatStyle(trainIdx)) {
            outArchetype.combatStyleFormId = cs->GetFormID();
        }
        if (auto* outfit = reconciler.GetClassOutfit(trainIdx)) {
            outArchetype.defaultOutfitFormId = outfit->GetFormID();
        }
        outArchetype.sleepOutfitFormId = kMorwhaClearFormId;
        outArchetype.voiceTypeFormId = 0;  // Let MORWHA pick sex-checked YoungAdult voice automatically.

        const auto build = ComputeAdultRpgBuild(worldSnap, record, expectedRace);
        if (outBuild) {
            *outBuild = build;
        }

        outAi = {};
        outAi.aggression = static_cast<std::int8_t>(build.aggression);
        outAi.confidence = static_cast<std::int8_t>(build.confidence);
        outAi.assistance = static_cast<std::int8_t>(build.assistance);
        outAi.morality = static_cast<std::int8_t>(build.morality);
        outAi.isProtected = 1;
        outAi.isEssential = 0;

        outStats = {};
        outStats.level = build.effectiveLevel;
        outStats.autoCalcStats = 0;
        outStats.pcLevelMult = 0;
        outStats.health = build.health;
        outStats.magicka = build.magicka;
        outStats.stamina = build.stamina;
        outStats.skills = build.skills;
        outStats.replacePerks = true;
        outStats.replaceSpells = true;
        outStats.replaceFactions = false;

        const auto perks = CollectQualifiedAdultPerks(nullptr, nullptr, build, record);
        outStats.perkFormIds.reserve(perks.size());
        for (auto* pk : perks) {
            if (pk) outStats.perkFormIds.push_back(pk->GetFormID());
        }

        const auto spells = CollectAdultSpells(record);
        outStats.spellFormIds.reserve(spells.size());
        for (auto* sp : spells) {
            if (sp) outStats.spellFormIds.push_back(sp->GetFormID());
        }

        outStats.factions = CollectMorwhaAdultFactions(record);
    }

    bool ChildRpgSpecBuilder::SyncMorwhaAdultStatsAndPerks(
        RE::Actor* actor,
        State::ChildRecord& record,
        bool forceSync) {
        if (!actor || record.stage != State::ChildStage::Adult || record.childId.IsSynthetic()) {
            return false;
        }
        const std::uint16_t targetLevel = GetEffectiveChildLevel();
        if (!forceSync && record.lastAppliedLevel == targetLevel) {
            return false;
        }

        const auto worldSnap = State::WorldStore::GetSingleton().Snapshot();
        const RE::TESRace* race = actor->GetRace();
        if (!race) {
            if (auto* npc = actor->GetActorBase()) {
                race = npc->race;
            }
        }
        const auto build = ComputeAdultRpgBuild(*worldSnap, record, race);

        std::size_t qualifiedClassPerks = 0;
        std::size_t totalClassPerks = 0;
        std::size_t blessingPerks = 0;
        const auto perks = CollectQualifiedAdultPerks(
            actor, actor->GetActorBase(), build, record,
            &qualifiedClassPerks, &totalClassPerks, &blessingPerks);

        MorwhaStatsSpec stats{};
        stats.level = build.effectiveLevel;
        stats.autoCalcStats = 0;
        stats.pcLevelMult = 0;
        stats.health = build.health;
        stats.magicka = build.magicka;
        stats.stamina = build.stamina;
        stats.skills = build.skills;
        stats.replacePerks = true;
        stats.replaceSpells = false;
        stats.replaceFactions = false;
        stats.perkFormIds.reserve(perks.size());
        for (auto* pk : perks) {
            if (pk) stats.perkFormIds.push_back(pk->GetFormID());
        }

        MorwhaUpdateRequest req{};
        req.targetActorFormId = actor->GetFormID();
        req.stats = std::move(stats);

        const std::uint16_t prevLevel = record.lastAppliedLevel;
        const bool ok = MorwhaIntegrationService::GetSingleton().UpdateMortal(req);
        if (ok) {
            record.lastAppliedLevel = build.effectiveLevel;
            MARAS_LOG_INFO(
                "[ChildTraining] Synced MORWHA adult child {:08X} ('{}') lv {} -> {}: HMS={}/{}/{}, perks={} ({}/{} class + {} Daedric)",
                actor->GetFormID(), record.name, prevLevel, build.effectiveLevel,
                build.health, build.magicka, build.stamina,
                perks.size(), qualifiedClassPerks, totalClassPerks, blessingPerks);
        } else {
            MARAS_LOG_WARN(
                "[ChildTraining] MORWHA UpdateMortal failed while syncing stats/perks for adult child {:08X} ('{}')",
                actor->GetFormID(), record.name);
        }
        return ok;
    }

}  // namespace MARAS
