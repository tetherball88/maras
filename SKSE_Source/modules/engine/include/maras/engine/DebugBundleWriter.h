#pragma once

#include "SKSE/SKSE.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace MARAS::Engine {

    struct CapturedSkseLoadInfo {
        std::uint32_t skseVersion{ 0 };
        std::string runtimeVersion{};
        std::vector<std::pair<std::string, std::string>> sksePluginVersions{};
    };

    struct LoadedModuleProbe {
        bool loaded{ false };
        std::string version{};
        std::string path{};
    };

    struct GeneratedBundleEntry {
        std::string archivePath{};
        std::string content{};
    };

    struct DiskBundleEntrySpec {
        std::string archivePath{};
        std::filesystem::path sourcePath{};
        std::uint64_t maxTailBytes{ 0 };  // 0 = full file
        bool coreLog{ false };
    };

    struct DebugBundleRequest {
        std::string userNote{};
        std::vector<GeneratedBundleEntry> generatedEntries{};
        std::vector<DiskBundleEntrySpec> extraDiskEntries{};
    };

    struct DebugBundleOutcome {
        bool ok{ false };
        std::string zipPathUtf8{};
        std::size_t entryCount{ 0 };
        std::uint64_t totalRawBytes{ 0 };
        std::uint64_t totalZipBytes{ 0 };
        std::int64_t elapsedMs{ 0 };
        bool copiedToClipboard{ false };
        std::vector<std::string> missingCoreLogs{};
        std::string error{};
    };

    /// Captures SKSE version, Skyrim runtime version, and soft-dependency SKSE plugin versions at SKSEPluginLoad.
    void CaptureSkseLoadInfo(const SKSE::LoadInterface* skse);

    /// Returns a thread-safe copy of the captured SKSE load metadata.
    [[nodiscard]] CapturedSkseLoadInfo GetCapturedSkseLoadInfo();

    /// Formats a packed SKSE version integer (e.g. `2.2.6.0`).
    [[nodiscard]] std::string FormatPackedSkseVersion(std::uint32_t packedVersion);

    /// Returns the active SKSE log directory (e.g. `Documents/My Games/Skyrim Special Edition/SKSE`).
    [[nodiscard]] std::filesystem::path GetSkseLogDirectory();

    /// Queries a loaded DLL's full path and PE FileVersion info (if loaded in the Skyrim process).
    [[nodiscard]] LoadedModuleProbe QueryLoadedModule(const wchar_t* moduleName);

    /// Builds a text listing of active regular (ESM/ESP) and light (ESL) plugins from TESDataHandler.
    [[nodiscard]] std::string BuildActiveLoadOrderText();

    /// Lists crash logs (`crash-*.log`) modified within the last 24 hours in `skseLogDir` (names & sizes only).
    [[nodiscard]] std::vector<std::string> ListRecentCrashLogs(const std::filesystem::path& skseLogDir);

    /// Builds and atomically writes a DEFLATE-compressed PKZIP diagnostic bundle under
    /// `<SKSE log dir>/MARAS_Debug/MARAS_Debug_<timestamp>.zip`, flushing MARAS.log first and
    /// copying the resulting archive path to the Windows clipboard.
    [[nodiscard]] DebugBundleOutcome WriteDebugBundleZip(const DebugBundleRequest& request);

}  // namespace MARAS::Engine
