#pragma once

namespace MARAS::PapyrusInterface {

    /// Registers the end-user 'maras' (short alias 'marasdebug') Skyrim console command:
    ///   maras debug [note]  - Zips logs, state dump, load order, configs & live diagnostics
    ///   marasdebug [note]   - Short alias for 'maras debug'
    ///   maras status        - Prints live MARAS version, UI/integration status & world counts
    ///   maras help          - Shows usage help
    bool RegisterDebugConsoleCommand();

}  // namespace MARAS::PapyrusInterface
