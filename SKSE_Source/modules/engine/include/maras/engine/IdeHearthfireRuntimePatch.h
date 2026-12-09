#pragma once

#include "RE/Skyrim.h"
#include "maras/state/WorldState.h"

#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace MARAS::Engine {

    struct IntegrationWarning {
        std::string id{};
        std::string modName{};
        std::vector<std::string> details{};
    };

    struct IdeHearthfireBranchProbe {
        std::uint32_t originalChildSlot{ 0 };
        std::uint32_t activeSandboxAliasId{ 0 };
        std::string lastAppliedPrompt{};
        std::size_t slotBindingCount{ 0 };
        std::size_t distinctSlotCount{ 0 };
        std::size_t distinctBoundAliasCount{ 0 };
        bool audioVerified{ false };
        bool rolledBack{ false };
    };

    struct IdeHearthfireSanityProbe {
        bool modLoaded{ false };
        bool patchActive{ false };
        std::size_t warningCount{ 0 };
        float playerChildCountGlobalValue{ -1.0f };
        std::size_t ideQuestCount{ 0 };
        std::size_t ideOwnedTopicCount{ 0 };
        std::size_t patch1ScannedInfoCount{ 0 };
        std::size_t reparentedBranchCount{ 0 };
        std::size_t patchedBranchInfoCount{ 0 };
        std::size_t rotationCursor{ 0 };
        std::vector<IdeHearthfireBranchProbe> branches{};
    };

    /**
     * Future-update-safe in-memory runtime patcher for IDE Hearthfire.esp.
     *
     * Runs once at kDataLoaded when IDE Hearthfire.esp is present (no-op otherwise) without
     * modifying either .esp or requiring a separate compatibility patch plugin:
     * 1. Replaces `GetVMQuestVariable(BYOHRelationshipAdoption, "::numChildrenAdopted_var")`
     *    on IDE-owned quests/topics (e.g., Serana's aaHFOtherHello) with an unregistered
     *    runtime TESGlobal synced to M.A.R.A.S's living household child count.
     * 2. Re-parents SharedInfo-backed IDE dialogue branches attached to BYOHRelationshipAdoption
     *    (e.g., Aela/Aranea/Rayya "How's <Child> doing?") onto TTM_ChildrenSandbox (0x2BC),
     *    enabling kStoreName on Child001..Child020 and rewriting prompt tags at kDataLoaded.
     *    Because Skyrim lazy-loads CUST topicInfos from firstFileOffset when the owning quest
     *    starts or loads, condition rewriting and ResponseData audio verification run dynamically
     *    on post-load and whenever TTM_ChildrenSandbox starts (rolling back cleanly if a future
     *    update ever adds non-SharedInfo direct audio).
     * 3. Splices `OR LocationHasKeyword(LocTypePlayerHouse)` into IDE banter quests gated on
     *    the 5 vanilla walled-city locations (e.g., Serana child banter in Hearthfire/custom homes).
     */
    class IdeHearthfireRuntimePatch final : public RE::BSTEventSink<RE::TESQuestStartStopEvent> {
    public:
        static IdeHearthfireRuntimePatch& GetSingleton();

        IdeHearthfireRuntimePatch(const IdeHearthfireRuntimePatch&) = delete;
        IdeHearthfireRuntimePatch& operator=(const IdeHearthfireRuntimePatch&) = delete;

        bool InitializeAtDataLoaded();
        void SyncPlayerChildCount(const State::WorldStateSnapshot& snap) noexcept;
        void RefreshActiveHouseChildBindings(bool advanceRotation);
        void OnDialogueClosed();
        void OnPostLoadGame();
        void NotifyIfDegradedOnPostLoad();
        void Revert() noexcept;

        RE::BSEventNotifyControl ProcessEvent(
            const RE::TESQuestStartStopEvent* a_event,
            RE::BSTEventSource<RE::TESQuestStartStopEvent>* a_eventSource) override;

        [[nodiscard]] bool IsActive() const noexcept { return active_; }
        [[nodiscard]] bool HasWarnings() const {
            std::lock_guard lock(mutex_);
            return !warnings_.empty();
        }
        [[nodiscard]] std::vector<IntegrationWarning> GetWarnings() const {
            std::lock_guard lock(mutex_);
            return warnings_;
        }
        [[nodiscard]] IdeHearthfireSanityProbe GetSanityProbe() const;

    private:
        struct ChildSlotConditionBinding {
            const RE::TESTopicInfo* ownerInfo{ nullptr };
            RE::TESConditionItem* item{ nullptr };
            std::uint32_t originalByohSlot{ 0 };
        };

        struct ReparentedBranchRecord {
            RE::BGSDialogueBranch* branch{ nullptr };
            RE::BSTArray<RE::TESTopic*>* topicsArr{ nullptr };
            std::uint32_t originalChildSlot{ 0 };
            std::uint32_t defaultSandboxAliasId{ 0 };
            std::uint32_t activeSandboxAliasId{ 0 };
            std::string originalPrompt{};
            std::string lastAppliedPrompt{};
            std::vector<ChildSlotConditionBinding> slotConditionBindings{};
            bool audioVerified{ false };
            bool rolledBack{ false };
        };

        IdeHearthfireRuntimePatch() = default;
        ~IdeHearthfireRuntimePatch() override = default;

        bool SyncIdeOwnedTopicInfos(const char* trigger);
        bool SyncReparentedBranchTopicInfos(const char* trigger);
        void RefreshActiveHouseChildBindingsOnMainThread(bool advanceRotation);
        void RollbackBranchToByoh(ReparentedBranchRecord& rec, const std::string& warningDetail);
        void AppendWarningLocked(std::string detail);

        mutable std::mutex mutex_{};
        bool initialized_{ false };
        bool active_{ false };
        bool notifiedThisSession_{ false };

        const RE::TESFile* ideFile_{ nullptr };
        RE::TESGlobal* playerChildCountGlobal_{ nullptr };
        RE::TESQuest* byohAdoptionQuest_{ nullptr };
        RE::TESQuest* sandboxQuest_{ nullptr };
        RE::TESFaction* playerMarriedFaction_{ nullptr };
        RE::TESFaction* trackedFaction_{ nullptr };

        std::uint32_t byohSpouseAliasId_{ 1u };
        std::uint32_t byohHomeLocAliasId_{ 24u };
        std::size_t childRotationCursor_{ 0 };
        std::unordered_map<std::uint32_t, std::uint32_t> byohChildAliasToSlot_{};
        std::unordered_map<std::uint32_t, std::uint32_t> sandboxSlotToAliasId_{};

        std::unordered_set<RE::FormID> ideQuestIds_{};
        std::vector<RE::TESTopic*> ideOwnedTopics_{};
        std::unordered_map<const RE::TESTopicInfo*, const RE::TESConditionItem*> patch1ScannedInfoHeads_{};

        std::vector<ReparentedBranchRecord> reparentedBranches_{};
        std::unordered_map<const RE::TESTopicInfo*, const RE::TESConditionItem*> patchedInfoHeads_{};
        std::vector<IntegrationWarning> warnings_{};
    };

}  // namespace MARAS::Engine
