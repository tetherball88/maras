#include "maras/app/VanillaChildScanImporter.h"

#include "maras/app/AppContext.h"
#include "maras/app/LineageUseCases.h"
#include "maras/domain/lineage/VanillaChildImportRules.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldStore.h"

namespace MARAS::App {

    namespace {

        class ScopedScanMemorySuppression {
        public:
            ScopedScanMemorySuppression() { GetSkyrimNetGateway().PushSuppressMemories(); }
            ~ScopedScanMemorySuppression() { GetSkyrimNetGateway().PopSuppressMemories(); }

            ScopedScanMemorySuppression(const ScopedScanMemorySuppression&) = delete;
            ScopedScanMemorySuppression& operator=(const ScopedScanMemorySuppression&) = delete;
        };

        [[nodiscard]] bool IsPlayerBaseOrRef(RE::FormID id) noexcept {
            return id == Foundation::kPlayerRefRawId || id == Foundation::kPlayerBaseRawId;
        }

        [[nodiscard]] Foundation::RefId ResolveScannedRef(
            RE::FormID baseId,
            bool allowPlayer,
            const SpatialWorldIndex& idx) noexcept {
            if (baseId == 0) {
                return {};
            }
            if (allowPlayer && IsPlayerBaseOrRef(baseId)) {
                return Foundation::RefId{ Foundation::kPlayerRefRawId };
            }
            const RE::FormID refId = idx.GetRefID(baseId);
            if (refId == 0 || refId == baseId) {
                return {};
            }
            return Foundation::RefId{ refId };
        }

        class VanillaScanMetadataProvider final : public State::IActorMetadataProvider {
        public:
            explicit VanillaScanMetadataProvider(const SpatialWorldIndex& idx) noexcept : idx_(idx) {}

            [[nodiscard]] State::ActorSex GetSex(Foundation::ActorId actor) const noexcept override {
                if (actor.IsNull()) {
                    return State::ActorSex::Unknown;
                }
                const std::uint8_t rawSex = ActorSvc::GetSex(actor.raw());
                if (rawSex == 0) {
                    return State::ActorSex::Male;
                }
                if (rawSex == 1) {
                    return State::ActorSex::Female;
                }
                return State::ActorSex::Unknown;
            }

            [[nodiscard]] Foundation::BaseId GetActorBaseId(Foundation::ActorId actor) const noexcept override {
                if (actor.IsNull()) {
                    return {};
                }
                if (actor.IsPlayer()) {
                    return Foundation::BaseId{ Foundation::kPlayerBaseRawId };
                }
                const RE::FormID baseId = idx_.GetBaseID(actor.raw());
                return baseId != 0 ? Foundation::BaseId{ baseId } : Foundation::BaseId{};
            }

        private:
            const SpatialWorldIndex& idx_;
        };

    }  // namespace

    std::size_t ImportVanillaScannedChildren(
        const std::vector<ScannedChildEntry>& entries,
        bool /*isNewGame*/) {
        if (entries.empty()) {
            return 0;
        }

        ScopedScanMemorySuppression suppressMemories;
        auto& idx = SpatialWorldIndex::GetSingleton();
        auto& lineage = LineageUseCases::GetSingleton();
        const VanillaScanMetadataProvider meta(idx);

        std::size_t importedCount = 0;
        std::size_t deferredCount = 0;

        for (const auto& entry : entries) {
            if (entry.childBaseID == 0) {
                continue;
            }

            Domain::Lineage::VanillaChildImportCandidate candidate{};
            candidate.childBaseId = Foundation::BaseId{ entry.childBaseID };
            candidate.childRefId = ResolveScannedRef(entry.childBaseID, /*allowPlayer=*/false, idx);
            candidate.parentABaseId = Foundation::BaseId{ entry.parentABaseID };
            candidate.parentARefId = ResolveScannedRef(entry.parentABaseID, /*allowPlayer=*/true, idx);
            candidate.parentBBaseId = Foundation::BaseId{ entry.parentBBaseID };
            candidate.parentBRefId = ResolveScannedRef(entry.parentBBaseID, /*allowPlayer=*/true, idx);
            candidate.isAdopted = entry.isAdopted;

            const auto snap = State::WorldStore::GetSingleton().Snapshot();
            if (!snap) {
                continue;
            }

            const Domain::Lineage::VanillaChildImportPlan plan =
                Domain::Lineage::PlanVanillaChildImport(*snap, candidate, meta);

            if (plan.shouldRegisterNow) {
                if (lineage.RegisterChildActor(
                        plan.childRefId.raw(),
                        plan.guardianA.raw(),
                        plan.guardianB.raw(),
                        0,
                        plan.bioMother.raw(),
                        plan.bioFather.raw(),
                        0,
                        static_cast<std::uint8_t>(Foundation::ChildStage::Child),
                        plan.isAdopted,
                        /*sendEvent=*/false)) {
                    ++importedCount;
                }
            }

            if (plan.shouldDeferPending) {
                lineage.AddPendingChild(plan.pendingEntry);
                ++deferredCount;
                MARAS_LOG_INFO(
                    "ScanExistingRelationships: Deferred child Base {:08X} (parents {:08X} / {:08X}, adopted: {}) to pending",
                    plan.pendingEntry.childBaseId.raw(),
                    plan.pendingEntry.parentABaseId.raw(),
                    plan.pendingEntry.parentBBaseId.raw(),
                    plan.pendingEntry.isAdopted);
            }
        }

        MARAS_LOG_INFO(
            "ScanExistingRelationships: Child import complete (scannedEntries={}, imported={}, deferred={})",
            entries.size(), importedCount, deferredCount);
        return importedCount;
    }

}  // namespace MARAS::App
