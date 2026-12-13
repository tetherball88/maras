#pragma once

#include "maras/app/FamilyLifecycleCoordinator.h"
#include "maras/app/ModalTypes.h"
#include "maras/projection/PerspectiveView.h"

#include <nlohmann/json.hpp>

#include <vector>

namespace MARAS::Bridge::Ui {

    /**
     * Strict read-only JSON payload builder for autonomous/manual world family lifecycle
     * scan suggestions, enforcing Intrigue Mode secret masking via PerspectiveView::ForDashboard.
     */
    [[nodiscard]] nlohmann::json BuildFamilyLifecycleResultsJson(
        const std::vector<MARAS::App::FamilyLifecycleSuggestion>& results,
        bool usedLlm,
        const MARAS::Projection::PerspectiveView& view);

    /**
     * Parses a Dashboard `createChild` request payload safely into a ManualChildCreationRequest.
     */
    [[nodiscard]] MARAS::App::ManualChildCreationRequest ParseManualChildCreationRequest(
        const nlohmann::json& payload);

    /**
     * Resolves and applies a single family lifecycle suggestion by server-cached `id`
     * (with validated FormID fallback when `id` is absent).
     */
    [[nodiscard]] bool ApplyFamilyLifecycleSuggestionFromJson(const nlohmann::json& payload);

}  // namespace MARAS::Bridge::Ui

