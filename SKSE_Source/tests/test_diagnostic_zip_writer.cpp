#include "TestHarness.h"

#include "maras/state/DiagnosticZipWriter.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace MARAS::Tests {

    namespace {

        [[nodiscard]] std::uint16_t ReadU16Le(const std::vector<std::uint8_t>& buf, std::size_t off) noexcept {
            return static_cast<std::uint16_t>(buf[off]) |
                   (static_cast<std::uint16_t>(buf[off + 1u]) << 8u);
        }

        [[nodiscard]] std::uint32_t ReadU32Le(const std::vector<std::uint8_t>& buf, std::size_t off) noexcept {
            return static_cast<std::uint32_t>(buf[off]) |
                   (static_cast<std::uint32_t>(buf[off + 1u]) << 8u) |
                   (static_cast<std::uint32_t>(buf[off + 2u]) << 16u) |
                   (static_cast<std::uint32_t>(buf[off + 3u]) << 24u);
        }

        bool FakeShrinkDeflate(std::span<const std::uint8_t> src, std::vector<std::uint8_t>& out) {
            if (src.size() <= 4u) {
                // Simulate incompressible payload (larger than input) to verify STORE fallback
                out.assign(src.size() + 2u, 0xAAu);
                return true;
            }
            out.assign(src.begin(), src.begin() + 4);
            return true;
        }

    }  // namespace

    MARAS_TEST(DiagnosticZipWriter, Crc32PathNormalizationTailAlignmentAndPkzipFraming) {
        using namespace MARAS::State;

        // Standard IEEE 802.3 CRC-32 check vector
        constexpr std::string_view kVec = "123456789";
        const auto vecSpan = std::span<const std::uint8_t>{
            reinterpret_cast<const std::uint8_t*>(kVec.data()), kVec.size()
        };
        MARAS_CHECK_EQ(ComputeCrc32({}), 0u);
        MARAS_CHECK_EQ(ComputeCrc32(vecSpan), 0xCBF43926u);

        // Path normalization & traversal stripping
        MARAS_CHECK_EQ(NormalizeZipPath("\\logs\\\\MARAS.log"), std::string{ "logs/MARAS.log" });
        MARAS_CHECK_EQ(NormalizeZipPath("a/./b/../c\\file.txt"), std::string{ "a/c/file.txt" });
        MARAS_CHECK_EQ(NormalizeZipPath("../../etc/passwd"), std::string{ "etc/passwd" });
        MARAS_CHECK_EQ(NormalizeZipPath("///.."), std::string{});

        // Byte formatting & DOS timestamp encoding
        MARAS_CHECK_EQ(FormatByteSize(512u), std::string{ "512 B" });
        MARAS_CHECK_EQ(FormatByteSize(2048u), std::string{ "2.0 KB" });
        const auto ts = EncodeDosDateTime(2026, 12, 2, 16, 30, 10);
        MARAS_CHECK(ts.dosDate != 0u && ts.dosTime != 0u);

        // Tail truncation aligns cleanly past partial first line and adds banner
        constexpr std::string_view kRawTail = "partial_fragment\n[16:00:00] [info] Kept line\n";
        const auto aligned = AlignTruncatedLogTail(
            std::span<const std::uint8_t>{
                reinterpret_cast<const std::uint8_t*>(kRawTail.data()), kRawTail.size()
            },
            1024u * 1024u * 20u);
        const std::string alignedStr(reinterpret_cast<const char*>(aligned.data()), aligned.size());
        MARAS_CHECK(alignedStr.find("[MARAS Debug] Log truncated") != std::string::npos);
        MARAS_CHECK(alignedStr.find("partial_fragment") == std::string::npos);
        MARAS_CHECK(alignedStr.find("[16:00:00] [info] Kept line") != std::string::npos);

        // PKZIP framing: STORE fallback (small payload) + DEFLATE callback (compressible payload)
        DiagnosticZipArchive zip;
        zip.SetTimestamp(ts);
        zip.SetDeflateCallback(&FakeShrinkDeflate);

        MARAS_CHECK(!zip.AddTextFile("///..", "bad"));

        ZipAddedEntryInfo smallInfo{};
        MARAS_REQUIRE(zip.AddTextFile("\\tiny.txt", "abc", &smallInfo));
        MARAS_CHECK_EQ(smallInfo.normalizedPath, std::string{ "tiny.txt" });
        MARAS_CHECK_EQ(smallInfo.method, std::uint16_t{ 0u });
        MARAS_CHECK_EQ(smallInfo.uncompressedSize, 3u);
        MARAS_CHECK_EQ(smallInfo.compressedSize, 3u);

        ZipAddedEntryInfo compInfo{};
        MARAS_REQUIRE(zip.AddTextFile("logs\\MARAS.log", "0123456789ABCDEF", &compInfo));
        MARAS_CHECK_EQ(compInfo.normalizedPath, std::string{ "logs/MARAS.log" });
        MARAS_CHECK_EQ(compInfo.method, std::uint16_t{ 8u });
        MARAS_CHECK_EQ(compInfo.uncompressedSize, 16u);
        MARAS_CHECK_EQ(compInfo.compressedSize, 4u);
        MARAS_CHECK_EQ(zip.FileCount(), std::size_t{ 2u });

        std::vector<std::uint8_t> zipBytes;
        std::string err;
        MARAS_REQUIRE(zip.BuildZipBytes(zipBytes, &err));
        MARAS_REQUIRE(zipBytes.size() > 64u);

        // Verify LFH0 signature + UTF-8 flag + method 0
        MARAS_CHECK_EQ(ReadU32Le(zipBytes, 0u), 0x04034B50u);
        MARAS_CHECK_EQ(ReadU16Le(zipBytes, 6u), std::uint16_t{ 0x0800u });
        MARAS_CHECK_EQ(ReadU16Le(zipBytes, 8u), std::uint16_t{ 0u });

        // Verify EOCD at end of archive
        const std::size_t eocdOff = zipBytes.size() - 22u;
        MARAS_CHECK_EQ(ReadU32Le(zipBytes, eocdOff), 0x06054B50u);
        MARAS_CHECK_EQ(ReadU16Le(zipBytes, eocdOff + 8u), std::uint16_t{ 2u });
        MARAS_CHECK_EQ(ReadU16Le(zipBytes, eocdOff + 10u), std::uint16_t{ 2u });
        const std::uint32_t cdOffset = ReadU32Le(zipBytes, eocdOff + 16u);
        MARAS_REQUIRE(cdOffset < eocdOff);
        MARAS_CHECK_EQ(ReadU32Le(zipBytes, cdOffset), 0x02014B50u);

        // Atomic file write round-trip
        const std::filesystem::path tmpZip =
            std::filesystem::temp_directory_path() / "maras_test_diag_bundle.zip";
        std::error_code ec;
        std::filesystem::remove(tmpZip, ec);

        std::size_t writtenBytes = 0;
        MARAS_REQUIRE(zip.WriteZipFileAtomic(tmpZip, &writtenBytes, &err));
        MARAS_CHECK_EQ(writtenBytes, zipBytes.size());

        std::ifstream in(tmpZip, std::ios::binary | std::ios::ate);
        MARAS_REQUIRE(in.is_open());
        MARAS_CHECK_EQ(static_cast<std::size_t>(in.tellg()), zipBytes.size());
        in.close();
        std::filesystem::remove(tmpZip, ec);
    }

}  // namespace MARAS::Tests
