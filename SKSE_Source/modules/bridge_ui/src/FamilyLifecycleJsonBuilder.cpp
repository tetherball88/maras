#include "maras/bridge_ui/FamilyLifecycleJsonBuilder.h"

#include "maras/engine/ActorService.h"
#include "maras/engine/LocalizationService.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/foundation/StringUtils.h"

#include <RE/Skyrim.h>

#include <charconv>
#include <format>
#include <string>
#include <string_view>

namespace MARAS::Bridge::Ui {

    namespace {

        [[nodiscard]] std::string FormIdToHex(std::uint32_t id) {
            return id == 0 ? std::string{} : std::format("{:08X}", id);
        }

        [[nodiscard]] RE::FormID HexToFormId(std::string_view raw) {
            std::string trimmed = MARAS::Foundation::StringUtils::TrimStd(raw);
            if (trimmed.size() >= 2 && trimmed[0] == '0' && (trimmed[1] == 'x' || trimmed[1] == 'X')) {
                trimmed = trimmed.substr(2);
            }
            if (trimmed.empty() || trimmed.size() > 8) {
                return 0;
            }
            std::uint32_t parsed = 0;
            const auto [ptr, ec] = std::from_chars(trimmed.data(), trimmed.data() + trimmed.size(), parsed, 16);
            return (ec == std::errc{} && ptr == trimmed.data() + trimmed.size()) ? static_cast<RE::FormID>(parsed) : 0;
        }

        [[nodiscard]] RE::FormID ResolveToPlacedRefId(RE::FormID id) {
            if (id == 0 || id == MARAS::Foundation::kPlayerRefRawId) {
                return id;
            }
            if (auto* refr = MARAS::ActorSvc::GetReference(id)) {
                return refr->GetFormID();
            }
            const RE::FormID ref = MARAS::SpatialWorldIndex::GetSingleton().GetRefID(id);
            return ref != 0 ? ref : id;
        }

        [[nodiscard]] std::string GetStr(const nlohmann::json& j, std::string_view key) {
            if (!j.is_object()) {
                return {};
            }
            const auto it = j.find(key);
            return (it != j.end() && it->is_string()) ? it->get<std::string>() : std::string{};
        }

        [[nodiscard]] std::int32_t GetInt(const nlohmann::json& j, std::string_view key, std::int32_t defVal) {
            if (!j.is_object()) {
                return defVal;
            }
            const auto it = j.find(key);
            if (it == j.end() || it->is_null()) {
                return defVal;
            }
            if (it->is_number_integer() || it->is_number_unsigned()) {
                return static_cast<std::int32_t>(it->get<std::int64_t>());
            }
            if (it->is_number_float()) {
                return static_cast<std::int32_t>(it->get<double>());
            }
            return defVal;
        }

        [[nodiscard]] std::string ResolveDisplayActorName(MARAS::State::ActorId actor) {
            if (actor.IsNull() || actor.IsUnknownFather()) {
                return {};
            }
            if (actor.IsPlayer()) {
                if (auto* p = RE::PlayerCharacter::GetSingleton()) {
                    const char* n = p->GetName();
                    if (n && n[0] != '\0') {
                        return n;
                    }
                }
                return "Player";
            }
            if (const auto name = MARAS::SpatialWorldIndex::GetSingleton().GetName(actor.raw()); !name.empty()) {
                return name;
            }
            if (auto* a = RE::TESForm::LookupByID<RE::Actor>(actor.raw())) {
                const char* n = a->GetName();
                if (n && n[0] != '\0') {
                    return n;
                }
            }
            return std::format("{:08X}", actor.raw());
        }

        [[nodiscard]] std::string BuildPerceivedParentNames(
            const MARAS::Projection::PerspectiveView& view,
            MARAS::State::ChildId childId,
            std::string_view fallbackNames) {
            const auto perceived = view.GetPerceivedChild(childId);
            if (!perceived.has_value()) {
                return std::string(fallbackNames);
            }

            MARAS::State::ActorId pA{};
            MARAS::State::ActorId pB{};
            auto pushUnique = [&](MARAS::State::ActorId cand) {
                if (cand.IsNull() || cand.IsUnknownFather() || cand == pA || cand == pB) {
                    return;
                }
                if (pA.IsNull()) {
                    pA = cand;
                } else if (pB.IsNull()) {
                    pB = cand;
                }
            };

            if (perceived->guardians.HasAnyGuardian()) {
                for (const auto g : perceived->guardians.AsArray()) {
                    pushUnique(g);
                }
            } else if (!perceived->isAdopted) {
                pushUnique(perceived->bioMother);
                pushUnique(perceived->perceivedBioFather);
            }

            const std::string nA = ResolveDisplayActorName(pA);
            const std::string nB = ResolveDisplayActorName(pB);
            if (nA.empty() && nB.empty()) {
                return std::string(fallbackNames);
            }
            if (nA.empty()) {
                return nB;
            }
            return nB.empty() ? nA : (nA + " & " + nB);
        }

    }  // namespace

    nlohmann::json BuildFamilyLifecycleResultsJson(
        const std::vector<MARAS::App::FamilyLifecycleSuggestion>& results,
        bool usedLlm,
        const MARAS::Projection::PerspectiveView& view) {
        nlohmann::json arr = nlohmann::json::array();
        int idx = 0;
        for (const auto& r : results) {
            const std::string itemId = !r.id.empty() ? r.id : std::format("{}_{}", r.kind, idx);
            ++idx;

            nlohmann::json item;
            item["id"] = itemId;
            item["kind"] = r.kind;
            item["selected"] = true;

            if (r.kind == "birth") {
                bool affairVisible = view.IsOmniscient();
                if (!affairVisible && r.isPhysicalAffair && r.motherFormID != 0 && r.fatherFormID != 0) {
                    const MARAS::State::ActorId mother{ r.motherFormID };
                    const MARAS::State::ActorId father{ r.fatherFormID };
                    for (const auto& aff : view.GetKnownAffairsInvolving(mother)) {
                        if ((aff.cheater == mother && aff.paramour == father) ||
                            (aff.cheater == father && aff.paramour == mother)) {
                            affairVisible = true;
                            break;
                        }
                    }
                }
                const bool maskSecret = (r.isPhysicalAffair && !affairVisible);

                item["motherFormId"] = FormIdToHex(r.motherFormID);
                item["motherName"] = r.motherName;
                item["fatherFormId"] = maskSecret ? std::string{} : FormIdToHex(r.fatherFormID);
                item["fatherName"] = maskSecret ? MARAS::Tr("common.unknown") : r.fatherName;
                item["isPlayerPartnerSideRelation"] = maskSecret ? false : r.isPlayerPartnerSideRelation;
                item["isPhysicalAffair"] = maskSecret ? false : r.isPhysicalAffair;
                item["isOpenLover"] = r.isOpenLover;
                item["isMaskedSecret"] = maskSecret;
                item["relationshipStatus"] = maskSecret ? "private" : r.relationshipStatus;
                item["reason"] = maskSecret
                                     ? MARAS::TrFmt("common.matchmaking_masked_closer",
                                                    { { "actorA", r.motherName }, { "actorB", MARAS::Tr("common.unknown") } })
                                     : r.reason;
            } else {
                item["childFormId"] = FormIdToHex(r.childFormID);
                item["childName"] = r.childName;
                item["parentNames"] = BuildPerceivedParentNames(
                    view, MARAS::State::ChildId{ r.childFormID }, r.parentNames);
                item["trainingClassIndex"] = r.trainingClassIndex;
                item["trainingClassId"] = r.trainingClassId;
                item["trainingClassName"] = r.trainingClassName;
                item["trainingLocationName"] = r.trainingLocationName;
                item["reason"] = r.reason;
            }
            arr.push_back(std::move(item));
        }

        nlohmann::json payload;
        payload["results"] = std::move(arr);
        payload["usedLlm"] = usedLlm;
        return payload;
    }

    MARAS::App::ManualChildCreationRequest ParseManualChildCreationRequest(const nlohmann::json& payload) {
        MARAS::App::ManualChildCreationRequest req{};
        req.parentA = ResolveToPlacedRefId(HexToFormId(GetStr(payload, "parentA")));
        req.parentB = ResolveToPlacedRefId(HexToFormId(GetStr(payload, "parentB")));
        const int rawGender = GetInt(payload, "gender", 2);
        req.gender = (rawGender >= 0 && rawGender <= 2) ? static_cast<std::uint8_t>(rawGender) : 2u;
        const int rawStage = GetInt(payload, "stage", 0);
        if (rawStage == 0) {
            req.stage = MARAS::Foundation::ChildStage::Unborn;
        } else if (rawStage == 1) {
            req.stage = MARAS::Foundation::ChildStage::Infant;
        } else {
            req.stage = MARAS::Foundation::ChildStage::Child;
        }
        req.customName = GetStr(payload, "name");
        if (payload.is_object() && payload.contains("secretFromPartner") && payload["secretFromPartner"].is_boolean()) {
            req.secretFromPartner = payload["secretFromPartner"].get<bool>();
        }
        return req;
    }

    bool ApplyFamilyLifecycleSuggestionFromJson(const nlohmann::json& payload) {
        auto& family = MARAS::App::FamilyLifecycleCoordinator::GetSingleton();
        const std::string id = GetStr(payload, "id");
        if (!id.empty() && family.ApplyManualFamilySuggestionById(id)) {
            return true;
        }

        const std::string kind = GetStr(payload, "kind");
        if (kind == "birth") {
            const RE::FormID motherId = ResolveToPlacedRefId(HexToFormId(GetStr(payload, "motherFormId")));
            const RE::FormID fatherId = ResolveToPlacedRefId(HexToFormId(GetStr(payload, "fatherFormId")));
            return family.ApplyManualFamilyBirth(motherId, fatherId, GetStr(payload, "reason"));
        }
        if (kind == "training") {
            const RE::FormID childId = HexToFormId(GetStr(payload, "childFormId"));
            const std::int32_t classIdx = GetInt(payload, "trainingClassIndex", -1);
            return family.ApplyManualFamilyTraining(childId, classIdx, GetStr(payload, "reason"));
        }
        return false;
    }

}  // namespace MARAS::Bridge::Ui

