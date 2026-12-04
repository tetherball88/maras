#include "maras/domain/household/TravelRules.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <string>
#include <unordered_map>

namespace MARAS::Domain::Household {

    namespace {

        [[nodiscard]] bool IsTravelEligibleAdultChildTables(
            ChildId childId,
            const State::LineageTable& lineage,
            const State::HouseholdTable& household,
            const State::DeceasedTable* deceased,
            const State::RelationshipEdgeTable* relationships) noexcept {
            if (childId.IsNull() || childId.IsSynthetic()) {
                return false;
            }
            const auto* rec = lineage.FindChild(childId);
            if (!rec || rec->stage != Foundation::ChildStage::Adult) {
                return false;
            }
            const ActorId actorId{ childId.raw() };
            if (deceased && deceased->IsDeceased(actorId)) {
                return false;
            }
            if (!household.GetTenantHouse(childId.raw()).IsNull()) {
                return false;
            }
            if (relationships &&
                relationships->GetStatus(actorId, ActorId::Player()) ==
                    Foundation::RelationshipStatus::Married) {
                return false;
            }
            return true;
        }

        [[nodiscard]] bool IsAsciiAlphaNum(char ch) noexcept {
            const auto u = static_cast<unsigned char>(ch);
            return std::isalnum(u) != 0;
        }

        [[nodiscard]] bool ContainsWordToken(std::string_view text, std::string_view word) noexcept {
            if (text.empty() || word.empty() || text.size() < word.size()) {
                return false;
            }
            std::size_t pos = 0;
            while ((pos = text.find(word, pos)) != std::string_view::npos) {
                const bool leftBoundary = (pos == 0) || !IsAsciiAlphaNum(text[pos - 1]);
                const std::size_t endPos = pos + word.size();
                const bool rightBoundary = (endPos == text.size()) || !IsAsciiAlphaNum(text[endPos]);
                if (leftBoundary && rightBoundary) {
                    return true;
                }
                ++pos;
            }
            return false;
        }

        [[nodiscard]] bool IsBetterInnCellCandidate(
            const InnDestinationCellCandidate& candidate,
            const InnDestinationCellCandidate& currentBest) noexcept {
            if (candidate.hasCenterMarker != currentBest.hasCenterMarker) {
                return candidate.hasCenterMarker;
            }
            if (candidate.isPublicArea != currentBest.isPublicArea) {
                return candidate.isPublicArea;
            }
            if (candidate.isFallbackMarkerXMarker != currentBest.isFallbackMarkerXMarker) {
                return candidate.isFallbackMarkerXMarker;
            }
            return candidate.cellId.raw() < currentBest.cellId.raw();
        }

    }  // namespace

    bool IsNonPublicUtilityInnRoom(std::string_view lowerText) noexcept {
        if (lowerText.empty()) {
            return false;
        }

        static constexpr std::array<std::string_view, 33> kSubstrings = {
            "shower", "bathroom", "washroom", "restroom", "bathhouse", "bathing",
            "latrine", "privy", "sauna", "hot tub", "hottub",
            "basement", "cellar", "storage", "closet", "pantry",
            "sewer", "prison", "dungeon", "bedchamber", "bedroom", "quarters",
            "secret room", "back room", "private room", "guest room",
            "secretroom", "backroom", "privateroom", "guestroom", "showerroom",
            "holdingcell", "cleanupcell"
        };
        for (const std::string_view needle : kSubstrings) {
            if (lowerText.find(needle) != std::string_view::npos) {
                return true;
            }
        }

        static constexpr std::array<std::string_view, 7> kWordTokens = {
            "bath", "baths", "attic", "crypt", "vault", "jail", "tub"
        };
        for (const std::string_view token : kWordTokens) {
            if (ContainsWordToken(lowerText, token)) {
                return true;
            }
        }
        return false;
    }

    bool IsValidInnTravelCandidate(const InnDestinationCellCandidate& c) noexcept {
        if (c.markerId.IsNull() || c.locationId.IsNull() || c.cellId.IsNull()) {
            return false;
        }
        if (!c.isInteriorCell || !c.hasLocTypeInn) {
            return false;
        }
        if (c.isPlayerHouseOrHomestead || c.isDungeon || c.isOffLimitsOrWarnToLeave || c.isHoldingOrDevCell) {
            return false;
        }
        if (!c.isPublicArea && !c.hasCenterMarker) {
            return false;
        }
        if (IsNonPublicUtilityInnRoom(c.lowerLocationName) ||
            IsNonPublicUtilityInnRoom(c.lowerCellName) ||
            IsNonPublicUtilityInnRoom(c.lowerLocationEdid) ||
            IsNonPublicUtilityInnRoom(c.lowerCellEdid)) {
            return false;
        }
        return true;
    }

    std::vector<TravelDestinationCandidate> SelectBestInnTravelDestinations(
        std::span<const InnDestinationCellCandidate> rawCandidates) {
        std::vector<const InnDestinationCellCandidate*> winners;
        winners.reserve(rawCandidates.size());

        std::unordered_map<std::uint32_t, std::size_t> locToSlot;
        locToSlot.reserve(rawCandidates.size());

        for (const auto& cand : rawCandidates) {
            if (!IsValidInnTravelCandidate(cand)) {
                continue;
            }
            const std::uint32_t locRaw = cand.locationId.raw();
            const auto [it, inserted] = locToSlot.emplace(locRaw, winners.size());
            if (inserted) {
                winners.push_back(&cand);
            } else {
                const std::size_t slot = it->second;
                if (IsBetterInnCellCandidate(cand, *winners[slot])) {
                    winners[slot] = &cand;
                }
            }
        }

        std::vector<TravelDestinationCandidate> result;
        result.reserve(winners.size());
        for (const auto* w : winners) {
            result.push_back(TravelDestinationCandidate{
                .targetMarkerId = w->markerId,
                .targetLocationId = w->locationId,
                .targetCellId = w->cellId,
                .destinationName = w->destinationName.empty() ? std::string("Local Inn") : w->destinationName,
                .isFamilyVisit = false
            });
        }
        return result;
    }

    bool IsTravelDestinationStillValid(
        const State::AdultChildTravelRecord& record,
        std::span<const TravelDestinationCandidate> validInnDestinations) noexcept {
        if (record.targetMarkerId.IsNull()) {
            return false;
        }
        if (record.isFamilyVisit) {
            return true;
        }
        if (validInnDestinations.empty()) {
            return true;
        }
        for (const auto& inn : validInnDestinations) {
            if (inn.targetMarkerId == record.targetMarkerId) {
                return true;
            }
        }
        return false;
    }

    bool IsTravelEligibleAdultChild(
        const State::WorldState& ws,
        ChildId childId) noexcept {
        return IsTravelEligibleAdultChildTables(
            childId,
            ws.lineage.Read(),
            ws.household.Read(),
            &ws.deceased.Read(),
            &ws.relationships.Read());
    }

    bool IsTravelEligibleAdultChild(
        const State::WorldStateSnapshot& snap,
        ChildId childId) noexcept {
        if (!snap.lineage || !snap.household) {
            return false;
        }
        return IsTravelEligibleAdultChildTables(
            childId,
            *snap.lineage,
            *snap.household,
            snap.deceased.get(),
            snap.relationships.get());
    }

    std::vector<TravelDestinationCandidate> BuildFamilyVisitCandidates(
        const Projection::PerspectiveView& view,
        ChildId childId) {
        std::vector<TravelDestinationCandidate> result;
        if (childId.IsNull()) {
            return result;
        }

        const auto parentIds = view.GetVisitableFamilyParentIds(childId);
        const auto& spatial = view.Spatial();

        for (ActorId pid : parentIds) {
            if (pid.IsNull() || pid.IsPlayer() || pid.IsUnknownFather()) {
                continue;
            }
            const auto* sample = spatial.Find(pid.AsRefId());
            if (!sample || sample->IsDead() || sample->IsDeleted() || sample->IsDisabled()) {
                continue;
            }
            TravelDestinationCandidate cand{};
            cand.targetMarkerId = sample->refId;
            cand.targetLocationId = sample->currentLocationId;
            cand.targetCellId = sample->parentCellId;
            cand.destinationName = std::string(sample->DisplayNameView());
            if (cand.destinationName.empty()) {
                cand.destinationName = "Family Home";
            }
            cand.isFamilyVisit = true;
            result.push_back(std::move(cand));
        }
        return result;
    }

    std::optional<TravelDestinationCandidate> SelectNextTravelDestination(
        const std::vector<TravelDestinationCandidate>& familyDestinations,
        const std::vector<TravelDestinationCandidate>& innDestinations,
        RefId previousMarkerId,
        Foundation::IRng& rng) {
        if (familyDestinations.empty() && innDestinations.empty()) {
            return std::nullopt;
        }

        auto filterPool = [&](const std::vector<TravelDestinationCandidate>& pool) {
            std::vector<TravelDestinationCandidate> filtered;
            filtered.reserve(pool.size());
            for (const auto& d : pool) {
                if (!previousMarkerId.IsNull() && d.targetMarkerId == previousMarkerId) {
                    continue;
                }
                filtered.push_back(d);
            }
            if (filtered.empty()) {
                filtered = pool;
            }
            return filtered;
        };

        std::vector<TravelDestinationCandidate> chosenPool;
        if (!familyDestinations.empty() &&
            (innDestinations.empty() || rng.RollPercent(static_cast<float>(kFamilyVisitChancePercent)))) {
            chosenPool = filterPool(familyDestinations);
        } else {
            chosenPool = filterPool(innDestinations);
        }

        if (chosenPool.empty()) {
            return std::nullopt;
        }
        const auto idx = static_cast<std::size_t>(
            rng.NextInt(0, static_cast<std::int32_t>(chosenPool.size() - 1)));
        return chosenPool[idx];
    }

    State::AdultChildTravelRecord CreateTravelRecord(
        const TravelDestinationCandidate& dest,
        float currentGameDay,
        bool alreadyAtDestination,
        Foundation::IRng& rng) {
        State::AdultChildTravelRecord rec{};
        rec.targetMarkerId = dest.targetMarkerId;
        rec.targetLocationId = dest.targetLocationId;
        rec.targetCellId = dest.targetCellId;
        rec.destinationName = dest.destinationName;
        rec.assignedGameDay = currentGameDay;
        rec.arrivedGameDay = alreadyAtDestination ? currentGameDay : -1.0f;
        rec.stayDurationDays = rng.NextFloat(kMinTravelStayDays, kMaxTravelStayDays);
        rec.isFamilyVisit = dest.isFamilyVisit;
        return rec;
    }

    TravelTickOutcome EvaluateTravelTick(
        State::WorldState& ws,
        float currentGameDay,
        const State::SpatialActorSnapshot& spatial) {
        TravelTickOutcome out{};

        std::vector<ChildId> travelIds;
        for (const auto& [cid, tr] : ws.household.Read().AllAdultChildTravel()) {
            (void)tr;
            travelIds.push_back(cid);
        }

        for (ChildId cid : travelIds) {
            if (!IsTravelEligibleAdultChild(ws, cid)) {
                if (ws.household.Write().EraseAdultChildTravel(cid)) {
                    out.unregisteredInvalidAdults.push_back(cid);
                }
                continue;
            }

            const auto* actorSample = spatial.Find(RefId{ cid.raw() });
            if (actorSample &&
                (actorSample->IsDead() || actorSample->IsDeleted() || actorSample->IsDisabled() ||
                 actorSample->IsPlayerTeammate() || actorSample->IsInCombat() || actorSample->IsInScene())) {
                continue;
            }

            const auto* recPtr = ws.household.Read().FindAdultChildTravel(cid);
            if (!recPtr) {
                continue;
            }
            if (recPtr->targetMarkerId.IsNull()) {
                out.unassignedEligibleAdults.push_back(cid);
                continue;
            }
            State::AdultChildTravelRecord rec = *recPtr;

            bool justArrived = false;
            if (rec.arrivedGameDay < 0.0f) {
                if (actorSample) {
                    bool reached = false;
                    if (!rec.targetLocationId.IsNull() &&
                        actorSample->currentLocationId == rec.targetLocationId) {
                        reached = true;
                    } else if (!rec.targetCellId.IsNull() &&
                               actorSample->parentCellId == rec.targetCellId) {
                        reached = true;
                    } else if (!rec.targetMarkerId.IsNull()) {
                        if (const auto distSq = spatial.GetDistanceSquared(RefId{ cid.raw() }, rec.targetMarkerId)) {
                            reached = (*distSq <= 300.0f * 300.0f);
                        }
                    }
                    if (reached) {
                        rec.arrivedGameDay = currentGameDay;
                        ws.household.Write().UpsertAdultChildTravel(cid, rec);
                        justArrived = true;
                        out.arrivedChildren.push_back(cid);
                    }
                }
            }

            {
                const bool stayElapsed =
                    (rec.arrivedGameDay >= 0.0f) &&
                    ((currentGameDay - rec.arrivedGameDay) >= rec.stayDurationDays);
                const bool travelTimedOut =
                    (rec.assignedGameDay >= 0.0f) &&
                    ((currentGameDay - rec.assignedGameDay) >= kMaxTravelTimeoutDays);
                if (!justArrived && (stayElapsed || travelTimedOut)) {
                    out.childrenNeedingRotation.push_back(cid);
                }
            }
        }

        for (const auto& [cid, childRec] : ws.lineage.Read().AllChildren()) {
            (void)childRec;
            if (!IsTravelEligibleAdultChild(ws, cid) ||
                ws.household.Read().FindAdultChildTravel(cid) != nullptr) {
                continue;
            }
            const auto* actorSample = spatial.Find(RefId{ cid.raw() });
            if (actorSample &&
                (actorSample->IsDead() || actorSample->IsDeleted() || actorSample->IsDisabled() ||
                 actorSample->IsPlayerTeammate() || actorSample->IsInCombat() || actorSample->IsInScene())) {
                continue;
            }
            out.unassignedEligibleAdults.push_back(cid);
        }
        std::sort(out.unassignedEligibleAdults.begin(), out.unassignedEligibleAdults.end());
        out.unassignedEligibleAdults.erase(
            std::unique(out.unassignedEligibleAdults.begin(), out.unassignedEligibleAdults.end()),
            out.unassignedEligibleAdults.end());

        return out;
    }

}  // namespace MARAS::Domain::Household
