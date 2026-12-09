#include "maras/app/IdeHearthfireBridge.h"

#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/IdeHearthfireRuntimePatch.h"
#include "maras/foundation/StringUtils.h"

#include <RE/B/BGSBaseAlias.h>
#include <RE/B/BGSRefAlias.h>

#include <cmath>
#include <cstdint>

namespace MARAS::App {

    namespace {

        // Alias IDs on aaHFChildren (000800:IDE Hearthfire.esp)
        constexpr std::uint32_t kIdeSpouseAliasId = 9u;
        constexpr std::uint32_t kIdeEventChild1AliasId = 26u;
        constexpr std::uint32_t kIdeEventChild2AliasId = 27u;

        // Alias ID on aaHFSceneAdoptCritter (000004:IDE Hearthfire.esp)
        constexpr std::uint32_t kIdeAdoptCritterSpouseAliasId = 0u;

        // Max exterior distance between child and Serana for aaHFSceneAdoptCritter
        constexpr float kIdeAdoptCritterMaxExteriorDistSq = 2500.0f * 2500.0f;

        [[nodiscard]] bool IsQuestActuallyRunning(const RE::TESQuest* quest) noexcept {
            // CommonLibVR's TESQuest::IsRunning() omits IsEnabled() and returns true for stopped quests.
            return quest != nullptr && quest->IsEnabled() && quest->IsRunning();
        }

        [[nodiscard]] bool HasVanillaChildVoice(RE::Actor* actor) noexcept {
            if (!actor) {
                return false;
            }
            auto& fc = FormCache::GetSingleton();
            auto* maleVoice = fc.GetMaleChildVoiceType();
            auto* femaleVoice = fc.GetFemaleChildVoiceType();
            if (!maleVoice && !femaleVoice) {
                return false;
            }
            auto* base = actor->GetActorBase();
            auto* vt = base ? base->GetVoiceType() : nullptr;
            if (!vt) {
                return false;
            }
            return vt == maleVoice || vt == femaleVoice;
        }

        [[nodiscard]] bool IsSameHouseOrNearbyExterior(RE::Actor* a, RE::Actor* b) noexcept {
            if (!a || !b) {
                return false;
            }
            auto* cellA = a->GetParentCell();
            auto* cellB = b->GetParentCell();
            if (!cellA || !cellB) {
                return false;
            }
            if (cellA->IsInteriorCell() || cellB->IsInteriorCell()) {
                return cellA == cellB;
            }
            if (a->GetWorldspace() != b->GetWorldspace()) {
                return false;
            }
            return a->GetPosition().GetSquaredDistance(b->GetPosition()) <= kIdeAdoptCritterMaxExteriorDistSq;
        }

        void ForceQuestActorAlias(RE::TESQuest* quest, std::uint32_t aliasId, RE::Actor* actor) {
            if (!quest || !actor || actor->IsDeleted()) {
                return;
            }
            quest->ForceRefIntoAlias(aliasId, actor);
        }

        [[nodiscard]] std::uint32_t ResolveQuestAliasIdByName(
            const RE::TESQuest* quest,
            std::string_view name,
            std::uint32_t fallbackId) noexcept {
            if (!quest) {
                return fallbackId;
            }
            for (const auto* alias : quest->aliases) {
                if (alias && alias->aliasName.c_str() &&
                    Foundation::StringUtils::CaseInsensitiveEquals(alias->aliasName.c_str(), name)) {
                    return alias->aliasID;
                }
            }
            return fallbackId;
        }

    }  // namespace

    Domain::Household::IdeHearthfireInput IdeHearthfireBridge::BuildForcegreetInput(
        const State::WorldStateSnapshot& snap,
        Foundation::HouseId houseId) {
        Domain::Household::IdeHearthfireInput input{};
        auto& fc = FormCache::GetSingleton();
        if (!fc.HasIdeHearthfire() || !snap.household) {
            return input;
        }

        auto* childrenQuest = fc.GetIdeHearthfireChildrenQuest();
        if (!IsQuestActuallyRunning(childrenQuest)) {
            return input;
        }

        input.enabled = true;
        if (auto* cdGlobal = fc.GetIdeHearthfireQuestioningOverused()) {
            input.questioningOverused = static_cast<std::int32_t>(std::lround(cdGlobal->value));
        }

        auto* pensiveFac = fc.GetIdeHearthfirePensiveFaction();
        auto* curiousFac = fc.GetIdeHearthfireCuriousFaction();

        for (const auto& [cid, st] : snap.household->AllChildStates()) {
            if (cid.IsNull() || cid.IsSynthetic()) {
                continue;
            }
            if (snap.lineage) {
                if (const auto* rec = snap.lineage->FindChild(cid);
                    rec != nullptr && rec->stage != Foundation::ChildStage::Child) {
                    continue;
                }
            }
            const Foundation::HouseId effectiveHouse = !st.currentHouseId.IsNull()
                                                           ? st.currentHouseId
                                                           : snap.household->GetTenantHouse(cid.raw());
            if (!houseId.IsNull() && effectiveHouse != houseId) {
                continue;
            }

            auto* actor = RE::TESForm::LookupByID<RE::Actor>(cid.raw());
            if (!actor || actor->IsDeleted() || actor->IsDead() || actor->IsDisabled()) {
                continue;
            }

            Domain::Household::IdeHearthfireChildMeta meta{};
            meta.childId = cid;
            meta.hasVanillaChildVoice = HasVanillaChildVoice(actor);
            meta.isPensive = pensiveFac && actor->IsInFaction(pensiveFac);
            meta.isCurious = curiousFac && actor->IsInFaction(curiousFac);
            input.childMeta.push_back(meta);
        }

        return input;
    }

    void IdeHearthfireBridge::SyncHouseSpouseAlias(
        const State::WorldStateSnapshot& snap,
        Foundation::HouseId houseId) {
        auto& fc = FormCache::GetSingleton();
        if (!fc.HasIdeHearthfire()) {
            return;
        }
        auto* childrenQuest = fc.GetIdeHearthfireChildrenQuest();
        if (!IsQuestActuallyRunning(childrenQuest)) {
            return;
        }

        const Foundation::ActorId spouseId = Domain::Household::SelectIdeHearthfireHouseSpouse(snap, houseId);
        if (spouseId.IsNull()) {
            return;
        }

        auto* spouseActor = RE::TESForm::LookupByID<RE::Actor>(spouseId.raw());
        if (!spouseActor || spouseActor->IsDeleted() || spouseActor->IsDead()) {
            return;
        }

        const std::uint32_t spouseAliasId =
            ResolveQuestAliasIdByName(childrenQuest, "Spouse", kIdeSpouseAliasId);
        ForceQuestActorAlias(childrenQuest, spouseAliasId, spouseActor);
        MARAS_LOG_DEBUG(
            "[IdeHearthfireBridge] Synced aaHFChildren Spouse alias to {:08X} ({}) for house {:08X}",
            spouseId.raw(), spouseActor->GetName(), houseId.raw());
    }

    void IdeHearthfireBridge::ApplyForcegreetPlan(
        const State::WorldStateSnapshot& snap,
        Foundation::HouseId houseId,
        const Domain::Household::ForcegreetSelectionPlan& plan) {
        auto& fc = FormCache::GetSingleton();
        if (!fc.HasIdeHearthfire()) {
            return;
        }

        SyncHouseSpouseAlias(snap, houseId);
        Engine::IdeHearthfireRuntimePatch::GetSingleton().SyncPlayerChildCount(snap);

        auto* childrenQuest = fc.GetIdeHearthfireChildrenQuest();
        if (!IsQuestActuallyRunning(childrenQuest)) {
            return;
        }

        if (plan.nextIdeQuestioningOverused.has_value()) {
            if (auto* cdGlobal = fc.GetIdeHearthfireQuestioningOverused()) {
                cdGlobal->value = static_cast<float>(*plan.nextIdeQuestioningOverused);
            }
        }

        if (plan.eventNumber < 14 || plan.eventNumber > 17) {
            return;
        }

        auto* child1 = !plan.sceneChild1.IsNull()
                           ? RE::TESForm::LookupByID<RE::Actor>(plan.sceneChild1.raw())
                           : nullptr;
        auto* child2 = !plan.sceneChild2.IsNull()
                           ? RE::TESForm::LookupByID<RE::Actor>(plan.sceneChild2.raw())
                           : nullptr;

        const std::uint32_t eventChild1AliasId =
            ResolveQuestAliasIdByName(childrenQuest, "EventChild1", kIdeEventChild1AliasId);
        const std::uint32_t eventChild2AliasId =
            ResolveQuestAliasIdByName(childrenQuest, "EventChild2", kIdeEventChild2AliasId);

        if (child1 && !child1->IsDeleted()) {
            ForceQuestActorAlias(childrenQuest, eventChild1AliasId, child1);
        }
        if ((plan.eventNumber == 16 || plan.eventNumber == 17) && child2 && !child2->IsDeleted()) {
            ForceQuestActorAlias(childrenQuest, eventChild2AliasId, child2);
        }

        MARAS_LOG_DEBUG(
            "[IdeHearthfireBridge] Applied IDE forcegreet event {} for house {:08X} (EventChild1={:08X}, EventChild2={:08X}, nextQuestioningCD={})",
            plan.eventNumber,
            houseId.raw(),
            plan.sceneChild1.raw(),
            plan.sceneChild2.raw(),
            plan.nextIdeQuestioningOverused.has_value() ? *plan.nextIdeQuestioningOverused : -1);
    }

    void IdeHearthfireBridge::TryStartAdoptCritterScene(
        const State::WorldStateSnapshot& snap,
        RE::Actor* child) {
        auto& fc = FormCache::GetSingleton();
        if (!child || !fc.HasIdeHearthfire() || !snap.relationships) {
            return;
        }

        auto* critterQuest = fc.GetIdeHearthfireAdoptCritterQuest();
        auto* serana = fc.GetDawnguardSeranaRef();
        if (!critterQuest || IsQuestActuallyRunning(critterQuest) || !serana ||
            serana->IsDeleted() || serana->IsDead() || serana->IsDisabled()) {
            return;
        }

        const Foundation::ActorId seranaId{ serana->GetFormID() };
        if (snap.deceased && snap.deceased->IsDeceased(seranaId)) {
            return;
        }
        if (snap.relationships->GetStatus(seranaId, Foundation::ActorId::Player()) !=
            Foundation::RelationshipStatus::Married) {
            return;
        }
        if (!IsSameHouseOrNearbyExterior(child, serana)) {
            return;
        }

        // aaHFSceneAdoptCritter Alias 0 (Spouse) defaults to External(RelationshipMarriageFIN:0), which can be
        // empty under M.A.R.A.S polygamy/custom marriages. Only override its fill data if it still points at
        // RelationshipMarriageFIN (or our previous kForced), preserving any future IDE update that switches it
        // to UniqueActor or another fill mode.
        auto* marriageFinQuest = fc.GetRelationshipMarriageFinQuest();
        const std::uint32_t adoptCritterSpouseAliasId =
            ResolveQuestAliasIdByName(critterQuest, "Spouse", kIdeAdoptCritterSpouseAliasId);
        for (auto* baseAlias : critterQuest->aliases) {
            auto* refAlias = skyrim_cast<RE::BGSRefAlias*>(baseAlias);
            if (refAlias && refAlias->aliasID == adoptCritterSpouseAliasId) {
                const bool isExternalMarriageFin =
                    refAlias->fillType.get() == RE::BGSBaseAlias::FILL_TYPE::kFromExternal &&
                    (!marriageFinQuest || refAlias->fillData.fromExternal.externalQuest == marriageFinQuest);
                const bool isAlreadyForced =
                    refAlias->fillType.get() == RE::BGSBaseAlias::FILL_TYPE::kForced;
                if (isExternalMarriageFin || isAlreadyForced) {
                    refAlias->fillType = RE::BGSBaseAlias::FILL_TYPE::kForced;
                    refAlias->fillData.forced.forcedRef = serana->CreateRefHandle();
                }
                break;
            }
        }

        const bool started = critterQuest->Start();
        MARAS_LOG_DEBUG(
            "[IdeHearthfireBridge] Started aaHFSceneAdoptCritter ({:08X}) for Serana {:08X} near child {:08X}: started={}",
            critterQuest->GetFormID(), serana->GetFormID(), child->GetFormID(), started);
    }

}  // namespace MARAS::App
