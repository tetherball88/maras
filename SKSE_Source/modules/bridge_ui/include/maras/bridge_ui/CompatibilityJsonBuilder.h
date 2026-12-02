#pragma once

#include <RE/Skyrim.h>
#include <nlohmann/json.hpp>

namespace MARAS::Bridge::Ui {

    /// Builds the read-only `receiveMARASCompatibility` payload for Settings -> Compatibility & Patches.
    [[nodiscard]] nlohmann::json BuildCompatibilityOverviewJson();

    /// Builds the read-only per-NPC `compatibility` block embedded in `SendNPCDetail`.
    [[nodiscard]] nlohmann::json BuildNpcCompatibilityDetailJson(RE::FormID npcFormID);

}  // namespace MARAS::Bridge::Ui
