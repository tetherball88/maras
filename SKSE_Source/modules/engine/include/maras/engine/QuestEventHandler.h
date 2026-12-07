#pragma once

#include "maras/domain/relationships/NpcCompatibilityRules.h"
#include "maras/engine/EngineLogging.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace MARAS {

    // Represents a single command to execute
    struct QuestCommand {
        std::string commandType;   // e.g., "promoteToStatus", "setAffection", "changeAffection"
        std::string npcSpecifier;  // Either alias name (e.g., "LoveInterest") or form key (e.g., "__formData|...")
        std::string argument;      // The argument for the command (e.g., keyword, value)

        QuestCommand() = default;
        QuestCommand(std::string type, std::string npc, std::string arg)
            : commandType(std::move(type)), npcSpecifier(std::move(npc)), argument(std::move(arg)) {}
    };

    struct TopicInfoTrigger {
        RE::FormID topicInfoFormID{ 0 };
        std::string formKey;
        bool onBegin{ false };
        std::vector<QuestCommand> commands;
    };

    struct GlobalTrigger {
        RE::FormID globalFormID{ 0 };
        std::string formKey;
        std::string label;
        Domain::Relationships::GlobalCompareOp op{ Domain::Relationships::GlobalCompareOp::GreaterOrEqual };
        float threshold{ 1.0f };
        std::vector<QuestCommand> commands;
    };

    // Configuration for a single quest's event handlers
    struct QuestEventConfig {
        RE::FormID questFormID{ 0 };
        std::string ruleKey;
        std::string formKey;
        std::string pluginName;
        std::string sourceFile;
        std::string comment;

        std::vector<QuestCommand> onStartCommands;
        std::vector<QuestCommand> onStopCommands;

        // Map stage ID to commands
        std::unordered_map<std::uint16_t, std::vector<QuestCommand>> onStageChangeCommands;

        // TopicInfo & GlobalVariable triggers anchored to this quest
        std::vector<TopicInfoTrigger> onTopicInfoTriggers;
        std::vector<GlobalTrigger> onGlobalTriggers;
    };

    // Manages quest event configurations and command execution
    class QuestEventManager {
    public:
        static QuestEventManager& GetSingleton();

        // Load configuration from JSON files in a folder
        bool LoadConfigFromFolder(const std::string& folderPath);

        // Clear all configurations
        void ClearConfig();

        // Get configuration for a specific quest (for debugging)
        const QuestEventConfig* GetConfigForQuest(RE::FormID questFormID) const;

        // Snapshot of all loaded quest configurations (read-only UI / sync inspection)
        [[nodiscard]] std::vector<QuestEventConfig> GetAllConfigs() const;

        // Returns true if `stage` has been executed/completed on `quest`
        [[nodiscard]] static bool IsQuestStageDone(const RE::TESQuest* quest, std::uint16_t stage) noexcept;

        // Returns true if `trig`'s TESGlobal currently satisfies its comparison condition
        [[nodiscard]] static bool IsGlobalTriggerMet(const GlobalTrigger& trig) noexcept;

        // Fast lock-free check for whether any active config declares an `onGlobal` trigger
        [[nodiscard]] bool HasAnyGlobalTriggers() const noexcept {
            return hasGlobalTriggers_.load(std::memory_order_acquire);
        }

        // Fast lookup for whether any active config watches `topicInfoFormID` for `isBegin`
        [[nodiscard]] bool HasTopicInfoTrigger(RE::FormID topicInfoFormID, bool isBegin) const noexcept;

        // Helper to resolve NPC FormID from specifier (alias name, form key, or NPC name).
        // Pass quiet=true for read-only UI/audit inspection to suppress per-lookup debug/error logs.
        [[nodiscard]] RE::FormID ResolveNPC(const std::string& npcSpecifier,
                                            RE::TESQuest* quest,
                                            bool quiet = false) const;

        // Execute a single command immediately (used by retroactive & Dashboard manual sync)
        bool ExecuteCommandNow(const QuestCommand& command, RE::TESQuest* quest, const std::string& context);

        // Get statistics
        std::size_t GetConfigCount() const { return questConfigs_.size(); }

        // Execute commands for quest events (called by event sink)
        void ExecuteQuestStartCommands(RE::TESQuest* quest);
        void ExecuteQuestStopCommands(RE::TESQuest* quest);
        void ExecuteQuestStageCommands(RE::TESQuest* quest, std::uint16_t stage);
        void ExecuteTopicInfoCommands(RE::FormID topicInfoFormID, bool isBegin);

    private:
        QuestEventManager() = default;

        // Execute a list of commands
        void ExecuteCommands(const std::vector<QuestCommand>& commands,
                             RE::TESQuest* quest,
                             const std::string& context);

        // Execute a single command via IEngineEventHooks
        bool ExecuteCommand(const QuestCommand& command,
                            RE::TESQuest* quest,
                            const std::string& context);

        // Configuration storage: quest FormID -> config
        std::unordered_map<RE::FormID, QuestEventConfig> questConfigs_;

        // Reverse index: TESTopicInfo FormID -> owning quest FormIDs
        std::unordered_map<RE::FormID, std::vector<RE::FormID>> topicInfoToQuests_;
        std::atomic<bool> hasGlobalTriggers_{ false };

        // Pre-resolved static FormIDs for `__formData|...` specifiers (populated during LoadConfigFromFolder)
        std::unordered_map<std::string, RE::FormID> resolvedFormKeyCache_;
    };

    // Event sink for quest start/stop events
    class QuestStartStopEventSink : public RE::BSTEventSink<RE::TESQuestStartStopEvent> {
    public:
        static QuestStartStopEventSink* GetSingleton();

        RE::BSEventNotifyControl ProcessEvent(const RE::TESQuestStartStopEvent* event,
                                              RE::BSTEventSource<RE::TESQuestStartStopEvent>* source) override;

    private:
        QuestStartStopEventSink() = default;
        QuestStartStopEventSink(const QuestStartStopEventSink&) = delete;
        QuestStartStopEventSink(QuestStartStopEventSink&&) = delete;
        QuestStartStopEventSink& operator=(const QuestStartStopEventSink&) = delete;
        QuestStartStopEventSink& operator=(QuestStartStopEventSink&&) = delete;
    };

    // Event sink for quest stage change events
    class QuestStageEventSink : public RE::BSTEventSink<RE::TESQuestStageEvent> {
    public:
        static QuestStageEventSink* GetSingleton();

        RE::BSEventNotifyControl ProcessEvent(const RE::TESQuestStageEvent* event,
                                              RE::BSTEventSource<RE::TESQuestStageEvent>* source) override;

    private:
        QuestStageEventSink() = default;
        QuestStageEventSink(const QuestStageEventSink&) = delete;
        QuestStageEventSink(QuestStageEventSink&&) = delete;
        QuestStageEventSink& operator=(const QuestStageEventSink&) = delete;
        QuestStageEventSink& operator=(QuestStageEventSink&&) = delete;
    };

    // Event sink for dialogue TopicInfo begin/end events (`onTopicInfo`)
    class TopicInfoEventSink : public RE::BSTEventSink<RE::TESTopicInfoEvent> {
    public:
        static TopicInfoEventSink* GetSingleton();

        RE::BSEventNotifyControl ProcessEvent(const RE::TESTopicInfoEvent* event,
                                              RE::BSTEventSource<RE::TESTopicInfoEvent>* source) override;

    private:
        TopicInfoEventSink() = default;
        TopicInfoEventSink(const TopicInfoEventSink&) = delete;
        TopicInfoEventSink(TopicInfoEventSink&&) = delete;
        TopicInfoEventSink& operator=(const TopicInfoEventSink&) = delete;
        TopicInfoEventSink& operator=(TopicInfoEventSink&&) = delete;
    };

}  // namespace MARAS
