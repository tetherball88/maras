#include "maras/engine/AdoptionDialogueRuntimePatch.h"

#include "maras/engine/DeferredActorResolver.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/TaskDispatcher.h"

#include <RE/T/TESCondition.h>
#include <RE/T/TESDataHandler.h>
#include <RE/T/TESTopic.h>
#include <RE/T/TESTopicInfo.h>

#include <array>
#include <cstdint>
#include <unordered_set>

namespace MARAS::Engine {

    namespace {

        constexpr const char* kHearthfiresEsm = "HearthFires.esm";
        constexpr const char* kMarasEsp = "TT_MARAS.esp";
        constexpr RE::FormID kMarasAdoptCustomHomeTopicLocalId = 0x000DD8u;
        constexpr RE::FormID kByohProposeAdoptionTopicLocalId = 0x003D1Au;
        constexpr std::array<RE::FormID, 2> kByohProposeAdoptionInfoLocalIds = {
            0x003E08u,
            0x003E09u,
        };
        // Blocking branch `BYOHRelationshipAdoptableBlocking` (004103 -> 003D5E) fires on
        // BYOHRelationshipAdoptableFaction Rank 0/1 and links only to vanilla 003D18 / 003D1A.
        // Without gating 003D5E on `TTM_PlayerHousesCount == 0` too, Skyrim lets the Blocking
        // branch suppress M.A.R.A.S's TopLevel 000DD8 on Rank-1 custom adoptable children.
        constexpr RE::FormID kByohAdoptableBlockingTopicLocalId = 0x003D5Eu;
        constexpr std::array<RE::FormID, 3> kByohAdoptableBlockingInfoLocalIds = {
            0x003DC2u,
            0x003DC3u,
            0x003DC4u,
        };

        [[nodiscard]] bool HasZeroHouseGlobalCondition(
            const RE::TESTopicInfo* info,
            const RE::TESGlobal* playerHousesGlobal) noexcept {
            if (!info || !playerHousesGlobal) {
                return false;
            }
            for (const auto* item = info->objConditions.head; item != nullptr; item = item->next) {
                if (item->data.functionData.function.get() == RE::FUNCTION_DATA::FunctionID::kGetGlobalValue &&
                    item->data.functionData.params[0] == playerHousesGlobal) {
                    return true;
                }
            }
            return false;
        }

        [[nodiscard]] bool PrependZeroHouseGlobalCondition(
            RE::TESTopicInfo* info,
            RE::TESGlobal* playerHousesGlobal) {
            if (!info || !playerHousesGlobal || HasZeroHouseGlobalCondition(info, playerHousesGlobal)) {
                return false;
            }

            // Prepend (AND) to head so trailing OR-flagged conditions on vanilla 003E08/003E09
            // (e.g. GetFactionRank == 1 OR 3 OR 11 OR 13) never absorb our gate into an OR chain.
            auto* cond = new RE::TESConditionItem();
            cond->data.object = RE::CONDITIONITEMOBJECT::kSelf;
            cond->data.functionData.function = RE::FUNCTION_DATA::FunctionID::kGetGlobalValue;
            cond->data.functionData.params[0] = playerHousesGlobal;
            cond->data.functionData.params[1] = nullptr;
            cond->data.flags.global = false;
            cond->data.flags.opCode = RE::CONDITION_ITEM_DATA::OpCode::kEqualTo;
            cond->data.flags.isOR = false;
            cond->data.comparisonValue.f = 0.0f;
            cond->next = info->objConditions.head;
            info->objConditions.head = cond;
            return true;
        }

    }  // namespace

    AdoptionDialogueRuntimePatch& AdoptionDialogueRuntimePatch::GetSingleton() {
        static AdoptionDialogueRuntimePatch instance;
        return instance;
    }

    bool AdoptionDialogueRuntimePatch::InitializeAtDataLoaded() {
        const std::size_t patched = SyncVanillaProposeAdoptionInfos("DataLoaded");
        return patched > 0;
    }

    void AdoptionDialogueRuntimePatch::OnPostLoadGame() {
        if (!DeferredActorResolver::GetSingleton().IsOnMainThread()) {
            MARAS::AddCurrentEpochTask("AdoptionDialogueRuntimePatch::OnPostLoadGame", []() {
                AdoptionDialogueRuntimePatch::GetSingleton().OnPostLoadGame();
            });
            return;
        }
        (void)SyncVanillaProposeAdoptionInfos("PostLoadGame");
    }

    std::size_t AdoptionDialogueRuntimePatch::SyncVanillaProposeAdoptionInfos(const char* trigger) {
        auto* dataHandler = RE::TESDataHandler::GetSingleton();
        auto* playerHousesGlobal = FormCache::GetSingleton().GetPlayerHousesCount();
        if (!dataHandler || !playerHousesGlobal) {
            MARAS_LOG_WARN(
                "[AdoptionDialogueRuntimePatch] Skipping {} sync (dataHandler={}, playerHousesGlobal={})",
                trigger,
                dataHandler != nullptr,
                playerHousesGlobal != nullptr);
            return 0;
        }

        if (!dataHandler->LookupForm<RE::TESTopic>(kMarasAdoptCustomHomeTopicLocalId, kMarasEsp)) {
            MARAS_LOG_WARN(
                "[AdoptionDialogueRuntimePatch] Skipping {} sync: {}|0x{:06X} not found (leaving vanilla adoption dialogue untouched)",
                trigger,
                kMarasEsp,
                kMarasAdoptCustomHomeTopicLocalId);
            return 0;
        }

        auto collectTopicCandidates = [&](RE::FormID topicLocalId,
                                          auto const& fallbackInfoLocalIds,
                                          std::unordered_set<RE::TESTopicInfo*>& out) {
            if (auto* topic = dataHandler->LookupForm<RE::TESTopic>(topicLocalId, kHearthfiresEsm)) {
                if (topic->topicInfos && topic->numTopicInfos > 0) {
                    for (std::uint32_t i = 0; i < topic->numTopicInfos; ++i) {
                        if (auto* info = topic->topicInfos[i]) {
                            out.insert(info);
                        }
                    }
                }
            }
            for (const RE::FormID localId : fallbackInfoLocalIds) {
                if (auto* info = dataHandler->LookupForm<RE::TESTopicInfo>(localId, kHearthfiresEsm)) {
                    out.insert(info);
                }
            }
        };

        std::unordered_set<RE::TESTopicInfo*> proposeCandidates;
        collectTopicCandidates(kByohProposeAdoptionTopicLocalId, kByohProposeAdoptionInfoLocalIds, proposeCandidates);

        std::unordered_set<RE::TESTopicInfo*> blockingCandidates;
        collectTopicCandidates(kByohAdoptableBlockingTopicLocalId, kByohAdoptableBlockingInfoLocalIds, blockingCandidates);

        std::size_t proposePatched = 0;
        for (auto* info : proposeCandidates) {
            if (PrependZeroHouseGlobalCondition(info, playerHousesGlobal)) {
                ++proposePatched;
            }
        }

        std::size_t blockingPatched = 0;
        for (auto* info : blockingCandidates) {
            if (PrependZeroHouseGlobalCondition(info, playerHousesGlobal)) {
                ++blockingPatched;
            }
        }

        const std::size_t patched = proposePatched + blockingPatched;
        if (patched > 0) {
            MARAS_LOG_INFO(
                "[AdoptionDialogueRuntimePatch] Patched {} Hearthfire adoption info(s) at {} (propose={}, blocking={}, global={:08X})",
                patched,
                trigger,
                proposePatched,
                blockingPatched,
                playerHousesGlobal->GetFormID());
        } else {
            MARAS_LOG_DEBUG(
                "[AdoptionDialogueRuntimePatch] {} sync complete ({} propose + {} blocking candidate info(s) already patched)",
                trigger,
                proposeCandidates.size(),
                blockingCandidates.size());
        }
        return patched;
    }

}  // namespace MARAS::Engine
