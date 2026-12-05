#include "TestHarness.h"

#include "maras/foundation/LlmJsonRepair.h"

#include <string>
#include <string_view>

namespace MARAS::Tests {

    using namespace MARAS::Foundation;

    MARAS_TEST(LlmJsonRepair, SmartQuotesNormalizedWhilePreservingApostrophes) {
        // UTF-8 smart double quotes (\xE2\x80\x9C / \xE2\x80\x9D) and curly apostrophe (\xE2\x80\x99)
        const std::string raw =
            "{\xE2\x80\x9C" "actor\xE2\x80\x9D: \xE2\x80\x9C" "Farkas\xE2\x80\x9D, "
            "\xE2\x80\x9C" "content\xE2\x80\x9D: \xE2\x80\x9C" "Bjorn\xE2\x80\x99s stare\xE2\x80\x9D}";

        bool changed = false;
        const std::string norm = NormalizeJsonSmartQuotes(raw, &changed);
        MARAS_CHECK(changed);
        MARAS_CHECK_EQ(norm, std::string("{\"actor\": \"Farkas\", \"content\": \"Bjorn\xE2\x80\x99s stare\"}"));

        bool asciiChanged = true;
        const std::string ascii = NormalizeJsonSmartQuotes("{\"ok\": true}", &asciiChanged);
        MARAS_CHECK(!asciiChanged);
        MARAS_CHECK_EQ(ascii, std::string("{\"ok\": true}"));
    }

    MARAS_TEST(LlmJsonRepair, SalvagesValidObjectAfterGlitchedSmartQuotedLeadingProse) {
        // Mirrors real qwen3-235b output: missing opening brace/keys + unpaired smart quote + valid 2nd object + trailing "] }"
        const std::string glitched =
            "the\n\nweight\n\nof\n\nit\n\nall\n\n\xE2\x80\x9C,\n\n"
            "\xE2\x80\x9C" "location\xE2\x80\x9D: \xE2\x80\x9C" "The Bannered Mare\xE2\x80\x9D,\n\n"
            "\xE2\x80\x9C" "type\xE2\x80\x9D: \xE2\x80\x9C" "TRAUMA\xE2\x80\x9D\n\n},\n\n"
            "{\n\n"
            "\xE2\x80\x9C" "actor\xE2\x80\x9D: \xE2\x80\x9C" "Farkas\xE2\x80\x9D,\n\n"
            "\xE2\x80\x9C" "actorFormId\xE2\x80\x9D: \xE2\x80\x9C" "0x0001A693\xE2\x80\x9D,\n\n"
            "\xE2\x80\x9C" "content\xE2\x80\x9D: \xE2\x80\x9C" "I looked Bjorn in the eye.\xE2\x80\x9D,\n\n"
            "\xE2\x80\x9C" "type\xE2\x80\x9D: \xE2\x80\x9C" "EXPERIENCE\xE2\x80\x9D\n\n"
            "}\n\n]\n\n}";

        bool changed = false;
        const std::string normalized = NormalizeJsonSmartQuotes(glitched, &changed);
        MARAS_CHECK(changed);

        const auto objs = ExtractBalancedJsonObjects(normalized);
        MARAS_REQUIRE_EQ(objs.size(), std::size_t{ 1 });
        MARAS_CHECK(objs[0].find("\"actor\": \"Farkas\"") != std::string::npos);
        MARAS_CHECK(objs[0].find("\"actorFormId\": \"0x0001A693\"") != std::string::npos);
        MARAS_CHECK(objs[0].front() == '{' && objs[0].back() == '}');
    }

    MARAS_TEST(LlmJsonRepair, SanitizeAndRepairHandlesFencesTrailingCommasAndNewlines) {
        const std::string fenced =
            "\xEF\xBB\xBF" "Here you go:\n```json\n{\"content\": \"line1\nline2\", \"tags\": [\"a\",],}\n```";
        const std::string sanitized = SanitizeLlmJsonText(fenced);
        const std::string repaired = RepairJsonText(sanitized);
        MARAS_CHECK_EQ(repaired, std::string("{\"content\": \"line1\\nline2\", \"tags\": [\"a\"]}"));

        // Truncated object closes open string and container cleanly
        MARAS_CHECK_EQ(RepairJsonText("{\"memories\": [{\"actor\": \"Lydia"), std::string("{\"memories\": [{\"actor\": \"Lydia\"}]}"));
    }

    MARAS_TEST(LlmJsonRepair, CompactLogPreviewCollapsesWhitespaceAndRespectsUtf8Boundaries) {
        const std::string multiLine = "  the\n\n\nweight\r\n\tof\t\tit   all  ";
        MARAS_CHECK_EQ(FormatCompactLogPreview(multiLine, 80), std::string("the weight of it all"));

        // Ensure truncation right before a 3-byte UTF-8 em-dash (\xE2\x80\x94) never emits partial bytes
        const std::string utf8 = "plain\xE2\x80\x94we\xE2\x80\x99ve been together";
        const std::string preview = FormatCompactLogPreview(utf8, 7);
        MARAS_CHECK_EQ(preview, std::string("plain..."));
    }

}  // namespace MARAS::Tests
