#include "maras/domain/agency/NpcCandidateRules.h"

#include <unordered_map>

namespace MARAS::Domain::Agency {

    namespace {

        [[nodiscard]] bool IsBetterDedupCandidate(
            const MatchmakingRosterDedupKey& candidate,
            const MatchmakingRosterDedupKey& currentBest) noexcept {
            if (candidate.isRegistered != currentBest.isRegistered) {
                return candidate.isRegistered;
            }
            if (candidate.isLoaded != currentBest.isLoaded) {
                return candidate.isLoaded;
            }
            return candidate.refFormID < currentBest.refFormID;
        }

    }  // namespace

    std::string_view GetBuiltinExcludedEditorIdReason(std::string_view lowerEdid) noexcept {
        if (lowerEdid.empty()) {
            return {};
        }
        if (lowerEdid.find("clone") != std::string_view::npos) {
            return "CloneEditorID";
        }
        if (lowerEdid.find("dead") != std::string_view::npos ||
            lowerEdid.find("corpse") != std::string_view::npos) {
            return "DeadEditorID";
        }
        if (lowerEdid.find("placeholder") != std::string_view::npos) {
            return "PlaceholderEditorID";
        }
        if (lowerEdid.find("dummy") != std::string_view::npos) {
            return "DummyEditorID";
        }
        return {};
    }

    std::string_view GetBuiltinExcludedNameReason(std::string_view lowerName) noexcept {
        if (lowerName.empty()) {
            return {};
        }
        if (lowerName.find("placeholder") != std::string_view::npos) {
            return "PlaceholderName";
        }
        if (lowerName == "test" ||
            lowerName.starts_with("test ") ||
            lowerName.starts_with("test-") ||
            lowerName.ends_with(" test") ||
            lowerName.ends_with("-test") ||
            lowerName.find(" test ") != std::string_view::npos ||
            lowerName.find(" test-") != std::string_view::npos ||
            lowerName.find("-test ") != std::string_view::npos ||
            lowerName.find("-test-") != std::string_view::npos) {
            return "TestNpcName";
        }
        if (lowerName == "ghost" ||
            lowerName == "ghostly vision" ||
            lowerName.starts_with("ghost of ") ||
            lowerName.ends_with(" ghost") ||
            lowerName.ends_with("'s shade")) {
            return "GhostOrShadeName";
        }
        return {};
    }

    bool IsHoldingOrDevCell(
        std::string_view lowerCellEdid,
        std::string_view lowerCellName) noexcept {
        if (!lowerCellEdid.empty()) {
            if (lowerCellEdid == "qasmoke" ||
                lowerCellEdid == "wideadbodycleanupcell" ||
                lowerCellEdid == "defaultholdingcell" ||
                lowerCellEdid.starts_with("warehouse") ||
                lowerCellEdid.starts_with("aaadeletewhendone") ||
                lowerCellEdid.find("holdingcell") != std::string_view::npos ||
                lowerCellEdid.find("cleanupcell") != std::string_view::npos) {
                return true;
            }
        }
        if (!lowerCellName.empty()) {
            if (lowerCellName == "you're not supposed to be here" ||
                lowerCellName == "dead body cleanup cell" ||
                lowerCellName == "holding cell" ||
                lowerCellName.find("debug room") != std::string_view::npos) {
                return true;
            }
        }
        return false;
    }

    std::string_view GetBuiltinExcludedRaceReason(const NpcRaceCandidateInput& in) noexcept {
        constexpr std::uint32_t kInvisibleRaceFormId = 0x00071E6Au;
        constexpr std::uint32_t kElderRaceVampireFormId = 0x000A82BAu;

        if (in.isMannequin) {
            return "Mannequin";
        }
        if (in.raceFormId == kInvisibleRaceFormId) {
            return "InvisibleRace";
        }
        if (in.hasNonHumanoidActorType) {
            return "NonHumanoidKeyword";
        }
        if (!in.allowsPcDialogue && in.raceFormId != kElderRaceVampireFormId) {
            return "NoPCDialogueRace";
        }
        return {};
    }

    bool IsVanillaDaedricVoiceType(std::uint32_t voiceTypeFormId) noexcept {
        switch (voiceTypeFormId) {
            case 0x0000002Du:  // MaleUniqueMolagBal
            case 0x0000002Eu:  // FemaleUniqueAzura
            case 0x0001CA04u:  // MaleUniqueMehrunesDagon
            case 0x0002422Bu:  // FemaleUniqueBoethiah
            case 0x00028CA4u:  // MaleUniqueClavicusVile
            case 0x00028D8Cu:  // FemaleUniqueMephala
            case 0x00031894u:  // FemaleUniqueNocturnal
            case 0x00035817u:  // MaleUniqueHermaeusMora
            case 0x0003BC2Au:  // MaleUniqueMalacath
            case 0x0004E500u:  // FemaleUniqueMeridia
            case 0x0008797Bu:  // FemaleUniqueNamira
            case 0x00090CF3u:  // MaleUniqueHircine
            case 0x000A8064u:  // MaleUniquePeryite
            case 0x000D87D4u:  // MaleUniqueSheogorath
            case 0x000E16CEu:  // FemaleUniqueVaermina
                return true;
            default:
                return false;
        }
    }

    bool IsCandidateEligibleForMatchmakingRoster(
        const MatchmakingRosterCandidateInput& in) noexcept {
        if (in.isNull || in.isPlayer || in.isUnknownFather || in.isSyntheticChild) {
            return false;
        }
        if (in.isDeceased || in.isChild || in.isDead || in.isDeleted || in.isDisabled) {
            return false;
        }
        if (in.isSummonable || in.isInHoldingCell || !in.isValidFallback) {
            return false;
        }
        if (!in.isRegistered && in.isVeryAggressiveOrFrenzied) {
            return false;
        }
        return true;
    }

    std::vector<std::size_t> DeduplicateMatchmakingRosterIndices(
        std::span<const MatchmakingRosterDedupKey> candidates) {
        std::vector<std::size_t> selected;
        selected.reserve(candidates.size());

        std::unordered_map<std::string_view, std::size_t> nameToSlot;
        nameToSlot.reserve(candidates.size());

        for (std::size_t i = 0; i < candidates.size(); ++i) {
            const auto& cand = candidates[i];
            if (cand.nameLower.empty()) {
                continue;
            }
            const auto [it, inserted] = nameToSlot.emplace(cand.nameLower, selected.size());
            if (inserted) {
                selected.push_back(i);
            } else {
                const std::size_t slot = it->second;
                if (IsBetterDedupCandidate(cand, candidates[selected[slot]])) {
                    selected[slot] = i;
                }
            }
        }
        return selected;
    }

}  // namespace MARAS::Domain::Agency
