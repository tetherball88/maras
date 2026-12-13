#pragma once

#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/IRng.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldState.h"

#include <cstdint>
#include <string>
#include <vector>

namespace MARAS::Domain::Lineage {

    using Foundation::ActorId;
    using Foundation::ActorSex;
    using Foundation::ChildId;
    using Foundation::ChildStage;

    struct NativeChildAgingTransition {
        ChildId childId{};
        std::string childName{};
        ChildStage fromStage{ ChildStage::Unborn };
        ChildStage toStage{ ChildStage::Infant };
        ActorId bioMother{};
        ActorId bioFather{};
        ActorId presumedFather{};
        bool hasActivePaternitySecret{ false };
        bool evaluateAtBirth{ false };
        std::vector<ActorId> dirtyActors{};

        bool operator==(const NativeChildAgingTransition&) const = default;
    };

    /**
     * Advances MARAS-native auto-aging children (`isNativeAutoAging == true`) along
     * `Unborn -> Infant` (after `nativePregnancyDays`) and `Infant -> Child` (after
     * `nativeInfancyDays`). Leaves FMR/Beeing Female children (`isNativeAutoAging == false`)
     * untouched.
     */
    [[nodiscard]] std::vector<NativeChildAgingTransition> EvaluateNativeChildAutoAging(
        State::WorldState& ws,
        float currentGameDay,
        const State::IActorMetadataProvider& meta,
        Foundation::IRng& rng);

    enum class ManualChildValidationError : std::uint8_t {
        None = 0,
        InvalidParents = 1,
        SameActor = 2,
        ParentDeceased = 3,
        ParentIsChild = 4,
        SameSexBiological = 5,
        UnknownSex = 6
    };

    struct ManualChildCreationValidation {
        bool valid{ false };
        ManualChildValidationError error{ ManualChildValidationError::None };
        ActorId bioMother{};
        ActorId bioFather{};
        ActorId presumedFather{};
        bool motherHasOtherMainPartner{ false };
        bool isAffairConception{ false };

        bool operator==(const ManualChildCreationValidation&) const = default;
    };

    /**
     * Pure validation and biological-parent resolution for manual child creation
     * from the Dashboard UI (resolving female -> bioMother, male -> bioFather,
     * and detecting presumedFather / affair context if mother has another committed
     * main partner).
     */
    [[nodiscard]] ManualChildCreationValidation ValidateManualChildCreation(
        const State::WorldStateSnapshot& snap,
        ActorId parentA,
        ActorId parentB,
        const State::IActorMetadataProvider& meta);

}  // namespace MARAS::Domain::Lineage
