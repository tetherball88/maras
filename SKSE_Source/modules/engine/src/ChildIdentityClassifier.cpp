#include "maras/engine/ChildIdentityClassifier.h"

#include "maras/domain/lineage/ChildIdentityRules.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/foundation/StrongIds.h"
#include "maras/foundation/StringUtils.h"

#include <sstream>
#include <string>
#include <vector>

namespace MARAS {

    namespace {

        constexpr std::uint32_t kSkinNakedAdultSkyrimLocalId = 0x000D64u;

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

        [[nodiscard]] bool HasChildSkeletonModel(const RE::TESRace* race) noexcept {
            if (!race) {
                return false;
            }
            for (std::size_t idx = 0; idx < RE::SEXES::kTotal; ++idx) {
                const char* rawModel = race->skeletonModels[idx].GetModel();
                if (rawModel && rawModel[0] != '\0' &&
                    Domain::Lineage::HasChildSkeletonPathMarker(rawModel)) {
                    return true;
                }
            }
            return false;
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

    bool ChildIdentityClassifier::EvaluateRaceDirect(const RE::TESRace* race) const noexcept {
        if (!race || race->IsDeleted()) {
            return false;
        }
        if (race->data.flags.any(RE::RACE_DATA::Flag::kChild)) {
            return true;
        }

        const std::uint32_t ownSkyrimId = GetSkyrimOriginLocalId(race);

        bool hasDefaultChildVoice = false;
        for (const auto* vt : race->defaultVoiceTypes) {
            if (IsChildVoiceType(vt)) {
                hasDefaultChildVoice = true;
                break;
            }
        }

        bool sharesCanonicalChildSkin = false;
        if (race->skin) {
            if ((skinNakedChild_ && race->skin == skinNakedChild_) ||
                GetSkyrimOriginLocalId(race->skin) == Domain::Lineage::kSkinNakedChildSkyrimLocalId ||
                (sharedChildSkin_ && race->skin == sharedChildSkin_)) {
                sharesCanonicalChildSkin = true;
            }
        }

        bool hasChildArmorParent = false;
        if (const auto* armorParent = race->armorParentRace; armorParent && armorParent != race) {
            if (armorParent->data.flags.any(RE::RACE_DATA::Flag::kChild) ||
                Domain::Lineage::IsCanonicalSkyrimChildRaceLocalId(GetSkyrimOriginLocalId(armorParent))) {
                hasChildArmorParent = true;
            }
        }

        const char* rawEdid = race->GetFormEditorID();
        return Domain::Lineage::IsEffectiveChildRaceRecord(Domain::Lineage::ChildRaceIdentityProbe{
            .hasChildFlag = false,
            .ownSkyrimLocalId = ownSkyrimId,
            .maleHeight = race->data.height[RE::SEXES::kMale],
            .femaleHeight = race->data.height[RE::SEXES::kFemale],
            .hasDefaultChildVoice = hasDefaultChildVoice,
            .sharesCanonicalChildSkin = sharesCanonicalChildSkin,
            .hasChildArmorParent = hasChildArmorParent,
            .hasChildSkeleton = HasChildSkeletonModel(race),
            .editorId = rawEdid ? std::string_view{ rawEdid } : std::string_view{}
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
        skinNakedChild_ = dataHandler->LookupForm<RE::TESObjectARMO>(
            Domain::Lineage::kSkinNakedChildSkyrimLocalId, "Skyrim.esm");
        adoptableFaction_ = FormCache::GetSingleton().GetBYOHRelationshipAdoptableFaction();

        auto* nordChildRace = dataHandler->LookupForm<RE::TESRace>(
            Domain::Lineage::kNordRaceChildSkyrimLocalId, "Skyrim.esm");
        auto* nordAdultRace = dataHandler->LookupForm<RE::TESRace>(
            Domain::Lineage::kNordAdultRaceSkyrimLocalId, "Skyrim.esm");

        sharedChildSkin_ = nullptr;
        if (nordChildRace && nordChildRace->skin) {
            const bool isSharedWithAdultNord = (nordAdultRace && nordChildRace->skin == nordAdultRace->skin);
            const bool isVanillaAdultNakedSkin =
                (GetSkyrimOriginLocalId(nordChildRace->skin) == kSkinNakedAdultSkyrimLocalId);
            if (!isSharedWithAdultNord && !isVanillaAdultNakedSkin) {
                sharedChildSkin_ = nordChildRace->skin;
            }
        }

        const auto& races = dataHandler->GetFormArray<RE::TESRace>();

        // Pass 1: direct flag + canonical FormID / voice / skin / skeleton / stature+EDID signals.
        for (const auto* race : races) {
            if (!race || race->IsDeleted()) {
                continue;
            }
            if (EvaluateRaceDirect(race)) {
                effectiveChildRaceIds_.insert(race->GetFormID());
            }
        }

        // Pass 2: catch custom child races whose armorParentRace is another stripped custom child race.
        for (const auto* race : races) {
            if (!race || race->IsDeleted() || effectiveChildRaceIds_.contains(race->GetFormID())) {
                continue;
            }
            if (const auto* armorParent = race->armorParentRace;
                armorParent && armorParent != race && effectiveChildRaceIds_.contains(armorParent->GetFormID())) {
                effectiveChildRaceIds_.insert(race->GetFormID());
            }
        }

        std::vector<std::string> strippedDescriptions;
        for (const auto* race : races) {
            if (!race || race->IsDeleted() || !effectiveChildRaceIds_.contains(race->GetFormID())) {
                continue;
            }
            if (!race->data.flags.any(RE::RACE_DATA::Flag::kChild)) {
                const char* edid = race->GetFormEditorID();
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
        if (race->data.flags.any(RE::RACE_DATA::Flag::kChild)) {
            return true;
        }
        if (initialized_.load(std::memory_order_acquire)) {
            return effectiveChildRaceIds_.contains(race->GetFormID());
        }
        return EvaluateRaceDirect(race);
    }

    bool ChildIdentityClassifier::IsEffectiveChild(const RE::TESNPC* base) const noexcept {
        if (!base) {
            return false;
        }
        const RE::FormID baseId = base->GetFormID();
        const bool isPlayer =
            (baseId == Foundation::kPlayerBaseRawId || baseId == Foundation::kPlayerRefRawId);
        if (baseId == 0 || isPlayer) {
            return false;
        }
        if (IsEffectiveChildRace(base->race)) {
            return true;
        }

        const bool hasChildVoice = IsChildVoiceType(base->voiceType);
        const bool hasChildClass =
            base->npcClass &&
            (childClass_ ? (base->npcClass == childClass_)
                         : (GetSkyrimOriginLocalId(base->npcClass) == Domain::Lineage::kChildClassSkyrimLocalId));
        const bool isInAdoptableFaction =
            adoptableFaction_ && HasFactionOnBaseAnyRank(base, adoptableFaction_);

        return Domain::Lineage::IsEffectiveChildNpcRecord(Domain::Lineage::ChildNpcIdentityProbe{
            .isPlayer = false,
            .isEffectiveChildRace = false,
            .hasChildVoice = hasChildVoice,
            .hasChildClass = hasChildClass,
            .isInAdoptableFaction = isInAdoptableFaction
        });
    }

    bool ChildIdentityClassifier::IsEffectiveChild(const RE::Actor* actor) const noexcept {
        if (!actor || actor->IsPlayerRef()) {
            return false;
        }
        if (actor->IsChild()) {
            return true;
        }
        if (const auto* actorRace = actor->GetRace(); actorRace && IsEffectiveChildRace(actorRace)) {
            return true;
        }
        if (adoptableFaction_ && actor->IsInFaction(adoptableFaction_)) {
            return true;
        }
        if (const auto* base = actor->GetActorBase()) {
            return IsEffectiveChild(base);
        }
        return false;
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
        if (HasFactionOnBaseAnyRank(base, adoptableFaction_)) {
            return true;
        }
        if (refr) {
            if (const auto* actor = refr->As<RE::Actor>(); actor && !actor->IsPlayerRef()) {
                return actor->IsInFaction(adoptableFaction_);
            }
        }
        return false;
    }

}  // namespace MARAS
