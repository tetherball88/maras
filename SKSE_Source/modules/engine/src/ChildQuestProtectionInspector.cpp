#include "maras/engine/ChildQuestProtectionInspector.h"

#include "maras/engine/ActorService.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/LocalizationService.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/foundation/StringUtils.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldStore.h"

#include <RE/B/BGSBaseAlias.h>
#include <RE/E/ExtraAliasInstanceArray.h>
#include <RE/E/ExtraPromotedRef.h>

#include <algorithm>
#include <format>
#include <unordered_map>

namespace MARAS::Engine {

    namespace {

        constexpr RE::FormID kPapyrusPersistenceFormId = 0x0000028Au;

        struct ActorQuestAliasSummary {
            bool found{ false };
            bool isReserved{ false };
            bool isQuestObject{ false };
            bool hasPackages{ false };
        };

        struct ActiveModQuestMatch {
            std::string label{};
            std::string canonicalKey{};
        };

        [[nodiscard]] bool IsSkyrimEsmRuntimeId(RE::FormID id) noexcept {
            return id != 0 && (id & 0xFF000000u) == 0x00000000u;
        }

        [[nodiscard]] std::uint32_t ComputeLocalQuestFormId(const RE::TESQuest* quest, const RE::TESFile* origin) noexcept {
            if (!quest) {
                return 0u;
            }
            const RE::FormID raw = quest->GetFormID();
            if ((origin && origin->IsLight()) || (raw & 0xFF000000u) == 0xFE000000u) {
                return raw & 0x00000FFFu;
            }
            return raw & 0x00FFFFFFu;
        }

        [[nodiscard]] std::unordered_map<const RE::TESQuest*, ActorQuestAliasSummary> CollectActorAliasSummaries(
            const RE::Actor* actor) {
            std::unordered_map<const RE::TESQuest*, ActorQuestAliasSummary> out;
            if (!actor) {
                return out;
            }
            auto* aliasExtra = actor->extraList.GetByType<RE::ExtraAliasInstanceArray>();
            if (!aliasExtra) {
                return out;
            }
            RE::BSReadLockGuard aliasGuard(aliasExtra->lock);
            for (const auto* aliasData : aliasExtra->aliases) {
                if (!aliasData || !aliasData->quest) {
                    continue;
                }
                auto& summary = out[aliasData->quest];
                summary.found = true;
                if (aliasData->alias) {
                    const auto flags = aliasData->alias->flags;
                    if (flags.any(RE::BGSBaseAlias::FLAGS::kReserves)) {
                        summary.isReserved = true;
                    }
                    if (flags.any(RE::BGSBaseAlias::FLAGS::kQuestObject)) {
                        summary.isQuestObject = true;
                    }
                }
                if (aliasData->instancedPackages && !aliasData->instancedPackages->empty()) {
                    summary.hasPackages = true;
                }
            }
            return out;
        }

        [[nodiscard]] ActiveModQuestMatch InspectActiveModPromotedQuest(
            const RE::Actor* actor,
            const State::LineageTable* lineage) {
            if (!actor || actor->IsDeleted()) {
                return {};
            }
            const auto* promotedExtra = actor->extraList.GetByType<RE::ExtraPromotedRef>();
            if (!promotedExtra || promotedExtra->promotedRefOwners.empty()) {
                return {};
            }

            const auto aliasSummaries = CollectActorAliasSummaries(actor);

            for (const RE::TESForm* owner : promotedExtra->promotedRefOwners) {
                if (!owner || owner->GetFormID() == kPapyrusPersistenceFormId) {
                    continue;
                }
                const auto* quest = owner->As<RE::TESQuest>();
                if (!quest) {
                    continue;
                }

                const auto* origin = quest->GetFile(0);
                const std::string_view pluginName =
                    (origin && origin->fileName) ? std::string_view(origin->fileName) : std::string_view{};
                const char* rawEdid = quest->GetFormEditorID();
                const std::string_view edid = (rawEdid && rawEdid[0] != '\0') ? std::string_view(rawEdid) : std::string_view{};

                const std::uint32_t localQuestId = ComputeLocalQuestFormId(quest, origin);
                const std::string canonicalKey =
                    Domain::Lineage::FormatCanonicalModQuestKey(pluginName, localQuestId);
                if (lineage && lineage->IsModQuestIgnoredForChildProtection(canonicalKey)) {
                    continue;
                }

                Domain::Lineage::PromotedModQuestCandidate cand{};
                cand.originPluginName = std::string(pluginName);
                cand.questEditorId = std::string(edid);
                cand.isQuestEnabled = quest->IsEnabled();
                cand.isQuestRunning = quest->IsRunning();
                cand.isQuestCompleted = quest->IsCompleted();
                cand.isStartGameEnabled = quest->StartsEnabled();
                cand.hasQuestType = (quest->GetType() != RE::QUEST_DATA::Type::kNone);
                cand.hasObjectives = !quest->objectives.empty();

                if (const auto aliasIt = aliasSummaries.find(quest); aliasIt != aliasSummaries.end()) {
                    cand.aliasFoundForActor = aliasIt->second.found;
                    cand.aliasIsReserved = aliasIt->second.isReserved;
                    cand.aliasIsQuestObject = aliasIt->second.isQuestObject;
                    cand.aliasHasPackages = aliasIt->second.hasPackages;
                }

                if (!Domain::Lineage::ShouldPromotedModQuestProtectChild(cand)) {
                    continue;
                }

                const char* fullName = quest->GetFullName();
                std::string label;
                if (fullName && fullName[0] != '\0') {
                    label = fullName;
                } else if (!edid.empty()) {
                    label = std::string(edid);
                } else {
                    label = std::format("Quest {:08X}", quest->GetFormID());
                }
                if (!pluginName.empty()) {
                    label += std::format(" ({})", pluginName);
                }
                return ActiveModQuestMatch{
                    .label = std::move(label),
                    .canonicalKey = canonicalKey,
                };
            }
            return {};
        }

        [[nodiscard]] bool IsChildManuallyUnblocked(
            const State::LineageTable* lineage,
            RE::FormID rawId,
            RE::FormID refId,
            RE::FormID baseId) noexcept {
            if (!lineage) {
                return false;
            }
            if (rawId != 0 && lineage->IsChildQuestProtectionUnblocked(State::ChildId{ rawId })) {
                return true;
            }
            if (refId != 0 && refId != rawId && lineage->IsChildQuestProtectionUnblocked(State::ChildId{ refId })) {
                return true;
            }
            if (baseId != 0 && baseId != rawId && baseId != refId &&
                lineage->IsChildQuestProtectionUnblocked(State::ChildId{ baseId })) {
                return true;
            }
            return false;
        }

        [[nodiscard]] bool IsAlreadyAdoptedPlayerChild(
            const State::LineageTable* lineage,
            RE::FormID rawId,
            RE::FormID refId) noexcept {
            if (!lineage) {
                return false;
            }
            auto checkRecord = [&](RE::FormID id) noexcept -> bool {
                if (id == 0) {
                    return false;
                }
                const auto* rec = lineage->FindChild(State::ChildId{ id });
                if (!rec) {
                    return false;
                }
                return rec->isAdopted || rec->guardians.HasGuardian(State::ActorId::Player());
            };
            return checkRecord(rawId) || (refId != 0 && refId != rawId && checkRecord(refId));
        }

        [[nodiscard]] ChildQuestProtectionStatus InspectChildWithQuestSnapshot(
            RE::FormID childFormId,
            const Domain::Lineage::ChildQuestStateSnapshot& questSnap,
            const State::LineageTable* lineage) {
            if (childFormId == 0 ||
                childFormId == Foundation::kPlayerRefRawId ||
                Foundation::IsSyntheticChildRawId(childFormId)) {
                return {};
            }

            RE::FormID refId = 0;
            RE::FormID baseId = 0;
            bool isOriginSkyrimEsm = false;

            auto& idx = SpatialWorldIndex::GetSingleton();
            if (const auto entryOpt = idx.FindByFormID(childFormId); entryOpt.has_value()) {
                refId = entryOpt->refFormID;
                baseId = entryOpt->baseFormID;
                if (Foundation::StringUtils::CaseInsensitiveEquals(entryOpt->pluginName, "Skyrim.esm")) {
                    isOriginSkyrimEsm = true;
                }
            }

            if (refId == 0 && baseId == 0) {
                if (auto* form = RE::TESForm::LookupByID(childFormId)) {
                    if (auto* refr = form->As<RE::TESObjectREFR>()) {
                        refId = refr->GetFormID();
                        if (auto* baseObj = refr->GetBaseObject()) {
                            baseId = baseObj->GetFormID();
                            if (const auto* origin = baseObj->GetFile(0);
                                origin && origin->fileName &&
                                Foundation::StringUtils::CaseInsensitiveEquals(origin->fileName, "Skyrim.esm")) {
                                isOriginSkyrimEsm = true;
                            }
                        }
                    } else if (auto* npc = form->As<RE::TESNPC>()) {
                        baseId = npc->GetFormID();
                        if (const auto* origin = npc->GetFile(0);
                            origin && origin->fileName &&
                            Foundation::StringUtils::CaseInsensitiveEquals(origin->fileName, "Skyrim.esm")) {
                            isOriginSkyrimEsm = true;
                        }
                    }
                } else {
                    // Unloaded form not in SpatialWorldIndex: preserve raw ID for Skyrim.esm mod-index 0x00 check
                    refId = childFormId;
                    baseId = childFormId;
                }
            }

            if (IsSkyrimEsmRuntimeId(baseId) || IsSkyrimEsmRuntimeId(refId)) {
                isOriginSkyrimEsm = true;
            }

            ActiveModQuestMatch modMatch{};
            if (questSnap.protectChildrenInModdedQuests) {
                const RE::FormID lookupActorId = refId != 0 ? refId : childFormId;
                const RE::Actor* loadedActor = idx.GetActorFromFormId(lookupActorId);
                if (!loadedActor) {
                    loadedActor = RE::TESForm::LookupByID<RE::Actor>(lookupActorId);
                }
                modMatch = InspectActiveModPromotedQuest(loadedActor, lineage);
            }

            auto underlying = Domain::Lineage::EvaluateChildQuestProtection(
                isOriginSkyrimEsm,
                baseId & 0x00FFFFFFu,
                refId & 0x00FFFFFFu,
                questSnap,
                modMatch.label,
                modMatch.canonicalKey);

            // Never retroactively lock house moves or training for a child the player already adopted
            // solely because of a heuristic external mod quest alias.
            if (underlying.isProtected &&
                underlying.code == Domain::Lineage::ChildQuestProtectionReasonCode::ActiveModQuest &&
                IsAlreadyAdoptedPlayerChild(lineage, childFormId, refId)) {
                underlying = {};
            }

            const bool manuallyUnblocked = IsChildManuallyUnblocked(lineage, childFormId, refId, baseId);
            ChildQuestProtectionStatus status{};
            status.underlying = std::move(underlying);
            status.isManuallyUnblocked = manuallyUnblocked;
            if (!manuallyUnblocked) {
                status.effective = status.underlying;
            }
            return status;
        }

    }  // namespace

    Domain::Lineage::ChildQuestStateSnapshot CaptureChildQuestStateSnapshot(
        bool allowAdoptFjotraAfterQuest,
        bool protectChildrenInModdedQuests) {
        auto& fc = FormCache::GetSingleton();
        auto* db01 = fc.GetDB01();
        auto* t01 = fc.GetT01Quest();
        auto* da08 = fc.GetDA08Quest();
        auto* mq101 = fc.GetMQ101Quest();
        auto* solFree03 = fc.GetSolitudeFreeform03Quest();
        auto* whiterun01 = fc.GetFreeformWhiterun01Quest();

        Domain::Lineage::ChildQuestStateSnapshot snap{};
        snap.db01Completed = (db01 == nullptr) || db01->IsCompleted();
        snap.t01Completed = (t01 == nullptr) || t01->IsCompleted();
        snap.da08Completed = (da08 == nullptr) || da08->IsCompleted();
        snap.mq101Completed = (mq101 == nullptr) || mq101->IsCompleted();
        snap.solitudeFreeform03Completed = (solFree03 == nullptr) || solFree03->IsCompleted();
        snap.freeformWhiterun01ActiveUncompleted =
            (whiterun01 != nullptr) && whiterun01->IsEnabled() && whiterun01->IsRunning() && !whiterun01->IsCompleted();
        snap.allowAdoptFjotraAfterQuest = allowAdoptFjotraAfterQuest;
        snap.protectChildrenInModdedQuests = protectChildrenInModdedQuests;
        return snap;
    }

    ChildQuestProtectionStatus InspectChildQuestProtectionStatus(
        RE::FormID childFormId,
        const ChildQuestProtectionPolicy& policy) {
        const auto questSnap = CaptureChildQuestStateSnapshot(
            policy.allowAdoptFjotraAfterQuest,
            policy.protectChildrenInModdedQuests);
        return InspectChildWithQuestSnapshot(childFormId, questSnap, policy.lineage);
    }

    Domain::Lineage::ChildQuestProtectionResult InspectChildQuestProtection(
        RE::FormID childFormId,
        const ChildQuestProtectionPolicy& policy) {
        return InspectChildQuestProtectionStatus(childFormId, policy).effective;
    }

    std::string LocalizeChildQuestProtectionReason(
        const Domain::Lineage::ChildQuestProtectionResult& result) {
        if (!result.isProtected) {
            return {};
        }
        const std::string fallback = Domain::Lineage::FormatChildQuestProtectionFallbackEn(result);
        const std::string_view key = Domain::Lineage::GetChildQuestProtectionTranslationKey(result.code);
        if (key.empty()) {
            return fallback;
        }
        if (result.code == Domain::Lineage::ChildQuestProtectionReasonCode::ActiveModQuest) {
            const std::string translated = MARAS::TrFmt(
                key,
                { { "quest", result.activeQuestLabel } });
            return (translated.empty() || translated == key) ? fallback : translated;
        }
        return MARAS::TrOr(key, fallback);
    }

    ChildQuestProtectionOverview CollectChildQuestProtectionOverview(
        const ChildQuestProtectionPolicy& policy) {
        const auto questSnap = CaptureChildQuestStateSnapshot(
            policy.allowAdoptFjotraAfterQuest,
            policy.protectChildrenInModdedQuests);
        const auto worldSnap = State::WorldStore::GetSingleton().Snapshot();
        const State::LineageTable* lineage = policy.lineage ? policy.lineage : (worldSnap && worldSnap->lineage ? worldSnap->lineage.get() : nullptr);
        const auto childEntries = SpatialWorldIndex::GetSingleton().GetAllEntries(NPCFilter::ChildOnly);

        ChildQuestProtectionOverview overview{};
        overview.protectedChildren.reserve(12);

        for (const auto& entry : childEntries) {
            const RE::FormID primaryId = entry.refFormID != 0 ? entry.refFormID : entry.baseFormID;
            if (primaryId == 0 || entry.IsKnownDisabledFallback()) {
                continue;
            }
            if (lineage &&
                (lineage->IsRetiredPlacedChildSource(primaryId) ||
                 (entry.baseFormID != 0 && lineage->IsRetiredPlacedChildSource(entry.baseFormID)))) {
                continue;
            }
            if (const auto* actor = SpatialWorldIndex::GetSingleton().GetActorFromFormId(primaryId);
                actor && (actor->IsDeleted() || actor->IsDead() ||
                          (actor->IsDisabled() &&
                           !(lineage && lineage->FindChild(State::ChildId{ primaryId }))))) {
                continue;
            }

            const auto status = InspectChildWithQuestSnapshot(primaryId, questSnap, lineage);
            if (!status.effective.isProtected) {
                continue;
            }

            std::string name = entry.nameDisplay;
            if (name.empty()) {
                name = ActorSvc::GetName(primaryId);
            }

            const bool canIgnoreQuest =
                status.effective.code == Domain::Lineage::ChildQuestProtectionReasonCode::ActiveModQuest &&
                !status.effective.activeQuestKey.empty();

            overview.protectedChildren.push_back(ProtectedChildSummary{
                .formId = primaryId,
                .name = std::move(name),
                .pluginName = entry.pluginName,
                .questCode = status.effective.questCode,
                .reason = LocalizeChildQuestProtectionReason(status.effective),
                .activeQuestKey = status.effective.activeQuestKey,
                .activeQuestLabel = status.effective.activeQuestLabel,
                .isPermanent = status.effective.isPermanent,
                .canIgnoreQuest = canIgnoreQuest,
            });
        }

        if (lineage) {
            auto& idx = SpatialWorldIndex::GetSingleton();
            for (const State::ChildId cid : lineage->AllQuestProtectionUnblockedChildren()) {
                const RE::FormID rawId = cid.raw();
                if (rawId == 0) {
                    continue;
                }
                std::string name;
                std::string pluginName;
                if (const auto entryOpt = idx.FindByFormID(rawId); entryOpt.has_value()) {
                    name = entryOpt->nameDisplay;
                    pluginName = entryOpt->pluginName;
                }
                if (name.empty()) {
                    name = ActorSvc::GetName(rawId);
                }
                if (name.empty()) {
                    name = std::format("Child {:08X}", rawId);
                }

                const auto status = InspectChildWithQuestSnapshot(rawId, questSnap, lineage);
                overview.unblockedChildren.push_back(UnblockedChildSummary{
                    .formId = rawId,
                    .name = std::move(name),
                    .pluginName = std::move(pluginName),
                    .underlyingReason = status.underlying.isProtected
                                            ? LocalizeChildQuestProtectionReason(status.underlying)
                                            : std::string{},
                    .isPermanent = status.underlying.isPermanent,
                });
            }

            for (const auto& [questKey, label] : lineage->AllQuestProtectionIgnoredQuests()) {
                overview.ignoredQuests.push_back(IgnoredModQuestSummary{
                    .questKey = questKey,
                    .label = label.empty() ? questKey : label,
                });
            }
        }

        std::sort(overview.protectedChildren.begin(), overview.protectedChildren.end(),
                  [](const ProtectedChildSummary& a, const ProtectedChildSummary& b) {
                      if (a.name != b.name) {
                          return a.name < b.name;
                      }
                      return a.formId < b.formId;
                  });
        std::sort(overview.unblockedChildren.begin(), overview.unblockedChildren.end(),
                  [](const UnblockedChildSummary& a, const UnblockedChildSummary& b) {
                      if (a.name != b.name) {
                          return a.name < b.name;
                      }
                      return a.formId < b.formId;
                  });
        std::sort(overview.ignoredQuests.begin(), overview.ignoredQuests.end(),
                  [](const IgnoredModQuestSummary& a, const IgnoredModQuestSummary& b) {
                      if (a.label != b.label) {
                          return a.label < b.label;
                      }
                      return a.questKey < b.questKey;
                  });

        return overview;
    }

}  // namespace MARAS::Engine
