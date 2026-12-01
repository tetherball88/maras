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
        return ContainsAsciiCaseInsensitive(editorId, "child") ||
               ContainsAsciiCaseInsensitive(editorId, "kidmer");
    }

    bool HasChildSkeletonPathMarker(std::string_view skeletonPath) noexcept {
        return ContainsAsciiCaseInsensitive(skeletonPath, "child");
    }

    bool IsEffectiveChildRaceRecord(const ChildRaceIdentityProbe& probe) noexcept {
        if (probe.hasChildFlag) {
            return true;
        }
        if (IsCanonicalSkyrimChildRaceLocalId(probe.ownSkyrimLocalId)) {
            return true;
        }
        if (probe.hasDefaultChildVoice ||
            probe.sharesCanonicalChildSkin ||
            probe.hasChildArmorParent ||
            probe.hasChildSkeleton) {
            return true;
        }
        if (HasChildRaceEditorIdMarker(probe.editorId) &&
            IsJuvenileRaceStature(probe.maleHeight, probe.femaleHeight)) {
            return true;
        }
        return false;
    }

    bool IsEffectiveChildNpcRecord(const ChildNpcIdentityProbe& probe) noexcept {
        if (probe.isPlayer) {
            return false;
        }
        if (probe.isEffectiveChildRace) {
            return true;
        }
        if (probe.hasChildVoice) {
            return true;
        }
        if (probe.hasChildClass && probe.isInAdoptableFaction) {
            return true;
        }
        return false;
    }

}  // namespace MARAS::Domain::Lineage
