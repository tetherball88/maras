#pragma once

#include "maras/app/RelationshipUseCases.h"

#include <cstddef>
#include <vector>

namespace MARAS::App {

    /**
     * Imports vanilla/mod `ParentChild` BGSRelationship scan entries into `LineageUseCases`.
     * Registered with `RelationshipUseCases::SetVanillaChildScanHandler(...)` at plugin startup.
     *
     * Delegates partner inference, sex-based biological parent assignment, divorce custody
     * filtering, and pending-deferral decisions to pure `Domain::Lineage::PlanVanillaChildImport`.
     */
    std::size_t ImportVanillaScannedChildren(
        const std::vector<ScannedChildEntry>& entries,
        bool isNewGame);

}  // namespace MARAS::App
