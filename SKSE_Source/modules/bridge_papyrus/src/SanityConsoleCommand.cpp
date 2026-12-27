#include "maras/bridge_papyrus/SanityChildrenIdeScenario.h"
#include "maras/bridge_papyrus/SanityConsoleCommand.h"
#include "maras/bridge_papyrus/SanityLifecycleScenario.h"
#include "maras/bridge_papyrus/SanityPropertyScenario.h"

#include "RE/Skyrim.h"

#include "maras/app/AppContext.h"
#include "maras/app/FamilyLifecycleCoordinator.h"
#include "maras/app/LineageUseCases.h"
#include "maras/app/MigrationDiagnosticsCoordinator.h"
#include "maras/app/RelationshipUseCases.h"
#include "maras/engine/ChildSpawnService.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/StrongIds.h"
#include "maras/foundation/StringUtils.h"
#include "maras/state/SessionEpoch.h"
#include "maras/state/WorldStore.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <format>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace MARAS::PapyrusInterface {

    namespace {

        constexpr std::string_view kSanityScriptName = "TTM_SanitySuite";

        // Unused developer/debug console stubs in shipping Skyrim SE/AE/VR that carry a valid
        // ObScript compileFunction. LocateConsoleCommand skips any slot already renamed by another SKSE plugin.
        constexpr std::array<std::string_view, 6> kHostCandidates = {
            "ClearAdaptedLight",
            "DumpTexturePalette",
            "ToggleWaterRadius",
            "DumpNiUpdates",
            "ToggleCastShadows",
            "TestSeenData",
        };

        void PrintConsoleLine(std::string_view message) {
            if (auto* console = RE::ConsoleLog::GetSingleton()) {
                const std::string owned(message);
                console->Print("%s", owned.c_str());
            }
        }

        [[nodiscard]] std::string_view StripSurroundingQuotes(std::string_view value) noexcept {
            value = Foundation::StringUtils::TrimView(value);
            if (value.size() >= 2 &&
                ((value.front() == '"' && value.back() == '"') ||
                 (value.front() == '\'' && value.back() == '\''))) {
                value = Foundation::StringUtils::TrimView(value.substr(1, value.size() - 2));
            }
            return value;
        }

        [[nodiscard]] std::string_view ResolveSanityFunctionName(std::string_view step) noexcept {
            using Foundation::StringUtils::CaseInsensitiveEquals;

            if (CaseInsensitiveEquals(step, "prep") || CaseInsensitiveEquals(step, "prep_environment")) {
                return "PrepEnvironment";
            }
            if (CaseInsensitiveEquals(step, "s1") || CaseInsensitiveEquals(step, "scenario1")) {
                return "RunScenario1";
            }
            if (CaseInsensitiveEquals(step, "s2") || CaseInsensitiveEquals(step, "scenario2")) {
                return "RunScenario2";
            }
            if (CaseInsensitiveEquals(step, "s3") || CaseInsensitiveEquals(step, "scenario3")) {
                return "RunScenario3";
            }
            if (CaseInsensitiveEquals(step, "s4_pre") || CaseInsensitiveEquals(step, "scenario4_pre")) {
                return "RunScenario4PreSave";
            }
            if (CaseInsensitiveEquals(step, "s4_post") || CaseInsensitiveEquals(step, "scenario4_post")) {
                return "RunScenario4PostLoad";
            }
            if (CaseInsensitiveEquals(step, "s5") || CaseInsensitiveEquals(step, "scenario5")) {
                return "RunScenario5";
            }
            if (CaseInsensitiveEquals(step, "all_pre") || CaseInsensitiveEquals(step, "all")) {
                return "RunAllPreSave";
            }
            return {};
        }

        [[nodiscard]] bool IsLoadedSessionReady() {
            if (auto* ui = RE::UI::GetSingleton(); ui && ui->IsMenuOpen(RE::MainMenu::MENU_NAME)) {
                return false;
            }
            return RE::PlayerCharacter::GetSingleton() != nullptr;
        }

        void CleanupPreviousDynamicSanityChildren() {
            std::lock_guard<MARAS::PapyrusDomainMutex> lock(MARAS::GetPapyrusMutex());
            const auto snap = State::WorldStore::GetSingleton().Snapshot();
            if (!snap || !snap->lineage) {
                return;
            }
            std::vector<RE::FormID> toRemove;
            for (const auto& [cid, rec] : snap->lineage->AllChildren()) {
                if (rec.name == "SanityAdultFF" || rec.name == "SanityOrphanFF" || rec.name == "SanityTrainee" ||
                    rec.name == "SanityBornFF" || rec.name == "SanityFollowFF" ||
                    rec.name == "SanityUnpersistedFollowFF" || rec.name == "SanityThirdKidFF" ||
                    rec.name == "SanityGuildTraineeFF" ||
                    rec.name == "SanityNativeChild" || rec.name == "SanityNativeInfant") {
                    toRemove.push_back(cid.raw());
                }
            }
            for (const RE::FormID rawId : toRemove) {
                (void)App::LineageUseCases::GetSingleton().RemoveChild(rawId);
                if (Foundation::IsDynamicRuntimeActorRawId(rawId)) {
                    (void)ChildSpawnService::GetSingleton().DisableAndDeleteActor(rawId);
                }
            }
        }

        void SeedScenario4NativeFamilyPreSave() {
            constexpr RE::FormID kAmrenRefId = 0x0001A66Au;
            constexpr RE::FormID kSaffirRefId = 0x0001A66Cu;

            std::lock_guard<MARAS::PapyrusDomainMutex> lock(MARAS::GetPapyrusMutex());
            App::GetSkyrimNetGateway().PushSuppressMemories();
            struct MemoryPopGuard {
                ~MemoryPopGuard() { App::GetSkyrimNetGateway().PopSuppressMemories(); }
            } popOnExit;

            for (const RE::FormID actorId : { kAmrenRefId, kSaffirRefId }) {
                if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(actorId)) {
                    if (actor->IsDisabled()) {
                        actor->Enable(false);
                    }
                    if (actor->IsDead()) {
                        actor->Resurrect(false, true);
                    }
                }
            }

            const auto initSnap = State::WorldStore::GetSingleton().Snapshot();
            const bool prevSimNoSn = (initSnap && initSnap->settings) ? initSnap->settings->simulateNoSkyrimNet : false;
            State::WorldStore::GetSingleton().Modify([](State::WorldState& ws) {
                ws.settings.Write().simulateNoSkyrimNet = true;
            });

            auto& rel = App::RelationshipUseCases::GetSingleton();
            (void)rel.UnregisterNPC(kAmrenRefId);
            (void)rel.UnregisterNPC(kSaffirRefId);
            (void)rel.RegisterCandidate(kAmrenRefId);
            (void)rel.RegisterCandidate(kSaffirRefId);
            (void)rel.PromoteToMarried(kAmrenRefId, kSaffirRefId, /*sendEvent=*/false);

            App::ManualChildCreationRequest req{};
            req.parentA = kSaffirRefId;
            req.parentB = kAmrenRefId;
            req.gender = 0;
            req.stage = Foundation::ChildStage::Infant;
            req.customName = "SanityNativeInfant";
            const auto created = App::FamilyLifecycleCoordinator::GetSingleton().CreateChildFromDashboard(req);

            float calDay = 12.25f;
            if (auto* cal = RE::Calendar::GetSingleton()) {
                calDay = std::max(cal->GetDaysPassed(), 12.25f);
            }
            const float seedDay = std::round(calDay * 4.0f) / 4.0f;

            State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                if (created.success && created.childId != 0) {
                    if (auto* rec = ws.lineage.Write().FindChildMutable(State::ChildId{ created.childId })) {
                        rec->conceptionTimestamp = std::max(0.25f, seedDay - 7.0f);
                        rec->birthTimestamp = seedDay;
                        rec->isNativeAutoAging = true;
                    }
                }
                auto& cd = ws.cooldowns.Write();
                cd.lastFamilyLifecycleDay = seedDay;
                cd.npcLastConceptionDay[State::ActorId{ kSaffirRefId }] = seedDay;
                ws.settings.Write().simulateNoSkyrimNet = prevSimNoSn;
            });

            if (!created.success || created.childId == 0) {
                MARAS_LOG_ERROR(
                    "[SanityConsoleCommand] SeedScenario4NativeFamilyPreSave failed to create SanityNativeInfant: {}",
                    created.errorMessage);
            }
        }

        void MarkSanityOrphanDynamicChildrenDeleted() {
            std::lock_guard<MARAS::PapyrusDomainMutex> lock(MARAS::GetPapyrusMutex());
            const auto snap = State::WorldStore::GetSingleton().Snapshot();
            if (!snap || !snap->lineage) {
                return;
            }
            for (const auto& [cid, rec] : snap->lineage->AllChildren()) {
                if (rec.name == "SanityOrphanFF" && Foundation::IsDynamicRuntimeActorRawId(cid.raw())) {
                    if (ChildSpawnService::GetSingleton().DisableAndDeleteActor(cid.raw())) {
                        MARAS_LOG_INFO(
                            "[SanityConsoleCommand] Marked dynamic child {:08X} ('SanityOrphanFF') deleted for co-save orphan-pruning check",
                            cid.raw());
                    }
                }
            }
        }

        class SanityCallCallback final : public RE::BSScript::IStackCallbackFunctor {
        public:
            SanityCallCallback(SessionEpoch expectedEpoch, std::string functionName) noexcept
                : expectedEpoch_(expectedEpoch), functionName_(std::move(functionName)) {}

            ~SanityCallCallback() override {
                ReleaseMemorySuppression();
            }

            void AcquireMemorySuppression() noexcept {
                if (!suppressingMemories_.exchange(true, std::memory_order_acq_rel)) {
                    App::GetSkyrimNetGateway().PushSuppressMemories();
                }
            }

            void ReleaseMemorySuppression() noexcept {
                if (suppressingMemories_.exchange(false, std::memory_order_acq_rel)) {
                    if (IsSessionEpochCurrent(expectedEpoch_)) {
                        App::GetSkyrimNetGateway().PopSuppressMemories();
                    }
                }
            }

            void operator()(RE::BSScript::Variable /*a_result*/) override {
                ReleaseMemorySuppression();
                if (!IsSessionEpochCurrent(expectedEpoch_)) {
                    return;
                }
                MARAS_LOG_INFO("[SanityConsoleCommand] Completed {}.{}()", kSanityScriptName, functionName_);
                if (functionName_ == "RunScenario4PreSave" || functionName_ == "RunAllPreSave") {
                    const SessionEpoch ep = expectedEpoch_;
                    (void)AddEpochTask(ep, "SanityConsoleCommand::MarkOrphanDeleted", [ep]() {
                        if (!IsSessionEpochCurrent(ep)) {
                            return;
                        }
                        MarkSanityOrphanDynamicChildrenDeleted();
                    });
                }
            }

            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>& /*a_object*/) override {}

        private:
            SessionEpoch expectedEpoch_{ 0 };
            std::string functionName_;
            std::atomic<bool> suppressingMemories_{ false };
        };

        void PrintUsage() {
            PrintConsoleLine(
                "Usage: maras_sanity <prep | s1 | s2 | s3 | s4_pre | s4_post | s5 | s6 | s7 | s8 | all_pre | dump [tag] | migration_test>");
        }

        bool DispatchPapyrusSanityFunction(SessionEpoch expectedEpoch, std::string_view fnName, std::string_view step) {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm) {
                MARAS_LOG_ERROR("[SanityConsoleCommand] VirtualMachine singleton unavailable for {}.{}()",
                                kSanityScriptName,
                                fnName);
                PrintConsoleLine("MARAS Sanity ERROR: Papyrus VirtualMachine unavailable.");
                return false;
            }

            auto* args = RE::MakeFunctionArguments();
            auto* rawCallback = new SanityCallCallback(expectedEpoch, std::string(fnName));
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(rawCallback);
            rawCallback->AcquireMemorySuppression();

            if (!vm->DispatchStaticCall(
                    RE::BSFixedString(kSanityScriptName),
                    RE::BSFixedString(fnName),
                    args,
                    callback)) {
                rawCallback->ReleaseMemorySuppression();
                MARAS_LOG_ERROR(
                    "[SanityConsoleCommand] DispatchStaticCall({}.{}) failed — ensure Scripts/TTM_SanitySuite.pex is deployed",
                    kSanityScriptName,
                    fnName);
                PrintConsoleLine(std::format(
                    "MARAS Sanity ERROR: failed to dispatch {}.{}() (ensure Scripts/TTM_SanitySuite.pex is deployed).",
                    kSanityScriptName,
                    fnName));
                return false;
            }

            MARAS_LOG_INFO("[SanityConsoleCommand] Dispatched {}.{}() via console step '{}'",
                           kSanityScriptName,
                           fnName,
                           step);
            return true;
        }

        class SanitySandboxStartSink final : public RE::BSTEventSink<RE::TESQuestStartStopEvent> {
        public:
            static SanitySandboxStartSink& GetSingleton() {
                static SanitySandboxStartSink instance;
                return instance;
            }

            void Arm(SessionEpoch epoch, RE::FormID questId, std::function<void()> action) {
                std::lock_guard<std::mutex> lock(mutex_);
                expectedEpoch_ = epoch;
                targetQuestId_ = questId;
                pendingAction_ = std::move(action);
            }

            std::function<void()> Disarm() {
                std::lock_guard<std::mutex> lock(mutex_);
                auto fn = std::move(pendingAction_);
                pendingAction_ = nullptr;
                targetQuestId_ = 0;
                return fn;
            }

            RE::BSEventNotifyControl ProcessEvent(
                const RE::TESQuestStartStopEvent* a_event,
                RE::BSTEventSource<RE::TESQuestStartStopEvent>* /*a_eventSource*/) override {
                if (!a_event || !a_event->started) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                std::function<void()> fn;
                SessionEpoch epoch{ 0 };
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    if (!pendingAction_ || a_event->formID != targetQuestId_) {
                        return RE::BSEventNotifyControl::kContinue;
                    }
                    fn = std::move(pendingAction_);
                    pendingAction_ = nullptr;
                    targetQuestId_ = 0;
                    epoch = expectedEpoch_;
                }
                if (!IsSessionEpochCurrent(epoch)) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                // NOTE: SKSE::TaskInterface drains while (!queue.empty()) on a single frame;
                // enqueue at most ONE one-shot task here and NEVER re-queue from inside a task.
                (void)AddEpochTask(epoch, "SanityConsoleCommand::OnSandboxQuestStarted", std::move(fn));
                return RE::BSEventNotifyControl::kContinue;
            }

        private:
            SanitySandboxStartSink() = default;
            ~SanitySandboxStartSink() override = default;

            std::mutex mutex_;
            SessionEpoch expectedEpoch_{ 0 };
            RE::FormID targetQuestId_{ 0 };
            std::function<void()> pendingAction_{};
        };

        bool ExecuteSanityConsoleCommand(
            const RE::SCRIPT_PARAMETER* a_paramInfo,
            RE::SCRIPT_FUNCTION::ScriptData* a_scriptData,
            RE::TESObjectREFR* a_thisObj,
            RE::TESObjectREFR* a_containingObj,
            RE::Script* a_scriptObj,
            RE::ScriptLocals* a_locals,
            double& a_result,
            std::uint32_t& a_opcodeOffsetPtr) {
            a_result = 0.0;

            char rawStep[0x400]{};
            char rawTag[0x400]{};
            if (a_paramInfo && a_scriptData) {
                if (!RE::Script::ParseParameters(
                        a_paramInfo,
                        a_scriptData,
                        a_opcodeOffsetPtr,
                        a_thisObj,
                        a_containingObj,
                        a_scriptObj,
                        a_locals,
                        static_cast<char*>(rawStep),
                        static_cast<char*>(rawTag))) {
                    PrintConsoleLine("MARAS Sanity: failed to parse console parameters.");
                    PrintUsage();
                    return true;
                }
            }
            rawStep[sizeof(rawStep) - 1] = '\0';
            rawTag[sizeof(rawTag) - 1] = '\0';

            const std::string_view step = StripSurroundingQuotes(rawStep);
            const std::string_view extraTag = StripSurroundingQuotes(rawTag);

            if (step.empty() ||
                Foundation::StringUtils::CaseInsensitiveEquals(step, "help") ||
                step == "?") {
                PrintUsage();
                return true;
            }

            if (!IsLoadedSessionReady()) {
                PrintConsoleLine("MARAS Sanity: load a save game before running scenarios or dumps.");
                MARAS_LOG_WARN("[SanityConsoleCommand] Ignored 'maras_sanity {}' while no save session is active", step);
                return true;
            }

            if (Foundation::StringUtils::CaseInsensitiveEquals(step, "dump")) {
                const std::string dumpTag = extraTag.empty() ? "console_manual" : std::string(extraTag);
                std::string dumpPath;
                try {
                    std::lock_guard<MARAS::PapyrusDomainMutex> lock(MARAS::GetPapyrusMutex());
                    dumpPath = App::GetUiBridgeGateway().DumpStoredData(dumpTag);
                } catch (const std::exception& e) {
                    MARAS_LOG_ERROR("[SanityConsoleCommand] Exception during DumpStoredData('{}'): {}", dumpTag, e.what());
                    PrintConsoleLine(std::format("MARAS Sanity ERROR: dump '{}' failed ({})", dumpTag, e.what()));
                    return true;
                }

                if (dumpPath.empty()) {
                    PrintConsoleLine(std::format("MARAS Sanity ERROR: dump '{}' failed (check MARAS.log).", dumpTag));
                } else {
                    PrintConsoleLine(std::format("MARAS Sanity: wrote dump -> {}", dumpPath));
                }
                return true;
            }

            if (Foundation::StringUtils::CaseInsensitiveEquals(step, "migration_test")) {
                const std::string reportPath =
                    App::MigrationDiagnosticsCoordinator::GetSingleton().TriggerPreviewFailureForTesting();
                PrintConsoleLine(std::format(
                    "MARAS Sanity: queued migration failure preview modal & wrote report -> {} (close console ~ to view modal).",
                    reportPath));
                return true;
            }

            if (Foundation::StringUtils::CaseInsensitiveEquals(step, "s6") ||
                Foundation::StringUtils::CaseInsensitiveEquals(step, "scenario6")) {
                const auto s6 = RunScenario6LifecycleChecks();
                if (s6.ok) {
                    PrintConsoleLine(std::format(
                        "MARAS Sanity: S6 lifecycle checks complete -> {}, {}",
                        s6.gateDumpPath, s6.lifecycleDumpPath));
                } else {
                    PrintConsoleLine("MARAS Sanity ERROR: S6 lifecycle checks failed to write dumps (check MARAS.log).");
                }
                return true;
            }

            if (Foundation::StringUtils::CaseInsensitiveEquals(step, "s7") ||
                Foundation::StringUtils::CaseInsensitiveEquals(step, "scenario7")) {
                const auto s7 = RunScenario7PropertyChecks();
                if (s7.ok) {
                    PrintConsoleLine(std::format(
                        "MARAS Sanity: S7 property checks complete -> {}, {}",
                        s7.activeDumpPath, s7.cleanupDumpPath));
                } else {
                    PrintConsoleLine("MARAS Sanity ERROR: S7 property checks failed to write dumps (check MARAS.log).");
                }
                return true;
            }

            if (Foundation::StringUtils::CaseInsensitiveEquals(step, "s8") ||
                Foundation::StringUtils::CaseInsensitiveEquals(step, "scenario8")) {
                auto* sandboxQ = FormCache::GetSingleton().GetChildrenSandboxQuest();
                if (!sandboxQ || (sandboxQ->IsEnabled() && sandboxQ->IsRunning())) {
                    const auto s8 = RunScenario8ChildrenAndIdeChecks(/*stopSandboxOnCleanup=*/false);
                    if (s8.ok) {
                        PrintConsoleLine(std::format(
                            "MARAS Sanity: S8 children/persistence/IDE checks complete -> {}, {}, {}",
                            s8.preGreetDumpPath, s8.activeDumpPath, s8.cleanupDumpPath));
                    } else {
                        PrintConsoleLine("MARAS Sanity ERROR: S8 children/persistence/IDE checks failed to write dumps (check MARAS.log).");
                    }
                    return true;
                }

                const SessionEpoch expectedEpoch = GetSessionEpoch();
                SanitySandboxStartSink::GetSingleton().Arm(expectedEpoch, sandboxQ->GetFormID(), []() {
                    const auto s8 = RunScenario8ChildrenAndIdeChecks(/*stopSandboxOnCleanup=*/true);
                    if (s8.ok) {
                        PrintConsoleLine(std::format(
                            "MARAS Sanity: S8 children/persistence/IDE checks complete -> {}, {}, {}",
                            s8.preGreetDumpPath, s8.activeDumpPath, s8.cleanupDumpPath));
                        QueueHUDMessage("[MARAS Sanity] S8 children/persistence/IDE checks complete!");
                    } else {
                        PrintConsoleLine("MARAS Sanity ERROR: S8 children/persistence/IDE checks failed to write dumps (check MARAS.log).");
                        QueueHUDMessage("[MARAS Sanity] S8 checks FAILED - check MARAS.log");
                    }
                });
                if (!sandboxQ->Start()) {
                    if (auto fallbackFn = SanitySandboxStartSink::GetSingleton().Disarm()) {
                        fallbackFn();
                    }
                    return true;
                }
                PrintConsoleLine(
                    "MARAS Sanity: starting TTM_ChildrenSandbox - close console (~) for 1s to complete S8 checks.");
                return true;
            }

            const std::string_view fnName = ResolveSanityFunctionName(step);
            if (fnName.empty()) {
                PrintConsoleLine(std::format("MARAS Sanity: unknown step '{}'.", step));
                PrintUsage();
                return true;
            }

            const SessionEpoch expectedEpoch = GetSessionEpoch();
            if (fnName == "RunAllPreSave") {
                auto* sandboxQ = FormCache::GetSingleton().GetChildrenSandboxQuest();
                if (sandboxQ && (!sandboxQ->IsEnabled() || !sandboxQ->IsRunning())) {
                    const std::string stepOwned(step);
                    SanitySandboxStartSink::GetSingleton().Arm(
                        expectedEpoch,
                        sandboxQ->GetFormID(),
                        [expectedEpoch, stepOwned]() {
                            CleanupPreviousDynamicSanityChildren();
                            const auto s6 = RunScenario6LifecycleChecks();
                            if (!s6.ok) {
                                PrintConsoleLine("MARAS Sanity ERROR: S6 lifecycle checks failed before RunAllPreSave (check MARAS.log).");
                            }
                            const auto s7 = RunScenario7PropertyChecks();
                            if (!s7.ok) {
                                PrintConsoleLine("MARAS Sanity ERROR: S7 property checks failed before RunAllPreSave (check MARAS.log).");
                            }
                            const auto s8 = RunScenario8ChildrenAndIdeChecks(/*stopSandboxOnCleanup=*/false);
                            if (!s8.ok) {
                                PrintConsoleLine("MARAS Sanity ERROR: S8 children/persistence/IDE checks failed before RunAllPreSave (check MARAS.log).");
                            }
                            SeedScenario4NativeFamilyPreSave();
                            (void)DispatchPapyrusSanityFunction(expectedEpoch, "RunAllPreSave", stepOwned);
                        });
                    if (sandboxQ->Start()) {
                        PrintConsoleLine(
                            "MARAS Sanity: starting TTM_ChildrenSandbox & queued S6-S8 + TTM_SanitySuite.RunAllPreSave() - close console (~) to execute.");
                        return true;
                    }
                    (void)SanitySandboxStartSink::GetSingleton().Disarm();
                }
            }

            if (fnName == "PrepEnvironment" || fnName == "RunAllPreSave" || fnName == "RunScenario4PreSave") {
                CleanupPreviousDynamicSanityChildren();
            }
            if (fnName == "RunAllPreSave") {
                const auto s6 = RunScenario6LifecycleChecks();
                if (!s6.ok) {
                    PrintConsoleLine("MARAS Sanity ERROR: S6 lifecycle checks failed before RunAllPreSave (check MARAS.log).");
                }
                const auto s7 = RunScenario7PropertyChecks();
                if (!s7.ok) {
                    PrintConsoleLine("MARAS Sanity ERROR: S7 property checks failed before RunAllPreSave (check MARAS.log).");
                }
                const auto s8 = RunScenario8ChildrenAndIdeChecks(/*stopSandboxOnCleanup=*/false);
                if (!s8.ok) {
                    PrintConsoleLine("MARAS Sanity ERROR: S8 children/persistence/IDE checks failed before RunAllPreSave (check MARAS.log).");
                }
            }
            if (fnName == "RunScenario4PreSave" || fnName == "RunAllPreSave") {
                SeedScenario4NativeFamilyPreSave();
            }

            if (DispatchPapyrusSanityFunction(expectedEpoch, fnName, step)) {
                PrintConsoleLine(std::format(
                    "MARAS Sanity: queued {}.{}() - close console (~) to let Papyrus execute.",
                    kSanityScriptName,
                    fnName));
            }
            return true;
        }

    }  // namespace

    bool RegisterSanityConsoleCommand() {
        static bool s_registered = false;
        if (s_registered) {
            return true;
        }

        RE::SCRIPT_FUNCTION* cmd = nullptr;
        std::string_view claimedSlot{};
        for (const std::string_view candidate : kHostCandidates) {
            if (auto* found = RE::SCRIPT_FUNCTION::LocateConsoleCommand(candidate);
                found != nullptr && found->compileFunction != nullptr) {
                cmd = found;
                claimedSlot = candidate;
                break;
            }
        }

        if (!cmd) {
            MARAS_LOG_ERROR("[SanityConsoleCommand] Could not locate an available host SCRIPT_FUNCTION slot");
            return false;
        }

        static RE::SCRIPT_PARAMETER s_params[] = {
            { "Step (prep|s1|s2|s3|s4_pre|s4_post|s5|s6|s7|s8|all_pre|dump)", RE::SCRIPT_PARAM_TYPE::kChar, true },
            { "Tag (optional, for dump)", RE::SCRIPT_PARAM_TYPE::kChar, true },
        };

        cmd->functionName = "maras_sanity";
        cmd->shortName = "msanity";
        cmd->helpString = "maras_sanity <prep|s1|s2|s3|s4_pre|s4_post|s5|s6|s7|s8|all_pre|dump> [tag]";
        cmd->referenceFunction = false;
        cmd->SetParameters(s_params);
        cmd->executeFunction = &ExecuteSanityConsoleCommand;
        cmd->conditionFunction = nullptr;
        cmd->editorFilter = false;
        cmd->invalidatesCellList = false;

        if (auto* eventHolder = RE::ScriptEventSourceHolder::GetSingleton()) {
            eventHolder->AddEventSink<RE::TESQuestStartStopEvent>(&SanitySandboxStartSink::GetSingleton());
        }

        s_registered = true;
        MARAS_LOG_INFO("[SanityConsoleCommand] Registered console command 'maras_sanity' ('msanity') on slot '{}'",
                       claimedSlot);
        return true;
    }

}  // namespace MARAS::PapyrusInterface
