#include "maras/foundation/LlmJsonRepair.h"

#include <algorithm>
#include <cstdint>

namespace MARAS::Foundation {

    namespace {

        [[nodiscard]] bool IsAsciiWhitespace(char c) noexcept {
            return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
        }

        [[nodiscard]] bool IsSmartDoubleQuoteAt(std::string_view s, std::size_t i) noexcept {
            if (i + 2 >= s.size()) {
                return false;
            }
            const auto b0 = static_cast<std::uint8_t>(s[i]);
            const auto b1 = static_cast<std::uint8_t>(s[i + 1]);
            const auto b2 = static_cast<std::uint8_t>(s[i + 2]);
            // U+201C (“), U+201D (”), U+201E („), U+201F (‟)
            if (b0 == 0xE2 && b1 == 0x80 && b2 >= 0x9C && b2 <= 0x9F) {
                return true;
            }
            // U+FF02 fullwidth quotation mark (＂)
            if (b0 == 0xEF && b1 == 0xBC && b2 == 0x82) {
                return true;
            }
            return false;
        }

        [[nodiscard]] std::size_t Utf8CharLength(std::uint8_t lead) noexcept {
            if ((lead & 0x80u) == 0x00u) return 1;
            if ((lead & 0xE0u) == 0xC0u) return 2;
            if ((lead & 0xF0u) == 0xE0u) return 3;
            if ((lead & 0xF8u) == 0xF0u) return 4;
            return 1;
        }

    }  // namespace

    std::string SanitizeLlmJsonText(std::string_view raw) {
        if (raw.empty()) {
            return {};
        }

        std::string_view s = raw;

        if (s.size() >= 3 &&
            static_cast<std::uint8_t>(s[0]) == 0xEF &&
            static_cast<std::uint8_t>(s[1]) == 0xBB &&
            static_cast<std::uint8_t>(s[2]) == 0xBF) {
            s.remove_prefix(3);
        }

        if (const auto fenceStart = s.find("```"); fenceStart != std::string_view::npos) {
            const auto contentStart = fenceStart + 3;
            const auto lineEnd = s.find('\n', contentStart);
            if (lineEnd != std::string_view::npos) {
                const auto fenceEnd = s.rfind("```");
                if (fenceEnd != std::string_view::npos && fenceEnd > lineEnd) {
                    const std::string_view fenced = s.substr(lineEnd + 1, fenceEnd - (lineEnd + 1));
                    if (fenced.find('{') != std::string_view::npos || fenced.find('[') != std::string_view::npos) {
                        s = fenced;
                    }
                }
            }
        }

        const auto firstBrace = s.find('{');
        auto firstBracket = s.find('[');

        if (firstBracket != std::string_view::npos &&
            firstBrace != std::string_view::npos &&
            firstBracket < firstBrace) {
            int depth = 0;
            bool inStr = false;
            bool esc = false;
            std::size_t matchingClose = std::string_view::npos;
            for (std::size_t i = firstBracket; i < s.size(); ++i) {
                const char c = s[i];
                if (esc) {
                    esc = false;
                    continue;
                }
                if (c == '\\' && inStr) {
                    esc = true;
                    continue;
                }
                if (c == '"') {
                    inStr = !inStr;
                    continue;
                }
                if (!inStr) {
                    if (c == '[') {
                        ++depth;
                    } else if (c == ']') {
                        if (--depth == 0) {
                            matchingClose = i;
                            break;
                        }
                    }
                }
            }
            if (matchingClose != std::string_view::npos && matchingClose < firstBrace) {
                firstBracket = std::string_view::npos;
            }
        }

        std::size_t first = std::string_view::npos;
        std::size_t last = std::string_view::npos;

        if (firstBrace != std::string_view::npos &&
            (firstBracket == std::string_view::npos || firstBrace < firstBracket)) {
            first = firstBrace;
            last = s.rfind('}');
        } else if (firstBracket != std::string_view::npos) {
            first = firstBracket;
            last = s.rfind(']');
        }

        if (first == std::string_view::npos) {
            return {};
        }

        if (last == std::string_view::npos || last < first) {
            return std::string(s.substr(first));
        }

        return std::string(s.substr(first, last - first + 1));
    }

    std::string NormalizeJsonSmartQuotes(std::string_view input, bool* outChanged) {
        if (outChanged) {
            *outChanged = false;
        }
        if (input.empty()) {
            return {};
        }

        std::string out;
        out.reserve(input.size());
        bool changed = false;

        for (std::size_t i = 0; i < input.size();) {
            if (IsSmartDoubleQuoteAt(input, i)) {
                out.push_back('"');
                changed = true;
                i += 3;
            } else {
                out.push_back(input[i]);
                ++i;
            }
        }

        if (outChanged) {
            *outChanged = changed;
        }
        return out;
    }

    std::string RepairJsonText(std::string_view input) {
        if (input.empty()) {
            return {};
        }

        std::string noTrailingCommas;
        noTrailingCommas.reserve(input.size());
        bool inString = false;
        bool escaped = false;

        for (std::size_t i = 0; i < input.size(); ++i) {
            const char c = input[i];
            if (escaped) {
                escaped = false;
                noTrailingCommas.push_back(c);
                continue;
            }
            if (c == '\\' && inString) {
                escaped = true;
                noTrailingCommas.push_back(c);
                continue;
            }
            if (c == '"') {
                inString = !inString;
                noTrailingCommas.push_back(c);
                continue;
            }

            if (!inString && c == ',') {
                std::size_t nextIdx = i + 1;
                while (nextIdx < input.size() && IsAsciiWhitespace(input[nextIdx])) {
                    ++nextIdx;
                }
                if (nextIdx < input.size() && (input[nextIdx] == '}' || input[nextIdx] == ']')) {
                    continue;
                }
            }
            noTrailingCommas.push_back(c);
        }

        std::string s;
        s.reserve(noTrailingCommas.size() + 16);
        inString = false;
        escaped = false;
        for (const char c : noTrailingCommas) {
            if (escaped) {
                escaped = false;
                s.push_back(c);
                continue;
            }
            if (c == '\\' && inString) {
                escaped = true;
                s.push_back(c);
                continue;
            }
            if (c == '"') {
                inString = !inString;
                s.push_back(c);
                continue;
            }
            if (inString) {
                if (c == '\n') {
                    s += "\\n";
                    continue;
                }
                if (c == '\r') {
                    s += "\\r";
                    continue;
                }
                if (c == '\t') {
                    s += "\\t";
                    continue;
                }
                if (static_cast<std::uint8_t>(c) < 0x20u) {
                    s.push_back(' ');
                    continue;
                }
            }
            s.push_back(c);
        }

        std::vector<char> stack;
        inString = false;
        escaped = false;
        for (const char c : s) {
            if (escaped) {
                escaped = false;
                continue;
            }
            if (c == '\\' && inString) {
                escaped = true;
                continue;
            }
            if (c == '"') {
                inString = !inString;
                continue;
            }
            if (!inString) {
                if (c == '{' || c == '[') {
                    stack.push_back(c);
                } else if (c == '}' && !stack.empty() && stack.back() == '{') {
                    stack.pop_back();
                } else if (c == ']' && !stack.empty() && stack.back() == '[') {
                    stack.pop_back();
                }
            }
        }

        if (inString) {
            if (escaped) {
                s.push_back('\\');
            }
            s.push_back('"');
        }
        while (!stack.empty()) {
            const char open = stack.back();
            stack.pop_back();
            if (open == '{') {
                s.push_back('}');
            } else if (open == '[') {
                s.push_back(']');
            }
        }

        return s;
    }

    std::size_t FindBalancedJsonObjectEnd(
        std::string_view input,
        std::size_t openBracePos) noexcept {
        if (openBracePos >= input.size() || input[openBracePos] != '{') {
            return std::string_view::npos;
        }

        int depth = 0;
        bool inString = false;
        bool escaped = false;
        for (std::size_t i = openBracePos; i < input.size(); ++i) {
            const char c = input[i];
            if (escaped) {
                escaped = false;
                continue;
            }
            if (c == '\\' && inString) {
                escaped = true;
                continue;
            }
            if (c == '"') {
                inString = !inString;
                continue;
            }
            if (!inString) {
                if (c == '{') {
                    ++depth;
                } else if (c == '}') {
                    if (--depth == 0) {
                        return i;
                    }
                }
            }
        }

        return std::string_view::npos;
    }

    std::vector<std::string> ExtractBalancedJsonObjects(
        std::string_view input,
        std::size_t maxObjects) {
        std::vector<std::string> results;
        if (input.empty() || maxObjects == 0) {
            return results;
        }

        std::size_t pos = 0;
        while (pos < input.size() && results.size() < maxObjects) {
            const std::size_t openPos = input.find('{', pos);
            if (openPos == std::string_view::npos) {
                break;
            }
            const std::size_t closePos = FindBalancedJsonObjectEnd(input, openPos);
            if (closePos == std::string_view::npos) {
                pos = openPos + 1;
                continue;
            }
            results.emplace_back(input.substr(openPos, closePos - openPos + 1));
            pos = closePos + 1;
        }

        return results;
    }

    std::string FormatCompactLogPreview(std::string_view raw, std::size_t maxBytes) {
        if (raw.empty() || maxBytes == 0) {
            return {};
        }

        std::string out;
        out.reserve((std::min)(raw.size(), maxBytes + 8));

        bool pendingSpace = false;
        bool truncated = false;
        for (std::size_t i = 0; i < raw.size();) {
            if (IsAsciiWhitespace(raw[i])) {
                if (!out.empty()) {
                    pendingSpace = true;
                }
                ++i;
                continue;
            }

            const std::size_t charLen = (std::min)(
                Utf8CharLength(static_cast<std::uint8_t>(raw[i])),
                raw.size() - i);

            const std::size_t needed = (pendingSpace ? 1u : 0u) + charLen;
            if (out.size() + needed > maxBytes) {
                truncated = true;
                break;
            }

            if (pendingSpace) {
                out.push_back(' ');
                pendingSpace = false;
            }
            out.append(raw.data() + i, charLen);
            i += charLen;
        }

        if (truncated) {
            while (!out.empty() && out.back() == ' ') {
                out.pop_back();
            }
            out += "...";
        }

        return out;
    }

}  // namespace MARAS::Foundation
