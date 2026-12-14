#include "maras/engine/ChildIdentityClassifier.h"

#include "maras/domain/lineage/ChildIdentityRules.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/FormUtils.h"
#include "maras/foundation/StrongIds.h"
#include "maras/foundation/StringUtils.h"

#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace MARAS {

    namespace {

        constexpr RE::FormID kActorTypeNpcKeywordFormId = 0x013794u;
        constexpr RE::FormID kActorTypeCreatureKeywordFormId = 0x013795u;
        constexpr RE::FormID kActorTypeUndeadKeywordFormId = 0x013796u;
        constexpr RE::FormID kActorTypeAnimalKeywordFormId = 0x013798u;
        constexpr RE::FormID kActorTypeDwarvenKeywordFormId = 0x01397Au;
        constexpr RE::FormID kActorTypeDragonKeywordFormId = 0x035D59u;
        constexpr RE::FormID kVampireKeywordFormId = 0x0A82BBu;
        constexpr RE::FormID kActorTypeGhostKeywordFormId = 0x0D205Eu;

        [[nodiscard]] constexpr char AsciiLower(char c) noexcept {
            return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        }

        [[nodiscard]] bool ContainsAsciiCi(
            std::string_view haystack,
            std::string_view needle) noexcept {
            if (needle.empty() || haystack.size() < needle.size()) {
                return false;
            }
            const std::size_t limit = haystack.size() - needle.size();
            for (std::size_t i = 0; i <= limit; ++i) {
                bool ok = true;
                for (std::size_t j = 0; j < needle.size(); ++j) {
                    if (AsciiLower(haystack[i + j]) != AsciiLower(needle[j])) {
                        ok = false;
                        break;
                    }
                }
                if (ok) {
                    return true;
                }
            }
            return false;
        }

        [[nodiscard]] bool IsOriginSkyrimEsm(const RE::TESForm* form) noexcept {
            if (!form) {
                return false;
            }
            const auto* origin = form->GetFile(0);
            if (!origin || !origin->fileName || origin->fileName[0] == '\0') {
                return false;
            }
            return Foundation::StringUtils::CaseInsensitiveEquals(origin->fileName, "Skyrim.esm");
        }

        [[nodiscard]] std::uint32_t GetSkyrimOriginLocalId(const RE::TESForm* form) noexcept {
            return IsOriginSkyrimEsm(form) ? form->GetLocalFormID() : 0u;
        }

        [[nodiscard]] bool HasFactionOnBaseAnyRank(
            const RE::TESNPC* base,
            const RE::TESFaction* faction) noexcept {
            if (!base || !faction) {
                return false;
            }
            // HearthFires.esm street urchins (Lucia, Sofie, Alesan, Blaise) and custom adoptable child mods
            // commonly author BYOHRelationshipAdoptableFaction at Rank -1 on the TESNPC base record before
            // the player meets them, so match presence on base->factions regardless of rank.
            for (const auto& fr : base->factions) {
                if (fr.faction == faction) {
                    return true;
                }
            }
            return false;
        }

        [[nodiscard]] std::string GetWinningPluginName(const RE::TESForm* form) {
            if (!form) {
                return "Unknown";
            }
            const auto* file = form->GetFile(-1);
            if (!file) {
                file = form->GetFile(0);
            }
            if (file && file->fileName && file->fileName[0] != '\0') {
                return file->fileName;
            }
            return "Unknown";
        }

        [[nodiscard]] bool HasFaceRelatedDataOnRaceOrMorph(const RE::TESRace* race) noexcept {
            if (!race) {
                return false;
            }
            return (race->faceRelatedData[0] != nullptr || race->faceRelatedData[1] != nullptr) ||
                   (race->morphRace != nullptr && !race->morphRace->IsDeleted() &&
                    (race->morphRace->faceRelatedData[0] != nullptr ||
                     race->morphRace->faceRelatedData[1] != nullptr));
        }

        [[nodiscard]] bool HasHumanoidRigOrNpcKeyword(const RE::TESRace* race) noexcept {
            if (!race) {
                return false;
            }
            if (race->HasKeywordID(kActorTypeNpcKeywordFormId)) {
                return true;
            }
            auto isCharacterPath = [](const char* raw) noexcept {
                if (!raw || raw[0] == '\0') {
                    return false;
                }
                const std::string_view sv(raw);
                return ContainsAsciiCi(sv, "actors\\character\\") ||
                       ContainsAsciiCi(sv, "actors/character/");
            };
            for (std::size_t idx = 0; idx < RE::SEXES::kTotal; ++idx) {
                if (isCharacterPath(race->skeletonModels[idx].GetModel()) ||
                    isCharacterPath(race->behaviorGraphs[idx].GetModel())) {
                    return true;
                }
            }
            return false;
        }

        [[nodiscard]] bool IsNonHumanoidCreatureOrAnimalRace(const RE::TESRace* race) noexcept {
            if (!race) {
                return true;
            }
            return race->HasKeywordID(kActorTypeCreatureKeywordFormId) ||
                   race->HasKeywordID(kActorTypeAnimalKeywordFormId) ||
                   race->HasKeywordID(kActorTypeDwarvenKeywordFormId) ||
                   race->HasKeywordID(kActorTypeDragonKeywordFormId) ||
                   race->HasKeywordID(kActorTypeGhostKeywordFormId) ||
                   (race->HasKeywordID(kActorTypeUndeadKeywordFormId) &&
                    !race->HasKeywordID(kVampireKeywordFormId));
        }

        [[nodiscard]] bool IsStructurallyHumanoidRace(const RE::TESRace* race) noexcept {
            if (!race || race->IsDeleted()) {
                return false;
            }
            return race->data.flags.all(RE::RACE_DATA::Flag::kFaceGenHead) &&
                   HasFaceRelatedDataOnRaceOrMorph(race) &&
                   HasHumanoidRigOrNpcKeyword(race) &&
                   !IsNonHumanoidCreatureOrAnimalRace(race);
        }

    }  // namespace

    ChildIdentityClassifier& ChildIdentityClassifier::GetSingleton() noexcept {
        static ChildIdentityClassifier instance;
        return instance;
    }

    bool ChildIdentityClassifier::IsChildVoiceType(const RE::BGSVoiceType* voice) const noexcept {
        if (!voice) {
            return false;
        }
        if (maleChildVoice_ || femaleChildVoice_) {
            return voice == maleChildVoice_ || voice == femaleChildVoice_;
        }
        const std::uint32_t skyrimId = GetSkyrimOriginLocalId(voice);
        return skyrimId == Domain::Lineage::kMaleChildVoiceSkyrimLocalId ||
               skyrimId == Domain::Lineage::kFemaleChildVoiceSkyrimLocalId;
    }

    bool ChildIdentityClassifier::IsChildClass(const RE::TESClass* npcClass) const noexcept {
        if (!npcClass) {
            return false;
        }
        if (childClass_) {
            return npcClass == childClass_;
        }
        return GetSkyrimOriginLocalId(npcClass) == Domain::Lineage::kChildClassSkyrimLocalId;
    }

    bool ChildIdentityClassifier::EvaluateRaceDirect(const RE::TESRace* race) const noexcept {
        if (!race || race->IsDeleted()) {
            return false;
        }

        const bool hasFaceGenHead = race->data.flags.all(RE::RACE_DATA::Flag::kFaceGenHead);
        const bool hasFaceRelatedData = HasFaceRelatedDataOnRaceOrMorph(race);
        const bool hasHumanoidRigOrNpc = HasHumanoidRigOrNpcKeyword(race);
        const bool isNonHumanoid = IsNonHumanoidCreatureOrAnimalRace(race);
        if (!hasFaceGenHead || !hasFaceRelatedData || !hasHumanoidRigOrNpc || isNonHumanoid) {
            return false;
        }

        bool hasDefaultChildVoice = false;
        for (const auto* vt : race->defaultVoiceTypes) {
            if (IsChildVoiceType(vt)) {
                hasDefaultChildVoice = true;
                break;
            }
        }

        bool hasChargenPresetChildVoice = false;
        if (!hasDefaultChildVoice) {
            for (std::size_t idx = 0; idx < RE::SEXES::kTotal && !hasChargenPresetChildVoice; ++idx) {
                const auto* fr = race->faceRelatedData[idx];
                if (!fr || !fr->presetNPCs) {
                    continue;
                }
                for (const auto* preset : *fr->presetNPCs) {
                    if (preset && !preset->IsDeleted() && IsChildVoiceType(preset->voiceType)) {
                        hasChargenPresetChildVoice = true;
                        break;
                    }
                }
            }
        }

        return Domain::Lineage::IsEffectiveChildRaceRecord(Domain::Lineage::ChildRaceIdentityProbe{
            .hasChildFlag = race->data.flags.any(RE::RACE_DATA::Flag::kChild),
            .hasFaceGenHead = hasFaceGenHead,
            .hasFaceRelatedData = hasFaceRelatedData,
            .hasHumanoidRigOrNpcKeyword = hasHumanoidRigOrNpc,
            .isNonHumanoidCreatureOrAnimal = isNonHumanoid,
            .ownSkyrimLocalId = GetSkyrimOriginLocalId(race),
            .maleHeight = race->data.height[RE::SEXES::kMale],
            .femaleHeight = race->data.height[RE::SEXES::kFemale],
            .hasDefaultChildVoice = hasDefaultChildVoice,
            .hasChargenPresetChildVoice = hasChargenPresetChildVoice
        });
    }

    void ChildIdentityClassifier::InitializeAtDataLoaded() {
        initialized_.store(false, std::memory_order_release);
        effectiveChildRaceIds_.clear();

        auto* dataHandler = RE::TESDataHandler::GetSingleton();
        if (!dataHandler) {
            MARAS_LOG_WARN("[ChildIdentity] TESDataHandler unavailable at kDataLoaded");
            return;
        }

        maleChildVoice_ = dataHandler->LookupForm<RE::BGSVoiceType>(
            Domain::Lineage::kMaleChildVoiceSkyrimLocalId, "Skyrim.esm");
        femaleChildVoice_ = dataHandler->LookupForm<RE::BGSVoiceType>(
            Domain::Lineage::kFemaleChildVoiceSkyrimLocalId, "Skyrim.esm");
        childClass_ = dataHandler->LookupForm<RE::TESClass>(
            Domain::Lineage::kChildClassSkyrimLocalId, "Skyrim.esm");
        adoptableFaction_ = FormCache::GetSingleton().GetBYOHRelationshipAdoptableFaction();

        std::vector<std::string> strippedDescriptions;
        for (const auto* race : dataHandler->GetFormArray<RE::TESRace>()) {
            if (!race || race->IsDeleted() || !EvaluateRaceDirect(race)) {
                continue;
            }
            effectiveChildRaceIds_.insert(race->GetFormID());
            if (!race->data.flags.any(RE::RACE_DATA::Flag::kChild)) {
                const char* edid = Utils::GetFormEditorIDCStr(race);
                const std::string edidStr = (edid && edid[0] != '\0') ? edid : "(NoEditorID)";
                strippedDescriptions.push_back(fmt::format(
                    "{} (0x{:08X}, plugin='{}')",
                    edidStr,
                    race->GetFormID(),
                    GetWinningPluginName(race)));
            }
        }

        initialized_.store(true, std::memory_order_release);

        if (!strippedDescriptions.empty()) {
            std::ostringstream ss;
            for (std::size_t i = 0; i < strippedDescriptions.size(); ++i) {
                if (i > 0) {
                    ss << ", ";
                }
                ss << strippedDescriptions[i];
            }
            MARAS_LOG_WARN(
                "[ChildIdentity] Detected {} child race(s) missing Skyrim's kChild flag (read-only fallback active): {}",
                strippedDescriptions.size(),
                ss.str());
        }

        MARAS_LOG_DEBUG(
            "[ChildIdentity] Indexed {} effective child race(s) ({} via read-only fallback)",
            effectiveChildRaceIds_.size(),
            strippedDescriptions.size());
    }

    bool ChildIdentityClassifier::IsEffectiveChildRace(const RE::TESRace* race) const noexcept {
        if (!race) {
            return false;
        }
        if (initialized_.load(std::memory_order_acquire)) {
            return effectiveChildRaceIds_.contains(race->GetFormID());
        }
        return EvaluateRaceDirect(race);
    }

    bool ChildIdentityClassifier::EvaluateNpcWithRace(
        const RE::TESNPC* base,
        const RE::TESRace* effectiveRace,
        bool liveInAdoptableFaction) const noexcept {
        if (!base) {
            return false;
        }
        const RE::FormID baseId = base->GetFormID();
        const bool isPlayer =
            (baseId == Foundation::kPlayerBaseRawId || baseId == Foundation::kPlayerRefRawId);
        if (baseId == 0 || isPlayer) {
            return false;
        }
        const RE::TESRace* race = effectiveRace ? effectiveRace : base->race;
        const bool isHumanoid = !race || IsStructurallyHumanoidRace(race);
        if (!isHumanoid) {
            return false;
        }
        if (race && IsEffectiveChildRace(race)) {
            return true;
        }

        const bool isCanonicalAdultRace =
            race && Domain::Lineage::IsCanonicalSkyrimAdultRaceLocalId(GetSkyrimOriginLocalId(race));
        const bool hasChildClass = IsChildClass(base->npcClass);
        const bool hasChildVoice = IsChildVoiceType(base->voiceType);
        const bool isInAdoptableFaction =
            liveInAdoptableFaction ||
            (adoptableFaction_ && HasFactionOnBaseAnyRank(base, adoptableFaction_));

        return Domain::Lineage::IsEffectiveChildNpcRecord(Domain::Lineage::ChildNpcIdentityProbe{
            .isPlayer = false,
            .isHumanoidRace = isHumanoid,
            .isEffectiveChildRace = false,
            .isCanonicalAdultRace = isCanonicalAdultRace,
            .hasChildClass = hasChildClass,
            .hasChildVoice = hasChildVoice,
            .isInAdoptableFaction = isInAdoptableFaction
        });
    }

    bool ChildIdentityClassifier::IsEffectiveChild(const RE::TESNPC* base) const noexcept {
        return EvaluateNpcWithRace(base, base ? base->race : nullptr, false);
    }

    bool ChildIdentityClassifier::IsEffectiveChild(const RE::Actor* actor) const noexcept {
        if (!actor || actor->IsPlayerRef()) {
            return false;
        }
        const auto* actorRace = actor->GetRace();
        if (actorRace) {
            if (!IsStructurallyHumanoidRace(actorRace)) {
                return false;
            }
            if (IsEffectiveChildRace(actorRace)) {
                return true;
            }
        }
        const bool liveInAdoptableFaction =
            adoptableFaction_ && actor->IsInFaction(adoptableFaction_);
        if (const auto* base = actor->GetActorBase()) {
            return EvaluateNpcWithRace(base, actorRace, liveInAdoptableFaction);
        }
        return liveInAdoptableFaction;
    }

    bool ChildIdentityClassifier::IsAdoptableChildCandidate(
        const RE::TESNPC* base,
        const RE::TESObjectREFR* refr) const noexcept {
        if (!base || !adoptableFaction_) {
            return false;
        }
        const RE::FormID baseId = base->GetFormID();
        if (baseId == 0 || baseId == Foundation::kPlayerBaseRawId || baseId == Foundation::kPlayerRefRawId) {
            return false;
        }
        if (base->race && !IsStructurallyHumanoidRace(base->race)) {
            return false;
        }
        const RE::Actor* actor = refr ? refr->As<RE::Actor>() : nullptr;
        if (actor) {
            if (actor->IsPlayerRef()) {
                return false;
            }
            if (const auto* actorRace = actor->GetRace();
                actorRace && !IsStructurallyHumanoidRace(actorRace)) {
                return false;
            }
        }
        if (HasFactionOnBaseAnyRank(base, adoptableFaction_)) {
            return true;
        }
        return actor && actor->IsInFaction(adoptableFaction_);
    }

}  // namespace MARAS
