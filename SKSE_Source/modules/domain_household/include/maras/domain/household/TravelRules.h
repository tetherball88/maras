#pragma once

#include "maras/foundation/IRng.h"
#include "maras/foundation/StrongIds.h"
#include "maras/projection/PerspectiveView.h"
#include "maras/state/WorldState.h"
#include "maras/state/WorldTables.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace MARAS::Domain::Household {

    using Foundation::ActorId;
    using Foundation::CellId;
    using Foundation::ChildId;
    using Foundation::LocationId;
    using Foundation::RefId;

    inline constexpr float kMinTravelStayDays = 2.0f;
    inline constexpr float kMaxTravelStayDays = 4.0f;
    inline constexpr float kMaxTravelTimeoutDays = 10.0f;
    inline constexpr int kFamilyVisitChancePercent = 30;

    struct TravelDestinationCandidate {
        RefId targetMarkerId{};
        LocationId targetLocationId{};
        CellId targetCellId{};
        std::string destinationName{};
        bool isFamilyVisit{ false };
    };

    struct InnDestinationCellCandidate {
        RefId markerId{};
        LocationId locationId{};
        CellId cellId{};
        std::string destinationName{};
        bool isInteriorCell{ false };
        bool hasLocTypeInn{ false };
        bool isPlayerHouseOrHomestead{ false };
        bool isDungeon{ false };
        bool isOffLimitsOrWarnToLeave{ false };
        bool isPublicArea{ false };
        bool isHoldingOrDevCell{ false };
        bool hasCenterMarker{ false };
        bool isFallbackMarkerXMarker{ false };
        std::string lowerLocationName{};
        std::string lowerCellName{};
        std::string lowerLocationEdid{};
        std::string lowerCellEdid{};
    };

    /// Returns true if a lowercase cell/location name or EditorID denotes a bath, shower,
    /// cellar, private room, or other non-tavern utility sub-room unsuitable as an inn travel target.
    [[nodiscard]] bool IsNonPublicUtilityInnRoom(std::string_view lowerText) noexcept;

    /// Pure eligibility gate for an interior cell candidate tagged with `LocTypeInn`.
    [[nodiscard]] bool IsValidInnTravelCandidate(const InnDestinationCellCandidate& c) noexcept;

    /// Filters and deduplicates raw `LocTypeInn` interior cell candidates by `locationId`,
    /// preferring official `LocationCenterMarker` > `isPublicArea` > `XMarker` fallback > lowest `cellId`.
    [[nodiscard]] std::vector<TravelDestinationCandidate> SelectBestInnTravelDestinations(
        std::span<const InnDestinationCellCandidate> rawCandidates);

    /// Returns true if an existing travel record still points to a valid destination
    /// (family visits stay valid; inn visits must match a marker in `validInnDestinations` when non-empty).
    [[nodiscard]] bool IsTravelDestinationStillValid(
        const State::AdultChildTravelRecord& record,
        std::span<const TravelDestinationCandidate> validInnDestinations) noexcept;

    struct TravelTickOutcome {
        std::vector<ChildId> arrivedChildren{};
        std::vector<ChildId> childrenNeedingRotation{};
        std::vector<ChildId> unregisteredInvalidAdults{};
        std::vector<ChildId> unassignedEligibleAdults{};
    };

    [[nodiscard]] bool IsTravelEligibleAdultChild(
        const State::WorldState& ws,
        ChildId childId) noexcept;

    [[nodiscard]] bool IsTravelEligibleAdultChild(
        const State::WorldStateSnapshot& snap,
        ChildId childId) noexcept;

    [[nodiscard]] std::vector<TravelDestinationCandidate> BuildFamilyVisitCandidates(
        const Projection::PerspectiveView& view,
        ChildId childId);

    [[nodiscard]] std::optional<TravelDestinationCandidate> SelectNextTravelDestination(
        const std::vector<TravelDestinationCandidate>& familyDestinations,
        const std::vector<TravelDestinationCandidate>& innDestinations,
        RefId previousMarkerId,
        Foundation::IRng& rng);

    [[nodiscard]] State::AdultChildTravelRecord CreateTravelRecord(
        const TravelDestinationCandidate& dest,
        float currentGameDay,
        bool alreadyAtDestination,
        Foundation::IRng& rng);

    TravelTickOutcome EvaluateTravelTick(
        State::WorldState& ws,
        float currentGameDay,
        const State::SpatialActorSnapshot& spatial);

}  // namespace MARAS::Domain::Household
