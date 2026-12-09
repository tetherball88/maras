#include "maras/engine/TemporaryActorPersistence.h"

#include "maras/domain/household/TemporaryActorPersistenceRules.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/PackageReconciler.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/StringUtils.h"
#include "maras/foundation/StrongIds.h"

#include <RE/E/ExtraPromotedRef.h>

#include <algorithm>
#include <format>
#include <mutex>
#include <string>
#include <unordered_set>

namespace MARAS::Engine {

    namespace {

        constexpr const char* kSyncPersistedActorsEvent = "maras_sync_persisted_actors";

        constexpr RE::FormID kPapyrusPersistenceFormId = 0x0000028Au;

        std::mutex g_syncedIdsMutex;
        std::unordered_set<RE::FormID> g_lastSyncedPersistedIds;

        [[nodiscard]] bool IsAlreadyInLastSyncedSet(RE::FormID actorId) noexcept {
            std::lock_guard lock(g_syncedIdsMutex);
            return g_lastSyncedPersistedIds.contains(actorId);
        }

        [[nodiscard]] bool IsTransientMarasOrVanillaLifecycleOwner(const RE::TESForm* owner) noexcept {
            if (!owner) {
                return true;
            }
            // SkyrimVM adds PapyrusPersistenceForm (0x28A) whenever any Papyrus stack frame or
            // script array holds a ref — including AdoptChild() itself and our own persistedTempActors.
            if (owner->GetFormID() == kPapyrusPersistenceFormId) {
                return true;
            }
            const auto& fc = FormCache::GetSingleton();
            if (owner == fc.GetBYOHRelationshipAdoptionQuest() ||
                owner == fc.GetRelationshipMarriageFinQuest()) {
                return true;
            }
            if (const auto* origin = owner->GetFile(0);
                origin && origin->fileName &&
                Foundation::StringUtils::CaseInsensitiveEquals(origin->fileName, "TT_MARAS.esp")) {
                return true;
            }
            // Non-StartGameEnabled quests (e.g. WITavern, WIKill05, WE* radiant scenes) stop
            // once the player leaves the cell and cannot be relied on for permanent persistence.
            if (const auto* quest = owner->As<RE::TESQuest>(); quest && !quest->StartsEnabled()) {
                return true;
            }
            return false;
        }

        [[nodiscard]] bool HasPermanentExternalPromoter(const RE::Actor* actor) noexcept {
            const auto* promotedExtra = actor->extraList.GetByType<RE::ExtraPromotedRef>();
            if (!promotedExtra) {
                return false;
            }
            for (const RE::TESForm* owner : promotedExtra->promotedRefOwners) {
                if (owner && !IsTransientMarasOrVanillaLifecycleOwner(owner)) {
                    return true;
                }
            }
            return false;
        }

        [[nodiscard]] std::string FormatPromotedOwners(const RE::Actor* actor) {
            const auto* promotedExtra = actor ? actor->extraList.GetByType<RE::ExtraPromotedRef>() : nullptr;
            if (!promotedExtra || promotedExtra->promotedRefOwners.empty()) {
                return "none";
            }
            std::string out;
            for (std::uint32_t i = 0; i < promotedExtra->promotedRefOwners.size(); ++i) {
                if (i > 0) {
                    out += ", ";
                }
                const RE::TESForm* owner = promotedExtra->promotedRefOwners[i];
                if (!owner) {
                    out += "null";
                    continue;
                }
                const char* edid = owner->GetFormEditorID();
                const auto* origin = owner->GetFile(0);
                const char* plugin = (origin && origin->fileName) ? origin->fileName : "?";
                out += std::format("{:08X} '{}' ({})",
                                   owner->GetFormID(),
                                   (edid && edid[0] != '\0') ? edid : "",
                                   plugin);
            }
            return out;
        }

    }  // namespace

    bool NeedsTemporaryPersistence(const RE::Actor* actor, bool alreadyPersisted) noexcept {
        if (!actor || actor->IsDeleted() || actor->IsDead() || actor->IsPlayerRef()) {
            return false;
        }
        const bool isPersistent = actor->IsPersistent();
        const bool hasPromotedExtra = actor->extraList.HasType(RE::ExtraDataType::kPromotedRef);
        const bool hasPermanentExternal = hasPromotedExtra && HasPermanentExternalPromoter(actor);
        return Domain::Household::ShouldPersistTrackedActor(Domain::Household::ActorPersistenceProbe{
            .isPersistentFlag = isPersistent,
            .hasPromotedRefExtra = hasPromotedExtra,
            .hasPermanentExternalPromoter = hasPermanentExternal,
            .alreadyPersistedByMaras = alreadyPersisted
        });
    }

    std::vector<RE::Actor*> CollectTrackedTemporaryActors(
        const State::WorldStateSnapshot& snap,
        std::span<RE::Actor* const> currentPersisted) {
        std::unordered_set<RE::FormID> currentIds;
        currentIds.reserve(currentPersisted.size());
        for (const RE::Actor* actor : currentPersisted) {
            if (actor && !actor->IsDeleted()) {
                currentIds.insert(actor->GetFormID());
            }
        }

        const auto trackedIds = Domain::Household::CollectTrackedPhysicalActorIds(snap);
        std::vector<RE::Actor*> result;
        result.reserve((std::min)(currentIds.size() + 4u, Domain::Household::kMaxPapyrusPersistedActors));
        std::unordered_set<RE::FormID> nextSyncedIds;
        nextSyncedIds.reserve(result.capacity());
        std::vector<std::uint32_t> newlyPromotedIds;
        std::size_t truncatedCount = 0u;

        for (const RE::FormID id : trackedIds) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            if (!actor || actor->IsDeleted() || actor->IsDead()) {
                continue;
            }
            const bool alreadyPersisted = currentIds.contains(id);
            if (NeedsTemporaryPersistence(actor, alreadyPersisted)) {
                if (result.size() >= Domain::Household::kMaxPapyrusPersistedActors) {
                    ++truncatedCount;
                    continue;
                }
                result.push_back(actor);
                nextSyncedIds.insert(id);
                if (!alreadyPersisted) {
                    newlyPromotedIds.push_back(id);
                }
            }
        }

        {
            std::lock_guard lock(g_syncedIdsMutex);
            g_lastSyncedPersistedIds = std::move(nextSyncedIds);
        }

        if (truncatedCount > 0u) {
            MARAS_LOG_WARN(
                "[TempPersist] Reached Papyrus Array::MAX_SIZE ({}) cap; omitted {} lower-priority temporary tracked actor(s)",
                Domain::Household::kMaxPapyrusPersistedActors, truncatedCount);
        }

        if (!result.empty() || !currentIds.empty()) {
            MARAS_LOG_DEBUG(
                "[TempPersist] Synced Papyrus temporary-actor persistence list: {} -> {} actor(s)",
                currentIds.size(), result.size());
        }

        if (!newlyPromotedIds.empty()) {
            auto dependentChildren =
                Domain::Household::CollectDependentDynamicFollowChildren(snap, newlyPromotedIds);
            if (!dependentChildren.empty()) {
                MARAS::AddCurrentEpochTask(
                    "TempPersist::ReconcilePromotedParentChildren",
                    [children = std::move(dependentChildren)]() {
                        std::lock_guard lock(MARAS::GetPapyrusMutex());
                        for (const RE::FormID cid : children) {
                            PackageReconciler::GetSingleton().ReconcileActor(cid);
                        }
                    });
            }
        }
        return result;
    }

    void NotifyActorTrackedForPersistence(RE::FormID actorId) {
        if (!Foundation::HasPhysicalActorRawId(actorId) ||
            actorId == Foundation::kPlayerRefRawId ||
            actorId == Foundation::kPlayerBaseRawId) {
            return;
        }
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(actorId);
        if (!actor || actor->IsDeleted() || actor->IsDead() || actor->IsPlayerRef()) {
            return;
        }
        const bool isPersistent = actor->IsPersistent();
        if (isPersistent && IsAlreadyInLastSyncedSet(actorId)) {
            return;
        }
        const bool hasPromotedExtra = actor->extraList.HasType(RE::ExtraDataType::kPromotedRef);
        const char* actorName = actor->GetDisplayFullName() ? actor->GetDisplayFullName() : "";
        if (!NeedsTemporaryPersistence(actor, /*alreadyPersisted=*/false)) {
            if (hasPromotedExtra) {
                MARAS_LOG_DEBUG(
                    "[TempPersist] Skipping {:08X} ('{}'): isPersistent={}, hasPromotedExtra=true, owners=[{}]",
                    actorId, actorName, isPersistent, FormatPromotedOwners(actor));
            }
            return;
        }
        MARAS_LOG_DEBUG(
            "[TempPersist] Requesting Papyrus persistence sync for {:08X} ('{}'): isPersistent={}, hasPromotedExtra={}, owners=[{}]",
            actorId, actorName, isPersistent, hasPromotedExtra, FormatPromotedOwners(actor));
        EmitModCallbackEvent(kSyncPersistedActorsEvent, "", 0.0f, nullptr);
    }

    void NotifyTrackedActorSetShrank() {
        EmitModCallbackEvent(kSyncPersistedActorsEvent, "", 0.0f, nullptr);
    }

    void RevertTemporaryActorPersistence() noexcept {
        std::lock_guard lock(g_syncedIdsMutex);
        g_lastSyncedPersistedIds.clear();
    }

}  // namespace MARAS::Engine
