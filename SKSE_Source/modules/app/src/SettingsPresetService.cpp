#include "maras/app/SettingsPresetService.h"

#include "maras/app/SettingsCoordinator.h"
#include "maras/domain/relationships/InfidelityRules.h"
#include "maras/engine/BuffReconciler.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FactionReconciler.h"
#include "maras/engine/GlobalVarReconciler.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/StringUtils.h"
#include "maras/state/SettingsPresetSchema.h"
#include "maras/state/WorldStore.h"

#include <Windows.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <fstream>
#include <functional>
#include <sstream>
#include <type_traits>
#include <unordered_map>

namespace MARAS::App {

    namespace {

        constexpr std::size_t kMaxPresetFileBytes = 512u * 1024u;
        constexpr std::size_t kMaxClipboardBytes = 256u * 1024u;

        [[nodiscard]] std::filesystem::path GetIniPath() {
            return std::filesystem::current_path() / "Data/SKSE/Plugins/MARAS.ini";
        }

        [[nodiscard]] std::string CurrentIsoTimestampUtc() {
            const auto now = std::chrono::system_clock::now();
            const std::time_t rawTime = std::chrono::system_clock::to_time_t(now);
            std::tm utcTm{};
            if (gmtime_s(&utcTm, &rawTime) != 0) {
                return {};
            }
            char buf[32]{};
            if (std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &utcTm) == 0) {
                return {};
            }
            return std::string(buf);
        }

        [[nodiscard]] std::string TrimAndCap(std::string_view input, std::size_t maxLen) {
            std::string trimmed = Foundation::StringUtils::TrimStd(input);
            if (trimmed.size() > maxLen) {
                trimmed.resize(maxLen);
                trimmed = Foundation::StringUtils::TrimStd(trimmed);
            }
            return trimmed;
        }

        [[nodiscard]] double RoundFloatForPreset(float v) noexcept {
            if (!std::isfinite(v)) {
                return 0.0;
            }
            return std::round(static_cast<double>(v) * 10000.0) / 10000.0;
        }

        [[nodiscard]] State::PortableGlobalSettings CaptureCurrentGlobals() {
            const auto& settings = SettingsCoordinator::GetSingleton();
            State::PortableGlobalSettings g{};
            g.startDialGender = settings.GetStartDialGender();
            g.minRelRankForDial = settings.GetMinRelRankForDial();
            g.preferVanillaAudio = settings.GetPreferVanillaAudio();
            g.allowAIDial = settings.GetAllowAIDial();
            State::ClampPortableGlobalSettings(g);
            return g;
        }

        [[nodiscard]] nlohmann::json BuildPresetJsonDocument(
            std::string_view displayName,
            std::string_view description,
            const State::SettingsData& settingsData,
            const State::PortableGlobalSettings& globals) {
            nlohmann::json settingsObj = nlohmann::json::object();

            State::ForEachPortableSettingField([&](const char* fieldName, auto memberPtr) {
                const auto& val = settingsData.*memberPtr;
                using FieldT = std::decay_t<decltype(val)>;
                if constexpr (std::is_enum_v<FieldT>) {
                    settingsObj[fieldName] = static_cast<std::int32_t>(val);
                } else if constexpr (std::is_same_v<FieldT, float>) {
                    settingsObj[fieldName] = RoundFloatForPreset(val);
                } else {
                    settingsObj[fieldName] = val;
                }
            });

            settingsObj["startDialGender"] = globals.startDialGender;
            settingsObj["minRelRankForDial"] = globals.minRelRankForDial;
            settingsObj["preferVanillaAudio"] = globals.preferVanillaAudio;
            settingsObj["allowAIDial"] = globals.allowAIDial;

            nlohmann::json root = nlohmann::json::object();
            root["format"] = std::string(State::kSettingsPresetFormat);
            root["schemaVersion"] = State::kSettingsPresetSchemaVersion;
            root["name"] = TrimAndCap(displayName, State::kMaxPresetNameLength);
            root["description"] = TrimAndCap(description, State::kMaxPresetDescriptionLength);
            root["marasVersion"] = std::string(Engine::GetInstalledModVersion());
            root["savedAt"] = CurrentIsoTimestampUtc();
            root["settings"] = std::move(settingsObj);
            return root;
        }

        [[nodiscard]] std::string DumpPrettyJsonSafe(const nlohmann::json& j) {
            return j.dump(2, ' ', false, nlohmann::json::error_handler_t::replace);
        }

        using FieldApplierFn = std::function<bool(State::SettingsData&, const nlohmann::json&)>;

        [[nodiscard]] const std::unordered_map<std::string, FieldApplierFn>& GetPortableFieldApplierMap() {
            static const std::unordered_map<std::string, FieldApplierFn> kMap = []() {
                std::unordered_map<std::string, FieldApplierFn> map;
                State::ForEachPortableSettingField([&](const char* fieldName, auto memberPtr) {
                    using MemberPtrT = decltype(memberPtr);
                    using FieldT = std::decay_t<decltype(std::declval<State::SettingsData>().*memberPtr)>;

                    std::string lowerName = Foundation::StringUtils::ToLowerStd(fieldName);
                    map.emplace(
                        std::move(lowerName),
                        [memberPtr](State::SettingsData& target, const nlohmann::json& val) -> bool {
                            if constexpr (std::is_same_v<FieldT, bool>) {
                                if (!val.is_boolean()) {
                                    return false;
                                }
                                target.*memberPtr = val.get<bool>();
                                return true;
                            } else if constexpr (std::is_same_v<FieldT, std::int32_t>) {
                                if (!val.is_number_integer()) {
                                    return false;
                                }
                                const std::int64_t raw = val.get<std::int64_t>();
                                const std::int64_t clamped64 = std::clamp<std::int64_t>(
                                    raw,
                                    static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::min()),
                                    static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max()));
                                target.*memberPtr = static_cast<std::int32_t>(clamped64);
                                return true;
                            } else if constexpr (std::is_same_v<FieldT, float>) {
                                if (!val.is_number()) {
                                    return false;
                                }
                                const float raw = val.get<float>();
                                if (!std::isfinite(raw)) {
                                    return false;
                                }
                                target.*memberPtr = raw;
                                return true;
                            } else if constexpr (std::is_enum_v<FieldT>) {
                                if (!val.is_number_integer()) {
                                    return false;
                                }
                                const std::int64_t raw = val.get<std::int64_t>();
                                if (raw < std::numeric_limits<std::int32_t>::min() ||
                                    raw > std::numeric_limits<std::int32_t>::max()) {
                                    return false;
                                }
                                const auto enumInt = static_cast<std::int32_t>(raw);
                                if (!State::IsValidPortableEnumValue<FieldT>(enumInt)) {
                                    return false;
                                }
                                target.*memberPtr = static_cast<FieldT>(enumInt);
                                return true;
                            } else {
                                static_assert(!std::is_same_v<MemberPtrT, MemberPtrT>,
                                              "Unsupported field type in ForEachPortableSettingField");
                                return false;
                            }
                        });
                });
                return map;
            }();
            return kMap;
        }

        struct ParsedPresetDocument {
            bool valid{ false };
            std::string name;
            std::string description;
            std::string marasVersion;
            std::string savedAt;
            State::SettingsData settings{};
            State::PortableGlobalSettings globals{};
            std::size_t recognizedKeys{ 0 };
            std::size_t ignoredKeys{ 0 };
            std::size_t diffCount{ 0 };
            std::string error;
        };

        [[nodiscard]] ParsedPresetDocument ParsePresetJson(
            std::string_view rawJson,
            const State::SettingsData& baseSettings,
            const State::PortableGlobalSettings& baseGlobals) {
            ParsedPresetDocument out{};
            out.settings = baseSettings;
            out.globals = baseGlobals;

            if (rawJson.empty()) {
                out.error = "Preset JSON is empty";
                return out;
            }
            if (rawJson.size() > kMaxPresetFileBytes) {
                out.error = "Preset JSON exceeds maximum allowed size";
                return out;
            }

            nlohmann::json root;
            try {
                root = nlohmann::json::parse(rawJson.begin(), rawJson.end());
            } catch (const std::exception& e) {
                out.error = std::string("Invalid JSON syntax: ") + e.what();
                return out;
            }

            if (!root.is_object()) {
                out.error = "Preset root must be a JSON object";
                return out;
            }

            if (const auto fmtIt = root.find("format"); fmtIt != root.end()) {
                if (!fmtIt->is_string() || fmtIt->get<std::string>() != State::kSettingsPresetFormat) {
                    out.error = "Unrecognized preset format identifier";
                    return out;
                }
            }

            if (const auto verIt = root.find("schemaVersion"); verIt != root.end()) {
                if (!verIt->is_number_integer() || verIt->get<std::int64_t>() < 1) {
                    out.error = "Invalid preset schemaVersion";
                    return out;
                }
            }

            const auto settingsIt = root.find("settings");
            if (settingsIt == root.end() || !settingsIt->is_object()) {
                out.error = "Missing or invalid 'settings' object";
                return out;
            }

            if (const auto it = root.find("name"); it != root.end() && it->is_string()) {
                out.name = TrimAndCap(it->get<std::string>(), State::kMaxPresetNameLength);
            }
            if (const auto it = root.find("description"); it != root.end() && it->is_string()) {
                out.description = TrimAndCap(it->get<std::string>(), State::kMaxPresetDescriptionLength);
            }
            if (const auto it = root.find("marasVersion"); it != root.end() && it->is_string()) {
                out.marasVersion = TrimAndCap(it->get<std::string>(), 32u);
            }
            if (const auto it = root.find("savedAt"); it != root.end() && it->is_string()) {
                out.savedAt = TrimAndCap(it->get<std::string>(), 40u);
            }

            const auto& appliers = GetPortableFieldApplierMap();

            for (const auto& [rawKey, val] : settingsIt->items()) {
                if (State::IsExcludedFromSettingsPreset(rawKey)) {
                    ++out.ignoredKeys;
                    continue;
                }

                std::string lowerKey = Foundation::StringUtils::ToLowerStd(rawKey);
                if (const std::string_view alias = State::ResolvePortableSettingAlias(lowerKey); !alias.empty()) {
                    lowerKey = Foundation::StringUtils::ToLowerStd(alias);
                }

                if (lowerKey == "startdialgender") {
                    if (val.is_number_integer()) {
                        out.globals.startDialGender = static_cast<std::int32_t>(
                            std::clamp<std::int64_t>(val.get<std::int64_t>(), 0, 2));
                        ++out.recognizedKeys;
                    } else {
                        ++out.ignoredKeys;
                    }
                    continue;
                }
                if (lowerKey == "minrelrankfordial") {
                    if (val.is_number_integer()) {
                        out.globals.minRelRankForDial = static_cast<std::int32_t>(
                            std::clamp<std::int64_t>(val.get<std::int64_t>(), -4, 4));
                        ++out.recognizedKeys;
                    } else {
                        ++out.ignoredKeys;
                    }
                    continue;
                }
                if (lowerKey == "prefervanillaaudio") {
                    if (val.is_boolean()) {
                        out.globals.preferVanillaAudio = val.get<bool>();
                        ++out.recognizedKeys;
                    } else {
                        ++out.ignoredKeys;
                    }
                    continue;
                }
                if (lowerKey == "allowaidial") {
                    if (val.is_boolean()) {
                        out.globals.allowAIDial = val.get<bool>();
                        ++out.recognizedKeys;
                    } else {
                        ++out.ignoredKeys;
                    }
                    continue;
                }

                const auto applierIt = appliers.find(lowerKey);
                if (applierIt == appliers.end()) {
                    ++out.ignoredKeys;
                    continue;
                }

                if (applierIt->second(out.settings, val)) {
                    ++out.recognizedKeys;
                } else {
                    ++out.ignoredKeys;
                }
            }

            if (out.recognizedKeys == 0u) {
                out.error = "Preset contains no recognized M.A.R.A.S settings";
                return out;
            }

            State::ClampPortableSettings(out.settings);
            State::ClampPortableGlobalSettings(out.globals);
            out.diffCount = State::CountPortableSettingDifferences(out.settings, baseSettings, out.globals, baseGlobals);
            out.valid = true;
            return out;
        }

        [[nodiscard]] bool ReadFileUtf8Bounded(
            const std::filesystem::path& path,
            std::size_t maxBytes,
            std::string& outContent,
            std::string& outError) {
            std::error_code ec;
            if (!std::filesystem::exists(path, ec) || !std::filesystem::is_regular_file(path, ec)) {
                outError = "Preset file not found";
                return false;
            }
            const auto fileSize = std::filesystem::file_size(path, ec);
            if (ec) {
                outError = "Failed to inspect preset file size";
                return false;
            }
            if (fileSize > maxBytes) {
                outError = "Preset file exceeds maximum allowed size";
                return false;
            }
            std::ifstream in(path, std::ios::binary);
            if (!in.is_open()) {
                outError = "Failed to open preset file for reading";
                return false;
            }
            std::ostringstream ss;
            ss << in.rdbuf();
            outContent = ss.str();
            return true;
        }

        [[nodiscard]] bool WriteFileAtomicUtf8(
            const std::filesystem::path& targetPath,
            std::string_view content,
            std::string& outError) {
            std::error_code ec;
            std::filesystem::create_directories(targetPath.parent_path(), ec);
            if (ec) {
                outError = "Failed to create presets directory";
                return false;
            }

            std::filesystem::path tmpPath = targetPath;
            tmpPath += ".tmp";

            {
                std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
                if (!out.is_open()) {
                    outError = "Failed to create temporary preset file";
                    return false;
                }
                out.write(content.data(), static_cast<std::streamsize>(content.size()));
                out.flush();
                if (!out.good()) {
                    outError = "Failed while writing preset file";
                    return false;
                }
            }

            std::filesystem::rename(tmpPath, targetPath, ec);
            if (ec) {
                // Windows std::filesystem::rename fails if target exists; replace via copy + remove.
                ec.clear();
                std::filesystem::copy_file(
                    tmpPath,
                    targetPath,
                    std::filesystem::copy_options::overwrite_existing,
                    ec);
                std::error_code removeEc;
                std::filesystem::remove(tmpPath, removeEc);
                if (ec) {
                    outError = "Failed to save preset file";
                    return false;
                }
            }
            return true;
        }

        class ScopedClipboardLock {
        public:
            ScopedClipboardLock() noexcept : opened_(::OpenClipboard(nullptr) != FALSE) {}
            ~ScopedClipboardLock() noexcept {
                if (opened_) {
                    ::CloseClipboard();
                }
            }
            ScopedClipboardLock(const ScopedClipboardLock&) = delete;
            ScopedClipboardLock& operator=(const ScopedClipboardLock&) = delete;
            [[nodiscard]] bool IsOpen() const noexcept { return opened_; }

        private:
            bool opened_{ false };
        };

        [[nodiscard]] bool WriteClipboardUtf8(std::string_view utf8, std::string& outError) {
            if (utf8.size() > kMaxClipboardBytes) {
                outError = "Preset JSON is too large for clipboard";
                return false;
            }
            const int wideLen = ::MultiByteToWideChar(
                CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
            if (wideLen <= 0) {
                outError = "Failed to encode preset text for clipboard";
                return false;
            }

            ScopedClipboardLock clip;
            if (!clip.IsOpen()) {
                outError = "Unable to open Windows clipboard";
                return false;
            }
            if (::EmptyClipboard() == FALSE) {
                outError = "Unable to clear Windows clipboard";
                return false;
            }

            const std::size_t bytes = (static_cast<std::size_t>(wideLen) + 1u) * sizeof(wchar_t);
            HGLOBAL hMem = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
            if (!hMem) {
                outError = "Failed to allocate clipboard buffer";
                return false;
            }

            auto* dst = static_cast<wchar_t*>(::GlobalLock(hMem));
            if (!dst) {
                ::GlobalFree(hMem);
                outError = "Failed to lock clipboard buffer";
                return false;
            }

            ::MultiByteToWideChar(
                CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), dst, wideLen);
            dst[wideLen] = L'\0';
            ::GlobalUnlock(hMem);

            if (!::SetClipboardData(CF_UNICODETEXT, hMem)) {
                ::GlobalFree(hMem);
                outError = "Failed to write preset JSON to clipboard";
                return false;
            }
            return true;
        }

        [[nodiscard]] bool ReadClipboardUtf8(std::string& outUtf8, std::string& outError) {
            ScopedClipboardLock clip;
            if (!clip.IsOpen()) {
                outError = "Unable to open Windows clipboard";
                return false;
            }
            if (!::IsClipboardFormatAvailable(CF_UNICODETEXT)) {
                outError = "Clipboard does not contain text";
                return false;
            }
            HANDLE hData = ::GetClipboardData(CF_UNICODETEXT);
            if (!hData) {
                outError = "Failed to read clipboard data";
                return false;
            }
            const auto* wideStr = static_cast<const wchar_t*>(::GlobalLock(hData));
            if (!wideStr) {
                outError = "Failed to lock clipboard text";
                return false;
            }

            std::size_t wideCount = 0;
            const std::size_t maxWideChars = kMaxClipboardBytes / 2u;
            while (wideCount < maxWideChars && wideStr[wideCount] != L'\0') {
                ++wideCount;
            }
            if (wideCount >= maxWideChars && wideStr[wideCount] != L'\0') {
                ::GlobalUnlock(hData);
                outError = "Clipboard text exceeds maximum preset size";
                return false;
            }

            if (wideCount == 0u) {
                ::GlobalUnlock(hData);
                outError = "Clipboard text is empty";
                return false;
            }

            const int utf8Len = ::WideCharToMultiByte(
                CP_UTF8, 0, wideStr, static_cast<int>(wideCount), nullptr, 0, nullptr, nullptr);
            if (utf8Len <= 0 || static_cast<std::size_t>(utf8Len) > kMaxClipboardBytes) {
                ::GlobalUnlock(hData);
                outError = "Failed to decode clipboard text";
                return false;
            }

            outUtf8.resize(static_cast<std::size_t>(utf8Len));
            ::WideCharToMultiByte(
                CP_UTF8, 0, wideStr, static_cast<int>(wideCount), outUtf8.data(), utf8Len, nullptr, nullptr);
            ::GlobalUnlock(hData);
            return true;
        }

        struct BatchApplyOutcome {
            State::SettingsApplyDiff diff{};
            std::size_t allowedAffairs{ 0 };
            bool newAutoPause{ false };
        };

        [[nodiscard]] BatchApplyOutcome ApplyBatchSettings(
            const State::SettingsData& stagedSettings,
            const State::PortableGlobalSettings& stagedGlobals,
            bool isNewGameInit) {
            BatchApplyOutcome outcome{};

            State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                auto& liveSettings = ws.settings.Write();
                outcome.diff = State::ApplyPortableSettingsPatch(liveSettings, stagedSettings);
                outcome.newAutoPause = liveSettings.autoPauseOnOpen;

                if (outcome.diff.scenesCooldownChanged) {
                    ws.cooldowns.Write().savedBanterCooldownHours = liveSettings.scenesCooldownHours;
                }
                if (outcome.diff.polygamyBecameTrue) {
                    outcome.allowedAffairs = Domain::Relationships::MarkPlayerCheatingAllowedOnPolygamy(ws);
                }
            });

            auto& gvr = GlobalVarReconciler::GetSingleton();
            gvr.SetStartDialGender(stagedGlobals.startDialGender);
            gvr.SetMinRelRankForDial(stagedGlobals.minRelRankForDial);
            gvr.SetPreferVanillaAudio(stagedGlobals.preferVanillaAudio);
            gvr.SetAllowAIDial(stagedGlobals.allowAIDial);

            if (!isNewGameInit) {
                gvr.ReconcileGlobals();

                if (outcome.diff.polygamyChanged || outcome.allowedAffairs > 0u) {
                    FactionReconciler::GetSingleton().SanitizePlayerMarriedFaction();
                    FactionReconciler::GetSingleton().ReconcilePlayer();
                    FactionReconciler::GetSingleton().ReconcileAllOnLoad();
                    BuffReconciler::GetSingleton().ReconcilePlayerBuffs();
                }
                if (outcome.diff.polygamyBecameTrue) {
                    EmitModCallbackEvent("maras_rearm_vanilla_marriage", "", 0.0f, RE::FormID{ 0 });
                }
                if (outcome.diff.disablePolygamyQuestBecameTrue) {
                    EmitModCallbackEvent("maras_stop_polygamy_quest", "", 0.0f, RE::FormID{ 0 });
                }
            }

            return outcome;
        }

        void SetAppliedPresetIdInStore(std::string_view presetId) {
            const std::string lowerId = Foundation::StringUtils::ToLowerStd(Foundation::StringUtils::TrimView(presetId));
            const std::string validId = State::IsValidPresetId(lowerId) ? lowerId : std::string{};
            State::WorldStore::GetSingleton().Modify([&validId](State::WorldState& ws) {
                ws.settings.Write().appliedPresetId = validId;
            });
        }

        void PersistDefaultPresetToIni(const std::string& presetId) {
            auto& store = State::WorldStore::GetSingleton();
            State::SettingsData baseline = store.GetIniBaselineSettings();
            baseline.defaultNewGamePreset = presetId;
            store.SetIniBaselineSettings(baseline);

            store.Modify([&presetId](State::WorldState& ws) {
                ws.settings.Write().defaultNewGamePreset = presetId;
            });

            const std::filesystem::path iniPath = GetIniPath();
            std::error_code ec;
            std::filesystem::create_directories(iniPath.parent_path(), ec);
            ::WritePrivateProfileStringA(
                "Presets",
                "DefaultNewGamePreset",
                presetId.c_str(),
                iniPath.string().c_str());
        }

    }  // namespace

    SettingsPresetService& SettingsPresetService::GetSingleton() {
        static SettingsPresetService instance;
        return instance;
    }

    std::filesystem::path SettingsPresetService::GetPresetsDirectory() const {
        return std::filesystem::current_path() / "Data/SKSE/Plugins/MARAS/presets";
    }

    std::string SettingsPresetService::GetDefaultNewGamePresetId() const {
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->settings) {
            return {};
        }
        return snap->settings->defaultNewGamePreset;
    }

    std::string SettingsPresetService::GetAppliedPresetId() const {
        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->settings) {
            return {};
        }
        return snap->settings->appliedPresetId;
    }

    std::vector<SettingsPresetSummary> SettingsPresetService::ListPresets() const {
        std::vector<SettingsPresetSummary> presets;
        const std::filesystem::path dir = GetPresetsDirectory();
        const std::string defaultId = GetDefaultNewGamePresetId();
        const std::string appliedId = GetAppliedPresetId();

        std::error_code ec;
        if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) {
            return presets;
        }

        const auto currentSnap = SettingsCoordinator::GetSingleton().Snapshot();
        const State::SettingsData currentSettings = currentSnap ? *currentSnap : State::SettingsData{};
        const State::PortableGlobalSettings currentGlobals = CaptureCurrentGlobals();

        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (ec) {
                break;
            }
            if (!entry.is_regular_file(ec)) {
                continue;
            }
            const std::filesystem::path& path = entry.path();
            if (!Foundation::StringUtils::CaseInsensitiveEquals(path.extension().string(), ".json")) {
                continue;
            }

            const std::string stem = path.stem().string();
            const std::string lowerStem = Foundation::StringUtils::ToLowerStd(stem);
            if (!State::IsValidPresetId(lowerStem)) {
                MARAS_LOG_DEBUG("[SettingsPresetService] Skipping preset file with unsupported stem '{}'", stem);
                continue;
            }

            SettingsPresetSummary summary{};
            summary.id = lowerStem;
            summary.fileName = path.filename().string();
            summary.isDefaultForNewGames = (!defaultId.empty() && defaultId == lowerStem);
            summary.isApplied = (!appliedId.empty() && appliedId == lowerStem);

            std::string content;
            std::string readErr;
            if (!ReadFileUtf8Bounded(path, kMaxPresetFileBytes, content, readErr)) {
                summary.name = stem;
                summary.valid = false;
                summary.error = readErr;
                presets.push_back(std::move(summary));
                continue;
            }

            const auto parsed = ParsePresetJson(content, currentSettings, currentGlobals);
            summary.name = parsed.name.empty() ? stem : parsed.name;
            summary.description = parsed.description;
            summary.marasVersion = parsed.marasVersion;
            summary.savedAt = parsed.savedAt;
            summary.settingCount = parsed.recognizedKeys;
            summary.alteredCount = parsed.valid ? parsed.diffCount : 0u;
            summary.valid = parsed.valid;
            summary.error = parsed.error;
            presets.push_back(std::move(summary));
        }

        std::sort(presets.begin(), presets.end(), [](const SettingsPresetSummary& a, const SettingsPresetSummary& b) {
            const bool aIsBuiltinDefault = (a.id == "default");
            const bool bIsBuiltinDefault = (b.id == "default");
            if (aIsBuiltinDefault != bIsBuiltinDefault) {
                return aIsBuiltinDefault;
            }
            if (a.isDefaultForNewGames != b.isDefaultForNewGames) {
                return a.isDefaultForNewGames;
            }
            const std::string la = Foundation::StringUtils::ToLowerStd(a.name);
            const std::string lb = Foundation::StringUtils::ToLowerStd(b.name);
            if (la != lb) {
                return la < lb;
            }
            return a.id < b.id;
        });

        return presets;
    }

    SettingsPresetResult SettingsPresetService::ExportPreset(
        std::string_view name,
        std::string_view description,
        bool overwrite) {
        SettingsPresetResult res{};
        res.operation = "export";

        const std::string cleanName = TrimAndCap(name, State::kMaxPresetNameLength);
        const std::string presetId = State::SanitizePresetId(cleanName);
        if (cleanName.empty() || presetId.empty()) {
            res.error = "Preset name must contain at least one letter or number";
            return res;
        }

        const std::filesystem::path targetPath = GetPresetsDirectory() / (presetId + ".json");
        std::error_code ec;
        if (!overwrite && std::filesystem::exists(targetPath, ec)) {
            res.alreadyExists = true;
            res.presetId = presetId;
            res.presetName = cleanName;
            res.error = "A preset with this name already exists";
            return res;
        }

        const auto settingsSnap = SettingsCoordinator::GetSingleton().Snapshot();
        const auto globals = CaptureCurrentGlobals();
        const nlohmann::json doc = BuildPresetJsonDocument(cleanName, description, *settingsSnap, globals);
        const std::string serialized = DumpPrettyJsonSafe(doc);

        std::string writeErr;
        if (!WriteFileAtomicUtf8(targetPath, serialized, writeErr)) {
            MARAS_LOG_ERROR("[SettingsPresetService] Failed to export preset '{}' to '{}': {}",
                            presetId, targetPath.string(), writeErr);
            res.error = writeErr;
            return res;
        }

        SetAppliedPresetIdInStore(presetId);

        res.success = true;
        res.presetId = presetId;
        res.presetName = cleanName;
        res.filePath = targetPath.string();
        res.appliedCount = doc["settings"].size();

        MARAS_LOG_INFO("[SettingsPresetService] Exported preset '{}' ('{}', {} settings) to '{}'",
                       cleanName, presetId, res.appliedCount, res.filePath);
        return res;
    }

    SettingsPresetResult SettingsPresetService::ApplyPresetById(std::string_view presetId) {
        SettingsPresetResult res{};
        res.operation = "apply";

        const std::string lowerId = Foundation::StringUtils::ToLowerStd(Foundation::StringUtils::TrimView(presetId));
        if (!State::IsValidPresetId(lowerId)) {
            res.error = "Invalid preset identifier";
            return res;
        }

        const std::filesystem::path path = GetPresetsDirectory() / (lowerId + ".json");
        std::string content;
        std::string readErr;
        if (!ReadFileUtf8Bounded(path, kMaxPresetFileBytes, content, readErr)) {
            res.error = readErr;
            return res;
        }

        const auto currentSnap = SettingsCoordinator::GetSingleton().Snapshot();
        const auto currentGlobals = CaptureCurrentGlobals();
        const auto parsed = ParsePresetJson(content, *currentSnap, currentGlobals);
        if (!parsed.valid) {
            res.error = parsed.error;
            return res;
        }

        const auto outcome = ApplyBatchSettings(parsed.settings, parsed.globals, /*isNewGameInit=*/false);
        SetAppliedPresetIdInStore(lowerId);

        res.success = true;
        res.presetId = lowerId;
        res.presetName = parsed.name.empty() ? lowerId : parsed.name;
        res.filePath = path.string();
        res.appliedCount = parsed.recognizedKeys;
        res.ignoredKeys = parsed.ignoredKeys;
        res.autoPauseChanged = outcome.diff.autoPauseChanged;
        res.newAutoPause = outcome.newAutoPause;

        MARAS_LOG_INFO("[SettingsPresetService] Applied preset '{}' ('{}', applied={}, changed={}, ignored={})",
                       res.presetName, lowerId, res.appliedCount, outcome.diff.changedCount, res.ignoredKeys);
        return res;
    }

    SettingsPresetResult SettingsPresetService::DeletePreset(std::string_view presetId) {
        SettingsPresetResult res{};
        res.operation = "delete";

        const std::string lowerId = Foundation::StringUtils::ToLowerStd(Foundation::StringUtils::TrimView(presetId));
        if (!State::IsValidPresetId(lowerId)) {
            res.error = "Invalid preset identifier";
            return res;
        }

        const std::filesystem::path path = GetPresetsDirectory() / (lowerId + ".json");
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) {
            res.error = "Preset file not found";
            return res;
        }
        if (!std::filesystem::remove(path, ec) || ec) {
            res.error = "Failed to delete preset file";
            MARAS_LOG_ERROR("[SettingsPresetService] Failed to delete preset '{}': {}", path.string(), ec.message());
            return res;
        }

        if (GetDefaultNewGamePresetId() == lowerId) {
            PersistDefaultPresetToIni({});
        }
        if (GetAppliedPresetId() == lowerId) {
            SetAppliedPresetIdInStore({});
        }

        res.success = true;
        res.presetId = lowerId;
        res.filePath = path.string();
        MARAS_LOG_INFO("[SettingsPresetService] Deleted preset '{}'", lowerId);
        return res;
    }

    SettingsPresetResult SettingsPresetService::SetDefaultNewGamePreset(std::string_view presetId) {
        SettingsPresetResult res{};
        res.operation = "setDefault";

        const std::string lowerId = Foundation::StringUtils::ToLowerStd(Foundation::StringUtils::TrimView(presetId));
        if (lowerId.empty()) {
            PersistDefaultPresetToIni({});
            res.success = true;
            MARAS_LOG_INFO("[SettingsPresetService] Cleared DefaultNewGamePreset");
            return res;
        }

        if (!State::IsValidPresetId(lowerId)) {
            res.error = "Invalid preset identifier";
            return res;
        }

        const std::filesystem::path path = GetPresetsDirectory() / (lowerId + ".json");
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) {
            res.error = "Preset file not found";
            return res;
        }

        PersistDefaultPresetToIni(lowerId);
        res.success = true;
        res.presetId = lowerId;
        res.filePath = path.string();
        MARAS_LOG_INFO("[SettingsPresetService] Pinned DefaultNewGamePreset -> '{}'", lowerId);
        return res;
    }

    SettingsPresetResult SettingsPresetService::CopyPresetToClipboard(std::string_view presetId) {
        SettingsPresetResult res{};
        res.operation = "copy";

        std::string jsonPayload;
        const std::string trimmedId = Foundation::StringUtils::ToLowerStd(Foundation::StringUtils::TrimView(presetId));

        if (trimmedId.empty()) {
            const auto settingsSnap = SettingsCoordinator::GetSingleton().Snapshot();
            const auto globals = CaptureCurrentGlobals();
            const nlohmann::json doc = BuildPresetJsonDocument("Current Settings", "", *settingsSnap, globals);
            jsonPayload = DumpPrettyJsonSafe(doc);
            res.presetName = "Current Settings";
            res.appliedCount = doc["settings"].size();
        } else {
            if (!State::IsValidPresetId(trimmedId)) {
                res.error = "Invalid preset identifier";
                return res;
            }
            const std::filesystem::path path = GetPresetsDirectory() / (trimmedId + ".json");
            std::string readErr;
            if (!ReadFileUtf8Bounded(path, kMaxPresetFileBytes, jsonPayload, readErr)) {
                res.error = readErr;
                return res;
            }
            const auto parsed = ParsePresetJson(jsonPayload, State::SettingsData{}, State::PortableGlobalSettings{});
            res.presetId = trimmedId;
            res.presetName = parsed.name.empty() ? trimmedId : parsed.name;
            res.appliedCount = parsed.recognizedKeys;
        }

        std::string clipErr;
        if (!WriteClipboardUtf8(jsonPayload, clipErr)) {
            res.error = clipErr;
            MARAS_LOG_WARN("[SettingsPresetService] Failed to copy preset '{}' to clipboard: {}", trimmedId, clipErr);
            return res;
        }

        res.success = true;
        MARAS_LOG_INFO("[SettingsPresetService] Copied preset '{}' ({} bytes) to clipboard",
                       res.presetName, jsonPayload.size());
        return res;
    }

    SettingsClipboardPreview SettingsPresetService::ReadPresetFromClipboard() const {
        SettingsClipboardPreview preview{};

        std::string clipText;
        std::string clipErr;
        if (!ReadClipboardUtf8(clipText, clipErr)) {
            preview.error = clipErr;
            return preview;
        }

        const auto parsed = ParsePresetJson(clipText, State::SettingsData{}, State::PortableGlobalSettings{});
        preview.valid = parsed.valid;
        preview.name = parsed.name;
        preview.description = parsed.description;
        preview.marasVersion = parsed.marasVersion;
        preview.savedAt = parsed.savedAt;
        preview.settingCount = parsed.recognizedKeys;
        preview.ignoredKeys = parsed.ignoredKeys;
        preview.rawJson = std::move(clipText);
        preview.error = parsed.error;
        return preview;
    }

    SettingsPresetResult SettingsPresetService::ImportPresetFromJson(
        std::string_view rawJson,
        std::string_view saveAsName,
        std::string_view description,
        bool saveToLibrary,
        bool applyNow,
        bool overwrite) {
        SettingsPresetResult res{};
        res.operation = "import";

        if (!saveToLibrary && !applyNow) {
            res.error = "Choose at least one action (save or apply)";
            return res;
        }

        const auto currentSnap = SettingsCoordinator::GetSingleton().Snapshot();
        const auto currentGlobals = CaptureCurrentGlobals();
        const auto parsed = ParsePresetJson(rawJson, *currentSnap, currentGlobals);
        if (!parsed.valid) {
            res.error = parsed.error;
            return res;
        }

        const std::string chosenName = TrimAndCap(
            saveAsName.empty() ? std::string_view(parsed.name) : saveAsName,
            State::kMaxPresetNameLength);
        const std::string chosenDesc = TrimAndCap(
            description.empty() ? std::string_view(parsed.description) : description,
            State::kMaxPresetDescriptionLength);

        std::string presetId;
        std::filesystem::path targetPath;

        if (saveToLibrary) {
            presetId = State::SanitizePresetId(chosenName);
            if (chosenName.empty() || presetId.empty()) {
                res.error = "Preset name must contain at least one letter or number";
                return res;
            }
            targetPath = GetPresetsDirectory() / (presetId + ".json");
            std::error_code ec;
            if (!overwrite && std::filesystem::exists(targetPath, ec)) {
                res.alreadyExists = true;
                res.presetId = presetId;
                res.presetName = chosenName;
                res.error = "A preset with this name already exists";
                return res;
            }

            // Re-serialize cleanly using validated/clamped values + original metadata
            const nlohmann::json doc = BuildPresetJsonDocument(chosenName, chosenDesc, parsed.settings, parsed.globals);
            const std::string serialized = DumpPrettyJsonSafe(doc);
            std::string writeErr;
            if (!WriteFileAtomicUtf8(targetPath, serialized, writeErr)) {
                res.error = writeErr;
                MARAS_LOG_ERROR("[SettingsPresetService] Failed to save imported preset '{}': {}",
                                presetId, writeErr);
                return res;
            }
            res.filePath = targetPath.string();
        }

        if (applyNow) {
            const auto outcome = ApplyBatchSettings(parsed.settings, parsed.globals, /*isNewGameInit=*/false);
            SetAppliedPresetIdInStore(saveToLibrary ? std::string_view(presetId) : std::string_view{});
            res.autoPauseChanged = outcome.diff.autoPauseChanged;
            res.newAutoPause = outcome.newAutoPause;
        }

        res.success = true;
        res.presetId = presetId;
        res.presetName = chosenName.empty() ? std::string("Imported Preset") : chosenName;
        res.appliedCount = parsed.recognizedKeys;
        res.ignoredKeys = parsed.ignoredKeys;

        MARAS_LOG_INFO("[SettingsPresetService] Imported preset '{}' (save={}, apply={}, keys={}, ignored={})",
                       res.presetName, saveToLibrary, applyNow, res.appliedCount, res.ignoredKeys);
        return res;
    }

    SettingsPresetResult SettingsPresetService::ResetToModDefaults() {
        SettingsPresetResult res{};
        res.operation = "reset";

        const State::SettingsData defaults{};
        const State::PortableGlobalSettings defaultGlobals{};
        const auto outcome = ApplyBatchSettings(defaults, defaultGlobals, /*isNewGameInit=*/false);
        std::error_code defaultEc;
        const bool hasDefaultPresetFile = std::filesystem::exists(GetPresetsDirectory() / "default.json", defaultEc);
        SetAppliedPresetIdInStore(hasDefaultPresetFile ? std::string_view("default") : std::string_view{});

        res.success = true;
        res.presetName = "Mod Defaults";
        res.appliedCount = outcome.diff.changedCount;
        res.autoPauseChanged = outcome.diff.autoPauseChanged;
        res.newAutoPause = outcome.newAutoPause;

        MARAS_LOG_INFO("[SettingsPresetService] Reset portable settings to mod defaults (changed={})",
                       outcome.diff.changedCount);
        return res;
    }

    bool SettingsPresetService::ApplyDefaultNewGamePresetIfConfigured() {
        const std::string defaultId = GetDefaultNewGamePresetId();
        if (defaultId.empty()) {
            return false;
        }
        if (!State::IsValidPresetId(defaultId)) {
            MARAS_LOG_WARN("[SettingsPresetService] Ignoring invalid DefaultNewGamePreset '{}' in MARAS.ini",
                           defaultId);
            return false;
        }

        const std::filesystem::path path = GetPresetsDirectory() / (defaultId + ".json");
        std::string content;
        std::string readErr;
        if (!ReadFileUtf8Bounded(path, kMaxPresetFileBytes, content, readErr)) {
            MARAS_LOG_WARN("[SettingsPresetService] DefaultNewGamePreset '{}' not applied ({}): '{}'",
                           defaultId, readErr, path.string());
            return false;
        }

        const auto currentSnap = SettingsCoordinator::GetSingleton().Snapshot();
        const auto currentGlobals = CaptureCurrentGlobals();
        const auto parsed = ParsePresetJson(content, *currentSnap, currentGlobals);
        if (!parsed.valid) {
            MARAS_LOG_WARN("[SettingsPresetService] DefaultNewGamePreset '{}' failed validation: {}",
                           defaultId, parsed.error);
            return false;
        }

        const auto outcome = ApplyBatchSettings(parsed.settings, parsed.globals, /*isNewGameInit=*/true);
        SetAppliedPresetIdInStore(defaultId);
        MARAS_LOG_INFO(
            "[SettingsPresetService] Auto-applied DefaultNewGamePreset '{}' ('{}', keys={}, changed={}, ignored={})",
            parsed.name.empty() ? defaultId : parsed.name,
            defaultId,
            parsed.recognizedKeys,
            outcome.diff.changedCount,
            parsed.ignoredKeys);
        return true;
    }

}  // namespace MARAS::App
