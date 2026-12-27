#include "maras/app/ChildSpawnCoordinator.h"

#include "maras/domain/lineage/ChildGrowthRules.h"
#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/ChildRpgSpecBuilder.h"
#include "maras/engine/ChildSpawnService.h"
#include "maras/engine/ChildVisualReconciler.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/MorwhaIntegrationService.h"
#include "maras/engine/TemporaryActorPersistence.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldStore.h"

namespace MARAS {

    namespace {

        [[nodiscard]] Foundation::FormRawId ResolveMorwhaDonorFormId(State::ActorId actorId) {
            if (actorId.IsNull() || actorId.IsUnknownFather() || IsSyntheticChildID(actorId.raw())) {
                return {};
            }
            if (actorId.IsPlayer()) {
                return Foundation::FormRawId{ kPlayerFormID };
            }
            if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(actorId.raw()); actor && !actor->IsDeleted()) {
                return Foundation::FormRawId{ actor->GetFormID() };
            }
            if (auto* base = ActorSvc::GetActorBase(actorId.raw()); base && !base->IsDeleted()) {
                return Foundation::FormRawId{ base->GetFormID() };
            }
            return {};
        }

        [[nodiscard]] RE::FormID ResolveFallbackSkyrimRaceFormId(std::uint8_t savedRaceIndex) {
            const std::uint32_t localId = Domain::Lineage::FmrRaceIndexToVanillaSkyrimRaceLocalId(savedRaceIndex);
            if (localId == 0u) {
                return 0u;
            }
            if (auto* dh = RE::TESDataHandler::GetSingleton()) {
                if (auto* race = dh->LookupForm<RE::TESRace>(localId, "Skyrim.esm")) {
                    return race->GetFormID();
                }
            }
            return 0u;
        }

        [[nodiscard]] const RE::TESRace* GuessExpectedAdultRace(
            const State::ChildRecord& rec,
            Foundation::FormRawId liveParkedRef,
            Foundation::FormRawId validParkedBase) {
            if (!liveParkedRef.IsNull()) {
                if (auto* a = RE::TESForm::LookupByID<RE::Actor>(liveParkedRef.raw()); a && !a->IsDeleted()) {
                    if (auto* r = a->GetRace()) return r;
                }
            }
            if (!validParkedBase.IsNull()) {
                if (auto* npc = RE::TESForm::LookupByID<RE::TESNPC>(validParkedBase.raw()); npc && !npc->IsDeleted()) {
                    if (npc->race) return npc->race;
                }
            }
            if (!rec.bioMother.IsNull()) {
                if (auto* r = ActorSvc::GetRace(rec.bioMother.raw())) return r;
            }
            if (!rec.bioFather.IsNull() && !rec.bioFather.IsUnknownFather()) {
                if (auto* r = ActorSvc::GetRace(rec.bioFather.raw())) return r;
            }
            if (const RE::FormID raceId = ResolveFallbackSkyrimRaceFormId(rec.savedRaceIndex); raceId != 0u) {
                return RE::TESForm::LookupByID<RE::TESRace>(raceId);
            }
            return nullptr;
        }

    }  // namespace

    ChildSpawnCoordinator& ChildSpawnCoordinator::GetSingleton() {
        static ChildSpawnCoordinator instance;
        return instance;
    }

    bool ChildSpawnCoordinator::IsMorwhaAvailable() const {
        return MorwhaIntegrationService::GetSingleton().IsAvailable();
    }

    bool ChildSpawnCoordinator::HasChildSpawner() const {
        if (IsMorwhaAvailable()) {
            return true;
        }
        const auto& fc = FormCache::GetSingleton();
        return fc.HasFmr() || fc.HasBeeingFemale();
    }

    bool ChildSpawnCoordinator::HasAdultChildSpawner() const {
        if (IsMorwhaAvailable()) {
            return true;
        }
        const auto& fc = FormCache::GetSingleton();
        return fc.HasFmr() || fc.HasBeeingFemaleAdultActors();
    }

    RE::Actor* ChildSpawnCoordinator::TrySpawnYoungChildWithMorwha(RE::FormID syntheticId, RE::Actor* anchor) {
        if (syntheticId == 0 || !anchor || anchor->IsDeleted()) {
            return nullptr;
        }
        auto& morwha = MorwhaIntegrationService::GetSingleton();
        if (!morwha.IsAvailable()) {
            return nullptr;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        const auto* existing = snap->lineage->FindChild(State::ChildId{ syntheticId });
        if (!existing) {
            MARAS_LOG_WARN("[ChildSpawn] TrySpawnYoungChildWithMorwha: synthetic child {:08X} not found", syntheticId);
            return nullptr;
        }
        const State::ChildRecord rec = *existing;

        const Foundation::FormRawId donorMother = ResolveMorwhaDonorFormId(rec.bioMother);
        const Foundation::FormRawId donorFather = ResolveMorwhaDonorFormId(rec.bioFather);
        const auto plan = Domain::Lineage::PlanMorwhaChildSpawn(
            donorMother, donorFather, {}, {}, /*isAdultStage=*/false);

        MorwhaSpawnRequest req{};
        req.donorMode = plan.donorMode;
        req.donorAFormId = plan.donorA.raw();
        req.donorBFormId = plan.donorB.raw();
        req.ageBracket = MorwhaAgeBracket::Child;
        req.targetSex = (rec.gender == 0u || rec.gender == 1u) ? static_cast<std::int8_t>(rec.gender)
                                                               : static_cast<std::int8_t>(-1);
        req.forcePersist = true;
        req.anchorRefFormId = anchor->GetFormID();
        req.displayName = rec.name;
        req.slotKeyPrefix = "maras_child";

        // Only specify an explicit race in zero-donor procedural fallback; donor modes use MORWHA heritage synthesis.
        if (plan.donorMode == Domain::Lineage::MorwhaSpawnDonorMode::ZeroDonorProcedural && rec.savedRaceIndex <= 9u) {
            req.raceFormId = ResolveFallbackSkyrimRaceFormId(rec.savedRaceIndex);
        }

        const auto outcome = morwha.SpawnMortal(req);
        if (!outcome.success || outcome.actorFormId == 0u) {
            MARAS_LOG_INFO(
                "[ChildSpawn] MORWHA young child spawn declined/failed for {:08X} ('{}'); falling back to fertility mod",
                syntheticId, rec.name);
            return nullptr;
        }

        auto* spawned = RE::TESForm::LookupByID<RE::Actor>(outcome.actorFormId);
        if (!spawned || spawned->IsDeleted()) {
            MARAS_LOG_WARN("[ChildSpawn] MORWHA returned actor {:08X} that could not be resolved", outcome.actorFormId);
            return nullptr;
        }

        const std::uint8_t resolvedRaceIdx = ChildSpawnService::ResolveActorFMRRaceIndex(outcome.actorFormId);
        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            if (auto* mutableRec = ws.lineage.Write().FindChildMutable(State::ChildId{ syntheticId })) {
                mutableRec->isMorwhaManaged = true;
                if (mutableRec->gender > 1u && outcome.resolvedSex <= 1u) {
                    mutableRec->gender = outcome.resolvedSex;
                }
                if (resolvedRaceIdx <= 9u) {
                    mutableRec->savedRaceIndex = resolvedRaceIdx;
                }
            }
        });

        MARAS_LOG_INFO(
            "[ChildSpawn] Spawned MORWHA young child {:08X} ('{}', slot='{}') for synthetic {:08X} (donorMode={}, A={:08X}, B={:08X})",
            outcome.actorFormId, rec.name, outcome.slotKey, syntheticId,
            static_cast<int>(plan.donorMode), plan.donorA.raw(), plan.donorB.raw());
        return spawned;
    }

    RE::Actor* ChildSpawnCoordinator::TrySpawnAdultChildWithMorwha(RE::FormID syntheticId, RE::Actor* anchor) {
        if (syntheticId == 0 || !anchor || anchor->IsDeleted()) {
            return nullptr;
        }
        auto& morwha = MorwhaIntegrationService::GetSingleton();
        if (!morwha.IsAvailable()) {
            return nullptr;
        }

        auto snap = State::WorldStore::GetSingleton().Snapshot();
        const auto* existing = snap->lineage->FindChild(State::ChildId{ syntheticId });
        if (!existing) {
            MARAS_LOG_WARN("[ChildSpawn] TrySpawnAdultChildWithMorwha: synthetic child {:08X} not found", syntheticId);
            return nullptr;
        }
        State::ChildRecord rec = *existing;

        // Pre-evaluate lineage & beastblood deterministically before calling MORWHA so the adult spawns
        // with complete 3-pillar stats, Daedric blessings, Beastblood spells/factions, and qualified perks.
        bool lineageDirty = false;
        auto& visualReconciler = ChildVisualReconciler::GetSingleton();
        if (visualReconciler.EvaluateChildBioLineageAtBirth(rec)) {
            lineageDirty = true;
        }
        if (visualReconciler.EvaluateChildGuardianLineageAtGraduation(rec)) {
            lineageDirty = true;
        }
        if (ChildSpawnService::EvaluateChildBeastbloodInheritance(rec)) {
            lineageDirty = true;
        }
        if (lineageDirty) {
            State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                if (auto* mutableRec = ws.lineage.Write().FindChildMutable(State::ChildId{ syntheticId })) {
                    mutableRec->bioLineageEvaluated = rec.bioLineageEvaluated;
                    mutableRec->guardianLineageEvaluated = rec.guardianLineageEvaluated;
                    mutableRec->bioSkillBonuses = rec.bioSkillBonuses;
                    mutableRec->guardianSkillBonuses = rec.guardianSkillBonuses;
                    mutableRec->daedricBlessingId = rec.daedricBlessingId;
                    mutableRec->hasBeastblood = rec.hasBeastblood;
                    mutableRec->beastbloodEvaluated = rec.beastbloodEvaluated;
                }
            });
            snap = State::WorldStore::GetSingleton().Snapshot();
        }

        Foundation::FormRawId liveParkedRef{};
        if (!rec.trainingSourceChildId.IsNull()) {
            if (auto* parkedActor = RE::TESForm::LookupByID<RE::Actor>(rec.trainingSourceChildId.raw());
                parkedActor && !parkedActor->IsDeleted()) {
                liveParkedRef = rec.trainingSourceChildId;
            }
        }
        Foundation::FormRawId validParkedBase{};
        if (!rec.trainingSourceBaseNpcId.IsNull()) {
            if (auto* parkedBase = RE::TESForm::LookupByID<RE::TESNPC>(rec.trainingSourceBaseNpcId.raw());
                parkedBase && !parkedBase->IsDeleted()) {
                validParkedBase = rec.trainingSourceBaseNpcId;
            }
        }

        const Foundation::FormRawId donorMother = ResolveMorwhaDonorFormId(rec.bioMother);
        const Foundation::FormRawId donorFather = ResolveMorwhaDonorFormId(rec.bioFather);
        const auto plan = Domain::Lineage::PlanMorwhaChildSpawn(
            donorMother, donorFather, liveParkedRef, validParkedBase, /*isAdultStage=*/true);

        const RE::TESRace* expectedRace = GuessExpectedAdultRace(rec, liveParkedRef, validParkedBase);

        MorwhaArchetypeSpec archSpec{};
        MorwhaAiSpec aiSpec{};
        MorwhaStatsSpec statsSpec{};
        Domain::Lineage::AdultChildRpgBuild builtRpg{};
        ChildRpgSpecBuilder::BuildMorwhaAdultSpawnSpecs(
            *snap, rec, expectedRace, archSpec, aiSpec, statsSpec, &builtRpg);

        MorwhaSpawnOutcome outcome{};
        bool grewUpFromChild = false;

        if (plan.useGrowUpFromChild && !plan.growUpSourceChild.IsNull()) {
            MorwhaGrowUpRequest growReq{};
            growReq.childFormId = plan.growUpSourceChild.raw();
            growReq.anchorRefFormId = anchor->GetFormID();
            growReq.parentAFormId = plan.donorA.raw();
            growReq.parentBFormId = plan.donorB.raw();
            growReq.ageBracket = MorwhaAgeBracket::YoungAdult;
            growReq.replaceChild = true;
            growReq.forcePersist = true;
            growReq.displayName = rec.name;
            growReq.slotKeyPrefix = "maras_adult";
            growReq.archetype = archSpec;
            growReq.ai = aiSpec;
            growReq.stats = statsSpec;

            outcome = morwha.GrowUpMortal(growReq);
            grewUpFromChild = outcome.success;

            if (!outcome.success) {
                MARAS_LOG_WARN(
                    "[ChildSpawn] MORWHA GrowUpMortal failed for source {:08X} (synthetic {:08X}, '{}'); retrying with SpawnMortal",
                    plan.growUpSourceChild.raw(), syntheticId, rec.name);
            }
        }

        if (!outcome.success) {
            MorwhaSpawnRequest spawnReq{};
            spawnReq.donorMode = plan.donorMode;
            spawnReq.donorAFormId = plan.donorA.raw();
            spawnReq.donorBFormId = plan.donorB.raw();
            spawnReq.ageBracket = MorwhaAgeBracket::YoungAdult;
            spawnReq.targetSex = (rec.gender == 0u || rec.gender == 1u) ? static_cast<std::int8_t>(rec.gender)
                                                                        : static_cast<std::int8_t>(-1);
            spawnReq.forcePersist = true;
            spawnReq.anchorRefFormId = anchor->GetFormID();
            spawnReq.displayName = rec.name;
            spawnReq.slotKeyPrefix = "maras_adult";
            spawnReq.archetype = archSpec;
            spawnReq.ai = aiSpec;
            spawnReq.stats = statsSpec;
            if (plan.donorMode == Domain::Lineage::MorwhaSpawnDonorMode::ZeroDonorProcedural &&
                rec.savedRaceIndex <= 9u) {
                spawnReq.raceFormId = ResolveFallbackSkyrimRaceFormId(rec.savedRaceIndex);
            }
            outcome = morwha.SpawnMortal(spawnReq);

            // If fallback SpawnMortal succeeded while a dynamic parked Stage 2 child existed, retire that parked ref.
            if (outcome.success && !liveParkedRef.IsNull() &&
                Foundation::IsDynamicRuntimeActorRawId(liveParkedRef.raw())) {
                (void)ChildSpawnService::GetSingleton().DisableAndDeleteActor(liveParkedRef.raw());
            }
        }

        if (!outcome.success || outcome.actorFormId == 0u) {
            MARAS_LOG_INFO(
                "[ChildSpawn] MORWHA adult child spawn declined/failed for {:08X} ('{}'); falling back to fertility mod",
                syntheticId, rec.name);
            return nullptr;
        }

        auto* spawned = RE::TESForm::LookupByID<RE::Actor>(outcome.actorFormId);
        if (!spawned || spawned->IsDeleted()) {
            MARAS_LOG_WARN("[ChildSpawn] MORWHA returned adult actor {:08X} that could not be resolved",
                           outcome.actorFormId);
            return nullptr;
        }

        const std::uint8_t resolvedRaceIdx = ChildSpawnService::ResolveActorFMRRaceIndex(outcome.actorFormId);
        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            if (auto* mutableRec = ws.lineage.Write().FindChildMutable(State::ChildId{ syntheticId })) {
                mutableRec->isMorwhaManaged = true;
                const RE::FormID srcRaw = mutableRec->trainingSourceChildId.raw();
                if (srcRaw == 0u || srcRaw == outcome.actorFormId || Foundation::IsDynamicPrefixRawId(srcRaw)) {
                    mutableRec->trainingSourceChildId = {};
                    mutableRec->trainingSourceBaseNpcId = {};
                }
                if (mutableRec->gender > 1u && outcome.resolvedSex <= 1u) {
                    mutableRec->gender = outcome.resolvedSex;
                }
                if (resolvedRaceIdx <= 9u) {
                    mutableRec->savedRaceIndex = resolvedRaceIdx;
                }
            }
        });

        if (!liveParkedRef.IsNull()) {
            Engine::NotifyTrackedActorSetShrank();
        }
        MARAS_LOG_INFO(
            "[ChildSpawn] Spawned MORWHA adult child {:08X} ('{}', slot='{}', mode={}, lv={}) for synthetic {:08X}",
            outcome.actorFormId, rec.name, outcome.slotKey,
            grewUpFromChild ? "GrowUpMortal" : "SpawnMortal",
            builtRpg.effectiveLevel, syntheticId);
        return spawned;
    }

    RE::Actor* ChildSpawnCoordinator::TrySwapBeeingFemaleChildWithMorwha(
        RE::Actor* bfChildActor,
        RE::Actor* bioMother,
        RE::Actor* bioFather,
        RE::FormID syntheticId,
        std::string_view childName) {
        if (!bfChildActor || bfChildActor->IsDeleted()) {
            return nullptr;
        }
        auto& morwha = MorwhaIntegrationService::GetSingleton();
        if (!morwha.IsAvailable()) {
            return nullptr;
        }

        std::optional<State::ChildRecord> synthRecOpt;
        if (syntheticId != 0u) {
            const auto snap = State::WorldStore::GetSingleton().Snapshot();
            if (const auto* found = snap->lineage->FindChild(State::ChildId{ syntheticId })) {
                synthRecOpt = *found;
            }
        }

        Foundation::FormRawId donorMother{};
        if (bioMother && !bioMother->IsDeleted()) {
            donorMother = Foundation::FormRawId{ bioMother->GetFormID() };
        } else if (synthRecOpt.has_value()) {
            donorMother = ResolveMorwhaDonorFormId(synthRecOpt->bioMother);
        }

        Foundation::FormRawId donorFather{};
        if (bioFather && !bioFather->IsDeleted()) {
            donorFather = Foundation::FormRawId{ bioFather->GetFormID() };
        } else if (synthRecOpt.has_value()) {
            donorFather = ResolveMorwhaDonorFormId(synthRecOpt->bioFather);
        }

        const auto plan = Domain::Lineage::PlanMorwhaChildSpawn(
            donorMother, donorFather, {}, {}, /*isAdultStage=*/false);

        std::int8_t targetSex = -1;
        if (auto* base = bfChildActor->GetActorBase()) {
            const auto s = base->GetSex();
            if (s == RE::SEX::kMale) targetSex = 0;
            else if (s == RE::SEX::kFemale) targetSex = 1;
        }
        if (targetSex < 0 && synthRecOpt.has_value() && synthRecOpt->gender <= 1u) {
            targetSex = static_cast<std::int8_t>(synthRecOpt->gender);
        }

        std::string resolvedName(childName);
        if (resolvedName.empty() && synthRecOpt.has_value() && !synthRecOpt->name.empty()) {
            resolvedName = synthRecOpt->name;
        }
        if (resolvedName.empty()) {
            if (const char* dn = bfChildActor->GetDisplayFullName(); dn && dn[0] != '\0') {
                resolvedName = dn;
            }
        }

        MorwhaSpawnRequest req{};
        req.donorMode = plan.donorMode;
        req.donorAFormId = plan.donorA.raw();
        req.donorBFormId = plan.donorB.raw();
        req.ageBracket = MorwhaAgeBracket::Child;
        req.targetSex = targetSex;
        req.forcePersist = true;
        req.anchorRefFormId = bfChildActor->GetFormID();
        req.displayName = resolvedName;
        req.slotKeyPrefix = "maras_child";

        if (plan.donorMode == Domain::Lineage::MorwhaSpawnDonorMode::ZeroDonorProcedural) {
            std::uint8_t raceIdx = synthRecOpt.has_value() ? synthRecOpt->savedRaceIndex : 255u;
            if (raceIdx > 9u) {
                raceIdx = ChildSpawnService::ResolveActorFMRRaceIndex(bfChildActor->GetFormID());
            }
            if (raceIdx <= 9u) {
                req.raceFormId = ResolveFallbackSkyrimRaceFormId(raceIdx);
            }
        }

        const auto outcome = morwha.SpawnMortal(req);
        if (!outcome.success || outcome.actorFormId == 0u) {
            MARAS_LOG_INFO(
                "[ChildSpawn] MORWHA declined swap for Beeing Female Stage 2 child {:08X} ('{}'); keeping BF actor",
                bfChildActor->GetFormID(), resolvedName);
            return nullptr;
        }

        auto* spawned = RE::TESForm::LookupByID<RE::Actor>(outcome.actorFormId);
        if (!spawned || spawned->IsDeleted()) {
            MARAS_LOG_WARN("[ChildSpawn] MORWHA BF-swap returned actor {:08X} that could not be resolved",
                           outcome.actorFormId);
            return nullptr;
        }

        if (syntheticId != 0u) {
            const std::uint8_t resolvedRaceIdx = ChildSpawnService::ResolveActorFMRRaceIndex(outcome.actorFormId);
            State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                if (auto* mutableRec = ws.lineage.Write().FindChildMutable(State::ChildId{ syntheticId })) {
                    mutableRec->isMorwhaManaged = true;
                    if (outcome.resolvedSex <= 1u) {
                        mutableRec->gender = outcome.resolvedSex;
                    }
                    if (resolvedRaceIdx <= 9u) {
                        mutableRec->savedRaceIndex = resolvedRaceIdx;
                    }
                }
            });
        }

        MARAS_LOG_INFO(
            "[ChildSpawn] Swapped Beeing Female Stage 2 child {:08X} -> MORWHA child {:08X} ('{}', slot='{}')",
            bfChildActor->GetFormID(), outcome.actorFormId, resolvedName, outcome.slotKey);
        return spawned;
    }

    void ChildSpawnCoordinator::CleanupParkedTrainingSource(RE::FormID syntheticId) {
        if (syntheticId == 0u) {
            return;
        }
        RE::FormID parkedRefId = 0u;
        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            if (auto* rec = ws.lineage.Write().FindChildMutable(State::ChildId{ syntheticId })) {
                parkedRefId = rec->trainingSourceChildId.raw();
                if (parkedRefId == 0u || Foundation::IsDynamicPrefixRawId(parkedRefId)) {
                    rec->trainingSourceChildId = {};
                    rec->trainingSourceBaseNpcId = {};
                }
            }
        });

        if (parkedRefId != 0u) {
            if (Foundation::IsDynamicRuntimeActorRawId(parkedRefId)) {
                (void)ChildSpawnService::GetSingleton().DisableAndDeleteActor(parkedRefId);
                MARAS_LOG_INFO(
                    "[ChildSpawn] Cleaned up dynamic parked training source {:08X} for fallback-spawned child {:08X}",
                    parkedRefId, syntheticId);
            }
            Engine::NotifyTrackedActorSetShrank();
        }
    }

}  // namespace MARAS
