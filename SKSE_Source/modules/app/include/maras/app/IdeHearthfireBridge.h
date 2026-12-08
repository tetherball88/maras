#pragma once

#include "RE/Skyrim.h"
#include "maras/domain/household/ChildForcegreetRules.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/WorldState.h"

namespace MARAS::App {

    /**
     * Runtime soft-dependency bridge for IDE Hearthfire.esp (Immersive Dialogue Expansion - Hearthfire).
     *
     * Keeps aaHFChildren (0x000800) aliases (Spouse=9, EventChild1=26, EventChild2=27) and
     * aaHFQuestioningOverused (0x000B3F) synchronized with M.A.R.A.S's welcome-home forcegreet
     * planner, and triggers aaHFSceneAdoptCritter (0x000004) when married Serana is present for
     * critter adoption — all without requiring an ESP compatibility patch.
     */
    class IdeHearthfireBridge {
    public:
        [[nodiscard]] static Domain::Household::IdeHearthfireInput BuildForcegreetInput(
            const State::WorldStateSnapshot& snap,
            Foundation::HouseId houseId);

        static void SyncHouseSpouseAlias(
            const State::WorldStateSnapshot& snap,
            Foundation::HouseId houseId);

        static void ApplyForcegreetPlan(
            const State::WorldStateSnapshot& snap,
            Foundation::HouseId houseId,
            const Domain::Household::ForcegreetSelectionPlan& plan);

        static void TryStartAdoptCritterScene(
            const State::WorldStateSnapshot& snap,
            RE::Actor* child);
    };

}  // namespace MARAS::App
