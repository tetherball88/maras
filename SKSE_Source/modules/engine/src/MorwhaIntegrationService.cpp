#include "maras/engine/MorwhaIntegrationService.h"

#include "MORWHA_PublicAPI.h"
#include "maras/engine/EngineLogging.h"

#include <Windows.h>

#include <algorithm>
#include <cstring>

namespace MARAS {

    namespace {

        constexpr std::uint32_t kMaxMorwhaPerks = 64u;
        constexpr std::uint32_t kMaxMorwhaSpells = 64u;
        constexpr std::uint32_t kMaxMorwhaFactions = 32u;

        [[nodiscard]] MORWHA_DonorMode ToAbiDonorMode(Domain::Lineage::MorwhaSpawnDonorMode mode) noexcept {
            switch (mode) {
                case Domain::Lineage::MorwhaSpawnDonorMode::OneDonorRelative:
                    return MORWHA_DonorMode::OneDonorRelative;
                case Domain::Lineage::MorwhaSpawnDonorMode::TwoDonorOffspring:
                    return MORWHA_DonorMode::TwoDonorOffspring;
                case Domain::Lineage::MorwhaSpawnDonorMode::ZeroDonorProcedural:
                default:
                    return MORWHA_DonorMode::ZeroDonorProcedural;
            }
        }

        [[nodiscard]] MORWHA_AgeBracket ToAbiAgeBracket(MorwhaAgeBracket bracket) noexcept {
            switch (bracket) {
                case MorwhaAgeBracket::YoungAdult: return MORWHA_AgeBracket::YoungAdult;
                case MorwhaAgeBracket::Mature:     return MORWHA_AgeBracket::Mature;
                case MorwhaAgeBracket::MiddleAged: return MORWHA_AgeBracket::MiddleAged;
                case MorwhaAgeBracket::Elder:      return MORWHA_AgeBracket::Elder;
                case MorwhaAgeBracket::Child:      return MORWHA_AgeBracket::Child;
                case MorwhaAgeBracket::Auto:
                default:                           return MORWHA_AgeBracket::Auto;
            }
        }

        [[nodiscard]] MorwhaAgeBracket FromAbiAgeBracket(MORWHA_AgeBracket bracket) noexcept {
            switch (bracket) {
                case MORWHA_AgeBracket::YoungAdult: return MorwhaAgeBracket::YoungAdult;
                case MORWHA_AgeBracket::Mature:     return MorwhaAgeBracket::Mature;
                case MORWHA_AgeBracket::MiddleAged: return MorwhaAgeBracket::MiddleAged;
                case MORWHA_AgeBracket::Elder:      return MorwhaAgeBracket::Elder;
                case MORWHA_AgeBracket::Child:      return MorwhaAgeBracket::Child;
                case MORWHA_AgeBracket::Auto:
                default:                            return MorwhaAgeBracket::Auto;
            }
        }

        struct AbiPayloadBuffers {
            MORWHA_ArchetypeParams arch{};
            MORWHA_AiParams ai{};
            MORWHA_StatsParams stats{};
            std::vector<std::uint32_t> perks{};
            std::vector<std::uint32_t> spells{};
            std::vector<MORWHA_FactionRank> factions{};
            bool hasArch{ false };
            bool hasAi{ false };
            bool hasStats{ false };

            void Populate(
                const std::optional<MorwhaArchetypeSpec>& inArch,
                const std::optional<MorwhaAiSpec>& inAi,
                const std::optional<MorwhaStatsSpec>& inStats,
                std::string_view context) {
                if (inArch.has_value()) {
                    hasArch = true;
                    arch.structSize = sizeof(MORWHA_ArchetypeParams);
                    arch.voiceTypeFormId = inArch->voiceTypeFormId;
                    arch.npcClassFormId = inArch->npcClassFormId;
                    arch.combatStyleFormId = inArch->combatStyleFormId;
                    arch.defaultOutfitFormId = inArch->defaultOutfitFormId;
                    arch.sleepOutfitFormId = inArch->sleepOutfitFormId;
                    arch.crimeFactionFormId = inArch->crimeFactionFormId;
                    arch.faceTextureSetFormId = inArch->faceTextureSetFormId;
                }

                if (inAi.has_value()) {
                    hasAi = true;
                    ai.structSize = sizeof(MORWHA_AiParams);
                    ai.aggression = inAi->aggression;
                    ai.confidence = inAi->confidence;
                    ai.assistance = inAi->assistance;
                    ai.morality = inAi->morality;
                    ai.isProtected = inAi->isProtected;
                    ai.isEssential = inAi->isEssential;
                }

                if (inStats.has_value()) {
                    hasStats = true;
                    stats.structSize = sizeof(MORWHA_StatsParams);
                    stats.level = inStats->level;
                    stats.calcLevelMin = inStats->calcLevelMin;
                    stats.calcLevelMax = inStats->calcLevelMax;
                    stats.autoCalcStats = inStats->autoCalcStats;
                    stats.pcLevelMult = inStats->pcLevelMult;
                    stats.health = inStats->health;
                    stats.magicka = inStats->magicka;
                    stats.stamina = inStats->stamina;
                    std::memcpy(stats.skills, inStats->skills.data(), kMORWHA_SkillCount);
                    stats.replacePerks = inStats->replacePerks ? 1u : 0u;
                    stats.replaceSpells = inStats->replaceSpells ? 1u : 0u;
                    stats.replaceFactions = inStats->replaceFactions ? 1u : 0u;

                    if (inStats->perkFormIds.size() > kMaxMorwhaPerks) {
                        MARAS_LOG_WARN("[MorwhaIntegration] {}: clamping {} perks to ABI cap {}",
                                       context, inStats->perkFormIds.size(), kMaxMorwhaPerks);
                    }
                    const std::size_t perkCount = std::min<std::size_t>(inStats->perkFormIds.size(), kMaxMorwhaPerks);
                    perks.assign(inStats->perkFormIds.begin(), inStats->perkFormIds.begin() + perkCount);
                    stats.perkFormIds = perks.empty() ? nullptr : perks.data();
                    stats.perkCount = static_cast<std::uint32_t>(perks.size());

                    if (inStats->spellFormIds.size() > kMaxMorwhaSpells) {
                        MARAS_LOG_WARN("[MorwhaIntegration] {}: clamping {} spells to ABI cap {}",
                                       context, inStats->spellFormIds.size(), kMaxMorwhaSpells);
                    }
                    const std::size_t spellCount = std::min<std::size_t>(inStats->spellFormIds.size(), kMaxMorwhaSpells);
                    spells.assign(inStats->spellFormIds.begin(), inStats->spellFormIds.begin() + spellCount);
                    stats.spellFormIds = spells.empty() ? nullptr : spells.data();
                    stats.spellCount = static_cast<std::uint32_t>(spells.size());

                    if (inStats->factions.size() > kMaxMorwhaFactions) {
                        MARAS_LOG_WARN("[MorwhaIntegration] {}: clamping {} factions to ABI cap {}",
                                       context, inStats->factions.size(), kMaxMorwhaFactions);
                    }
                    const std::size_t facCount = std::min<std::size_t>(inStats->factions.size(), kMaxMorwhaFactions);
                    factions.reserve(facCount);
                    for (std::size_t i = 0; i < facCount; ++i) {
                        MORWHA_FactionRank fr{};
                        fr.factionFormId = inStats->factions[i].factionFormId;
                        fr.rank = inStats->factions[i].rank;
                        factions.push_back(fr);
                    }
                    stats.factions = factions.empty() ? nullptr : factions.data();
                    stats.factionCount = static_cast<std::uint32_t>(factions.size());
                }
            }
        };

        [[nodiscard]] std::string ReadFixedCString(const char* buf, std::size_t cap) {
            if (!buf || cap == 0) {
                return {};
            }
            const void* nul = std::memchr(buf, '\0', cap);
            const std::size_t len = nul ? static_cast<std::size_t>(static_cast<const char*>(nul) - buf) : cap;
            return std::string(buf, len);
        }

    }  // namespace

    struct MorwhaIntegrationService::ApiTable {
        using GetApiVersionFn = std::uint32_t (*)();
        using IsReadyFn = bool (*)();
        using SpawnMortalFn = bool (*)(const MORWHA_SpawnParams*, MORWHA_SpawnResult*);
        using UpdateMortalFn = bool (*)(const MORWHA_UpdateParams*);
        using GrowUpMortalFn = bool (*)(const MORWHA_GrowUpParams*, MORWHA_SpawnResult*);
        using GetMortalHeritageFn = bool (*)(std::uint32_t, MORWHA_HeritageInfo*);

        GetApiVersionFn getApiVersion{ nullptr };
        IsReadyFn isReady{ nullptr };
        SpawnMortalFn spawnMortal{ nullptr };
        UpdateMortalFn updateMortal{ nullptr };
        GrowUpMortalFn growUpMortal{ nullptr };
        GetMortalHeritageFn getMortalHeritage{ nullptr };
    };

    MorwhaIntegrationService& MorwhaIntegrationService::GetSingleton() {
        static MorwhaIntegrationService instance;
        return instance;
    }

    bool MorwhaIntegrationService::EnsureBound() {
        std::call_once(bindOnce_, [this]() {
            HMODULE mod = ::GetModuleHandleW(L"MORWHA.dll");
            if (!mod) {
                MARAS_LOG_DEBUG("[MorwhaIntegration] MORWHA.dll not loaded; fertility mods will handle child spawning");
                return;
            }

            static ApiTable table{};
            table.getApiVersion = reinterpret_cast<ApiTable::GetApiVersionFn>(
                ::GetProcAddress(mod, "MORWHA_GetApiVersion"));
            table.isReady = reinterpret_cast<ApiTable::IsReadyFn>(
                ::GetProcAddress(mod, "MORWHA_IsReady"));
            table.spawnMortal = reinterpret_cast<ApiTable::SpawnMortalFn>(
                ::GetProcAddress(mod, "MORWHA_SpawnMortal"));
            table.updateMortal = reinterpret_cast<ApiTable::UpdateMortalFn>(
                ::GetProcAddress(mod, "MORWHA_UpdateMortal"));
            table.growUpMortal = reinterpret_cast<ApiTable::GrowUpMortalFn>(
                ::GetProcAddress(mod, "MORWHA_GrowUpMortal"));
            table.getMortalHeritage = reinterpret_cast<ApiTable::GetMortalHeritageFn>(
                ::GetProcAddress(mod, "MORWHA_GetMortalHeritage"));

            if (!table.getApiVersion || !table.isReady || !table.spawnMortal ||
                !table.updateMortal || !table.growUpMortal || !table.getMortalHeritage) {
                MARAS_LOG_WARN("[MorwhaIntegration] MORWHA.dll loaded but missing required Public C ABI v1 exports");
                return;
            }

            const std::uint32_t ver = table.getApiVersion();
            if (ver != kMORWHA_ApiVersion) {
                MARAS_LOG_WARN("[MorwhaIntegration] MORWHA.dll ABI version mismatch (expected {}, got {})",
                               kMORWHA_ApiVersion, ver);
                return;
            }

            api_ = &table;
            bound_ = true;
            MARAS_LOG_INFO("[MorwhaIntegration] Bound to MORWHA.dll Public C ABI v{}", ver);
        });
        return bound_;
    }

    bool MorwhaIntegrationService::IsAvailable() {
        if (!EnsureBound() || !api_ || !api_->isReady) {
            return false;
        }
        return api_->isReady();
    }

    std::optional<MorwhaHeritageSnapshot> MorwhaIntegrationService::QueryHeritage(RE::FormID targetFormId) {
        if (targetFormId == 0 || !IsAvailable() || !api_->getMortalHeritage) {
            return std::nullopt;
        }
        MORWHA_HeritageInfo info{};
        info.structSize = sizeof(MORWHA_HeritageInfo);
        if (!api_->getMortalHeritage(targetFormId, &info) || info.isMorwhaMortal == 0u) {
            return std::nullopt;
        }

        MorwhaHeritageSnapshot out{};
        out.isMorwhaMortal = (info.isMorwhaMortal != 0u);
        out.isMixedHeritage = (info.isMixedHeritage != 0u);
        out.chimeraTier = info.chimeraTier;
        out.primaryRaceFormId = info.primaryRaceFormId;
        out.secondaryRaceFormId = info.secondaryRaceFormId;
        out.primaryRace = ReadFixedCString(info.primaryRace, sizeof(info.primaryRace));
        out.secondaryRace = ReadFixedCString(info.secondaryRace, sizeof(info.secondaryRace));
        out.groupPair = ReadFixedCString(info.groupPair, sizeof(info.groupPair));
        out.racePair = ReadFixedCString(info.racePair, sizeof(info.racePair));
        out.lineageLabel = ReadFixedCString(info.lineageLabel, sizeof(info.lineageLabel));
        out.loreName = ReadFixedCString(info.loreName, sizeof(info.loreName));
        return out;
    }

    bool MorwhaIntegrationService::IsMorwhaMortal(RE::FormID targetFormId) {
        return QueryHeritage(targetFormId).has_value();
    }

    MorwhaSpawnOutcome MorwhaIntegrationService::SpawnMortal(const MorwhaSpawnRequest& request) {
        MorwhaSpawnOutcome out{};
        if (!IsAvailable() || !api_->spawnMortal) {
            return out;
        }

        AbiPayloadBuffers bufs{};
        bufs.Populate(request.archetype, request.ai, request.stats, "SpawnMortal");

        MORWHA_SpawnParams params{};
        params.structSize = sizeof(MORWHA_SpawnParams);
        params.donorMode = ToAbiDonorMode(request.donorMode);
        params.targetSex = request.targetSex;
        params.ageBracket = ToAbiAgeBracket(request.ageBracket);
        params.forcePersist = request.forcePersist ? 1u : 0u;
        params.anchorRefFormId = request.anchorRefFormId;
        params.raceFormId = request.raceFormId;
        params.donorAFormId = request.donorAFormId;
        params.donorBFormId = request.donorBFormId;
        params.seed = request.seed;
        params.displayName = request.displayName.empty() ? nullptr : request.displayName.c_str();
        params.slotKeyPrefix = request.slotKeyPrefix.empty() ? nullptr : request.slotKeyPrefix.c_str();
        params.archetype = bufs.hasArch ? &bufs.arch : nullptr;
        params.ai = bufs.hasAi ? &bufs.ai : nullptr;
        params.stats = bufs.hasStats ? &bufs.stats : nullptr;

        MORWHA_SpawnResult res{};
        res.structSize = sizeof(MORWHA_SpawnResult);

        const bool ok = api_->spawnMortal(&params, &res);
        if (!ok || res.actorFormId == 0) {
            MARAS_LOG_WARN(
                "[MorwhaIntegration] SpawnMortal failed (name='{}', age={}, donorMode={}, donorA={:08X}, donorB={:08X}, race={:08X}, anchor={:08X})",
                request.displayName, static_cast<int>(request.ageBracket), static_cast<int>(request.donorMode),
                request.donorAFormId, request.donorBFormId, request.raceFormId, request.anchorRefFormId);
            return out;
        }

        out.success = true;
        out.actorFormId = res.actorFormId;
        out.baseNpcFormId = res.baseNpcFormId;
        out.resolvedRaceFormId = res.resolvedRaceFormId;
        out.resolvedSex = res.resolvedSex;
        out.resolvedAgeBracket = FromAbiAgeBracket(res.resolvedAgeBracket);
        out.slotKey = ReadFixedCString(res.slotKey, sizeof(res.slotKey));

        MARAS_LOG_INFO(
            "[MorwhaIntegration] SpawnMortal succeeded: actor={:08X}, base={:08X}, race={:08X}, sex={}, age={}, slot='{}', name='{}'",
            out.actorFormId, out.baseNpcFormId, out.resolvedRaceFormId, out.resolvedSex,
            static_cast<int>(out.resolvedAgeBracket), out.slotKey, request.displayName);
        return out;
    }

    MorwhaSpawnOutcome MorwhaIntegrationService::GrowUpMortal(const MorwhaGrowUpRequest& request) {
        MorwhaSpawnOutcome out{};
        if (!IsAvailable() || !api_->growUpMortal || request.childFormId == 0) {
            return out;
        }

        AbiPayloadBuffers bufs{};
        bufs.Populate(request.archetype, request.ai, request.stats, "GrowUpMortal");

        MORWHA_GrowUpParams params{};
        params.structSize = sizeof(MORWHA_GrowUpParams);
        params.childFormId = request.childFormId;
        params.anchorRefFormId = request.anchorRefFormId;
        params.parentAFormId = request.parentAFormId;
        params.parentBFormId = request.parentBFormId;
        params.raceFormId = request.raceFormId;
        params.ageBracket = ToAbiAgeBracket(request.ageBracket);
        params.replaceChild = request.replaceChild ? 1u : 0u;
        params.forcePersist = request.forcePersist ? 1u : 0u;
        params.seed = request.seed;
        params.displayName = request.displayName.empty() ? nullptr : request.displayName.c_str();
        params.slotKeyPrefix = request.slotKeyPrefix.empty() ? nullptr : request.slotKeyPrefix.c_str();
        params.archetype = bufs.hasArch ? &bufs.arch : nullptr;
        params.ai = bufs.hasAi ? &bufs.ai : nullptr;
        params.stats = bufs.hasStats ? &bufs.stats : nullptr;

        MORWHA_SpawnResult res{};
        res.structSize = sizeof(MORWHA_SpawnResult);

        const bool ok = api_->growUpMortal(&params, &res);
        if (!ok || res.actorFormId == 0) {
            MARAS_LOG_WARN(
                "[MorwhaIntegration] GrowUpMortal failed (child={:08X}, name='{}', parentA={:08X}, parentB={:08X}, anchor={:08X}, replace={})",
                request.childFormId, request.displayName, request.parentAFormId, request.parentBFormId,
                request.anchorRefFormId, request.replaceChild);
            return out;
        }

        out.success = true;
        out.actorFormId = res.actorFormId;
        out.baseNpcFormId = res.baseNpcFormId;
        out.resolvedRaceFormId = res.resolvedRaceFormId;
        out.resolvedSex = res.resolvedSex;
        out.resolvedAgeBracket = FromAbiAgeBracket(res.resolvedAgeBracket);
        out.slotKey = ReadFixedCString(res.slotKey, sizeof(res.slotKey));

        MARAS_LOG_INFO(
            "[MorwhaIntegration] GrowUpMortal succeeded: sourceChild={:08X} -> adult={:08X} (base={:08X}, race={:08X}, slot='{}', name='{}')",
            request.childFormId, out.actorFormId, out.baseNpcFormId, out.resolvedRaceFormId, out.slotKey,
            request.displayName);
        return out;
    }

    bool MorwhaIntegrationService::UpdateMortal(const MorwhaUpdateRequest& request) {
        if (!IsAvailable() || !api_->updateMortal || request.targetActorFormId == 0) {
            return false;
        }

        AbiPayloadBuffers bufs{};
        bufs.Populate(request.archetype, request.ai, request.stats, "UpdateMortal");

        MORWHA_UpdateParams params{};
        params.structSize = sizeof(MORWHA_UpdateParams);
        params.targetActorFormId = request.targetActorFormId;
        params.ageBracket = ToAbiAgeBracket(request.ageBracket);
        params.forcePersist = request.forcePersist;
        params.refreshOutfit = request.refreshOutfit ? 1u : 0u;
        params.displayName = request.displayName.empty() ? nullptr : request.displayName.c_str();
        params.archetype = bufs.hasArch ? &bufs.arch : nullptr;
        params.ai = bufs.hasAi ? &bufs.ai : nullptr;
        params.stats = bufs.hasStats ? &bufs.stats : nullptr;

        const bool ok = api_->updateMortal(&params);
        if (!ok) {
            MARAS_LOG_WARN("[MorwhaIntegration] UpdateMortal failed for actor {:08X}", request.targetActorFormId);
        } else {
            MARAS_LOG_DEBUG("[MorwhaIntegration] UpdateMortal succeeded for actor {:08X}", request.targetActorFormId);
        }
        return ok;
    }

    bool MorwhaIntegrationService::UpdateMortalDisplayName(RE::FormID targetActorFormId, std::string_view newName) {
        if (targetActorFormId == 0 || newName.empty()) {
            return false;
        }
        MorwhaUpdateRequest req{};
        req.targetActorFormId = targetActorFormId;
        req.displayName = std::string(newName);
        return UpdateMortal(req);
    }

}  // namespace MARAS
