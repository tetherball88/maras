#include "maras/engine/ChildIdentityClassifier.h"

#include "maras/domain/lineage/ChildIdentityRules.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/FormUtils.h"
#include "maras/foundation/StrongIds.h"
#include "maras/foundation/StringUtils.h"

#include <array>
#include <cmath>
#include <sstream>
#include <string>
#include <unordered_map>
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

        [[nodiscard]] bool IsCanonicalSkyrimAdultRace(const RE::TESRace* race) noexcept {
            const std::uint32_t localId = GetSkyrimOriginLocalId(race);
            return (localId >= 0x013740u && localId <= 0x013749u) ||
                   localId == Domain::Lineage::kElderAdultRaceSkyrimLocalId;
        }

        [[nodiscard]] bool HasFaceRelatedDataOnRaceOrMorph(const RE::TESRace* race) noexcept {
            if (!race) {
                return false;
            }
            return (race->faceRelatedData[0] != nullptr || race->faceRelatedData[1] != nullptr) ||
                   (race->morphRace != nullptr &&
                    (race->morphRace->faceRelatedData[0] != nullptr ||
                     race->morphRace->faceRelatedData[1] != nullptr));
        }

        [[nodiscard]] bool HasHumanoidRigOrNpcKeyword(const RE::TESRace* race) noexcept {
            if (!race) {
                return false;
            }
            if (race->HasKeywordID(kActorTypeNpcKeywordFormId) || HasChildSkeletonModel(race)) {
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

        [[nodiscard]] bool HasPelvisSlotOrAdultTngKeyword(const RE::TESObjectARMO* skin) noexcept {
            if (!skin) {
                return false;
            }
            using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
            if (skin->HasPartOf(Slot::kModPelvisSecondary)) {
                return true;
            }
            for (const auto* arma : skin->armorAddons) {
                if (arma && arma->HasPartOf(Slot::kModPelvisSecondary)) {
                    return true;
                }
            }
            for (const auto* kw : skin->GetKeywords()) {
                if (!kw) {
                    continue;
                }
                const char* edid = Utils::GetFormEditorIDCStr(kw);
                const std::string_view sv = edid ? std::string_view{ edid } : std::string_view{};
                if (sv.starts_with("TNG_") &&
                    !Foundation::StringUtils::CaseInsensitiveEquals(sv, "TNG_Ignored") &&
                    !Foundation::StringUtils::CaseInsensitiveEquals(sv, "TNG_Excluded")) {
                    return true;
                }
            }
            return false;
        }

        [[nodiscard]] std::string NormalizeHeadAssetPathKey(const char* rawPath) {
            if (!rawPath || rawPath[0] == '\0') {
                return {};
            }
            std::string_view sv(rawPath);
            while (!sv.empty() &&
                   (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\\' || sv.front() == '/')) {
                sv.remove_prefix(1u);
            }
            while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t')) {
                sv.remove_suffix(1u);
            }
            std::string norm;
            norm.reserve(sv.size());
            for (const char ch : sv) {
                norm.push_back(ch == '/' ? '\\' : AsciiLower(ch));
            }
            if (norm.starts_with("data\\")) {
                norm.erase(0u, 5u);
            }
            if (norm.starts_with("meshes\\")) {
                norm.erase(0u, 7u);
            }
            return norm;
        }

        constexpr std::array<std::uint32_t, 11> kCanonicalAdultRaceLocalIds{ {
            0x013740u, 0x013741u, 0x013742u, 0x013743u, 0x013744u,
            0x013745u, 0x013746u, 0x013747u, 0x013748u, 0x013749u,
            Domain::Lineage::kElderAdultRaceSkyrimLocalId
        } };

        constexpr std::array<std::uint32_t, 5> kCanonicalChildRaceLocalIds{ {
            Domain::Lineage::kImperialRaceChildSkyrimLocalId,
            Domain::Lineage::kRedguardRaceChildSkyrimLocalId,
            Domain::Lineage::kNordRaceChildSkyrimLocalId,
            Domain::Lineage::kBretonRaceChildSkyrimLocalId,
            Domain::Lineage::kBretonRaceChildVampireSkyrimLocalId
        } };

        [[nodiscard]] bool HasJuvenileRaceHeight(const RE::TESRace* race) noexcept {
            if (!race) {
                return false;
            }
            const float m = race->data.height[RE::SEXES::kMale];
            const float f = race->data.height[RE::SEXES::kFemale];
            return std::isfinite(m) && std::isfinite(f) &&
                   m > Domain::Lineage::kMinValidRaceHeight &&
                   m <= Domain::Lineage::kMaxJuvenileRaceHeight &&
                   f > Domain::Lineage::kMinValidRaceHeight &&
                   f <= Domain::Lineage::kMaxJuvenileRaceHeight;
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

    bool ChildIdentityClassifier::IsKnownAdultFaceHeadPart(
        const RE::BGSHeadPart* facePart) const noexcept {
        if (!facePart || facePart->type.get() != RE::BGSHeadPart::HeadPartType::kFace) {
            return false;
        }
        if (adultFaceParts_.contains(facePart)) {
            return true;
        }
        if (const std::string normModel = NormalizeHeadAssetPathKey(facePart->model.c_str());
            !normModel.empty() && adultFaceModels_.contains(normModel)) {
            return true;
        }
        const char* rawTri =
            facePart->morphs[RE::BGSHeadPart::MorphIndices::kChargenMorph].model.c_str();
        if (const std::string normTri = NormalizeHeadAssetPathKey(rawTri);
            !normTri.empty() && adultFaceTris_.contains(normTri)) {
            return true;
        }
        return false;
    }

    bool ChildIdentityClassifier::HasAdultBodyOrHeadSignature(const RE::TESRace* race) const noexcept {
        if (!race) {
            return false;
        }
        if (HasPelvisSlotOrAdultTngKeyword(race->skin)) {
            return true;
        }
        for (std::size_t idx = 0; idx < RE::SEXES::kTotal; ++idx) {
            const auto* fr = race->faceRelatedData[idx];
            if (!fr || !fr->headParts) {
                continue;
            }
            for (const auto* hp : *fr->headParts) {
                if (hp && IsKnownAdultFaceHeadPart(hp)) {
                    return true;
                }
            }
        }
        return false;
    }

    bool ChildIdentityClassifier::DoesArmaTargetCanonicalChildRacesOnly(
        const RE::TESObjectARMA* arma) const noexcept {
        if (!arma) {
            return false;
        }
        // Inspect arma->race and arma->additionalRaces directly instead of calling
        // TESObjectARMA::IsValidRace(canonChildRace), because IsValidRace matches indirectly via
        // canonChildRace->armorParentRace == DefaultRace (0x000019), which playable-child overhauls
        // set on NordRaceChild so children can equip adult DefaultRace outfits.
        constexpr std::uint32_t kDefaultRaceSkyrimLocalId = 0x000019u;
        bool matchesCanonicalChild = false;
        auto inspectDirectRace = [&](const RE::TESRace* r) noexcept -> bool {
            if (!r) {
                return true;
            }
            const std::uint32_t skyrimId = GetSkyrimOriginLocalId(r);
            if (skyrimId == kDefaultRaceSkyrimLocalId) {
                return true;
            }
            if (Domain::Lineage::IsCanonicalSkyrimChildRaceLocalId(skyrimId)) {
                matchesCanonicalChild = true;
                return true;
            }
            if (IsCanonicalSkyrimAdultRace(r)) {
                return false;
            }
            if (!r->data.flags.any(RE::RACE_DATA::Flag::kChild) &&
                !HasJuvenileRaceHeight(r)) {
                return false;
            }
            return true;
        };
        if (!inspectDirectRace(arma->race)) {
            return false;
        }
        for (const auto* r : arma->additionalRaces) {
            if (!inspectDirectRace(r)) {
                return false;
            }
        }
        return matchesCanonicalChild;
    }

    bool ChildIdentityClassifier::DoesSkinResolveCanonicalChildBodyOnly(
        const RE::TESObjectARMO* skin,
        const RE::TESRace* race) const noexcept {
        if (!skin || !race) {
            return false;
        }
        using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
        bool resolvesChildBody = false;
        bool resolvesAdultBody = false;
        auto* mutRace = const_cast<RE::TESRace*>(race);
        for (const auto* arma : skin->armorAddons) {
            if (!arma || !arma->HasPartOf(Slot::kBody) || !arma->IsValidRace(mutRace)) {
                continue;
            }
            const bool isCanonicalChildArma =
                (GetSkyrimOriginLocalId(arma) ==
                 Domain::Lineage::kNakedTorsoChildArmaSkyrimLocalId) ||
                (arma->race &&
                 Domain::Lineage::IsCanonicalSkyrimChildRaceLocalId(
                     GetSkyrimOriginLocalId(arma->race))) ||
                DoesArmaTargetCanonicalChildRacesOnly(arma);
            if (isCanonicalChildArma) {
                resolvesChildBody = true;
            } else {
                resolvesAdultBody = true;
            }
        }
        return resolvesChildBody && !resolvesAdultBody;
    }

    bool ChildIdentityClassifier::HasRaceAdultSignature(const RE::TESRace* race) const noexcept {
        if (!race || IsEffectiveChildRace(race)) {
            return false;
        }
        if (IsCanonicalSkyrimAdultRace(race) || HasAdultBodyOrHeadSignature(race)) {
            return true;
        }
        if (race->skin && !DoesSkinResolveCanonicalChildBodyOnly(race->skin, race)) {
            const std::uint32_t skinSkyrimId = GetSkyrimOriginLocalId(race->skin);
            if (skinSkyrimId == Domain::Lineage::kSkinNakedAdultSkyrimLocalId ||
                skinSkyrimId == Domain::Lineage::kSkinNakedBeastSkyrimLocalId ||
                sharedAdultSkins_.contains(race->skin)) {
                return true;
            }
        }
        return false;
    }

    bool ChildIdentityClassifier::EvaluateRaceDirect(const RE::TESRace* race) const noexcept {
        if (!race || race->IsDeleted()) {
            return false;
        }

        const bool hasChildFlag = race->data.flags.any(RE::RACE_DATA::Flag::kChild);
        const bool hasFaceGenHead = race->data.flags.all(RE::RACE_DATA::Flag::kFaceGenHead);
        const bool hasFaceRelatedData = HasFaceRelatedDataOnRaceOrMorph(race);
        const bool hasHumanoidRigOrNpc = HasHumanoidRigOrNpcKeyword(race);
        const bool isNonHumanoid = IsNonHumanoidCreatureOrAnimalRace(race);
        const std::uint32_t ownSkyrimId = GetSkyrimOriginLocalId(race);

        bool hasDefaultChildVoice = false;
        for (const auto* vt : race->defaultVoiceTypes) {
            if (IsChildVoiceType(vt)) {
                hasDefaultChildVoice = true;
                break;
            }
        }

        bool usesSharedAdultSkin = false;
        bool sharesCanonicalChildSkin = false;
        if (race->skin) {
            if (DoesSkinResolveCanonicalChildBodyOnly(race->skin, race)) {
                usesSharedAdultSkin = false;
                sharesCanonicalChildSkin = true;
            } else {
                const std::uint32_t skinSkyrimId = GetSkyrimOriginLocalId(race->skin);
                usesSharedAdultSkin =
                    skinSkyrimId == Domain::Lineage::kSkinNakedAdultSkyrimLocalId ||
                    skinSkyrimId == Domain::Lineage::kSkinNakedBeastSkyrimLocalId ||
                    sharedAdultSkins_.contains(race->skin);
                if (!usesSharedAdultSkin && canonicalChildCustomSkins_.contains(race->skin)) {
                    sharesCanonicalChildSkin = true;
                }
            }
        }

        bool hasChildArmorParent = false;
        if (const auto* armorParent = race->armorParentRace;
            armorParent && armorParent != race && IsStructurallyHumanoidRace(armorParent)) {
            if (armorParent->data.flags.any(RE::RACE_DATA::Flag::kChild) ||
                Domain::Lineage::IsCanonicalSkyrimChildRaceLocalId(GetSkyrimOriginLocalId(armorParent))) {
                hasChildArmorParent = true;
            }
        }

        const char* rawEdid = Utils::GetFormEditorIDCStr(race);
        return Domain::Lineage::IsEffectiveChildRaceRecord(Domain::Lineage::ChildRaceIdentityProbe{
            .hasChildFlag = hasChildFlag,
            .hasFaceGenHead = hasFaceGenHead,
            .hasFaceRelatedData = hasFaceRelatedData,
            .hasHumanoidRigOrNpcKeyword = hasHumanoidRigOrNpc,
            .isNonHumanoidCreatureOrAnimal = isNonHumanoid,
            .usesSharedAdultSkin = usesSharedAdultSkin,
            .hasAdultBodyOrHeadSignature = HasAdultBodyOrHeadSignature(race),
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
        canonicalChildCustomSkins_.clear();
        sharedAdultSkins_.clear();
        adultFaceParts_.clear();
        adultFaceModels_.clear();
        adultFaceTris_.clear();

        auto* dataHandler = RE::TESDataHandler::GetSingleton();
        if (!dataHandler) {
            MARAS_LOG_WARN("[ChildIdentity] TESDataHandler unavailable at kDataLoaded");
            return;
        }

        maleChildVoice_ = dataHandler->LookupForm<RE::BGSVoiceType>(
            Domain::Lineage::kMaleChildVoiceSkyrimLocalId, "Skyrim.esm");
        femaleChildVoice_ = dataHandler->LookupForm<RE::BGSVoiceType>(
            Domain::Lineage::kFemaleChildVoiceSkyrimLocalId, "Skyrim.esm");
        adoptableFaction_ = FormCache::GetSingleton().GetBYOHRelationshipAdoptableFaction();

        const auto* skinNaked = dataHandler->LookupForm<RE::TESObjectARMO>(
            Domain::Lineage::kSkinNakedAdultSkyrimLocalId, "Skyrim.esm");
        const auto* skinNakedBeast = dataHandler->LookupForm<RE::TESObjectARMO>(
            Domain::Lineage::kSkinNakedBeastSkyrimLocalId, "Skyrim.esm");
        if (skinNaked) {
            sharedAdultSkins_.insert(skinNaked);
        }
        if (skinNakedBeast) {
            sharedAdultSkins_.insert(skinNakedBeast);
        }

        // Seed sharedAdultSkins_ from all 11 canonical Skyrim.esm adult races FIRST so a
        // universal custom skin ARMO shared by adult and child races never evades sharedAdultSkins_.
        for (const std::uint32_t adultLocalId : kCanonicalAdultRaceLocalIds) {
            if (const auto* ar = dataHandler->LookupForm<RE::TESRace>(adultLocalId, "Skyrim.esm");
                ar && ar->skin) {
                sharedAdultSkins_.insert(ar->skin);
            }
        }

        for (const std::uint32_t childLocalId : kCanonicalChildRaceLocalIds) {
            if (const auto* cr = dataHandler->LookupForm<RE::TESRace>(childLocalId, "Skyrim.esm");
                cr && cr->skin && !sharedAdultSkins_.contains(cr->skin)) {
                canonicalChildCustomSkins_.insert(cr->skin);
            }
        }

        const auto& races = dataHandler->GetFormArray<RE::TESRace>();

        // Pre-pass 0: Dynamically harvest adult kFace BGSHeadParts, .nif models, and chargen .tri
        // paths from loaded adult TESRaces and adult-only validRaces FormLists (zero hardcoded paths).
        // Resilient to playable-child overhauls (e.g. RS Elven & Beast Children) appending child races
        // into shared vanilla HeadParts* FormLists.
        {
            std::unordered_set<const RE::TESRace*> adultSeedRaces;
            std::unordered_set<const RE::TESRace*> knownChildSeedRaces;
            std::unordered_set<const RE::BGSHeadPart*> protectedChildParts;
            std::unordered_set<const RE::BGSHeadPart*> juvenileRaceFaceParts;
            std::unordered_set<std::string> protectedChildModels;
            std::unordered_set<std::string> protectedChildTris;

            for (const auto* race : races) {
                if (!race || race->IsDeleted()) {
                    continue;
                }
                const bool isCanonChild =
                    Domain::Lineage::IsCanonicalSkyrimChildRaceLocalId(GetSkyrimOriginLocalId(race));
                if (race->data.flags.any(RE::RACE_DATA::Flag::kChild) || isCanonChild) {
                    if (race->data.flags.all(RE::RACE_DATA::Flag::kFaceGenHead)) {
                        knownChildSeedRaces.insert(race);
                        for (std::size_t idx = 0; idx < RE::SEXES::kTotal; ++idx) {
                            const auto* fr = race->faceRelatedData[idx];
                            if (!fr || !fr->headParts) {
                                continue;
                            }
                            for (const auto* hp : *fr->headParts) {
                                if (!hp || hp->IsDeleted() ||
                                    hp->type.get() != RE::BGSHeadPart::HeadPartType::kFace) {
                                    continue;
                                }
                                protectedChildParts.insert(hp);
                                juvenileRaceFaceParts.insert(hp);
                                if (auto m = NormalizeHeadAssetPathKey(hp->model.c_str()); !m.empty()) {
                                    protectedChildModels.insert(std::move(m));
                                }
                                const char* tri =
                                    hp->morphs[RE::BGSHeadPart::MorphIndices::kChargenMorph].model.c_str();
                                if (auto t = NormalizeHeadAssetPathKey(tri); !t.empty()) {
                                    protectedChildTris.insert(std::move(t));
                                }
                            }
                        }
                    }
                    continue;
                }
                if (!IsStructurallyHumanoidRace(race)) {
                    continue;
                }
                if (IsCanonicalSkyrimAdultRace(race) || !HasJuvenileRaceHeight(race)) {
                    adultSeedRaces.insert(race);
                } else {
                    for (std::size_t idx = 0; idx < RE::SEXES::kTotal; ++idx) {
                        const auto* fr = race->faceRelatedData[idx];
                        if (!fr || !fr->headParts) {
                            continue;
                        }
                        for (const auto* hp : *fr->headParts) {
                            if (hp && !hp->IsDeleted() &&
                                hp->type.get() == RE::BGSHeadPart::HeadPartType::kFace) {
                                juvenileRaceFaceParts.insert(hp);
                            }
                        }
                    }
                }
            }

            std::unordered_map<const RE::BGSListForm*, bool> listIsAdultFacePool;
            auto isAdultFaceList = [&](const RE::BGSListForm* list) {
                if (!list) {
                    return false;
                }
                if (const auto it = listIsAdultFacePool.find(list); it != listIsAdultFacePool.end()) {
                    return it->second;
                }
                bool hasAdult = false;
                bool hasCanonicalAdult = false;
                bool hasChild = false;
                for (const auto* f : list->forms) {
                    const auto* r = f ? f->As<RE::TESRace>() : nullptr;
                    if (!r) {
                        continue;
                    }
                    if (knownChildSeedRaces.contains(r)) {
                        hasChild = true;
                    }
                    if (adultSeedRaces.contains(r)) {
                        hasAdult = true;
                        if (IsCanonicalSkyrimAdultRace(r)) {
                            hasCanonicalAdult = true;
                        }
                    }
                }
                const bool ok = hasAdult && (!hasChild || hasCanonicalAdult);
                listIsAdultFacePool.emplace(list, ok);
                return ok;
            };
            auto recordAdultFacePart = [&](const RE::BGSHeadPart* hp) {
                if (protectedChildParts.contains(hp)) {
                    return;
                }
                adultFaceParts_.insert(hp);
                if (auto m = NormalizeHeadAssetPathKey(hp->model.c_str());
                    !m.empty() && !protectedChildModels.contains(m)) {
                    adultFaceModels_.insert(std::move(m));
                }
                const char* tri =
                    hp->morphs[RE::BGSHeadPart::MorphIndices::kChargenMorph].model.c_str();
                if (auto t = NormalizeHeadAssetPathKey(tri);
                    !t.empty() && !protectedChildTris.contains(t)) {
                    adultFaceTris_.insert(std::move(t));
                }
            };

            for (const auto* race : adultSeedRaces) {
                for (std::size_t idx = 0; idx < RE::SEXES::kTotal; ++idx) {
                    const auto* fr = race->faceRelatedData[idx];
                    if (!fr || !fr->headParts) {
                        continue;
                    }
                    for (const auto* hp : *fr->headParts) {
                        if (!hp || hp->IsDeleted() ||
                            hp->flags.all(RE::BGSHeadPart::Flag::kIsExtraPart) ||
                            hp->type.get() != RE::BGSHeadPart::HeadPartType::kFace ||
                            protectedChildParts.contains(hp)) {
                            continue;
                        }
                        recordAdultFacePart(hp);
                    }
                }
            }
            for (const auto* hp : dataHandler->GetFormArray<RE::BGSHeadPart>()) {
                if (!hp || hp->IsDeleted() ||
                    hp->flags.all(RE::BGSHeadPart::Flag::kIsExtraPart) ||
                    hp->type.get() != RE::BGSHeadPart::HeadPartType::kFace ||
                    protectedChildParts.contains(hp) ||
                    juvenileRaceFaceParts.contains(hp) ||
                    !isAdultFaceList(hp->validRaces)) {
                    continue;
                }
                recordAdultFacePart(hp);
            }
        }

        // Pre-pass 1: collect skins used by structurally adult / creature / non-juvenile races
        // without letting child-bodied vampire/quest races poison dedicated child skins.
        for (const auto* race : races) {
            if (!race || race->IsDeleted() || !race->skin) {
                continue;
            }
            if (race->data.flags.any(RE::RACE_DATA::Flag::kChild) ||
                Domain::Lineage::IsCanonicalSkyrimChildRaceLocalId(GetSkyrimOriginLocalId(race)) ||
                canonicalChildCustomSkins_.contains(race->skin)) {
                continue;
            }
            if (IsCanonicalSkyrimAdultRace(race) ||
                !IsStructurallyHumanoidRace(race) ||
                !HasJuvenileRaceHeight(race) ||
                HasAdultBodyOrHeadSignature(race)) {
                sharedAdultSkins_.insert(race->skin);
            }
        }

        // Pass 1: direct flag + canonical FormID / voice / skin / skeleton / stature+EDID signals.
        for (const auto* race : races) {
            if (!race || race->IsDeleted()) {
                continue;
            }
            if (EvaluateRaceDirect(race)) {
                effectiveChildRaceIds_.insert(race->GetFormID());
            }
        }

        // Pass 2: catch custom humanoid child races whose armorParentRace is another stripped custom child race.
        for (const auto* race : races) {
            if (!race || race->IsDeleted() || effectiveChildRaceIds_.contains(race->GetFormID())) {
                continue;
            }
            if (!IsStructurallyHumanoidRace(race) ||
                !HasJuvenileRaceHeight(race) ||
                HasAdultBodyOrHeadSignature(race)) {
                continue;
            }
            if (race->skin &&
                sharedAdultSkins_.contains(race->skin) &&
                !DoesSkinResolveCanonicalChildBodyOnly(race->skin, race)) {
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

        const bool hasChildVoice = IsChildVoiceType(base->voiceType);
        const bool isInAdoptableFaction =
            liveInAdoptableFaction ||
            (adoptableFaction_ && HasFactionOnBaseAnyRank(base, adoptableFaction_));

        return Domain::Lineage::IsEffectiveChildNpcRecord(Domain::Lineage::ChildNpcIdentityProbe{
            .isPlayer = false,
            .isHumanoidRace = isHumanoid,
            .isEffectiveChildRace = false,
            .hasAdultRaceSignature = HasRaceAdultSignature(race),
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
