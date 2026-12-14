#include "maras/domain/lineage/ChildIdentityRules.h"

#include <cmath>

namespace MARAS::Domain::Lineage {

    namespace {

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

    bool IsCanonicalSkyrimAdultRaceLocalId(std::uint32_t skyrimLocalId) noexcept {
        return (skyrimLocalId >= 0x013740u && skyrimLocalId <= 0x013749u) ||
               skyrimLocalId == kElderAdultRaceSkyrimLocalId;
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
        if (IsCanonicalSkyrimAdultRaceLocalId(probe.ownSkyrimLocalId)) {
            return false;
        }
        return (probe.hasDefaultChildVoice || probe.hasChargenPresetChildVoice) &&
               IsJuvenileRaceStature(probe.maleHeight, probe.femaleHeight);
    }

    bool IsEffectiveChildNpcRecord(const ChildNpcIdentityProbe& probe) noexcept {
        if (probe.isPlayer || !probe.isHumanoidRace) {
            return false;
        }
        if (probe.isEffectiveChildRace || probe.isInAdoptableFaction) {
            return true;
        }
        return (probe.hasChildClass || probe.hasChildVoice) && !probe.isCanonicalAdultRace;
    }

}  // namespace MARAS::Domain::Lineage
