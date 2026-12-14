#include "maras/domain/lineage/ChildIdentityRules.h"

#include <cmath>

namespace MARAS::Domain::Lineage {

    namespace {

        [[nodiscard]] constexpr char AsciiToLower(char c) noexcept {
            return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        }

        [[nodiscard]] bool ContainsAsciiCaseInsensitive(
            std::string_view haystack,
            std::string_view lowerNeedle) noexcept {
            if (lowerNeedle.empty() || haystack.size() < lowerNeedle.size()) {
                return false;
            }
            const std::size_t limit = haystack.size() - lowerNeedle.size();
            for (std::size_t i = 0; i <= limit; ++i) {
                bool match = true;
                for (std::size_t j = 0; j < lowerNeedle.size(); ++j) {
                    if (AsciiToLower(haystack[i + j]) != lowerNeedle[j]) {
                        match = false;
                        break;
                    }
                }
                if (match) {
                    return true;
                }
            }
            return false;
        }

        [[nodiscard]] constexpr bool IsAsciiAlpha(char c) noexcept {
            return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
        }

        [[nodiscard]] constexpr bool IsAsciiUpper(char c) noexcept {
            return c >= 'A' && c <= 'Z';
        }

        [[nodiscard]] constexpr bool IsAsciiLower(char c) noexcept {
            return c >= 'a' && c <= 'z';
        }

        [[nodiscard]] constexpr bool EqualsAsciiCaseInsensitive(
            std::string_view a,
            std::string_view b) noexcept {
            if (a.size() != b.size()) {
                return false;
            }
            for (std::size_t i = 0; i < a.size(); ++i) {
                if (AsciiToLower(a[i]) != AsciiToLower(b[i])) {
                    return false;
                }
            }
            return true;
        }

        [[nodiscard]] bool IsJuvenileRaceStature(float maleHeight, float femaleHeight) noexcept {
            if (!std::isfinite(maleHeight) || !std::isfinite(femaleHeight)) {
                return false;
            }
            return maleHeight > kMinValidRaceHeight && maleHeight <= kMaxJuvenileRaceHeight &&
                   femaleHeight > kMinValidRaceHeight && femaleHeight <= kMaxJuvenileRaceHeight;
        }

    }  // namespace

    bool IsCanonicalSkyrimChildRaceLocalId(std::uint32_t skyrimLocalId) noexcept {
        switch (skyrimLocalId) {
            case kImperialRaceChildSkyrimLocalId:
            case kRedguardRaceChildSkyrimLocalId:
            case kNordRaceChildSkyrimLocalId:
            case kBretonRaceChildSkyrimLocalId:
            case kBretonRaceChildVampireSkyrimLocalId:
                return true;
            default:
                return false;
        }
    }

    bool HasChildRaceEditorIdMarker(std::string_view editorId) noexcept {
        if (editorId.size() < 3u) {
            return false;
        }
        auto hasLeftBoundary = [&](std::size_t pos) noexcept {
            if (pos == 0u) {
                return true;
            }
            const char prev = editorId[pos - 1u];
            const char curr = editorId[pos];
            if (!IsAsciiAlpha(prev)) {
                return true;
            }
            if (IsAsciiUpper(curr) &&
                (IsAsciiLower(prev) ||
                 (pos + 1u < editorId.size() && IsAsciiLower(editorId[pos + 1u])))) {
                return true;
            }
            return pos >= 4u && EqualsAsciiCaseInsensitive(editorId.substr(pos - 4u, 4u), "race");
        };
        auto hasRightBoundary = [&](std::size_t end) noexcept {
            if (end >= editorId.size()) {
                return true;
            }
            const char next = editorId[end];
            const bool isCamelBoundary =
                IsAsciiUpper(next) &&
                ((end > 0u && IsAsciiLower(editorId[end - 1u])) ||
                 (end + 1u < editorId.size() && IsAsciiLower(editorId[end + 1u])));
            return !IsAsciiAlpha(next) ||
                   isCamelBoundary ||
                   (end + 4u <= editorId.size() &&
                    EqualsAsciiCaseInsensitive(editorId.substr(end, 4u), "race"));
        };
        for (std::size_t i = 0u; i < editorId.size(); ++i) {
            if (i + 5u <= editorId.size() &&
                EqualsAsciiCaseInsensitive(editorId.substr(i, 5u), "child")) {
                const std::size_t end = i + 5u;
                const bool rightOk =
                    hasRightBoundary(end) ||
                    (end + 1u <= editorId.size() &&
                     EqualsAsciiCaseInsensitive(editorId.substr(end, 1u), "s") &&
                     hasRightBoundary(end + 1u)) ||
                    (end + 3u <= editorId.size() &&
                     EqualsAsciiCaseInsensitive(editorId.substr(end, 3u), "ren") &&
                     hasRightBoundary(end + 3u));
                if (hasLeftBoundary(i) && rightOk) {
                    return true;
                }
            }
            if (i + 3u <= editorId.size() &&
                EqualsAsciiCaseInsensitive(editorId.substr(i, 3u), "kid")) {
                const std::size_t end = i + 3u;
                const bool rightOk =
                    hasRightBoundary(end) ||
                    (end + 1u <= editorId.size() &&
                     EqualsAsciiCaseInsensitive(editorId.substr(end, 1u), "s") &&
                     hasRightBoundary(end + 1u)) ||
                    (end + 3u <= editorId.size() &&
                     EqualsAsciiCaseInsensitive(editorId.substr(end, 3u), "mer") &&
                     hasRightBoundary(end + 3u));
                if (hasLeftBoundary(i) && rightOk) {
                    return true;
                }
            }
        }
        return false;
    }

    bool HasChildSkeletonPathMarker(std::string_view skeletonPath) noexcept {
        return ContainsAsciiCaseInsensitive(skeletonPath, "child");
    }

    bool IsEffectiveChildRaceRecord(const ChildRaceIdentityProbe& probe) noexcept {
        if (!probe.hasFaceGenHead ||
            !probe.hasFaceRelatedData ||
            !probe.hasHumanoidRigOrNpcKeyword ||
            probe.isNonHumanoidCreatureOrAnimal) {
            return false;
        }
        if (probe.hasChildFlag) {
            return true;
        }
        if (IsCanonicalSkyrimChildRaceLocalId(probe.ownSkyrimLocalId)) {
            return true;
        }
        if (probe.usesSharedAdultSkin || probe.hasAdultBodyOrHeadSignature) {
            return false;
        }
        if (!IsJuvenileRaceStature(probe.maleHeight, probe.femaleHeight)) {
            return false;
        }
        return probe.hasDefaultChildVoice ||
               probe.sharesCanonicalChildSkin ||
               probe.hasChildArmorParent ||
               probe.hasChildSkeleton ||
               HasChildRaceEditorIdMarker(probe.editorId);
    }

    bool IsEffectiveChildNpcRecord(const ChildNpcIdentityProbe& probe) noexcept {
        if (probe.isPlayer || !probe.isHumanoidRace) {
            return false;
        }
        if (probe.isEffectiveChildRace) {
            return true;
        }
        if (probe.hasChildVoice && !probe.hasAdultRaceSignature) {
            return true;
        }
        if (probe.isInAdoptableFaction) {
            return true;
        }
        return false;
    }

}  // namespace MARAS::Domain::Lineage
