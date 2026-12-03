#include "maras/state/DiagnosticZipWriter.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>
#include <limits>
#include <string>

namespace MARAS::State {

    namespace {

        constexpr std::uint16_t kZipVersionNeeded = 20u;
        constexpr std::uint16_t kZipUtf8Flag = 0x0800u;
        constexpr std::uint16_t kZipMethodStore = 0u;
        constexpr std::uint16_t kZipMethodDeflate = 8u;

        constexpr std::array<std::uint32_t, 256> BuildCrc32Table() noexcept {
            std::array<std::uint32_t, 256> table{};
            for (std::uint32_t i = 0; i < 256u; ++i) {
                std::uint32_t c = i;
                for (int bit = 0; bit < 8; ++bit) {
                    c = (c & 1u) != 0u ? (0xEDB88320u ^ (c >> 1u)) : (c >> 1u);
                }
                table[i] = c;
            }
            return table;
        }

        constexpr auto kCrc32Table = BuildCrc32Table();

        void AppendU16Le(std::vector<std::uint8_t>& out, std::uint16_t v) {
            out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
            out.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
        }

        void AppendU32Le(std::vector<std::uint8_t>& out, std::uint32_t v) {
            out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
            out.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
            out.push_back(static_cast<std::uint8_t>((v >> 16u) & 0xFFu));
            out.push_back(static_cast<std::uint8_t>((v >> 24u) & 0xFFu));
        }

    }  // namespace

    std::uint32_t ComputeCrc32(std::span<const std::uint8_t> bytes) noexcept {
        std::uint32_t crc = 0xFFFFFFFFu;
        for (const std::uint8_t b : bytes) {
            crc = kCrc32Table[(crc ^ b) & 0xFFu] ^ (crc >> 8u);
        }
        return crc ^ 0xFFFFFFFFu;
    }

    std::string NormalizeZipPath(std::string_view rawPath) {
        std::vector<std::string_view> segments;
        std::size_t pos = 0;
        while (pos < rawPath.size()) {
            while (pos < rawPath.size() && (rawPath[pos] == '/' || rawPath[pos] == '\\')) {
                ++pos;
            }
            if (pos >= rawPath.size()) {
                break;
            }
            std::size_t end = pos;
            while (end < rawPath.size() && rawPath[end] != '/' && rawPath[end] != '\\') {
                ++end;
            }
            const std::string_view seg = rawPath.substr(pos, end - pos);
            if (seg == ".") {
                // Skip no-op segment
            } else if (seg == "..") {
                if (!segments.empty()) {
                    segments.pop_back();
                }
            } else if (!seg.empty()) {
                segments.push_back(seg);
            }
            pos = end;
        }

        std::string out;
        for (std::size_t i = 0; i < segments.size(); ++i) {
            if (i > 0) {
                out.push_back('/');
            }
            out.append(segments[i]);
        }
        return out;
    }

    ZipDosDateTime EncodeDosDateTime(
        int year,
        int month,
        int day,
        int hour,
        int minute,
        int second) noexcept {
        const int clampedYear = std::clamp(year, 1980, 2107) - 1980;
        const int clampedMonth = std::clamp(month, 1, 12);
        const int clampedDay = std::clamp(day, 1, 31);
        const int clampedHour = std::clamp(hour, 0, 23);
        const int clampedMinute = std::clamp(minute, 0, 59);
        const int clampedSecond = std::clamp(second, 0, 59) / 2;

        ZipDosDateTime out{};
        out.dosTime = static_cast<std::uint16_t>(
            ((clampedHour & 0x1F) << 11) |
            ((clampedMinute & 0x3F) << 5) |
            (clampedSecond & 0x1F));
        out.dosDate = static_cast<std::uint16_t>(
            ((clampedYear & 0x7F) << 9) |
            ((clampedMonth & 0x0F) << 5) |
            (clampedDay & 0x1F));
        return out;
    }

    std::string FormatByteSize(std::uint64_t bytes) {
        char buf[64]{};
        if (bytes >= 1024ULL * 1024ULL) {
            std::snprintf(buf, sizeof(buf), "%.2f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
        } else if (bytes >= 1024ULL) {
            std::snprintf(buf, sizeof(buf), "%.1f KB", static_cast<double>(bytes) / 1024.0);
        } else {
            std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
        }
        return buf;
    }

    std::vector<std::uint8_t> AlignTruncatedLogTail(
        std::span<const std::uint8_t> tailBytes,
        std::uint64_t originalFileSize,
        std::string_view bannerPrefix) {
        std::size_t cutPos = 0;
        const std::size_t scanLimit = std::min<std::size_t>(tailBytes.size(), 4096u);
        for (std::size_t i = 0; i < scanLimit; ++i) {
            if (tailBytes[i] == static_cast<std::uint8_t>('\n')) {
                cutPos = i + 1;
                break;
            }
        }

        const std::size_t keptBytes = tailBytes.size() - cutPos;
        std::string banner;
        banner.reserve(160);
        banner.append(bannerPrefix);
        banner.append(" Log truncated to keep archive compact: showing last ");
        banner.append(FormatByteSize(keptBytes));
        banner.append(" of ");
        banner.append(FormatByteSize(originalFileSize));
        banner.append(" total.\r\n\r\n");

        std::vector<std::uint8_t> out;
        out.reserve(banner.size() + keptBytes);
        out.insert(out.end(),
                   reinterpret_cast<const std::uint8_t*>(banner.data()),
                   reinterpret_cast<const std::uint8_t*>(banner.data()) + banner.size());
        if (keptBytes > 0) {
            out.insert(out.end(), tailBytes.begin() + static_cast<std::ptrdiff_t>(cutPos), tailBytes.end());
        }
        return out;
    }

    void DiagnosticZipArchive::Clear() noexcept {
        entries_.clear();
    }

    bool DiagnosticZipArchive::AddFileBytes(
        std::string_view archivePath,
        std::span<const std::uint8_t> content,
        ZipAddedEntryInfo* outInfo) {
        std::string normPath = NormalizeZipPath(archivePath);
        if (normPath.empty() || normPath.size() > 0xFFFFu) {
            return false;
        }
        if (content.size() > static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max())) {
            return false;
        }

        const std::uint32_t crc = ComputeCrc32(content);
        const std::uint32_t rawSize = static_cast<std::uint32_t>(content.size());

        std::uint16_t method = kZipMethodStore;
        std::vector<std::uint8_t> payload;
        if (deflateFn_ && !content.empty()) {
            std::vector<std::uint8_t> compressed;
            if (deflateFn_(content, compressed) && compressed.size() < content.size()) {
                payload = std::move(compressed);
                method = kZipMethodDeflate;
            }
        }
        if (method == kZipMethodStore && !content.empty()) {
            payload.assign(content.begin(), content.end());
        }

        const std::uint32_t compSize = static_cast<std::uint32_t>(payload.size());
        if (outInfo) {
            outInfo->normalizedPath = normPath;
            outInfo->uncompressedSize = rawSize;
            outInfo->compressedSize = compSize;
            outInfo->method = method;
            outInfo->crc32 = crc;
        }

        entries_.push_back(Entry{
            .path = std::move(normPath),
            .payload = std::move(payload),
            .uncompressedSize = rawSize,
            .crc32 = crc,
            .method = method
        });
        return true;
    }

    bool DiagnosticZipArchive::AddTextFile(
        std::string_view archivePath,
        std::string_view text,
        ZipAddedEntryInfo* outInfo) {
        const auto* rawPtr = reinterpret_cast<const std::uint8_t*>(text.data());
        return AddFileBytes(archivePath, std::span<const std::uint8_t>{ rawPtr, text.size() }, outInfo);
    }

    bool DiagnosticZipArchive::BuildZipBytes(
        std::vector<std::uint8_t>& outZipBytes,
        std::string* outError) const {
        outZipBytes.clear();
        if (entries_.size() > 0xFFFFu) {
            if (outError) {
                *outError = "Archive exceeds 65535-file PKZIP v2.0 limit";
            }
            return false;
        }

        std::size_t estimatedSize = 22u;
        for (const auto& e : entries_) {
            estimatedSize += 30u + e.path.size() + e.payload.size() + 46u + e.path.size();
        }
        if (estimatedSize > static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max())) {
            if (outError) {
                *outError = "Archive exceeds 4 GB PKZIP v2.0 limit";
            }
            return false;
        }
        outZipBytes.reserve(estimatedSize);

        std::vector<std::uint32_t> localHeaderOffsets;
        localHeaderOffsets.reserve(entries_.size());

        // Local File Headers + Payloads
        for (const auto& e : entries_) {
            if (outZipBytes.size() > static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max())) {
                if (outError) {
                    *outError = "Archive offset overflowed 32-bit PKZIP v2.0 limit";
                }
                return false;
            }
            localHeaderOffsets.push_back(static_cast<std::uint32_t>(outZipBytes.size()));

            const std::uint32_t compSize = static_cast<std::uint32_t>(e.payload.size());
            AppendU32Le(outZipBytes, 0x04034B50u);  // Local file header signature
            AppendU16Le(outZipBytes, kZipVersionNeeded);
            AppendU16Le(outZipBytes, kZipUtf8Flag);
            AppendU16Le(outZipBytes, e.method);
            AppendU16Le(outZipBytes, timestamp_.dosTime);
            AppendU16Le(outZipBytes, timestamp_.dosDate);
            AppendU32Le(outZipBytes, e.crc32);
            AppendU32Le(outZipBytes, compSize);
            AppendU32Le(outZipBytes, e.uncompressedSize);
            AppendU16Le(outZipBytes, static_cast<std::uint16_t>(e.path.size()));
            AppendU16Le(outZipBytes, 0u);  // extra field length
            outZipBytes.insert(outZipBytes.end(),
                               reinterpret_cast<const std::uint8_t*>(e.path.data()),
                               reinterpret_cast<const std::uint8_t*>(e.path.data()) + e.path.size());
            if (!e.payload.empty()) {
                outZipBytes.insert(outZipBytes.end(), e.payload.begin(), e.payload.end());
            }
        }

        if (outZipBytes.size() > static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max())) {
            if (outError) {
                *outError = "Central directory offset overflowed 32-bit PKZIP v2.0 limit";
            }
            return false;
        }
        const std::uint32_t centralDirOffset = static_cast<std::uint32_t>(outZipBytes.size());

        // Central Directory File Headers
        for (std::size_t i = 0; i < entries_.size(); ++i) {
            const auto& e = entries_[i];
            const std::uint32_t compSize = static_cast<std::uint32_t>(e.payload.size());

            AppendU32Le(outZipBytes, 0x02014B50u);  // Central file header signature
            AppendU16Le(outZipBytes, kZipVersionNeeded);
            AppendU16Le(outZipBytes, kZipVersionNeeded);
            AppendU16Le(outZipBytes, kZipUtf8Flag);
            AppendU16Le(outZipBytes, e.method);
            AppendU16Le(outZipBytes, timestamp_.dosTime);
            AppendU16Le(outZipBytes, timestamp_.dosDate);
            AppendU32Le(outZipBytes, e.crc32);
            AppendU32Le(outZipBytes, compSize);
            AppendU32Le(outZipBytes, e.uncompressedSize);
            AppendU16Le(outZipBytes, static_cast<std::uint16_t>(e.path.size()));
            AppendU16Le(outZipBytes, 0u);  // extra length
            AppendU16Le(outZipBytes, 0u);  // comment length
            AppendU16Le(outZipBytes, 0u);  // disk number start
            AppendU16Le(outZipBytes, 0u);  // internal attributes
            AppendU32Le(outZipBytes, 0u);  // external attributes
            AppendU32Le(outZipBytes, localHeaderOffsets[i]);
            outZipBytes.insert(outZipBytes.end(),
                               reinterpret_cast<const std::uint8_t*>(e.path.data()),
                               reinterpret_cast<const std::uint8_t*>(e.path.data()) + e.path.size());
        }

        const std::uint32_t centralDirSize =
            static_cast<std::uint32_t>(outZipBytes.size() - centralDirOffset);

        // End of Central Directory Record (22 bytes)
        AppendU32Le(outZipBytes, 0x06054B50u);
        AppendU16Le(outZipBytes, 0u);  // disk number
        AppendU16Le(outZipBytes, 0u);  // disk with central directory
        AppendU16Le(outZipBytes, static_cast<std::uint16_t>(entries_.size()));
        AppendU16Le(outZipBytes, static_cast<std::uint16_t>(entries_.size()));
        AppendU32Le(outZipBytes, centralDirSize);
        AppendU32Le(outZipBytes, centralDirOffset);
        AppendU16Le(outZipBytes, 0u);  // comment length

        return true;
    }

    bool DiagnosticZipArchive::WriteZipFileAtomic(
        const std::filesystem::path& outputPath,
        std::size_t* outTotalZipBytes,
        std::string* outError) const {
        std::vector<std::uint8_t> zipBytes;
        if (!BuildZipBytes(zipBytes, outError)) {
            return false;
        }

        std::error_code ec;
        if (outputPath.has_parent_path()) {
            std::filesystem::create_directories(outputPath.parent_path(), ec);
            if (ec) {
                if (outError) {
                    *outError = "Failed to create output directory: " + ec.message();
                }
                return false;
            }
        }

        std::filesystem::path tmpPath = outputPath;
        tmpPath += ".tmp";

        {
            std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
            if (!out.is_open()) {
                if (outError) {
                    *outError = "Could not open temporary diagnostic archive file for writing";
                }
                return false;
            }
            if (!zipBytes.empty()) {
                out.write(
                    reinterpret_cast<const char*>(zipBytes.data()),
                    static_cast<std::streamsize>(zipBytes.size()));
            }
            out.flush();
            if (!out.good()) {
                out.close();
                std::filesystem::remove(tmpPath, ec);
                if (outError) {
                    *outError = "Failed flushing diagnostic archive bytes to disk";
                }
                return false;
            }
        }

        std::filesystem::rename(tmpPath, outputPath, ec);
        if (ec) {
            std::error_code rmEc;
            std::filesystem::remove(outputPath, rmEc);
            ec.clear();
            std::filesystem::rename(tmpPath, outputPath, ec);
            if (ec) {
                std::filesystem::remove(tmpPath, rmEc);
                if (outError) {
                    *outError = "Failed committing temporary diagnostic archive: " + ec.message();
                }
                return false;
            }
        }

        if (outTotalZipBytes) {
            *outTotalZipBytes = zipBytes.size();
        }
        return true;
    }

}  // namespace MARAS::State
