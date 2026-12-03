#include "maras/app/SpouseOutingCoordinator.h"

#include "maras/app/AppContext.h"
#include "maras/app/LineageUseCases.h"
#include "maras/domain/household/DeceasedQueries.h"
#include "maras/domain/household/SpouseOutingRules.h"
#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/CityPoiIndex.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/PackageReconciler.h"
#include "maras/engine/PropertyInspector.h"
#include "maras/state/WorldStore.h"

#include <vector>

namespace MARAS::App {

    SpouseOutingCoordinator& SpouseOutingCoordinator::GetSingleton() {
        static SpouseOutingCoordinator instance;
        return instance;
    }

    void SpouseOutingCoordinator::OnHourChanged(float currentGameHour, float currentGameDay) {
        if (!FormCache::GetSingleton().GetCityOutingKeyword() ||
            !FormCache::GetSingleton().GetSpouseCityOutingSandboxPackage()) {
            return;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->household || !snap->relationships || !snap->actors) {
            return;
        }

        auto& inspector = Engine::PropertyInspector::GetSingleton();
        auto& poiIndex = Engine::CityPoiIndex::GetSingleton();
        auto& pkgReconciler = PackageReconciler::GetSingleton();
        auto rng = LineageUseCases::MakeEngineRng();

        bool anyChanged = false;

        for (const auto& [tenantId, tenant] : snap->household->AllTenants()) {
            if (tenantId == 0 || tenantId == kPlayerFormID || Foundation::IsSyntheticChildRawId(tenantId)) {
                continue;
            }
            // Only StayAtHome adult spouses take city outings (CommuteOffWork/OriginalRoutine follow vanilla city routines)
            if (tenant.scheduleMode != State::TenantScheduleMode::StayAtHome) {
                CancelOutingForActor(tenantId);
                continue;
            }
            if (snap->lineage) {
                if (const auto* childRec = snap->lineage->FindChild(State::ChildId{ tenantId });
                    childRec && childRec->stage != Foundation::ChildStage::Adult) {
                    continue;
                }
            }

            const State::ActorId spouseId{ tenantId };
            if (snap->relationships->GetStatus(spouseId, State::ActorId::Player()) !=
                    State::RelationshipStatus::Married ||
                Domain::Household::IsDeceased(*snap, spouseId)) {
                CancelOutingForActor(tenantId);
                continue;
            }

            auto* actor = RE::TESForm::LookupByID<RE::Actor>(tenantId);
            if (actor && (actor->IsDead() || actor->IsDeleted() || Utils::IsPlayerFollower(actor))) {
                CancelOutingForActor(tenantId);
                continue;
            }

            const auto cityCtx = inspector.ResolveCityContextForHouse(tenant.houseId.raw());
            if (!cityCtx.isInCityOrTown || cityCtx.settlementId == 0) {
                CancelOutingForActor(tenantId);
                continue;
            }

            const auto cityPois = poiIndex.GetPoisForSettlement(cityCtx.settlementId);
            if (cityPois.empty()) {
                CancelOutingForActor(tenantId);
                continue;
            }

            std::vector<Domain::Household::OutingPoiCandidate> candidates;
            candidates.reserve(cityPois.size());
            for (const auto& p : cityPois) {
                candidates.push_back({ p.markerId, p.category, p.isOutdoor });
            }

            Domain::Household::OutingActorContext ctx{};
            ctx.spouseId = spouseId;
            ctx.currentGameHour = currentGameHour;
            ctx.currentGameDay = currentGameDay;
            if (const auto* prof = snap->actors->Find(State::RefId{ tenantId })) {
                ctx.socialClass = prof->socialClass;
                ctx.skillType = prof->skillType;
                ctx.temperament = prof->temperament;
            }

            {
                std::lock_guard lock(mutex_);
                if (const auto it = activeOutings_.find(tenantId); it != activeOutings_.end()) {
                    ctx.hasActiveOuting = true;
                    ctx.activeOutingEndGameDay = it->second.endGameDay;
                }
                if (const auto it = lastOutingEndDay_.find(tenantId); it != lastOutingEndDay_.end()) {
                    ctx.lastOutingEndGameDay = it->second;
                }
            }

            const auto decision = Domain::Household::EvaluateSpouseOutingTick(ctx, candidates, rng);
            if (decision.action == Domain::Household::OutingTickAction::StartOuting &&
                decision.targetMarkerId != 0) {
                std::string poiName;
                if (const auto found = poiIndex.FindPoiByMarker(decision.targetMarkerId)) {
                    poiName = found->name;
                }
                {
                    std::lock_guard lock(mutex_);
                    activeOutings_[tenantId] = ActiveOuting{
                        decision.targetMarkerId,
                        poiName,
                        decision.endGameDay
                    };
                }
                pkgReconciler.SetActorCityOuting(tenantId, decision.targetMarkerId);
                anyChanged = true;
                MARAS_LOG_INFO("SpouseOutingCoordinator: {} ({:08X}) started city outing to '{}' ({:08X}) until day {:.3f}",
                               ActorSvc::GetName(tenantId), tenantId, poiName, decision.targetMarkerId, decision.endGameDay);
            } else if (decision.action == Domain::Household::OutingTickAction::EndOuting) {
                {
                    std::lock_guard lock(mutex_);
                    activeOutings_.erase(tenantId);
                    lastOutingEndDay_[tenantId] = currentGameDay;
                }
                pkgReconciler.ClearActorCityOuting(tenantId);
                anyChanged = true;
                MARAS_LOG_INFO("SpouseOutingCoordinator: {} ({:08X}) ended city outing and is returning home",
                               ActorSvc::GetName(tenantId), tenantId);
            }
        }

        if (anyChanged && GetUiBridgeGateway().IsDashboardOpen()) {
            GetUiBridgeGateway().SendPropertiesData();
        }
    }

    void SpouseOutingCoordinator::CancelOutingForActor(RE::FormID spouseId) {
        if (spouseId == 0) {
            return;
        }
        bool hadActive = false;
        {
            std::lock_guard lock(mutex_);
            hadActive = (activeOutings_.erase(spouseId) > 0);
        }
        if (hadActive) {
            PackageReconciler::GetSingleton().ClearActorCityOuting(spouseId);
        }
    }

    void SpouseOutingCoordinator::Revert() {
        std::lock_guard lock(mutex_);
        activeOutings_.clear();
        lastOutingEndDay_.clear();
    }

    std::string SpouseOutingCoordinator::GetActiveOutingName(RE::FormID spouseId) const {
        std::lock_guard lock(mutex_);
        if (const auto it = activeOutings_.find(spouseId); it != activeOutings_.end()) {
            return it->second.poiName;
        }
        return {};
    }

    RE::FormID SpouseOutingCoordinator::GetActiveOutingMarker(RE::FormID spouseId) const {
        std::lock_guard lock(mutex_);
        if (const auto it = activeOutings_.find(spouseId); it != activeOutings_.end()) {
            return it->second.markerId;
        }
        return 0;
    }

}  // namespace MARAS::App
