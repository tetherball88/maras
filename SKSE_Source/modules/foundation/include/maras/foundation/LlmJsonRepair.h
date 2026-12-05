#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace MARAS::Foundation {

    /// Strips UTF-8 BOM, markdown code fences, and leading/trailing non-JSON chatter,
    /// returning the outermost `{...}` or `[...]` slice (or empty if none found).
    [[nodiscard]] std::string SanitizeLlmJsonText(std::string_view raw);

    /// Replaces UTF-8 typographic / fullwidth double quotes (`“`, `”`, `„`, `‟`, `＂`)
    /// with ASCII `"`, leaving single apostrophes (`’`, `‘`) and other UTF-8 prose intact.
    [[nodiscard]] std::string NormalizeJsonSmartQuotes(
        std::string_view input,
        bool* outChanged = nullptr);

    /// Repairs common LLM JSON defects: trailing commas before `}`/`]`, raw control characters
    /// (`\n`, `\r`, `\t`, `< 0x20`) inside string literals, and truncated unclosed strings/containers.
    [[nodiscard]] std::string RepairJsonText(std::string_view input);

    /// Given `input[openBracePos] == '{'`, returns the index of its matching `}` while
    /// respecting JSON string literals and escapes, or `npos` if unbalanced.
    [[nodiscard]] std::size_t FindBalancedJsonObjectEnd(
        std::string_view input,
        std::size_t openBracePos) noexcept;

    /// Extracts all top-level balanced `{...}` object slices from `input`, starting fresh at
    /// each `{` so unbalanced quotes in corrupted leading prose do not hide later valid objects.
    [[nodiscard]] std::vector<std::string> ExtractBalancedJsonObjects(
        std::string_view input,
        std::size_t maxObjects = 32);

    /// Collapses runs of whitespace/newlines into single spaces and truncates cleanly on a
    /// UTF-8 code-point boundary so malformed LLM dumps log as one readable line.
    [[nodiscard]] std::string FormatCompactLogPreview(
        std::string_view raw,
        std::size_t maxBytes = 240);

}  // namespace MARAS::Foundation
