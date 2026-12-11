#pragma once

#include "maras/projection/PerspectiveView.h"

#include <RE/Skyrim.h>
#include <nlohmann/json.hpp>

namespace MARAS::Bridge::Ui {

    /**
     * Strict read-only JSON payload builder for an actor's personal history feed
     * (persisted PersonalHistoryTable entries masked via PerspectiveView::ForDashboard,
     * plus optional on-demand general SkyrimNet memories when explicitly requested).
     */
    [[nodiscard]] nlohmann::json BuildPersonalHistoryJson(
        RE::FormID subjectFormId,
        const MARAS::Projection::PerspectiveView& view,
        bool includeSkyrimNetMemories);

    /**
     * Strict read-only JSON array builder for world-wide major chronicle events
     * projected and deduplicated from PersonalHistoryTable via PerspectiveView.
     */
    [[nodiscard]] nlohmann::json BuildWorldChronicleHistoryJson(
        const MARAS::Projection::PerspectiveView& view);

    /**
     * Strict read-only JSON object builder for diagnostic/sanity dumps (`root["personalHistory"]`),
     * exporting visible per-actor histories and deduplicated world chronicle events via PerspectiveView.
     */
    [[nodiscard]] nlohmann::json BuildPersonalHistoryDumpJson(
        const MARAS::Projection::PerspectiveView& view);

}  // namespace MARAS::Bridge::Ui
