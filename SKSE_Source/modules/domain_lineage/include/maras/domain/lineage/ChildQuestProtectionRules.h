#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace MARAS::Domain::Lineage {

    // Verified Skyrim.esm 24-bit local Quest FormIDs
    inline constexpr std::uint32_t kQuestDB01LocalId = 0x0001EA50u;               // Innocence Lost
    inline constexpr std::uint32_t kQuestT01LocalId = 0x00023B6Cu;                // The Heart of Dibella
    inline constexpr std::uint32_t kQuestDA08LocalId = 0x0004A37Bu;               // The Whispering Door
    inline constexpr std::uint32_t kQuestMQ101LocalId = 0x0003372Bu;              // Unbound (Helgen intro)
    inline constexpr std::uint32_t kQuestMS14LocalId = 0x00025F3Eu;               // Laid to Rest
    inline constexpr std::uint32_t kQuestSolitudeFreeform03LocalId = 0x000C7D42u; // Return to Grace
    inline constexpr std::uint32_t kQuestFreeformWhiterun01LocalId = 0x000934F9u; // Bullying Braith

    // Verified Skyrim.esm 24-bit local Child Base (NPC_) and Placed Reference (ACHR) FormIDs
    inline constexpr std::uint32_t kBabetteBaseLocalId = 0x0001D4B7u;
    inline constexpr std::uint32_t kBabetteRefLocalId = 0x0001D4BCu;

    inline constexpr std::uint32_t kHelgiBaseLocalId = 0x000274A5u;
    inline constexpr std::uint32_t kHelgiRefLocalId = 0x000E826Bu;

    inline constexpr std::uint32_t kAventusBaseLocalId = 0x00014132u;
    inline constexpr std::uint32_t kAventusRefLocalId = 0x0001B121u;

    inline constexpr std::uint32_t kFjotraBaseLocalId = 0x0001E82Cu;
    inline constexpr std::uint32_t kFjotraRefLocalId = 0x0001E82Du;

    inline constexpr std::uint32_t kNelkirBaseLocalId = 0x0001434Du;
    inline constexpr std::uint32_t kNelkirRefLocalId = 0x0001A67Bu;
    inline constexpr std::uint32_t kFrotharBaseLocalId = 0x0001434Cu;
    inline constexpr std::uint32_t kFrotharRefLocalId = 0x0001A679u;
    inline constexpr std::uint32_t kDagnyBaseLocalId = 0x0001434Bu;
    inline constexpr std::uint32_t kDagnyRefLocalId = 0x0001A67Au;

    inline constexpr std::uint32_t kHamingBaseLocalId = 0x00013642u;
    inline constexpr std::uint32_t kHamingRefLocalId = 0x000AAF98u;

    inline constexpr std::uint32_t kSvariBaseLocalId = 0x000132A9u;
    inline constexpr std::uint32_t kSvariRefLocalId = 0x0001A636u;

    inline constexpr std::uint32_t kBraithBaseLocalId = 0x00013BA9u;
    inline constexpr std::uint32_t kBraithRefLocalId = 0x0001A66Bu;
    inline constexpr std::uint32_t kLarsBaseLocalId = 0x00013BAFu;
    inline constexpr std::uint32_t kLarsRefLocalId = 0x0001A68Cu;

    enum class ChildQuestProtectionReasonCode : std::uint8_t {
        None = 0,
        BabetteDarkBrotherhood,
        HelgiLaidToRestSpirit,
        AventusInnocenceLost,
        FjotraHeartOfDibella,
        FjotraSybilOfDibella,
        WhisperingDoorDA08,
        HamingUnboundMQ101,
        SvariReturnToGrace,
        BullyingBraithActive,
        ActiveModQuest
    };

    struct ChildQuestStateSnapshot {
        bool db01Completed{ false };
        bool t01Completed{ false };
        bool da08Completed{ false };
        bool mq101Completed{ false };
        bool solitudeFreeform03Completed{ false };
        bool freeformWhiterun01ActiveUncompleted{ false };
        bool allowAdoptFjotraAfterQuest{ false };
        bool protectChildrenInModdedQuests{ true };

        bool operator==(const ChildQuestStateSnapshot&) const = default;
    };

    struct ChildQuestProtectionResult {
        bool isProtected{ false };
        bool isPermanent{ false };
        ChildQuestProtectionReasonCode code{ ChildQuestProtectionReasonCode::None };
        std::string questCode{};
        std::string activeQuestLabel{};
        std::string activeQuestKey{};

        bool operator==(const ChildQuestProtectionResult&) const = default;
    };

    /**
     * Pure snapshot of a single external modded quest referencing a child actor via RE::ExtraPromotedRef.
     * Used by ShouldPromotedModQuestProtectChild to distinguish genuine gameplay/story quests from
     * passive banter, dialogue commentary, or background overhaul framework quests.
     */
    struct PromotedModQuestCandidate {
        std::string originPluginName{};
        std::string questEditorId{};
        bool isQuestEnabled{ false };
        bool isQuestRunning{ false };
        bool isQuestCompleted{ false };
        bool isStartGameEnabled{ false };
        bool hasQuestType{ false };          // RE::QUEST_DATA::Type != kNone
        bool hasObjectives{ false };         // !quest->objectives.empty()
        bool aliasFoundForActor{ false };
        bool aliasIsReserved{ false };       // RE::BGSBaseAlias::FLAGS::kReserved
        bool aliasIsQuestObject{ false };    // RE::BGSBaseAlias::FLAGS::kQuestObject
        bool aliasHasPackages{ false };      // alias attaches AI package override(s) to the child
    };

    /**
     * Pure domain evaluation of whether a child is currently protected from adoption,
     * player-house sandbox relocation, and training/growing-up due to vanilla quest rules
     * or an active external mod quest alias.
     *
     * @param isOriginSkyrimEsm True when the child's base or placed ref originates in Skyrim.esm (mod index 0x00).
     * @param localBaseId       24-bit local base NPC FormID (baseFormId & 0x00FFFFFF).
     * @param localRefId        24-bit local placed reference FormID (refFormId & 0x00FFFFFF).
     * @param quests            Snapshot of vanilla quest completion/running states and policy settings.
     * @param activeExternalQuestLabel Display label for an active non-completed modded quest holding this child in an alias.
     * @param activeExternalQuestKey   Canonical load-order-independent key (e.g. "annanpc.esp|0012ab") for per-quest ignore.
     */
    [[nodiscard]] ChildQuestProtectionResult EvaluateChildQuestProtection(
        bool isOriginSkyrimEsm,
        std::uint32_t localBaseId,
        std::uint32_t localRefId,
        const ChildQuestStateSnapshot& quests,
        std::string_view activeExternalQuestLabel = {},
        std::string_view activeExternalQuestKey = {});

    /**
     * Pure filter determining whether a promoted quest owner on RE::ExtraPromotedRef should be
     * ignored when scanning for active modded quest aliases on a loaded child actor.
     * Official Bethesda masters are covered with zero false-positives by EvaluateChildQuestProtection's
     * curated table; M.A.R.A.S/fertility/adoption/ambient-dialogue quests are lifecycle infrastructure.
     */
    [[nodiscard]] bool ShouldIgnorePromotedQuestForChildProtection(
        std::string_view originPluginName,
        std::string_view questEditorId) noexcept;

    /**
     * Pure structural classifier deciding whether a promoted external modded quest should block a child.
     * Filters out stopped/unenabled quests (including Skyrim VR), ignored infrastructure plugins/prefixes,
     * and passive banter/commentary/framework quests that neither define quest objectives nor actively
     * reserve/override the child's AI packages.
     */
    [[nodiscard]] bool ShouldPromotedModQuestProtectChild(
        const PromotedModQuestCandidate& candidate) noexcept;

    /**
     * Formats a stable, lowercase, load-order-independent quest key ("plugin.esp|0012ab")
     * suitable for persisting user-ignored external mod quests across load-order changes.
     */
    [[nodiscard]] std::string FormatCanonicalModQuestKey(
        std::string_view originPluginName,
        std::uint32_t localQuestFormId);

    /**
     * Returns the canonical localization key in hud_and_modals.json (`common.child_protection_*`)
     * for a non-None ChildQuestProtectionReasonCode.
     */
    [[nodiscard]] std::string_view GetChildQuestProtectionTranslationKey(
        ChildQuestProtectionReasonCode code) noexcept;

    /**
     * Pure English fallback formatter (used in headless unit tests and whenever localization keys are absent).
     */
    [[nodiscard]] std::string FormatChildQuestProtectionFallbackEn(
        const ChildQuestProtectionResult& result);

}  // namespace MARAS::Domain::Lineage
