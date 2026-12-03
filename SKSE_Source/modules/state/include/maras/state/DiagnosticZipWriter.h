#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace MARAS::State {

    /// Optional raw-DEFLATE compressor callback (RFC 1951, no zlib header/trailer).
    /// Returns true on success with compressed bytes written into `outCompressed`.
    using ZipDeflateCallback = bool (*)(
        std::span<const std::uint8_t> src,
        std::vector<std::uint8_t>& outCompressed);

    struct ZipDosDateTime {
        std::uint16_t dosTime{ 0 };
        std::uint16_t dosDate{ 0x0021u };  // 1980-01-01
    };

    struct ZipAddedEntryInfo {
        std::string normalizedPath{};
        std::uint32_t uncompressedSize{ 0 };
        std::uint32_t compressedSize{ 0 };
        std::uint16_t method{ 0 };  // 0 = STORE, 8 = DEFLATE
        std::uint32_t crc32{ 0 };
    };

    /// Computes standard IEEE 802.3 CRC-32 (polynomial 0xEDB88320).
    [[nodiscard]] std::uint32_t ComputeCrc32(std::span<const std::uint8_t> bytes) noexcept;

    /// Normalizes a ZIP internal path: backslashes -> '/', trims leading '/', strips '.'/'..' segments.
    [[nodiscard]] std::string NormalizeZipPath(std::string_view rawPath);

    /// Encodes a local calendar timestamp into PKZIP MS-DOS time/date fields (clamped to 1980-2107).
    [[nodiscard]] ZipDosDateTime EncodeDosDateTime(
        int year,
        int month,
        int day,
        int hour,
        int minute,
        int second) noexcept;

    /// Formats a byte count into human-readable B / KB / MB text.
    [[nodiscard]] std::string FormatByteSize(std::uint64_t bytes);

    /// Aligns a tail-truncated log buffer to the first newline within the first 4 KB
    /// and prepends a readable truncation banner.
    [[nodiscard]] std::vector<std::uint8_t> AlignTruncatedLogTail(
        std::span<const std::uint8_t> tailBytes,
        std::uint64_t originalFileSize,
        std::string_view bannerPrefix = "[MARAS Debug]");

    /// Pure engine-free PKZIP v2.0 archive builder (UTF-8 path flag + IEEE CRC-32 +
    /// optional raw-DEFLATE compression with automatic STORE fallback + atomic file write).
    class DiagnosticZipArchive {
    public:
        void Clear() noexcept;

        void SetTimestamp(ZipDosDateTime ts) noexcept { timestamp_ = ts; }
        void SetDeflateCallback(ZipDeflateCallback fn) noexcept { deflateFn_ = fn; }

        [[nodiscard]] std::size_t FileCount() const noexcept { return entries_.size(); }

        /// Adds a binary file entry. Returns false if normalized path is empty or payload exceeds 32-bit ZIP limits.
        bool AddFileBytes(
            std::string_view archivePath,
            std::span<const std::uint8_t> content,
            ZipAddedEntryInfo* outInfo = nullptr);

        /// Adds a UTF-8 text file entry.
        bool AddTextFile(
            std::string_view archivePath,
            std::string_view text,
            ZipAddedEntryInfo* outInfo = nullptr);

        /// Serializes the complete PKZIP archive into `outZipBytes`.
        [[nodiscard]] bool BuildZipBytes(
            std::vector<std::uint8_t>& outZipBytes,
            std::string* outError = nullptr) const;

        /// Atomically writes the PKZIP archive to `outputPath` via a sibling `.tmp` file.
        [[nodiscard]] bool WriteZipFileAtomic(
            const std::filesystem::path& outputPath,
            std::size_t* outTotalZipBytes = nullptr,
            std::string* outError = nullptr) const;

    private:
        struct Entry {
            std::string path{};
            std::vector<std::uint8_t> payload{};
            std::uint32_t uncompressedSize{ 0 };
            std::uint32_t crc32{ 0 };
            std::uint16_t method{ 0 };  // 0 = STORE, 8 = DEFLATE
        };

        ZipDosDateTime timestamp_{};
        ZipDeflateCallback deflateFn_{ nullptr };
        std::vector<Entry> entries_{};
    };

}  // namespace MARAS::State
