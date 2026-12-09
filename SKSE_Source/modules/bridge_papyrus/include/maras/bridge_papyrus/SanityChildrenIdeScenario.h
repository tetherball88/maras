#pragma once

#include <string>

namespace MARAS::PapyrusInterface {

    struct Scenario8Result {
        bool ok{ false };
        std::string preGreetDumpPath{};
        std::string activeDumpPath{};
        std::string cleanupDumpPath{};
    };

    // Executes deterministic in-game checks for:
    //  1. Temporary actor persistence scoping/tiers (Player-household children, partners/tenants, exes, Tier 3 dynamic
    //     child follow-parents) and exclusion of pure Candidates & vanilla town NPC couples
    //  2. Non-player dynamic `0xFF` child `0x377` ExtraLinkedRef safety (refusing non-persistent parents, binding
    //     persistent parents) & vanilla non-`0xFF` step-child native-schedule preservation
    //  3. Player-born child adoption-intro exclusion, 1-day Welcome Home cooldown, & back-to-back generic/IDE
    //     greeting anti-repetition
    //  4. Live IDE Hearthfire runtime patcher (when IDE Hearthfire.esp is loaded): Patch 1 lazy-topic scan,
    //     Patch 2 3-child prompt rotation without primary/sibling alias merging, Revert()/PostLoad idempotency,
    //     deterministic personality + Klimmek faction assignment, and aaHFChildren Spouse alias sync.
    // Restores pre-test settings and cleans up temporary dynamic test actors before returning.
    Scenario8Result RunScenario8ChildrenAndIdeChecks(bool stopSandboxOnCleanup = false);

}  // namespace MARAS::PapyrusInterface
