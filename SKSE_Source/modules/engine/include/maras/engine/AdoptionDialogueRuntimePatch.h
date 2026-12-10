#pragma once

namespace MARAS::Engine {

    /**
     * Update-safe in-memory runtime bridge for Hearthfire adoption dialogue with custom mod homes.
     *
     * Prepends `GetGlobalValue(TTM_PlayerHousesCount) == 0` (AND) onto vanilla
     * `BYOHRelationshipAdoptable_ProposeAdoption` (`003D1A:HearthFires.esm`, infos `003E08`/`003E09`)
     * so that:
     * - When the player has 0 M.A.R.A.S-registered homes, vanilla Hearthfire dialogue runs untouched.
     * - Once the player owns >= 1 M.A.R.A.S-registered home (vanilla, Hearthfire, CC, or custom mod),
     *   `TTM_DialoguesChildren_AdoptCustomHome` (`000DD8:TT_MARAS.esp`) takes over seamlessly without
     *   duplicate adoption prompts or any `.esp` override conflict against `HearthFires.esm`.
     */
    class AdoptionDialogueRuntimePatch {
    public:
        static AdoptionDialogueRuntimePatch& GetSingleton();

        AdoptionDialogueRuntimePatch(const AdoptionDialogueRuntimePatch&) = delete;
        AdoptionDialogueRuntimePatch& operator=(const AdoptionDialogueRuntimePatch&) = delete;

        bool InitializeAtDataLoaded();
        void OnPostLoadGame();

    private:
        AdoptionDialogueRuntimePatch() = default;
        ~AdoptionDialogueRuntimePatch() = default;

        std::size_t SyncVanillaProposeAdoptionInfos(const char* trigger);
    };

}  // namespace MARAS::Engine
