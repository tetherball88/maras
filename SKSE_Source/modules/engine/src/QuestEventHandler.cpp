#include "maras/engine/QuestEventHandler.h"

#include "maras/engine/ActorService.h"
#include "maras/engine/EngineEventHooks.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormUtils.h"
#include "maras/engine/NpcCompatibilityService.h"
#include "maras/engine/QuestEventConfigLoader.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/StringUtils.h"

#include <algorithm>
#include <filesystem>
#include <mutex>

namespace MARAS {

    namespace {

        [[nodiscard]] QuestCommand ConvertCommand(const Engine::QuestCommand& src) {
            return QuestCommand{ src.commandType, src.npcSpecifier, src.argument };
        }

        [[nodiscard]] std::vector<QuestCommand> ConvertCommandList(const std::vector<Engine::QuestCommand>& src) {
            std::vector<QuestCommand> out;
            out.reserve(src.size());
            for (const auto& cmd : src) {
                out.push_back(ConvertCommand(cmd));
            }
            return out;
        }

        [[nodiscard]] bool IsKnownQuestCommandType(std::string_view commandType) {
            return Foundation::StringUtils::CaseInsensitiveEquals(commandType, "promoteToStatus") ||
                   Foundation::StringUtils::CaseInsensitiveEquals(commandType, "setAffection") ||
                   Foundation::StringUtils::CaseInsensitiveEquals(commandType, "changeAffection") ||
                   Foundation::StringUtils::CaseInsensitiveEquals(commandType, "addDailyAffection") ||
                   Foundation::StringUtils::CaseInsensitiveEquals(commandType, "setSocialClass") ||
                   Foundation::StringUtils::CaseInsensitiveEquals(commandType, "setSkillType") ||
                   Foundation::StringUtils::CaseInsensitiveEquals(commandType, "setTemperament") ||
                   Foundation::StringUtils::CaseInsensitiveEquals(commandType, "onDeath");
        }

    }  // namespace

    QuestEventManager& QuestEventManager::GetSingleton() {
        static QuestEventManager instance;
        return instance;
    }

    bool QuestEventManager::LoadConfigFromFolder(const std::string& folderPath) {
        Engine::QuestConfigMap loadedConfigs;
        const bool ok = Engine::QuestEventConfigLoader::LoadFromFolder(
            std::filesystem::path(folderPath), loadedConfigs);

        questConfigs_.clear();
        topicInfoToQuests_.clear();
        hasGlobalTriggers_.store(false, std::memory_order_release);
        resolvedFormKeyCache_.clear();
        questConfigs_.reserve(loadedConfigs.size());

        auto cacheCommandFormKeys = [this](const std::vector<QuestCommand>& cmds) {
            for (const auto& cmd : cmds) {
                if (!cmd.npcSpecifier.starts_with("__formData|") ||
                    resolvedFormKeyCache_.contains(cmd.npcSpecifier)) {
                    continue;
                }
                if (const auto parsed = Utils::ParseAndResolveFormKey(
                        cmd.npcSpecifier, /*logMissingPluginAsError=*/false);
                    parsed.has_value() && *parsed != 0) {
                    resolvedFormKeyCache_.emplace(cmd.npcSpecifier, *parsed);
                }
            }
        };

        for (const auto& [questID, engineCfg] : loadedConfigs) {
            QuestEventConfig cfg{};
            cfg.questFormID = engineCfg.questFormID != 0 ? engineCfg.questFormID : questID;
            cfg.ruleKey = engineCfg.ruleKey;
            cfg.formKey = engineCfg.formKey;
            cfg.pluginName = engineCfg.pluginName;
            cfg.sourceFile = engineCfg.sourceFile;
            cfg.comment = engineCfg.comment;
            cfg.onStartCommands = ConvertCommandList(engineCfg.onStartCommands);
            cfg.onStopCommands = ConvertCommandList(engineCfg.onStopCommands);
            cacheCommandFormKeys(cfg.onStartCommands);
            cacheCommandFormKeys(cfg.onStopCommands);
            for (const auto& [stage, stageCmds] : engineCfg.onStageChangeCommands) {
                auto converted = ConvertCommandList(stageCmds);
                cacheCommandFormKeys(converted);
                cfg.onStageChangeCommands.emplace(stage, std::move(converted));
            }
            for (const auto& srcTrig : engineCfg.onTopicInfoTriggers) {
                TopicInfoTrigger trig{};
                trig.topicInfoFormID = srcTrig.topicInfoFormID;
                trig.formKey = srcTrig.formKey;
                trig.onBegin = srcTrig.onBegin;
                trig.commands = ConvertCommandList(srcTrig.commands);
                cacheCommandFormKeys(trig.commands);
                if (trig.topicInfoFormID != 0 && !trig.commands.empty()) {
                    auto& owners = topicInfoToQuests_[trig.topicInfoFormID];
                    if (std::find(owners.begin(), owners.end(), cfg.questFormID) == owners.end()) {
                        owners.push_back(cfg.questFormID);
                    }
                    cfg.onTopicInfoTriggers.push_back(std::move(trig));
                }
            }
            for (const auto& srcGlobal : engineCfg.onGlobalTriggers) {
                GlobalTrigger trig{};
                trig.globalFormID = srcGlobal.globalFormID;
                trig.formKey = srcGlobal.formKey;
                trig.label = srcGlobal.label;
                trig.op = srcGlobal.op;
                trig.threshold = srcGlobal.threshold;
                trig.commands = ConvertCommandList(srcGlobal.commands);
                cacheCommandFormKeys(trig.commands);
                if (trig.globalFormID != 0 && !trig.commands.empty()) {
                    hasGlobalTriggers_.store(true, std::memory_order_release);
                    cfg.onGlobalTriggers.push_back(std::move(trig));
                }
            }
            questConfigs_.emplace(questID, std::move(cfg));
        }

        return ok;
    }

    void QuestEventManager::ClearConfig() {
        questConfigs_.clear();
        topicInfoToQuests_.clear();
        hasGlobalTriggers_.store(false, std::memory_order_release);
        resolvedFormKeyCache_.clear();
        MARAS_LOG_INFO("Cleared all quest event configurations");
    }

    const QuestEventConfig* QuestEventManager::GetConfigForQuest(RE::FormID questFormID) const {
        auto it = questConfigs_.find(questFormID);
        if (it != questConfigs_.end()) {
            return &it->second;
        }
        return nullptr;
    }

    std::vector<QuestEventConfig> QuestEventManager::GetAllConfigs() const {
        std::vector<QuestEventConfig> out;
        out.reserve(questConfigs_.size());
        for (const auto& [_, cfg] : questConfigs_) {
            out.push_back(cfg);
        }
        std::sort(out.begin(), out.end(), [](const QuestEventConfig& a, const QuestEventConfig& b) {
            if (a.pluginName != b.pluginName) {
                return a.pluginName < b.pluginName;
            }
            return a.questFormID < b.questFormID;
        });
        return out;
    }

    bool QuestEventManager::IsQuestStageDone(const RE::TESQuest* quest, std::uint16_t stage) noexcept {
        if (!quest) {
            return false;
        }
        if (quest->executedStages) {
            for (const auto& st : *quest->executedStages) {
                if (st.data.index == stage && (st.data.flags.underlying() & 0x1u) != 0) {
                    return true;
                }
            }
        }
        return stage > 0 && quest->GetCurrentStageID() == stage &&
               (quest->alreadyRun || quest->IsRunning() || quest->IsCompleted());
    }

    bool QuestEventManager::IsGlobalTriggerMet(const GlobalTrigger& trig) noexcept {
        if (trig.globalFormID == 0) {
            return false;
        }
        auto* global = RE::TESForm::LookupByID<RE::TESGlobal>(trig.globalFormID);
        if (!global || global->IsDeleted()) {
            return false;
        }
        return Domain::Relationships::EvaluateGlobalCondition(global->value, trig.op, trig.threshold);
    }

    bool QuestEventManager::HasTopicInfoTrigger(RE::FormID topicInfoFormID, bool isBegin) const noexcept {
        const auto idxIt = topicInfoToQuests_.find(topicInfoFormID);
        if (idxIt == topicInfoToQuests_.end()) {
            return false;
        }
        for (const RE::FormID questID : idxIt->second) {
            const auto cfgIt = questConfigs_.find(questID);
            if (cfgIt == questConfigs_.end()) {
                continue;
            }
            for (const auto& trig : cfgIt->second.onTopicInfoTriggers) {
                if (trig.topicInfoFormID == topicInfoFormID && trig.onBegin == isBegin && !trig.commands.empty()) {
                    return true;
                }
            }
        }
        return false;
    }

    bool QuestEventManager::ExecuteCommandNow(const QuestCommand& command,
                                              RE::TESQuest* quest,
                                              const std::string& context) {
        return ExecuteCommand(command, quest, context);
    }

    void QuestEventManager::ExecuteQuestStartCommands(RE::TESQuest* quest) {
        if (!quest) {
            return;
        }

        auto it = questConfigs_.find(quest->GetFormID());
        if (it != questConfigs_.end() && !it->second.onStartCommands.empty()) {
            if (Engine::NpcCompatibilityService::GetSingleton().IsQuestRuleDisabled(it->second.ruleKey)) {
                MARAS_LOG_DEBUG("Quest started: {} (0x{:08X}) skipped (rule '{}' disabled in userNpcCompatibility.json)",
                                quest->GetName(), quest->GetFormID(), it->second.ruleKey);
                return;
            }
            MARAS_LOG_INFO("Quest started: {} (0x{:08X}), executing {} commands", quest->GetName(),
                           quest->GetFormID(), it->second.onStartCommands.size());
            ExecuteCommands(it->second.onStartCommands, quest, "onStart");
        }
    }

    void QuestEventManager::ExecuteQuestStopCommands(RE::TESQuest* quest) {
        if (!quest) {
            return;
        }

        auto it = questConfigs_.find(quest->GetFormID());
        if (it != questConfigs_.end() && !it->second.onStopCommands.empty()) {
            if (Engine::NpcCompatibilityService::GetSingleton().IsQuestRuleDisabled(it->second.ruleKey)) {
                MARAS_LOG_DEBUG("Quest stopped: {} (0x{:08X}) skipped (rule '{}' disabled in userNpcCompatibility.json)",
                                quest->GetName(), quest->GetFormID(), it->second.ruleKey);
                return;
            }
            MARAS_LOG_INFO("Quest stopped: {} (0x{:08X}), executing {} commands", quest->GetName(),
                           quest->GetFormID(), it->second.onStopCommands.size());
            ExecuteCommands(it->second.onStopCommands, quest, "onStop");
        }
    }

    void QuestEventManager::ExecuteQuestStageCommands(RE::TESQuest* quest, std::uint16_t stage) {
        if (!quest) {
            return;
        }

        auto it = questConfigs_.find(quest->GetFormID());
        if (it != questConfigs_.end()) {
            if (Engine::NpcCompatibilityService::GetSingleton().IsQuestRuleDisabled(it->second.ruleKey)) {
                MARAS_LOG_DEBUG("Quest stage changed: {} (0x{:08X}) stage {} skipped (rule '{}' disabled)",
                                quest->GetName(), quest->GetFormID(), stage, it->second.ruleKey);
                return;
            }
            auto stageIt = it->second.onStageChangeCommands.find(stage);
            if (stageIt != it->second.onStageChangeCommands.end() && !stageIt->second.empty()) {
                MARAS_LOG_INFO("Quest stage changed: {} (0x{:08X}) stage {}, executing {} commands",
                               quest->GetName(), quest->GetFormID(), stage, stageIt->second.size());
                ExecuteCommands(stageIt->second, quest, fmt::format("onStageChange:{}", stage));
            }
        }
    }

    void QuestEventManager::ExecuteTopicInfoCommands(RE::FormID topicInfoFormID, bool isBegin) {
        const auto idxIt = topicInfoToQuests_.find(topicInfoFormID);
        if (idxIt == topicInfoToQuests_.end()) {
            return;
        }
        for (const RE::FormID questID : idxIt->second) {
            const auto cfgIt = questConfigs_.find(questID);
            if (cfgIt == questConfigs_.end()) {
                continue;
            }
            if (Engine::NpcCompatibilityService::GetSingleton().IsQuestRuleDisabled(cfgIt->second.ruleKey)) {
                MARAS_LOG_DEBUG("TopicInfo 0x{:08X} ({}) skipped (rule '{}' disabled)",
                                topicInfoFormID, isBegin ? "begin" : "end", cfgIt->second.ruleKey);
                continue;
            }
            auto* quest = RE::TESForm::LookupByID<RE::TESQuest>(questID);
            if (!quest || quest->IsDeleted()) {
                continue;
            }
            for (const auto& trig : cfgIt->second.onTopicInfoTriggers) {
                if (trig.topicInfoFormID == topicInfoFormID && trig.onBegin == isBegin && !trig.commands.empty()) {
                    MARAS_LOG_INFO("TopicInfo fired: 0x{:08X} ({}) for quest {} (0x{:08X}), executing {} commands",
                                   topicInfoFormID, isBegin ? "begin" : "end",
                                   quest->GetName(), quest->GetFormID(), trig.commands.size());
                    ExecuteCommands(trig.commands, quest,
                                    fmt::format("onTopicInfo:{:08X}:{}", topicInfoFormID, isBegin ? "begin" : "end"));
                }
            }
        }
    }

    void QuestEventManager::ExecuteCommands(const std::vector<QuestCommand>& commands,
                                            RE::TESQuest* quest,
                                            const std::string& context) {
        for (const auto& command : commands) {
            if (!ExecuteCommand(command, quest, context)) {
                MARAS_LOG_WARN("Failed to execute command '{}:{}:{}' in context '{}' for quest 0x{:08X}",
                               command.commandType, command.npcSpecifier, command.argument, context,
                               quest->GetFormID());
            }
        }
    }

    bool QuestEventManager::ExecuteCommand(const QuestCommand& command,
                                           RE::TESQuest* quest,
                                           const std::string& context) {
        if (!quest) {
            return false;
        }

        MARAS_LOG_DEBUG("Executing command: {}:{}:{} (quest: 0x{:08X}, context: {})", command.commandType,
                        command.npcSpecifier, command.argument, quest->GetFormID(), context);

        const RE::FormID npcFormID = ResolveNPC(command.npcSpecifier, quest);
        if (npcFormID == 0) {
            MARAS_LOG_ERROR("{}: Could not resolve NPC '{}' for quest 0x{:08X}", command.commandType,
                            command.npcSpecifier, quest->GetFormID());
            return false;
        }

        auto* hooks = Engine::GetEngineEventHooks();
        if (!hooks) {
            MARAS_LOG_WARN("{}: EngineEventHooks unavailable for NPC {:08X} in quest 0x{:08X}",
                           command.commandType, npcFormID, quest->GetFormID());
            return false;
        }

        if (Foundation::StringUtils::CaseInsensitiveEquals(command.commandType, "onDeath")) {
            hooks->OnActorDeath(npcFormID, RE::FormID{ 0 }, false);
            return true;
        }

        if (hooks->OnQuestCommand(command.commandType, npcFormID, command.argument, context)) {
            return true;
        }

        if (Foundation::StringUtils::CaseInsensitiveEquals(command.commandType, "promoteToStatus") &&
            Foundation::StringUtils::CaseInsensitiveEquals(command.argument, "deceased")) {
            hooks->OnActorDeath(npcFormID, RE::FormID{ 0 }, false);
            return true;
        }

        if (!IsKnownQuestCommandType(command.commandType)) {
            MARAS_LOG_ERROR("Unknown command type: {}", command.commandType);
        }
        return false;
    }

    RE::FormID QuestEventManager::ResolveNPC(const std::string& npcSpecifier,
                                             RE::TESQuest* quest,
                                             bool quiet) const {
        if (!quest) {
            return 0;
        }

        // Strategy 1: Check if it's a form key (starts with "__formData|")
        if (npcSpecifier.starts_with("__formData|")) {
            RE::FormID parsedFormID = 0;
            if (const auto it = resolvedFormKeyCache_.find(npcSpecifier); it != resolvedFormKeyCache_.end()) {
                parsedFormID = it->second;
            } else if (const auto formID = Utils::ParseAndResolveFormKey(
                           npcSpecifier, /*logMissingPluginAsError=*/!quiet);
                       formID.has_value() && *formID != 0) {
                parsedFormID = *formID;
            }
            if (parsedFormID != 0) {
                RE::FormID resolvedID = SpatialWorldIndex::GetSingleton().GetRefID(parsedFormID);
                if (resolvedID == 0) {
                    resolvedID = parsedFormID;
                }
                if (!quiet) {
                    MARAS_LOG_DEBUG("Resolved NPC via form key '{}': {} (0x{:08X})", npcSpecifier,
                                    ActorSvc::GetName(resolvedID), resolvedID);
                }
                return resolvedID;
            }
            if (!quiet) {
                MARAS_LOG_ERROR("Failed to parse or resolve form key: {}", npcSpecifier);
            }
            return 0;
        }

        // Strategy 2: Treat it as an alias name and search quest aliases
        for (auto* currentAlias : quest->aliases) {
            if (currentAlias && currentAlias->aliasName == npcSpecifier.c_str()) {
                auto* refAlias = skyrim_cast<RE::BGSRefAlias*>(currentAlias);
                if (refAlias) {
                    auto* ref = refAlias->GetReference();
                    if (ref) {
                        auto* actor = ref->As<RE::Actor>();
                        if (actor) {
                            if (!quiet) {
                                MARAS_LOG_DEBUG("Resolved NPC via alias '{}': {} (0x{:08X})", npcSpecifier,
                                                actor->GetName(), actor->GetFormID());
                            }
                            return actor->GetFormID();
                        } else if (!quiet) {
                            MARAS_LOG_ERROR("Alias '{}' reference is not an Actor", npcSpecifier);
                        }
                    } else if (!quiet) {
                        MARAS_LOG_ERROR("Alias '{}' has no reference", npcSpecifier);
                    }
                } else if (!quiet) {
                    MARAS_LOG_ERROR("Alias '{}' is not a reference alias", npcSpecifier);
                }
                return 0;
            }
        }

        // Strategy 3: Try resolving by name directly via SpatialWorldIndex
        if (auto* actor = SpatialWorldIndex::GetSingleton().FindActorByName(npcSpecifier)) {
            if (!quiet) {
                MARAS_LOG_DEBUG("Resolved NPC via name search '{}': {} (0x{:08X})", npcSpecifier,
                                actor->GetName(), actor->GetFormID());
            }
            return actor->GetFormID();
        }
        if (auto entry = SpatialWorldIndex::GetSingleton().FindByName(npcSpecifier); entry && entry->refFormID != 0) {
            if (!quiet) {
                MARAS_LOG_DEBUG("Resolved NPC via index name search '{}': {} (0x{:08X})", npcSpecifier,
                                entry->nameDisplay, entry->refFormID);
            }
            return entry->refFormID;
        }

        if (!quiet) {
            MARAS_LOG_ERROR("Could not resolve NPC '{}' in quest {} (0x{:08X}) via form key, alias, or name",
                            npcSpecifier, quest->GetName(), quest->GetFormID());
        }
        return 0;
    }

    // ========================================
    // Quest Start/Stop Event Sink
    // ========================================

    QuestStartStopEventSink* QuestStartStopEventSink::GetSingleton() {
        static QuestStartStopEventSink singleton;
        return &singleton;
    }

    RE::BSEventNotifyControl QuestStartStopEventSink::ProcessEvent(const RE::TESQuestStartStopEvent* event,
                                                                   RE::BSTEventSource<RE::TESQuestStartStopEvent>*) {
        if (!event || !event->formID) {
            return RE::BSEventNotifyControl::kContinue;
        }

        auto& manager = QuestEventManager::GetSingleton();
        const auto* config = manager.GetConfigForQuest(event->formID);
        if (!config) {
            return RE::BSEventNotifyControl::kContinue;
        }

        if (event->started ? config->onStartCommands.empty() : config->onStopCommands.empty()) {
            return RE::BSEventNotifyControl::kContinue;
        }

        const RE::FormID questFormID = event->formID;
        const bool started = event->started;
        const SessionEpoch expectedEpoch = GetSessionEpoch();
        AddEpochTask(expectedEpoch, "QuestStartStopEventSink::ProcessEvent", [questFormID, started, expectedEpoch]() {
            std::lock_guard papyrusLock(GetPapyrusMutex());
            if (!IsSessionEpochCurrent(expectedEpoch)) {
                return;
            }
            auto* quest = RE::TESForm::LookupByID<RE::TESQuest>(questFormID);
            if (!quest || quest->IsDeleted()) {
                return;
            }
            auto& mgr = QuestEventManager::GetSingleton();
            if (started) {
                mgr.ExecuteQuestStartCommands(quest);
            } else {
                mgr.ExecuteQuestStopCommands(quest);
            }
        });

        return RE::BSEventNotifyControl::kContinue;
    }

    // ========================================
    // Quest Stage Event Sink
    // ========================================

    QuestStageEventSink* QuestStageEventSink::GetSingleton() {
        static QuestStageEventSink singleton;
        return &singleton;
    }

    RE::BSEventNotifyControl QuestStageEventSink::ProcessEvent(const RE::TESQuestStageEvent* event,
                                                               RE::BSTEventSource<RE::TESQuestStageEvent>*) {
        if (!event || !event->formID) {
            return RE::BSEventNotifyControl::kContinue;
        }

        auto& manager = QuestEventManager::GetSingleton();
        const auto* config = manager.GetConfigForQuest(event->formID);
        if (!config) {
            return RE::BSEventNotifyControl::kContinue;
        }

        auto stageIt = config->onStageChangeCommands.find(event->stage);
        if (stageIt == config->onStageChangeCommands.end() || stageIt->second.empty()) {
            return RE::BSEventNotifyControl::kContinue;
        }

        const RE::FormID questFormID = event->formID;
        const std::uint16_t stage = event->stage;
        const SessionEpoch expectedEpoch = GetSessionEpoch();
        AddEpochTask(expectedEpoch, "QuestStageEventSink::ProcessEvent", [questFormID, stage, expectedEpoch]() {
            std::lock_guard papyrusLock(GetPapyrusMutex());
            if (!IsSessionEpochCurrent(expectedEpoch)) {
                return;
            }
            auto* quest = RE::TESForm::LookupByID<RE::TESQuest>(questFormID);
            if (!quest || quest->IsDeleted()) {
                return;
            }
            QuestEventManager::GetSingleton().ExecuteQuestStageCommands(quest, stage);
        });

        return RE::BSEventNotifyControl::kContinue;
    }

    // ========================================
    // Dialogue TopicInfo Event Sink
    // ========================================

    TopicInfoEventSink* TopicInfoEventSink::GetSingleton() {
        static TopicInfoEventSink singleton;
        return &singleton;
    }

    RE::BSEventNotifyControl TopicInfoEventSink::ProcessEvent(
        const RE::TESTopicInfoEvent* event,
        RE::BSTEventSource<RE::TESTopicInfoEvent>*) {
        if (!event || !event->topicInfoFormID) {
            return RE::BSEventNotifyControl::kContinue;
        }

        const bool isBegin = (event->type == RE::TESTopicInfoEvent::TopicInfoEventType::kTopicBegin);
        const bool isEnd = (event->type == RE::TESTopicInfoEvent::TopicInfoEventType::kTopicEnd);
        if (!isBegin && !isEnd) {
            return RE::BSEventNotifyControl::kContinue;
        }

        const RE::FormID topicInfoFormID = event->topicInfoFormID;
        if (!QuestEventManager::GetSingleton().HasTopicInfoTrigger(topicInfoFormID, isBegin)) {
            return RE::BSEventNotifyControl::kContinue;
        }

        const SessionEpoch expectedEpoch = GetSessionEpoch();
        AddEpochTask(expectedEpoch, "TopicInfoEventSink::ProcessEvent", [topicInfoFormID, isBegin, expectedEpoch]() {
            std::lock_guard papyrusLock(GetPapyrusMutex());
            if (!IsSessionEpochCurrent(expectedEpoch)) {
                return;
            }
            QuestEventManager::GetSingleton().ExecuteTopicInfoCommands(topicInfoFormID, isBegin);
        });

        return RE::BSEventNotifyControl::kContinue;
    }

}  // namespace MARAS
