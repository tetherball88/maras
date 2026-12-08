#include "maras/bridge_papyrus/DebugConsoleCommand.h"

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

#include "maras/app/AppContext.h"
#include "maras/app/RelationshipUseCases.h"
#include "maras/app/SettingsCoordinator.h"
#include "maras/engine/AwwwIntegrationService.h"
#include "maras/engine/DebugBundleWriter.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/IdeHearthfireRuntimePatch.h"
#include "maras/engine/LocalizationService.h"
#include "maras/engine/MorwhaIntegrationService.h"
#include "maras/engine/NpcCompatibilityService.h"
#include "maras/engine/QuestEventHandler.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/StringUtils.h"
#include "maras/foundation/VersionInfo.h"
#include "maras/projection/PerspectiveView.h"
#include "maras/state/CoSaveCodec.h"
#include "maras/state/DiagnosticZipWriter.h"
#include "maras/state/SpatialActorSnapshot.h"
#include "maras/state/WorldStore.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <format>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace MARAS::PapyrusInterface {

    namespace {

        // Prioritized retail-stripped debug console slots disjoint from SanityConsoleCommand
        // ('ClearAdaptedLight'), MORWHA ('DumpTexturePalette'), OStimNet ('OutputMemContexts'),
        // hdtSMP64 ('ShowRenderPasses'), and CCExtender ('BetaComment').
        constexpr std::array<std::string_view, 8> kHostCandidates = {
            "TestSeenData",
            "ToggleCastShadows",
            "DumpNiUpdates",
            "ToggleWaterRadius",
            "DumpModelMap",
            "OutputAllocations",
            "OutputMemStats",
            "TestCode",
        };

        void PrintConsoleLine(std::string_view message) {
            if (auto* console = RE::ConsoleLog::GetSingleton()) {
                const std::string owned(message);
                console->Print("%s", owned.c_str());
            }
        }

        void PrintConsoleMultiline(const std::string& text) {
            std::istringstream iss(text);
            std::string line;
            while (std::getline(iss, line)) {
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                PrintConsoleLine(line);
            }
        }

        [[nodiscard]] std::string StripSurroundingQuotes(std::string_view value) {
            value = Foundation::StringUtils::TrimView(value);
            if (value.size() >= 2 &&
                ((value.front() == '"' && value.back() == '"') ||
                 (value.front() == '\'' && value.back() == '\''))) {
                value = Foundation::StringUtils::TrimView(value.substr(1, value.size() - 2));
            }
            return std::string(value);
        }

        [[nodiscard]] std::string ExtractFirstTokenLower(std::string_view cmdLine) {
            const std::string_view trimmed = Foundation::StringUtils::TrimView(cmdLine);
            std::size_t pos = 0;
            while (pos < trimmed.size() && !std::isspace(static_cast<unsigned char>(trimmed[pos]))) {
                ++pos;
            }
            return Foundation::StringUtils::ToLowerStd(trimmed.substr(0, pos));
        }

        [[nodiscard]] bool IsLoadedSessionReady() {
            if (auto* ui = RE::UI::GetSingleton(); ui && ui->IsMenuOpen(RE::MainMenu::MENU_NAME)) {
                return false;
            }
            auto* player = RE::PlayerCharacter::GetSingleton();
            return player != nullptr && player->GetParentCell() != nullptr;
        }

        [[nodiscard]] std::string FormatTimestampNow() {
            const std::time_t now = std::time(nullptr);
            std::tm tmLocal{};
            localtime_s(&tmLocal, &now);
            char buf[32]{};
            std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
                          tmLocal.tm_year + 1900, tmLocal.tm_mon + 1, tmLocal.tm_mday,
                          tmLocal.tm_hour, tmLocal.tm_min, tmLocal.tm_sec);
            return buf;
        }

        [[nodiscard]] std::string DescribeModFileState(const char* filename) {
            auto* dh = RE::TESDataHandler::GetSingleton();
            if (!dh) {
                return "unknown (TESDataHandler null)";
            }
            if (const auto* f = dh->LookupLoadedModByName(filename)) {
                return std::format("LOADED [index {:02X}]", f->GetCompileIndex());
            }
            if (const auto* lf = dh->LookupLoadedLightModByName(filename)) {
                return std::format("LOADED [FE:{:03X}]", lf->GetSmallFileCompileIndex());
            }
            return "not loaded";
        }

        struct MaskedWorldSummary {
            bool valid{ false };
            bool secretsMasked{ true };
            std::size_t registeredAdults{ 0 };
            std::size_t spouses{ 0 };
            std::size_t playerActivePartners{ 0 };
            std::size_t visibleEdges{ 0 };
            std::size_t datingEdges{ 0 };
            std::size_t loverEdges{ 0 };
            std::size_t engagedEdges{ 0 };
            std::size_t marriedEdges{ 0 };
            std::size_t visibleChildren{ 0 };
            std::size_t houses{ 0 };
            std::size_t visibleAffairs{ 0 };
            std::size_t deceased{ 0 };
        };

        [[nodiscard]] MaskedWorldSummary CollectMaskedWorldSummary() {
            MaskedWorldSummary out{};
            const auto worldSnap = State::WorldStore::GetSingleton().Snapshot();
            if (!worldSnap || !worldSnap->settings) {
                return out;
            }
            auto spatialSnap = State::SpatialSnapshotStore::GetSingleton().Snapshot();
            if (!spatialSnap) {
                spatialSnap = std::make_shared<State::SpatialActorSnapshot>();
            }
            const auto view = Projection::PerspectiveView::ForDashboard(worldSnap, spatialSnap);

            out.valid = true;
            out.secretsMasked = !view.Settings().revealSecretsInUI;
            out.registeredAdults = view.Actors().Size();
            out.houses = view.Household().AllHouses().size();
            out.deceased = view.Deceased().Size();

            const auto visibleEdges = view.GetVisibleRelationshipEdges();
            out.visibleEdges = visibleEdges.size();
            for (const auto& edge : visibleEdges) {
                const bool involvesPlayer = edge.pair.first.IsPlayer() || edge.pair.second.IsPlayer();
                if (involvesPlayer && Foundation::IsActivePartnerStatus(edge.status)) {
                    ++out.playerActivePartners;
                    if (edge.status == Foundation::RelationshipStatus::Married) {
                        ++out.spouses;
                    }
                }
                switch (edge.status) {
                    case Foundation::RelationshipStatus::Dating:  ++out.datingEdges; break;
                    case Foundation::RelationshipStatus::Lover:   ++out.loverEdges; break;
                    case Foundation::RelationshipStatus::Engaged: ++out.engagedEdges; break;
                    case Foundation::RelationshipStatus::Married: ++out.marriedEdges; break;
                    default: break;
                }
            }

            out.visibleChildren = view.GetVisibleChildren().size();
            out.visibleAffairs = view.GetAllVisibleAffairs().size();
            return out;
        }

        void AppendSelectedTargetSection(std::ostringstream& os, RE::TESObjectREFR* selectedRef) {
            if (!selectedRef) {
                return;
            }
            os << "\n--- 7. Console Selected Reference ---\n";
            const char* name = selectedRef->GetDisplayFullName();
            if (!name || !*name) {
                name = selectedRef->GetName();
            }
            const RE::FormID refId = selectedRef->GetFormID();
            const RE::FormID baseId = selectedRef->GetBaseObject() ? selectedRef->GetBaseObject()->GetFormID() : 0u;
            os << std::format("RefID: 0x{:08X} | BaseID: 0x{:08X} | Name: '{}'\n",
                              refId, baseId, (name && *name) ? name : "(unnamed)");
            if (auto* cell = selectedRef->GetParentCell()) {
                os << std::format("Cell: '{}' (0x{:08X})\n",
                                  cell->GetName() ? cell->GetName() : "",
                                  cell->GetFormID());
            }
            if (auto* actor = selectedRef->As<RE::Actor>()) {
                const auto* race = actor->GetRace();
                os << std::format("Actor: dead={} disabled={} deleted={} 3DLoaded={} teammate={} race='{}'\n",
                                  actor->IsDead() ? "true" : "false",
                                  actor->IsDisabled() ? "true" : "false",
                                  actor->IsDeleted() ? "true" : "false",
                                  actor->Is3DLoaded() ? "true" : "false",
                                  actor->IsPlayerTeammate() ? "true" : "false",
                                  (race && race->GetFullName()) ? race->GetFullName() : "");

                const auto worldSnap = State::WorldStore::GetSingleton().Snapshot();
                auto spatialSnap = State::SpatialSnapshotStore::GetSingleton().Snapshot();
                if (!spatialSnap) {
                    spatialSnap = std::make_shared<State::SpatialActorSnapshot>();
                }
                if (worldSnap) {
                    const auto view = Projection::PerspectiveView::ForDashboard(worldSnap, spatialSnap);
                    const Foundation::ActorId aid{ refId };
                    const auto* prof = view.Actors().Find(aid.AsRefId());
                    os << std::format("MARAS Registered: {} | Visible Relationships: {}\n",
                                      prof ? "yes" : "no",
                                      view.GetPerceivedRelationshipsOf(aid).size());
                    const auto compat = Engine::NpcCompatibilityService::GetSingleton().ResolveNpcView(refId, false);
                    os << std::format("Compatibility: customVoice={} dialogueExpansion={} ({}) ignoreInitial={} ignoreProposal={} useNpcVoiceInMisc={}\n",
                                      compat.isCustomVoice ? "true" : "false",
                                      compat.hasDialogueExpansion ? "true" : "false",
                                      compat.dialogueExpansionPlugin,
                                      compat.effective.ignoreInitialDialogue.effective ? "true" : "false",
                                      compat.effective.ignoreProposal.effective ? "true" : "false",
                                      compat.effective.useNpcVoiceInMisc.effective ? "true" : "false");
                }
            }
        }

        [[nodiscard]] std::string BuildDiagnosticsText(
            const std::string& note,
            RE::TESObjectREFR* selectedRef,
            bool sessionLoaded) {
            std::ostringstream os;

            os << "========================================================================\n";
            os << "M.A.R.A.S. Debug Diagnostic Snapshot\n";
            os << "========================================================================\n";
            os << "Generated:     " << FormatTimestampNow() << " (local)\n";
            if (!note.empty()) {
                os << "User Note:     " << note << "\n";
            }

            // 1. Runtime & Versions
            os << "\n--- 1. Runtime & Versions ---\n";
            const char* runtimeFlavor = REL::Module::IsVR() ? "VR" : (REL::Module::IsAE() ? "AE" : "SE");
            os << "Skyrim Runtime:       " << REL::Module::get().version().string() << " (" << runtimeFlavor << ")\n";
            os << "MARAS Version:        " << Engine::GetInstalledModVersion()
               << " (compiled=" << Foundation::kCompiledModVersion
               << ", co-save=v" << State::CoSaveConstants::kDataVersion << ")\n";
            os << "TT_MARAS.esp:         " << DescribeModFileState("TT_MARAS.esp") << "\n";

            const auto loadInfo = Engine::GetCapturedSkseLoadInfo();
            if (loadInfo.skseVersion != 0) {
                os << "SKSE Version:         " << Engine::FormatPackedSkseVersion(loadInfo.skseVersion) << "\n";
            }
            if (!loadInfo.sksePluginVersions.empty()) {
                os << "SKSE GetPluginInfo():\n";
                for (const auto& [name, ver] : loadInfo.sksePluginVersions) {
                    os << "  - " << name << ": " << ver << "\n";
                }
            }

            // 2. Loaded DLL Modules (PE Version & Path)
            os << "\n--- 2. Loaded DLL Modules ---\n";
            struct DllCheck {
                const char* label;
                const wchar_t* moduleName;
            };
            static constexpr DllCheck kDllChecks[] = {
                { "MARAS.dll",              L"MARAS.dll" },
                { "Magelight.dll",          L"Magelight.dll" },
                { "SkyrimNet.dll",          L"SkyrimNet.dll" },
                { "MORWHA.dll",             L"MORWHA.dll" },
                { "OStim.dll",              L"OStim.dll" },
                { "OStimNet.dll",           L"OStimNet.dll" },
                { "Awww.dll",               L"Awww.dll" },
                { "PrismaUI.dll",           L"PrismaUI.dll" },
                { "NativeEditorIDFix.dll",  L"NativeEditorIDFix.dll" },
                { "po3_Tweaks.dll",         L"po3_Tweaks.dll" },
                { "po3_PapyrusExtender.dll",L"po3_PapyrusExtender.dll" },
                { "PapyrusUtil.dll",        L"PapyrusUtil.dll" },
                { "DPF.dll",                L"DPF.dll" },
            };
            for (const auto& chk : kDllChecks) {
                const auto probe = Engine::QueryLoadedModule(chk.moduleName);
                if (probe.loaded) {
                    os << "  [LOADED]  " << chk.label;
                    if (!probe.version.empty()) {
                        os << " (v" << probe.version << ")";
                    }
                    if (!probe.path.empty()) {
                        os << " -> " << probe.path;
                    }
                    os << "\n";
                } else {
                    os << "  [ABSENT]  " << chk.label << "\n";
                }
            }

            // 3. UI & Soft-Dependency Integrations
            os << "\n--- 3. UI & Integrations ---\n";
            const auto uiStatus = App::GetUiBridgeGateway().GetUiDiagnosticStatus();
            const bool hasActiveModal = App::GetModalGateway().HasActiveModal();
            std::error_code ec;
            const bool htmlPresent = std::filesystem::exists("Data/Magelight/MARAS/views/MARAS/index.html", ec);
            os << std::format(
                "Magelight UI:         initialized={} domReady={} renderDead={} visible={} focusOwned={} host='{}' htmlPresent={}\n",
                uiStatus.magelightInitialized ? "true" : "false",
                uiStatus.domReady ? "true" : "false",
                uiStatus.renderDead ? "true" : "false",
                uiStatus.dashboardVisible ? "true" : "false",
                uiStatus.focusOwned ? "true" : "false",
                uiStatus.magelightHostVersion.empty() ? "unavailable" : uiStatus.magelightHostVersion,
                htmlPresent ? "true" : "false");
            os << std::format("ModalManager:         hasActiveModal={}\n", hasActiveModal ? "true" : "false");

            auto& skyrimNet = App::GetSkyrimNetGateway();
            const auto settingsSnap = App::SettingsCoordinator::GetSingleton().Snapshot();
            os << std::format(
                "SkyrimNet:            available={} decisions={} simulateNoSkyrimNet={}\n",
                skyrimNet.IsAvailable() ? "true" : "false",
                skyrimNet.ShouldUseDecisions() ? "true" : "false",
                (settingsSnap && settingsSnap->simulateNoSkyrimNet) ? "true" : "false");

            auto& fc = FormCache::GetSingleton();
            const bool hasFmr = (fc.GetFmrMcmQuest() != nullptr || fc.GetFmrHandlerQuest() != nullptr);
            const bool hasBf = (fc.GetBeeingFemaleMcmQuest() != nullptr);
            os << std::format(
                "Fertility Providers:  FMR={} ({}) | BeeingFemale={}\n",
                hasFmr ? "true" : "false",
                DescribeModFileState("Fertility Mode.esm"),
                hasBf ? "true" : "false");
            os << std::format(
                "Adult Frameworks:     OStim={} | SexLab={}\n",
                fc.HasOStim() ? "true" : "false",
                fc.HasSexLab() ? "true" : "false");
            const auto& idePatch = Engine::IdeHearthfireRuntimePatch::GetSingleton();
            const std::string ideState =
                !fc.HasIdeHearthfire()
                    ? "false"
                    : (idePatch.HasWarnings()
                           ? std::format("degraded ({} warning(s))", idePatch.GetWarnings()[0].details.size())
                           : "ok");
            os << std::format(
                "Other Integrations:   MORWHA={} | AwwwApi={} | AwwwEsp={} | IDEHearthfire={}\n",
                MorwhaIntegrationService::GetSingleton().IsAvailable() ? "true" : "false",
                AwwwIntegrationService::GetSingleton().HasApi() ? "true" : "false",
                fc.HasAwww() ? "true" : "false",
                ideState);
            for (const auto& warn : idePatch.GetWarnings()) {
                for (const auto& detail : warn.details) {
                    os << "  [WARN] " << warn.modName << ": " << detail << "\n";
                }
            }

            // Check SkyrimNet external content root & legacy prompt shadowing
            {
                const std::filesystem::path extRoot = "Data/SKSE/Plugins/SkyrimNet/external/tetherball88.maras";
                if (std::filesystem::exists(extRoot, ec)) {
                    std::size_t fileCount = 0;
                    for (const auto& entry : std::filesystem::recursive_directory_iterator(extRoot, ec)) {
                        if (entry.is_regular_file(ec)) {
                            ++fileCount;
                        }
                    }
                    os << "SkyrimNet External:   PRESENT (" << fileCount << " files in tetherball88.maras)\n";
                } else {
                    os << "SkyrimNet External:   MISSING (Data/SKSE/Plugins/SkyrimNet/external/tetherball88.maras)\n";
                }

                const std::filesystem::path legacyPrompts = "Data/SKSE/Plugins/SkyrimNet/prompts";
                std::vector<std::string> legacyMaras;
                if (std::filesystem::exists(legacyPrompts, ec)) {
                    for (const auto& entry : std::filesystem::directory_iterator(legacyPrompts, ec)) {
                        const std::string fname = entry.path().filename().string();
                        const std::string lower = Foundation::StringUtils::ToLowerStd(fname);
                        if (lower.find("maras") != std::string::npos || lower.find("ttm_") != std::string::npos) {
                            legacyMaras.push_back(fname + (entry.is_directory(ec) ? "/" : ""));
                        }
                    }
                }
                std::sort(legacyMaras.begin(), legacyMaras.end());
                if (legacyMaras.empty()) {
                    os << "Legacy Prompts Check: none detected\n";
                } else {
                    os << "WARNING - Legacy MARAS prompt overrides detected in SkyrimNet/prompts:\n";
                    for (const auto& item : legacyMaras) {
                        os << "  ! " << item << "\n";
                    }
                }
            }

            // 4. Localization & Static Indexes
            os << "\n--- 4. Localization, Spatial Index & Config Counts ---\n";
            if (const auto locCat = Engine::LocalizationService::GetSingleton().Snapshot()) {
                os << std::format(
                    "Localization:         setting='{}' resolved='{}' ({}) keys={}\n",
                    locCat->GetSelectedSetting(),
                    locCat->GetResolvedCode(),
                    locCat->GetMeta().name,
                    locCat->Size());
            }
            const auto& spatialIdx = SpatialWorldIndex::GetSingleton();
            os << std::format(
                "SpatialWorldIndex:    built={} total={} adults={} children={} loaded={}\n",
                spatialIdx.IsIndexBuilt() ? "true" : "false",
                spatialIdx.GetNPCCount(),
                spatialIdx.GetAdultCount(),
                spatialIdx.GetChildCount(),
                spatialIdx.GetLoadedCount());
            os << std::format(
                "Loaded Configs:       npcTypeOverrides={} questEventConfigs={}\n",
                App::RelationshipUseCases::GetSingleton().GetOverrideCount(),
                QuestEventManager::GetSingleton().GetConfigCount());
            const auto compatAuto = Engine::NpcCompatibilityService::GetSingleton().GetAutoSettings();
            os << std::format(
                "NpcCompatibility:     autoCustomVoiceGreetings={} autoDialogueExpansionGreetings={}\n",
                compatAuto.autoCustomVoiceGreetings ? "true" : "false",
                compatAuto.autoDialogueExpansionGreetings ? "true" : "false");

            // 5. Session & World State Summary
            os << "\n--- 5. Active Session & World State ---\n";
            os << "Session Loaded:       " << (sessionLoaded ? "yes" : "no (Main Menu / loading)") << "\n";
            if (sessionLoaded) {
                if (auto* cal = RE::Calendar::GetSingleton()) {
                    os << std::format(
                        "Calendar:             daysPassed={:.3f} (Year {} Month {} Day {} Hour {:.2f})\n",
                        cal->GetDaysPassed(),
                        cal->GetYear(),
                        cal->GetMonth(),
                        cal->GetDay(),
                        cal->GetHour());
                }
                if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                    const char* pName = player->GetName();
                    const auto* pCell = player->GetParentCell();
                    const auto* pLoc = player->GetCurrentLocation();
                    os << std::format(
                        "Player:               '{}' lvl={} cell='{}' (0x{:08X}) loc='{}'\n",
                        (pName && *pName) ? pName : "Player",
                        player->GetLevel(),
                        (pCell && pCell->GetName()) ? pCell->GetName() : "",
                        pCell ? pCell->GetFormID() : 0u,
                        (pLoc && pLoc->GetName()) ? pLoc->GetName() : "");
                }
                if (settingsSnap) {
                    os << std::format(
                        "Save Flags:           initialScanDone={} introModalShown={} logLevel={} intrigueMasking={}\n",
                        settingsSnap->initialRelationshipScanDone ? "true" : "false",
                        settingsSnap->introModalShown ? "true" : "false",
                        settingsSnap->logLevel,
                        settingsSnap->revealSecretsInUI ? "off" : "on");
                }
                const auto summary = CollectMaskedWorldSummary();
                if (summary.valid) {
                    os << std::format(
                        "World Summary:        registeredAdults={} spouses={} playerActivePartners={} houses={} children={} deceased={}\n",
                        summary.registeredAdults,
                        summary.spouses,
                        summary.playerActivePartners,
                        summary.houses,
                        summary.visibleChildren,
                        summary.deceased);
                    os << std::format(
                        "Visible Edges:        total={} (Dating={} Lover={} Engaged={} Married={}) visibleAffairs={} (secretsMasked={})\n",
                        summary.visibleEdges,
                        summary.datingEdges,
                        summary.loverEdges,
                        summary.engagedEdges,
                        summary.marriedEdges,
                        summary.visibleAffairs,
                        summary.secretsMasked ? "true" : "false");
                }
            }

            // 6. Recent crash logs (filenames & sizes only)
            const auto skseLogDir = Engine::GetSkseLogDirectory();
            const auto recentCrashes = Engine::ListRecentCrashLogs(skseLogDir);
            if (!recentCrashes.empty()) {
                os << "\n--- 6. Recent Crash Logs (< 24h in SKSE dir, not bundled automatically) ---\n";
                for (const auto& c : recentCrashes) {
                    os << "  - " << c << "\n";
                }
            }

            // 7. Optional clicked console reference
            if (sessionLoaded && selectedRef) {
                AppendSelectedTargetSection(os, selectedRef);
            }

            return os.str();
        }

        void PrintStatusToConsole() {
            const bool sessionLoaded = IsLoadedSessionReady();
            const auto uiStatus = App::GetUiBridgeGateway().GetUiDiagnosticStatus();
            const auto& skyrimNet = App::GetSkyrimNetGateway();
            auto& fc = FormCache::GetSingleton();
            const bool hasFmr = (fc.GetFmrMcmQuest() != nullptr || fc.GetFmrHandlerQuest() != nullptr);
            const bool hasBf = (fc.GetBeeingFemaleMcmQuest() != nullptr);
            const char* runtimeFlavor = REL::Module::IsVR() ? "VR" : (REL::Module::IsAE() ? "AE" : "SE");

            std::ostringstream os;
            os << "[MARAS] " << Engine::GetInstalledModVersion()
               << " | Skyrim " << REL::Module::get().version().string() << " (" << runtimeFlavor << ")"
               << " | Co-Save v" << State::CoSaveConstants::kDataVersion << "\n";

            std::string uiStr = "MISSING";
            if (uiStatus.renderDead) {
                uiStr = "RENDER_DEAD";
            } else if (uiStatus.magelightInitialized) {
                uiStr = uiStatus.domReady ? "OK" : "INIT/NO-DOM";
                if (!uiStatus.magelightHostVersion.empty()) {
                    uiStr += " (" + uiStatus.magelightHostVersion + ")";
                }
            }

            os << "  UI/APIs: Magelight=" << uiStr
               << " | SkyrimNet=" << (skyrimNet.IsAvailable() ? (skyrimNet.ShouldUseDecisions() ? "OK (Decisions)" : "OK") : "OFF")
               << " | MORWHA=" << (MorwhaIntegrationService::GetSingleton().IsAvailable() ? "OK" : "OFF")
               << " | Awww=" << (AwwwIntegrationService::GetSingleton().HasApi() ? "OK" : (fc.HasAwww() ? "ESP-only" : "OFF")) << "\n";

            const auto& idePatchStatus = Engine::IdeHearthfireRuntimePatch::GetSingleton();
            os << "  Mods:    FMR=" << (hasFmr ? "YES" : "no")
               << " | BeeingFemale=" << (hasBf ? "YES" : "no")
               << " | OStim=" << (fc.HasOStim() ? "YES" : "no")
               << " | SexLab=" << (fc.HasSexLab() ? "YES" : "no")
               << " | IDEHearthfire=" << (!fc.HasIdeHearthfire()
                                              ? "no"
                                              : (idePatchStatus.HasWarnings() ? "DEGRADED" : "OK"))
               << " | ActiveModal=" << (App::GetModalGateway().HasActiveModal() ? "YES" : "no") << "\n";

            if (sessionLoaded) {
                std::lock_guard<MARAS::PapyrusDomainMutex> lock(MARAS::GetPapyrusMutex());
                const auto summary = CollectMaskedWorldSummary();
                if (summary.valid) {
                    os << std::format(
                        "  World:   Adults={} | Spouses={} | PlayerPartners={} | VisibleCouples={} | Children={} | Houses={}\n",
                        summary.registeredAdults,
                        summary.spouses,
                        summary.playerActivePartners,
                        summary.visibleEdges,
                        summary.visibleChildren,
                        summary.houses);
                }
            } else {
                os << "  World:   (no active save loaded)\n";
            }

            os << "  Run 'maras debug [note]' (or 'marasdebug [note]') to zip logs, dumps & diagnostics.";
            PrintConsoleMultiline(os.str());
        }

        void PrintHelpToConsole() {
            PrintConsoleLine("[MARAS] Console commands:");
            PrintConsoleLine("  maras debug [note]  - Zip logs, state dump, load order & diagnostics into a .zip");
            PrintConsoleLine("  marasdebug [note]   - Short alias for 'maras debug'");
            PrintConsoleLine("  maras status        - Print live MARAS version, UI/API status & world summary");
            PrintConsoleLine("  maras help          - Show this help message");
        }

        void RunDebugBundleExport(const std::string& note, RE::TESObjectREFR* selectedRef) {
            const bool sessionLoaded = IsLoadedSessionReady();
            Engine::DebugBundleRequest req{};
            req.userNote = note;

            try {
                std::lock_guard<MARAS::PapyrusDomainMutex> lock(MARAS::GetPapyrusMutex());

                req.generatedEntries.push_back(Engine::GeneratedBundleEntry{
                    .archivePath = "diagnostics/diagnostics.txt",
                    .content = BuildDiagnosticsText(note, selectedRef, sessionLoaded)
                });

                const auto settingsJson = App::SettingsCoordinator::GetSingleton().DumpJson();
                req.generatedEntries.push_back(Engine::GeneratedBundleEntry{
                    .archivePath = "diagnostics/maras_settings.json",
                    .content = settingsJson.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n"
                });

                if (sessionLoaded) {
                    std::string dumpJson = App::GetUiBridgeGateway().BuildStoredDataDumpJson("debug_bundle");
                    if (!dumpJson.empty()) {
                        req.generatedEntries.push_back(Engine::GeneratedBundleEntry{
                            .archivePath = "dumps/maras_state_dump.json",
                            .content = std::move(dumpJson)
                        });
                    }
                }
            } catch (const std::exception& e) {
                MARAS_LOG_ERROR("[DebugConsoleCommand] Exception preparing debug bundle data: {}", e.what());
                PrintConsoleLine(std::format("[MARAS] ERROR preparing debug bundle: {}", e.what()));
                return;
            }

            const auto outcome = Engine::WriteDebugBundleZip(req);
            if (!outcome.ok) {
                PrintConsoleLine(std::format("[MARAS] ERROR creating debug archive: {}", outcome.error));
                return;
            }

            PrintConsoleLine("========================================================================");
            PrintConsoleLine(std::format(
                "[MARAS] Debug bundle created in {} ms ({} files, {} -> {}):",
                outcome.elapsedMs,
                outcome.entryCount,
                State::FormatByteSize(outcome.totalRawBytes),
                State::FormatByteSize(outcome.totalZipBytes)));
            PrintConsoleLine("  " + outcome.zipPathUtf8);
            if (outcome.copiedToClipboard) {
                PrintConsoleLine("[MARAS] Path copied to clipboard! Paste into File Explorer or Discord to share.");
            }
            if (!outcome.missingCoreLogs.empty()) {
                std::string missed;
                for (std::size_t i = 0; i < outcome.missingCoreLogs.size(); ++i) {
                    if (i > 0) {
                        missed += ", ";
                    }
                    missed += outcome.missingCoreLogs[i];
                }
                PrintConsoleLine("[MARAS] Note - core log(s) not found: " + missed);
            }
            PrintConsoleLine("========================================================================");
        }

        bool ExecuteDebugConsoleCommand(
            const RE::SCRIPT_PARAMETER* a_paramInfo,
            RE::SCRIPT_FUNCTION::ScriptData* a_scriptData,
            RE::TESObjectREFR* a_thisObj,
            RE::TESObjectREFR* a_containingObj,
            RE::Script* a_scriptObj,
            RE::ScriptLocals* a_locals,
            double& a_result,
            std::uint32_t& a_opcodeOffsetPtr) {
            a_result = 0.0;

            char rawArg1[1024]{};
            char rawArg2[1024]{};
            if (a_paramInfo && a_scriptData) {
                if (!RE::Script::ParseParameters(
                        a_paramInfo,
                        a_scriptData,
                        a_opcodeOffsetPtr,
                        a_thisObj,
                        a_containingObj,
                        a_scriptObj,
                        a_locals,
                        static_cast<char*>(rawArg1),
                        static_cast<char*>(rawArg2))) {
                    PrintConsoleLine("[MARAS] Failed to parse console command arguments.");
                    PrintHelpToConsole();
                    return true;
                }
            }
            rawArg1[sizeof(rawArg1) - 1] = '\0';
            rawArg2[sizeof(rawArg2) - 1] = '\0';

            const std::string invokedName = a_scriptObj ? ExtractFirstTokenLower(a_scriptObj->GetCommand()) : "";
            const std::string arg1 = StripSurroundingQuotes(rawArg1);
            const std::string arg2 = StripSurroundingQuotes(rawArg2);

            // `marasdebug [note]` runs the debug bundle immediately
            if (invokedName == "marasdebug") {
                std::string note = arg1;
                if (!arg2.empty()) {
                    if (!note.empty()) {
                        note += " ";
                    }
                    note += arg2;
                }
                RunDebugBundleExport(note, a_thisObj);
                return true;
            }

            if (Foundation::StringUtils::CaseInsensitiveEquals(arg1, "debug") ||
                Foundation::StringUtils::CaseInsensitiveEquals(arg1, "diag") ||
                Foundation::StringUtils::CaseInsensitiveEquals(arg1, "bundle") ||
                Foundation::StringUtils::CaseInsensitiveEquals(arg1, "report")) {
                RunDebugBundleExport(arg2, a_thisObj);
                return true;
            }

            if (Foundation::StringUtils::CaseInsensitiveEquals(arg1, "status")) {
                PrintStatusToConsole();
                return true;
            }

            if (arg1.empty() ||
                Foundation::StringUtils::CaseInsensitiveEquals(arg1, "help") ||
                arg1 == "?") {
                PrintHelpToConsole();
                return true;
            }

            PrintConsoleLine(std::format("[MARAS] Unknown subcommand '{}'.", arg1));
            PrintHelpToConsole();
            return true;
        }

    }  // namespace

    bool RegisterDebugConsoleCommand() {
        static bool s_registered = false;
        if (s_registered) {
            return true;
        }

        RE::SCRIPT_FUNCTION* cmd = nullptr;
        std::string_view claimedSlot{};
        for (const std::string_view candidate : kHostCandidates) {
            if (auto* found = RE::SCRIPT_FUNCTION::LocateConsoleCommand(candidate)) {
                cmd = found;
                claimedSlot = candidate;
                break;
            }
        }

        if (!cmd) {
            MARAS_LOG_ERROR("[DebugConsoleCommand] Could not locate an available host SCRIPT_FUNCTION slot");
            return false;
        }

        if (!cmd->compileFunction) {
            if (auto* refCmd = RE::SCRIPT_FUNCTION::LocateConsoleCommand("SaveGame")) {
                cmd->compileFunction = refCmd->compileFunction;
            } else if (auto* tgmCmd = RE::SCRIPT_FUNCTION::LocateConsoleCommand("ToggleGodMode")) {
                cmd->compileFunction = tgmCmd->compileFunction;
            }
        }

        static RE::SCRIPT_PARAMETER s_params[] = {
            { "Subcommand (debug|status|help)", RE::SCRIPT_PARAM_TYPE::kChar, true },
            { "Note (optional)", RE::SCRIPT_PARAM_TYPE::kChar, true },
        };

        cmd->functionName = "maras";
        cmd->shortName = "marasdebug";
        cmd->helpString = "MARAS debug tool. Usage: maras debug [note] | marasdebug [note] | maras status";
        cmd->referenceFunction = false;
        cmd->SetParameters(s_params);
        cmd->executeFunction = &ExecuteDebugConsoleCommand;
        cmd->conditionFunction = nullptr;
        cmd->editorFilter = false;
        cmd->invalidatesCellList = false;

        s_registered = true;
        MARAS_LOG_INFO("[DebugConsoleCommand] Registered console command 'maras' ('marasdebug') on slot '{}'",
                       claimedSlot);
        return true;
    }

}  // namespace MARAS::PapyrusInterface
