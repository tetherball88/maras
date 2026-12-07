#include "maras/engine/QuestEventConfigLoader.h"

#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormUtils.h"
#include "maras/engine/JsonOverrideLoader.h"
#include "maras/foundation/StringUtils.h"

#include <charconv>
#include <format>
#include <system_error>

namespace MARAS::Engine {

    namespace {

        [[nodiscard]] std::optional<std::uint16_t> ParseStageNumber(std::string_view raw) {
            const std::string_view trimmed = MARAS::Foundation::StringUtils::TrimView(raw);
            if (trimmed.empty()) {
                return std::nullopt;
            }
            std::uint16_t stage = 0;
            const char* begin = trimmed.data();
            const char* end = begin + trimmed.size();
            const auto [ptr, ec] = std::from_chars(begin, end, stage, 10);
            if (ec != std::errc{} || ptr != end) {
                return std::nullopt;
            }
            return stage;
        }

        [[nodiscard]] std::string JsonArgToString(const nlohmann::json& arg) {
            if (arg.is_string()) {
                return arg.get<std::string>();
            }
            if (arg.is_boolean()) {
                return arg.get<bool>() ? "true" : "false";
            }
            if (arg.is_number_integer()) {
                return std::to_string(arg.get<std::int64_t>());
            }
            if (arg.is_number_unsigned()) {
                return std::to_string(arg.get<std::uint64_t>());
            }
            if (arg.is_number_float()) {
                return std::to_string(arg.get<double>());
            }
            return arg.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        }

    }  // namespace

    bool QuestEventConfigLoader::LoadFromFolder(const std::filesystem::path& folderPath, QuestConfigMap& outConfigs) {
        outConfigs.clear();
        lastStats_ = LoadStatistics{};

        std::error_code ec;
        if (!std::filesystem::exists(folderPath, ec) || !std::filesystem::is_directory(folderPath, ec)) {
            MARAS_LOG_WARN("[QuestEventConfigLoader] Folder does not exist: {}", folderPath.string());
            return false;
        }

        const auto files = JsonOverrideLoader::CollectSortedJsonFiles(folderPath, false);
        lastStats_.totalFiles = files.size();
        for (const auto& file : files) {
            if (LoadFromFileInternal(file, outConfigs, lastStats_)) {
                ++lastStats_.successfulFiles;
            }
        }

        MARAS_LOG_INFO(
            "[QuestEventConfigLoader] Loaded {} valid quest configs from {}/{} files in '{}' "
            "(totalEntries={}, invalidKeys={}, unresolved={})",
            lastStats_.validQuests, lastStats_.successfulFiles, lastStats_.totalFiles, folderPath.string(),
            lastStats_.totalQuests, lastStats_.invalidFormKeys, lastStats_.unresolvedQuests);
        return lastStats_.successfulFiles > 0 || files.empty();
    }

    bool QuestEventConfigLoader::LoadFromFile(const std::filesystem::path& filePath, QuestConfigMap& outConfigs) {
        lastStats_ = LoadStatistics{};
        lastStats_.totalFiles = 1;
        const bool ok = LoadFromFileInternal(filePath, outConfigs, lastStats_);
        if (ok) {
            ++lastStats_.successfulFiles;
        }
        return ok;
    }

    bool QuestEventConfigLoader::LoadFromFileInternal(const std::filesystem::path& filePath,
                                                      QuestConfigMap& outConfigs,
                                                      LoadStatistics& stats) {
        nlohmann::json root;
        if (!JsonOverrideLoader::LoadJsonFile(filePath, root, "QuestEventConfigLoader")) {
            return false;
        }
        if (!root.is_object()) {
            MARAS_LOG_WARN("[QuestEventConfigLoader] Root is not a JSON object in '{}'", filePath.string());
            return false;
        }
        if (!JsonOverrideLoader::ArePluginRequirementsMet(root)) {
            MARAS_LOG_DEBUG("[QuestEventConfigLoader] Skipping '{}' (required plugin gate not satisfied)",
                            filePath.string());
            return true;
        }
        (void)JsonOverrideLoader::RegisterPolygamyBlockedPlayerFactions(root, filePath);

        const nlohmann::json* questsContainer = &root;
        if (root.contains("quests") && root["quests"].is_object()) {
            questsContainer = &root["quests"];
        }

        for (const auto& [formKey, questJson] : questsContainer->items()) {
            if (!MARAS::Foundation::StringUtils::StartsWith(formKey, "__formData|", false)) {
                continue;
            }

            ++stats.totalQuests;

            const auto parsedKey = MARAS::Utils::ParseFormKey(formKey);
            if (!parsedKey.isValid) {
                ++stats.invalidFormKeys;
                MARAS_LOG_WARN("[QuestEventConfigLoader] Invalid quest form key '{}' in '{}'",
                               formKey, filePath.string());
                continue;
            }

            auto* quest = MARAS::Utils::LookupForm<RE::TESQuest>(
                parsedKey.localFormID, parsedKey.pluginName, "QuestEventConfigLoader", /*logMissingPluginAsError=*/false);
            if (!quest) {
                ++stats.unresolvedQuests;
                MARAS_LOG_DEBUG("[QuestEventConfigLoader] Quest '{}' in '{}' did not resolve in active load order",
                                formKey, filePath.string());
                continue;
            }

            if (!JsonOverrideLoader::ArePluginRequirementsMet(questJson)) {
                MARAS_LOG_DEBUG("[QuestEventConfigLoader] Skipping '{}' in '{}' (entry plugin gate not satisfied)",
                                formKey, filePath.string());
                continue;
            }

            auto parsedConfig = ParseQuestConfig(formKey, questJson);
            if (!parsedConfig.has_value()) {
                continue;
            }

            const bool hasHandlers = !parsedConfig->onStartCommands.empty() ||
                                     !parsedConfig->onStopCommands.empty() ||
                                     !parsedConfig->onStageChangeCommands.empty() ||
                                     !parsedConfig->onTopicInfoTriggers.empty() ||
                                     !parsedConfig->onGlobalTriggers.empty();
            if (!hasHandlers) {
                MARAS_LOG_WARN("[QuestEventConfigLoader] Quest config '{}' ({:08X}) has no event handlers",
                               formKey, quest->GetFormID());
                continue;
            }

            parsedConfig->questFormID = quest->GetFormID();
            parsedConfig->formKey = formKey;
            parsedConfig->pluginName = parsedKey.pluginName;
            parsedConfig->ruleKey = std::format("{}|0x{:X}", parsedKey.pluginName, parsedKey.localFormID);
            parsedConfig->sourceFile = filePath.filename().string();
            outConfigs[parsedConfig->questFormID] = std::move(*parsedConfig);
            ++stats.validQuests;
        }

        return true;
    }

    QuestEventConfigLoader::LoadStatistics QuestEventConfigLoader::GetLastLoadStatistics() {
        return lastStats_;
    }

    std::optional<QuestEventConfig> QuestEventConfigLoader::ParseQuestConfig(const std::string& formKey,
                                                                             const nlohmann::json& questJson) {
        if (!questJson.is_object()) {
            MARAS_LOG_WARN("[QuestEventConfigLoader] Quest entry '{}' is not a JSON object", formKey);
            return std::nullopt;
        }

        QuestEventConfig config;
        if (const auto resolved = MARAS::Utils::ParseAndResolveFormKey(formKey)) {
            config.questFormID = *resolved;
        }
        if (questJson.contains("comment") && questJson["comment"].is_string()) {
            config.comment = MARAS::Foundation::StringUtils::TrimStd(questJson["comment"].get<std::string>());
        }

        if (questJson.contains("onStart") && questJson["onStart"].is_array()) {
            config.onStartCommands = ParseCommandArray(questJson["onStart"]);
        }
        if (questJson.contains("onStop") && questJson["onStop"].is_array()) {
            config.onStopCommands = ParseCommandArray(questJson["onStop"]);
        }

        // Primary legacy schema: "onStageChange:<stage>", "onTopicInfo:<formKey[:begin|:end]>",
        // "onGlobal:<formKey[<op><val>]>"
        auto addTopicInfoTrigger = [&](std::string_view rawSpec, const nlohmann::json& cmdArr) {
            if (!cmdArr.is_array()) {
                MARAS_LOG_WARN("[QuestEventConfigLoader] onTopicInfo '{}' value is not an array for quest '{}'",
                               rawSpec, formKey);
                return;
            }
            const auto parsedSpec = Domain::Relationships::ParseTopicInfoTriggerSpec(rawSpec);
            if (!parsedSpec.has_value()) {
                MARAS_LOG_WARN("[QuestEventConfigLoader] Invalid onTopicInfo spec '{}' for quest '{}'",
                               rawSpec, formKey);
                return;
            }
            const auto parsedKey = MARAS::Utils::ParseFormKey(parsedSpec->formKey);
            if (!parsedKey.isValid) {
                MARAS_LOG_WARN("[QuestEventConfigLoader] Invalid TopicInfo form key '{}' for quest '{}'",
                               parsedSpec->formKey, formKey);
                return;
            }
            auto* info = MARAS::Utils::LookupForm<RE::TESTopicInfo>(
                parsedKey.localFormID, parsedKey.pluginName, "QuestEventConfigLoader", /*logMissingPluginAsError=*/false);
            if (!info) {
                MARAS_LOG_DEBUG("[QuestEventConfigLoader] TopicInfo '{}' did not resolve for quest '{}'",
                                parsedSpec->formKey, formKey);
                return;
            }
            auto cmds = ParseCommandArray(cmdArr);
            if (cmds.empty()) {
                return;
            }
            TopicInfoTrigger trig{};
            trig.topicInfoFormID = info->GetFormID();
            trig.formKey = parsedSpec->formKey;
            trig.onBegin = parsedSpec->onBegin;
            trig.commands = std::move(cmds);
            config.onTopicInfoTriggers.push_back(std::move(trig));
        };

        auto addGlobalTrigger = [&](std::string_view rawExpr, const nlohmann::json& cmdArr) {
            if (!cmdArr.is_array()) {
                MARAS_LOG_WARN("[QuestEventConfigLoader] onGlobal '{}' value is not an array for quest '{}'",
                               rawExpr, formKey);
                return;
            }
            const auto parsedExpr = Domain::Relationships::ParseGlobalTriggerExpr(rawExpr);
            if (!parsedExpr.has_value()) {
                MARAS_LOG_WARN("[QuestEventConfigLoader] Invalid onGlobal expression '{}' for quest '{}'",
                               rawExpr, formKey);
                return;
            }
            const auto parsedKey = MARAS::Utils::ParseFormKey(parsedExpr->formKey);
            if (!parsedKey.isValid) {
                MARAS_LOG_WARN("[QuestEventConfigLoader] Invalid Global form key '{}' for quest '{}'",
                               parsedExpr->formKey, formKey);
                return;
            }
            auto* global = MARAS::Utils::LookupForm<RE::TESGlobal>(
                parsedKey.localFormID, parsedKey.pluginName, "QuestEventConfigLoader", /*logMissingPluginAsError=*/false);
            if (!global) {
                MARAS_LOG_DEBUG("[QuestEventConfigLoader] Global '{}' did not resolve for quest '{}'",
                                parsedExpr->formKey, formKey);
                return;
            }
            auto cmds = ParseCommandArray(cmdArr);
            if (cmds.empty()) {
                return;
            }
            const char* edid = MARAS::Utils::GetFormEditorIDCStr(global);
            const std::string namePart = (edid && edid[0] != '\0')
                ? std::string(edid)
                : std::format("0x{:06X}", parsedKey.localFormID);
            GlobalTrigger trig{};
            trig.globalFormID = global->GetFormID();
            trig.formKey = parsedExpr->formKey;
            trig.op = parsedExpr->op;
            trig.threshold = parsedExpr->threshold;
            trig.label = std::format("{} {} {:g}",
                                     namePart,
                                     Domain::Relationships::GlobalCompareOpToString(parsedExpr->op),
                                     parsedExpr->threshold);
            trig.commands = std::move(cmds);
            config.onGlobalTriggers.push_back(std::move(trig));
        };

        for (const auto& [key, value] : questJson.items()) {
            if (key.starts_with("onStageChange:")) {
                const std::string_view stageStr = std::string_view(key).substr(14);
                const auto stage = ParseStageNumber(stageStr);
                if (!stage.has_value()) {
                    MARAS_LOG_WARN("[QuestEventConfigLoader] Invalid stage number '{}' for quest '{}'",
                                   stageStr, formKey);
                    continue;
                }
                if (!value.is_array()) {
                    MARAS_LOG_WARN("[QuestEventConfigLoader] '{}' value is not an array for quest '{}'",
                                   key, formKey);
                    continue;
                }
                config.onStageChangeCommands[*stage] = ParseCommandArray(value);
            } else if (key.starts_with("onTopicInfo:")) {
                addTopicInfoTrigger(std::string_view(key).substr(12), value);
            } else if (key.starts_with("onGlobal:")) {
                addGlobalTrigger(std::string_view(key).substr(9), value);
            }
        }

        // Optional nested schema: "onStageChange": { "<stage>": [ ... ] }
        if (questJson.contains("onStageChange") && questJson["onStageChange"].is_object()) {
            for (const auto& [stageStr, cmdArray] : questJson["onStageChange"].items()) {
                const auto stage = ParseStageNumber(stageStr);
                if (!stage.has_value()) {
                    MARAS_LOG_WARN("[QuestEventConfigLoader] Invalid stage number '{}' for quest '{}'",
                                   stageStr, formKey);
                    continue;
                }
                config.onStageChangeCommands[*stage] = ParseCommandArray(cmdArray);
            }
        }
        if (questJson.contains("onTopicInfo") && questJson["onTopicInfo"].is_object()) {
            for (const auto& [specStr, cmdArray] : questJson["onTopicInfo"].items()) {
                addTopicInfoTrigger(specStr, cmdArray);
            }
        }
        if (questJson.contains("onGlobal") && questJson["onGlobal"].is_object()) {
            for (const auto& [exprStr, cmdArray] : questJson["onGlobal"].items()) {
                addGlobalTrigger(exprStr, cmdArray);
            }
        }

        return config;
    }

    std::vector<QuestCommand> QuestEventConfigLoader::ParseCommandArray(const nlohmann::json& cmdArray) {
        std::vector<QuestCommand> commands;
        if (!cmdArray.is_array()) {
            return commands;
        }

        commands.reserve(cmdArray.size());
        for (const auto& entry : cmdArray) {
            if (auto cmd = ParseCommand(entry)) {
                commands.push_back(std::move(*cmd));
            }
        }
        return commands;
    }

    std::optional<QuestCommand> QuestEventConfigLoader::ParseCommand(const nlohmann::json& cmdJson) {
        QuestCommand cmd;

        if (cmdJson.is_string()) {
            // Legacy format: "commandType:npcSpecifier:argument"
            const std::string commandStr = cmdJson.get<std::string>();
            const auto firstColon = commandStr.find(':');
            if (firstColon == std::string::npos) {
                MARAS_LOG_WARN("[QuestEventConfigLoader] Command string missing first ':' separator: '{}'",
                               commandStr);
                return std::nullopt;
            }
            const auto secondColon = commandStr.find(':', firstColon + 1);
            if (secondColon == std::string::npos) {
                MARAS_LOG_WARN("[QuestEventConfigLoader] Command string missing second ':' separator: '{}'",
                               commandStr);
                return std::nullopt;
            }
            cmd.commandType = MARAS::Foundation::StringUtils::TrimStd(commandStr.substr(0, firstColon));
            cmd.npcSpecifier = MARAS::Foundation::StringUtils::TrimStd(
                commandStr.substr(firstColon + 1, secondColon - firstColon - 1));
            cmd.argument = MARAS::Foundation::StringUtils::TrimStd(commandStr.substr(secondColon + 1));
        } else if (cmdJson.is_object()) {
            // Legacy object format: {"type": "...", "npc": "...", "arg": ...}
            if (cmdJson.contains("type") && cmdJson["type"].is_string()) {
                cmd.commandType = MARAS::Foundation::StringUtils::TrimStd(cmdJson["type"].get<std::string>());
            } else if (cmdJson.contains("action") && cmdJson["action"].is_string()) {
                cmd.commandType = MARAS::Foundation::StringUtils::TrimStd(cmdJson["action"].get<std::string>());
            }

            if (cmdJson.contains("npc") && cmdJson["npc"].is_string()) {
                cmd.npcSpecifier = MARAS::Foundation::StringUtils::TrimStd(cmdJson["npc"].get<std::string>());
            }

            if (cmdJson.contains("arg")) {
                cmd.argument = MARAS::Foundation::StringUtils::TrimStd(JsonArgToString(cmdJson["arg"]));
            } else if (cmdJson.contains("args") && cmdJson["args"].is_array()) {
                const auto& args = cmdJson["args"];
                if (!args.empty() && cmd.npcSpecifier.empty()) {
                    cmd.npcSpecifier = MARAS::Foundation::StringUtils::TrimStd(JsonArgToString(args[0]));
                }
                if (args.size() > 1) {
                    cmd.argument = MARAS::Foundation::StringUtils::TrimStd(JsonArgToString(args[1]));
                }
            }
        } else {
            MARAS_LOG_WARN("[QuestEventConfigLoader] Command entry is not a string or object");
            return std::nullopt;
        }

        if (cmd.commandType.empty() || cmd.npcSpecifier.empty() || cmd.argument.empty()) {
            MARAS_LOG_WARN("[QuestEventConfigLoader] Skipping invalid command: type='{}', npc='{}', arg='{}'",
                           cmd.commandType, cmd.npcSpecifier, cmd.argument);
            return std::nullopt;
        }

        return cmd;
    }

}  // namespace MARAS::Engine
