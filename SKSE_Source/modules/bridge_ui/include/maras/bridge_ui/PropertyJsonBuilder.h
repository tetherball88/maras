#pragma once

#include <nlohmann/json.hpp>

namespace MARAS::Bridge::Ui {

    /// Builds the strictly read-only JSON payload pushed via `receiveMARASProperties`.
    /// Masks child/parent visibility uniformly via PerspectiveView::ForDashboard.
    [[nodiscard]] nlohmann::json BuildPropertiesOverviewJson();

}  // namespace MARAS::Bridge::Ui
