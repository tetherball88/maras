#pragma once

#include <string>

namespace MARAS::PapyrusInterface {

    struct Scenario7Result {
        bool ok{ false };
        std::string activeDumpPath{};
        std::string cleanupDumpPath{};
    };

    // Native C++ Scenario 7 (`maras_sanity s7` / chained before `all_pre`):
    // Verifies live PropertyInspector scanning, CityPoiIndex (curated + auto),
    // custom cell-keyed house registration/rename/extra-cell linking, custom child
    // markers + ChildChest binding + TTM_ChildrenSandbox alias filling, Home-City
    // CommuteOffWork + native-merchant suppression (Arcadia), daytime City Outings
    // (0xDD5 LinkedRef / 0xDD6 package on Ysolda), cross-house commute reset,
    // evening outing cutoff, and clean custom house unregistration.
    [[nodiscard]] Scenario7Result RunScenario7PropertyChecks();

}  // namespace MARAS::PapyrusInterface
