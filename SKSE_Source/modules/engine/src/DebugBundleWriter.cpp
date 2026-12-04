#include "maras/engine/DebugBundleWriter.h"

#include "RE/Skyrim.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/NpcCompatibilityService.h"
#include "maras/state/DiagnosticZipWriter.h"

#include <Windows.h>
#include <winver.h>
#include <zlib.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <mutex>
#include <sstream>

namespace MARAS::Engine {

    namespace {

        std::mutex g_loadInfoMutex;
        CapturedSkseLoadInfo g_loadInfo;
        std::atomic<bool> g_bundleInProgress{ false };

        [[nodiscard]] std::string WideToUtf8(std::wstring_view ws) {
            if (ws.empty()) {
                return {};
            }
            const int needed = ::WideCharToMultiByte(
                CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
            if (needed <= 0) {
                return {};
            }
            std::string out(static_cast<std::size_t>(needed), '\0');
            ::WideCharToMultiByte(
                CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), out.data(), needed, nullptr, nullptr);
            return out;
        }

        [[nodiscard]] std::string ToLowerAscii(std::string_view sv) {
            std::string out(sv);
            std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            return out;
        }

        [[nodiscard]] std::string FormatPluginVersion(std::uint32_t v) {
            char buf[48]{};
            if (v <= 0xFFFFu) {
                std::snprintf(buf, sizeof(buf), "%u (0x%X)", v, v);
            } else {
                std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u",
                              (v >> 24) & 0xFFu,
                              (v >> 16) & 0xFFu,
                              (v >> 8) & 0xFFu,
                              v & 0xFFu);
            }
            return buf;
        }

        [[nodiscard]] std::tm GetLocalTimeNow() {
            const std::time_t now = std::time(nullptr);
            std::tm tmLocal{};
            localtime_s(&tmLocal, &now);
            return tmLocal;
        }

        [[nodiscard]] std::string FormatTimestampFilename(const std::tm& tmLocal) {
            char buf[32]{};
            std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d_%02d-%02d-%02d",
                          tmLocal.tm_year + 1900, tmLocal.tm_mon + 1, tmLocal.tm_mday,
                          tmLocal.tm_hour, tmLocal.tm_min, tmLocal.tm_sec);
            return buf;
        }

        [[nodiscard]] std::string FormatTimestampHuman(const std::tm& tmLocal) {
            char buf[32]{};
            std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
                          tmLocal.tm_year + 1900, tmLocal.tm_mon + 1, tmLocal.tm_mday,
                          tmLocal.tm_hour, tmLocal.tm_min, tmLocal.tm_sec);
            return buf;
        }

        bool CopyTextToClipboard(const std::wstring& text) {
            if (text.empty()) {
                return false;
            }
            if (!::OpenClipboard(nullptr)) {
                return false;
            }
            struct ClipboardGuard {
                ~ClipboardGuard() { ::CloseClipboard(); }
            } guard;

            if (!::EmptyClipboard()) {
                return false;
            }
            const std::size_t bytes = (text.size() + 1u) * sizeof(wchar_t);
            HGLOBAL hMem = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
            if (!hMem) {
                return false;
            }
            void* dst = ::GlobalLock(hMem);
            if (!dst) {
                ::GlobalFree(hMem);
                return false;
            }
            std::memcpy(dst, text.c_str(), bytes);
            ::GlobalUnlock(hMem);

            if (!::SetClipboardData(CF_UNICODETEXT, hMem)) {
                ::GlobalFree(hMem);
                return false;
            }
            return true;
        }

        bool DeflateRawZlib(std::span<const std::uint8_t> src, std::vector<std::uint8_t>& out) {
            z_stream zs{};
            if (::deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
                return false;
            }
            struct StreamGuard {
                z_stream* s;
                ~StreamGuard() { ::deflateEnd(s); }
            } guard{ &zs };

            zs.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(src.data()));
            zs.avail_in = static_cast<uInt>(src.size());

            constexpr std::size_t kOutChunk = 64u * 1024u;
            std::uint8_t tmp[kOutChunk];
            out.clear();
            out.reserve(std::min<std::size_t>(src.size() / 4u + 256u, 1024u * 1024u));

            int ret = Z_OK;
            while (ret == Z_OK) {
                zs.next_out = tmp;
                zs.avail_out = static_cast<uInt>(kOutChunk);
                ret = ::deflate(&zs, Z_FINISH);
                const std::size_t produced = kOutChunk - zs.avail_out;
                if (produced > 0) {
                    out.insert(out.end(), tmp, tmp + produced);
                }
            }
            return ret == Z_STREAM_END;
        }

        struct SharedReadResult {
            bool found{ false };
            bool ok{ false };
            bool truncated{ false };
            std::uint64_t originalSize{ 0 };
            std::string error{};
            std::vector<std::uint8_t> data{};
        };

        SharedReadResult ReadFileShared(const std::filesystem::path& path, std::uint64_t maxTailBytes) {
            SharedReadResult res{};

            HANDLE hFile = ::CreateFileW(
                path.c_str(),
                GENERIC_READ,
                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                nullptr,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                nullptr);

            if (hFile == INVALID_HANDLE_VALUE) {
                const DWORD err = ::GetLastError();
                if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) {
                    res.found = false;
                    res.error = "not found";
                } else {
                    res.found = true;
                    res.error = "CreateFileW failed (Win32 error " + std::to_string(err) + ")";
                }
                return res;
            }

            struct HandleGuard {
                HANDLE h;
                ~HandleGuard() { ::CloseHandle(h); }
            } guard{ hFile };

            res.found = true;

            LARGE_INTEGER liSize{};
            if (!::GetFileSizeEx(hFile, &liSize) || liSize.QuadPart < 0) {
                res.error = "GetFileSizeEx failed";
                return res;
            }

            res.originalSize = static_cast<std::uint64_t>(liSize.QuadPart);
            std::uint64_t bytesToRead = res.originalSize;

            if (maxTailBytes > 0 && res.originalSize > maxTailBytes) {
                res.truncated = true;
                bytesToRead = maxTailBytes;

                LARGE_INTEGER offset{};
                offset.QuadPart = static_cast<LONGLONG>(res.originalSize - maxTailBytes);
                if (!::SetFilePointerEx(hFile, offset, nullptr, FILE_BEGIN)) {
                    res.error = "SetFilePointerEx failed";
                    return res;
                }
            }

            std::vector<std::uint8_t> raw;
            raw.reserve(static_cast<std::size_t>(bytesToRead));

            constexpr DWORD kChunkSize = 64u * 1024u;
            std::uint8_t chunk[kChunkSize];
            std::uint64_t remaining = bytesToRead;

            while (remaining > 0) {
                const DWORD toRead = static_cast<DWORD>(std::min<std::uint64_t>(remaining, kChunkSize));
                DWORD bytesRead = 0;
                if (!::ReadFile(hFile, chunk, toRead, &bytesRead, nullptr)) {
                    const DWORD err = ::GetLastError();
                    res.error = "ReadFile failed (Win32 error " + std::to_string(err) + ")";
                    return res;
                }
                if (bytesRead == 0) {
                    break;
                }
                raw.insert(raw.end(), chunk, chunk + bytesRead);
                remaining -= bytesRead;
            }

            if (res.truncated && !raw.empty()) {
                res.data = State::AlignTruncatedLogTail(raw, res.originalSize, "[MARAS Debug]");
            } else {
                res.data = std::move(raw);
            }

            res.ok = true;
            return res;
        }

    }  // namespace

    void CaptureSkseLoadInfo(const SKSE::LoadInterface* skse) {
        if (!skse) {
            return;
        }
        std::lock_guard lock(g_loadInfoMutex);
        g_loadInfo.skseVersion = skse->SKSEVersion();
        g_loadInfo.runtimeVersion = skse->RuntimeVersion().string();
        g_loadInfo.sksePluginVersions.clear();

        static constexpr const char* kPluginsToQuery[] = {
            "MARAS",
            "Magelight",
            "MagelightUI",
            "SkyrimNet",
            "MORWHA",
            "OStim",
            "OStimNavigator",
            "OStimNet",
            "Awww",
            "SexLabUtil",
            "PapyrusUtil",
            "NativeEditorIDFix",
            "po3_Tweaks",
            "po3_PapyrusExtender",
            "DynamicPersistentForms",
            "PrismaUI",
            "FISS",
        };
        for (const char* pluginName : kPluginsToQuery) {
            if (const auto* info = skse->GetPluginInfo(pluginName)) {
                g_loadInfo.sksePluginVersions.emplace_back(pluginName, FormatPluginVersion(info->version));
            }
        }
    }

    CapturedSkseLoadInfo GetCapturedSkseLoadInfo() {
        std::lock_guard lock(g_loadInfoMutex);
        return g_loadInfo;
    }

    std::string FormatPackedSkseVersion(std::uint32_t packedVersion) {
        char buf[48]{};
        std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u",
                      (packedVersion >> 24) & 0xFFu,
                      (packedVersion >> 16) & 0xFFu,
                      (packedVersion >> 4) & 0xFFFu,
                      packedVersion & 0xFu);
        return buf;
    }

    std::filesystem::path GetSkseLogDirectory() {
        auto logDir = SKSE::log::log_directory();
        if (!logDir) {
            return {};
        }
        std::filesystem::path p = *logDir;
        std::error_code ec;
        if (!std::filesystem::is_directory(p, ec)) {
            p = p.parent_path();
        }
        return p;
    }

    LoadedModuleProbe QueryLoadedModule(const wchar_t* moduleName) {
        LoadedModuleProbe probe{};
        if (!moduleName || *moduleName == L'\0') {
            return probe;
        }
        HMODULE hMod = ::GetModuleHandleW(moduleName);
        if (!hMod) {
            return probe;
        }
        probe.loaded = true;

        wchar_t pathBuf[MAX_PATH * 2]{};
        const DWORD pathLen = ::GetModuleFileNameW(hMod, pathBuf, static_cast<DWORD>(std::size(pathBuf)));
        if (pathLen > 0 && pathLen < std::size(pathBuf)) {
            probe.path = WideToUtf8(std::wstring_view(pathBuf, pathLen));

            DWORD dummy = 0;
            const DWORD verSize = ::GetFileVersionInfoSizeW(pathBuf, &dummy);
            if (verSize > 0) {
                std::vector<std::uint8_t> verData(verSize);
                if (::GetFileVersionInfoW(pathBuf, 0, verSize, verData.data())) {
                    VS_FIXEDFILEINFO* fixed = nullptr;
                    UINT fixedLen = 0;
                    if (::VerQueryValueW(verData.data(), L"\\", reinterpret_cast<LPVOID*>(&fixed), &fixedLen) &&
                        fixed && fixedLen >= sizeof(VS_FIXEDFILEINFO)) {
                        char vbuf[64]{};
                        std::snprintf(vbuf, sizeof(vbuf), "%u.%u.%u.%u",
                                      HIWORD(fixed->dwFileVersionMS),
                                      LOWORD(fixed->dwFileVersionMS),
                                      HIWORD(fixed->dwFileVersionLS),
                                      LOWORD(fixed->dwFileVersionLS));
                        probe.version = vbuf;
                    }
                }
            }
        }
        return probe;
    }

    std::string BuildActiveLoadOrderText() {
        std::ostringstream os;
        auto* dh = RE::TESDataHandler::GetSingleton();
        if (!dh) {
            os << "TESDataHandler unavailable.\n";
            return os.str();
        }

        const std::uint8_t regularCount = dh->GetLoadedModCount();
        const std::uint16_t lightCount = dh->GetLoadedLightModCount();
        const auto* regularMods = dh->GetLoadedMods();
        const auto* lightMods = dh->GetLoadedLightMods();

        os << "# Active Plugins Load Order\n";
        os << "# Regular (ESM/ESP): " << static_cast<unsigned>(regularCount)
           << " | Light (ESL): " << lightCount << "\n\n";

        os << "[Regular Plugins]\n";
        if (regularMods) {
            for (std::uint8_t i = 0; i < regularCount; ++i) {
                if (const auto* f = regularMods[i]) {
                    char idx[16]{};
                    std::snprintf(idx, sizeof(idx), "[%02X] ", f->GetCompileIndex());
                    os << idx << f->GetFilename() << "\n";
                }
            }
        }

        os << "\n[Light (ESL) Plugins]\n";
        if (lightMods) {
            for (std::uint16_t i = 0; i < lightCount; ++i) {
                if (const auto* f = lightMods[i]) {
                    char idx[16]{};
                    std::snprintf(idx, sizeof(idx), "[FE:%03X] ", f->GetSmallFileCompileIndex());
                    os << idx << f->GetFilename() << "\n";
                }
            }
        }

        return os.str();
    }

    std::vector<std::string> ListRecentCrashLogs(const std::filesystem::path& skseLogDir) {
        std::vector<std::string> recentCrashes;
        if (skseLogDir.empty()) {
            return recentCrashes;
        }
        std::error_code ec;
        const auto nowSys = std::filesystem::file_time_type::clock::now();
        for (const auto& entry : std::filesystem::directory_iterator(skseLogDir, ec)) {
            if (!entry.is_regular_file(ec)) {
                continue;
            }
            const std::string fname = WideToUtf8(entry.path().filename().wstring());
            const std::string lower = ToLowerAscii(fname);
            if (lower.rfind("crash-", 0) == 0 && lower.ends_with(".log")) {
                const auto ftime = entry.last_write_time(ec);
                if (!ec && (nowSys - ftime) <= std::chrono::hours(24)) {
                    const auto sz = entry.file_size(ec);
                    recentCrashes.push_back(fname + " (" + State::FormatByteSize(sz) + ")");
                }
            }
        }
        std::sort(recentCrashes.begin(), recentCrashes.end());
        return recentCrashes;
    }

    DebugBundleOutcome WriteDebugBundleZip(const DebugBundleRequest& request) {
        DebugBundleOutcome outcome{};

        bool expected = false;
        if (!g_bundleInProgress.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
            outcome.error = "Debug bundle export is already in progress.";
            return outcome;
        }
        struct ProgressGuard {
            ~ProgressGuard() { g_bundleInProgress.store(false, std::memory_order_release); }
        } progressGuard;

        const auto tStart = std::chrono::steady_clock::now();

        MARAS_LOG_INFO("[DebugBundleWriter] Starting debug bundle export (note='{}')", request.userNote);
        if (const auto& logger = MARAS::GetLogger()) {
            logger->flush();
        } else if (auto defLogger = spdlog::default_logger()) {
            defLogger->flush();
        }

        const std::filesystem::path skseLogDir = GetSkseLogDirectory();
        if (skseLogDir.empty()) {
            outcome.error = "SKSE log directory is unavailable.";
            MARAS_LOG_ERROR("[DebugBundleWriter] SKSE log directory unavailable");
            return outcome;
        }

        const std::filesystem::path myGamesDir = skseLogDir.parent_path();
        const std::filesystem::path outDir = skseLogDir / L"MARAS_Debug";

        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        if (ec) {
            outcome.error = "Failed to create output folder '" + WideToUtf8(outDir.wstring()) + "': " + ec.message();
            MARAS_LOG_ERROR("[DebugBundleWriter] {}", outcome.error);
            return outcome;
        }

        const std::tm nowTm = GetLocalTimeNow();
        const std::string zipFilename = "MARAS_Debug_" + FormatTimestampFilename(nowTm) + ".zip";
        const std::filesystem::path zipPath = outDir / zipFilename;

        State::DiagnosticZipArchive archive;
        archive.SetTimestamp(State::EncodeDosDateTime(
            nowTm.tm_year + 1900,
            nowTm.tm_mon + 1,
            nowTm.tm_mday,
            nowTm.tm_hour,
            nowTm.tm_min,
            nowTm.tm_sec));
        archive.SetDeflateCallback(&DeflateRawZlib);

        std::ostringstream manifest;
        manifest << "M.A.R.A.S. Debug Bundle Manifest\n";
        manifest << "Created: " << FormatTimestampHuman(nowTm) << "\n";
        manifest << "Archive: " << WideToUtf8(zipPath.wstring()) << "\n";
        if (!request.userNote.empty()) {
            manifest << "Note:    " << request.userNote << "\n";
        }
        manifest << "\n";

        std::uint64_t totalRawBytes = 0;

        auto addGenerated = [&](std::string_view archivePath, std::string_view content) {
            State::ZipAddedEntryInfo info{};
            if (archive.AddTextFile(archivePath, content, &info)) {
                totalRawBytes += info.uncompressedSize;
                manifest << "[GENERATED] " << info.normalizedPath
                         << " (" << State::FormatByteSize(info.uncompressedSize)
                         << " -> " << State::FormatByteSize(info.compressedSize) << ")\n";
            } else {
                manifest << "[ERROR]     " << archivePath << " (failed to stage into archive)\n";
            }
        };

        // 1. Caller-generated live diagnostics & dumps
        for (const auto& gen : request.generatedEntries) {
            addGenerated(gen.archivePath, gen.content);
        }
        addGenerated("diagnostics/load_order.txt", BuildActiveLoadOrderText());

        // 2. Curated logs, dumps & safe non-secret configs (NEVER includes API keys / SkyrimNet auth configs)
        constexpr std::uint64_t kMB = 1024ULL * 1024ULL;
        const wchar_t* skseCoreLogName = REL::Module::IsVR() ? L"sksevr.log" : L"skse64.log";
        const std::string skseCoreArchiveName = REL::Module::IsVR() ? "logs/sksevr.log" : "logs/skse64.log";

        std::vector<DiskBundleEntrySpec> specs = {
            // Core MARAS & SKSE logs
            { "logs/MARAS.log",                    skseLogDir / L"MARAS.log",                   16u * kMB, true  },
            { "logs/MARAS_MigrationReport.log",    skseLogDir / L"MARAS_MigrationReport.log",    4u * kMB, false },
            { skseCoreArchiveName,                 skseLogDir / skseCoreLogName,                 4u * kMB, false },
            { "logs/Magelight.log",                skseLogDir / L"Magelight.log",                8u * kMB, false },
            { "logs/Papyrus.0.log",                myGamesDir / L"Logs" / L"Script" / L"Papyrus.0.log", 8u * kMB, false },

            // Soft-dependency integration logs (if installed)
            { "logs/SkyrimNet.log",                skseLogDir / L"SkyrimNet.log",                8u * kMB, false },
            { "logs/MORWHA.log",                   skseLogDir / L"MORWHA.log",                   8u * kMB, false },
            { "logs/OStim.log",                    skseLogDir / L"OStim.log",                    4u * kMB, false },
            { "logs/OStimNet.log",                 skseLogDir / L"OStimNet.log",                 4u * kMB, false },
            { "logs/Awww.log",                     skseLogDir / L"Awww.log",                     4u * kMB, false },
            { "logs/DPF.log",                      skseLogDir / L"DPF.log",                      2u * kMB, false },

            // MARAS diagnostic reports & safe non-secret configs
            { "dumps/npc_index_promotions.txt",    "Data/SKSE/Plugins/MARAS/dumps/npc_index_promotions.txt", 8u * kMB, false },
            { "config/MARAS.ini",                  "Data/SKSE/Plugins/MARAS.ini",                            1u * kMB, false },
            { "config/PackageOverrides.ini",       "Data/SKSE/Plugins/PackageOverrides.ini",                 1u * kMB, false },
            { "config/npc_index_overrides.ini",    "Data/SKSE/Plugins/MARAS/npc_index_overrides.ini",        1u * kMB, false },
            { "config/userNpcCompatibility.json",  std::filesystem::path(NpcCompatibilityService::kUserConfigRelativePath), 2u * kMB, false },
            { "config/version.txt",                "Data/SKSE/Plugins/MARAS/version.txt",                    64u * 1024u, false },
        };

        for (const auto& extra : request.extraDiskEntries) {
            specs.push_back(extra);
        }

        for (const auto& spec : specs) {
            const auto readRes = ReadFileShared(spec.sourcePath, spec.maxTailBytes);
            if (!readRes.found) {
                manifest << "[MISSING]   " << spec.archivePath
                         << " (source: " << WideToUtf8(spec.sourcePath.wstring()) << ")\n";
                if (spec.coreLog) {
                    outcome.missingCoreLogs.push_back(spec.archivePath);
                }
                continue;
            }
            if (!readRes.ok) {
                manifest << "[ERROR]     " << spec.archivePath
                         << " (" << readRes.error << "; source: " << WideToUtf8(spec.sourcePath.wstring()) << ")\n";
                if (spec.coreLog) {
                    outcome.missingCoreLogs.push_back(spec.archivePath + " [" + readRes.error + "]");
                }
                continue;
            }

            State::ZipAddedEntryInfo info{};
            if (archive.AddFileBytes(spec.archivePath, readRes.data, &info)) {
                totalRawBytes += info.uncompressedSize;
                manifest << (readRes.truncated ? "[TRUNCATED] " : "[INCLUDED]  ")
                         << info.normalizedPath
                         << " (" << State::FormatByteSize(info.uncompressedSize);
                if (readRes.truncated) {
                    manifest << " tail of " << State::FormatByteSize(readRes.originalSize);
                }
                manifest << " -> " << State::FormatByteSize(info.compressedSize) << ")\n";
            } else {
                manifest << "[ERROR]     " << spec.archivePath << " (failed to stage into archive)\n";
            }
        }

        // 3. Manifest
        (void)archive.AddTextFile("bundle_manifest.txt", manifest.str());

        std::size_t writtenZipBytes = 0;
        std::string writeErr;
        if (!archive.WriteZipFileAtomic(zipPath, &writtenZipBytes, &writeErr)) {
            outcome.error = writeErr.empty() ? "Failed to write diagnostic zip archive." : writeErr;
            MARAS_LOG_ERROR("[DebugBundleWriter] {}", outcome.error);
            return outcome;
        }

        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - tStart).count();

        const std::filesystem::path absPath = std::filesystem::weakly_canonical(zipPath, ec);
        const std::filesystem::path& finalPath = ec ? zipPath : absPath;

        outcome.ok = true;
        outcome.zipPathUtf8 = WideToUtf8(finalPath.wstring());
        outcome.entryCount = archive.FileCount();
        outcome.totalRawBytes = totalRawBytes;
        outcome.totalZipBytes = static_cast<std::uint64_t>(writtenZipBytes);
        outcome.elapsedMs = elapsedMs;
        outcome.copiedToClipboard = CopyTextToClipboard(finalPath.wstring());

        MARAS_LOG_INFO(
            "[DebugBundleWriter] Created '{}' ({} entries, {} -> {}, {} ms, clipboard={})",
            outcome.zipPathUtf8,
            outcome.entryCount,
            State::FormatByteSize(outcome.totalRawBytes),
            State::FormatByteSize(outcome.totalZipBytes),
            outcome.elapsedMs,
            outcome.copiedToClipboard);

        return outcome;
    }

}  // namespace MARAS::Engine
