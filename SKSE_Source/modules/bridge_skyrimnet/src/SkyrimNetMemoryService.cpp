#include "maras/bridge_skyrimnet/SkyrimNetMemoryService.h"

#include "maras/bridge_skyrimnet/SkyrimNetApiLoader.h"
#include "maras/app/AppContext.h"
#include "maras/app/HouseholdUseCases.h"
#include "maras/app/ModalTypes.h"
#include "maras/app/PersonalHistoryRecorder.h"
#include "maras/domain/relationships/DialogueAndActionRules.h"
#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/JsonService.h"
#include "maras/engine/LocalizationService.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/EnumUtils.h"
#include "maras/foundation/LlmJsonRepair.h"
#include "maras/foundation/StringUtils.h"
#include "maras/projection/PerspectiveView.h"
#include "maras/state/SpatialActorSnapshot.h"
#include "maras/state/WorldStore.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <format>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace MARAS::Bridge::SkyrimNet {

    namespace {

        std::string SafeJsonDump(const nlohmann::json& j) {
            return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        }

        std::string FormatHexFormID(std::uint32_t formID) {
            return std::format("{:08X}", formID);
        }

        void StampEpisodeSecrecy(
            const MemoryEpisode& ep,
            std::vector<MARAS::App::GeneratedMemoryEntry>& mems) {
            for (auto& mem : mems) {
                if (mem.secrecy != MARAS::State::PersonalHistorySecrecy::Public) {
                    continue;
                }
                for (const auto& ev : ep.events) {
                    const std::string catLower = MARAS::Foundation::StringUtils::ToLowerStd(ev.eventCategory);
                    const std::string typeLower = MARAS::Foundation::StringUtils::ToLowerStd(ev.eventType);
                    bool participantRestricted = false;
                    std::uint32_t otherParticipant = 0;
                    for (const auto& p : ev.participants) {
                        if (p.formID == mem.actorFormID) {
                            if (!p.hiddenActorFormIDs.empty() || !p.knowledgeRestriction.empty()) {
                                participantRestricted = true;
                            }
                        } else if (otherParticipant == 0 && p.formID != 0) {
                            otherParticipant = p.formID;
                        }
                    }
                    const bool isSecretInfidelity =
                        (catLower == "infidelity" || catLower == "affair") &&
                        (typeLower.find("secret") != std::string::npos ||
                         typeLower == "affair_started" ||
                         typeLower == "ongoing_affair" ||
                         participantRestricted);
                    if (isSecretInfidelity) {
                        mem.secrecy = MARAS::State::PersonalHistorySecrecy::SecretAffair;
                        mem.secrecyRefActorID = otherParticipant;
                        break;
                    }
                    if (participantRestricted) {
                        mem.secrecy = MARAS::State::PersonalHistorySecrecy::PrivateSecret;
                        break;
                    }
                }
            }
        }

        std::string GetJsonString(const nlohmann::json& obj, std::string_view key, std::string_view defaultVal = "") {
            if (obj.is_object() && obj.contains(key) && obj[key].is_string()) {
                return obj[key].get<std::string>();
            }
            return std::string(defaultVal);
        }

        float GetJsonFloat(const nlohmann::json& obj, std::string_view key, float defaultVal = 0.0f) {
            if (obj.is_object() && obj.contains(key) && obj[key].is_number()) {
                return obj[key].get<float>();
            }
            return defaultVal;
        }

        const nlohmann::json* FindMemoriesJsonArray(const nlohmann::json& j) {
            if (j.is_array()) {
                return &j;
            }
            if (j.is_object() && j.contains("memories") && j["memories"].is_array()) {
                return &j["memories"];
            }
            return nullptr;
        }

        std::uint32_t ParseHexFormID(std::string_view str) {
            if (str.empty()) return 0;
            if (str.starts_with("0x") || str.starts_with("0X")) {
                str.remove_prefix(2);
            }
            std::uint32_t parsed = 0;
            const auto [ptr, ec] = std::from_chars(str.data(), str.data() + str.size(), parsed, 16);
            return (ec == std::errc{}) ? parsed : 0;
        }

        int GetCurrentGameDayInt() {
            const float snapDay = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot()->CurrentGameDay();
            if (snapDay >= 0.0f) {
                return static_cast<int>(snapDay);
            }
            if (auto* calendar = RE::Calendar::GetSingleton()) {
                return static_cast<int>(calendar->GetDaysPassed());
            }
            return 0;
        }

        void ReplaceAllInPlace(std::string& str, std::string_view from, std::string_view to) {
            if (from.empty()) return;
            std::size_t pos = 0;
            while ((pos = str.find(from, pos)) != std::string::npos) {
                str.replace(pos, from.length(), to);
                pos += to.length();
            }
        }

        std::string ConvertPerspectiveNoteToFirstPerson(std::string text) {
            if (text.empty()) return text;

            if (text.starts_with("You and ") || text.find(", you and ") != std::string::npos) {
                ReplaceAllInPlace(text, "open your relationship", "open our relationship");
                ReplaceAllInPlace(text, "closed your relationship", "closed our relationship");
                ReplaceAllInPlace(text, "into your family", "into our family");
            }

            static constexpr std::pair<std::string_view, std::string_view> kPhraseReplacements[] = {
                {"You were ", "I was "},
                {"you were ", "I was "},
                {"You are ", "I am "},
                {"you are ", "I am "},
                {"You and your partner ", "I and my partner "},
                {"You and ", "I and "},
                {", you and ", ", I and "},
                {"the two of you", "the two of us"},
                {"thought was yours", "thought was mine"},
                {"is yours", "is mine"},
                {"not you.", "not me."},
                {"not you,", "not me,"},
                {"not you)", "not me)"},
                {"with you", "with me"},
                {"to you", "to me"},
                {"on you", "on me"},
                {"caught you", "caught me"},
                {"confronted you", "confronted me"},
                {"divorced you", "divorced me"},
                {"leaving you", "leaving me"},
                {"raising you", "raising me"},
                {"; you ", "; I "},
                {", you ", ", I "},
                {"that you ", "that I "},
                {"while you ", "while I "},
                {"unless you ", "unless I "},
                {"and you ", "and I "},
                {"yet you ", "yet I "},
                {" you thought ", " I thought "},
                {"Your ", "My "},
                {"your ", "my "},
            };

            for (const auto& [from, to] : kPhraseReplacements) {
                ReplaceAllInPlace(text, from, to);
            }

            if (text.starts_with("You ")) {
                text.replace(0, 4, "I ");
            }

            return text;
        }

        std::string NormalizeTagToken(std::string_view sv) {
            std::string out;
            out.reserve(sv.size());
            bool prevUnderscore = false;
            for (unsigned char ch : sv) {
                if (std::isalnum(ch)) {
                    out.push_back(static_cast<char>(std::tolower(ch)));
                    prevUnderscore = false;
                } else if (!out.empty() && !prevUnderscore) {
                    out.push_back('_');
                    prevUnderscore = true;
                }
            }
            if (!out.empty() && out.back() == '_') {
                out.pop_back();
            }
            return out;
        }

        void DeriveProgrammaticMetadata(
            const std::string& category,
            const std::string& eventType,
            const std::string& role,
            std::string& outType,
            std::string& outEmotion,
            float& outImportance)
        {
            if (category == "pregnancy_discovered" || category == "paternity_reveal" ||
                category == "child_birth" || category == "child_custody") {
                outType = "FAMILY";
            } else {
                outType = "RELATIONSHIP";
            }

            outEmotion = "content";
            outImportance = 0.70f;

            if (category == "relationship_change") {
                if (eventType == "married") {
                    outEmotion = "joyful";
                    outImportance = 0.85f;
                } else if (eventType == "engaged") {
                    outEmotion = "happy";
                    outImportance = 0.78f;
                } else if (eventType == "lover") {
                    if (role == "secret_lover" || role == "secret_affair_partner") {
                        outEmotion = "excited";
                        outImportance = 0.75f;
                    } else {
                        outEmotion = "loving";
                        outImportance = 0.72f;
                    }
                } else if (eventType == "dating") {
                    outEmotion = "happy";
                    outImportance = 0.68f;
                } else if (eventType == "open_relationship" || eventType == "close_relationship") {
                    outEmotion = "content";
                    outImportance = 0.68f;
                } else if (eventType == "divorced" || eventType == "jilted" ||
                           eventType == "exlover" || eventType == "exdating") {
                    outImportance = (eventType == "divorced" || eventType == "jilted") ? 0.85f : 0.72f;
                    outEmotion = (role == "breakup_initiator") ? "resolute" : "heartbroken";
                }
            } else if (category == "infidelity") {
                outImportance = (eventType == "caught" || eventType == "caught_rendezvous" ||
                                 eventType == "exposed" || eventType == "breakup") ? 0.85f : 0.78f;
                if (role == "betrayed_partner" || role == "betrayed_partner_leaving") {
                    outEmotion = "betrayed";
                } else if (role == "confronting_partner") {
                    outEmotion = "angry";
                } else if (role == "forgiving_partner" || role == "forgiven_cheater" || role == "accepted_lover") {
                    outEmotion = "relieved";
                } else if (role == "dumped_cheater" || role == "discarded_affair_partner") {
                    outEmotion = "heartbroken";
                } else if (role == "affair_exposer") {
                    outEmotion = "determined";
                } else {
                    outEmotion = "guilty";
                }
            } else if (category == "pregnancy_discovered") {
                outImportance = 0.78f;
                outEmotion = (role == "mother_discovering_secret_pregnancy") ? "anxious" : "joyful";
            } else if (category == "paternity_reveal") {
                outImportance = 0.85f;
                if (role == "expectant_father_unaware_of_secret") {
                    outEmotion = "joyful";
                } else if (role == "mother_hiding_paternity") {
                    outEmotion = "guilty";
                } else if (role == "deceived_partner") {
                    outEmotion = "betrayed";
                } else if (role == "biological_father") {
                    outEmotion = "shocked";
                } else {
                    outEmotion = "anxious";
                }
            } else if (category == "child_birth") {
                outImportance = 0.88f;
                if (role == "mother_with_secret") {
                    outEmotion = "anxious";
                } else if (role == "knowingly_accepting_partner") {
                    outEmotion = "accepting";
                } else if (role == "secret_biological_father") {
                    outEmotion = "bittersweet";
                } else {
                    outEmotion = "joyful";
                }
            } else if (category == "child_custody") {
                outImportance = (eventType.starts_with("adopted") || eventType.starts_with("inherited")) ? 0.85f : 0.75f;
                if (role == "bereaved_child" || role == "orphaned_child" || role == "sole_surviving_guardian" ||
                    role == "inheriting_guardian" || role == "surviving_guardian") {
                    outEmotion = "grieving";
                } else if (role == "former_guardian_lost_custody" || role == "former_guardian" || role == "child_in_divorce") {
                    outEmotion = "sad";
                } else {
                    outEmotion = "happy";
                }
            }
        }

        nlohmann::json BuildEpisodePromptContext(const MemoryEpisode& episode) {
            nlohmann::json ctx;
            ctx["gameDay"] = GetCurrentGameDayInt();

            // Collect unique participants preserving order of appearance
            struct AggregatedParticipant {
                std::uint32_t formID = 0;
                std::string name;
                bool generateMemory = false;
                std::vector<std::string> roles;
                std::vector<std::string> perspectiveNotes;
                std::vector<std::string> knowledgeRestrictions;
                std::unordered_set<std::size_t> participatedEventIndices;
            };

            std::vector<AggregatedParticipant> orderedParticipants;
            std::unordered_map<std::uint32_t, std::size_t> formIdToIndex;
            std::unordered_map<std::string, std::size_t> syntheticNameToIndex;

            auto addOrUpdateParticipant = [&](const MemoryParticipant& mp, std::size_t eventNumber) {
                std::size_t idx = 0;
                if (mp.formID != 0) {
                    auto it = formIdToIndex.find(mp.formID);
                    if (it == formIdToIndex.end()) {
                        idx = orderedParticipants.size();
                        formIdToIndex[mp.formID] = idx;
                        AggregatedParticipant ap;
                        ap.formID = mp.formID;
                        ap.name = mp.name;
                        ap.generateMemory = mp.generateMemory;
                        orderedParticipants.push_back(std::move(ap));
                    } else {
                        idx = it->second;
                        if (mp.generateMemory) orderedParticipants[idx].generateMemory = true;
                    }
                } else {
                    auto it = syntheticNameToIndex.find(mp.name);
                    if (it == syntheticNameToIndex.end()) {
                        idx = orderedParticipants.size();
                        syntheticNameToIndex[mp.name] = idx;
                        AggregatedParticipant ap;
                        ap.formID = 0;
                        ap.name = mp.name;
                        ap.generateMemory = false;
                        orderedParticipants.push_back(std::move(ap));
                    } else {
                        idx = it->second;
                    }
                }

                auto& agg = orderedParticipants[idx];
                agg.participatedEventIndices.insert(eventNumber);

                if (!mp.role.empty() && std::find(agg.roles.begin(), agg.roles.end(), mp.role) == agg.roles.end()) {
                    agg.roles.push_back(mp.role);
                }
                if (!mp.perspectiveNote.empty()) {
                    std::string noteWithStep = (episode.events.size() > 1)
                                                   ? std::format("[Event {}] {}", eventNumber, mp.perspectiveNote)
                                                   : mp.perspectiveNote;
                    agg.perspectiveNotes.push_back(std::move(noteWithStep));
                }
                if (!mp.knowledgeRestriction.empty() &&
                    std::find(agg.knowledgeRestrictions.begin(), agg.knowledgeRestrictions.end(), mp.knowledgeRestriction) ==
                        agg.knowledgeRestrictions.end()) {
                    agg.knowledgeRestrictions.push_back(mp.knowledgeRestriction);
                }
            };

            nlohmann::json eventsJson = nlohmann::json::array();
            for (std::size_t i = 0; i < episode.events.size(); ++i) {
                const auto& ev = episode.events[i];
                std::string involvedNames;
                for (std::size_t pIdx = 0; pIdx < ev.participants.size(); ++pIdx) {
                    if (pIdx > 0) involvedNames += ", ";
                    involvedNames += ev.participants[pIdx].name;
                }

                nlohmann::json evObj;
                evObj["index"] = i + 1;
                evObj["category"] = ev.eventCategory;
                evObj["type"] = ev.eventType;
                evObj["headline"] = ev.eventHeadline;
                evObj["location"] = ev.location.empty() ? "Skyrim" : ev.location;
                evObj["involvedNames"] = involvedNames;
                eventsJson.push_back(std::move(evObj));

                for (const auto& mp : ev.participants) {
                    addOrUpdateParticipant(mp, i + 1);
                }
            }
            ctx["events"] = std::move(eventsJson);

            // When multiple events merge into one episode, explicitly restrict each target from knowing about
            // any event in the episode that they did not participate in.
            if (episode.events.size() > 1) {
                for (auto& ap : orderedParticipants) {
                    if (!ap.generateMemory) continue;
                    for (std::size_t i = 0; i < episode.events.size(); ++i) {
                        std::size_t evNum = i + 1;
                        if (!ap.participatedEventIndices.contains(evNum)) {
                            ap.knowledgeRestrictions.push_back(std::format(
                                "[Event {}] {} was NOT present for and DOES NOT KNOW about Event {} (\"{}\"). Do NOT mention, hint at, or leak anything from Event {} into {}'s memory or tags.",
                                evNum, ap.name, evNum, episode.events[i].eventHeadline, evNum, ap.name));
                        }
                    }
                }
            }

            // Automatically add knowledgeRestrictions for any target NPC who is not privy to
            // an undiscovered infidelity or paternity secret involving another participant in this episode.
            const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
            const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
            const auto omniscientView = MARAS::Projection::PerspectiveView::ForDashboard(
                worldSnap, spatialSnap, /*revealSecretsOverride=*/true, &MARAS::GetEngineWerewolfStateProvider());
            const auto allChildren = omniscientView.GetVisibleChildren();
            auto addUniqueRestriction = [](std::vector<std::string>& vec, std::string restr) {
                if (std::find(vec.begin(), vec.end(), restr) == vec.end()) {
                    vec.push_back(std::move(restr));
                }
            };
            for (auto& ap : orderedParticipants) {
                if (!ap.generateMemory || ap.formID == 0) continue;
                const auto viewerView = MARAS::Projection::PerspectiveView::ForActor(
                    worldSnap, spatialSnap, MARAS::State::ActorId{ ap.formID }, &MARAS::GetEngineWerewolfStateProvider());
                std::unordered_set<std::uint32_t> checkedSecretChildren;
                for (const auto& otherP : orderedParticipants) {
                    if (otherP.formID == 0 || otherP.formID == ap.formID) continue;
                    const MARAS::State::ActorId otherActorId{ otherP.formID };
                    for (const auto& rec : omniscientView.GetKnownAffairsInvolving(otherActorId)) {
                        if (rec.cheater == otherActorId &&
                            ap.formID != rec.cheater.raw() &&
                            ap.formID != rec.paramour.raw() &&
                            rec.isSecret &&
                            rec.affairStatus == MARAS::State::AffairStatus::Ongoing) {
                            const std::string affairName = !rec.paramour.IsNull()
                                ? MARAS::ResolveActorNameSafe(rec.paramour.raw(), *worldSnap, *spatialSnap)
                                : "a secret lover";
                            addUniqueRestriction(
                                ap.knowledgeRestrictions,
                                std::format(
                                    "{} DOES NOT KNOW that {} is having a secret affair with {}. NEVER mention, hint at, or leak {}'s affair with {} into {}'s memory or tags.",
                                    ap.name, otherP.name, affairName, otherP.name, affairName, ap.name));
                        }
                    }
                    for (const auto& cEntry : allChildren) {
                        const std::uint32_t childID = cEntry.childId.raw();
                        const bool involvesOther =
                            cEntry.guardians.HasGuardian(otherActorId) ||
                            (!cEntry.bioMother.IsNull() && MARAS::Utils::MatchesActor(cEntry.bioMother.raw(), otherP.formID)) ||
                            (!cEntry.perceivedBioFather.IsNull() && MARAS::Utils::MatchesActor(cEntry.perceivedBioFather.raw(), otherP.formID)) ||
                            (!cEntry.presumedFather.IsNull() && MARAS::Utils::MatchesActor(cEntry.presumedFather.raw(), otherP.formID));
                        if (!involvesOther) continue;
                        if (!checkedSecretChildren.insert(childID).second) continue;
                        if (!cEntry.paternitySecret.has_value()) continue;
                        const auto& sec = *cEntry.paternitySecret;
                        if (sec.discovered || (!sec.isSecret && !sec.isPregnancySecretForPartner)) continue;

                        const std::uint32_t motherID = cEntry.bioMother.raw();
                        const std::uint32_t bioFatherID = sec.trueBioFather.raw();
                        const std::uint32_t partnerID = !cEntry.presumedFather.IsNull()
                            ? cEntry.presumedFather.raw()
                            : cEntry.motherPartner.raw();
                        if (partnerID != 0 && bioFatherID != 0 && MARAS::Utils::MatchesActor(bioFatherID, partnerID)) {
                            continue;
                        }

                        const bool canKnow = viewerView.CanViewerKnowTrueBioFather(cEntry.childId) &&
                            (cEntry.stage != MARAS::State::ChildStage::Unborn || viewerView.CanViewerKnowPregnancy(cEntry.childId));

                        if (!canKnow) {
                            const std::string motherName = (motherID != 0)
                                ? MARAS::ResolveActorNameSafe(motherID, *worldSnap, *spatialSnap)
                                : otherP.name;
                            const std::string bioName = (bioFatherID != 0 && bioFatherID != MARAS::kUnknownFatherFormID)
                                ? MARAS::ResolveActorNameSafe(bioFatherID, *worldSnap, *spatialSnap)
                                : (!sec.trueBioFatherFallbackName.empty() ? sec.trueBioFatherFallbackName : "another man");
                            if (cEntry.stage == MARAS::State::ChildStage::Unborn) {
                                if (sec.isPregnancySecretForPartner) {
                                    addUniqueRestriction(
                                        ap.knowledgeRestrictions,
                                        std::format(
                                            "{} DOES NOT KNOW about {}'s unannounced pregnancy or its paternity. NEVER mention, hint at, or leak {}'s pregnancy or its biological father into {}'s memory or tags.",
                                            ap.name, motherName, motherName, ap.name));
                                } else {
                                    addUniqueRestriction(
                                        ap.knowledgeRestrictions,
                                        std::format(
                                            "{} DOES NOT KNOW that {}'s unborn child was actually fathered by {}. NEVER mention, hint at, or leak the secret paternity into {}'s memory or tags.",
                                            ap.name, motherName, bioName, ap.name));
                                }
                            } else {
                                const std::string cName = cEntry.name.empty() ? "the child" : cEntry.name;
                                addUniqueRestriction(
                                    ap.knowledgeRestrictions,
                                    std::format(
                                        "{} DOES NOT KNOW that {}'s true biological father is {}. NEVER mention, hint at, or leak {}'s secret paternity into {}'s memory or tags.",
                                        ap.name, cName, bioName, cName, ap.name));
                            }
                        }
                    }
                }
            }

            nlohmann::json participantsJson = nlohmann::json::array();
            nlohmann::json recentEventsParticipantsJson = nlohmann::json::array();
            nlohmann::json targetsJson = nlohmann::json::array();
            auto& memorySvc = SkyrimNetMemoryService::GetSingleton();

            for (const auto& ap : orderedParticipants) {
                nlohmann::json pObj;
                pObj["name"] = ap.name;

                if (ap.formID != 0 && !MARAS::IsSyntheticChildID(ap.formID)) {
                    const MARAS::State::ActorSex sex = MARAS::ResolveActorSexSafe(ap.formID, *worldSnap, *spatialSnap);
                    std::string race = MARAS::ResolveActorRaceSafe(ap.formID, *worldSnap, *spatialSnap);
                    if (race.empty()) race = "Nord";

                    pObj["sex"] = (sex == MARAS::State::ActorSex::Female) ? "female" : "male";
                    pObj["race"] = race;
                    const std::uint64_t actorUuid = GetActorUUID(ap.formID);
                    pObj["uuid"] = (ap.formID == MARAS::kPlayerFormID) ? 0ULL : actorUuid;
                    pObj["relationships"] = memorySvc.BuildActorRelationshipsSummary(ap.formID);
                    if (actorUuid != 0) {
                        recentEventsParticipantsJson.push_back(actorUuid);
                    }
                } else {
                    pObj["sex"] = "unknown";
                    pObj["race"] = "Unknown";
                    pObj["uuid"] = 0ULL;
                    pObj["relationships"] = "None";
                }
                participantsJson.push_back(std::move(pObj));

                if (ap.generateMemory && ap.formID != 0) {
                    nlohmann::json tObj;
                    tObj["name"] = ap.name;
                    tObj["formId"] = std::format("0x{:08X}", ap.formID);

                    std::string roleJoined;
                    for (std::size_t r = 0; r < ap.roles.size(); ++r) {
                        if (r > 0) roleJoined += " -> ";
                        roleJoined += ap.roles[r];
                    }
                    tObj["roleSummary"] = roleJoined.empty() ? "Participant" : roleJoined;
                    tObj["perspectiveNotes"] = ap.perspectiveNotes.empty()
                                                   ? nlohmann::json::array({ "Write a first-person memory of this event from your point of view." })
                                                   : nlohmann::json(ap.perspectiveNotes);
                    tObj["knowledgeRestrictions"] = ap.knowledgeRestrictions;
                    targetsJson.push_back(std::move(tObj));
                }
            }

            ctx["participants"] = std::move(participantsJson);
            ctx["recent_events_participants"] = std::move(recentEventsParticipantsJson);
            ctx["targets"] = std::move(targetsJson);
            return ctx;
        }

    }  // namespace

    bool SkyrimNetMemoryService::CanActorGenerateMemory(std::uint32_t formID) {
        if (formID == 0 || formID == MARAS::kPlayerFormID || formID == MARAS::kPlayerBaseID || formID == MARAS::kUnknownFatherFormID) {
            return false;
        }
        if (MARAS::IsSyntheticChildID(formID)) {
            return false;
        }
        const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
        if (worldSnap->deceased->IsDeceased(MARAS::State::ActorId{ formID })) {
            return false;
        }
        const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
        if (const auto* sample = spatialSnap->Find(MARAS::State::RefId{ formID })) {
            return !sample->IsDead() && !sample->IsDeleted();
        }
        if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(formID)) {
            if (actor->IsDead() || actor->IsDeleted()) {
                return false;
            }
        }
        return true;
    }

    std::string SkyrimNetMemoryService::ResolveBestLocation(const std::vector<std::uint32_t>& actorIDs) {
        const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
        auto& household = MARAS::App::HouseholdUseCases::GetSingleton();
        auto& spatialWorld = MARAS::SpatialWorldIndex::GetSingleton();

        auto tryResolveActorLocation = [&worldSnap, &household, &spatialWorld](std::uint32_t id) -> std::string {
            if (id == 0 || MARAS::IsSyntheticChildID(id)) return "";
            RE::Actor* actor = (id == MARAS::kPlayerFormID)
                                   ? RE::PlayerCharacter::GetSingleton()
                                   : RE::TESForm::LookupByID<RE::Actor>(id);
            if (!actor) {
                actor = spatialWorld.GetActorFromFormId(id);
            }
            if (actor) {
                if (auto* cell = actor->GetParentCell()) {
                    const char* cellName = cell->GetName();
                    if (cellName && cellName[0] != '\0') {
                        if (auto* loc = actor->GetCurrentLocation()) {
                            const char* locName = loc->GetName();
                            if (locName && locName[0] != '\0' && std::string_view(locName) != std::string_view(cellName)) {
                                return std::format("{} ({})", cellName, locName);
                            }
                        }
                        return cellName;
                    }
                }
                if (auto* loc = actor->GetCurrentLocation()) {
                    const char* locName = loc->GetName();
                    if (locName && locName[0] != '\0') {
                        return locName;
                    }
                }
            }
            const std::uint32_t houseID = household.GetTenantHouseFormID(id);
            if (houseID != 0) {
                std::string hName = MARAS::App::HouseholdUseCases::GetHouseName(houseID);
                if (!hName.empty()) return hName;
            }
            if (const auto* prof = worldSnap->actors->Find(MARAS::State::RefId{ id })) {
                if (prof->legacyCurrentHome.has_value() && !prof->legacyCurrentHome->IsNull()) {
                    std::string hName = MARAS::App::HouseholdUseCases::GetHouseName(prof->legacyCurrentHome->raw());
                    if (!hName.empty()) return hName;
                }
                if (prof->legacyOriginalHome.has_value() && !prof->legacyOriginalHome->IsNull()) {
                    const std::uint32_t origHomeID = prof->legacyOriginalHome->raw();
                    if (auto* loc = RE::TESForm::LookupByID<RE::BGSLocation>(origHomeID)) {
                        if (loc->GetName() && loc->GetName()[0] != '\0') return loc->GetName();
                    }
                    if (auto* cell = RE::TESForm::LookupByID<RE::TESObjectCELL>(origHomeID)) {
                        if (cell->GetName() && cell->GetName()[0] != '\0') return cell->GetName();
                    }
                }
            }
            return "";
        };

        for (std::uint32_t id : actorIDs) {
            if (id != MARAS::kPlayerFormID) {
                std::string loc = tryResolveActorLocation(id);
                if (!loc.empty()) return loc;
            }
        }
        for (std::uint32_t id : actorIDs) {
            std::string loc = tryResolveActorLocation(id);
            if (!loc.empty()) return loc;
        }
        return "Skyrim";
    }

    MemoryParticipant SkyrimNetMemoryService::MakeParticipant(
        std::uint32_t formID,
        const std::string& role,
        const std::string& perspectiveNote,
        bool allowGenerateMemory,
        const std::string& knowledgeRestriction,
        std::unordered_set<std::uint32_t> hiddenActorFormIDs)
    {
        MemoryParticipant p;
        p.formID = formID;
        const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
        const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
        if (formID != 0 && MARAS::IsSyntheticChildID(formID)) {
            const auto omniscientView = MARAS::Projection::PerspectiveView::ForDashboard(
                worldSnap, spatialSnap, /*revealSecretsOverride=*/true, &MARAS::GetEngineWerewolfStateProvider());
            if (const auto childOpt = omniscientView.GetPerceivedChild(MARAS::State::ChildId{ formID })) {
                if (!childOpt->name.empty() && !MARAS::Foundation::StringUtils::CaseInsensitiveEquals(childOpt->name, "Newborn")) {
                    p.name = childOpt->name;
                } else {
                    p.name = "child";
                }
            } else {
                p.name = "child";
            }
            p.generateMemory = false;
        } else if (formID != 0) {
            p.name = MARAS::ResolveActorNameSafe(formID, *worldSnap, *spatialSnap);
            if (p.name.empty()) {
                p.name = std::format("NPC (0x{:08X})", formID);
            }
            p.generateMemory = allowGenerateMemory && CanActorGenerateMemory(formID);
        }
        p.role = role;
        p.perspectiveNote = perspectiveNote;
        p.knowledgeRestriction = knowledgeRestriction;
        p.hiddenActorFormIDs = std::move(hiddenActorFormIDs);
        return p;
    }

    std::string SkyrimNetMemoryService::BuildActorRelationshipsSummary(std::uint32_t actorFormID) const {
        if (actorFormID == 0 || MARAS::IsSyntheticChildID(actorFormID)) {
            return "None";
        }
        const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
        const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
        const auto targetView = MARAS::Projection::PerspectiveView::ForDialogueTarget(
            worldSnap, spatialSnap, &MARAS::GetEngineWerewolfStateProvider());
        const MARAS::State::ActorId targetActorId{ actorFormID };
        const auto perceivedEdges = targetView.GetPerceivedRelationshipsOf(targetActorId);
        const auto visibleChildren = targetView.GetVisibleChildren();

        bool hasOpenMainPartner = false;
        for (const auto& edge : perceivedEdges) {
            if (MARAS::Foundation::IsMainTierStatus(edge.status) && edge.isOpen) {
                hasOpenMainPartner = true;
                break;
            }
        }

        std::ostringstream ss;
        bool first = true;

        for (const auto& edge : perceivedEdges) {
            if (edge.status == MARAS::Foundation::RelationshipStatus::Candidate ||
                edge.status == MARAS::Foundation::RelationshipStatus::Unknown) {
                continue;
            }

            const MARAS::State::ActorId partnerActorId = edge.Other(targetActorId);
            const std::uint32_t partnerId = partnerActorId.raw();
            const std::string partnerName = MARAS::ResolveActorNameSafe(partnerId, *worldSnap, *spatialSnap);

            std::size_t childCount = 0;
            for (const auto& child : visibleChildren) {
                if ((child.guardians.slotA == targetActorId && child.guardians.slotB == partnerActorId) ||
                    (child.guardians.slotB == targetActorId && child.guardians.slotA == partnerActorId)) {
                    ++childCount;
                }
            }

            const std::string statusStr = MARAS::Foundation::StringUtils::ToLowerStd(
                MARAS::Foundation::RelationshipStatusToString(edge.status));

            if (!first) ss << "\n";
            first = false;

            if (edge.status == MARAS::Foundation::RelationshipStatus::Lover) {
                const std::string loverPerm = hasOpenMainPartner ? "allowed by open main relationship" : "secret affair / lover";
                ss << std::format("- Lover with {} ({}, {} {})", partnerName, loverPerm, childCount, childCount == 1 ? "child" : "children");
            } else if (MARAS::Foundation::IsMainTierStatus(edge.status)) {
                const std::string perm = edge.isOpen ? "open primary partner" : "exclusive primary partner";
                ss << std::format("- {} with {} ({}, {} {})", statusStr, partnerName, perm, childCount, childCount == 1 ? "child" : "children");
            } else {
                ss << std::format("- {} with {}", statusStr, partnerName);
            }
        }
        return ss.str().empty() ? "None (single / no active relationships)" : ss.str();
    }

    bool SkyrimNetMemoryService::CanMergeWithEpisode(const MemoryEpisode& episode, const MemoryEvent& event) const {
        for (const auto& p : event.participants) {
            if (p.formID != 0 && episode.participantFormIDs.contains(p.formID)) {
                return true;
            }
        }
        return false;
    }

    void SkyrimNetMemoryService::MergeEpisodes(MemoryEpisode& dst, MemoryEpisode&& src) {
        if (src.firstEventTime < dst.firstEventTime) {
            dst.firstEventTime = src.firstEventTime;
        }
        if (src.flushTime > dst.flushTime) {
            dst.flushTime = src.flushTime;
        }
        for (auto& ev : src.events) {
            dst.events.push_back(std::move(ev));
        }
        dst.participantFormIDs.insert(src.participantFormIDs.begin(), src.participantFormIDs.end());
        dst.targetFormIDs.insert(src.targetFormIDs.begin(), src.targetFormIDs.end());
        dst.isMatchmaking = dst.isMatchmaking && src.isMatchmaking;
    }

    void SkyrimNetMemoryService::RecordEvent(MemoryEvent event) {
        if (IsSuppressed() || !IsSkyrimNetAvailable()) {
            return;
        }

        bool hasAnyTarget = false;
        for (const auto& p : event.participants) {
            if (p.generateMemory && p.formID != 0) {
                hasAnyTarget = true;
                break;
            }
        }
        if (!hasAnyTarget) {
            MARAS_LOG_DEBUG("[MemoryService] Skipping event '{}' / '{}': no non-Player living NPC targets",
                            event.eventCategory, event.eventType);
            return;
        }

        if (IsMatchmakingApplyActive()) {
            event.isMatchmaking = true;
        }
        const auto now = std::chrono::steady_clock::now();
        std::lock_guard<std::mutex> lock(mutex_);

        std::vector<std::size_t> matchingIndices;
        for (std::size_t i = 0; i < activeEpisodes_.size(); ++i) {
            if (CanMergeWithEpisode(activeEpisodes_[i], event)) {
                matchingIndices.push_back(i);
            }
        }

        if (matchingIndices.empty()) {
            MemoryEpisode ep;
            ep.episodeID = nextEpisodeID_++;
            ep.firstEventTime = now;
            ep.isMatchmaking = event.isMatchmaking;
            const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
            const auto& settings = *worldSnap->settings;
            const bool useLLM = ep.isMatchmaking ? settings.matchmakingGenerateMemories : settings.skyrimnetUseLLMMemories;
            const auto graceWindow = useLLM ? kEpisodeGraceWindow : kProgrammaticGraceWindow;
            ep.flushTime = now + graceWindow;
            for (const auto& p : event.participants) {
                if (p.formID != 0) {
                    ep.participantFormIDs.insert(p.formID);
                    if (p.generateMemory) {
                        ep.targetFormIDs.insert(p.formID);
                    }
                }
            }
            MARAS_LOG_INFO("[MemoryService] Created Episode #{} for '{}' / '{}' ({} target(s), flushes in {}s)",
                           ep.episodeID, event.eventCategory, event.eventType, ep.targetFormIDs.size(), graceWindow.count());
            ep.events.push_back(std::move(event));
            activeEpisodes_.push_back(std::move(ep));
        } else {
            const std::size_t primaryIdx = matchingIndices.front();
            auto& primaryEp = activeEpisodes_[primaryIdx];

            // Merge any additional bridged episodes in reverse index order
            for (std::size_t k = matchingIndices.size() - 1; k >= 1; --k) {
                const std::size_t mergeIdx = matchingIndices[k];
                MergeEpisodes(primaryEp, std::move(activeEpisodes_[mergeIdx]));
                activeEpisodes_.erase(activeEpisodes_.begin() + static_cast<std::ptrdiff_t>(mergeIdx));
            }

            for (const auto& p : event.participants) {
                if (p.formID != 0) {
                    primaryEp.participantFormIDs.insert(p.formID);
                    if (p.generateMemory) {
                        primaryEp.targetFormIDs.insert(p.formID);
                    }
                }
            }

            MARAS_LOG_INFO("[MemoryService] Appended '{}' / '{}' to Episode #{} (now {} event(s), {} target(s))",
                           event.eventCategory, event.eventType, primaryEp.episodeID,
                           primaryEp.events.size() + 1, primaryEp.targetFormIDs.size());
            primaryEp.isMatchmaking = primaryEp.isMatchmaking && event.isMatchmaking;
            primaryEp.events.push_back(std::move(event));
        }
    }

    void SkyrimNetMemoryService::Tick() {
        if (!IsSkyrimNetAvailable()) {
            return;
        }

        std::vector<MemoryEpisode> readyToFlush;
        {
            const auto now = std::chrono::steady_clock::now();
            std::lock_guard<std::mutex> lock(mutex_);
            if (activeEpisodes_.empty()) {
                return;
            }
            const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
            const auto& settings = *worldSnap->settings;
            auto it = activeEpisodes_.begin();
            while (it != activeEpisodes_.end()) {
                const bool useLLM = it->isMatchmaking ? settings.matchmakingGenerateMemories : settings.skyrimnetUseLLMMemories;
                const auto effectiveFlushTime = useLLM
                                                    ? it->flushTime
                                                    : (std::min)(it->flushTime, it->firstEventTime + kProgrammaticGraceWindow);
                if (now >= effectiveFlushTime) {
                    readyToFlush.push_back(std::move(*it));
                    it = activeEpisodes_.erase(it);
                } else {
                    ++it;
                }
            }
        }

        for (auto& ep : readyToFlush) {
            DispatchEpisodeToLLM(std::move(ep));
        }
    }

    void SkyrimNetMemoryService::Revert() {
        std::lock_guard<std::mutex> lock(mutex_);
        activeEpisodes_.clear();
        nextEpisodeID_ = 1;
        MARAS_LOG_INFO("[MemoryService] Cleared pending memory episodes on Revert");
    }

    void SkyrimNetMemoryService::DispatchEpisodeToLLM(MemoryEpisode episode) {
        if (!IsSkyrimNetAvailable()) {
            return;
        }

        // Collect ordered target FormIDs and per-target relatedActorFormIDs (excluding hiddenActorFormIDs)
        std::vector<std::uint32_t> targetActors;
        std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> relatedActorsByTarget;
        std::unordered_map<std::uint32_t, std::unordered_set<std::uint32_t>> hiddenActorsByTarget;

        for (const auto& ev : episode.events) {
            std::vector<std::uint32_t> eventRealActors;
            for (const auto& p : ev.participants) {
                if (p.formID != 0 && !MARAS::IsSyntheticChildID(p.formID)) {
                    eventRealActors.push_back(p.formID);
                }
                if (p.formID != 0) {
                    for (std::uint32_t hiddenID : p.hiddenActorFormIDs) {
                        hiddenActorsByTarget[p.formID].insert(hiddenID);
                    }
                }
                if (p.generateMemory && p.formID != 0 && CanActorGenerateMemory(p.formID)) {
                    if (std::find(targetActors.begin(), targetActors.end(), p.formID) == targetActors.end()) {
                        targetActors.push_back(p.formID);
                    }
                }
            }
            for (const auto& p : ev.participants) {
                if (p.generateMemory && p.formID != 0) {
                    auto& relVec = relatedActorsByTarget[p.formID];
                    for (std::uint32_t otherID : eventRealActors) {
                        if (otherID != p.formID && std::find(relVec.begin(), relVec.end(), otherID) == relVec.end()) {
                            relVec.push_back(otherID);
                        }
                    }
                }
            }
        }

        for (auto& [targetID, relVec] : relatedActorsByTarget) {
            auto hidIt = hiddenActorsByTarget.find(targetID);
            if (hidIt != hiddenActorsByTarget.end() && !hidIt->second.empty()) {
                relVec.erase(
                    std::remove_if(relVec.begin(), relVec.end(), [&](std::uint32_t id) {
                        return hidIt->second.contains(id);
                    }),
                    relVec.end());
            }
        }

        if (targetActors.empty()) {
            return;
        }

        const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
        const auto& settings = *worldSnap->settings;
        const bool useLLM = episode.isMatchmaking ? settings.matchmakingGenerateMemories : settings.skyrimnetUseLLMMemories;
        if (!useLLM) {
            const std::uint64_t epID = episode.episodeID;
            const std::size_t eventCount = episode.events.size();
            auto entries = BuildProgrammaticMemories(episode, targetActors, relatedActorsByTarget);
            if (entries.empty()) {
                return;
            }
            StampEpisodeSecrecy(episode, entries);
            MARAS_LOG_INFO("[MemoryService] Built {} programmatic memory entry/entries for Episode #{} ({} event(s), LLM memories disabled)",
                           entries.size(), epID, eventCount);
            MARAS::AddCurrentEpochTask(
                "SkyrimNetMemoryService::IngestProgrammaticEpisode",
                [epID, entries = std::move(entries)]() {
                    std::lock_guard papyrusLock(MARAS::GetPapyrusMutex());
                    SkyrimNetMemoryService::GetSingleton().IngestMemories(entries);
                    MARAS_LOG_INFO("[MemoryService] Episode #{}: Ingested {} programmatic memory entry/entries into SkyrimNet",
                                   epID, entries.size());
                });
            return;
        }

        nlohmann::json ctx = BuildEpisodePromptContext(episode);
        std::string contextJson = SafeJsonDump(ctx);
        std::string promptName = "maras_evaluations/maras_event_memories";

        const std::uint64_t epID = episode.episodeID;
        const std::size_t eventCount = episode.events.size();
        const MARAS::SessionEpoch expectedEpoch = MARAS::GetSessionEpoch();

        MARAS_LOG_INFO("[MemoryService] Dispatching Episode #{} ({} event(s), {} target NPC(s)) to LLM",
                       epID, eventCount, targetActors.size());

        SendCustomPromptToLLM(
            promptName,
            "memory",
            contextJson,
            [expectedEpoch,
             epID,
             episode = std::move(episode),
             targetActors = std::move(targetActors),
             relatedActorsByTarget = std::move(relatedActorsByTarget)](
                const char* response, int success) mutable {
                if (!MARAS::IsSessionEpochCurrent(expectedEpoch)) {
                    MARAS_LOG_DEBUG("[MemoryService] Dropping stale Episode #{} LLM memory callback across save boundary (expected={}, current={})",
                                    epID, expectedEpoch, MARAS::GetSessionEpoch());
                    return;
                }
                std::string respStr = (response && response[0] != '\0') ? std::string(response) : "";
                if (!success || respStr.empty()) {
                    MARAS_LOG_WARN("[MemoryService] Episode #{} LLM memory request failed or returned empty response; falling back to programmatic memories",
                                   epID);
                    MARAS::AddEpochTask(
                        expectedEpoch,
                        "SkyrimNetMemoryService::IngestProgrammaticFallback",
                        [epID,
                         episode = std::move(episode),
                         targetActors = std::move(targetActors),
                         relatedActorsByTarget = std::move(relatedActorsByTarget)]() {
                            std::lock_guard papyrusLock(MARAS::GetPapyrusMutex());
                            auto& svc = SkyrimNetMemoryService::GetSingleton();
                            auto fallbackEntries = svc.BuildProgrammaticMemories(episode, targetActors, relatedActorsByTarget);
                            if (fallbackEntries.empty()) {
                                MARAS_LOG_WARN("[MemoryService] Episode #{}: Programmatic fallback produced 0 entries after failed LLM request", epID);
                                return;
                            }
                            StampEpisodeSecrecy(episode, fallbackEntries);
                            svc.IngestMemories(fallbackEntries);
                            MARAS_LOG_INFO("[MemoryService] Episode #{}: Ingested {} programmatic fallback memory entry/entries after failed LLM request",
                                           epID, fallbackEntries.size());
                        });
                    return;
                }
                MARAS::AddEpochTask(
                    expectedEpoch,
                    "SkyrimNetMemoryService::IngestLLMEpisode",
                    [epID,
                     respStr = std::move(respStr),
                     episode = std::move(episode),
                     targetActors = std::move(targetActors),
                     relatedActorsByTarget = std::move(relatedActorsByTarget)]() {
                        std::lock_guard papyrusLock(MARAS::GetPapyrusMutex());
                        auto& svc = SkyrimNetMemoryService::GetSingleton();
                        auto entries = svc.ParseGeneratedMemories(respStr, targetActors, relatedActorsByTarget);
                        if (entries.empty()) {
                            auto fallbackEntries = svc.BuildProgrammaticMemories(episode, targetActors, relatedActorsByTarget);
                            if (fallbackEntries.empty()) {
                                MARAS_LOG_WARN("[MemoryService] Episode #{}: LLM parse failed and programmatic fallback produced 0 entries", epID);
                                return;
                            }
                            StampEpisodeSecrecy(episode, fallbackEntries);
                            svc.IngestMemories(fallbackEntries);
                            MARAS_LOG_INFO("[MemoryService] Episode #{}: Fell back to {} programmatic memory entry/entries after LLM parse failure",
                                           epID, fallbackEntries.size());
                            return;
                        }

                        // Supplement any target actors omitted by a partial LLM response (e.g., salvaged partial JSON).
                        std::unordered_set<std::uint32_t> coveredActors;
                        coveredActors.reserve(entries.size());
                        for (const auto& entry : entries) {
                            if (entry.actorFormID != 0) {
                                coveredActors.insert(entry.actorFormID);
                            }
                        }

                        auto& spatialWorld = MARAS::SpatialWorldIndex::GetSingleton();
                        std::vector<std::uint32_t> missingTargets;
                        for (std::uint32_t rawTargetID : targetActors) {
                            if (rawTargetID == 0 || rawTargetID == MARAS::kPlayerFormID) {
                                continue;
                            }
                            std::uint32_t resolvedID = rawTargetID;
                            if (auto* refr = MARAS::ActorSvc::GetReference(rawTargetID)) {
                                resolvedID = refr->GetFormID();
                            } else if (std::uint32_t ref = spatialWorld.GetRefID(rawTargetID); ref != 0) {
                                resolvedID = ref;
                            }
                            if (!coveredActors.contains(rawTargetID) && !coveredActors.contains(resolvedID)) {
                                missingTargets.push_back(rawTargetID);
                            }
                        }

                        if (!missingTargets.empty()) {
                            const std::size_t llmCount = entries.size();
                            auto supplement = svc.BuildProgrammaticMemories(episode, missingTargets, relatedActorsByTarget);
                            if (!supplement.empty()) {
                                const std::size_t fallbackCount = supplement.size();
                                entries.insert(entries.end(),
                                               std::make_move_iterator(supplement.begin()),
                                               std::make_move_iterator(supplement.end()));
                                MARAS_LOG_INFO("[MemoryService] Episode #{}: Supplemented {} LLM memory entry/entries with {} programmatic fallback entry/entries for missing target(s)",
                                               epID, llmCount, fallbackCount);
                            }
                        }

                        StampEpisodeSecrecy(episode, entries);
                        svc.IngestMemories(entries);
                        MARAS_LOG_INFO("[MemoryService] Episode #{}: Ingested {} memory entry/entries into SkyrimNet",
                                       epID, entries.size());
                    });
            });
    }

    std::vector<MARAS::App::GeneratedMemoryEntry> SkyrimNetMemoryService::ParseGeneratedMemories(
        const std::string& response,
        const std::vector<std::uint32_t>& targetActors,
        const std::unordered_map<std::uint32_t, std::vector<std::uint32_t>>& relatedActorsByTarget)
    {
        std::vector<MARAS::App::GeneratedMemoryEntry> entries;
        if (response.empty() || targetActors.empty()) {
            return entries;
        }

        nlohmann::json resp = MARAS::JsonService::ParseLLMJson(response);
        nlohmann::json singleObjectArray;
        const auto* memsArray = FindMemoriesJsonArray(resp);
        if (!memsArray && resp.is_object() && resp.contains("content") && resp["content"].is_string()) {
            singleObjectArray = nlohmann::json::array();
            singleObjectArray.push_back(std::move(resp));
            memsArray = &singleObjectArray;
        }
        if (!memsArray) {
            MARAS_LOG_WARN("[MemoryService] Failed to parse memories array from LLM response ({} bytes): '{}'",
                           response.size(), MARAS::Foundation::FormatCompactLogPreview(response));
            MARAS_LOG_TRACE("[MemoryService] Raw unparseable LLM memory response: {}", response);
            return entries;
        }

        struct TargetNameInfo {
            std::uint32_t formID = 0;
            std::string name;
            std::string nameLower;
        };
        std::vector<TargetNameInfo> targetInfos;
        targetInfos.reserve(targetActors.size());
        for (std::uint32_t id : targetActors) {
            TargetNameInfo info;
            info.formID = id;
            info.name = MARAS::ActorSvc::GetName(id);
            info.nameLower = MARAS::Foundation::StringUtils::ToLowerStd(info.name);
            targetInfos.push_back(std::move(info));
        }

        auto& spatialWorld = MARAS::SpatialWorldIndex::GetSingleton();
        std::size_t idx = 0;
        for (const auto& item : *memsArray) {
            if (!item.is_object()) continue;

            std::string actorName = GetJsonString(item, "actor");
            std::string actorFormIdStr = GetJsonString(item, "actorFormId");
            std::uint32_t memActorId = ParseHexFormID(actorFormIdStr);

            if (memActorId != 0) {
                bool validTarget = std::find(targetActors.begin(), targetActors.end(), memActorId) != targetActors.end();
                if (!validTarget) {
                    memActorId = 0;
                }
            }

            if (memActorId == 0 && !actorName.empty()) {
                std::string actorNameLower = MARAS::Foundation::StringUtils::ToLowerStd(actorName);
                for (const auto& t : targetInfos) {
                    if (!t.nameLower.empty() &&
                        (actorNameLower == t.nameLower || actorNameLower.find(t.nameLower) != std::string::npos ||
                         t.nameLower.find(actorNameLower) != std::string::npos)) {
                        memActorId = t.formID;
                        break;
                    }
                }
            }

            if (memActorId == 0 && idx < targetActors.size()) {
                memActorId = targetActors[idx];
            }

            if (memActorId != 0) {
                if (auto* refr = MARAS::ActorSvc::GetReference(memActorId)) {
                    memActorId = refr->GetFormID();
                } else {
                    std::uint32_t ref = spatialWorld.GetRefID(memActorId);
                    if (ref != 0) memActorId = ref;
                }
            }

            MARAS::App::GeneratedMemoryEntry entry;
            entry.actorFormID = memActorId;
            entry.actorName = !actorName.empty() ? actorName : MARAS::ActorSvc::GetName(memActorId);
            entry.content = GetJsonString(item, "content");
            entry.location = GetJsonString(item, "location", "Skyrim");
            entry.emotion = GetJsonString(item, "emotion", "content");
            entry.importanceScore = GetJsonFloat(item, "importance_score", 0.7f);
            entry.type = GetJsonString(item, "type", "RELATIONSHIP");

            if (item.contains("tags") && item["tags"].is_array()) {
                for (const auto& tag : item["tags"]) {
                    if (tag.is_string()) {
                        entry.tags.push_back(tag.get<std::string>());
                    }
                }
            }

            auto relIt = relatedActorsByTarget.find(memActorId);
            if (relIt != relatedActorsByTarget.end()) {
                entry.relatedActorFormIDs = relIt->second;
            } else {
                for (std::uint32_t tID : targetActors) {
                    if (tID != memActorId && tID != 0) {
                        entry.relatedActorFormIDs.push_back(tID);
                    }
                }
            }

            if (entry.actorFormID != 0 && !entry.content.empty()) {
                entries.push_back(std::move(entry));
            }
            ++idx;
        }

        return entries;
    }

    std::vector<MARAS::App::GeneratedMemoryEntry> SkyrimNetMemoryService::BuildProgrammaticMemories(
        const MemoryEpisode& episode,
        const std::vector<std::uint32_t>& targetActors,
        const std::unordered_map<std::uint32_t, std::vector<std::uint32_t>>& relatedActorsByTarget) const
    {
        std::vector<MARAS::App::GeneratedMemoryEntry> entries;
        if (episode.events.empty() || targetActors.empty()) {
            return entries;
        }

        auto addUniqueTag = [](std::vector<std::string>& tags, std::string_view raw) {
            if (tags.size() >= 6) return;
            std::string norm = NormalizeTagToken(raw);
            if (!norm.empty() && std::find(tags.begin(), tags.end(), norm) == tags.end()) {
                tags.push_back(std::move(norm));
            }
        };

        auto& spatialWorld = MARAS::SpatialWorldIndex::GetSingleton();

        for (std::uint32_t rawTargetID : targetActors) {
            if (rawTargetID == 0 || rawTargetID == MARAS::kPlayerFormID) {
                continue;
            }

            std::string combinedContent;
            std::string bestLocation = "Skyrim";
            std::string bestType = "RELATIONSHIP";
            std::string bestEmotion = "content";
            float bestImportance = 0.0f;
            std::vector<std::string> tags;
            std::unordered_set<std::uint32_t> hiddenForTarget;
            bool participated = false;

            for (const auto& ev : episode.events) {
                for (const auto& p : ev.participants) {
                    if (p.formID == rawTargetID && p.generateMemory) {
                        for (std::uint32_t hid : p.hiddenActorFormIDs) {
                            hiddenForTarget.insert(hid);
                        }
                    }
                }
            }

            for (const auto& ev : episode.events) {
                const MemoryParticipant* selfParticipant = nullptr;
                for (const auto& p : ev.participants) {
                    if (p.formID == rawTargetID && p.generateMemory) {
                        selfParticipant = &p;
                        break;
                    }
                }
                if (!selfParticipant) {
                    continue;
                }

                participated = true;
                std::string sentence = ConvertPerspectiveNoteToFirstPerson(selfParticipant->perspectiveNote);
                if (!sentence.empty()) {
                    if (!combinedContent.empty()) {
                        combinedContent += " ";
                    }
                    combinedContent += sentence;
                }

                if (!ev.location.empty() && ev.location != "Skyrim") {
                    bestLocation = ev.location;
                }

                std::string evType;
                std::string evEmotion;
                float evImp = 0.70f;
                DeriveProgrammaticMetadata(ev.eventCategory, ev.eventType, selfParticipant->role,
                                           evType, evEmotion, evImp);
                if (evImp >= bestImportance) {
                    bestImportance = evImp;
                    bestType = std::move(evType);
                    bestEmotion = std::move(evEmotion);
                }

                addUniqueTag(tags, ev.eventCategory);
                addUniqueTag(tags, ev.eventType);
                addUniqueTag(tags, selfParticipant->role);
                for (const auto& otherP : ev.participants) {
                    if (otherP.formID != rawTargetID && !otherP.name.empty() &&
                        (otherP.formID == 0 || !hiddenForTarget.contains(otherP.formID))) {
                        addUniqueTag(tags, otherP.name);
                    }
                }
            }

            if (!participated || combinedContent.empty()) {
                continue;
            }

            std::uint32_t memActorId = rawTargetID;
            if (auto* refr = MARAS::ActorSvc::GetReference(memActorId)) {
                memActorId = refr->GetFormID();
            } else {
                std::uint32_t ref = spatialWorld.GetRefID(memActorId);
                if (ref != 0) memActorId = ref;
            }

            MARAS::App::GeneratedMemoryEntry entry;
            entry.actorFormID = memActorId;
            entry.actorName = MARAS::ActorSvc::GetName(rawTargetID);
            entry.content = std::move(combinedContent);
            entry.location = std::move(bestLocation);
            entry.emotion = std::move(bestEmotion);
            entry.importanceScore = (bestImportance > 0.0f) ? bestImportance : 0.70f;
            entry.type = std::move(bestType);
            entry.tags = std::move(tags);

            auto relIt = relatedActorsByTarget.find(rawTargetID);
            if (relIt == relatedActorsByTarget.end()) {
                relIt = relatedActorsByTarget.find(memActorId);
            }
            if (relIt != relatedActorsByTarget.end()) {
                entry.relatedActorFormIDs = relIt->second;
            } else {
                for (std::uint32_t tID : targetActors) {
                    if (tID != rawTargetID && tID != memActorId && tID != 0 && !hiddenForTarget.contains(tID)) {
                        entry.relatedActorFormIDs.push_back(tID);
                    }
                }
            }

            entries.push_back(std::move(entry));
        }

        return entries;
    }

    void SkyrimNetMemoryService::IngestMemories(
        const std::vector<MARAS::App::GeneratedMemoryEntry>& memories,
        const std::vector<std::uint32_t>& fallbackRelatedActors)
    {
        for (const auto& mem : memories) {
            if (mem.actorFormID == 0 || mem.actorFormID == MARAS::kPlayerFormID || mem.content.empty()) {
                continue;
            }
            std::vector<std::uint32_t> related = mem.relatedActorFormIDs;
            for (std::uint32_t fb : fallbackRelatedActors) {
                if (fb != 0 && fb != mem.actorFormID && std::find(related.begin(), related.end(), fb) == related.end()) {
                    related.push_back(fb);
                }
            }
            AddActorMemory(
                mem.actorFormID,
                mem.content,
                mem.importanceScore,
                mem.type,
                mem.emotion,
                mem.location,
                mem.tags,
                related);
            MARAS::App::PersonalHistoryRecorder::RecordMarasMemory(
                mem.actorFormID,
                mem.content,
                mem.type,
                mem.emotion,
                mem.location,
                related,
                mem.secrecy,
                mem.secrecyRefActorID);
        }
    }

    void SkyrimNetMemoryService::PreviewRelationshipMemories(
        std::uint32_t actorA,
        std::uint32_t actorB,
        const std::string& targetStatus,
        const std::string& action)
    {
        if (!IsSkyrimNetAvailable() || actorA == 0 || actorB == 0) {
            MARAS::App::GetUiBridgeGateway().SendGeneratedMemories(actorB, nlohmann::json::array());
            return;
        }

        std::string nameA = MARAS::ActorSvc::GetName(actorA);
        std::string nameB = MARAS::ActorSvc::GetName(actorB);

        MemoryEvent ev;
        ev.eventCategory = "relationship_change";
        ev.eventType = targetStatus;
        ev.location = ResolveBestLocation({ actorA, actorB });
        ev.eventHeadline = std::format("{} and {} underwent a relationship transition (action: {}, status: {}).",
                                       nameA, nameB, action, targetStatus);
        ev.participants.push_back(MakeParticipant(
            actorA,
            "partner",
            std::format("You and {} entered '{}' status (action: {}).", nameB, targetStatus, action),
            true));
        ev.participants.push_back(MakeParticipant(
            actorB,
            "partner",
            std::format("You and {} entered '{}' status (action: {}).", nameA, targetStatus, action),
            true));

        MemoryEpisode previewEp;
        previewEp.episodeID = 0;
        previewEp.events.push_back(std::move(ev));

        nlohmann::json ctx = BuildEpisodePromptContext(previewEp);
        std::string contextJson = SafeJsonDump(ctx);
        std::string promptName = "maras_evaluations/maras_event_memories";

        std::vector<std::uint32_t> targets;
        if (CanActorGenerateMemory(actorA)) targets.push_back(actorA);
        if (CanActorGenerateMemory(actorB)) targets.push_back(actorB);

        const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
        const auto& settings = *worldSnap->settings;
        const bool useLLM = settings.matchmakingGenerateMemories;
        if (!useLLM) {
            std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> relMap;
            relMap[actorA] = { actorB };
            relMap[actorB] = { actorA };
            auto entries = BuildProgrammaticMemories(previewEp, targets, relMap);
            nlohmann::json outputArray = nlohmann::json::array();
            for (const auto& entry : entries) {
                nlohmann::json m;
                m["actor"] = entry.actorName;
                m["actorFormId"] = FormatHexFormID(entry.actorFormID);
                m["content"] = entry.content;
                m["location"] = entry.location;
                m["emotion"] = entry.emotion;
                m["importance_score"] = entry.importanceScore;
                m["type"] = entry.type;
                m["tags"] = entry.tags;
                outputArray.push_back(std::move(m));
            }
            MARAS::App::GetUiBridgeGateway().SendGeneratedMemories(actorB, outputArray);
            return;
        }

        const MARAS::SessionEpoch expectedEpoch = MARAS::GetSessionEpoch();
        SendCustomPromptToLLM(
            promptName,
            "memory",
            contextJson,
            [expectedEpoch, actorA, actorB, targetStatus, action, targets = std::move(targets)](const char* response, int success) mutable {
                if (!MARAS::IsSessionEpochCurrent(expectedEpoch)) {
                    return;
                }
                std::string respStr = (response && response[0] != '\0') ? std::string(response) : "";
                MARAS::AddEpochTask(
                    expectedEpoch,
                    "SkyrimNetMemoryService::PreviewMemoriesResult",
                    [expectedEpoch, actorA, actorB, targetStatus, action, success, respStr = std::move(respStr), targets = std::move(targets)]() {
                        std::lock_guard lock(MARAS::GetPapyrusMutex());
                        auto& svc = SkyrimNetMemoryService::GetSingleton();
                        if (!success || respStr.empty()) {
                            MARAS::App::ShowLLMRetryModal(
                                MARAS::Tr("modal.llm_retry.eval_memory_failed"),
                                std::format("{} & {}: LLM memory generation request failed or returned an empty response.",
                                            MARAS::ActorSvc::GetName(actorA), MARAS::ActorSvc::GetName(actorB)),
                                MARAS::App::LLMFailureType::RequestFailed,
                                [expectedEpoch, actorA, actorB, targetStatus, action]() {
                                    std::lock_guard retryLock(MARAS::GetPapyrusMutex());
                                    if (!MARAS::IsSessionEpochCurrent(expectedEpoch)) return;
                                    SkyrimNetMemoryService::GetSingleton().PreviewRelationshipMemories(actorA, actorB, targetStatus, action);
                                },
                                [expectedEpoch, actorB]() {
                                    std::lock_guard cancelLock(MARAS::GetPapyrusMutex());
                                    if (!MARAS::IsSessionEpochCurrent(expectedEpoch)) return;
                                    MARAS::App::GetUiBridgeGateway().SendGeneratedMemories(actorB, nlohmann::json::array());
                                },
                                "memory");
                            return;
                        }

                        std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> relMap;
                        relMap[actorA] = { actorB };
                        relMap[actorB] = { actorA };
                        auto entries = svc.ParseGeneratedMemories(respStr, targets, relMap);
                        if (entries.empty()) {
                            MARAS::App::ShowLLMRetryModal(
                                MARAS::Tr("modal.llm_retry.eval_memory_failed"),
                                std::format("{} & {}: Failed to parse memories array from LLM response.",
                                            MARAS::ActorSvc::GetName(actorA), MARAS::ActorSvc::GetName(actorB)),
                                MARAS::App::LLMFailureType::InvalidJson,
                                [expectedEpoch, actorA, actorB, targetStatus, action]() {
                                    std::lock_guard retryLock(MARAS::GetPapyrusMutex());
                                    if (!MARAS::IsSessionEpochCurrent(expectedEpoch)) return;
                                    SkyrimNetMemoryService::GetSingleton().PreviewRelationshipMemories(actorA, actorB, targetStatus, action);
                                },
                                [expectedEpoch, actorB]() {
                                    std::lock_guard cancelLock(MARAS::GetPapyrusMutex());
                                    if (!MARAS::IsSessionEpochCurrent(expectedEpoch)) return;
                                    MARAS::App::GetUiBridgeGateway().SendGeneratedMemories(actorB, nlohmann::json::array());
                                },
                                "memory");
                            return;
                        }

                        nlohmann::json outputArray = nlohmann::json::array();
                        for (const auto& entry : entries) {
                            nlohmann::json m;
                            m["actor"] = entry.actorName;
                            m["actorFormId"] = FormatHexFormID(entry.actorFormID);
                            m["content"] = entry.content;
                            m["location"] = entry.location;
                            m["emotion"] = entry.emotion;
                            m["importance_score"] = entry.importanceScore;
                            m["type"] = entry.type;
                            m["tags"] = entry.tags;
                            outputArray.push_back(std::move(m));
                        }
                        MARAS::App::GetUiBridgeGateway().SendGeneratedMemories(actorB, outputArray);
                    });
            });
    }

    // =========================================================================
    // Category 1: Relationship Status Transitions & Open/Close Toggles
    // =========================================================================

    void SkyrimNetMemoryService::RecordRelationshipStatusChange(
        std::uint32_t initiatorID,
        std::uint32_t partnerID,
        MARAS::Foundation::RelationshipStatus oldStatus,
        MARAS::Foundation::RelationshipStatus newStatus)
    {
        if (IsSuppressed() || !IsSkyrimNetAvailable()) return;
        if (newStatus == MARAS::Foundation::RelationshipStatus::Candidate ||
            newStatus == MARAS::Foundation::RelationshipStatus::Unknown) {
            return;
        }

        const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
        const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
        const std::string nameA = MARAS::ResolveActorNameSafe(initiatorID, *worldSnap, *spatialSnap);
        const std::string nameB = MARAS::ResolveActorNameSafe(partnerID, *worldSnap, *spatialSnap);
        const std::string newStr = MARAS::Foundation::StringUtils::ToLowerStd(
            MARAS::Foundation::RelationshipStatusToString(newStatus));

        MemoryEvent ev;
        ev.eventCategory = "relationship_change";
        ev.eventType = newStr;
        ev.location = ResolveBestLocation({ initiatorID, partnerID });

        const auto omniscientView = MARAS::Projection::PerspectiveView::ForDashboard(
            worldSnap, spatialSnap, /*revealSecretsOverride=*/true, &MARAS::GetEngineWerewolfStateProvider());
        const auto pairOpt = omniscientView.GetPerceivedPair(
            MARAS::State::ActorId{ initiatorID }, MARAS::State::ActorId{ partnerID });
        const bool isCheatingLover =
            (newStatus == MARAS::Foundation::RelationshipStatus::Lover) && pairOpt.has_value() && pairOpt->isCheatingPair;

        bool isTalkingStage = false;
        if (isCheatingLover) {
            for (const auto& rec : omniscientView.GetKnownAffairsInvolving(MARAS::State::ActorId{ initiatorID })) {
                if (((rec.cheater.raw() == initiatorID && rec.paramour.raw() == partnerID) ||
                     (rec.cheater.raw() == partnerID && rec.paramour.raw() == initiatorID)) &&
                    rec.affairStatus == MARAS::State::AffairStatus::Ongoing &&
                    rec.effectiveAffairStage == MARAS::State::AffairStage::Talking) {
                    isTalkingStage = true;
                    break;
                }
            }
        }

        auto copy = MARAS::Domain::Relationships::BuildRelationshipChangeMemoryCopy(
            nameA, nameB, oldStatus, newStatus, isCheatingLover, isTalkingStage);
        ev.eventHeadline = std::move(copy.headline);
        ev.participants.push_back(MakeParticipant(
            initiatorID,
            std::move(copy.initiatorRole),
            std::move(copy.initiatorPerspective),
            true));
        ev.participants.push_back(MakeParticipant(
            partnerID,
            std::move(copy.partnerRole),
            std::move(copy.partnerPerspective),
            true));

        RecordEvent(std::move(ev));
    }

    void SkyrimNetMemoryService::RecordOpenRelationshipToggle(std::uint32_t actorA, std::uint32_t actorB, bool isOpen) {
        if (IsSuppressed() || !IsSkyrimNetAvailable()) return;

        const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
        const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
        const std::string nameA = MARAS::ResolveActorNameSafe(actorA, *worldSnap, *spatialSnap);
        const std::string nameB = MARAS::ResolveActorNameSafe(actorB, *worldSnap, *spatialSnap);

        MemoryEvent ev;
        ev.eventCategory = "relationship_change";
        ev.eventType = isOpen ? "open_relationship" : "close_relationship";
        ev.location = ResolveBestLocation({ actorA, actorB });

        if (isOpen) {
            ev.eventHeadline = std::format("{} and {} agreed to open their relationship, allowing outside lovers.", nameA, nameB);
            ev.participants.push_back(MakeParticipant(
                actorA, "open_partner",
                std::format("You and {} agreed to open your relationship to outside partners.", nameB), true));
            ev.participants.push_back(MakeParticipant(
                actorB, "open_partner",
                std::format("You and {} agreed to open your relationship to outside partners.", nameA), true));
        } else {
            ev.eventHeadline = std::format("{} and {} agreed to close their relationship back to strict exclusivity.", nameA, nameB);
            ev.participants.push_back(MakeParticipant(
                actorA, "exclusive_partner",
                std::format("You and {} closed your relationship, recommitting to exclusivity.", nameB), true));
            ev.participants.push_back(MakeParticipant(
                actorB, "exclusive_partner",
                std::format("You and {} closed your relationship, recommitting to exclusivity.", nameA), true));
        }

        RecordEvent(std::move(ev));
    }

    // =========================================================================
    // Category 2: Infidelity Discovery, Confession, Exposure & Resolution (3 Participants)
    // =========================================================================

    void SkyrimNetMemoryService::RecordInfidelityEvent(
        std::uint32_t cheaterID,
        std::uint32_t victimID,
        std::uint32_t affairPartnerID,
        const std::string& eventSubType,
        bool isWalkIn)
    {
        if (IsSuppressed() || !IsSkyrimNetAvailable()) return;
        if (cheaterID == 0 || victimID == 0) return;

        const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
        const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
        const std::string cheaterName = MARAS::ResolveActorNameSafe(cheaterID, *worldSnap, *spatialSnap);
        const std::string victimName = MARAS::ResolveActorNameSafe(victimID, *worldSnap, *spatialSnap);
        const std::string affairName = affairPartnerID != 0
            ? MARAS::ResolveActorNameSafe(affairPartnerID, *worldSnap, *spatialSnap)
            : "a secret lover";

        MemoryEvent ev;
        ev.eventCategory = "infidelity";
        ev.eventType = eventSubType;
        ev.location = ResolveBestLocation({ victimID, cheaterID, affairPartnerID });

        if (eventSubType == "caught") {
            ev.eventHeadline = std::format("{} {} {} being intimate with {}.",
                                           victimName,
                                           isWalkIn ? "walked in on and caught" : "caught",
                                           cheaterName,
                                           affairName);
            ev.participants.push_back(MakeParticipant(
                cheaterID, "cheater_caught",
                std::format("Your partner {} caught you in an intimate encounter with {}.", victimName, affairName), true));
            ev.participants.push_back(MakeParticipant(
                victimID, "betrayed_partner",
                std::format("You caught your partner {} cheating on you with {}.", cheaterName, affairName), true));
            if (affairPartnerID != 0) {
                ev.participants.push_back(MakeParticipant(
                    affairPartnerID, "affair_partner_caught",
                    std::format("{}'s partner {} caught the two of you together in the act.", cheaterName, victimName), true));
            }
        } else if (eventSubType == "caught_rendezvous") {
            ev.eventHeadline = std::format("{} caught {} in a secret rendezvous with {}.",
                                           victimName, cheaterName, affairName);
            ev.participants.push_back(MakeParticipant(
                cheaterID, "cheater_caught",
                std::format("Your partner {} walked up and caught you in a secret rendezvous with {}, exposing your affair.",
                            victimName, affairName), true));
            ev.participants.push_back(MakeParticipant(
                victimID, "betrayed_partner",
                std::format("You caught your partner {} in a secret rendezvous with {}, discovering their affair.",
                            cheaterName, affairName), true));
            if (affairPartnerID != 0) {
                ev.participants.push_back(MakeParticipant(
                    affairPartnerID, "affair_partner_caught",
                    std::format("{}'s partner {} walked up and caught the two of you together in a secret rendezvous.",
                                cheaterName, victimName), true));
            }
        } else if (eventSubType == "confessed") {
            ev.eventHeadline = std::format("{} confessed their secret affair with {} to their partner {}.",
                                           cheaterName, affairName, victimName);
            ev.participants.push_back(MakeParticipant(
                cheaterID, "confessing_cheater",
                std::format("You confessed your secret affair with {} to your partner {}.", affairName, victimName), true));
            ev.participants.push_back(MakeParticipant(
                victimID, "betrayed_partner",
                std::format("Your partner {} confessed to you that they have been having a secret affair with {}.", cheaterName, affairName), true));
            if (affairPartnerID != 0) {
                ev.participants.push_back(MakeParticipant(
                    affairPartnerID, "affair_partner",
                    std::format("{} confessed your secret affair to their partner {}, bringing it into the open.", cheaterName, victimName), true));
            }
        } else if (eventSubType == "exposed") {
            ev.eventHeadline = std::format("{} exposed their secret affair with {} directly to {}'s partner {}.",
                                           affairName, cheaterName, cheaterName, victimName);
            ev.participants.push_back(MakeParticipant(
                cheaterID, "exposed_cheater",
                std::format("Your affair partner {} exposed your secret infidelity to your partner {}.", affairName, victimName), true));
            ev.participants.push_back(MakeParticipant(
                victimID, "betrayed_partner",
                std::format("{} revealed to you that your partner {} has been cheating on you with them.", affairName, cheaterName), true));
            if (affairPartnerID != 0) {
                ev.participants.push_back(MakeParticipant(
                    affairPartnerID, "affair_exposer",
                    std::format("You exposed your secret affair with {} directly to their partner {}.", cheaterName, victimName), true));
            }
        } else if (eventSubType == "confronted") {
            ev.eventHeadline = std::format("{} confronted {} over the affair with {}, demanding they end the affair while staying together.",
                                           victimName, cheaterName, affairName);
            ev.participants.push_back(MakeParticipant(
                cheaterID, "confronted_cheater",
                std::format("{} confronted you over your affair with {}; you ended things with {} to stay with {}.",
                            victimName, affairName, affairName, victimName), true));
            ev.participants.push_back(MakeParticipant(
                victimID, "confronting_partner",
                std::format("You confronted {} over their affair with {} and forced them to break off the affair.",
                            cheaterName, affairName), true));
            if (affairPartnerID != 0) {
                ev.participants.push_back(MakeParticipant(
                    affairPartnerID, "discarded_affair_partner",
                    std::format("After {} confronted {}, {} broke off their affair with you to stay with {}.",
                                victimName, cheaterName, cheaterName, victimName), true));
            }
        } else if (eventSubType == "allowed") {
            ev.eventHeadline = std::format("{} forgave {}'s affair with {} and agreed to open their relationship.",
                                           victimName, cheaterName, affairName);
            ev.participants.push_back(MakeParticipant(
                cheaterID, "forgiven_cheater",
                std::format("{} accepted your involvement with {} and agreed to an open relationship.", victimName, affairName), true));
            ev.participants.push_back(MakeParticipant(
                victimID, "forgiving_partner",
                std::format("You chose to forgive {}'s affair with {} and opened your relationship.", cheaterName, affairName), true));
            if (affairPartnerID != 0) {
                ev.participants.push_back(MakeParticipant(
                    affairPartnerID, "accepted_lover",
                    std::format("{}'s partner {} accepted your affair with {} and opened their relationship.",
                                cheaterName, victimName, cheaterName), true));
            }
        } else if (eventSubType == "breakup") {
            ev.eventHeadline = std::format("{} ended their relationship with {} over {}'s affair with {}.",
                                           victimName, cheaterName, cheaterName, affairName);
            ev.participants.push_back(MakeParticipant(
                cheaterID, "dumped_cheater",
                std::format("{} broke up with / divorced you over your affair with {}.", victimName, affairName), true));
            ev.participants.push_back(MakeParticipant(
                victimID, "betrayed_partner_leaving",
                std::format("Refusing to tolerate {}'s betrayal with {}, you ended your relationship with {}.",
                            cheaterName, affairName, cheaterName), true));
            if (affairPartnerID != 0) {
                ev.participants.push_back(MakeParticipant(
                    affairPartnerID, "affair_partner",
                    std::format("Your affair with {} led {} to break up with / divorce {}.",
                                cheaterName, victimName, cheaterName), true));
            }
        } else {
            return;
        }

        RecordEvent(std::move(ev));
    }

    // =========================================================================
    // Category 3: Paternity & Pregnancy Secret Reveals (1, 2, or 3 Participants)
    // =========================================================================

    void SkyrimNetMemoryService::RecordPregnancyDiscovered(
        std::uint32_t motherID,
        std::uint32_t partnerID,
        std::uint32_t fallbackBioID,
        const std::string& fallbackBioName,
        std::int32_t childCount)
    {
        if (IsSuppressed() || !IsSkyrimNetAvailable() || motherID == 0) return;

        const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
        const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
        const auto omniscientView = MARAS::Projection::PerspectiveView::ForDashboard(
            worldSnap, spatialSnap, /*revealSecretsOverride=*/true, &MARAS::GetEngineWerewolfStateProvider());

        if (partnerID == 0) {
            partnerID = worldSnap->relationships->GetPrimaryPartner(MARAS::State::ActorId{ motherID }).raw();
        }

        const std::string motherName = MARAS::ResolveActorNameSafe(motherID, *worldSnap, *spatialSnap);
        const std::string partnerName = partnerID != 0 ? MARAS::ResolveActorNameSafe(partnerID, *worldSnap, *spatialSnap) : "";

        std::vector<MARAS::Projection::PerceivedChildLineage> unbornEntries;
        for (const auto& child : omniscientView.GetVisibleChildren()) {
            if (child.stage == MARAS::State::ChildStage::Unborn && child.bioMother.raw() == motherID) {
                unbornEntries.push_back(child);
            }
        }
        if (static_cast<std::int32_t>(unbornEntries.size()) > childCount) {
            childCount = static_cast<std::int32_t>(unbornEntries.size());
        }
        if (childCount < 1) childCount = 1;
        const std::string countDesc = (childCount > 1) ? std::format("{} children", childCount) : "a child";

        bool hasNonPartnerFetus = false;
        bool hasSecretPregnancyForPartner = false;
        std::uint32_t primaryBioFatherID = (fallbackBioID != MARAS::kUnknownFatherFormID) ? fallbackBioID : 0;
        std::string bioFatherNames;

        for (const auto& childEntry : unbornEntries) {
            const std::uint32_t bID = childEntry.perceivedBioFather.raw();
            if (primaryBioFatherID == 0 && bID != 0 && bID != MARAS::kUnknownFatherFormID) {
                primaryBioFatherID = bID;
            }

            std::string fName = (bID != 0 && bID != MARAS::kUnknownFatherFormID)
                ? MARAS::ResolveActorNameSafe(bID, *worldSnap, *spatialSnap)
                : (!childEntry.perceivedBioFatherFallbackName.empty()
                       ? childEntry.perceivedBioFatherFallbackName
                       : fallbackBioName);
            if (fName.empty()) fName = "an unknown father";

            const bool isPartnerFetus = (bID != 0 && partnerID != 0 && bID == partnerID) ||
                                        (!partnerName.empty() && fName == partnerName);
            if (!isPartnerFetus) {
                hasNonPartnerFetus = true;
                if (bioFatherNames.find(fName) == std::string::npos) {
                    if (!bioFatherNames.empty()) bioFatherNames += " and ";
                    bioFatherNames += fName;
                }
            }
            if ((childEntry.paternitySecret &&
                 (childEntry.paternitySecret->isPregnancySecretForPartner ||
                  childEntry.paternitySecret->isSecretForPartner)) ||
                (partnerID != 0 && !isPartnerFetus)) {
                hasSecretPregnancyForPartner = true;
            }
        }

        if (unbornEntries.empty()) {
            std::string fName = (primaryBioFatherID != 0)
                ? MARAS::ResolveActorNameSafe(primaryBioFatherID, *worldSnap, *spatialSnap)
                : fallbackBioName;
            if (fName.empty()) fName = !partnerName.empty() ? partnerName : "an unknown father";
            const bool isPartnerFetus = (primaryBioFatherID != 0 && partnerID != 0 && primaryBioFatherID == partnerID) ||
                                        (!partnerName.empty() && fName == partnerName);
            if (!isPartnerFetus) {
                hasNonPartnerFetus = true;
                bioFatherNames = fName;
                if (partnerID != 0) hasSecretPregnancyForPartner = true;
            }
        }

        MemoryEvent ev;
        ev.eventCategory = "pregnancy_discovered";
        ev.location = ResolveBestLocation({ motherID, partnerID });

        // Case 1: Normal Pregnancy with Partner (partner is the biological father, no secret)
        if (partnerID != 0 && !hasNonPartnerFetus && !hasSecretPregnancyForPartner) {
            ev.eventType = "pregnancy_with_partner";
            ev.eventHeadline = std::format("{} discovered she is expecting {} with her partner {}.",
                                           motherName, countDesc, partnerName);
            ev.participants.push_back(MakeParticipant(
                motherID,
                "expectant_mother",
                std::format("You discovered that you are pregnant and expecting {} with your partner {}.",
                            countDesc, partnerName),
                true));
            ev.participants.push_back(MakeParticipant(
                partnerID,
                "expectant_father",
                std::format("You and your partner {} learned the joyful news that she is pregnant and expecting {} with you.",
                            motherName, countDesc),
                true));
            RecordEvent(std::move(ev));
            return;
        }

        // Case 2: Mother has a Partner, but Pregnancy is Fathered by Someone Else (Secret at Discovery)
        if (partnerID != 0 && hasNonPartnerFetus) {
            ev.eventType = "secret_pregnancy_discovered_by_mother";
            ev.eventHeadline = std::format("{} discovered that she is pregnant ({} fathered by {}), while in a relationship with {} (neither {} nor {} knows she is pregnant yet).",
                                           motherName, countDesc, bioFatherNames, partnerName, partnerName, bioFatherNames);
            ev.participants.push_back(MakeParticipant(
                motherID,
                "mother_discovering_secret_pregnancy",
                std::format("You discovered that you are pregnant with {} fathered by {} while in a relationship with {}. Neither {} nor {} knows you are pregnant yet unless you choose to tell them.",
                            countDesc, bioFatherNames, partnerName, partnerName, bioFatherNames),
                true));
            RecordEvent(std::move(ev));
            return;
        }

        // Case 3: Unpartnered Mother Discovers Pregnancy
        ev.eventType = "single_mother_pregnancy_discovered";
        std::string fatherDesc = !bioFatherNames.empty() ? bioFatherNames : "an unknown father";
        ev.eventHeadline = std::format("{} discovered that she is pregnant and expecting {} (fathered by {}).",
                                       motherName, countDesc, fatherDesc);
        ev.participants.push_back(MakeParticipant(
            motherID,
            "expectant_mother",
            std::format("You discovered that you are pregnant and expecting {}, knowing that {} is the biological father.",
                        countDesc, fatherDesc),
            true));
        RecordEvent(std::move(ev));
    }

    void SkyrimNetMemoryService::RecordPaternityReveal(
        std::uint32_t childID,
        const std::string& outcome,
        const std::string& partnerReaction,
        bool wasPregnancySecretForPartner)
    {
        if (IsSuppressed() || !IsSkyrimNetAvailable() || childID == 0) return;

        const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
        const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
        const auto omniscientView = MARAS::Projection::PerspectiveView::ForDashboard(
            worldSnap, spatialSnap, /*revealSecretsOverride=*/true, &MARAS::GetEngineWerewolfStateProvider());
        const auto childOpt = omniscientView.GetPerceivedChild(MARAS::State::ChildId{ childID });
        if (!childOpt.has_value()) return;

        const auto& entry = *childOpt;
        const std::uint32_t motherID = entry.bioMother.raw();
        const std::uint32_t presumedID = entry.motherPartner.raw();
        const std::uint32_t bioFatherID = entry.perceivedBioFather.raw();
        if (motherID == 0) return;

        const auto* secPtr = entry.paternitySecret ? &(*entry.paternitySecret) : nullptr;
        const bool secretForPartner = secPtr ? secPtr->isSecretForPartner : false;
        const bool pregSecretForPartner = secPtr ? secPtr->isPregnancySecretForPartner : false;
        const std::string fallbackBio = (secPtr && !secPtr->trueBioFatherFallbackName.empty())
            ? secPtr->trueBioFatherFallbackName
            : entry.perceivedBioFatherFallbackName;

        const std::string motherName = MARAS::ResolveActorNameSafe(motherID, *worldSnap, *spatialSnap);
        const std::string presumedName = presumedID != 0
            ? MARAS::ResolveActorNameSafe(presumedID, *worldSnap, *spatialSnap)
            : "her partner";
        const std::string bioName = (bioFatherID != 0 && bioFatherID != MARAS::kUnknownFatherFormID)
            ? MARAS::ResolveActorNameSafe(bioFatherID, *worldSnap, *spatialSnap)
            : (!fallbackBio.empty() ? fallbackBio : "another man");
        const bool isUnborn = (entry.stage == MARAS::State::ChildStage::Unborn);
        const bool hasGivenName = !isUnborn && !entry.name.empty() &&
                                  !MARAS::Foundation::StringUtils::CaseInsensitiveEquals(entry.name, "Newborn");
        const std::string childDesc = isUnborn ? "unborn child" : (hasGivenName ? entry.name : "child");
        const bool unannouncedPregForPartner = isUnborn && wasPregnancySecretForPartner;

        // Sub-case A: Pregnancy shared / visibly noticed by presumed father while true paternity remains secret
        if (outcome == "mother_shared_pregnancy_presumed" || outcome == "pregnancy_visible_presumed") {
            if (presumedID == 0) return;
            const bool byBelly = (outcome == "pregnancy_visible_presumed");

            if (secretForPartner) {
                MemoryEvent ev;
                ev.eventCategory = "paternity_reveal";
                ev.eventType = outcome;
                ev.location = ResolveBestLocation({ motherID, presumedID });
                ev.eventHeadline = byBelly
                    ? std::format("{} noticed {}'s growing pregnant belly and believes the baby is his, while {} keeps secret that {} is the biological father.",
                                  presumedName, motherName, motherName, bioName)
                    : std::format("{} shared news of her pregnancy with {}, letting him believe the baby is his while keeping secret that {} is the biological father.",
                                  motherName, presumedName, bioName);

                ev.participants.push_back(MakeParticipant(
                    motherID,
                    "mother_hiding_paternity",
                    byBelly
                        ? std::format("{} noticed your growing pregnant belly and happily believes the baby is his, while you keep secret that {} is the true biological father.",
                                      presumedName, bioName)
                        : std::format("You shared news of your pregnancy with {} and let him believe the baby is his, while keeping secret that {} is the true biological father.",
                                      presumedName, bioName),
                    true));

                std::unordered_set<std::uint32_t> hiddenFromPresumed;
                if (bioFatherID != 0 && bioFatherID != MARAS::kUnknownFatherFormID) {
                    hiddenFromPresumed.insert(bioFatherID);
                }

                ev.participants.push_back(MakeParticipant(
                    presumedID,
                    "expectant_father_unaware_of_secret",
                    byBelly
                        ? std::format("You noticed your partner {}'s growing pregnant belly and happily believe the baby is yours.", motherName)
                        : std::format("Your partner {} shared the joyful news that she is pregnant, and you happily believe the baby is yours.", motherName),
                    true,
                    std::format("{} DOES NOT KNOW that {} is the biological father or that {} had an affair. {} genuinely believes 100% that this baby is his own biological child with {}. NEVER mention {}, infidelity, deception, secrets, or doubt in {}'s memory or tags.",
                                presumedName, bioName, motherName, presumedName, motherName, bioName, presumedName),
                    std::move(hiddenFromPresumed)));

                RecordEvent(std::move(ev));
            }
            return;
        }

        // Sub-case B: Revealed / discovered ONLY for Bio Father (2 people: mother, bioFather)
        if (outcome == "mother_confessed_bio" || outcome == "bio_father_learnt") {
            if (bioFatherID == 0 || bioFatherID == MARAS::kUnknownFatherFormID) return;
            const bool confessed = (outcome == "mother_confessed_bio");
            const bool partnerUnawareOfPreg = isUnborn && secretForPartner && pregSecretForPartner;
            const std::string partnerClause = (presumedID != 0 && secretForPartner)
                                                  ? (partnerUnawareOfPreg
                                                         ? std::format(" while your partner {} does not even know you are pregnant yet", presumedName)
                                                         : std::format(" while your partner {} remains unaware of the truth", presumedName))
                                                  : "";
            const std::string bioPartnerClause = (presumedID != 0 && secretForPartner)
                                                     ? (partnerUnawareOfPreg
                                                            ? std::format(" while she is with {} (who does not even know she is pregnant yet)", presumedName)
                                                            : std::format(" while she is with {} (who does not know the truth)", presumedName))
                                                     : (presumedID != 0 ? std::format(" while she is with {}", presumedName) : "");

            MemoryEvent ev;
            ev.eventCategory = "paternity_reveal";
            ev.eventType = outcome;
            ev.location = ResolveBestLocation({ motherID, bioFatherID });
            if (isUnborn) {
                ev.eventHeadline = confessed
                    ? std::format("{} confessed to {} that she is pregnant with his child (while {} is her partner).",
                                  motherName, bioName, presumedName)
                    : std::format("{} discovered that {} is pregnant with his child (while {} is her partner).",
                                  bioName, motherName, presumedName);
                ev.participants.push_back(MakeParticipant(
                    motherID, "mother",
                    confessed
                        ? std::format("You revealed to {} that you are pregnant with his child{}.", bioName, partnerClause)
                        : std::format("{} discovered that you are pregnant with his child{}.", bioName, partnerClause),
                    true));
                ev.participants.push_back(MakeParticipant(
                    bioFatherID, "biological_father",
                    confessed
                        ? std::format("{} confessed to you that she is pregnant with your child{}.", motherName, bioPartnerClause)
                        : std::format("You discovered that {} is pregnant with your child{}.", motherName, bioPartnerClause),
                    true));
            } else {
                ev.eventHeadline = confessed
                    ? std::format("{} confessed to {} that he is the true biological father of her {} (while {} is her partner).",
                                  motherName, bioName, childDesc, presumedName)
                    : std::format("{} discovered that he is the true biological father of {}'s {} (while {} is her partner).",
                                  bioName, motherName, childDesc, presumedName);
                ev.participants.push_back(MakeParticipant(
                    motherID, "mother",
                    confessed
                        ? std::format("You revealed to {} that he is the true biological father of your {}{}.", bioName, childDesc, partnerClause)
                        : std::format("{} discovered that he is the true biological father of your {}{}.", bioName, childDesc, partnerClause),
                    true));
                ev.participants.push_back(MakeParticipant(
                    bioFatherID, "biological_father",
                    confessed
                        ? std::format("{} confessed to you that you are the true biological father of her {}{}.", motherName, childDesc, bioPartnerClause)
                        : std::format("You discovered that you are the true biological father of {}'s {}{}.", motherName, childDesc, bioPartnerClause),
                    true));
            }
            RecordEvent(std::move(ev));
            return;
        }

        // Sub-case C: Revealed / discovered for Presumed Father (2 people: mother, presumedFather)
        if (outcome == "mother_confessed_presumed" || outcome == "presumed_father_learnt") {
            if (presumedID == 0) return;
            const bool confessed = (outcome == "mother_confessed_presumed");
            const std::string reactionDesc = (partnerReaction == "divorce")
                                                 ? std::format(" and {} decided to divorce {}", presumedName, motherName)
                                                 : (partnerReaction == "breakup"
                                                        ? std::format(" and {} decided to break up with {}", presumedName, motherName)
                                                        : "");

            MemoryEvent ev;
            ev.eventCategory = "paternity_reveal";
            ev.eventType = outcome;
            ev.location = ResolveBestLocation({ motherID, presumedID });
            if (unannouncedPregForPartner) {
                ev.eventHeadline = confessed
                    ? std::format("{} confessed to {} that she is pregnant with a child fathered by {}, not him{}.",
                                  motherName, presumedName, bioName, reactionDesc)
                    : std::format("{} discovered that {} is pregnant with a child fathered by {}, not him{}.",
                                  presumedName, motherName, bioName, reactionDesc);
                ev.participants.push_back(MakeParticipant(
                    motherID, "mother",
                    confessed
                        ? std::format("You confessed to {} that you are pregnant with a child fathered by {}, not him.", presumedName, bioName)
                        : std::format("{} discovered that you are pregnant with a child fathered by {}, not him.", presumedName, bioName),
                    true));
                ev.participants.push_back(MakeParticipant(
                    presumedID, "deceived_partner",
                    confessed
                        ? std::format("{} confessed to you that she is pregnant with a child fathered by {}, not you (you did not previously know she was pregnant).",
                                      motherName, bioName)
                        : std::format("You discovered that {} is pregnant with a child fathered by {}, not you (you did not previously know she was pregnant).",
                                      motherName, bioName),
                    true));
            } else {
                ev.eventHeadline = confessed
                    ? std::format("{} confessed to {} that her {} was actually fathered by {}, not him{}.",
                                  motherName, presumedName, childDesc, bioName, reactionDesc)
                    : std::format("{} discovered that {}'s {} was actually fathered by {}, not him{}.",
                                  presumedName, motherName, childDesc, bioName, reactionDesc);
                ev.participants.push_back(MakeParticipant(
                    motherID, "mother",
                    confessed
                        ? std::format("You confessed to {} that your {} was fathered by {}, not him.", presumedName, childDesc, bioName)
                        : std::format("{} discovered that your {} was fathered by {}, not him.", presumedName, childDesc, bioName),
                    true));
                ev.participants.push_back(MakeParticipant(
                    presumedID, "deceived_partner",
                    confessed
                        ? std::format("{} confessed to you that the {} you thought was yours was actually fathered by {}.",
                                      motherName, childDesc, bioName)
                        : std::format("You discovered that {}'s {} was actually fathered by {}, not you.",
                                      motherName, childDesc, bioName),
                    true));
            }
            RecordEvent(std::move(ev));
            return;
        }

        // Sub-case D: Revealed to BOTH at once (3 people: mother, presumedFather, bioFather)
        if (outcome == "mother_confessed_both" || outcome == "divorce_revealed") {
            MemoryEvent ev;
            ev.eventCategory = "paternity_reveal";
            ev.eventType = outcome;
            ev.location = ResolveBestLocation({ motherID, presumedID, bioFatherID });
            if (unannouncedPregForPartner && outcome == "mother_confessed_both") {
                ev.eventHeadline = std::format("{} revealed to both her partner {} and {} that she is pregnant with {}'s child.",
                                               motherName, presumedName, bioName, bioName);
                ev.participants.push_back(MakeParticipant(
                    motherID, "mother",
                    std::format("You revealed to both your partner {} and {} that you are pregnant with {}'s child.",
                                presumedName, bioName, bioName),
                    true));
                if (presumedID != 0) {
                    ev.participants.push_back(MakeParticipant(
                        presumedID, "deceived_partner",
                        std::format("You learned that {} is pregnant and that the baby was fathered by {}, not you (you did not previously know she was pregnant).",
                                    motherName, bioName),
                        true));
                }
                if (bioFatherID != 0 && bioFatherID != MARAS::kUnknownFatherFormID) {
                    ev.participants.push_back(MakeParticipant(
                        bioFatherID, "biological_father",
                        std::format("You learned that {} is pregnant with your biological child, and her partner {} now knows as well.",
                                    motherName, presumedName),
                        true));
                }
            } else {
                ev.eventHeadline = std::format("The paternity secret of {}'s {} came out to both {} (her partner) and {} (the biological father).",
                                               motherName, childDesc, presumedName, bioName);
                ev.participants.push_back(MakeParticipant(
                    motherID, "mother",
                    std::format("The truth that {} is the biological father of your {} (rather than {}) came out to both men.",
                                bioName, childDesc, presumedName),
                    true));
                if (presumedID != 0) {
                    ev.participants.push_back(MakeParticipant(
                        presumedID, "deceived_partner",
                        std::format("You learned that {}'s {} was actually fathered by {}, not you.",
                                    motherName, childDesc, bioName),
                        true));
                }
                if (bioFatherID != 0 && bioFatherID != MARAS::kUnknownFatherFormID) {
                    ev.participants.push_back(MakeParticipant(
                        bioFatherID, "biological_father",
                        std::format("You learned that you are the true biological father of {}'s {}, and her partner {} now knows as well.",
                                    motherName, childDesc, presumedName),
                        true));
                }
            }
            RecordEvent(std::move(ev));
        }
    }

    // =========================================================================
    // Category 4: Child Birth (1 to 3 Adult Participants — Never the Newborn)
    // =========================================================================

    void SkyrimNetMemoryService::RecordChildBirth(std::uint32_t motherID, const std::vector<std::uint32_t>& childIDs) {
        if (IsSuppressed() || !IsSkyrimNetAvailable() || motherID == 0) return;

        const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
        const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
        const auto omniscientView = MARAS::Projection::PerspectiveView::ForDashboard(
            worldSnap, spatialSnap, /*revealSecretsOverride=*/true, &MARAS::GetEngineWerewolfStateProvider());

        std::vector<std::uint32_t> targetChildIDs = childIDs;
        if (targetChildIDs.empty()) {
            const MARAS::State::ActorId motherActorId{ motherID };
            for (const auto& entry : omniscientView.GetVisibleChildren()) {
                if (entry.stage == MARAS::State::ChildStage::Infant &&
                    (entry.bioMother == motherActorId || entry.guardians.HasGuardian(motherActorId))) {
                    targetChildIDs.push_back(entry.childId.raw());
                }
            }
        }
        if (targetChildIDs.empty()) return;

        const std::string motherName = MARAS::ResolveActorNameSafe(motherID, *worldSnap, *spatialSnap);

        struct FatherBirthBucket {
            std::uint32_t bioFatherID = 0;
            std::uint32_t presumedFatherID = 0;
            bool isSecretForPartner = false;
            bool isSecretForBioFather = false;
            std::vector<std::string> childDescriptions;
        };

        std::vector<FatherBirthBucket> buckets;
        for (std::uint32_t cID : targetChildIDs) {
            const auto cOpt = omniscientView.GetPerceivedChild(MARAS::State::ChildId{ cID });
            if (!cOpt.has_value()) continue;

            const std::uint32_t bID = cOpt->perceivedBioFather.raw();
            const std::uint32_t pID = !cOpt->presumedFather.IsNull()
                ? cOpt->presumedFather.raw()
                : cOpt->motherPartner.raw();
            const bool secPartner = cOpt->paternitySecret && cOpt->paternitySecret->isSecretForPartner;
            const bool secBio = cOpt->paternitySecret && cOpt->paternitySecret->isSecretForBioFather;

            const std::string rel = (cOpt->gender == 0) ? "son" : (cOpt->gender == 1 ? "daughter" : "child");
            const bool hasGivenName = !cOpt->name.empty() &&
                                      !MARAS::Foundation::StringUtils::CaseInsensitiveEquals(cOpt->name, "Newborn");
            std::string desc = hasGivenName ? std::format("{} ({})", cOpt->name, rel) : rel;

            auto it = std::find_if(buckets.begin(), buckets.end(), [&](const FatherBirthBucket& b) {
                return b.bioFatherID == bID && b.presumedFatherID == pID &&
                       b.isSecretForPartner == secPartner && b.isSecretForBioFather == secBio;
            });
            if (it != buckets.end()) {
                it->childDescriptions.push_back(std::move(desc));
            } else {
                FatherBirthBucket fb;
                fb.bioFatherID = bID;
                fb.presumedFatherID = pID;
                fb.isSecretForPartner = secPartner;
                fb.isSecretForBioFather = secBio;
                fb.childDescriptions.push_back(std::move(desc));
                buckets.push_back(std::move(fb));
            }
        }

        for (const auto& b : buckets) {
            std::string childrenList;
            for (std::size_t i = 0; i < b.childDescriptions.size(); ++i) {
                if (i > 0) childrenList += (i + 1 == b.childDescriptions.size()) ? " and " : ", ";
                childrenList += b.childDescriptions[i];
            }

            const std::uint32_t bioID = (b.bioFatherID != MARAS::kUnknownFatherFormID) ? b.bioFatherID : 0;
            const std::uint32_t presID = b.presumedFatherID;
            const std::string bioName = bioID != 0
                ? MARAS::ResolveActorNameSafe(bioID, *worldSnap, *spatialSnap)
                : "an unknown father";
            const std::string presName = presID != 0
                ? MARAS::ResolveActorNameSafe(presID, *worldSnap, *spatialSnap)
                : "";

            const bool sameOrNoPresumed = (presID == 0 || presID == bioID || presID == motherID);

            // Case 1: No paternity discrepancy (Mother + BioFather if known)
            if (sameOrNoPresumed) {
                MemoryEvent ev;
                ev.eventCategory = "child_birth";
                ev.eventType = "child_born";
                ev.location = ResolveBestLocation({ motherID, bioID });
                ev.eventHeadline = std::format("{} gave birth to {}, fathered by {}.", motherName, childrenList, bioName);
                ev.participants.push_back(MakeParticipant(
                    motherID, "mother",
                    std::format("You gave birth to your newborn {} with {}.", childrenList, bioName), true));
                if (bioID != 0 && !b.isSecretForBioFather) {
                    ev.participants.push_back(MakeParticipant(
                        bioID, "biological_father",
                        std::format("{} gave birth to your biological {}.", motherName, childrenList), true));
                }
                RecordEvent(std::move(ev));
                continue;
            }

            // Cases 2 & 3: Presumed Father is DUPED (isSecretForPartner == true)
            if (b.isSecretForPartner) {
                MemoryEvent ev;
                ev.eventCategory = "child_birth";
                ev.eventType = "child_born_secret";
                ev.location = ResolveBestLocation({ motherID, presID, bioID });
                ev.eventHeadline = b.isSecretForBioFather
                    ? std::format("{} gave birth to {} (fathered by {}), letting {} believe the baby is his while keeping the secret from both {} and {}.",
                                  motherName, childrenList, bioName, presName, presName, bioName)
                    : std::format("{} gave birth to {} (fathered by {}, who knows the truth), while letting her partner {} believe the baby is his.",
                                  motherName, childrenList, bioName, presName);

                ev.participants.push_back(MakeParticipant(
                    motherID, "mother_with_secret",
                    b.isSecretForBioFather
                        ? std::format("You gave birth to {} fathered by {}, letting {} believe the newborn is his while neither {} nor {} knows the truth.",
                                      childrenList, bioName, presName, presName, bioName)
                        : std::format("You gave birth to {} fathered by {} (who knows the child is his), while letting your partner {} believe the baby is his.",
                                      childrenList, bioName, presName),
                    true));

                std::unordered_set<std::uint32_t> hiddenFromPresumed;
                if (bioID != 0) {
                    hiddenFromPresumed.insert(bioID);
                }

                ev.participants.push_back(MakeParticipant(
                    presID,
                    "proud_father_unaware_of_secret",
                    std::format("Your partner {} gave birth to your newborn {}, and you happily believe you are the biological father.",
                                motherName, childrenList),
                    true,
                    std::format("{} DOES NOT KNOW that {} is the biological father or that {} had an affair. {} genuinely believes 100% that the newborn {} is his own biological child with {}. NEVER mention {}, infidelity, deception, secrets, or doubt in {}'s memory or tags.",
                                presName, bioName, motherName, presName, childrenList, motherName, bioName, presName),
                    std::move(hiddenFromPresumed)));

                if (bioID != 0 && !b.isSecretForBioFather) {
                    ev.participants.push_back(MakeParticipant(
                        bioID, "secret_biological_father",
                        std::format("{} gave birth to your biological {}, though her partner {} still believes the newborn is his.",
                                    motherName, childrenList, presName),
                        true));
                }
                RecordEvent(std::move(ev));
                continue;
            }

            // Cases 4 & 5: Presumed Father KNOWS the child is not biologically his (!isSecretForPartner && presID != bioID)
            MemoryEvent awareEv;
            awareEv.eventCategory = "child_birth";
            awareEv.eventType = "child_born_non_bio_partner_aware";
            awareEv.location = ResolveBestLocation({ motherID, presID, bioID });
            awareEv.eventHeadline = std::format("{} gave birth to {} (biologically fathered by {}); her partner {} is aware the child is not biologically his and has stayed with {}.",
                                                motherName, childrenList, bioName, presName, motherName);
            awareEv.participants.push_back(MakeParticipant(
                motherID, "mother",
                std::format("You gave birth to {} (biologically fathered by {}), with your partner {} knowingly staying by your side despite knowing the child is not biologically his.",
                            childrenList, bioName, presName),
                true));
            awareEv.participants.push_back(MakeParticipant(
                presID, "knowingly_accepting_partner",
                std::format("Your partner {} gave birth to {}; you know the child was biologically fathered by {} (not you), yet you have chosen to stay with {} and accept the child.",
                            motherName, childrenList, bioName, motherName),
                true));
            if (bioID != 0 && !b.isSecretForBioFather) {
                awareEv.participants.push_back(MakeParticipant(
                    bioID, "biological_father",
                    std::format("{} gave birth to your biological {}, and both you and her partner {} know the truth of the child's parentage.",
                                motherName, childrenList, presName),
                    true));
            }
            RecordEvent(std::move(awareEv));
        }
    }

    // =========================================================================
    // Category 5: Child Adoption, Inheritance & Custody Changes
    // =========================================================================

    void SkyrimNetMemoryService::RecordChildCustodyEvent(
        const std::string& eventType,
        std::uint32_t childID,
        std::uint32_t guardianAID,
        std::uint32_t guardianBID,
        std::uint32_t otherID,
        const std::string& reason)
    {
        if (IsSuppressed() || !IsSkyrimNetAvailable() || childID == 0) return;

        const auto worldSnap = MARAS::State::WorldStore::GetSingleton().Snapshot();
        const auto spatialSnap = MARAS::State::SpatialSnapshotStore::GetSingleton().Snapshot();
        const auto omniscientView = MARAS::Projection::PerspectiveView::ForDashboard(
            worldSnap, spatialSnap, /*revealSecretsOverride=*/true, &MARAS::GetEngineWerewolfStateProvider());
        const auto childOpt = omniscientView.GetPerceivedChild(MARAS::State::ChildId{ childID });
        if (childOpt && childOpt->stage == MARAS::State::ChildStage::Unborn) return;
        std::string childName = (childOpt && !childOpt->name.empty() &&
                                 !MARAS::Foundation::StringUtils::CaseInsensitiveEquals(childOpt->name, "Newborn"))
                                    ? childOpt->name
                                    : MARAS::ResolveActorNameSafe(childID, *worldSnap, *spatialSnap);
        if (childName.empty() || MARAS::Foundation::StringUtils::CaseInsensitiveEquals(childName, "Newborn")) {
            childName = "the child";
        }

        // Placed Stage 2-4 children (!IsSyntheticChildID && stage >= Child) generate their own child memories
        const bool childCanGenerate = (!MARAS::IsSyntheticChildID(childID)) &&
                                      (!childOpt.has_value() ||
                                       (childOpt->stage != MARAS::State::ChildStage::Unborn &&
                                        childOpt->stage != MARAS::State::ChildStage::Infant)) &&
                                      CanActorGenerateMemory(childID);

        const std::string nameGA = guardianAID != 0 ? MARAS::ResolveActorNameSafe(guardianAID, *worldSnap, *spatialSnap) : "";
        const std::string nameGB = guardianBID != 0 ? MARAS::ResolveActorNameSafe(guardianBID, *worldSnap, *spatialSnap) : "";
        const std::string nameOther = otherID != 0 ? MARAS::ResolveActorNameSafe(otherID, *worldSnap, *spatialSnap) : "";

        MemoryEvent ev;
        ev.eventCategory = "child_custody";
        ev.eventType = eventType + (reason.empty() ? "" : ("_" + reason));
        ev.location = ResolveBestLocation({ childID, guardianAID, guardianBID, otherID });

        if (eventType == "adopted") {
            std::string guardiansStr = (!nameGA.empty() && !nameGB.empty())
                                           ? std::format("{} and {}", nameGA, nameGB)
                                           : (!nameGA.empty() ? nameGA : nameGB);
            ev.eventHeadline = std::format("{} was officially adopted into the family by {}.", childName, guardiansStr);

            ev.participants.push_back(MakeParticipant(
                childID, "adopted_child",
                std::format("You were adopted into a new home and family by {}.", guardiansStr),
                childCanGenerate));
            if (guardianAID != 0) {
                ev.participants.push_back(MakeParticipant(
                    guardianAID, "adoptive_guardian",
                    !nameGB.empty()
                        ? std::format("You and {} adopted {} into your family.", nameGB, childName)
                        : std::format("You adopted {} into your family.", childName),
                    true));
            }
            if (guardianBID != 0 && guardianBID != guardianAID) {
                ev.participants.push_back(MakeParticipant(
                    guardianBID, "adoptive_guardian",
                    !nameGA.empty()
                        ? std::format("You and {} adopted {} into your family.", nameGA, childName)
                        : std::format("You adopted {} into your family.", childName),
                    true));
            }
        } else if (eventType == "inherited") {
            std::string deceasedName = !nameOther.empty() ? nameOther : "their parent";
            if (guardianAID != 0 && guardianBID != 0) {
                // Polygamous spouse death: guardianAID is the inheriting surviving spouse, guardianBID is continuing parent (Player)
                ev.eventHeadline = std::format("Following {}'s death, {} came under the care and guardianship of {} and {}.",
                                               deceasedName, childName, nameGA, nameGB);
                ev.participants.push_back(MakeParticipant(
                    childID, "bereaved_child",
                    std::format("After losing {}, you moved into the care of {} and {}.", deceasedName, nameGA, nameGB),
                    childCanGenerate));
                ev.participants.push_back(MakeParticipant(
                    guardianAID, "inheriting_guardian",
                    std::format("Following {}'s death, you stepped in alongside {} to take guardianship of {}.",
                                deceasedName, nameGB, childName),
                    true));
                ev.participants.push_back(MakeParticipant(
                    guardianBID, "surviving_guardian",
                    std::format("Following {}'s death, you and {} now care for {} together.",
                                deceasedName, nameGA, childName),
                    true));
            } else if (guardianAID != 0) {
                ev.eventHeadline = std::format("Following {}'s death, {} remained in the sole guardianship of {}.",
                                               deceasedName, childName, nameGA);
                ev.participants.push_back(MakeParticipant(
                    childID, "bereaved_child",
                    std::format("After {} died, {} became your sole remaining guardian.", deceasedName, nameGA),
                    childCanGenerate));
                ev.participants.push_back(MakeParticipant(
                    guardianAID, "sole_surviving_guardian",
                    std::format("Following {}'s death, you became the sole surviving guardian caring for {}.",
                                deceasedName, childName),
                    true));
            } else {
                ev.eventHeadline = std::format("Following {}'s death, {} was left without any surviving guardian.",
                                               deceasedName, childName);
                ev.participants.push_back(MakeParticipant(
                    childID, "orphaned_child",
                    std::format("With {}'s death, you were left without a surviving parent or guardian.", deceasedName),
                    childCanGenerate));
            }
            if (otherID != 0) {
                ev.participants.push_back(MakeParticipant(otherID, "deceased_parent", "", /*allowGenerateMemory=*/false));
            }
        } else if (eventType == "guardians_changed" || eventType == "custody_divorce") {
            if (reason == "marriage" && guardianAID != 0 && guardianBID != 0) {
                ev.eventHeadline = std::format("Through marriage, {} and {} now share joint guardianship of {}{}.",
                                               nameGA, nameGB, childName,
                                               !nameOther.empty() ? std::format(" (replacing former guardian {})", nameOther) : "");
                ev.participants.push_back(MakeParticipant(
                    childID, "child_gaining_step_guardian",
                    std::format("{} and {} are now married and raising you together as your guardians.", nameGA, nameGB),
                    childCanGenerate));
                ev.participants.push_back(MakeParticipant(
                    guardianAID, "married_guardian",
                    std::format("Through your marriage with {}, the two of you now share guardianship of {}.", nameGB, childName),
                    true));
                ev.participants.push_back(MakeParticipant(
                    guardianBID, "new_co_guardian",
                    std::format("Through your marriage with {}, you welcomed {} under your shared guardianship.", nameGA, childName),
                    true));
                if (otherID != 0 && otherID != guardianAID && otherID != guardianBID) {
                    ev.participants.push_back(MakeParticipant(
                        otherID, "former_guardian",
                        std::format("Custody and guardianship of {} transferred to {} and {}.", childName, nameGA, nameGB),
                        true));
                }
            } else if (reason == "divorce" && guardianAID != 0) {
                ev.eventHeadline = std::format("Following the breakup/divorce, {} retained sole custody of {}, while {} lost guardianship.",
                                               nameGA, childName, !nameOther.empty() ? nameOther : "the former partner");
                ev.participants.push_back(MakeParticipant(
                    childID, "child_in_divorce",
                    std::format("After {} and {} separated, you stayed in the custody of {} while {} lost guardianship.",
                                nameGA, nameOther, nameGA, nameOther),
                    childCanGenerate));
                ev.participants.push_back(MakeParticipant(
                    guardianAID, "custodial_guardian",
                    std::format("Following your separation from {}, you kept sole custody and guardianship of {}.",
                                nameOther, childName),
                    true));
                if (otherID != 0) {
                    ev.participants.push_back(MakeParticipant(
                        otherID, "former_guardian_lost_custody",
                        std::format("Following your separation from {}, you lost custody and guardianship of {} to {}.",
                                    nameGA, childName, nameGA),
                        true));
                }
            } else {
                std::string newGuardians = (!nameGA.empty() && !nameGB.empty())
                                               ? std::format("{} and {}", nameGA, nameGB)
                                               : (!nameGA.empty() ? nameGA : nameGB);
                ev.eventHeadline = std::format("Guardianship of {} changed to {}{}.",
                                               childName,
                                               newGuardians.empty() ? "none" : newGuardians,
                                               !nameOther.empty() ? std::format(" (former guardian: {})", nameOther) : "");
                ev.participants.push_back(MakeParticipant(
                    childID, "child",
                    std::format("Your guardianship changed; you are now in the care of {}.",
                                newGuardians.empty() ? "no one" : newGuardians),
                    childCanGenerate));
                if (guardianAID != 0) {
                    ev.participants.push_back(MakeParticipant(
                        guardianAID, "guardian",
                        std::format("You are now an official guardian of {}.", childName),
                        true));
                }
                if (guardianBID != 0 && guardianBID != guardianAID) {
                    ev.participants.push_back(MakeParticipant(
                        guardianBID, "guardian",
                        std::format("You are now an official guardian of {}.", childName),
                        true));
                }
                if (otherID != 0 && otherID != guardianAID && otherID != guardianBID) {
                    ev.participants.push_back(MakeParticipant(
                        otherID, "former_guardian",
                        std::format("You are no longer a guardian of {}.", childName),
                        true));
                }
            }
        } else if (eventType == "sent_to_training") {
            const std::string destination = !reason.empty() ? reason : "an academy";
            std::string guardiansStr = (!nameGA.empty() && !nameGB.empty())
                                           ? std::format("{} and {}", nameGA, nameGB)
                                           : (!nameGA.empty() ? nameGA : nameGB);
            ev.eventHeadline = !guardiansStr.empty()
                ? std::format("{} sent {} to train at {}.", guardiansStr, childName, destination)
                : std::format("{} left home to begin training at {}.", childName, destination);

            ev.participants.push_back(MakeParticipant(
                childID, "trainee",
                !guardiansStr.empty()
                    ? std::format("{} enrolled you to train at {}.", guardiansStr, destination)
                    : std::format("You left home to begin training at {}.", destination),
                childCanGenerate));
            if (guardianAID != 0) {
                ev.participants.push_back(MakeParticipant(
                    guardianAID, "parent_guardian",
                    !nameGB.empty()
                        ? std::format("You and {} sent {} to train at {}.", nameGB, childName, destination)
                        : std::format("You sent {} to train at {}.", childName, destination),
                    true));
            }
            if (guardianBID != 0 && guardianBID != guardianAID) {
                ev.participants.push_back(MakeParticipant(
                    guardianBID, "parent_guardian",
                    !nameGA.empty()
                        ? std::format("You and {} sent {} to train at {}.", nameGA, childName, destination)
                        : std::format("You sent {} to train at {}.", childName, destination),
                    true));
            }
        } else {
            return;
        }

        RecordEvent(std::move(ev));
    }

}  // namespace MARAS::Bridge::SkyrimNet
