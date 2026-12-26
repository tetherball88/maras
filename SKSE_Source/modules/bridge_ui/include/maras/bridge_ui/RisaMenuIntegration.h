#pragma once

namespace MARAS::Bridge::Ui {

    /// Registers M.A.R.A.S. Dashboard with Risa's All In One Menu when both RisaAllInOneMenu.dll
    /// and Magelight.dll are present. Safe no-op otherwise. Call once during kPostLoad.
    void RegisterWithRisaMenu();

}  // namespace MARAS::Bridge::Ui
