#include "maras/engine/ActorEngineUtils.h"

#include "maras/engine/ActorService.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FactionReconciler.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/FormUtils.h"
#include "maras/engine/PackageReconciler.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/foundation/StringUtils.h"
#include "maras/state/SpatialActorSnapshot.h"

#include <RE/A/AIProcess.h>
#include <RE/B/BGSRelationship.h>
#include <RE/B/BSExtraData.h>
#include <RE/E/ExtraFactionChanges.h>
#include <RE/E/ExtraLinkedRef.h>
#include <RE/P/PackageLocation.h>
#include <RE/T/TESPackage.h>
#include <REL/Relocation.h>

#include <format>
#include <numbers>
#include <unordered_set>

namespace MARAS::Utils {

    namespace {

        constexpr RE::FormID kSiblingsAssocFormID = 0x000142C5;
        constexpr RE::FormID kParentChildAssocFormID = 0x000142C6;
        constexpr RE::FormID kAuntUncleAssocFormID = 0x000142C7;
        constexpr RE::FormID kCousinsAssocFormID = 0x000142C8;
        constexpr RE::FormID kGrandparentGrandchildAssocFormID = 0x0001E803;
        constexpr RE::FormID kGrandAuntUncleAssocFormID = 0x0001E80B;
        constexpr RE::FormID kGreatGrandparentAssocFormID = 0x0001E90B;

        [[nodiscard]] bool PlayerBaseHasVanillaParent(
            RE::TESDataHandler* dataHandler,
            const RE::TESNPC* playerBase) noexcept {
            if (!dataHandler || !playerBase) {
                return false;
            }
            static const bool s_hasParent = [&]() noexcept -> bool {
                for (const auto* rel : dataHandler->GetFormArray<RE::BGSRelationship>()) {
                    if (rel && rel->assocType &&
                        rel->assocType->GetFormID() == kParentChildAssocFormID &&
                        rel->npc2 == playerBase && rel->npc1 && rel->npc1 != playerBase) {
                        return true;
                    }
                }
                return false;
            }();
            return s_hasParent;
        }

        bool IsMannequinRace(const RE::TESRace* a_race) {
            if (!a_race) return false;

            constexpr RE::FormID kManakinRaceFormID = 0x0010760A;
            if (a_race->GetFormID() == kManakinRaceFormID) {
                return true;
            }

            static RE::TESRace* s_manakinRace = RE::TESForm::LookupByEditorID<RE::TESRace>("ManakinRace");
            if (s_manakinRace && a_race == s_manakinRace) {
                return true;
            }

            if (const char* raceEdid = a_race->GetFormEditorID(); raceEdid && raceEdid[0] != '\0') {
                if (Foundation::StringUtils::Contains(raceEdid, "manakin") ||
                    Foundation::StringUtils::Contains(raceEdid, "mannequin")) {
                    return true;
                }
            }

            return false;
        }

        bool IsPlayerReference(RE::TESForm* form, RE::PlayerCharacter* player) {
            if (!form) return false;
            if (form == player) return true;
            const auto formID = form->GetFormID();
            return formID == kPlayerRefID || formID == kPlayerBaseID;
        }

        bool IsPlayerReference(const RE::ObjectRefHandle handle, RE::PlayerCharacter* player) {
            if (!handle) return false;
            const auto ref = handle.get();
            return ref && ref.get() == player;
        }

        bool IsPlayerReference(RE::RefHandle handle, RE::PlayerCharacter* player) {
            if (!handle) return false;
            const auto ref = RE::TESObjectREFR::LookupByHandle(handle);
            return ref && ref.get() == player;
        }

        bool DoesPackageTargetPlayer(RE::TESPackage* pkg, RE::PlayerCharacter* player) {
            if (!pkg || !player) {
                return false;
            }
            if (pkg->packTarg) {
                if (pkg->packTarg->targType == 0) {
                    if (IsPlayerReference(pkg->packTarg->target.handle, player)) {
                        return true;
                    }
                } else if (pkg->packTarg->targType == 1 && pkg->packTarg->target.object) {
                    if (IsPlayerReference(pkg->packTarg->target.object, player)) {
                        return true;
                    }
                }
            }

            if (pkg->packLoc && pkg->packLoc->locType == RE::PackageLocation::Type::kNearReference) {
                if (IsPlayerReference(pkg->packLoc->data.refHandle, player)) {
                    return true;
                }
            }

            return false;
        }

        bool CheckPackageTargetsPlayer(
            RE::TESPackage* pkg,
            RE::Actor* actor,
            RE::PlayerCharacter* player,
            RE::AIProcess* ai) {
            if (DoesPackageTargetPlayer(pkg, player)) {
                MARAS_LOG_TRACE("Actor {:08X} package targets player", actor->GetFormID());
                return true;
            }

            if (ai) {
                if (IsPlayerReference(ai->currentPackage.target, player)) {
                    return true;
                }
                if (ai->escortingPlayer) {
                    return true;
                }
                if (IsPlayerReference(ai->followTarget, player)) {
                    return true;
                }
            }

            return false;
        }

    }  // namespace

    bool SetLinkedRef(
        RE::FormID a_sourceID,
        RE::FormID a_targetID,
        RE::BGSKeyword* a_keyword,
        bool a_evaluatePackage) {
        if (!HasPhysicalActor(a_sourceID) || !HasPhysicalActor(a_targetID) || !a_keyword) {
            return false;
        }

        auto* srcRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_sourceID);
        auto* tgtRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_targetID);
        if (!srcRef || srcRef->IsDeleted() || !tgtRef || tgtRef->IsDeleted()) {
            return false;
        }
        if (!tgtRef->IsPersistent()) {
            MARAS_LOG_WARN(
                "Utils::SetLinkedRef: refusing non-persistent target {:08X} for source {:08X} (keyword {:08X}) to prevent dangling ExtraLinkedRef pointer",
                a_targetID, a_sourceID, a_keyword->GetFormID());
            return false;
        }

        auto* existing = srcRef->extraList.GetLinkedRef(a_keyword);
        if (existing != tgtRef) {
            srcRef->extraList.SetLinkedRef(tgtRef, a_keyword);
        }

        if (a_evaluatePackage) {
            if (auto* actor = srcRef->As<RE::Actor>()) {
                actor->EvaluatePackage();
            }
        }
        return true;
    }

    bool RemoveLinkedRef(
        RE::FormID a_sourceID,
        RE::BGSKeyword* a_keyword,
        bool a_evaluatePackage) {
        if (!HasPhysicalActor(a_sourceID) || !a_keyword) {
            return false;
        }

        auto* srcRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_sourceID);
        if (!srcRef || srcRef->IsDeleted()) {
            return false;
        }

        if (!srcRef->extraList.GetLinkedRef(a_keyword)) {
            return false;
        }

        srcRef->extraList.SetLinkedRef(nullptr, a_keyword);

        if (a_evaluatePackage) {
            if (auto* actor = srcRef->As<RE::Actor>()) {
                actor->EvaluatePackage();
            }
        }
        return true;
    }

    RE::FormID GetLinkedRef(RE::FormID a_sourceID, RE::BGSKeyword* a_keyword) {
        if (!HasPhysicalActor(a_sourceID) || !a_keyword) {
            return 0;
        }

        auto* srcRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_sourceID);
        if (!srcRef || srcRef->IsDeleted()) {
            return 0;
        }

        auto* linked = srcRef->extraList.GetLinkedRef(a_keyword);
        return linked ? linked->GetFormID() : 0;
    }

    bool AssignPackageWithLinkedRef(
        RE::FormID a_actorID,
        RE::FormID a_targetRefID,
        RE::BGSKeyword* a_keyword,
        RE::FormID a_packageID) {
        if (!HasPhysicalActor(a_actorID) || !HasPhysicalActor(a_targetRefID) || !a_keyword) {
            return false;
        }

        if (!SetLinkedRef(a_actorID, a_targetRefID, a_keyword, false)) {
            return false;
        }

        if (a_packageID != 0) {
            PackageReconciler::GetSingleton().RegisterActorWithPackage(a_actorID, a_packageID);
        } else {
            PackageReconciler::GetSingleton().RegisterActor(a_actorID);
        }

        if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_actorID); actor && !actor->IsDeleted()) {
            actor->EvaluatePackage();
        }

        return true;
    }

    bool RemoveFromFaction(RE::Actor* a_actor, RE::TESFaction* a_faction) {
        if (!a_actor || !a_faction) {
            return false;
        }

        FactionReconciler::InternalFactionScope scope;

        using func_t = void (*)(RE::Actor*, RE::TESFaction*);
        REL::Relocation<func_t> func{ RELOCATION_ID(36680, 37688) };

        if (func.address() != 0) {
            func(a_actor, a_faction);
            return true;
        }

        a_actor->AddToFaction(a_faction, static_cast<std::int8_t>(-1));
        return true;
    }

    bool RemoveFromFaction(RE::FormID a_formID, RE::TESFaction* a_faction) {
        if (!a_faction || !HasPhysicalActor(a_formID)) {
            return false;
        }

        auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_formID);
        if (!actor || actor->IsDeleted()) {
            return false;
        }

        return RemoveFromFaction(actor, a_faction);
    }

    bool PurgeNegativeFactionChange(RE::Actor* a_actor, RE::TESFaction* a_faction) {
        if (!a_actor || !a_faction || a_actor->IsDeleted()) {
            return false;
        }

        if (const auto* base = a_actor->GetActorBase()) {
            for (const auto& entry : base->factions) {
                if (entry.faction == a_faction && entry.rank >= 0) {
                    return false;
                }
            }
        }

        auto* xFac = a_actor->extraList.GetByType<RE::ExtraFactionChanges>();
        if (!xFac) {
            return false;
        }

        bool removedAny = false;
        auto& changes = xFac->factionChanges;
        for (auto it = changes.begin(); it != changes.end();) {
            if (it->faction == a_faction && it->rank < 0) {
                it = changes.erase(it);
                removedAny = true;
            } else {
                ++it;
            }
        }

        if (removedAny) {
            MARAS_LOG_DEBUG("[ActorEngineUtils] Purged negative ExtraFactionChanges tombstone {:08X} from {} ({:08X})",
                            a_faction->GetFormID(),
                            a_actor->GetName() ? a_actor->GetName() : "Unknown",
                            a_actor->GetFormID());
        }
        return removedAny;
    }

    bool PurgeNegativeFactionChange(RE::FormID a_formID, RE::TESFaction* a_faction) {
        if (!a_faction || !HasPhysicalActor(a_formID)) {
            return false;
        }

        auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_formID);
        if (!actor || actor->IsDeleted()) {
            return false;
        }

        return PurgeNegativeFactionChange(actor, a_faction);
    }

    bool AddToFaction(RE::Actor* a_actor, RE::TESFaction* a_faction, std::int8_t a_rank) {
        if (!a_actor || !a_faction) {
            return false;
        }

        FactionReconciler::InternalFactionScope scope;
        a_actor->AddToFaction(a_faction, a_rank);
        return true;
    }

    bool AddToFaction(RE::FormID a_formID, RE::TESFaction* a_faction, std::int8_t a_rank) {
        if (!a_faction || !HasPhysicalActor(a_formID)) {
            return false;
        }

        auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_formID);
        if (!actor || actor->IsDeleted()) {
            return false;
        }

        return AddToFaction(actor, a_faction, a_rank);
    }

    bool SetCrimeFaction(RE::Actor* a_actor, RE::TESFaction* a_crimeFaction) {
        if (!a_actor) return false;
        auto* xFac = a_actor->extraList.GetByType<RE::ExtraFactionChanges>();
        if (!xFac) {
            xFac = RE::BSExtraData::Create<RE::ExtraFactionChanges>();
            a_actor->extraList.Add(xFac);
        }
        if (!xFac) {
            return false;
        }
        xFac->crimeFaction = a_crimeFaction;
        xFac->removeCrimeFaction = (a_crimeFaction == nullptr);
        return true;
    }

    bool SetCrimeFaction(RE::FormID a_formID, RE::TESFaction* a_crimeFaction) {
        if (!HasPhysicalActor(a_formID)) return false;
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_formID);
        if (!actor || actor->IsDeleted()) return false;
        return SetCrimeFaction(actor, a_crimeFaction);
    }

    bool IsInFactionByEditorID(RE::Actor* actor, const char* editorID) {
        if (!actor || !editorID || editorID[0] == '\0') return false;
        auto* faction = RE::TESForm::LookupByEditorID<RE::TESFaction>(editorID);
        return faction && actor->IsInFaction(faction);
    }

    bool IsMannequin(RE::TESNPC* a_base) {
        if (!a_base) return false;

        constexpr RE::FormID kPlayerHouseMannequinBaseID = 0x00089A85;
        if (a_base->GetFormID() == kPlayerHouseMannequinBaseID) {
            return true;
        }

        if (IsMannequinRace(a_base->race)) {
            return true;
        }

        if (const char* baseEdid = Utils::GetFormEditorIDCStr(a_base); baseEdid && baseEdid[0] != '\0') {
            if (Foundation::StringUtils::Contains(baseEdid, "manakin") ||
                Foundation::StringUtils::Contains(baseEdid, "mannequin")) {
                return true;
            }
        }

        if (const char* baseName = a_base->GetName(); baseName && baseName[0] != '\0') {
            if (Foundation::StringUtils::Contains(baseName, "mannequin") ||
                Foundation::StringUtils::Contains(baseName, "manakin")) {
                return true;
            }
        }

        return false;
    }

    bool IsMannequin(RE::Actor* a_actor) {
        if (!a_actor) return false;

        auto* base = a_actor->GetActorBase();
        if (base && IsMannequin(base)) {
            return true;
        }

        const auto* race = a_actor->GetRace();
        if (race && (!base || race != base->race) && IsMannequinRace(race)) {
            return true;
        }

        if (const char* refEdid = Utils::GetFormEditorIDCStr(a_actor); refEdid && refEdid[0] != '\0') {
            if (Foundation::StringUtils::Contains(refEdid, "manakin") ||
                Foundation::StringUtils::Contains(refEdid, "mannequin")) {
                return true;
            }
        }

        return false;
    }

    bool MatchesActor(RE::FormID idInEntry, RE::FormID targetID) {
        if (idInEntry == 0 || targetID == 0) return false;
        if (idInEntry == targetID) return true;

        const auto& idx = SpatialWorldIndex::GetSingleton();
        const RE::FormID tRef = idx.GetRefID(targetID);
        if (tRef != 0 && idInEntry == tRef) return true;
        const RE::FormID tBase = idx.GetBaseID(targetID);
        if (tBase != 0 && idInEntry == tBase) return true;
        if (auto* tActorBase = ActorSvc::GetActorBase(targetID);
            tActorBase && idInEntry == tActorBase->GetFormID()) {
            return true;
        }

        const RE::FormID eRef = idx.GetRefID(idInEntry);
        if (eRef != 0 && (eRef == targetID || eRef == tRef || eRef == tBase)) return true;
        const RE::FormID eBase = idx.GetBaseID(idInEntry);
        if (eBase != 0 && (eBase == targetID || eBase == tRef || eBase == tBase)) return true;

        if (const auto spatialSnap = State::SpatialSnapshotStore::GetSingleton().Snapshot()) {
            const auto* tSample = spatialSnap->Find(State::RefId{ targetID });
            const auto* eSample = spatialSnap->Find(State::RefId{ idInEntry });
            if (tSample && !tSample->baseId.IsNull() &&
                (idInEntry == tSample->baseId.raw() ||
                 (eBase != 0 && eBase == tSample->baseId.raw()))) {
                return true;
            }
            if (eSample && !eSample->baseId.IsNull() &&
                (targetID == eSample->baseId.raw() ||
                 (tBase != 0 && tBase == eSample->baseId.raw()))) {
                return true;
            }
        }

        return false;
    }

    bool MatchesActorOrEmpty(RE::FormID slotA, RE::FormID slotB) {
        if (slotA == 0 && slotB == 0) return true;
        if (slotA == 0 || slotB == 0) return false;
        return MatchesActor(slotA, slotB);
    }

    bool SameGuardianSet(RE::FormID a1, RE::FormID b1, RE::FormID a2, RE::FormID b2) {
        if (a1 != 0 && b1 != 0 && MatchesActor(a1, b1)) b1 = 0;
        if (a2 != 0 && b2 != 0 && MatchesActor(a2, b2)) b2 = 0;
        return (MatchesActorOrEmpty(a1, a2) && MatchesActorOrEmpty(b1, b2)) ||
               (MatchesActorOrEmpty(a1, b2) && MatchesActorOrEmpty(b1, a2));
    }

    State::GuardianSetDiff DiffGuardianSets(
        RE::FormID oldA,
        RE::FormID oldB,
        RE::FormID newA,
        RE::FormID newB) {
        if (oldA != 0 && oldB != 0 && MatchesActor(oldA, oldB)) oldB = 0;
        if (newA != 0 && newB != 0 && MatchesActor(newA, newB)) newB = 0;

        State::GuardianSetDiff diff{};
        const auto inNew = [newA, newB](RE::FormID id) {
            return id != 0 && (MatchesActor(newA, id) || MatchesActor(newB, id));
        };
        const auto inOld = [oldA, oldB](RE::FormID id) {
            return id != 0 && (MatchesActor(oldA, id) || MatchesActor(oldB, id));
        };

        if (oldA != 0 && !inNew(oldA)) {
            diff.removedA = State::ActorId{ oldA };
        }
        if (oldB != 0 && !inNew(oldB)) {
            if (diff.removedA.IsNull()) {
                diff.removedA = State::ActorId{ oldB };
            } else {
                diff.removedB = State::ActorId{ oldB };
            }
        }

        if (newA != 0 && !inOld(newA)) {
            diff.addedA = State::ActorId{ newA };
        }
        if (newB != 0 && !inOld(newB)) {
            if (diff.addedA.IsNull()) {
                diff.addedA = State::ActorId{ newB };
            } else {
                diff.addedB = State::ActorId{ newB };
            }
        }

        diff.changed = !SameGuardianSet(oldA, oldB, newA, newB);
        return diff;
    }

    bool IsPackageTargetingPlayer(RE::TESPackage* pkg) {
        if (!pkg) {
            return false;
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        return DoesPackageTargetPlayer(pkg, player);
    }

    bool IsPlayerFollower(RE::Actor* actor) {
        if (!actor || actor->IsDeleted()) {
            return false;
        }

        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) return false;

        if (actor->IsPlayerTeammate()) {
            return true;
        }

        auto* currentFollowerFaction = FormCache::GetSingleton().GetCurrentFollowerFaction();
        if (currentFollowerFaction && actor->IsInFaction(currentFollowerFaction)) {
            return true;
        }

        auto* pkg = actor->GetCurrentPackage();
        auto& runtimeData = actor->GetActorRuntimeData();
        RE::AIProcess* ai = runtimeData.currentProcess;
        return CheckPackageTargetsPlayer(pkg, actor, player, ai);
    }

    bool AreActorsInSameSpace(RE::Actor* a, RE::Actor* b) noexcept {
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
        auto* worldA = a->GetWorldspace();
        auto* worldB = b->GetWorldspace();
        return worldA != nullptr && worldA == worldB;
    }

    bool HasOmnidirectionalLOS(RE::Actor* observer, RE::Actor* target) noexcept {
        if (!observer || !target) {
            return false;
        }
        return observer->CalculateLOS(target, 2.0f * std::numbers::pi_v<float>) !=
               RE::ACTOR_LOS_LOCATION::kNone;
    }

    bool AreVanillaEngineFamily(
        RE::FormID actorA,
        RE::FormID actorB,
        std::string* outReason) {
        if (outReason) {
            outReason->clear();
        }
        if (actorA == 0 || actorB == 0 || actorA == actorB) {
            return false;
        }

        auto isPlayerId = [](RE::FormID id) noexcept -> bool {
            return id == kPlayerRefID || id == kPlayerBaseID;
        };

        auto* playerBase = ActorSvc::GetActorBase(kPlayerRefID);
        auto* baseA = isPlayerId(actorA) ? playerBase : ActorSvc::GetActorBase(actorA);
        auto* baseB = isPlayerId(actorB) ? playerBase : ActorSvc::GetActorBase(actorB);
        if (!baseA || !baseB || baseA == baseB) {
            return false;
        }

        auto formatNames = [&](std::string& nameA, std::string& nameB) {
            nameA = ActorSvc::GetName(actorA);
            nameB = ActorSvc::GetName(actorB);
            if (nameA.empty()) {
                nameA = std::format("{:08X}", actorA);
            }
            if (nameB.empty()) {
                nameB = std::format("{:08X}", actorB);
            }
        };

        auto describeAssoc = [&](const RE::BGSRelationship* rel) -> bool {
            if (!rel || !rel->assocType) {
                return false;
            }
            const RE::FormID assocID = rel->assocType->GetFormID();
            std::string_view msgSuffix;
            switch (assocID) {
                case kSiblingsAssocFormID:
                    msgSuffix = "are siblings (brother/sister).";
                    break;
                case kParentChildAssocFormID:
                    msgSuffix = "have a parent/child relationship.";
                    break;
                case kAuntUncleAssocFormID:
                    msgSuffix = "have an aunt/uncle and niece/nephew relationship.";
                    break;
                case kCousinsAssocFormID:
                    msgSuffix = "are cousins.";
                    break;
                case kGrandparentGrandchildAssocFormID:
                    msgSuffix = "have a grandparent/grandchild relationship.";
                    break;
                case kGrandAuntUncleAssocFormID:
                    msgSuffix = "have a grand-aunt/uncle relationship.";
                    break;
                case kGreatGrandparentAssocFormID:
                    msgSuffix = "have a great-grandparent/grandchild relationship.";
                    break;
                default:
                    return false;
            }
            if (outReason) {
                std::string nameA;
                std::string nameB;
                formatNames(nameA, nameB);
                *outReason = std::format("{} and {} {}", nameA, nameB, msgSuffix);
            }
            return true;
        };

        if (describeAssoc(RE::BGSRelationship::GetRelationship(baseA, baseB)) ||
            describeAssoc(RE::BGSRelationship::GetRelationship(baseB, baseA))) {
            return true;
        }

        // Detect implicit vanilla siblings sharing a ParentChild BGSRelationship parent
        if (auto* dataHandler = RE::TESDataHandler::GetSingleton()) {
            if ((baseA == playerBase || baseB == playerBase) &&
                !PlayerBaseHasVanillaParent(dataHandler, playerBase)) {
                return false;
            }

            std::unordered_set<const RE::TESNPC*> parentsA;
            std::unordered_set<const RE::TESNPC*> parentsB;
            for (const auto* rel : dataHandler->GetFormArray<RE::BGSRelationship>()) {
                if (!rel || !rel->assocType || rel->assocType->GetFormID() != kParentChildAssocFormID) {
                    continue;
                }
                if (rel->npc2 == baseA && rel->npc1 && rel->npc1 != baseA) {
                    parentsA.insert(rel->npc1);
                }
                if (rel->npc2 == baseB && rel->npc1 && rel->npc1 != baseB) {
                    parentsB.insert(rel->npc1);
                }
            }
            for (const auto* p : parentsA) {
                if (parentsB.contains(p)) {
                    if (outReason) {
                        std::string nameA;
                        std::string nameB;
                        formatNames(nameA, nameB);
                        *outReason = std::format("{} and {} share a vanilla parent (half/full siblings).", nameA, nameB);
                    }
                    return true;
                }
            }
        }

        return false;
    }

}  // namespace MARAS::Utils
