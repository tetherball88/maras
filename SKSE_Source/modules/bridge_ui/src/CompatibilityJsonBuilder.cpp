#include "maras/bridge_ui/CompatibilityJsonBuilder.h"

#include "maras/app/LineageUseCases.h"
#include "maras/app/NpcCompatibilityCoordinator.h"
#include "maras/domain/relationships/NpcCompatibilityRules.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/NpcCompatibilityService.h"
#include "maras/engine/QuestEventHandler.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/foundation/EnumUtils.h"
#include "maras/foundation/StringUtils.h"
#include "maras/state/WorldStore.h"

#include <algorithm>
#include <format>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace MARAS::Bridge::Ui {

    namespace {

        [[nodiscard]] std::string FormatHexFormId(RE::FormID id) {
            return std::format("0x{:08X}", id);
        }

        [[nodiscard]] nlohmann::json SerializeFlag(const Domain::Relationships::ResolvedCompatibilityFlag& flag) {
            return {
                { "effective", flag.effective },
                { "baseline", flag.baseline },
                { "source", std::string(Domain::Relationships::CompatibilityFlagSourceToString(flag.source)) },
                { "userOverride", std::string(Domain::Relationships::TriStateOverrideToString(flag.userOverride)) }
            };
        }

        [[nodiscard]] nlohmann::json SerializeNpcView(
            const Engine::NpcCompatibilityResolvedView& view,
            const State::WorldStateSnapshot& snap) {
            const RE::FormID primaryId = view.refFormID != 0 ? view.refFormID : view.baseFormID;
            const bool isRegistered = snap.actors && snap.actors->IsRegisteredAdult(State::RefId{ primaryId });
            const auto playerStatus = snap.relationships
                ? snap.relationships->GetStatus(Foundation::ActorId{ primaryId }, Foundation::ActorId::Player())
                : Foundation::RelationshipStatus::Unknown;

            return {
                { "formId", FormatHexFormId(primaryId) },
                { "baseFormId", FormatHexFormId(view.baseFormID) },
                { "canonicalFormKey", view.canonicalFormKey },
                { "name", view.displayName.empty() ? std::format("NPC {:08X}", primaryId) : view.displayName },
                { "originPlugin", view.originPlugin },
                { "voiceTypeEditorId", view.voiceTypeEditorId },
                { "voiceTypePlugin", view.voiceTypePlugin },
                { "isCustomVoice", view.isCustomVoice },
                { "hasDialogueExpansion", view.hasDialogueExpansion },
                { "dialogueExpansionPlugin", view.dialogueExpansionPlugin },
                { "dialogueExpansionLineCount", view.dialogueExpansionLineCount },
                { "patchSourceFile", view.patchSourceFile },
                { "hasExternalSpidBaseline", view.hasExternalSpidBaseline },
                { "isRegistered", isRegistered },
                { "playerStatus", static_cast<std::uint8_t>(playerStatus) },
                { "ignoreProposalHiddenByMarriage", view.effective.ignoreProposalHiddenByMarriage },
                { "flags", {
                    { "ignoreInitialDialogue", SerializeFlag(view.effective.ignoreInitialDialogue) },
                    { "ignoreProposal", SerializeFlag(view.effective.ignoreProposal) },
                    { "useNpcVoiceInMisc", SerializeFlag(view.effective.useNpcVoiceInMisc) }
                } }
            };
        }

        [[nodiscard]] nlohmann::json BuildCommandJson(
            const QuestCommand& cmd,
            RE::FormID npcId,
            bool isStageTrigger,
            bool stageDone,
            const State::WorldStateSnapshot& snap) {
            auto& idx = SpatialWorldIndex::GetSingleton();
            std::string npcName = npcId != 0 ? idx.GetName(npcId) : "";
            if (npcName.empty() && npcId != 0) {
                npcName = ActorSvc::GetName(npcId);
            }
            if (npcName.empty()) {
                npcName = cmd.npcSpecifier;
            }

            const bool isPromoteMarried =
                Foundation::StringUtils::CaseInsensitiveEquals(cmd.commandType, "promoteToStatus") &&
                Foundation::StringUtils::CaseInsensitiveEquals(cmd.argument, "married");

            bool isSynced = false;
            bool isDeceased = false;
            bool hasEverMarriedOrDivorced = false;
            if (npcId != 0 && snap.relationships) {
                const auto curStatus =
                    snap.relationships->GetStatus(Foundation::ActorId{ npcId }, Foundation::ActorId::Player());
                if (Foundation::StringUtils::CaseInsensitiveEquals(cmd.commandType, "promoteToStatus")) {
                    const auto targetSt = Foundation::StringToRelationshipStatus(cmd.argument);
                    isSynced = (targetSt != Foundation::RelationshipStatus::Unknown && curStatus == targetSt);
                }
                isDeceased = App::LineageUseCases::GetSingleton().IsDeceased(npcId);
                hasEverMarriedOrDivorced =
                    !Domain::Relationships::CanRetroactivelySyncQuestMarriage(snap, Foundation::ActorId{ npcId });
            }

            const bool canSyncNow = isStageTrigger && stageDone && npcId != 0 && !isDeceased && !isSynced &&
                                    (!isPromoteMarried || !hasEverMarriedOrDivorced || !isSynced);

            return {
                { "commandType", cmd.commandType },
                { "npcSpecifier", cmd.npcSpecifier },
                { "npcFormId", npcId != 0 ? FormatHexFormId(npcId) : "" },
                { "npcBaseFormId", npcId != 0 ? FormatHexFormId(Engine::NpcCompatibilityService::ResolveBaseFormID(npcId)) : "" },
                { "npcName", npcName },
                { "argument", cmd.argument },
                { "isSynced", isSynced },
                { "isDeceased", isDeceased },
                { "canSyncNow", canSyncNow }
            };
        }

        [[nodiscard]] nlohmann::json SerializeQuestConfig(
            const QuestEventConfig& cfg,
            const State::WorldStateSnapshot& snap,
            std::unordered_map<std::string, RE::FormID>& formKeyNpcCache,
            RE::FormID filterTargetBaseId = 0) {
            auto* quest = RE::TESForm::LookupByID<RE::TESQuest>(cfg.questFormID);
            if (filterTargetBaseId != 0 && !quest) {
                return nlohmann::json{};
            }

            auto& qm = QuestEventManager::GetSingleton();
            std::unordered_map<std::string_view, RE::FormID> questNpcCache;

            auto resolveNpc = [&](const std::string& spec) -> RE::FormID {
                if (!quest) {
                    return 0;
                }
                if (const auto it = questNpcCache.find(spec); it != questNpcCache.end()) {
                    return it->second;
                }
                if (spec.starts_with("__formData|")) {
                    if (const auto it = formKeyNpcCache.find(spec); it != formKeyNpcCache.end()) {
                        questNpcCache.emplace(spec, it->second);
                        return it->second;
                    }
                    const RE::FormID resolved = qm.ResolveNPC(spec, quest, /*quiet=*/true);
                    formKeyNpcCache.emplace(spec, resolved);
                    questNpcCache.emplace(spec, resolved);
                    return resolved;
                }
                const RE::FormID resolved = qm.ResolveNPC(spec, quest, /*quiet=*/true);
                questNpcCache.emplace(spec, resolved);
                return resolved;
            };

            if (filterTargetBaseId != 0) {
                auto anyMatches = [&](const std::vector<QuestCommand>& cmds) -> bool {
                    for (const auto& cmd : cmds) {
                        const RE::FormID resolvedNpc = resolveNpc(cmd.npcSpecifier);
                        if (resolvedNpc != 0 &&
                            Engine::NpcCompatibilityService::ResolveBaseFormID(resolvedNpc) == filterTargetBaseId) {
                            return true;
                        }
                    }
                    return false;
                };

                bool matchesFilter = anyMatches(cfg.onStartCommands) || anyMatches(cfg.onStopCommands);
                if (!matchesFilter) {
                    for (const auto& [_, stageCmds] : cfg.onStageChangeCommands) {
                        if (anyMatches(stageCmds)) {
                            matchesFilter = true;
                            break;
                        }
                    }
                }
                if (!matchesFilter) {
                    for (const auto& ti : cfg.onTopicInfoTriggers) {
                        if (anyMatches(ti.commands)) {
                            matchesFilter = true;
                            break;
                        }
                    }
                }
                if (!matchesFilter) {
                    for (const auto& gt : cfg.onGlobalTriggers) {
                        if (anyMatches(gt.commands)) {
                            matchesFilter = true;
                            break;
                        }
                    }
                }
                if (!matchesFilter) {
                    return nlohmann::json{};
                }
            }

            const std::string questName = (quest && quest->GetName() && quest->GetName()[0] != '\0')
                ? std::string(quest->GetName())
                : ((quest && quest->GetFormEditorID() && quest->GetFormEditorID()[0] != '\0')
                       ? std::string(quest->GetFormEditorID())
                       : cfg.comment);
            const std::string questEditorId =
                (quest && quest->GetFormEditorID()) ? std::string(quest->GetFormEditorID()) : "";
            const std::uint16_t currentStage = quest ? quest->GetCurrentStageID() : 0;
            const bool isRunning = quest ? quest->IsRunning() : false;
            const bool isCompleted = quest ? quest->IsCompleted() : false;
            const bool enabled = !Engine::NpcCompatibilityService::GetSingleton().IsQuestRuleDisabled(cfg.ruleKey);

            nlohmann::json triggers = nlohmann::json::array();

            auto appendTrigger = [&](std::string_view type,
                                     std::optional<std::uint16_t> stageOpt,
                                     const std::vector<QuestCommand>& cmds) {
                if (cmds.empty()) {
                    return;
                }
                const bool isStage = stageOpt.has_value();
                const bool stageDone = isStage && quest && QuestEventManager::IsQuestStageDone(quest, *stageOpt);
                nlohmann::json cmdsJson = nlohmann::json::array();
                for (const auto& cmd : cmds) {
                    const RE::FormID npcId = resolveNpc(cmd.npcSpecifier);
                    cmdsJson.push_back(BuildCommandJson(cmd, npcId, isStage, stageDone, snap));
                }
                nlohmann::json trig = {
                    { "triggerType", std::string(type) },
                    { "stageDone", stageDone },
                    { "commands", std::move(cmdsJson) }
                };
                if (stageOpt.has_value()) {
                    trig["stage"] = *stageOpt;
                }
                triggers.push_back(std::move(trig));
            };

            appendTrigger("start", std::nullopt, cfg.onStartCommands);

            std::vector<std::uint16_t> sortedStages;
            sortedStages.reserve(cfg.onStageChangeCommands.size());
            for (const auto& [stage, _] : cfg.onStageChangeCommands) {
                sortedStages.push_back(stage);
            }
            std::sort(sortedStages.begin(), sortedStages.end());
            for (const std::uint16_t stage : sortedStages) {
                appendTrigger("stage", stage, cfg.onStageChangeCommands.at(stage));
            }

            appendTrigger("stop", std::nullopt, cfg.onStopCommands);

            for (const auto& ti : cfg.onTopicInfoTriggers) {
                if (ti.commands.empty()) {
                    continue;
                }
                nlohmann::json cmdsJson = nlohmann::json::array();
                for (const auto& cmd : ti.commands) {
                    const RE::FormID npcId = resolveNpc(cmd.npcSpecifier);
                    cmdsJson.push_back(BuildCommandJson(cmd, npcId, false, false, snap));
                }
                triggers.push_back({
                    { "triggerType", "topicInfo" },
                    { "triggerLabel", std::format("TopicInfo 0x{:08X} ({})", ti.topicInfoFormID, ti.onBegin ? "begin" : "end") },
                    { "stageDone", false },
                    { "commands", std::move(cmdsJson) }
                });
            }

            for (const auto& gt : cfg.onGlobalTriggers) {
                if (gt.commands.empty()) {
                    continue;
                }
                const bool met = QuestEventManager::IsGlobalTriggerMet(gt);
                nlohmann::json cmdsJson = nlohmann::json::array();
                for (const auto& cmd : gt.commands) {
                    const RE::FormID npcId = resolveNpc(cmd.npcSpecifier);
                    cmdsJson.push_back(BuildCommandJson(cmd, npcId, true, met, snap));
                }
                nlohmann::json trig = {
                    { "triggerType", "global" },
                    { "triggerLabel", gt.label },
                    { "stageDone", met },
                    { "stage", -1 },
                    { "commands", std::move(cmdsJson) }
                };
                triggers.push_back(std::move(trig));
            }

            return {
                { "ruleKey", cfg.ruleKey },
                { "questFormId", FormatHexFormId(cfg.questFormID) },
                { "formKey", cfg.formKey },
                { "pluginName", cfg.pluginName },
                { "sourceFile", cfg.sourceFile },
                { "comment", cfg.comment },
                { "questName", questName },
                { "questEditorId", questEditorId },
                { "currentStage", currentStage },
                { "isRunning", isRunning },
                { "isCompleted", isCompleted },
                { "enabled", enabled },
                { "triggers", std::move(triggers) }
            };
        }

    }  // namespace

    nlohmann::json BuildCompatibilityOverviewJson() {
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        auto& compatSvc = Engine::NpcCompatibilityService::GetSingleton();
        auto& compatCoord = App::NpcCompatibilityCoordinator::GetSingleton();

        const auto autoSettings = compatSvc.GetAutoSettings();
        nlohmann::json out = nlohmann::json::object();
        out["autoSettings"] = {
            { "autoCustomVoiceGreetings", autoSettings.autoCustomVoiceGreetings },
            { "autoDialogueExpansionGreetings", autoSettings.autoDialogueExpansionGreetings }
        };

        // 1. Active Quest Event Patches
        nlohmann::json questEvents = nlohmann::json::array();
        if (snap) {
            std::unordered_map<std::string, RE::FormID> formKeyNpcCache;
            for (const auto& cfg : QuestEventManager::GetSingleton().GetAllConfigs()) {
                auto entry = SerializeQuestConfig(cfg, *snap, formKeyNpcCache);
                if (!entry.is_null()) {
                    questEvents.push_back(std::move(entry));
                }
            }
        }
        out["questEvents"] = std::move(questEvents);

        // 2. Managed NPC Compatibility Rules
        nlohmann::json npcRules = nlohmann::json::array();
        if (snap) {
            const auto managedBases = compatSvc.GetAllManagedBaseIds();
            std::vector<Engine::NpcCompatibilityResolvedView> views;
            views.reserve(managedBases.size());
            for (const RE::FormID baseId : managedBases) {
                auto view = compatCoord.ResolveNpcView(baseId);
                if (view.baseFormID == 0 || view.displayName.empty()) {
                    continue;
                }
                if (view.effective.HasAnyRelevantRule() || view.isCustomVoice || view.hasDialogueExpansion ||
                    view.hasExternalSpidBaseline || !view.patchSourceFile.empty()) {
                    views.push_back(std::move(view));
                }
            }

            // Sort: user overrides & patches first, then dialogue expansions, then custom voice, alphabetically
            auto priorityOf = [](const Engine::NpcCompatibilityResolvedView& v) -> int {
                const bool hasUser =
                    v.effective.ignoreInitialDialogue.userOverride != Domain::Relationships::TriStateOverride::Inherit ||
                    v.effective.ignoreProposal.userOverride != Domain::Relationships::TriStateOverride::Inherit ||
                    v.effective.useNpcVoiceInMisc.userOverride != Domain::Relationships::TriStateOverride::Inherit;
                if (hasUser) return 0;
                if (!v.patchSourceFile.empty() || v.hasExternalSpidBaseline) return 1;
                if (v.hasDialogueExpansion) return 2;
                return 3;
            };
            std::sort(views.begin(), views.end(), [&](const auto& a, const auto& b) {
                const int pa = priorityOf(a);
                const int pb = priorityOf(b);
                if (pa != pb) return pa < pb;
                return a.displayName < b.displayName;
            });

            for (const auto& view : views) {
                npcRules.push_back(SerializeNpcView(view, *snap));
            }
        }
        out["npcRules"] = std::move(npcRules);

        return out;
    }

    nlohmann::json BuildNpcCompatibilityDetailJson(RE::FormID npcFormID) {
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || npcFormID == 0 || npcFormID == Foundation::kPlayerRefRawId ||
            npcFormID == Foundation::kPlayerBaseRawId || Foundation::IsSyntheticChildRawId(npcFormID)) {
            return nlohmann::json{};
        }

        const auto view = App::NpcCompatibilityCoordinator::GetSingleton().ResolveNpcView(npcFormID);
        if (view.baseFormID == 0) {
            return nlohmann::json{};
        }

        nlohmann::json out = SerializeNpcView(view, *snap);
        nlohmann::json questHooks = nlohmann::json::array();
        std::unordered_map<std::string, RE::FormID> formKeyNpcCache;
        for (const auto& cfg : QuestEventManager::GetSingleton().GetAllConfigs()) {
            auto entry = SerializeQuestConfig(cfg, *snap, formKeyNpcCache, view.baseFormID);
            if (!entry.is_null()) {
                questHooks.push_back(std::move(entry));
            }
        }
        out["questHooks"] = std::move(questHooks);
        return out;
    }

}  // namespace MARAS::Bridge::Ui
