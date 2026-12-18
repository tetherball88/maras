#pragma once

#include "maras/state/PersonalHistoryTable.h"
#include "maras/state/WorldState.h"

#include <RE/Skyrim.h>

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace MARAS::App {

    struct IntimateSceneHistoryInfo {
        std::string framework{};
        std::vector<RE::FormID> allActorIds{};
        std::vector<RE::FormID> victimActorIds{};
        std::vector<std::pair<RE::FormID, RE::FormID>> sexualPairs{};
        bool hadSex{ false };
        std::string locationName{};
    };

    /**
     * Single-responsibility recorder for per-actor personal history entries
     * (affection gains/drains, child milestones, OStim/SexLab intimacy, MARAS-generated memories).
     * Never writes during legacy migration; automatically classifies secrecy for Intrigue Mode.
     */
    class PersonalHistoryRecorder {
    public:
        static void RecordAffectionDelta(
            RE::FormID npcId,
            float delta,
            std::string_view reason,
            std::int16_t resultingScore = -1,
            RE::FormID relatedActorId = 0,
            State::PersonalHistorySecrecy secrecyOverride = State::PersonalHistorySecrecy::Public,
            std::string_view detailText = {});

        static void RecordLifeEvent(
            RE::FormID subjectId,
            std::string_view code,
            RE::FormID relatedActorId = 0,
            std::string_view detailText = {},
            std::string_view secondaryText = {},
            State::PersonalHistorySecrecy secrecyOverride = State::PersonalHistorySecrecy::Public);

        static void RecordLifeEventPair(
            RE::FormID actorA,
            std::string_view codeA,
            std::string_view detailA,
            RE::FormID actorB,
            std::string_view codeB,
            std::string_view detailB,
            State::PersonalHistorySecrecy secrecyOverride = State::PersonalHistorySecrecy::Public);

        static void RecordRomanticMoment(
            RE::FormID npcId,
            std::string_view framework,
            std::string_view locationName = {});

        static void RecordAdultBereavement(
            RE::FormID deceasedId,
            const State::WorldStateSnapshot& preSnap);

        static void RecordChildDeceased(
            const State::ChildRecord& preDeathChild,
            std::string_view resolvedName);

        static void RecordChildMilestone(
            RE::FormID childId,
            std::string_view milestoneCode,
            std::string_view detailText = {},
            std::string_view secondaryText = {},
            RE::FormID extraActorId = 0,
            State::PersonalHistorySecrecy secrecyOverride = State::PersonalHistorySecrecy::Public);

        static void RecordChildCustodyChange(
            RE::FormID childId,
            RE::FormID guardianA,
            RE::FormID guardianB,
            RE::FormID removedOrDeceasedParent,
            std::string_view eventType,
            std::string_view reason = {},
            RE::FormID prevGuardianA = 0,
            RE::FormID prevGuardianB = 0,
            bool hasPrevGuardians = false);

        static void RecordIntimateScene(const IntimateSceneHistoryInfo& info);

        static void RecordMarasMemory(
            RE::FormID actorId,
            std::string_view content,
            std::string_view memoryType,
            std::string_view emotion,
            std::string_view location,
            std::span<const std::uint32_t> relatedActors,
            State::PersonalHistorySecrecy secrecyOverride = State::PersonalHistorySecrecy::Public,
            RE::FormID secrecyRefId = 0);

        static void RemapActorId(RE::FormID oldId, RE::FormID newId);

        [[nodiscard]] static float GetCurrentGameDay() noexcept;
    };

}  // namespace MARAS::App
