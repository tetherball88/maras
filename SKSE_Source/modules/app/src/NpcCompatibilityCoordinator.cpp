#include "maras/app/NpcCompatibilityCoordinator.h"

#include "maras/app/AppContext.h"
#include "maras/app/LineageUseCases.h"
#include "maras/engine/ActorService.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FactionReconciler.h"
#include "maras/engine/GlobalVarReconciler.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/StringUtils.h"
#include "maras/state/WorldStore.h"

#include <algorithm>
#include <unordered_set>

namespace MARAS::App {

    namespace {

        [[nodiscard]] RE::FormID ResolveRefForCompatibility(RE::FormID npcOrBaseId) {
            if (npcOrBaseId == 0) {
                return 0;
            }
            if (const RE::FormID refId = SpatialWorldIndex::GetSingleton().GetRefID(npcOrBaseId); refId != 0) {
                return refId;
            }
            return npcOrBaseId;
        }

        [[nodiscard]] bool HasReachedMarriageForActor(
            const State::WorldStateSnapshot& snap,
            RE::FormID baseId,
            RE::FormID refId) noexcept {
            if (refId != 0 &&
                Domain::Relationships::HasReachedPlayerMarriageLifecycle(snap, Foundation::ActorId{ refId })) {
                return true;
            }
            if (baseId != 0 && baseId != refId &&
                Domain::Relationships::HasReachedPlayerMarriageLifecycle(snap, Foundation::ActorId{ baseId })) {
                return true;
            }
            return false;
        }

    }  // namespace

    NpcCompatibilityCoordinator& NpcCompatibilityCoordinator::GetSingleton() {
        static NpcCompatibilityCoordinator instance;
        return instance;
    }

    bool NpcCompatibilityCoordinator::IsProposalIgnoredForPlayer(
        RE::FormID npcId,
        const State::WorldStateSnapshot& snap) const {
        if (npcId == 0 || npcId == Foundation::kPlayerRefRawId || npcId == Foundation::kPlayerBaseRawId) {
            return false;
        }
        const RE::FormID refId = ResolveRefForCompatibility(npcId);
        const RE::FormID baseId = Engine::NpcCompatibilityService::ResolveBaseFormID(refId);
        const bool reachedMarriage = HasReachedMarriageForActor(snap, baseId, refId);
        return Engine::NpcCompatibilityService::GetSingleton().IsProposalIgnored(
            baseId != 0 ? baseId : refId, reachedMarriage);
    }

    bool NpcCompatibilityCoordinator::IsProposalIgnoredForPlayer(RE::FormID npcId) const {
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        return snap && IsProposalIgnoredForPlayer(npcId, *snap);
    }

    Engine::NpcCompatibilityResolvedView NpcCompatibilityCoordinator::ResolveNpcView(RE::FormID npcOrBaseId) const {
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        const RE::FormID refId = ResolveRefForCompatibility(npcOrBaseId);
        const RE::FormID baseId = Engine::NpcCompatibilityService::ResolveBaseFormID(npcOrBaseId);
        const bool reachedMarriage = snap && HasReachedMarriageForActor(*snap, baseId, refId);
        return Engine::NpcCompatibilityService::GetSingleton().ResolveNpcView(
            baseId != 0 ? baseId : npcOrBaseId, reachedMarriage);
    }

    void NpcCompatibilityCoordinator::ReconcileAllKeywordsOnLoad() const {
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        Engine::NpcCompatibilityService::GetSingleton().ReconcileAllKeywordsOnLoad(
            [&snap](RE::FormID baseId, RE::FormID refId) {
                return snap && HasReachedMarriageForActor(*snap, baseId, refId);
            });
    }

    bool NpcCompatibilityCoordinator::SetAutoSetting(std::string_view key, bool enabled) {
        if (!Engine::NpcCompatibilityService::GetSingleton().SetAutoSetting(key, enabled)) {
            return false;
        }
        MARAS_LOG_INFO("[NpcCompatibilityCoordinator] Updated auto setting '{}' = {}", key, enabled);
        ReconcileAllKeywordsOnLoad();
        auto& ui = GetUiBridgeGateway();
        if (ui.IsDashboardOpen()) {
            ui.SendCompatibilityData();
        }
        return true;
    }

    bool NpcCompatibilityCoordinator::SetNpcFlagOverride(
        RE::FormID npcOrBaseId,
        std::string_view flagName,
        Domain::Relationships::TriStateOverride value) {
        auto& svc = Engine::NpcCompatibilityService::GetSingleton();
        const RE::FormID baseId = Engine::NpcCompatibilityService::ResolveBaseFormID(npcOrBaseId);
        if (baseId == 0) {
            return false;
        }
        if (!svc.SetNpcFlagOverride(baseId, flagName, value)) {
            return false;
        }

        const auto view = ResolveNpcView(baseId);
        svc.ApplyKeywordsOnMainThread(baseId, view.effective);

        const RE::FormID refId = view.refFormID != 0 ? view.refFormID : npcOrBaseId;
        if (refId != 0 && refId != baseId) {
            FactionReconciler::GetSingleton().ReconcileActor(refId);
        }

        MARAS_LOG_INFO("[NpcCompatibilityCoordinator] Set {} = {} for {} ({:08X} / base {:08X})",
                       flagName,
                       Domain::Relationships::TriStateOverrideToString(value),
                       view.displayName,
                       refId,
                       baseId);

        auto& ui = GetUiBridgeGateway();
        if (ui.IsDashboardOpen()) {
            ui.SendCompatibilityData();
            if (refId != 0) {
                ui.SendNPCDetail(refId);
            }
        }
        return true;
    }

    bool NpcCompatibilityCoordinator::ResetNpcOverrides(RE::FormID npcOrBaseId) {
        auto& svc = Engine::NpcCompatibilityService::GetSingleton();
        const RE::FormID baseId = Engine::NpcCompatibilityService::ResolveBaseFormID(npcOrBaseId);
        if (baseId == 0) {
            return false;
        }
        if (!svc.ResetNpcOverrides(baseId)) {
            return false;
        }

        const auto view = ResolveNpcView(baseId);
        svc.ApplyKeywordsOnMainThread(baseId, view.effective);

        const RE::FormID refId = view.refFormID != 0 ? view.refFormID : npcOrBaseId;
        if (refId != 0 && refId != baseId) {
            FactionReconciler::GetSingleton().ReconcileActor(refId);
        }

        MARAS_LOG_INFO("[NpcCompatibilityCoordinator] Reset compatibility overrides for {} ({:08X} / base {:08X})",
                       view.displayName, refId, baseId);

        auto& ui = GetUiBridgeGateway();
        if (ui.IsDashboardOpen()) {
            ui.SendCompatibilityData();
            if (refId != 0) {
                ui.SendNPCDetail(refId);
            }
        }
        return true;
    }

    bool NpcCompatibilityCoordinator::SetQuestRuleEnabled(const std::string& ruleKey, bool enabled) {
        if (!Engine::NpcCompatibilityService::GetSingleton().SetQuestRuleEnabled(ruleKey, enabled)) {
            return false;
        }
        MARAS_LOG_INFO("[NpcCompatibilityCoordinator] Quest rule '{}' enabled = {}", ruleKey, enabled);
        auto& ui = GetUiBridgeGateway();
        if (ui.IsDashboardOpen()) {
            ui.SendCompatibilityData();
        }
        return true;
    }

    std::vector<CompletedCustomMarriageCandidate> NpcCompatibilityCoordinator::CollectCompletedCustomMarriages(
        bool includeDisabled) const {
        std::vector<CompletedCustomMarriageCandidate> out;
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap) {
            return out;
        }

        auto& qm = QuestEventManager::GetSingleton();
        auto& compatSvc = Engine::NpcCompatibilityService::GetSingleton();
        auto& idx = SpatialWorldIndex::GetSingleton();
        auto& lineage = LineageUseCases::GetSingleton();
        std::unordered_set<RE::FormID> seenNpcRefs;

        for (const auto& cfg : qm.GetAllConfigs()) {
            if (!includeDisabled && compatSvc.IsQuestRuleDisabled(cfg.ruleKey)) {
                continue;
            }
            auto* quest = RE::TESForm::LookupByID<RE::TESQuest>(cfg.questFormID);
            if (!quest || quest->IsDeleted()) {
                continue;
            }

            auto tryCollectMarriageCommands = [&](const std::vector<QuestCommand>& cmds,
                                                  std::uint16_t stage,
                                                  bool isGlobal,
                                                  RE::FormID globalFormID) {
                for (const auto& cmd : cmds) {
                    if (!Foundation::StringUtils::CaseInsensitiveEquals(cmd.commandType, "promoteToStatus") ||
                        !Foundation::StringUtils::CaseInsensitiveEquals(cmd.argument, "married")) {
                        continue;
                    }
                    const RE::FormID npcId = qm.ResolveNPC(cmd.npcSpecifier, quest, /*quiet=*/true);
                    if (npcId == 0 || npcId == Foundation::kPlayerRefRawId || !seenNpcRefs.insert(npcId).second) {
                        continue;
                    }
                    if (!Domain::Relationships::CanRetroactivelySyncQuestMarriage(*snap, Foundation::ActorId{ npcId })) {
                        continue;
                    }
                    if (lineage.IsDeceased(npcId)) {
                        continue;
                    }
                    if (auto* liveActor = RE::TESForm::LookupByID<RE::Actor>(npcId);
                        liveActor && (liveActor->IsDead() || liveActor->IsDeleted())) {
                        continue;
                    }

                    CompletedCustomMarriageCandidate cand{};
                    cand.questFormID = cfg.questFormID;
                    cand.stage = stage;
                    cand.isGlobalTrigger = isGlobal;
                    cand.globalFormID = globalFormID;
                    cand.npcRefID = npcId;
                    cand.npcBaseID = Engine::NpcCompatibilityService::ResolveBaseFormID(npcId);
                    cand.npcName = idx.GetName(npcId);
                    if (cand.npcName.empty()) {
                        cand.npcName = ActorSvc::GetName(npcId);
                    }
                    cand.pluginName = cfg.pluginName;
                    cand.questName = (quest->GetName() && quest->GetName()[0] != '\0')
                        ? std::string(quest->GetName())
                        : (quest->GetFormEditorID() ? std::string(quest->GetFormEditorID()) : cfg.comment);
                    cand.ruleKey = cfg.ruleKey;
                    cand.command = cmd;
                    out.push_back(std::move(cand));
                }
            };

            std::vector<std::uint16_t> sortedStages;
            sortedStages.reserve(cfg.onStageChangeCommands.size());
            for (const auto& [stage, _] : cfg.onStageChangeCommands) {
                sortedStages.push_back(stage);
            }
            std::sort(sortedStages.begin(), sortedStages.end());

            for (const std::uint16_t stage : sortedStages) {
                if (!QuestEventManager::IsQuestStageDone(quest, stage)) {
                    continue;
                }
                tryCollectMarriageCommands(cfg.onStageChangeCommands.at(stage), stage, false, 0);
            }

            for (const auto& gt : cfg.onGlobalTriggers) {
                if (!QuestEventManager::IsGlobalTriggerMet(gt)) {
                    continue;
                }
                tryCollectMarriageCommands(gt.commands, 0, true, gt.globalFormID);
            }
        }

        return out;
    }

    std::size_t NpcCompatibilityCoordinator::SyncCompletedCustomMarriagesOnLoad() {
        const auto candidates = CollectCompletedCustomMarriages(false);
        if (candidates.empty()) {
            return 0;
        }

        auto& qm = QuestEventManager::GetSingleton();
        ScopedMemorySuppression suppressMemories;
        std::size_t synced = 0;

        for (const auto& cand : candidates) {
            auto* quest = RE::TESForm::LookupByID<RE::TESQuest>(cand.questFormID);
            if (!quest || quest->IsDeleted()) {
                continue;
            }
            if (qm.ExecuteCommandNow(cand.command, quest, "retroactiveLoadSync")) {
                ++synced;
                if (cand.isGlobalTrigger) {
                    MARAS_LOG_INFO(
                        "[NpcCompatibilityCoordinator] Retroactively promoted {} ({:08X}) to Married from global {:08X} on quest '{}' ({:08X})",
                        cand.npcName, cand.npcRefID, cand.globalFormID, cand.questName, cand.questFormID);
                } else {
                    MARAS_LOG_INFO(
                        "[NpcCompatibilityCoordinator] Retroactively promoted {} ({:08X}) to Married from completed quest '{}' ({:08X}) stage {}",
                        cand.npcName, cand.npcRefID, cand.questName, cand.questFormID, cand.stage);
                }
            }
        }

        if (synced > 0) {
            ReconcileAllKeywordsOnLoad();
            GlobalVarReconciler::GetSingleton().ReconcileGlobals();
            auto& ui = GetUiBridgeGateway();
            if (ui.IsDashboardOpen()) {
                ui.SendOverviewData();
                ui.SendCompatibilityData();
            }
        }
        return synced;
    }

    std::size_t NpcCompatibilityCoordinator::SyncTriggeredGlobalMarriagesLive() {
        auto& qm = QuestEventManager::GetSingleton();
        if (!qm.HasAnyGlobalTriggers()) {
            return 0;
        }
        const auto candidates = CollectCompletedCustomMarriages(false);
        std::size_t synced = 0;
        for (const auto& cand : candidates) {
            if (!cand.isGlobalTrigger) {
                continue;
            }
            auto* quest = RE::TESForm::LookupByID<RE::TESQuest>(cand.questFormID);
            if (!quest || quest->IsDeleted()) {
                continue;
            }
            if (qm.ExecuteCommandNow(cand.command, quest, "liveGlobalTrigger")) {
                ++synced;
                MARAS_LOG_INFO(
                    "[NpcCompatibilityCoordinator] Promoted {} ({:08X}) to Married from live global {:08X} on quest '{}' ({:08X})",
                    cand.npcName, cand.npcRefID, cand.globalFormID, cand.questName, cand.questFormID);
            }
        }
        if (synced > 0) {
            ReconcileAllKeywordsOnLoad();
            GlobalVarReconciler::GetSingleton().ReconcileGlobals();
            auto& ui = GetUiBridgeGateway();
            if (ui.IsDashboardOpen()) {
                ui.SendOverviewData();
                ui.SendNPCList();
                ui.SendCompatibilityData();
            }
        }
        return synced;
    }

    bool NpcCompatibilityCoordinator::SyncQuestEventNow(RE::FormID questFormID, std::uint16_t stage) {
        auto& qm = QuestEventManager::GetSingleton();
        const auto* cfg = qm.GetConfigForQuest(questFormID);
        if (!cfg) {
            return false;
        }
        const auto stageIt = cfg->onStageChangeCommands.find(stage);
        if (stageIt == cfg->onStageChangeCommands.end() || stageIt->second.empty()) {
            return false;
        }
        auto* quest = RE::TESForm::LookupByID<RE::TESQuest>(questFormID);
        if (!quest || quest->IsDeleted() || !QuestEventManager::IsQuestStageDone(quest, stage)) {
            return false;
        }

        bool anyOk = false;
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        for (const auto& cmd : stageIt->second) {
            const RE::FormID npcId = qm.ResolveNPC(cmd.npcSpecifier, quest);
            if (npcId == 0 || LineageUseCases::GetSingleton().IsDeceased(npcId)) {
                continue;
            }
            if (snap &&
                Foundation::StringUtils::CaseInsensitiveEquals(cmd.commandType, "promoteToStatus") &&
                Foundation::StringUtils::CaseInsensitiveEquals(cmd.argument, "married") &&
                snap->relationships->GetStatus(Foundation::ActorId{ npcId }, Foundation::ActorId::Player()) ==
                    Foundation::RelationshipStatus::Married) {
                continue;
            }
            if (qm.ExecuteCommandNow(cmd, quest, "manualDashboardSync")) {
                anyOk = true;
            }
        }

        if (anyOk) {
            ReconcileAllKeywordsOnLoad();
            GlobalVarReconciler::GetSingleton().ReconcileGlobals();
            auto& ui = GetUiBridgeGateway();
            if (ui.IsDashboardOpen()) {
                ui.SendOverviewData();
                ui.SendNPCList();
                ui.SendCompatibilityData();
            }
        }
        return anyOk;
    }

    bool NpcCompatibilityCoordinator::SyncGlobalQuestEventNow(RE::FormID questFormID) {
        auto& qm = QuestEventManager::GetSingleton();
        const auto* cfg = qm.GetConfigForQuest(questFormID);
        if (!cfg || cfg->onGlobalTriggers.empty()) {
            return false;
        }
        auto* quest = RE::TESForm::LookupByID<RE::TESQuest>(questFormID);
        if (!quest || quest->IsDeleted()) {
            return false;
        }

        bool anyOk = false;
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        for (const auto& gt : cfg->onGlobalTriggers) {
            if (!QuestEventManager::IsGlobalTriggerMet(gt)) {
                continue;
            }
            for (const auto& cmd : gt.commands) {
                const RE::FormID npcId = qm.ResolveNPC(cmd.npcSpecifier, quest);
                if (npcId == 0 || LineageUseCases::GetSingleton().IsDeceased(npcId)) {
                    continue;
                }
                if (snap &&
                    Foundation::StringUtils::CaseInsensitiveEquals(cmd.commandType, "promoteToStatus") &&
                    Foundation::StringUtils::CaseInsensitiveEquals(cmd.argument, "married") &&
                    snap->relationships->GetStatus(Foundation::ActorId{ npcId }, Foundation::ActorId::Player()) ==
                        Foundation::RelationshipStatus::Married) {
                    continue;
                }
                if (qm.ExecuteCommandNow(cmd, quest, "manualDashboardGlobalSync")) {
                    anyOk = true;
                }
            }
        }

        if (anyOk) {
            ReconcileAllKeywordsOnLoad();
            GlobalVarReconciler::GetSingleton().ReconcileGlobals();
            auto& ui = GetUiBridgeGateway();
            if (ui.IsDashboardOpen()) {
                ui.SendOverviewData();
                ui.SendNPCList();
                ui.SendCompatibilityData();
            }
        }
        return anyOk;
    }

}  // namespace MARAS::App
