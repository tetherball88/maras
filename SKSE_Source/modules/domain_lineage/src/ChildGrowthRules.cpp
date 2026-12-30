#include "maras/domain/lineage/ChildGrowthRules.h"

#include "maras/foundation/Logging.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <functional>
#include <random>

namespace MARAS::Domain::Lineage {

    std::optional<SkillIndex> ParseSkillIndex(std::string_view rawSkillName) {
        std::string clean;
        clean.reserve(rawSkillName.size());
        for (char c : rawSkillName) {
            if (c != '_' && c != '-' && c != ' ') {
                clean.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
            }
        }
        if (clean == "onehanded") return SkillIndex::OneHanded;
        if (clean == "twohanded") return SkillIndex::TwoHanded;
        if (clean == "archery" || clean == "marksman") return SkillIndex::Archery;
        if (clean == "block") return SkillIndex::Block;
        if (clean == "smithing") return SkillIndex::Smithing;
        if (clean == "heavyarmor") return SkillIndex::HeavyArmor;
        if (clean == "lightarmor") return SkillIndex::LightArmor;
        if (clean == "pickpocket") return SkillIndex::Pickpocket;
        if (clean == "lockpicking") return SkillIndex::Lockpicking;
        if (clean == "sneak") return SkillIndex::Sneak;
        if (clean == "alchemy") return SkillIndex::Alchemy;
        if (clean == "speech" || clean == "speechcraft") return SkillIndex::Speech;
        if (clean == "alteration") return SkillIndex::Alteration;
        if (clean == "conjuration") return SkillIndex::Conjuration;
        if (clean == "destruction") return SkillIndex::Destruction;
        if (clean == "illusion") return SkillIndex::Illusion;
        if (clean == "restoration") return SkillIndex::Restoration;
        if (clean == "enchanting") return SkillIndex::Enchanting;
        return std::nullopt;
    }

    std::array<SkillIndex, 4> GetSignatureSkillsForSkillType(SkillType skillType) noexcept {
        switch (skillType) {
            case SkillType::Warrior:
                return { SkillIndex::OneHanded, SkillIndex::TwoHanded, SkillIndex::HeavyArmor, SkillIndex::Block };
            case SkillType::Mage:
                return { SkillIndex::Destruction, SkillIndex::Restoration, SkillIndex::Alteration, SkillIndex::Conjuration };
            case SkillType::Rogue:
                return { SkillIndex::Sneak, SkillIndex::OneHanded, SkillIndex::LightArmor, SkillIndex::Pickpocket };
            case SkillType::Craftsman:
                return { SkillIndex::Smithing, SkillIndex::Enchanting, SkillIndex::Alchemy, SkillIndex::HeavyArmor };
            case SkillType::Ranger:
                return { SkillIndex::Archery, SkillIndex::LightArmor, SkillIndex::Sneak, SkillIndex::Alchemy };
            case SkillType::Orator:
                return { SkillIndex::Speech, SkillIndex::Illusion, SkillIndex::Restoration, SkillIndex::OneHanded };
            default:
                return { SkillIndex::OneHanded, SkillIndex::Block, SkillIndex::HeavyArmor, SkillIndex::LightArmor };
        }
    }

    std::array<SkillIndex, 4> ResolveSignatureSkillsFromArray(
        const std::array<float, 18>& baseSkills,
        SkillType fallbackSkillType) noexcept {
        std::array<std::pair<float, SkillIndex>, 18> scored{};
        float minSkill = 10000.0f;
        float maxSkill = -10000.0f;
        for (std::size_t i = 0; i < 18u; ++i) {
            scored[i] = { baseSkills[i], static_cast<SkillIndex>(i) };
            minSkill = std::min(minSkill, baseSkills[i]);
            maxSkill = std::max(maxSkill, baseSkills[i]);
        }
        if (maxSkill > minSkill + 0.5f) {
            std::stable_sort(scored.begin(), scored.end(), [](const auto& a, const auto& b) {
                return a.first > b.first;
            });
            return { scored[0].second, scored[1].second, scored[2].second, scored[3].second };
        }
        return GetSignatureSkillsForSkillType(fallbackSkillType);
    }

    std::array<float, 3> GetHMSWeightsForSkillType(SkillType skillType) noexcept {
        switch (skillType) {
            case SkillType::Warrior:
                return { 0.65f, 0.05f, 0.30f };
            case SkillType::Mage:
                return { 0.25f, 0.65f, 0.10f };
            case SkillType::Rogue:
                return { 0.30f, 0.10f, 0.60f };
            case SkillType::Craftsman:
                return { 0.50f, 0.20f, 0.30f };
            case SkillType::Ranger:
                return { 0.35f, 0.10f, 0.55f };
            case SkillType::Orator:
                return { 0.40f, 0.40f, 0.20f };
            default:
                return { 0.50f, 0.20f, 0.30f };
        }
    }

    int GetSocialClassRankOrder(SocialClass socialClass) noexcept {
        switch (socialClass) {
            case SocialClass::Outcast:   return 0;
            case SocialClass::Poverty:   return 1;
            case SocialClass::Working:   return 2;
            case SocialClass::Middle:    return 3;
            case SocialClass::Religious: return 4;
            case SocialClass::Wealthy:   return 5;
            case SocialClass::Nobles:    return 6;
            case SocialClass::Rulers:    return 7;
            default:                     return 1;
        }
    }

    float NormalizeClassSkillWeight(float rawBonus) noexcept {
        if (rawBonus <= 0.0f) {
            return 0.0f;
        }
        return std::clamp(rawBonus, 1.0f, 5.0f);
    }

    std::uint16_t ComputeEffectiveChildLevel(std::uint16_t playerLevel) noexcept {
        return static_cast<std::uint16_t>(std::clamp<int>(static_cast<int>(playerLevel), 10, 50));
    }

    std::uint8_t ComputeBioParentSkillBonus(std::uint16_t parentLevel) noexcept {
        const float t = std::clamp((static_cast<float>(parentLevel) - 1.0f) / 49.0f, 0.0f, 1.0f);
        return static_cast<std::uint8_t>(std::lround(2.0f + 6.0f * t));
    }

    std::uint8_t ComputeGuardianSkillBonus(std::uint16_t guardianLevel) noexcept {
        const float t = std::clamp((static_cast<float>(guardianLevel) - 1.0f) / 49.0f, 0.0f, 1.0f);
        return static_cast<std::uint8_t>(std::lround(2.0f + 5.0f * t));
    }

    AdultChildRpgBuild ComputeAdultChildRpgBuild(const AdultChildRpgInput& input) noexcept {
        AdultChildRpgBuild out{};
        out.effectiveLevel = ComputeEffectiveChildLevel(input.playerLevel);
        const float levelFactor =
            std::clamp((static_cast<float>(out.effectiveLevel) - 10.0f) / 40.0f, 0.0f, 1.0f);

        std::array<float, 18> skillVals{};
        for (std::size_t i = 0; i < 18u; ++i) {
            skillVals[i] = 15.0f + input.racialSkillBoosts[i] +
                           static_cast<float>(input.bioSkillBonuses[i]) +
                           static_cast<float>(input.guardianSkillBonuses[i]);
        }

        const float pointsPerWeight = 5.0f + 11.0f * levelFactor;
        for (const auto& sg : input.classSkills) {
            const auto sIdx = static_cast<std::size_t>(sg.skill);
            if (sIdx < 18u) {
                skillVals[sIdx] += NormalizeClassSkillWeight(sg.bonus) * pointsPerWeight;
            }
        }
        for (const auto& sb : input.daedricSkills) {
            const auto sIdx = static_cast<std::size_t>(sb.skill);
            if (sIdx < 18u) {
                skillVals[sIdx] += sb.bonus;
            }
        }

        for (std::size_t i = 0; i < 18u; ++i) {
            const float clamped = std::clamp(skillVals[i], 15.0f, 100.0f);
            out.skills[i] = static_cast<std::uint8_t>(std::lround(clamped));
        }

        std::array<float, 3> bioHMS{ 0.50f, 0.25f, 0.25f };
        if (!input.bioParentSkillTypes.empty()) {
            std::array<float, 3> bioSum{ 0.0f, 0.0f, 0.0f };
            for (const SkillType st : input.bioParentSkillTypes) {
                const auto w = GetHMSWeightsForSkillType(st);
                bioSum[0] += w[0];
                bioSum[1] += w[1];
                bioSum[2] += w[2];
            }
            const float inv = 1.0f / static_cast<float>(input.bioParentSkillTypes.size());
            bioHMS[0] = bioSum[0] * inv;
            bioHMS[1] = bioSum[1] * inv;
            bioHMS[2] = bioSum[2] * inv;
        }

        const float hWeight = 0.85f * input.classHmsWeights[0] + 0.15f * bioHMS[0];
        const float mWeight = 0.85f * input.classHmsWeights[1] + 0.15f * bioHMS[1];
        const float sWeight = 0.85f * input.classHmsWeights[2] + 0.15f * bioHMS[2];
        const float totalBonusPool = 80.0f + 320.0f * levelFactor;
        const float beastbloodHealthBonus = input.hasBeastblood ? 25.0f : 0.0f;
        const float beastbloodStaminaBonus = input.hasBeastblood ? 50.0f : 0.0f;

        const float finalHealth =
            std::round(100.0f + totalBonusPool * hWeight + input.daedricBonusHealth + beastbloodHealthBonus);
        const float finalMagicka =
            std::round(100.0f + totalBonusPool * mWeight + input.daedricBonusMagicka);
        const float finalStamina =
            std::round(100.0f + totalBonusPool * sWeight + input.daedricBonusStamina + beastbloodStaminaBonus);

        out.health = static_cast<std::uint16_t>(std::clamp(finalHealth, 50.0f, 2000.0f));
        out.magicka = static_cast<std::uint16_t>(std::clamp(finalMagicka, 50.0f, 2000.0f));
        out.stamina = static_cast<std::uint16_t>(std::clamp(finalStamina, 50.0f, 2000.0f));

        float confidence = 2.0f;
        float morality = 3.0f;
        if (!input.guardianConfidences.empty()) {
            float confSum = 0.0f;
            for (const float c : input.guardianConfidences) {
                confSum += c;
            }
            confidence = std::clamp(
                std::round(confSum / static_cast<float>(input.guardianConfidences.size())),
                1.0f, 4.0f);
        }
        if (!input.guardianMoralities.empty()) {
            float moralSum = 0.0f;
            for (const float m : input.guardianMoralities) {
                moralSum += m;
            }
            morality = std::clamp(
                std::round(moralSum / static_cast<float>(input.guardianMoralities.size())),
                0.0f, 3.0f);
        }
        if (input.classMoralityOverride >= 0.0f) {
            morality = input.classMoralityOverride;
        }
        confidence = std::max(confidence, input.classMinConfidence);

        out.aggression = 1u;
        out.confidence = static_cast<std::uint8_t>(std::clamp<long>(std::lround(confidence), 0l, 4l));
        out.assistance = 2u;
        out.morality = static_cast<std::uint8_t>(std::clamp<long>(std::lround(morality), 0l, 3l));
        return out;
    }

    std::int32_t ComputeAdultChildStartingGold(SocialClass socialClass) noexcept {
        switch (socialClass) {
            case SocialClass::Outcast:
            case SocialClass::Poverty:
                return 25;
            case SocialClass::Working:
                return 50;
            case SocialClass::Middle:
            case SocialClass::Religious:
                return 100;
            case SocialClass::Wealthy:
                return 250;
            case SocialClass::Nobles:
            case SocialClass::Rulers:
                return 500;
            default:
                return 50;
        }
    }

    MorwhaSpawnPlan PlanMorwhaChildSpawn(
        Foundation::FormRawId bioMotherFormId,
        Foundation::FormRawId bioFatherFormId,
        Foundation::FormRawId parkedChildRefId,
        Foundation::FormRawId parkedChildBaseId,
        bool isAdultStage) noexcept {
        MorwhaSpawnPlan plan{};

        auto sanitizeDonor = [](Foundation::FormRawId id) noexcept -> Foundation::FormRawId {
            const std::uint32_t raw = id.raw();
            if (!Foundation::HasPhysicalActorRawId(raw) || raw == 0xFFFFFFFFu) {
                return {};
            }
            return id;
        };

        const Foundation::FormRawId cleanA = sanitizeDonor(bioMotherFormId);
        Foundation::FormRawId cleanB = sanitizeDonor(bioFatherFormId);
        if (!cleanA.IsNull() && cleanA == cleanB) {
            cleanB = {};
        }

        if (!cleanA.IsNull() && !cleanB.IsNull()) {
            plan.donorMode = MorwhaSpawnDonorMode::TwoDonorOffspring;
            plan.donorA = cleanA;
            plan.donorB = cleanB;
        } else if (!cleanA.IsNull()) {
            plan.donorMode = MorwhaSpawnDonorMode::OneDonorRelative;
            plan.donorA = cleanA;
        } else if (!cleanB.IsNull()) {
            plan.donorMode = MorwhaSpawnDonorMode::OneDonorRelative;
            plan.donorA = cleanB;
        } else {
            plan.donorMode = MorwhaSpawnDonorMode::ZeroDonorProcedural;
        }

        if (isAdultStage) {
            const Foundation::FormRawId cleanRef = sanitizeDonor(parkedChildRefId);
            const Foundation::FormRawId cleanBase = sanitizeDonor(parkedChildBaseId);
            if (!cleanRef.IsNull()) {
                plan.useGrowUpFromChild = true;
                plan.growUpSourceChild = cleanRef;
            } else if (!cleanBase.IsNull()) {
                plan.useGrowUpFromChild = true;
                plan.growUpSourceChild = cleanBase;
            }
        }

        return plan;
    }

    std::uint32_t FmrRaceIndexToVanillaSkyrimRaceLocalId(std::uint8_t fmrRaceIndex) noexcept {
        // Matches Fertility Mode Reloaded (_JSW_BB_Storage.BirthMotherRace) 0..9 order:
        // 0=Argonian, 1=Breton, 2=Dark Elf, 3=High Elf, 4=Imperial, 5=Khajiit, 6=Nord, 7=Orc, 8=Redguard, 9=Wood Elf
        switch (fmrRaceIndex) {
            case 0u: return 0x013740u;
            case 1u: return 0x013741u;
            case 2u: return 0x013742u;
            case 3u: return 0x013743u;
            case 4u: return 0x013744u;
            case 5u: return 0x013745u;
            case 6u: return 0x013746u;
            case 7u: return 0x013747u;
            case 8u: return 0x013748u;
            case 9u: return 0x013749u;
            default: return 0u;
        }
    }

    ChildRaceFallbackPlan PlanChildRaceFallback(const State::ChildRecord& record) noexcept {
        ChildRaceFallbackPlan plan{};
        const std::uint32_t selfRaw = record.childId.raw();

        auto isValidCandidate = [selfRaw](std::uint32_t raw) noexcept -> bool {
            return Foundation::HasPhysicalActorRawId(raw) && raw != 0xFFFFFFFFu && raw != selfRaw;
        };

        auto pushSource = [&](std::uint32_t raw) noexcept {
            if (!isValidCandidate(raw) || plan.sourceActorCount >= plan.sourceActorIds.size()) {
                return;
            }
            for (std::uint8_t i = 0u; i < plan.sourceActorCount; ++i) {
                if (plan.sourceActorIds[i].raw() == raw) {
                    return;
                }
            }
            plan.sourceActorIds[plan.sourceActorCount++] = Foundation::FormRawId{ raw };
        };

        auto pushParent = [&](std::uint32_t raw) noexcept {
            if (!isValidCandidate(raw) || plan.parentActorCount >= plan.parentActorIds.size()) {
                return;
            }
            for (std::uint8_t i = 0u; i < plan.parentActorCount; ++i) {
                if (plan.parentActorIds[i].raw() == raw) {
                    return;
                }
            }
            plan.parentActorIds[plan.parentActorCount++] = Foundation::FormRawId{ raw };
        };

        pushSource(record.trainingSourceChildId.raw());
        pushSource(record.trainingSourceBaseNpcId.raw());
        plan.savedVanillaRaceLocalId = FmrRaceIndexToVanillaSkyrimRaceLocalId(record.savedRaceIndex);

        const auto& sec = record.paternitySecret;
        const bool isBioSameAsPresumed =
            (!record.presumedFather.IsNull() && !record.bioFather.IsNull() &&
             record.presumedFather == record.bioFather);
        const bool secretFromPartnerActive =
            !sec.discovered &&
            (sec.isSecretForPartner ||
             (record.stage == Foundation::ChildStage::Unborn && sec.isPregnancySecretForPartner)) &&
            !sec.discoveredByPartner;
        const bool secretFromBioFatherActive =
            !sec.discovered && sec.isSecretForBioFather && !sec.discoveredByBioFather;
        const bool hideBioFather =
            !isBioSameAsPresumed && sec.HasActiveSecret() &&
            (secretFromPartnerActive || secretFromBioFatherActive);

        pushParent(record.bioMother.raw());
        if (!hideBioFather) {
            pushParent(record.bioFather.raw());
        }
        if (!record.isAdopted) {
            if (hideBioFather) {
                pushParent(record.presumedFather.raw());
            }
            pushParent(record.guardians.slotA.raw());
            pushParent(record.guardians.slotB.raw());
        }

        return plan;
    }

    bool ShouldParkPhysicalChildForTraining(
        std::uint32_t childRefId,
        bool morwhaAvailable) noexcept {
        if (!morwhaAvailable || !Foundation::HasPhysicalActorRawId(childRefId) || childRefId == 0xFFFFFFFFu) {
            return false;
        }
        return true;
    }

    void EvaluateChildBioLineageAtBirth(
        State::ChildRecord& record,
        const ParentLineageInput* bioMother,
        const ParentLineageInput* bioFather) noexcept {
        if (record.bioLineageEvaluated) {
            return;
        }
        record.bioSkillBonuses.fill(0);

        auto applyParent = [&](const ParentLineageInput* parent) {
            if (!parent || parent->actorId.IsNull() || parent->actorId.IsUnknownFather()) {
                return;
            }
            const std::uint8_t bonusPts = ComputeBioParentSkillBonus(parent->level);
            for (SkillIndex sig : parent->signatureSkills) {
                const auto sIdx = static_cast<std::size_t>(sig);
                if (sIdx < record.bioSkillBonuses.size()) {
                    const int nextVal = std::clamp(
                        static_cast<int>(record.bioSkillBonuses[sIdx]) + static_cast<int>(bonusPts),
                        0, 32);
                    record.bioSkillBonuses[sIdx] = static_cast<std::uint8_t>(nextVal);
                }
            }
        };

        applyParent(bioMother);
        applyParent(bioFather);
        record.bioLineageEvaluated = true;

        Foundation::LogInfo(
            "[ChildTraining] Evaluated bio-parent skill snapshot for child {:08X} ('{}')",
            record.childId.raw(), record.name);
    }

    void EvaluateChildGuardianLineageAtGraduation(
        State::ChildRecord& record,
        const ParentLineageInput* bioMother,
        const ParentLineageInput* bioFather,
        std::span<const ParentLineageInput> guardians,
        std::span<const std::string> completedDaedricBlessingIds) {
        if (!record.bioLineageEvaluated) {
            EvaluateChildBioLineageAtBirth(record, bioMother, bioFather);
        }

        if (!record.guardianLineageEvaluated) {
            record.guardianSkillBonuses.fill(0);
            for (const auto& g : guardians) {
                if (g.actorId.IsNull() || g.actorId.IsUnknownFather()) {
                    continue;
                }
                const std::uint8_t bonusPts = ComputeGuardianSkillBonus(g.level);
                for (SkillIndex sig : g.signatureSkills) {
                    const auto sIdx = static_cast<std::size_t>(sig);
                    if (sIdx < record.guardianSkillBonuses.size()) {
                        const int nextVal = std::clamp(
                            static_cast<int>(record.guardianSkillBonuses[sIdx]) + static_cast<int>(bonusPts),
                            0, 30);
                        record.guardianSkillBonuses[sIdx] = static_cast<std::uint8_t>(nextVal);
                    }
                }
            }
            record.guardianLineageEvaluated = true;
            Foundation::LogInfo(
                "[ChildTraining] Evaluated guardian mentorship skill snapshot for child {:08X} ('{}')",
                record.childId.raw(), record.name);
        }

        if (record.daedricBlessingId.empty()) {
            const bool playerIsBioParent =
                record.bioMother.IsPlayer() || record.bioFather.IsPlayer();
            const bool playerIsGuardian =
                record.guardians.HasGuardian(ActorId::Player());
            if ((playerIsBioParent || playerIsGuardian) && !completedDaedricBlessingIds.empty()) {
                const std::uint32_t seed =
                    record.childId.raw() ^
                    (record.bioMother.raw() << 1) ^
                    (record.bioFather.raw() << 2) ^
                    static_cast<std::uint32_t>(std::hash<std::string>{}(record.name));
                std::mt19937 blessingRng(seed ^ 0x9E3779B9u);
                std::uniform_int_distribution<std::size_t> dist(0, completedDaedricBlessingIds.size() - 1);
                record.daedricBlessingId = completedDaedricBlessingIds[dist(blessingRng)];
            } else {
                record.daedricBlessingId = "none";
            }
        }
    }

}  // namespace MARAS::Domain::Lineage
