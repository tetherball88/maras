#include "maras/domain/lineage/ChildQuestProtectionRules.h"

#include "maras/foundation/StringUtils.h"

namespace MARAS::Domain::Lineage {

    namespace {

        [[nodiscard]] constexpr bool MatchesChildIds(
            std::uint32_t localBaseId,
            std::uint32_t localRefId,
            std::uint32_t expectedBaseLocalId,
            std::uint32_t expectedRefLocalId) noexcept {
            return (localBaseId != 0 && localBaseId == expectedBaseLocalId) ||
                   (localRefId != 0 && localRefId == expectedRefLocalId);
        }

        [[nodiscard]] bool StartsWithCaseInsensitive(std::string_view text, std::string_view prefix) noexcept {
            if (text.size() < prefix.size()) {
                return false;
            }
            return Foundation::StringUtils::CaseInsensitiveEquals(text.substr(0, prefix.size()), prefix);
        }

    }  // namespace

    ChildQuestProtectionResult EvaluateChildQuestProtection(
        bool isOriginSkyrimEsm,
        std::uint32_t localBaseId,
        std::uint32_t localRefId,
        const ChildQuestStateSnapshot& quests,
        std::string_view activeExternalQuestLabel) {
        const std::uint32_t maskedBase = localBaseId & 0x00FFFFFFu;
        const std::uint32_t maskedRef = localRefId & 0x00FFFFFFu;

        if (isOriginSkyrimEsm && (maskedBase != 0 || maskedRef != 0)) {
            if (MatchesChildIds(maskedBase, maskedRef, kBabetteBaseLocalId, kBabetteRefLocalId)) {
                return ChildQuestProtectionResult{
                    .isProtected = true,
                    .isPermanent = true,
                    .code = ChildQuestProtectionReasonCode::BabetteDarkBrotherhood,
                    .questCode = "DarkBrotherhood",
                };
            }
            if (MatchesChildIds(maskedBase, maskedRef, kHelgiBaseLocalId, kHelgiRefLocalId)) {
                return ChildQuestProtectionResult{
                    .isProtected = true,
                    .isPermanent = true,
                    .code = ChildQuestProtectionReasonCode::HelgiLaidToRestSpirit,
                    .questCode = "MS14",
                };
            }
            if (MatchesChildIds(maskedBase, maskedRef, kAventusBaseLocalId, kAventusRefLocalId)) {
                if (!quests.db01Completed) {
                    return ChildQuestProtectionResult{
                        .isProtected = true,
                        .isPermanent = false,
                        .code = ChildQuestProtectionReasonCode::AventusInnocenceLost,
                        .questCode = "DB01",
                    };
                }
            }
            if (MatchesChildIds(maskedBase, maskedRef, kFjotraBaseLocalId, kFjotraRefLocalId)) {
                if (!quests.t01Completed) {
                    return ChildQuestProtectionResult{
                        .isProtected = true,
                        .isPermanent = false,
                        .code = ChildQuestProtectionReasonCode::FjotraHeartOfDibella,
                        .questCode = "T01",
                    };
                }
                if (!quests.allowAdoptFjotraAfterQuest) {
                    return ChildQuestProtectionResult{
                        .isProtected = true,
                        .isPermanent = false,
                        .code = ChildQuestProtectionReasonCode::FjotraSybilOfDibella,
                        .questCode = "T01",
                    };
                }
            }
            if (MatchesChildIds(maskedBase, maskedRef, kNelkirBaseLocalId, kNelkirRefLocalId) ||
                MatchesChildIds(maskedBase, maskedRef, kFrotharBaseLocalId, kFrotharRefLocalId) ||
                MatchesChildIds(maskedBase, maskedRef, kDagnyBaseLocalId, kDagnyRefLocalId)) {
                if (!quests.da08Completed) {
                    return ChildQuestProtectionResult{
                        .isProtected = true,
                        .isPermanent = false,
                        .code = ChildQuestProtectionReasonCode::WhisperingDoorDA08,
                        .questCode = "DA08",
                    };
                }
            }
            if (MatchesChildIds(maskedBase, maskedRef, kHamingBaseLocalId, kHamingRefLocalId)) {
                if (!quests.mq101Completed) {
                    return ChildQuestProtectionResult{
                        .isProtected = true,
                        .isPermanent = false,
                        .code = ChildQuestProtectionReasonCode::HamingUnboundMQ101,
                        .questCode = "MQ101",
                    };
                }
            }
            if (MatchesChildIds(maskedBase, maskedRef, kSvariBaseLocalId, kSvariRefLocalId)) {
                if (!quests.solitudeFreeform03Completed) {
                    return ChildQuestProtectionResult{
                        .isProtected = true,
                        .isPermanent = false,
                        .code = ChildQuestProtectionReasonCode::SvariReturnToGrace,
                        .questCode = "SolitudeFreeform03",
                    };
                }
            }
            if (MatchesChildIds(maskedBase, maskedRef, kBraithBaseLocalId, kBraithRefLocalId) ||
                MatchesChildIds(maskedBase, maskedRef, kLarsBaseLocalId, kLarsRefLocalId)) {
                if (quests.freeformWhiterun01ActiveUncompleted) {
                    return ChildQuestProtectionResult{
                        .isProtected = true,
                        .isPermanent = false,
                        .code = ChildQuestProtectionReasonCode::BullyingBraithActive,
                        .questCode = "FreeformWhiterunQuest01",
                    };
                }
            }
        }

        const std::string_view trimmedLabel = Foundation::StringUtils::TrimView(activeExternalQuestLabel);
        if (!trimmedLabel.empty()) {
            return ChildQuestProtectionResult{
                .isProtected = true,
                .isPermanent = false,
                .code = ChildQuestProtectionReasonCode::ActiveModQuest,
                .questCode = std::string(trimmedLabel),
                .activeQuestLabel = std::string(trimmedLabel),
            };
        }

        return ChildQuestProtectionResult{};
    }

    bool ShouldIgnorePromotedQuestForChildProtection(
        std::string_view originPluginName,
        std::string_view questEditorId) noexcept {
        using Foundation::StringUtils::CaseInsensitiveEquals;

        const std::string_view plugin = Foundation::StringUtils::TrimView(originPluginName);
        if (plugin.empty() ||
            CaseInsensitiveEquals(plugin, "Skyrim.esm") ||
            CaseInsensitiveEquals(plugin, "Update.esm") ||
            CaseInsensitiveEquals(plugin, "Dawnguard.esm") ||
            CaseInsensitiveEquals(plugin, "HearthFires.esm") ||
            CaseInsensitiveEquals(plugin, "Dragonborn.esm") ||
            CaseInsensitiveEquals(plugin, "TT_MARAS.esp") ||
            CaseInsensitiveEquals(plugin, "IDE Hearthfire.esp") ||
            CaseInsensitiveEquals(plugin, "Fertility Mode.esm") ||
            CaseInsensitiveEquals(plugin, "Fertility Mode 3 Fixes and Updates.esp") ||
            CaseInsensitiveEquals(plugin, "BeeingFemale.esm") ||
            CaseInsensitiveEquals(plugin, "MORWHA.esp") ||
            CaseInsensitiveEquals(plugin, "Awww.esp") ||
            CaseInsensitiveEquals(plugin, "SkyrimNet.esp")) {
            return true;
        }

        const std::string_view edid = Foundation::StringUtils::TrimView(questEditorId);
        if (!edid.empty() &&
            (StartsWithCaseInsensitive(edid, "Dialogue") ||
             StartsWithCaseInsensitive(edid, "BYOH") ||
             StartsWithCaseInsensitive(edid, "aaHF") ||
             StartsWithCaseInsensitive(edid, "TTM_") ||
             StartsWithCaseInsensitive(edid, "WIKill") ||
             StartsWithCaseInsensitive(edid, "WITavern"))) {
            return true;
        }

        return false;
    }

    std::string_view GetChildQuestProtectionTranslationKey(
        ChildQuestProtectionReasonCode code) noexcept {
        switch (code) {
            case ChildQuestProtectionReasonCode::BabetteDarkBrotherhood:
                return "common.child_protection_babette";
            case ChildQuestProtectionReasonCode::HelgiLaidToRestSpirit:
                return "common.child_protection_helgi";
            case ChildQuestProtectionReasonCode::AventusInnocenceLost:
                return "common.child_protection_aventus_db01";
            case ChildQuestProtectionReasonCode::FjotraHeartOfDibella:
                return "common.child_protection_fjotra_t01";
            case ChildQuestProtectionReasonCode::FjotraSybilOfDibella:
                return "common.child_protection_fjotra_sybil";
            case ChildQuestProtectionReasonCode::WhisperingDoorDA08:
                return "common.child_protection_da08";
            case ChildQuestProtectionReasonCode::HamingUnboundMQ101:
                return "common.child_protection_haming_mq101";
            case ChildQuestProtectionReasonCode::SvariReturnToGrace:
                return "common.child_protection_svari_solitude03";
            case ChildQuestProtectionReasonCode::BullyingBraithActive:
                return "common.child_protection_bullying_braith";
            case ChildQuestProtectionReasonCode::ActiveModQuest:
                return "common.child_protection_active_mod_quest";
            case ChildQuestProtectionReasonCode::None:
            default:
                return {};
        }
    }

    std::string FormatChildQuestProtectionFallbackEn(
        const ChildQuestProtectionResult& result) {
        if (!result.isProtected) {
            return {};
        }
        switch (result.code) {
            case ChildQuestProtectionReasonCode::BabetteDarkBrotherhood:
                return "Protected: Immortal vampire member of the Dark Brotherhood";
            case ChildQuestProtectionReasonCode::HelgiLaidToRestSpirit:
                return "Protected: Departed spirit bound to \"Laid to Rest\" (MS14)";
            case ChildQuestProtectionReasonCode::AventusInnocenceLost:
                return "Protected until \"Innocence Lost\" (DB01) is completed";
            case ChildQuestProtectionReasonCode::FjotraHeartOfDibella:
                return "Protected until \"The Heart of Dibella\" (T01) is completed";
            case ChildQuestProtectionReasonCode::FjotraSybilOfDibella:
                return "Protected: Serving as Sybil of Dibella in Markarth (can be unlocked in Settings > Children)";
            case ChildQuestProtectionReasonCode::WhisperingDoorDA08:
                return "Protected until \"The Whispering Door\" (DA08) is completed";
            case ChildQuestProtectionReasonCode::HamingUnboundMQ101:
                return "Protected until \"Unbound\" (MQ101) is completed";
            case ChildQuestProtectionReasonCode::SvariReturnToGrace:
                return "Protected until \"Return to Grace\" (SolitudeFreeform03) is completed";
            case ChildQuestProtectionReasonCode::BullyingBraithActive:
                return "Protected while \"Bullying Braith\" (FreeformWhiterunQuest01) is in progress";
            case ChildQuestProtectionReasonCode::ActiveModQuest:
                if (!result.activeQuestLabel.empty()) {
                    return "Protected while participating in active quest: " + result.activeQuestLabel;
                }
                return "Protected while participating in an active quest";
            case ChildQuestProtectionReasonCode::None:
            default:
                return {};
        }
    }

}  // namespace MARAS::Domain::Lineage
