#include "maras/state/SettingsPresetSchema.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

namespace MARAS::State {

    namespace {

        constexpr std::int32_t kMinStartDialGender = 0;
        constexpr std::int32_t kMaxStartDialGender = 2;
        constexpr std::int32_t kMinRelRankForDial = -4;
        constexpr std::int32_t kMaxRelRankForDial = 4;

        [[nodiscard]] bool IsWindowsReservedName(std::string_view lowerSlug) noexcept {
            if (lowerSlug == "con" || lowerSlug == "prn" || lowerSlug == "aux" || lowerSlug == "nul") {
                return true;
            }
            if (lowerSlug.size() == 4u) {
                const bool isCom = lowerSlug[0] == 'c' && lowerSlug[1] == 'o' && lowerSlug[2] == 'm';
                const bool isLpt = lowerSlug[0] == 'l' && lowerSlug[1] == 'p' && lowerSlug[2] == 't';
                const char digit = lowerSlug[3];
                if ((isCom || isLpt) && digit >= '1' && digit <= '9') {
                    return true;
                }
            }
            return false;
        }

        [[nodiscard]] float ClampFiniteFloat(float value, float minVal, float maxVal, float fallback) noexcept {
            if (!std::isfinite(value)) {
                return fallback;
            }
            return std::clamp(value, minVal, maxVal);
        }

    }  // namespace

    std::string SanitizePresetId(std::string_view displayName) {
        std::string slug;
        slug.reserve(std::min(displayName.size(), kMaxPresetIdLength));

        bool lastWasUnderscore = false;
        bool hasAlnum = false;

        for (const unsigned char ch : displayName) {
            if (ch >= 'a' && ch <= 'z') {
                slug.push_back(static_cast<char>(ch));
                lastWasUnderscore = false;
                hasAlnum = true;
            } else if (ch >= 'A' && ch <= 'Z') {
                slug.push_back(static_cast<char>(ch - 'A' + 'a'));
                lastWasUnderscore = false;
                hasAlnum = true;
            } else if (ch >= '0' && ch <= '9') {
                slug.push_back(static_cast<char>(ch));
                lastWasUnderscore = false;
                hasAlnum = true;
            } else if (ch == '-' || ch == '_' || ch == ' ' || ch == '.' || ch == '/' || ch == '\\') {
                if (!slug.empty() && !lastWasUnderscore) {
                    slug.push_back(ch == '-' ? '-' : '_');
                    lastWasUnderscore = true;
                }
            }
            if (slug.size() >= kMaxPresetIdLength) {
                break;
            }
        }

        while (!slug.empty() && (slug.back() == '_' || slug.back() == '-')) {
            slug.pop_back();
        }

        if (!hasAlnum || slug.empty()) {
            return {};
        }

        if (IsWindowsReservedName(slug)) {
            slug = "preset_" + slug;
            if (slug.size() > kMaxPresetIdLength) {
                slug.resize(kMaxPresetIdLength);
            }
        }

        return slug;
    }

    bool IsValidPresetId(std::string_view presetId) noexcept {
        if (presetId.empty() || presetId.size() > kMaxPresetIdLength) {
            return false;
        }
        if (presetId.front() == '-' || presetId.front() == '_' ||
            presetId.back() == '-' || presetId.back() == '_') {
            return false;
        }
        bool hasAlnum = false;
        for (const unsigned char ch : presetId) {
            const bool isLower = (ch >= 'a' && ch <= 'z');
            const bool isDigit = (ch >= '0' && ch <= '9');
            const bool isSep = (ch == '_' || ch == '-');
            if (!isLower && !isDigit && !isSep) {
                return false;
            }
            if (isLower || isDigit) {
                hasAlnum = true;
            }
        }
        if (!hasAlnum || IsWindowsReservedName(presetId)) {
            return false;
        }
        return true;
    }

    std::string_view ResolvePortableSettingAlias(std::string_view lowerKey) noexcept {
        if (lowerKey == "enableplayerpolygamy") return "enablePolygamy";
        if (lowerKey == "affectiondecaymult") return "affectionDecayMultiplier";
        if (lowerKey == "alwayssuccess") return "alwaysSuccessMarriage";
        if (lowerKey == "globalbancritter") return "bGlobalBanCritter";
        if (lowerKey == "globalbanpet") return "bGlobalBanPet";
        if (lowerKey == "actionradius") return "skyrimnetActionRadius";
        if (lowerKey == "matchmakingsuggestionsmax") return "matchmakingMaxSuggestions";
        if (lowerKey == "confirmacceptproposal") return "confirmStatusChange_Marry";
        if (lowerKey == "confirmbreakupengagement") return "confirmBreakup_Engagement";
        if (lowerKey == "confirmlowaffectiondivorce") return "confirmDivorceDuringLowAffectionQuest";
        return {};
    }

    void ClampPortableSettings(SettingsData& s) noexcept {
        const SettingsData defaults{};

        s.actionsCooldown = std::clamp(s.actionsCooldown, 0, 3600);
        s.actionsDeclineCooldown = std::clamp(s.actionsDeclineCooldown, 0, 3600);
        s.affectionDecayMultiplier = ClampFiniteFloat(s.affectionDecayMultiplier, 0.0f, 10.0f, defaults.affectionDecayMultiplier);
        s.lonelinessThresholdDays = std::clamp(s.lonelinessThresholdDays, 1, 14);
        s.skyrimnetActionRadius = ClampFiniteFloat(s.skyrimnetActionRadius, 100.0f, 20000.0f, defaults.skyrimnetActionRadius);

        if (!IsValidPortableEnumValue<ChildCustodyGenderPolicy>(static_cast<std::int32_t>(s.childCustodyGenderPolicy))) {
            s.childCustodyGenderPolicy = defaults.childCustodyGenderPolicy;
        }
        if (!IsValidPortableEnumValue<ChildCustodyPlayerPolicy>(static_cast<std::int32_t>(s.childCustodyPlayerPolicy))) {
            s.childCustodyPlayerPolicy = defaults.childCustodyPlayerPolicy;
        }
        if (!IsValidPortableEnumValue<MatchmakingOrientation>(static_cast<std::int32_t>(s.matchmakingOrientation))) {
            s.matchmakingOrientation = defaults.matchmakingOrientation;
        }

        s.matchmakingIntervalDays = std::clamp(s.matchmakingIntervalDays, 1, 30);
        s.matchmakingMaxSuggestions = std::clamp(s.matchmakingMaxSuggestions, 1, 15);
        s.matchmakingNpcCooldownDays = std::clamp(s.matchmakingNpcCooldownDays, 1, 60);

        s.playerPartnerCheatingChanceMultiplier = ClampFiniteFloat(
            s.playerPartnerCheatingChanceMultiplier, 0.1f, 3.0f, defaults.playerPartnerCheatingChanceMultiplier);
        s.playerPartnerCheatingMaxRollCap = std::clamp(s.playerPartnerCheatingMaxRollCap, 5, 100);
        s.playerPartnerCheatingMaxSecretLovers = std::clamp(s.playerPartnerCheatingMaxSecretLovers, 1, 5);
        s.playerPartnerAgencyOpenLoverChanceMultiplier = ClampFiniteFloat(
            s.playerPartnerAgencyOpenLoverChanceMultiplier, 0.1f, 3.0f, defaults.playerPartnerAgencyOpenLoverChanceMultiplier);
        s.playerPartnerAgencyBreakupChanceMultiplier = ClampFiniteFloat(
            s.playerPartnerAgencyBreakupChanceMultiplier, 0.1f, 3.0f, defaults.playerPartnerAgencyBreakupChanceMultiplier);

        s.multLonelinessDecayStart = ClampFiniteFloat(s.multLonelinessDecayStart, 0.1f, 10.0f, defaults.multLonelinessDecayStart);
        s.multPartnerAgencyScanInterval = ClampFiniteFloat(s.multPartnerAgencyScanInterval, 0.25f, 10.0f, defaults.multPartnerAgencyScanInterval);
        s.multRecentAttentionWindow = ClampFiniteFloat(s.multRecentAttentionWindow, 0.1f, 10.0f, defaults.multRecentAttentionWindow);
        s.multVeryRecentVisitWindow = ClampFiniteFloat(s.multVeryRecentVisitWindow, 0.1f, 10.0f, defaults.multVeryRecentVisitWindow);
        s.multNeglectGrowthStart = ClampFiniteFloat(s.multNeglectGrowthStart, 0.1f, 10.0f, defaults.multNeglectGrowthStart);
        s.multContentNeglectStart = ClampFiniteFloat(s.multContentNeglectStart, 0.1f, 10.0f, defaults.multContentNeglectStart);
        s.multProlongedAbsencePenalty = ClampFiniteFloat(s.multProlongedAbsencePenalty, 0.1f, 10.0f, defaults.multProlongedAbsencePenalty);
        s.multAffairTalkingEscalation = ClampFiniteFloat(s.multAffairTalkingEscalation, 0.25f, 10.0f, defaults.multAffairTalkingEscalation);
        s.multMinSideFlingAgeForBreakup = ClampFiniteFloat(s.multMinSideFlingAgeForBreakup, 0.1f, 10.0f, defaults.multMinSideFlingAgeForBreakup);
        s.multPartnerIntentTTL = ClampFiniteFloat(s.multPartnerIntentTTL, 0.25f, 10.0f, defaults.multPartnerIntentTTL);
        s.multHomeArrivalCooldown = ClampFiniteFloat(s.multHomeArrivalCooldown, 0.1f, 10.0f, defaults.multHomeArrivalCooldown);
        s.multAffairFatigueStart = ClampFiniteFloat(s.multAffairFatigueStart, 0.5f, 20.0f, defaults.multAffairFatigueStart);
        s.multRomanticAttendedBreakup = ClampFiniteFloat(s.multRomanticAttendedBreakup, 0.1f, 10.0f, defaults.multRomanticAttendedBreakup);
        s.multSuggestOpenNeglectMin = ClampFiniteFloat(s.multSuggestOpenNeglectMin, 0.1f, 10.0f, defaults.multSuggestOpenNeglectMin);

        s.diceRollChanceNewDating = std::clamp(s.diceRollChanceNewDating, 0, 100);
        s.diceRollChanceNewEngaged = std::clamp(s.diceRollChanceNewEngaged, 0, 100);
        s.diceRollChanceNewLoverAllowed = std::clamp(s.diceRollChanceNewLoverAllowed, 0, 100);
        s.diceRollChanceNewLoverCheating = std::clamp(s.diceRollChanceNewLoverCheating, 0, 100);
        s.diceRollChanceAdvance = std::clamp(s.diceRollChanceAdvance, 0, 100);
        s.diceRollChanceBreakup = std::clamp(s.diceRollChanceBreakup, 0, 100);
        s.diceRollChanceOpenClose = std::clamp(s.diceRollChanceOpenClose, 0, 100);

        s.paternityBaseChance = std::clamp(s.paternityBaseChance, 0, 100);
        s.paternityDailyGrowth = ClampFiniteFloat(s.paternityDailyGrowth, 0.0f, 100.0f, defaults.paternityDailyGrowth);
        s.paternityMaxChance = std::clamp(s.paternityMaxChance, 0, 100);
        s.paternityPhenotypeBaseChance = std::clamp(s.paternityPhenotypeBaseChance, 0, 100);
        s.paternityPhenotypeDailyGrowth = ClampFiniteFloat(s.paternityPhenotypeDailyGrowth, 0.0f, 100.0f, defaults.paternityPhenotypeDailyGrowth);
        s.paternityPhenotypeMaxChance = std::clamp(s.paternityPhenotypeMaxChance, 0, 100);
        s.paternityPhenotypeBirthChance = std::clamp(s.paternityPhenotypeBirthChance, 0, 100);
        s.paternityNonSkyrimNetRevealChance = std::clamp(s.paternityNonSkyrimNetRevealChance, 0, 100);
        s.paternityBreakupChance = std::clamp(s.paternityBreakupChance, 0, 100);
        s.paternityBioStepUpChance = std::clamp(s.paternityBioStepUpChance, 0, 100);

        s.uiScale = ClampFiniteFloat(s.uiScale, 0.75f, 1.5f, defaults.uiScale);
        s.scenesCooldownHours = ClampFiniteFloat(s.scenesCooldownHours, 0.0f, 720.0f, defaults.scenesCooldownHours);

        s.childTrainingDurationDays = std::clamp(
            s.childTrainingDurationDays, kMinChildTrainingDurationDays, kMaxChildTrainingDurationDays);
        s.childTrainingCost = std::clamp(s.childTrainingCost, 0, 10000);

        s.familyLifecycleIntervalDays = std::clamp(
            s.familyLifecycleIntervalDays, kMinFamilyLifecycleIntervalDays, kMaxFamilyLifecycleIntervalDays);
        s.maxChildrenPerNpcCouple = std::clamp(s.maxChildrenPerNpcCouple, 1, 6);
        s.nativePregnancyDays = std::clamp(
            s.nativePregnancyDays, kMinNativePregnancyDays, kMaxNativePregnancyDays);
        s.nativeInfancyDays = std::clamp(
            s.nativeInfancyDays, kMinNativeInfancyDays, kMaxNativeInfancyDays);
        s.minChildDaysBeforeAutonomousTraining = std::clamp(
            s.minChildDaysBeforeAutonomousTraining,
            kMinChildDaysBeforeAutonomousTraining,
            kMaxChildDaysBeforeAutonomousTraining);
    }

    void ClampPortableGlobalSettings(PortableGlobalSettings& g) noexcept {
        g.startDialGender = std::clamp(g.startDialGender, kMinStartDialGender, kMaxStartDialGender);
        g.minRelRankForDial = std::clamp(g.minRelRankForDial, kMinRelRankForDial, kMaxRelRankForDial);
    }

    SettingsApplyDiff ApplyPortableSettingsPatch(
        SettingsData& target,
        const SettingsData& source) noexcept {
        SettingsData clampedSource = source;
        ClampPortableSettings(clampedSource);

        SettingsApplyDiff diff{};
        const bool prevPolygamy = target.enablePlayerPolygamy;
        const bool prevDisablePolygamyQuest = target.disablePolygamyQuest;
        const float prevScenesCooldown = target.scenesCooldownHours;
        const bool prevAutoPause = target.autoPauseOnOpen;
        const bool prevRevealSecrets = target.revealSecretsInUI;

        ForEachPortableSettingField([&](const char*, auto memberPtr) {
            if (target.*memberPtr != clampedSource.*memberPtr) {
                target.*memberPtr = clampedSource.*memberPtr;
                ++diff.changedCount;
            }
        });

        diff.polygamyChanged = (target.enablePlayerPolygamy != prevPolygamy);
        diff.polygamyBecameTrue = (!prevPolygamy && target.enablePlayerPolygamy);
        diff.disablePolygamyQuestBecameTrue = (!prevDisablePolygamyQuest && target.disablePolygamyQuest);
        diff.scenesCooldownChanged = (target.scenesCooldownHours != prevScenesCooldown);
        diff.autoPauseChanged = (target.autoPauseOnOpen != prevAutoPause);
        diff.revealSecretsChanged = (target.revealSecretsInUI != prevRevealSecrets);
        return diff;
    }

    SettingsApplyDiff ResetPortableSettingsToDefaults(SettingsData& target) noexcept {
        const SettingsData defaults{};
        return ApplyPortableSettingsPatch(target, defaults);
    }

    std::size_t CountPortableSettingDifferences(
        const SettingsData& a,
        const SettingsData& b,
        const PortableGlobalSettings& ga,
        const PortableGlobalSettings& gb) noexcept {
        SettingsData ca = a;
        SettingsData cb = b;
        ClampPortableSettings(ca);
        ClampPortableSettings(cb);

        PortableGlobalSettings cga = ga;
        PortableGlobalSettings cgb = gb;
        ClampPortableGlobalSettings(cga);
        ClampPortableGlobalSettings(cgb);

        std::size_t diffs = 0u;
        ForEachPortableSettingField([&](const char*, auto memberPtr) {
            const auto& va = ca.*memberPtr;
            const auto& vb = cb.*memberPtr;
            using FieldT = std::decay_t<decltype(va)>;
            if constexpr (std::is_same_v<FieldT, float>) {
                if (std::fabs(va - vb) > 1e-4f) {
                    ++diffs;
                }
            } else {
                if (va != vb) {
                    ++diffs;
                }
            }
        });

        if (cga.startDialGender != cgb.startDialGender) ++diffs;
        if (cga.minRelRankForDial != cgb.minRelRankForDial) ++diffs;
        if (cga.preferVanillaAudio != cgb.preferVanillaAudio) ++diffs;
        if (cga.allowAIDial != cgb.allowAIDial) ++diffs;
        return diffs;
    }

}  // namespace MARAS::State
