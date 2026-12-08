#include "maras/bridge_skyrimnet/SkyrimNetActionChoices.h"

#include "maras/app/RelationshipUseCases.h"
#include "maras/bridge_skyrimnet/SkyrimNetApiLoader.h"
#include "maras/domain/lineage/PaternityActionRules.h"
#include "maras/domain/relationships/SkyrimNetActionKeys.h"
#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/EngineLogging.h"
#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/StringUtils.h"
#include "maras/foundation/StrongIds.h"
#include "maras/projection/PerspectiveView.h"
#include "maras/state/SpatialActorSnapshot.h"
#include "maras/state/WorldStore.h"

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace MARAS::Bridge::SkyrimNet {

    namespace {

        constexpr const char* kEmptyJsonArray = "[]";

        float GetNearbyActorsRadius() {
            const float settingRadius =
                MARAS::State::WorldStore::GetSingleton().Snapshot()->settings->skyrimnetActionRadius;
            if (settingRadius > 0.0f) {
                return settingRadius;
            }
            const std::string val = GetPluginConfigValueExport("maras", "nearbyActors.radius", "3000");
            if (!val.empty()) {
                try {
                    return std::stof(val);
                } catch (...) {
                }
            }
            return 3000.0f;
        }

        std::string DumpChoiceArray(const nlohmann::json& choices) {
            if (!choices.is_array() || choices.empty()) {
                return kEmptyJsonArray;
            }
            return choices.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        }

        void AppendChoice(nlohmann::json& arr,
                          std::string value,
                          std::string label,
                          std::string display) {
            if (value.empty() || label.empty()) {
                return;
            }
            nlohmann::json entry;
            entry["value"] = std::move(value);
            entry["label"] = std::move(label);
            entry["display"] = display.empty() ? entry["label"] : nlohmann::json(std::move(display));
            arr.push_back(std::move(entry));
        }

        std::string GetCandidateDisplayName(RE::FormID partnerFid,
                                            const MARAS::State::WorldStateSnapshot& world,
                                            const MARAS::State::SpatialActorSnapshot& spatial) {
            std::string name = MARAS::ResolveActorNameSafe(partnerFid, world, spatial);
            if (name.empty() || name == "None") {
                if (partnerFid == MARAS::kPlayerFormID) {
                    name = "Player";
                } else {
                    name = fmt::format("0x{:08X}", partnerFid);
                }
            }
            return name;
        }

        // Reads SkyrimNet's core `perception.respectStealth` setting directly from
        // `Data/SKSE/Plugins/SkyrimNet/config/game.yaml` (cached by mtime) instead of calling
        // `PublicGetPluginConfigValue("game", ...)`, which unconditionally prepends "Plugin_"
        // and spams `Configuration 'Plugin_game' not found`.
        bool ShouldRespectSkyrimNetStealth() {
            static std::mutex s_mutex;
            static bool s_cachedValue = true;
            static std::chrono::steady_clock::time_point s_lastCheck{};
            static std::filesystem::file_time_type s_lastWriteTime{};
            static bool s_hasWriteTime = false;

            std::lock_guard<std::mutex> lock(s_mutex);
            const auto now = std::chrono::steady_clock::now();
            if (s_lastCheck.time_since_epoch().count() != 0 &&
                (now - s_lastCheck) < std::chrono::seconds(2)) {
                return s_cachedValue;
            }
            s_lastCheck = now;

            const std::filesystem::path cfgPath = "Data/SKSE/Plugins/SkyrimNet/config/game.yaml";
            std::error_code ec;
            if (!std::filesystem::exists(cfgPath, ec)) {
                s_hasWriteTime = false;
                s_cachedValue = true;
                return s_cachedValue;
            }
            const auto writeTime = std::filesystem::last_write_time(cfgPath, ec);
            if (!ec && s_hasWriteTime && writeTime == s_lastWriteTime) {
                return s_cachedValue;
            }

            std::ifstream in(cfgPath);
            if (!in.is_open()) {
                return s_cachedValue;
            }

            bool inPerception = false;
            bool parsedValue = true;
            std::string line;
            while (std::getline(in, line)) {
                const std::size_t commentPos = line.find('#');
                if (commentPos != std::string::npos) {
                    line.resize(commentPos);
                }
                const std::size_t firstNonWs = line.find_first_not_of(" \t\r\n");
                if (firstNonWs == std::string::npos) {
                    continue;
                }
                const std::size_t lastNonWs = line.find_last_not_of(" \t\r\n");
                const std::string trimmed = line.substr(firstNonWs, lastNonWs - firstNonWs + 1);

                if (firstNonWs == 0) {
                    inPerception = (trimmed == "perception:");
                    continue;
                }
                if (inPerception && trimmed.starts_with("respectStealth:")) {
                    std::string val = trimmed.substr(std::string_view("respectStealth:").size());
                    const std::size_t vStart = val.find_first_not_of(" \t\"'");
                    if (vStart != std::string::npos) {
                        const std::size_t vEnd = val.find_last_not_of(" \t\"'");
                        val = val.substr(vStart, vEnd - vStart + 1);
                        parsedValue =
                            !MARAS::Foundation::StringUtils::CaseInsensitiveEquals(val, "false") && val != "0";
                    }
                    break;
                }
            }

            if (!ec) {
                s_lastWriteTime = writeTime;
                s_hasWriteTime = true;
            }
            s_cachedValue = parsedValue;
            return s_cachedValue;
        }

        template <typename Fn>
        void ForEachPerceivedNearbyCandidate(RE::FormID centerFid,
                                             const MARAS::State::SpatialActorSnapshot& spatial,
                                             float radius,
                                             Fn&& visitor) {
            const bool respectStealth = ShouldRespectSkyrimNetStealth();
            const MARAS::State::RefId centerRef{ centerFid };
            spatial.ForEachNearbyCandidate(centerRef, radius,
                [&](const MARAS::State::LoadedActorSample& sample) {
                    if (respectStealth && sample.IsPlayer() && !spatial.CanObserverPerceivePlayer(centerRef)) {
                        return;
                    }
                    visitor(sample);
                });
        }

        std::vector<RE::FormID> CollectNearbyIds(RE::FormID centerFid,
                                                 const MARAS::State::SpatialActorSnapshot& spatial,
                                                 float radius) {
            std::vector<RE::FormID> ids;
            ForEachPerceivedNearbyCandidate(centerFid, spatial, radius,
                [&](const MARAS::State::LoadedActorSample& sample) {
                    ids.push_back(sample.refId.raw());
                });
            return ids;
        }

        bool IsIdInList(RE::FormID targetFid, const std::vector<RE::FormID>& nearbyIds) {
            if (targetFid == 0) {
                return false;
            }
            for (const RE::FormID nearbyFid : nearbyIds) {
                if (MARAS::MatchesActor(targetFid, nearbyFid)) {
                    return true;
                }
            }
            return false;
        }

        std::string BuildNearbyActorChoices(
            RE::Actor* actor,
            bool includeGenderInLabel,
            std::function<bool(RE::FormID)> soloCheck,
            std::function<bool(RE::FormID, RE::FormID)> pairCheck,
            std::function<bool(RE::FormID, RE::FormID)> extraFilter = nullptr) {
            if (!actor) {
                return kEmptyJsonArray;
            }
            const auto fid = actor->GetFormID();
            if (!soloCheck(fid)) {
                return kEmptyJsonArray;
            }

            const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
            const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
            const float radius = GetNearbyActorsRadius();

            nlohmann::json choices = nlohmann::json::array();
            ForEachPerceivedNearbyCandidate(fid, *spatialSnap, radius,
                [&](const MARAS::State::LoadedActorSample& sample) {
                    const auto targetFid = sample.refId.raw();
                    if (!pairCheck(fid, targetFid) || (extraFilter && !extraFilter(fid, targetFid))) {
                        return;
                    }
                    const std::string key =
                        MARAS::Domain::Relationships::FormatActorChoiceKey(MARAS::Foundation::ActorId{ targetFid });
                    if (key.empty()) {
                        return;
                    }
                    const std::string name = GetCandidateDisplayName(targetFid, *worldSnap, *spatialSnap);
                    std::string label = name;
                    if (includeGenderInLabel) {
                        const MARAS::State::ActorSex sex =
                            MARAS::ResolveActorSexSafe(targetFid, *worldSnap, *spatialSnap);
                        const char* gender = (sex == MARAS::State::ActorSex::Female) ? "Female" : "Male";
                        label = fmt::format("{} ({})", name, gender);
                    }
                    AppendChoice(choices, key, std::move(label), name);
                });
            return DumpChoiceArray(choices);
        }

        std::string BuildPartnersByStatusChoices(
            RE::Actor* actor,
            MARAS::Foundation::RelationshipStatus status,
            std::function<bool(RE::FormID, RE::FormID)> pairCheck) {
            if (!actor) {
                return kEmptyJsonArray;
            }
            const auto fid = actor->GetFormID();
            const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
            const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
            const auto selfActorId = MARAS::State::ActorId{ fid };
            const auto selfView = MARAS::Projection::PerspectiveView::ForActor(
                worldSnap, spatialSnap, selfActorId, &MARAS::GetEngineWerewolfStateProvider());

            nlohmann::json choices = nlohmann::json::array();
            for (const auto& edge : selfView.GetPerceivedRelationshipsOf(selfActorId)) {
                if (edge.status != status) {
                    continue;
                }
                const RE::FormID pFid = edge.Other(selfActorId).raw();
                if (!pairCheck(fid, pFid)) {
                    continue;
                }
                const std::string key =
                    MARAS::Domain::Relationships::FormatActorChoiceKey(MARAS::Foundation::ActorId{ pFid });
                const std::string name = GetCandidateDisplayName(pFid, *worldSnap, *spatialSnap);
                AppendChoice(choices, key, name, name);
            }
            return DumpChoiceArray(choices);
        }

    }  // namespace

    void RegisterSkyrimNetActionChoiceDecorators() {
        // 1. ttm_propose_dating_choices
        RegisterDecoratorExport(
            "ttm_propose_dating_choices",
            "JSON choice array of nearby eligible actors for starting a dating relationship with this actor.",
            [](RE::Actor* a) {
                const auto& m = MARAS::App::RelationshipUseCases::GetSingleton();
                return BuildNearbyActorChoices(
                    a,
                    /*includeGenderInLabel=*/true,
                    [&](auto fid) { return m.IsAvailableForDating(fid); },
                    [&](auto fid, auto tid) { return m.IsAvailableForDating(fid, tid); });
            });

        // 2. ttm_propose_lover_choices
        RegisterDecoratorExport(
            "ttm_propose_lover_choices",
            "JSON choice array of nearby eligible actors for becoming lovers with this actor.",
            [](RE::Actor* a) {
                const auto& m = MARAS::App::RelationshipUseCases::GetSingleton();
                return BuildNearbyActorChoices(
                    a,
                    /*includeGenderInLabel=*/true,
                    [&](auto fid) { return m.IsAvailableForLover(fid); },
                    [&](auto fid, auto tid) { return m.IsAvailableForLover(fid, tid); },
                    [&](auto fid, auto tid) {
                        return m.GetRelationshipStatus(fid, tid) != MARAS::Foundation::RelationshipStatus::Lover;
                    });
            });

        // 3. ttm_propose_engagement_choices
        RegisterDecoratorExport(
            "ttm_propose_engagement_choices",
            "JSON choice array of nearby eligible actors for proposing or answering an engagement proposal.",
            [](RE::Actor* actor) -> std::string {
                if (!actor) {
                    return kEmptyJsonArray;
                }
                const auto fid = actor->GetFormID();
                const auto& mgr = MARAS::App::RelationshipUseCases::GetSingleton();
                if (!mgr.IsAvailableForEngaged(fid)) {
                    return kEmptyJsonArray;
                }

                const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
                const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
                const float radius = GetNearbyActorsRadius();
                const auto selfActorId = MARAS::State::ActorId{ fid };
                const auto selfView = MARAS::Projection::PerspectiveView::ForActor(
                    worldSnap, spatialSnap, selfActorId, &MARAS::GetEngineWerewolfStateProvider());

                nlohmann::json choices = nlohmann::json::array();

                // If currently dating someone, that specific partner is the only valid engagement target
                std::vector<RE::FormID> datingPartners;
                for (const auto& edge : selfView.GetPerceivedRelationshipsOf(selfActorId)) {
                    if (edge.status == MARAS::State::RelationshipStatus::Dating) {
                        datingPartners.push_back(edge.Other(selfActorId).raw());
                    }
                }
                if (!datingPartners.empty()) {
                    const auto datingPartnerFid = datingPartners[0];
                    bool matched = false;
                    ForEachPerceivedNearbyCandidate(fid, *spatialSnap, radius,
                        [&](const MARAS::State::LoadedActorSample& sample) {
                            if (matched) {
                                return;
                            }
                            if (sample.refId.raw() == datingPartnerFid &&
                                mgr.IsAvailableForEngaged(fid, datingPartnerFid)) {
                                matched = true;
                                const std::string key = MARAS::Domain::Relationships::FormatActorChoiceKey(
                                    MARAS::Foundation::ActorId{ datingPartnerFid });
                                const std::string name =
                                    GetCandidateDisplayName(datingPartnerFid, *worldSnap, *spatialSnap);
                                AppendChoice(choices, key, fmt::format("{} (current dating partner)", name), name);
                            }
                        });
                    return DumpChoiceArray(choices);
                }

                // Single actor: nearby eligible candidates without leaking third-party secret Dating edges
                ForEachPerceivedNearbyCandidate(fid, *spatialSnap, radius,
                    [&](const MARAS::State::LoadedActorSample& sample) {
                        const auto targetFid = sample.refId.raw();
                        const MARAS::State::ActorId targetActorId{ targetFid };
                        for (const auto& edge : selfView.GetPerceivedRelationshipsOf(targetActorId)) {
                            if (edge.status == MARAS::State::RelationshipStatus::Dating &&
                                edge.Other(targetActorId).raw() != fid) {
                                return;
                            }
                        }
                        if (!mgr.IsAvailableForEngaged(fid, targetFid)) {
                            return;
                        }
                        const std::string key = MARAS::Domain::Relationships::FormatActorChoiceKey(
                            MARAS::Foundation::ActorId{ targetFid });
                        const std::string name = GetCandidateDisplayName(targetFid, *worldSnap, *spatialSnap);
                        const MARAS::State::ActorSex sex =
                            MARAS::ResolveActorSexSafe(targetFid, *worldSnap, *spatialSnap);
                        const char* gender = (sex == MARAS::State::ActorSex::Female) ? "Female" : "Male";
                        AppendChoice(choices, key, fmt::format("{} ({})", name, gender), name);
                    });
                return DumpChoiceArray(choices);
            });

        // 4. ttm_breakup_dating_choices
        RegisterDecoratorExport(
            "ttm_breakup_dating_choices",
            "JSON choice array of current dating partners eligible for a breakup (nearby or off-screen).",
            [](RE::Actor* a) {
                const auto& m = MARAS::App::RelationshipUseCases::GetSingleton();
                return BuildPartnersByStatusChoices(
                    a,
                    MARAS::Foundation::RelationshipStatus::Dating,
                    [&](auto fid, auto pid) { return m.IsAvailableForBreakupDating(fid, pid); });
            });

        // 5. ttm_breakup_lover_choices
        RegisterDecoratorExport(
            "ttm_breakup_lover_choices",
            "JSON choice array of current lovers eligible for a breakup (nearby or off-screen).",
            [](RE::Actor* a) {
                const auto& m = MARAS::App::RelationshipUseCases::GetSingleton();
                return BuildPartnersByStatusChoices(
                    a,
                    MARAS::Foundation::RelationshipStatus::Lover,
                    [&](auto fid, auto pid) { return m.IsAvailableForBreakupLover(fid, pid); });
            });

        // 6. ttm_breakup_engagement_choices
        RegisterDecoratorExport(
            "ttm_breakup_engagement_choices",
            "JSON choice array of current fiances eligible for calling off an engagement (nearby or off-screen).",
            [](RE::Actor* a) {
                const auto& m = MARAS::App::RelationshipUseCases::GetSingleton();
                return BuildPartnersByStatusChoices(
                    a,
                    MARAS::Foundation::RelationshipStatus::Engaged,
                    [&](auto fid, auto pid) { return m.IsAvailableForJilted(fid, pid); });
            });

        // 7. ttm_divorce_choices
        RegisterDecoratorExport(
            "ttm_divorce_choices",
            "JSON choice array of current spouses eligible for divorce (nearby or off-screen).",
            [](RE::Actor* a) {
                const auto& m = MARAS::App::RelationshipUseCases::GetSingleton();
                return BuildPartnersByStatusChoices(
                    a,
                    MARAS::Foundation::RelationshipStatus::Married,
                    [&](auto fid, auto pid) { return m.IsAvailableForDivorced(fid, pid); });
            });

        // 8. ttm_open_relationship_choices
        RegisterDecoratorExport(
            "ttm_open_relationship_choices",
            "JSON choice array of nearby closed main-tier partners eligible to open the relationship with.",
            [](RE::Actor* a) {
                const auto& m = MARAS::App::RelationshipUseCases::GetSingleton();
                return BuildNearbyActorChoices(
                    a,
                    /*includeGenderInLabel=*/false,
                    [&](auto fid) { return m.IsAvailableForOpenRelationship(fid); },
                    [&](auto fid, auto tid) { return m.IsAvailableForOpenRelationship(fid, tid); });
            });

        // 9. ttm_close_relationship_choices
        RegisterDecoratorExport(
            "ttm_close_relationship_choices",
            "JSON choice array of nearby open main-tier partners eligible to close the relationship with.",
            [](RE::Actor* a) {
                const auto& m = MARAS::App::RelationshipUseCases::GetSingleton();
                return BuildNearbyActorChoices(
                    a,
                    /*includeGenderInLabel=*/false,
                    [&](auto fid) { return m.IsAvailableForCloseRelationship(fid); },
                    [&](auto fid, auto tid) { return m.IsAvailableForCloseRelationship(fid, tid); });
            });

        // 10. ttm_confess_affair_choices
        RegisterDecoratorExport(
            "ttm_confess_affair_choices",
            "JSON choice array of nearby deceived partners and secret affairs this actor can confess.",
            [](RE::Actor* a) -> std::string {
                if (!a) {
                    return kEmptyJsonArray;
                }
                const auto aFid = a->GetFormID();
                const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
                const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
                const MARAS::State::ActorId selfActorId{ aFid };
                const auto selfView = MARAS::Projection::PerspectiveView::ForActor(
                    worldSnap, spatialSnap, selfActorId, &MARAS::GetEngineWerewolfStateProvider());
                const auto records = selfView.GetKnownAffairsInvolving(selfActorId);
                if (records.empty()) {
                    return kEmptyJsonArray;
                }

                const auto nearbyIds = CollectNearbyIds(aFid, *spatialSnap, GetNearbyActorsRadius());
                if (nearbyIds.empty()) {
                    return kEmptyJsonArray;
                }

                nlohmann::json choices = nlohmann::json::array();
                std::set<std::pair<RE::FormID, RE::FormID>> seenPairs;
                for (const auto& rec : records) {
                    if (rec.cheater != selfActorId) {
                        continue;
                    }
                    if (!rec.isSecret || rec.affairStatus != MARAS::State::AffairStatus::Ongoing) {
                        continue;
                    }
                    const RE::FormID victimID = rec.deceivedPartner.raw();
                    const RE::FormID partnerID = rec.paramour.raw();
                    if (!IsIdInList(victimID, nearbyIds)) {
                        continue;
                    }
                    if (!seenPairs.insert({ victimID, partnerID }).second) {
                        continue;
                    }

                    const std::string key = MARAS::Domain::Relationships::FormatAffairChoiceKey(
                        rec.deceivedPartner, rec.paramour);
                    const std::string victimName = GetCandidateDisplayName(victimID, *worldSnap, *spatialSnap);
                    const std::string partnerName = GetCandidateDisplayName(partnerID, *worldSnap, *spatialSnap);
                    AppendChoice(
                        choices,
                        key,
                        fmt::format("Confess secret affair with {} to {}", partnerName, victimName),
                        fmt::format("{} (affair with {})", victimName, partnerName));
                }
                return DumpChoiceArray(choices);
            });

        // 11. ttm_expose_affair_choices
        RegisterDecoratorExport(
            "ttm_expose_affair_choices",
            "JSON choice array of nearby victims to whom this affair partner can expose a secret affair.",
            [](RE::Actor* a) -> std::string {
                if (!a) {
                    return kEmptyJsonArray;
                }
                const auto aFid = a->GetFormID();
                const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
                const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
                const MARAS::State::ActorId selfActorId{ aFid };
                const auto selfView = MARAS::Projection::PerspectiveView::ForActor(
                    worldSnap, spatialSnap, selfActorId, &MARAS::GetEngineWerewolfStateProvider());
                const auto records = selfView.GetKnownAffairsInvolving(selfActorId);
                if (records.empty()) {
                    return kEmptyJsonArray;
                }

                const auto nearbyIds = CollectNearbyIds(aFid, *spatialSnap, GetNearbyActorsRadius());
                if (nearbyIds.empty()) {
                    return kEmptyJsonArray;
                }

                nlohmann::json choices = nlohmann::json::array();
                std::set<std::pair<RE::FormID, RE::FormID>> seenPairs;
                for (const auto& rec : records) {
                    if (rec.paramour != selfActorId) {
                        continue;
                    }
                    if (!rec.isSecret || rec.affairStatus != MARAS::State::AffairStatus::Ongoing) {
                        continue;
                    }
                    const RE::FormID victimID = rec.deceivedPartner.raw();
                    const RE::FormID cheaterID = rec.cheater.raw();
                    if (!IsIdInList(victimID, nearbyIds)) {
                        continue;
                    }
                    if (!seenPairs.insert({ victimID, cheaterID }).second) {
                        continue;
                    }

                    const std::string key = MARAS::Domain::Relationships::FormatAffairChoiceKey(
                        rec.deceivedPartner, rec.cheater);
                    const std::string victimName = GetCandidateDisplayName(victimID, *worldSnap, *spatialSnap);
                    const std::string cheaterName = GetCandidateDisplayName(cheaterID, *worldSnap, *spatialSnap);
                    AppendChoice(
                        choices,
                        key,
                        fmt::format("Expose {}'s secret affair to {}", cheaterName, victimName),
                        fmt::format("{} ({}'s affair)", victimName, cheaterName));
                }
                return DumpChoiceArray(choices);
            });

        // 12. ttm_resolve_affair_choices
        RegisterDecoratorExport(
            "ttm_resolve_affair_choices",
            "JSON choice array of nearby partners with whom this actor has an exposed ongoing affair to settle.",
            [](RE::Actor* a) -> std::string {
                if (!a) {
                    return kEmptyJsonArray;
                }
                const auto aFid = a->GetFormID();
                const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
                const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
                const MARAS::State::ActorId selfActorId{ aFid };
                const auto selfView = MARAS::Projection::PerspectiveView::ForActor(
                    worldSnap, spatialSnap, selfActorId, &MARAS::GetEngineWerewolfStateProvider());
                const auto records = selfView.GetKnownAffairsInvolving(selfActorId);
                if (records.empty()) {
                    return kEmptyJsonArray;
                }

                const auto nearbyIds = CollectNearbyIds(aFid, *spatialSnap, GetNearbyActorsRadius());
                if (nearbyIds.empty()) {
                    return kEmptyJsonArray;
                }

                nlohmann::json choices = nlohmann::json::array();
                std::set<std::pair<RE::FormID, RE::FormID>> seenPairs;
                for (const auto& rec : records) {
                    if (rec.isSecret || rec.affairStatus != MARAS::State::AffairStatus::Ongoing) {
                        continue;
                    }

                    MARAS::State::ActorId otherParty{};
                    if (rec.cheater == selfActorId) {
                        otherParty = rec.deceivedPartner;
                    } else if (rec.deceivedPartner == selfActorId) {
                        otherParty = rec.cheater;
                    } else {
                        continue;
                    }

                    const RE::FormID otherID = otherParty.raw();
                    const RE::FormID partnerID = rec.paramour.raw();
                    if (!IsIdInList(otherID, nearbyIds)) {
                        continue;
                    }
                    if (!seenPairs.insert({ otherID, partnerID }).second) {
                        continue;
                    }

                    const std::string key = MARAS::Domain::Relationships::FormatAffairChoiceKey(
                        otherParty, rec.paramour);
                    const std::string otherName = GetCandidateDisplayName(otherID, *worldSnap, *spatialSnap);
                    const std::string partnerName = GetCandidateDisplayName(partnerID, *worldSnap, *spatialSnap);
                    AppendChoice(
                        choices,
                        key,
                        fmt::format("{} (exposed affair with {})", otherName, partnerName),
                        fmt::format("{} (affair with {})", otherName, partnerName));
                }
                return DumpChoiceArray(choices);
            });

        // 13. ttm_announce_pregnancy_choices
        RegisterDecoratorExport(
            "ttm_announce_pregnancy_choices",
            "JSON choice array of unannounced pregnancies this mother can share with her nearby partner while still keeping true paternity hidden.",
            [](RE::Actor* a) -> std::string {
                if (!a) {
                    return kEmptyJsonArray;
                }
                const auto aFid = a->GetFormID();
                const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
                const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
                const auto selfView = MARAS::Projection::PerspectiveView::ForActor(
                    worldSnap,
                    spatialSnap,
                    MARAS::State::ActorId{ aFid },
                    &MARAS::GetEngineWerewolfStateProvider());
                const auto visibleChildren = selfView.GetVisibleChildren();
                if (visibleChildren.empty()) {
                    return kEmptyJsonArray;
                }

                const auto nearbyIds = CollectNearbyIds(aFid, *spatialSnap, GetNearbyActorsRadius());
                if (nearbyIds.empty()) {
                    return kEmptyJsonArray;
                }

                nlohmann::json choices = nlohmann::json::array();
                std::set<std::pair<RE::FormID, RE::FormID>> seenUnbornFathers;
                for (const auto& entry : visibleChildren) {
                    if (entry.stage != MARAS::State::ChildStage::Unborn) {
                        continue;
                    }
                    if (!MARAS::MatchesActor(entry.bioMother.raw(), aFid)) {
                        continue;
                    }
                    if (!entry.paternitySecret.has_value()) {
                        continue;
                    }
                    const auto& sec = *entry.paternitySecret;
                    if (sec.discovered || !sec.isPregnancySecretForPartner) {
                        continue;
                    }

                    const RE::FormID motherPartnerID = entry.motherPartner.raw();
                    const RE::FormID bioFatherID = sec.trueBioFather.raw();
                    if (motherPartnerID == 0 ||
                        (bioFatherID != 0 && MARAS::MatchesActor(bioFatherID, motherPartnerID))) {
                        continue;
                    }
                    if (!IsIdInList(motherPartnerID, nearbyIds)) {
                        continue;
                    }
                    if (!seenUnbornFathers.insert({ motherPartnerID, bioFatherID }).second) {
                        continue;
                    }

                    const std::string key =
                        MARAS::Domain::Lineage::FormatPregnancyAnnouncementKey(entry.childId);
                    const std::string partnerName =
                        GetCandidateDisplayName(motherPartnerID, *worldSnap, *spatialSnap);
                    AppendChoice(
                        choices,
                        key,
                        fmt::format(
                            "Announce pregnancy to {} (let them believe the baby is theirs, keeping true father hidden)",
                            partnerName),
                        fmt::format("{} (pregnancy announcement)", partnerName));
                }
                return DumpChoiceArray(choices);
            });

        // 14. ttm_reveal_child_secret_choices
        RegisterDecoratorExport(
            "ttm_reveal_child_secret_choices",
            "JSON choice array of nearby fathers to whom this mother can confess the true biological paternity of a born child or unborn pregnancy.",
            [](RE::Actor* a) -> std::string {
                if (!a) {
                    return kEmptyJsonArray;
                }
                const auto aFid = a->GetFormID();
                const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
                const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
                const auto selfView = MARAS::Projection::PerspectiveView::ForActor(
                    worldSnap,
                    spatialSnap,
                    MARAS::State::ActorId{ aFid },
                    &MARAS::GetEngineWerewolfStateProvider());
                const auto visibleChildren = selfView.GetVisibleChildren();
                if (visibleChildren.empty()) {
                    return kEmptyJsonArray;
                }

                const auto nearbyIds = CollectNearbyIds(aFid, *spatialSnap, GetNearbyActorsRadius());
                if (nearbyIds.empty()) {
                    return kEmptyJsonArray;
                }

                nlohmann::json choices = nlohmann::json::array();
                std::set<std::pair<RE::FormID, RE::FormID>> seenUnbornFathers;
                for (const auto& entry : visibleChildren) {
                    if (!MARAS::MatchesActor(entry.bioMother.raw(), aFid)) {
                        continue;
                    }
                    if (!entry.paternitySecret.has_value()) {
                        continue;
                    }
                    const auto& sec = *entry.paternitySecret;
                    if (sec.discovered || (!sec.isSecret && !sec.isPregnancySecretForPartner)) {
                        continue;
                    }

                    const RE::FormID motherPartnerID = entry.motherPartner.raw();
                    const RE::FormID bioFatherID = sec.trueBioFather.raw();
                    if (motherPartnerID != 0 && bioFatherID != 0 &&
                        MARAS::MatchesActor(bioFatherID, motherPartnerID)) {
                        continue;
                    }

                    if (entry.stage == MARAS::State::ChildStage::Unborn) {
                        if (!seenUnbornFathers.insert({ motherPartnerID, bioFatherID }).second) {
                            continue;
                        }
                    }

                    const bool pNear = (sec.isSecretForPartner || sec.isPregnancySecretForPartner) &&
                                       motherPartnerID != 0 && IsIdInList(motherPartnerID, nearbyIds);
                    const bool bNear = sec.isSecretForBioFather && bioFatherID != 0 &&
                                       IsIdInList(bioFatherID, nearbyIds);
                    if (!pNear && !bNear) {
                        continue;
                    }

                    const std::string bioName = !sec.trueBioFatherFallbackName.empty()
                        ? sec.trueBioFatherFallbackName
                        : (bioFatherID != 0 ? GetCandidateDisplayName(bioFatherID, *worldSnap, *spatialSnap)
                                            : std::string("another man"));
                    const std::string childDesc = (entry.stage == MARAS::State::ChildStage::Unborn)
                        ? "unborn baby"
                        : ((entry.name.empty() || MARAS::Foundation::StringUtils::CaseInsensitiveEquals(entry.name, "Newborn"))
                               ? "child"
                               : entry.name);

                    if (pNear) {
                        const std::string pName = GetCandidateDisplayName(motherPartnerID, *worldSnap, *spatialSnap);
                        AppendChoice(
                            choices,
                            MARAS::Domain::Lineage::FormatPaternityRevealKey(
                                entry.childId, MARAS::Domain::Lineage::PaternityRevealTarget::PresumedPartner),
                            fmt::format("Confess to {} (partner) that {} was fathered by {}", pName, childDesc, bioName),
                            fmt::format("{} ({})", pName, childDesc));
                    }
                    if (bNear) {
                        const std::string bName = GetCandidateDisplayName(bioFatherID, *worldSnap, *spatialSnap);
                        AppendChoice(
                            choices,
                            MARAS::Domain::Lineage::FormatPaternityRevealKey(
                                entry.childId, MARAS::Domain::Lineage::PaternityRevealTarget::BioFather),
                            fmt::format("Tell {} (biological father) that {} is biologically theirs", bName, childDesc),
                            fmt::format("{} ({})", bName, childDesc));
                    }
                    if (pNear && bNear) {
                        const std::string pName = GetCandidateDisplayName(motherPartnerID, *worldSnap, *spatialSnap);
                        const std::string bName = GetCandidateDisplayName(bioFatherID, *worldSnap, *spatialSnap);
                        AppendChoice(
                            choices,
                            MARAS::Domain::Lineage::FormatPaternityRevealKey(
                                entry.childId, MARAS::Domain::Lineage::PaternityRevealTarget::Both),
                            fmt::format(
                                "Confess true paternity of {} (fathered by {}) to both {} and {}",
                                childDesc, bioName, pName, bName),
                            fmt::format("both {} and {} ({})", pName, bName, childDesc));
                    }
                }
                return DumpChoiceArray(choices);
            });

        // 15. ttm_discover_child_paternity_choices
        RegisterDecoratorExport(
            "ttm_discover_child_paternity_choices",
            "JSON choice array of children or pregnancies nearby whose true paternity this father can discover (never leaks secret biological father identity).",
            [](RE::Actor* a) -> std::string {
                if (!a) {
                    return kEmptyJsonArray;
                }
                const auto aFid = a->GetFormID();
                const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
                const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
                const auto omniscientView = MARAS::Projection::PerspectiveView::ForDashboard(
                    worldSnap, spatialSnap, /*revealSecretsOverride=*/true, &MARAS::GetEngineWerewolfStateProvider());
                const auto allChildren = omniscientView.GetVisibleChildren();
                if (allChildren.empty()) {
                    return kEmptyJsonArray;
                }

                const auto nearbyIds = CollectNearbyIds(aFid, *spatialSnap, GetNearbyActorsRadius());
                if (nearbyIds.empty()) {
                    return kEmptyJsonArray;
                }

                nlohmann::json choices = nlohmann::json::array();
                std::set<std::pair<RE::FormID, RE::FormID>> seenUnbornCandidates;
                for (const auto& entry : allChildren) {
                    if (!entry.paternitySecret.has_value()) {
                        continue;
                    }
                    const auto& sec = *entry.paternitySecret;
                    if (sec.discovered || (!sec.isSecret && !sec.isPregnancySecretForPartner)) {
                        continue;
                    }

                    const RE::FormID cID = entry.childId.raw();
                    const RE::FormID motherID = entry.bioMother.raw();
                    const bool motherNear = (motherID != 0 && IsIdInList(motherID, nearbyIds));
                    const bool childNear = (cID != 0 && !MARAS::IsSyntheticChildID(cID) && IsIdInList(cID, nearbyIds));
                    if (!motherNear && !childNear) {
                        continue;
                    }

                    const RE::FormID motherPartnerID = entry.motherPartner.raw();
                    const RE::FormID bioFatherID = sec.trueBioFather.raw();
                    if (motherPartnerID != 0 && bioFatherID != 0 &&
                        MARAS::MatchesActor(bioFatherID, motherPartnerID)) {
                        continue;
                    }

                    bool isUnannouncedPlayerPregnancy = false;
                    if (entry.stage == MARAS::State::ChildStage::Unborn) {
                        if (motherID != MARAS::kPlayerFormID) {
                            // Never leak an unannounced / non-showing NPC pregnancy into an unaware father's choices.
                            if (MARAS::MatchesActor(motherPartnerID, aFid) && sec.isPregnancySecretForPartner) {
                                continue;
                            }
                            if (MARAS::MatchesActor(bioFatherID, aFid) && sec.isSecretForBioFather) {
                                continue;
                            }
                        } else {
                            if (!motherNear) {
                                continue;
                            }
                            const float currentDay = (spatialSnap->CurrentGameDay() >= 0.0f)
                                ? spatialSnap->CurrentGameDay()
                                : (RE::Calendar::GetSingleton() ? RE::Calendar::GetSingleton()->GetDaysPassed() : 0.0f);
                            isUnannouncedPlayerPregnancy = sec.isPregnancySecretForPartner ||
                                (motherPartnerID == 0 && entry.conceptionTimestamp > 0.0f &&
                                 (currentDay - entry.conceptionTimestamp) < 3.0f);
                        }
                        if (!seenUnbornCandidates.insert({ motherID, bioFatherID }).second) {
                            continue;
                        }
                    }

                    const std::string motherName = (motherID != 0)
                        ? GetCandidateDisplayName(motherID, *worldSnap, *spatialSnap)
                        : "Unknown Mother";
                    // IMPORTANT: Never include the secret biological father's name in label/display for an unaware father!
                    const std::string childDesc = (entry.stage == MARAS::State::ChildStage::Unborn)
                        ? "unborn pregnancy"
                        : ((entry.name.empty() || MARAS::Foundation::StringUtils::CaseInsensitiveEquals(entry.name, "Newborn"))
                               ? "child"
                               : entry.name);
                    const std::string unannouncedTag = isUnannouncedPlayerPregnancy
                        ? "; UNANNOUNCED — ZERO prior knowledge of pregnancy unless she explicitly revealed it right now"
                        : "";

                    if (MARAS::MatchesActor(motherPartnerID, aFid) && sec.isSecretForPartner) {
                        std::string label = fmt::format(
                            "{} (with {}; presumed father learning child is not his{}{})",
                            childDesc,
                            motherName,
                            (entry.stage != MARAS::State::ChildStage::Unborn && sec.hasPhenotypeMismatch)
                                ? "; noticeable physical difference"
                                : "",
                            unannouncedTag);
                        AppendChoice(
                            choices,
                            MARAS::Domain::Lineage::FormatPaternityDiscoveryKey(
                                entry.childId, MARAS::Domain::Lineage::PaternityDiscoveryTarget::PresumedPartner),
                            std::move(label),
                            fmt::format("{} ({})", childDesc, motherName));
                    } else if (MARAS::MatchesActor(bioFatherID, aFid) && sec.isSecretForBioFather) {
                        std::string label = fmt::format(
                            "{} (with {}; biological father learning child is his{})",
                            childDesc,
                            motherName,
                            unannouncedTag);
                        AppendChoice(
                            choices,
                            MARAS::Domain::Lineage::FormatPaternityDiscoveryKey(
                                entry.childId, MARAS::Domain::Lineage::PaternityDiscoveryTarget::BioFather),
                            std::move(label),
                            fmt::format("{} ({})", childDesc, motherName));
                    }
                }
                return DumpChoiceArray(choices);
            });
    }

}  // namespace MARAS::Bridge::SkyrimNet
