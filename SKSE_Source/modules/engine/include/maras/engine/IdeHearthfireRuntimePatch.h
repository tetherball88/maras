#pragma once

#include "RE/Skyrim.h"
#include "maras/state/WorldState.h"

#include <string>
#include <vector>

namespace MARAS::Engine {

    struct IntegrationWarning {
        std::string id{};
        std::string modName{};
        std::vector<std::string> details{};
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
     *    enabling kStoreName on Child001..Child020 and rewriting conditions & prompt tags while
     *    verifying 100% ResponseData backing so .fuz voice paths never break.
     * 3. Splices `OR LocationHasKeyword(LocTypePlayerHouse)` into IDE banter quests gated on
     *    the 5 vanilla walled-city locations (e.g., Serana child banter in Hearthfire/custom homes).
     */
    class IdeHearthfireRuntimePatch {
    public:
        static IdeHearthfireRuntimePatch& GetSingleton();

        IdeHearthfireRuntimePatch(const IdeHearthfireRuntimePatch&) = delete;
        IdeHearthfireRuntimePatch& operator=(const IdeHearthfireRuntimePatch&) = delete;

        bool InitializeAtDataLoaded();
        void SyncPlayerChildCount(const State::WorldStateSnapshot& snap) noexcept;
        void NotifyIfDegradedOnPostLoad();
        void Revert() noexcept;

        [[nodiscard]] bool IsActive() const noexcept { return active_; }
        [[nodiscard]] bool HasWarnings() const noexcept { return !warnings_.empty(); }
        [[nodiscard]] const std::vector<IntegrationWarning>& GetWarnings() const noexcept { return warnings_; }

    private:
        IdeHearthfireRuntimePatch() = default;
        ~IdeHearthfireRuntimePatch() = default;

        bool initialized_{ false };
        bool active_{ false };
        bool notifiedThisSession_{ false };
        RE::TESGlobal* playerChildCountGlobal_{ nullptr };
        std::vector<IntegrationWarning> warnings_{};
    };

}  // namespace MARAS::Engine
