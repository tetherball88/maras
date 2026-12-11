#include "maras/bridge_ui/PersonalHistoryJsonBuilder.h"

#include "maras/app/AppContext.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/LocalizationService.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/engine/TrainingCatalogLoader.h"
#include "maras/foundation/StrongIds.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <vector>

namespace MARAS::Bridge::Ui {

    namespace {

        [[nodiscard]] std::string FormatHexId(RE::FormID id) {
            return std::format("{:08X}", id);
        }

        [[nodiscard]] std::string KindToString(State::PersonalHistoryKind kind) {
            switch (kind) {
                case State::PersonalHistoryKind::AffectionChange: return "affection";
                case State::PersonalHistoryKind::ChildMilestone: return "child_milestone";
                case State::PersonalHistoryKind::MarasMemory: return "maras_memory";
                case State::PersonalHistoryKind::IntimateScene: return "intimate_scene";
                case State::PersonalHistoryKind::LifeEvent: return "life_event";
                default: return "affection";
            }
        }

        [[nodiscard]] std::string ResolveDisplayName(
            RE::FormID id,
            const MARAS::Projection::PerspectiveView& view) {
            if (id == 0 || id == Foundation::kUnknownFatherRawId) {
                return {};
            }
            if (id == Foundation::kPlayerRefRawId) {
                if (auto* player = RE::PlayerCharacter::GetSingleton();
                    player && player->GetDisplayFullName() && player->GetDisplayFullName()[0] != '\0') {
                    return player->GetDisplayFullName();
                }
                return "Player";
            }
            if (auto perceivedChild = view.GetPerceivedChild(State::ChildId{ id });
                perceivedChild.has_value() && !perceivedChild->name.empty()) {
                return perceivedChild->name;
            }
            if (const auto* dec = view.Deceased().FindByActor(State::ActorId{ id });
                dec && !dec->name.empty()) {
                return dec->name;
            }
            auto& spatial = SpatialWorldIndex::GetSingleton();
            if (std::string n = spatial.GetName(id); !n.empty()) {
                return n;
            }
            return ActorSvc::GetName(id);
        }

        [[nodiscard]] nlohmann::json SerializeHistoryEntryJson(
            State::ActorId subject,
            const State::PersonalHistoryEntry& entry,
            const MARAS::Projection::PerspectiveView& view) {
            nlohmann::json obj;
            obj["seqId"] = entry.seqId;
            obj["kind"] = KindToString(entry.kind);
            obj["gameDay"] = (std::isnan(entry.gameDay) || entry.gameDay < 0.0f) ? -1.0f : entry.gameDay;
            obj["code"] = entry.code;
            obj["delta"] = std::round(entry.delta * 100.0) / 100.0;
            obj["resultingScore"] = entry.resultingScore;
            if (entry.kind == State::PersonalHistoryKind::ChildMilestone &&
                entry.code == State::PersonalHistoryCodes::kChildDaedricBlessing &&
                !entry.text.empty()) {
                const auto* spec =
                    Engine::TrainingCatalogLoader::GetSingleton().GetCatalog().FindDaedricBlessingById(entry.text);
                obj["text"] = Engine::LocalizationService::GetSingleton().ResolveDaedricBlessingName(
                    entry.text, spec ? std::string_view{ spec->name } : std::string_view{ entry.text });
            } else {
                obj["text"] = entry.text;
            }
            obj["secondaryText"] = entry.secondaryText;
            obj["isSecret"] = (view.Mode() == Projection::ViewerMode::DashboardIntrigue)
                ? false
                : view.IsPersonalHistoryEntrySecretForDashboard(subject, entry);
            if (!entry.relatedActor.IsNull() && !entry.relatedActor.IsUnknownFather()) {
                obj["relatedActorId"] = FormatHexId(entry.relatedActor.raw());
                obj["relatedActorName"] = ResolveDisplayName(entry.relatedActor.raw(), view);
            }
            return obj;
        }

    }  // namespace

    nlohmann::json BuildPersonalHistoryJson(
        RE::FormID subjectFormId,
        const MARAS::Projection::PerspectiveView& view,
        bool includeSkyrimNetMemories) {
        nlohmann::json root;
        root["formId"] = FormatHexId(subjectFormId);

        const auto visible = view.GetVisiblePersonalHistory(State::ActorId{ subjectFormId });
        nlohmann::json entriesArr = nlohmann::json::array();
        for (const auto& entry : visible) {
            entriesArr.push_back(SerializeHistoryEntryJson(State::ActorId{ subjectFormId }, entry, view));
        }
        root["entries"] = std::move(entriesArr);

        // Today's pending daily affection breakdown (read-only)
        nlohmann::json dailyObj = nlohmann::json::object();
        const auto& allDaily = view.Affection().AllDaily();
        if (const auto it = allDaily.find(State::ActorId{ subjectFormId }); it != allDaily.end()) {
            for (const auto& [typeKey, amount] : it->second) {
                if (std::abs(amount) >= 0.01f) {
                    dailyObj[typeKey] = std::round(amount * 100.0) / 100.0;
                }
            }
        }
        root["todayDailyAffection"] = std::move(dailyObj);

        const auto& sn = MARAS::App::GetSkyrimNetGateway();
        const bool snAvailable = sn.IsAvailable();
        root["skyrimNetAvailable"] = snAvailable;
        root["skyrimNetMemoriesLoaded"] = false;

        nlohmann::json snArr = nlohmann::json::array();
        if (includeSkyrimNetMemories && snAvailable &&
            subjectFormId != 0 &&
            subjectFormId != Foundation::kPlayerRefRawId &&
            !Foundation::IsSyntheticChildRawId(subjectFormId)) {
            const auto mems = sn.QueryActorMemoriesDetailed(subjectFormId, 25);
            const State::ActorId subjectActor{ subjectFormId };
            for (const auto& m : mems) {
                if (view.IsHiddenMarasMemoryContent(subjectActor, m.content)) {
                    continue;
                }
                nlohmann::json mObj;
                mObj["id"] = m.id;
                mObj["content"] = m.content;
                mObj["type"] = m.type;
                mObj["emotion"] = m.emotion;
                mObj["location"] = m.location;
                mObj["importance"] = std::round(m.importance * 100.0) / 100.0;
                if (m.gameDay >= 0.0) {
                    mObj["gameDay"] = m.gameDay;
                }
                mObj["timestamp"] = m.timestamp;
                snArr.push_back(std::move(mObj));
            }
            root["skyrimNetMemoriesLoaded"] = true;
        }
        root["skyrimNetMemories"] = std::move(snArr);

        return root;
    }

    nlohmann::json BuildWorldChronicleHistoryJson(const MARAS::Projection::PerspectiveView& view) {
        nlohmann::json arr = nlohmann::json::array();
        const auto events = view.GetVisibleWorldChronicleEvents();
        for (const auto& ev : events) {
            nlohmann::json obj;
            obj["seqId"] = ev.seqId;
            obj["kind"] = KindToString(ev.kind);
            obj["gameDay"] = (std::isnan(ev.gameDay) || ev.gameDay < 0.0f) ? -1.0f : ev.gameDay;
            obj["code"] = ev.code;
            obj["text"] = ev.text;
            obj["secondaryText"] = ev.secondaryText;
            obj["involvesPlayer"] = ev.involvesPlayer;
            obj["isSecret"] = ev.isSecret;
            if (!ev.subject.IsNull() && !ev.subject.IsUnknownFather()) {
                obj["subjectId"] = FormatHexId(ev.subject.raw());
                obj["subjectName"] = ResolveDisplayName(ev.subject.raw(), view);
            }
            if (!ev.relatedActor.IsNull() && !ev.relatedActor.IsUnknownFather()) {
                obj["relatedActorId"] = FormatHexId(ev.relatedActor.raw());
                obj["relatedActorName"] = ResolveDisplayName(ev.relatedActor.raw(), view);
            }
            arr.push_back(std::move(obj));
        }
        return arr;
    }

    nlohmann::json BuildPersonalHistoryDumpJson(const MARAS::Projection::PerspectiveView& view) {
        const auto subjects = view.GetVisiblePersonalHistorySubjects();
        nlohmann::json actorsArr = nlohmann::json::array();
        std::size_t totalEntries = 0;

        for (const State::ActorId subject : subjects) {
            const auto visible = view.GetVisiblePersonalHistory(subject);
            if (visible.empty()) {
                continue;
            }
            nlohmann::json entriesArr = nlohmann::json::array();
            for (const auto& entry : visible) {
                entriesArr.push_back(SerializeHistoryEntryJson(subject, entry, view));
            }
            totalEntries += visible.size();

            nlohmann::json actorObj;
            actorObj["formId"] = FormatHexId(subject.raw());
            actorObj["name"] = ResolveDisplayName(subject.raw(), view);
            actorObj["entries"] = std::move(entriesArr);
            actorsArr.push_back(std::move(actorObj));
        }

        nlohmann::json out;
        out["actorCount"] = actorsArr.size();
        out["totalVisibleEntries"] = totalEntries;
        out["actors"] = std::move(actorsArr);
        out["chronicleEvents"] = BuildWorldChronicleHistoryJson(view);
        return out;
    }

}  // namespace MARAS::Bridge::Ui
