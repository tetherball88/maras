#pragma once

#include "maras/engine/EngineLogging.h"
#include "maras/engine/SpatialWorldIndex.h"
#include "maras/foundation/LlmJsonRepair.h"
#include "maras/foundation/StringUtils.h"

#include <nlohmann/json.hpp>

#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>

namespace MARAS::JsonService {

// Navigate a JSON tree by a dot-separated path (e.g. "initiator" or "data.actors.0").
// Returns nullptr if any segment is missing or type mismatches.
inline const nlohmann::json* Traverse(const nlohmann::json& root, std::string_view path) {
    const nlohmann::json* cur = &root;
    if (path.empty()) return cur;
    std::string_view sv = path;
    while (!sv.empty() && cur) {
        auto dot = sv.find('.');
        auto key = (dot == std::string_view::npos) ? sv : sv.substr(0, dot);
        sv       = (dot == std::string_view::npos) ? std::string_view{} : sv.substr(dot + 1);
        if (cur->is_object()) {
            // Fast path: exact key match
            if (auto exactIt = cur->find(key); exactIt != cur->end()) {
                cur = &exactIt.value();
                continue;
            }
            // Fallback: zero-allocation case-insensitive key match
            const nlohmann::json* found = nullptr;
            for (auto it = cur->begin(); it != cur->end(); ++it) {
                if (Foundation::StringUtils::CaseInsensitiveEquals(it.key(), key)) {
                    found = &it.value();
                    break;
                }
            }
            cur = found;
        } else if (cur->is_array()) {
            std::size_t idx = 0;
            const char* begin = key.data();
            const char* end = begin + key.size();
            auto [ptr, ec] = std::from_chars(begin, end, idx, 10);
            cur = (!key.empty() && ec == std::errc{} && ptr == end && idx < cur->size()) ? &(*cur)[idx] : nullptr;
        } else {
            cur = nullptr;
        }
    }
    return cur;
}

inline const nlohmann::json* Traverse(const nlohmann::json& root, const char* path) {
    return Traverse(root, path ? std::string_view(path) : std::string_view{});
}

namespace detail {
    // Thread-local single-entry parse cache so sequential GetString/GetActor/GetInt calls
    // on the same JSON payload do not re-parse the JSON string on every field lookup.
    inline const nlohmann::json* GetParsedJson(const char* json) {
        if (!json || json[0] == '\0') return nullptr;
        std::string_view sv(json);

        struct CacheEntry {
            std::string raw;
            nlohmann::json parsed{nlohmann::json::value_t::discarded};
        };
        static thread_local CacheEntry s_cache;

        if (s_cache.raw != sv) {
            s_cache.raw.assign(sv);
            s_cache.parsed = nlohmann::json::parse(sv, nullptr, false);
        }
        return s_cache.parsed.is_discarded() ? nullptr : &s_cache.parsed;
    }

    inline RE::FormID ExtractFormID(const nlohmann::json& val) noexcept {
        if (val.is_number_unsigned()) {
            return static_cast<RE::FormID>(val.get<std::uint32_t>());
        }
        if (val.is_number_integer()) {
            return static_cast<RE::FormID>(static_cast<std::uint32_t>(val.get<std::int64_t>()));
        }
        if (val.is_string()) {
            const auto& s = val.get_ref<const std::string&>();
            std::string_view sv = Foundation::StringUtils::TrimView(s);
            if (sv.empty()) return 0;

            bool hasHexPrefix = (sv.size() >= 2 && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X'));
            if (hasHexPrefix) {
                sv.remove_prefix(2);
            }
            if (sv.empty()) return 0;

            RE::FormID formID = 0;
            const char* begin = sv.data();
            const char* end = begin + sv.size();
            auto [ptr, ec] = std::from_chars(begin, end, formID, 16);
            if (ec == std::errc{} && ptr == end) {
                return formID;
            }
            if (!hasHexPrefix) {
                auto [decPtr, decEc] = std::from_chars(begin, end, formID, 10);
                if (decEc == std::errc{} && decPtr == end) {
                    return formID;
                }
            }
        }
        return 0;
    }
}  // namespace detail

inline std::string GetString(const char* json, const char* path, const char* def = "") {
    const std::string fallback = def ? def : "";
    try {
        const auto* j = detail::GetParsedJson(json);
        if (!j) return fallback;
        const auto* val = Traverse(*j, path);
        if (!val || val->is_null()) return fallback;
        if (val->is_string()) return val->get<std::string>();
        return val->dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    } catch (...) {
        return fallback;
    }
}

inline RE::Actor* GetActor(const char* json, const char* path) {
    try {
        const auto* j = detail::GetParsedJson(json);
        if (!j) return nullptr;
        const auto* val = Traverse(*j, path);
        if (!val) return nullptr;

        RE::FormID formID = detail::ExtractFormID(*val);
        if (!HasPhysicalActor(formID)) return nullptr;
        return SpatialWorldIndex::GetSingleton().GetActorFromFormId(formID);
    } catch (...) {
        return nullptr;
    }
}

inline RE::TESForm* GetForm(const char* json, const char* path) {
    try {
        const auto* j = detail::GetParsedJson(json);
        if (!j) return nullptr;
        const auto* val = Traverse(*j, path);
        if (!val) return nullptr;

        RE::FormID formID = detail::ExtractFormID(*val);
        if (!HasPhysicalActor(formID)) return nullptr;
        return RE::TESForm::LookupByID(formID);
    } catch (...) {
        return nullptr;
    }
}

inline int32_t GetInt(const char* json, const char* path, int32_t def = 0) {
    try {
        const auto* j = detail::GetParsedJson(json);
        if (!j) return def;
        const auto* val = Traverse(*j, path);
        if (!val) return def;
        if (val->is_number()) return val->get<int32_t>();
        if (val->is_string()) {
            std::string_view sv = Foundation::StringUtils::TrimView(val->get_ref<const std::string&>());
            int32_t parsed = def;
            auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), parsed, 10);
            return (ec == std::errc{} && ptr == sv.data() + sv.size()) ? parsed : def;
        }
        return def;
    } catch (...) {
        return def;
    }
}

inline float GetFloat(const char* json, const char* path, float def = 0.0f) {
    try {
        const auto* j = detail::GetParsedJson(json);
        if (!j) return def;
        const auto* val = Traverse(*j, path);
        if (!val) return def;
        if (val->is_number()) return val->get<float>();
        if (val->is_string()) {
            std::string_view sv = Foundation::StringUtils::TrimView(val->get_ref<const std::string&>());
            float parsed = def;
            auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), parsed);
            return (ec == std::errc{} && ptr == sv.data() + sv.size()) ? parsed : def;
        }
        return def;
    } catch (...) {
        return def;
    }
}

inline bool GetBool(const char* json, const char* path, bool def = false) {
    try {
        const auto* j = detail::GetParsedJson(json);
        if (!j) return def;
        const auto* val = Traverse(*j, path);
        if (!val) return def;
        if (val->is_boolean()) return val->get<bool>();
        if (val->is_string()) {
            std::string_view sv = Foundation::StringUtils::TrimView(val->get_ref<const std::string&>());
            return Foundation::StringUtils::CaseInsensitiveEquals(sv, "true") ||
                   sv == "1" ||
                   Foundation::StringUtils::CaseInsensitiveEquals(sv, "yes");
        }
        if (val->is_number()) return val->get<int>() != 0;
        return def;
    } catch (...) {
        return def;
    }
}

inline int32_t GetArrayLength(const char* json, const char* path) {
    try {
        const auto* j = detail::GetParsedJson(json);
        if (!j) return -1;
        const auto* val = Traverse(*j, path);
        if (!val || !val->is_array()) return -1;
        return static_cast<int32_t>(val->size());
    } catch (...) {
        return -1;
    }
}

inline std::vector<RE::Actor*> GetActorArray(const char* json, const char* path) {
    std::vector<RE::Actor*> result;
    try {
        const auto* j = detail::GetParsedJson(json);
        if (!j) return result;

        const nlohmann::json* arr = Traverse(*j, path);
        if (!arr || !arr->is_array()) return result;

        for (const auto& item : *arr) {
            RE::FormID formID = detail::ExtractFormID(item);
            if (HasPhysicalActor(formID)) {
                auto* actor = SpatialWorldIndex::GetSingleton().GetActorFromFormId(formID);
                if (actor) result.push_back(actor);
            }
        }
    } catch (...) {}
    return result;
}

// Sanitize a raw LLM response string into a bare JSON string.
inline std::string SanitizeLLMJson(const char* raw) {
    if (!raw || raw[0] == '\0') return {};
    return Foundation::SanitizeLlmJsonText(raw);
}

// Repair malformed JSON produced by LLMs.
inline std::string RepairJsonString(const std::string& input) {
    return Foundation::RepairJsonText(input);
}

namespace detail {
    inline nlohmann::json TryParseJsonPipeline(std::string_view text) {
        if (text.empty()) return nlohmann::json(nlohmann::json::value_t::discarded);

        nlohmann::json resp = nlohmann::json::parse(text, nullptr, /*exceptions=*/false, /*ignore_comments=*/true);
        if (!resp.is_discarded()) {
            return resp;
        }

        std::string sanitized = Foundation::SanitizeLlmJsonText(text);
        if (!sanitized.empty()) {
            resp = nlohmann::json::parse(sanitized, nullptr, /*exceptions=*/false, /*ignore_comments=*/true);
            if (!resp.is_discarded()) {
                return resp;
            }

            std::string repaired = Foundation::RepairJsonText(sanitized);
            if (!repaired.empty()) {
                resp = nlohmann::json::parse(repaired, nullptr, /*exceptions=*/false, /*ignore_comments=*/true);
                if (!resp.is_discarded()) {
                    return resp;
                }
            }
        }

        std::string repairedRaw = Foundation::RepairJsonText(text);
        if (!repairedRaw.empty()) {
            std::string sanitizedRepaired = Foundation::SanitizeLlmJsonText(repairedRaw);
            if (!sanitizedRepaired.empty()) {
                resp = nlohmann::json::parse(sanitizedRepaired, nullptr, /*exceptions=*/false, /*ignore_comments=*/true);
                if (!resp.is_discarded()) {
                    return resp;
                }
            }
        }

        return nlohmann::json(nlohmann::json::value_t::discarded);
    }

    inline nlohmann::json TrySalvageBalancedObjects(std::string_view text) {
        constexpr std::size_t kMaxProbeAttempts = 64;
        nlohmann::json salvaged = nlohmann::json::array();

        std::size_t pos = 0;
        std::size_t attempts = 0;
        while (pos < text.size() && attempts < kMaxProbeAttempts) {
            const std::size_t openPos = text.find('{', pos);
            if (openPos == std::string_view::npos) {
                break;
            }
            ++attempts;

            const std::size_t closePos = Foundation::FindBalancedJsonObjectEnd(text, openPos);
            if (closePos == std::string_view::npos) {
                pos = openPos + 1;
                continue;
            }

            const std::string_view slice = text.substr(openPos, closePos - openPos + 1);
            nlohmann::json obj = nlohmann::json::parse(slice, nullptr, /*exceptions=*/false, /*ignore_comments=*/true);
            if (obj.is_discarded()) {
                const std::string repaired = Foundation::RepairJsonText(slice);
                if (!repaired.empty()) {
                    obj = nlohmann::json::parse(repaired, nullptr, /*exceptions=*/false, /*ignore_comments=*/true);
                }
            }

            if (!obj.is_discarded() && obj.is_object()) {
                salvaged.push_back(std::move(obj));
                pos = closePos + 1;
            } else {
                pos = openPos + 1;
            }
        }

        if (salvaged.empty()) {
            return nlohmann::json(nlohmann::json::value_t::discarded);
        }
        if (salvaged.size() == 1) {
            return std::move(salvaged[0]);
        }
        return salvaged;
    }
}  // namespace detail

// Parse raw LLM output into a nlohmann::json object with full sanitization, smart-quote
// normalization fallback, and balanced-object partial salvage.
inline nlohmann::json ParseLLMJson(const std::string& rawResponse) {
    if (rawResponse.empty()) return nlohmann::json(nlohmann::json::value_t::discarded);

    // 1. Try raw text first so valid JSON containing typographic quotes inside prose is untouched.
    if (nlohmann::json resp = detail::TryParseJsonPipeline(rawResponse); !resp.is_discarded()) {
        return resp;
    }

    // 2. If the model used UTF-8 curly/fullwidth double quotes as JSON delimiters, normalize and retry.
    bool smartQuotesNormalized = false;
    const std::string normalized = Foundation::NormalizeJsonSmartQuotes(rawResponse, &smartQuotesNormalized);
    if (smartQuotesNormalized) {
        if (nlohmann::json resp = detail::TryParseJsonPipeline(normalized); !resp.is_discarded()) {
            return resp;
        }
    }

    // 3. Salvage any complete balanced `{...}` object(s) surviving after a glitched/truncated prefix.
    const std::string_view salvageSource = smartQuotesNormalized ? std::string_view(normalized) : std::string_view(rawResponse);
    if (nlohmann::json salvaged = detail::TrySalvageBalancedObjects(salvageSource); !salvaged.is_discarded()) {
        return salvaged;
    }

    return nlohmann::json(nlohmann::json::value_t::discarded);
}

}  // namespace MARAS::JsonService
