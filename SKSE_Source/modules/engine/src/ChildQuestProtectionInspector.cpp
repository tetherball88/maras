#include "maras/engine/ChildQuestProtectionInspector.h"

#include "maras/engine/ActorService.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/LocalizationService.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/foundation/StringUtils.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldStore.h"

#include <RE/E/ExtraPromotedRef.h>

#include <algorithm>
#include <format>

namespace MARAS::Engine {

    namespace {

        constexpr RE::FormID kPapyrusPersistenceFormId = 0x0000028Au;

        [[nodiscard]] bool IsSkyrimEsmRuntimeId(RE::FormID id) noexcept {
            return id != 0 && (id & 0xFF000000u) == 0x00000000u;
        }

        [[nodiscard]] std::string InspectActiveModPromotedQuestLabel(const RE::Actor* actor) {
            if (!actor || actor->IsDeleted()) {
                return {};
            }
            const auto* promotedExtra = actor->extraList.GetByType<RE::ExtraPromotedRef>();
            if (!promotedExtra || promotedExtra->promotedRefOwners.empty()) {
                return {};
            }
            for (const RE::TESForm* owner : promotedExtra->promotedRefOwners) {
                if (!owner || owner->GetFormID() == kPapyrusPersistenceFormId) {
                    continue;
                }
                const auto* quest = owner->As<RE::TESQuest>();
                if (!quest || !quest->IsRunning() || quest->IsCompleted()) {
                    continue;
                }
                const auto* origin = quest->GetFile(0);
                const std::string_view pluginName =
                    (origin && origin->fileName) ? std::string_view(origin->fileName) : std::string_view{};
                const char* rawEdid = quest->GetFormEditorID();
                const std::string_view edid = (rawEdid && rawEdid[0] != '\0') ? std::string_view(rawEdid) : std::string_view{};

                if (Domain::Lineage::ShouldIgnorePromotedQuestForChildProtection(pluginName, edid)) {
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
                return label;
            }
            return {};
        }

        [[nodiscard]] Domain::Lineage::ChildQuestProtectionResult InspectChildWithQuestSnapshot(
            RE::FormID childFormId,
            const Domain::Lineage::ChildQuestStateSnapshot& questSnap) {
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

            const RE::FormID lookupActorId = refId != 0 ? refId : childFormId;
            const RE::Actor* loadedActor = idx.GetActorFromFormId(lookupActorId);
            if (!loadedActor) {
                loadedActor = RE::TESForm::LookupByID<RE::Actor>(lookupActorId);
            }
            const std::string activeModQuestLabel = InspectActiveModPromotedQuestLabel(loadedActor);

            return Domain::Lineage::EvaluateChildQuestProtection(
                isOriginSkyrimEsm,
                baseId & 0x00FFFFFFu,
                refId & 0x00FFFFFFu,
                questSnap,
                activeModQuestLabel);
        }

    }  // namespace

    Domain::Lineage::ChildQuestStateSnapshot CaptureChildQuestStateSnapshot(
        bool allowAdoptFjotraAfterQuest) {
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
            (whiterun01 != nullptr) && whiterun01->IsRunning() && !whiterun01->IsCompleted();
        snap.allowAdoptFjotraAfterQuest = allowAdoptFjotraAfterQuest;
        return snap;
    }

    Domain::Lineage::ChildQuestProtectionResult InspectChildQuestProtection(
        RE::FormID childFormId,
        bool allowAdoptFjotraAfterQuest) {
        const auto questSnap = CaptureChildQuestStateSnapshot(allowAdoptFjotraAfterQuest);
        return InspectChildWithQuestSnapshot(childFormId, questSnap);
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

    std::vector<ProtectedChildSummary> CollectAllQuestProtectedChildren(
        bool allowAdoptFjotraAfterQuest) {
        const auto questSnap = CaptureChildQuestStateSnapshot(allowAdoptFjotraAfterQuest);
        const auto worldSnap = State::WorldStore::GetSingleton().Snapshot();
        const auto childEntries = SpatialWorldIndex::GetSingleton().GetAllEntries(NPCFilter::ChildOnly);

        std::vector<ProtectedChildSummary> out;
        out.reserve(12);

        for (const auto& entry : childEntries) {
            const RE::FormID primaryId = entry.refFormID != 0 ? entry.refFormID : entry.baseFormID;
            if (primaryId == 0 || entry.IsKnownDisabledFallback()) {
                continue;
            }
            if (worldSnap && worldSnap->lineage &&
                (worldSnap->lineage->IsRetiredPlacedChildSource(primaryId) ||
                 (entry.baseFormID != 0 && worldSnap->lineage->IsRetiredPlacedChildSource(entry.baseFormID)))) {
                continue;
            }
            if (const auto* actor = SpatialWorldIndex::GetSingleton().GetActorFromFormId(primaryId);
                actor && (actor->IsDeleted() || actor->IsDead() ||
                          (actor->IsDisabled() &&
                           !(worldSnap && worldSnap->lineage &&
                             worldSnap->lineage->FindChild(State::ChildId{ primaryId }))))) {
                continue;
            }

            const auto res = InspectChildWithQuestSnapshot(primaryId, questSnap);
            if (!res.isProtected) {
                continue;
            }

            std::string name = entry.nameDisplay;
            if (name.empty()) {
                name = ActorSvc::GetName(primaryId);
            }

            out.push_back(ProtectedChildSummary{
                .formId = primaryId,
                .name = std::move(name),
                .pluginName = entry.pluginName,
                .questCode = res.questCode,
                .reason = LocalizeChildQuestProtectionReason(res),
                .isPermanent = res.isPermanent,
            });
        }

        std::sort(out.begin(), out.end(), [](const ProtectedChildSummary& a, const ProtectedChildSummary& b) {
            if (a.name != b.name) {
                return a.name < b.name;
            }
            return a.formId < b.formId;
        });

        return out;
    }

}  // namespace MARAS::Engine
