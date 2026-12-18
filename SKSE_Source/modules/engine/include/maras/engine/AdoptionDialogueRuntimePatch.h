#pragma once

namespace MARAS::Engine {

    /**
     * Update-safe in-memory runtime bridge for Hearthfire adoption dialogue with custom mod homes.
     *
     * Prepends `GetGlobalValue(TTM_PlayerHousesCount) == 0` (AND) onto vanilla:
     * - `BYOHRelationshipAdoptable_ProposeAdoption` (`003D1A:HearthFires.esm`, infos `003E08`/`003E09`), and
     * - `BYOHRelationshipAdoptableBlockingTopic` (`003D5E:HearthFires.esm`, infos `003DC2`/`003DC3`/`003DC4`)
     * so that:
     * - When the player has 0 M.A.R.A.S-registered homes, vanilla Hearthfire dialogue runs untouched.
     * - Once the player owns >= 1 M.A.R.A.S-registered home (vanilla, Hearthfire, CC, or custom mod),
     *   `BYOHRelationshipAdoptableBlocking` no longer intercepts Rank-0/Rank-1 children (e.g. custom
     *   adoptable child mods like *Realistic Elven Children* / *Aymar and Friends*) into a dead-end
     *   `LinkTo` targeting the disabled vanilla `003D1A`, allowing `TTM_DialoguesChildren_AdoptCustomHome`
     *   (`000DD8:TT_MARAS.esp`) to take over seamlessly with zero duplicate prompts and zero `.esp`
     *   override conflicts against `HearthFires.esm`.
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
