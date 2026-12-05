#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace MARAS::Domain::Agency {

    /// Built-in EditorID exclusion check (expects lowercase `lowerEdid`).
    /// Returns a diagnostic reason string when excluded, or empty `string_view` when allowed.
    [[nodiscard]] std::string_view GetBuiltinExcludedEditorIdReason(std::string_view lowerEdid) noexcept;

    /// Built-in display-name exclusion check for technical placeholders, test NPCs, and ghosts/shades
    /// (expects lowercase `lowerName`). Returns a reason string when excluded, or empty when allowed.
    [[nodiscard]] std::string_view GetBuiltinExcludedNameReason(std::string_view lowerName) noexcept;

    /// Returns true if a cell's lowercase EditorID or display name identifies a developer/holding/cleanup cell
    /// (`QASmoke`, `WIDeadBodyCleanupCell`, `Warehouse*`, `AAADeleteWhenDone*`, `*HoldingCell*`,
    /// `"holding cell"`, `"*debug room*"`, `"you're not supposed to be here"`, etc.).
    [[nodiscard]] bool IsHoldingOrDevCell(
        std::string_view lowerCellEdid,
        std::string_view lowerCellName) noexcept;

    struct NpcRaceCandidateInput {
        std::uint32_t raceFormId{ 0 };
        bool isMannequin{ false };
        bool hasNonHumanoidActorType{ false };  // ActorTypeCreature / Ghost / Animal / Dragon / Dwarven
        bool allowsPcDialogue{ true };
    };

    /// Built-in race filter for NPC index candidacy (evaluated after `[Include]` overrides).
    /// Returns a diagnostic reason string when excluded, or empty when allowed.
    /// Leaves Daedra races allowed and exempts vanilla `ElderRaceVampire` (`0x000A82BA`),
    /// which omits `kAllowPCDialogue` in `Skyrim.esm`.
    [[nodiscard]] std::string_view GetBuiltinExcludedRaceReason(
        const NpcRaceCandidateInput& in) noexcept;

    /// Returns true if `voiceTypeFormId` is one of the 15 vanilla `Skyrim.esm` Daedric Prince
    /// `BGSVoiceType` records (used by vanilla and mod invisible/statue Daedric voice emitters).
    [[nodiscard]] bool IsVanillaDaedricVoiceType(std::uint32_t voiceTypeFormId) noexcept;

    struct MatchmakingRosterCandidateInput {
        bool isNull{ false };
        bool isPlayer{ false };
        bool isUnknownFather{ false };
        bool isSyntheticChild{ false };
        bool isDeceased{ false };
        bool isChild{ false };
        bool isDead{ false };
        bool isDeleted{ false };
        bool isDisabled{ false };
        bool isSummonable{ false };
        bool isInHoldingCell{ false };
        bool isRegistered{ false };
        bool isVeryAggressiveOrFrenzied{ false };
        bool isValidFallback{ true };
    };

    /// Pure eligibility gate for world-adult matchmaking candidates (scheduled, manual, dice-roll, validation).
    /// Blocks disabled/summonable/holding-cell actors unconditionally and blocks feral/attack-on-sight
    /// (`kVeryAggressive` / `kFrenzied`) actors unless already registered in MARAS.
    [[nodiscard]] bool IsCandidateEligibleForMatchmakingRoster(
        const MatchmakingRosterCandidateInput& in) noexcept;

    struct MatchmakingRosterDedupKey {
        std::string nameLower{};
        std::uint32_t refFormID{ 0 };
        bool isRegistered{ false };
        bool isLoaded{ false };
    };

    /// Deduplicates candidates sharing an identical lowercase display name for LLM roster prompts.
    /// Preserves first-seen order of distinct names and selects the best entry per name by
    /// priority: `isRegistered` > `isLoaded` > lowest `refFormID`.
    [[nodiscard]] std::vector<std::size_t> DeduplicateMatchmakingRosterIndices(
        std::span<const MatchmakingRosterDedupKey> candidates);

}  // namespace MARAS::Domain::Agency
