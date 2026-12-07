#include "maras/engine/DawnguardVampireSpousePatch.h"

#include "maras/engine/ActorEngineUtils.h"
#include "maras/engine/EngineLogging.h"
#include "maras/engine/FormCache.h"
#include "maras/engine/TaskDispatcher.h"
#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/StringUtils.h"
#include "maras/state/WorldStore.h"

#include <algorithm>
#include <array>
#include <string_view>

namespace MARAS::Engine {

    namespace {

        constexpr std::string_view kSkyrimEsm = "Skyrim.esm";
        constexpr std::string_view kDawnguardEsm = "Dawnguard.esm";

        constexpr RE::FormID kDlc1Rv06QuestLocalId = 0x0058CAu;
        constexpr RE::FormID kDlc1Rv06DoOnceLocalId = 0x014C9Du;
        constexpr RE::FormID kDlc1VampireTurnThankTopicLocalId = 0x00B53Au;
        constexpr RE::FormID kDlc1PlayerTurnedVampireFactionLocalId = 0x00588Du;
        constexpr RE::FormID kDlc1VoicesNonUniqueFormListLocalId = 0x005E57u;

        constexpr RE::FormID kActorTypeUndeadKeywordLocalId = 0x013796u;
        constexpr RE::FormID kVampireKeywordLocalId = 0x0A82BBu;

        constexpr std::uint32_t kDefaultSpouseAliasId = 2u;
        constexpr std::uint16_t kDlc1Rv06CompletedStage = 255u;
        constexpr std::uint16_t kDlc1Rv06FailedStage = 300u;

        struct SpellSpec {
            std::string_view plugin;
            RE::FormID localId;
            std::string_view debugName;
        };

        constexpr std::array<SpellSpec, 8> kVampireSpellSpecs{ {
            { kSkyrimEsm, 0x08D5C7u, "crVampireDrain06" },
            { kSkyrimEsm, 0x033976u, "InvisibilityVampiric" },
            { kSkyrimEsm, 0x0F5B5Du, "crVampireSunDamage" },
            { kSkyrimEsm, 0x0F5B5Cu, "crAbVampire" },
            { kSkyrimEsm, 0x0EA07Bu, "crVampireUnarmedDamage06" },
            { kDawnguardEsm, 0x0038BAu, "DLC1VampireMistform" },
            { kSkyrimEsm, 0x10FB30u, "VampirePoisonResist" },
            { kSkyrimEsm, 0x0C4DE1u, "VampireHuntersSight" },
        } };

        [[nodiscard]] bool IsDynamicFormID(RE::FormID formId) noexcept {
            return (formId >> 24u) == 0xFFu;
        }

        [[nodiscard]] bool ConditionListReferencesFaction(const RE::TESCondition& cond,
                                                          const RE::TESFaction* faction) noexcept {
            if (!faction) {
                return false;
            }
            for (const auto* item = cond.head; item != nullptr; item = item->next) {
                const auto fn = item->data.functionData.function.get();
                if ((fn == RE::FUNCTION_DATA::FunctionID::kGetInFaction ||
                     fn == RE::FUNCTION_DATA::FunctionID::kGetFactionRank) &&
                    item->data.functionData.params[0] == faction) {
                    return true;
                }
            }
            return false;
        }

        // Finds `GetInFaction(playerMarriedFaction)` on kSelf and splices
        // `OR GetFactionRank(trackedFaction) == RelationshipStatus::Married (2)` immediately after it.
        // Preserves any pre-existing OR chain on the matched node and skips if trackedFaction is already referenced.
        [[nodiscard]] bool SpliceMarasMarriedOrCondition(RE::TESCondition& cond,
                                                         RE::TESFaction* playerMarriedFaction,
                                                         RE::TESFaction* trackedFaction) {
            if (!playerMarriedFaction || !trackedFaction) {
                return false;
            }
            if (ConditionListReferencesFaction(cond, trackedFaction)) {
                return false;
            }

            RE::TESConditionItem* target = nullptr;
            for (auto* item = cond.head; item != nullptr; item = item->next) {
                const auto& data = item->data;
                if (data.object.get() != RE::CONDITIONITEMOBJECT::kSelf ||
                    data.flags.swapTarget || data.flags.usePackData || data.flags.usesAliases) {
                    continue;
                }
                if (data.functionData.function.get() == RE::FUNCTION_DATA::FunctionID::kGetInFaction &&
                    data.functionData.params[0] == playerMarriedFaction) {
                    target = item;
                    break;
                }
            }
            if (!target) {
                return false;
            }

            auto* marasCond = new RE::TESConditionItem();
            marasCond->data.object = RE::CONDITIONITEMOBJECT::kSelf;
            marasCond->data.functionData.function = RE::FUNCTION_DATA::FunctionID::kGetFactionRank;
            marasCond->data.functionData.params[0] = trackedFaction;
            marasCond->data.functionData.params[1] = nullptr;
            marasCond->data.flags.global = false;
            marasCond->data.flags.opCode = RE::CONDITION_ITEM_DATA::OpCode::kEqualTo;
            marasCond->data.comparisonValue.f =
                static_cast<float>(static_cast<std::uint8_t>(State::RelationshipStatus::Married));
            marasCond->data.flags.isOR = target->data.flags.isOR;

            target->data.flags.isOR = true;
            marasCond->next = target->next;
            target->next = marasCond;
            return true;
        }

        // Prepends `GetInFaction(playerTurnedVampireFaction) == 0` (AND) at the head of the condition list
        // so already-turned spouses are never re-selected even across save reloads.
        [[nodiscard]] bool PrependNotTurnedVampireCondition(RE::TESCondition& cond,
                                                            RE::TESFaction* playerTurnedVampireFaction) {
            if (!playerTurnedVampireFaction) {
                return false;
            }
            if (ConditionListReferencesFaction(cond, playerTurnedVampireFaction)) {
                return false;
            }

            auto* notTurned = new RE::TESConditionItem();
            notTurned->data.object = RE::CONDITIONITEMOBJECT::kSelf;
            notTurned->data.functionData.function = RE::FUNCTION_DATA::FunctionID::kGetInFaction;
            notTurned->data.functionData.params[0] = playerTurnedVampireFaction;
            notTurned->data.functionData.params[1] = nullptr;
            notTurned->data.flags.global = false;
            notTurned->data.flags.opCode = RE::CONDITION_ITEM_DATA::OpCode::kEqualTo;
            notTurned->data.flags.isOR = false;
            notTurned->data.comparisonValue.f = 0.0f;

            notTurned->next = cond.head;
            cond.head = notTurned;
            return true;
        }

        // Removes `GetIsVoiceType(DLC1VoicesNonUnique)` from the Spouse alias condition list
        // so custom-voiced followers and unique-voiced vanilla NPCs can be chosen by DLC1RV06.
        [[nodiscard]] bool RemoveVoiceTypeFilterCondition(RE::TESCondition& cond,
                                                          const RE::BGSListForm* voicesFormList) noexcept {
            if (!voicesFormList) {
                return false;
            }
            bool removed = false;
            RE::TESConditionItem** cursor = &cond.head;
            while (*cursor != nullptr) {
                RE::TESConditionItem* cur = *cursor;
                if (cur->data.functionData.function.get() == RE::FUNCTION_DATA::FunctionID::kGetIsVoiceType &&
                    cur->data.functionData.params[0] == voicesFormList) {
                    *cursor = cur->next;
                    delete cur;
                    removed = true;
                    continue;
                }
                cursor = &cur->next;
            }
            return removed;
        }

        // Changes `GetGlobalValue(DLC1RV06DoOnce) == 0` to `>= 0` so "The Gift" can repeat for multiple spouses.
        [[nodiscard]] bool PatchRepeatableEventCondition(RE::TESQuest* quest, RE::TESGlobal* doOnceGlobal) noexcept {
            if (!quest || !doOnceGlobal) {
                return false;
            }
            for (auto* item = quest->storyManagerConditions.head; item != nullptr; item = item->next) {
                auto& data = item->data;
                if (data.functionData.function.get() == RE::FUNCTION_DATA::FunctionID::kGetGlobalValue &&
                    data.functionData.params[0] == doOnceGlobal) {
                    if (!data.flags.global &&
                        data.flags.opCode == RE::CONDITION_ITEM_DATA::OpCode::kEqualTo &&
                        data.comparisonValue.f == 0.0f) {
                        data.flags.opCode = RE::CONDITION_ITEM_DATA::OpCode::kGreaterThanOrEqualTo;
                        return true;
                    }
                    return false;
                }
            }
            return false;
        }

        [[nodiscard]] RE::BGSRefAlias* FindSpouseRefAlias(RE::TESQuest* quest, std::uint32_t& outAliasId) noexcept {
            if (!quest) {
                return nullptr;
            }
            RE::BGSRefAlias* nameFallback = nullptr;
            for (auto* baseAlias : quest->aliases) {
                auto* refAlias = skyrim_cast<RE::BGSRefAlias*>(baseAlias);
                if (!refAlias) {
                    continue;
                }
                if (refAlias->aliasID == kDefaultSpouseAliasId) {
                    outAliasId = refAlias->aliasID;
                    return refAlias;
                }
                if (!nameFallback &&
                    Foundation::StringUtils::CaseInsensitiveEquals(refAlias->aliasName.c_str(), "Spouse")) {
                    nameFallback = refAlias;
                }
            }
            if (nameFallback) {
                outAliasId = nameFallback->aliasID;
            }
            return nameFallback;
        }

    }  // namespace

    DawnguardVampireSpousePatch& DawnguardVampireSpousePatch::GetSingleton() {
        static DawnguardVampireSpousePatch instance;
        return instance;
    }

    bool DawnguardVampireSpousePatch::InitializeAtDataLoaded() {
        if (initialized_) {
            return true;
        }

        auto* dh = RE::TESDataHandler::GetSingleton();
        if (!dh) {
            return false;
        }
        if (!dh->LookupLoadedModByName(kDawnguardEsm)) {
            MARAS_LOG_DEBUG("[DawnguardVampireSpousePatch] Dawnguard.esm not loaded; skipping DLC1RV06 runtime patch");
            return false;
        }

        dlc1Rv06Quest_ = dh->LookupForm<RE::TESQuest>(kDlc1Rv06QuestLocalId, kDawnguardEsm);
        dlc1Rv06DoOnce_ = dh->LookupForm<RE::TESGlobal>(kDlc1Rv06DoOnceLocalId, kDawnguardEsm);
        vampireTurnThankTopic_ = dh->LookupForm<RE::TESTopic>(kDlc1VampireTurnThankTopicLocalId, kDawnguardEsm);
        playerTurnedVampireFaction_ =
            dh->LookupForm<RE::TESFaction>(kDlc1PlayerTurnedVampireFactionLocalId, kDawnguardEsm);
        actorTypeUndeadKeyword_ = dh->LookupForm<RE::BGSKeyword>(kActorTypeUndeadKeywordLocalId, kSkyrimEsm);
        vampireKeyword_ = dh->LookupForm<RE::BGSKeyword>(kVampireKeywordLocalId, kSkyrimEsm);

        auto& fc = FormCache::GetSingleton();
        auto* playerMarriedFaction = fc.GetMarriedFaction();
        auto* trackedFaction = fc.GetTrackedFaction();

        if (!dlc1Rv06Quest_ || !playerMarriedFaction || !trackedFaction) {
            MARAS_LOG_WARN(
                "[DawnguardVampireSpousePatch] Missing required forms (DLC1RV06={}, PlayerMarried={}, Tracked={}); skipping",
                dlc1Rv06Quest_ != nullptr, playerMarriedFaction != nullptr, trackedFaction != nullptr);
            return false;
        }

        std::size_t resolvedSpells = 0;
        for (std::size_t i = 0; i < kVampireSpellSpecs.size(); ++i) {
            const auto& spec = kVampireSpellSpecs[i];
            vampireSpells_[i] = dh->LookupForm<RE::SpellItem>(spec.localId, spec.plugin);
            if (vampireSpells_[i]) {
                ++resolvedSpells;
            } else {
                MARAS_LOG_WARN("[DawnguardVampireSpousePatch] Failed to resolve spell {} ({:06X}:{})",
                               spec.debugName, spec.localId, spec.plugin);
            }
        }

        const bool patchedRepeatable = PatchRepeatableEventCondition(dlc1Rv06Quest_, dlc1Rv06DoOnce_);
        auto* voicesNonUniqueList = dh->LookupForm<RE::BGSListForm>(kDlc1VoicesNonUniqueFormListLocalId, kDawnguardEsm);

        bool patchedAliasMarried = false;
        bool patchedAliasNotTurned = false;
        bool removedVoiceFilter = false;
        bool enabledAllowReserved = false;
        if (auto* spouseAlias = FindSpouseRefAlias(dlc1Rv06Quest_, spouseAliasId_);
            spouseAlias && spouseAlias->conditions) {
            if (!spouseAlias->flags.all(RE::BGSBaseAlias::FLAGS::kAllowReserved)) {
                spouseAlias->flags.set(RE::BGSBaseAlias::FLAGS::kAllowReserved);
                enabledAllowReserved = true;
            }
            removedVoiceFilter = RemoveVoiceTypeFilterCondition(*spouseAlias->conditions, voicesNonUniqueList);
            patchedAliasMarried =
                SpliceMarasMarriedOrCondition(*spouseAlias->conditions, playerMarriedFaction, trackedFaction);
            patchedAliasNotTurned =
                PrependNotTurnedVampireCondition(*spouseAlias->conditions, playerTurnedVampireFaction_);
        } else {
            MARAS_LOG_WARN("[DawnguardVampireSpousePatch] Could not locate DLC1RV06 Spouse alias conditions");
        }

        std::size_t patchedThankInfos = 0;
        if (vampireTurnThankTopic_ && vampireTurnThankTopic_->topicInfos) {
            for (std::uint32_t i = 0; i < vampireTurnThankTopic_->numTopicInfos; ++i) {
                auto* info = vampireTurnThankTopic_->topicInfos[i];
                if (!info || info->IsDeleted() || info->IsIgnored()) {
                    continue;
                }
                if (SpliceMarasMarriedOrCondition(info->objConditions, playerMarriedFaction, trackedFaction)) {
                    ++patchedThankInfos;
                }
            }
        }

        initialized_ = true;
        MARAS_LOG_INFO(
            "[DawnguardVampireSpousePatch] Patched DLC1RV06 ({:08X}) in memory: repeatable={}, allowReserved={}, "
            "removedVoiceFilter={}, spouseAliasMarried={}, spouseAliasNotTurned={}, thankInfosPatched={}, "
            "vampireSpells={}/{}",
            dlc1Rv06Quest_->GetFormID(), patchedRepeatable, enabledAllowReserved, removedVoiceFilter,
            patchedAliasMarried, patchedAliasNotTurned, patchedThankInfos, resolvedSpells, kVampireSpellSpecs.size());
        return true;
    }

    void DawnguardVampireSpousePatch::Revert() noexcept {
        // Safe during SKSE RevertCallback: clear only transient C++ session state.
        // Static TESNPC keywords added during the prior session remain recorded in appliedKeywords_
        // and are stripped safely on the main thread at the start of OnPostLoadGame().
        std::lock_guard lock(mutex_);
        activeSpouseFormId_ = 0;
        pendingTurnedSpouses_.clear();
    }

    void DawnguardVampireSpousePatch::RemoveSessionAppliedKeywords() {
        std::vector<AppliedBaseKeyword> toRemove;
        {
            std::lock_guard lock(mutex_);
            toRemove.swap(appliedKeywords_);
        }

        for (const auto& entry : toRemove) {
            if (entry.baseFormID == 0 || !entry.keyword || IsDynamicFormID(entry.baseFormID)) {
                continue;
            }
            auto* base = RE::TESForm::LookupByID<RE::TESNPC>(entry.baseFormID);
            if (!base || base->IsDeleted()) {
                continue;
            }
            if (base->HasKeyword(entry.keyword)) {
                (void)base->RemoveKeyword(entry.keyword);
            }
        }
    }

    RE::FormID DawnguardVampireSpousePatch::ResolveCurrentQuestSpouseFormID() const {
        if (!dlc1Rv06Quest_) {
            return 0;
        }
        const auto handle = dlc1Rv06Quest_->GetAliasedRef(spouseAliasId_);
        if (!handle) {
            return 0;
        }
        if (auto ref = handle.get(); ref && !ref->IsDeleted()) {
            return ref->GetFormID();
        }
        return 0;
    }

    void DawnguardVampireSpousePatch::OnPostLoadGame(bool isNewGame) {
        if (!initialized_) {
            return;
        }

        RemoveSessionAppliedKeywords();

        if (isNewGame) {
            std::lock_guard lock(mutex_);
            activeSpouseFormId_ = 0;
            pendingTurnedSpouses_.clear();
            return;
        }

        if (dlc1Rv06Quest_ && dlc1Rv06Quest_->IsRunning()) {
            const RE::FormID runningSpouseId = ResolveCurrentQuestSpouseFormID();
            if (runningSpouseId != 0) {
                std::lock_guard lock(mutex_);
                activeSpouseFormId_ = runningSpouseId;
            }
        }

        if (!playerTurnedVampireFaction_) {
            return;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->relationships) {
            return;
        }

        std::vector<RE::FormID> playerLinkedActors;
        for (const auto& pairKey : snap->relationships->GetAdjacentPairs(Foundation::ActorId::Player())) {
            const auto other = pairKey.Other(Foundation::ActorId::Player());
            if (!other.IsNull() && !other.IsPlayer() && !other.IsSyntheticChild()) {
                playerLinkedActors.push_back(other.raw());
            }
        }

        for (const RE::FormID actorId : playerLinkedActors) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(actorId);
            if (!actor || actor->IsDeleted()) {
                continue;
            }
            if (actor->IsInFaction(playerTurnedVampireFaction_)) {
                EnsureVampireKeywordsOnActor(actor);
            }
        }
    }

    void DawnguardVampireSpousePatch::OnActorLoaded(RE::Actor* actor) {
        if (!initialized_ || !actor || actor->IsDeleted()) {
            return;
        }

        const RE::FormID actorId = actor->GetFormID();
        bool wasPending = false;
        {
            std::lock_guard lock(mutex_);
            wasPending = (pendingTurnedSpouses_.erase(actorId) > 0);
        }

        if (wasPending) {
            ApplyVampireTransformationToActor(actor);
            return;
        }

        if (playerTurnedVampireFaction_ && actor->IsInFaction(playerTurnedVampireFaction_)) {
            const auto snap = State::WorldStore::GetSingleton().Snapshot();
            if (snap && snap->relationships &&
                snap->relationships->GetStatus(Foundation::ActorId{ actorId }, Foundation::ActorId::Player()) !=
                    State::RelationshipStatus::Unknown) {
                EnsureVampireKeywordsOnActor(actor);
            }
        }
    }

    RE::BSEventNotifyControl DawnguardVampireSpousePatch::ProcessEvent(
        const RE::TESQuestStageEvent* event,
        RE::BSTEventSource<RE::TESQuestStageEvent>*) {
        if (!initialized_ || !event || !dlc1Rv06Quest_ || event->formID != dlc1Rv06Quest_->GetFormID()) {
            return RE::BSEventNotifyControl::kContinue;
        }

        const RE::FormID liveSpouseId = ResolveCurrentQuestSpouseFormID();
        const std::uint16_t stage = event->stage;

        if (stage == kDlc1Rv06CompletedStage) {
            RE::FormID targetSpouseId = liveSpouseId;
            {
                std::lock_guard lock(mutex_);
                if (targetSpouseId == 0) {
                    targetSpouseId = activeSpouseFormId_;
                }
                activeSpouseFormId_ = 0;
            }

            if (targetSpouseId != 0) {
                const SessionEpoch expectedEpoch = GetSessionEpoch();
                AddEpochTask(expectedEpoch, "DawnguardVampireSpousePatch::OnDlc1Rv06Completed",
                             [this, targetSpouseId, expectedEpoch]() {
                                 std::lock_guard papyrusLock(GetPapyrusMutex());
                                 if (!IsSessionEpochCurrent(expectedEpoch)) {
                                     return;
                                 }
                                 ApplyVampireTransformationToSpouse(targetSpouseId);
                             });
            } else {
                MARAS_LOG_WARN(
                    "[DawnguardVampireSpousePatch] DLC1RV06 reached stage 255 without a resolved Spouse alias");
            }
        } else if (stage == kDlc1Rv06FailedStage) {
            std::lock_guard lock(mutex_);
            activeSpouseFormId_ = 0;
        } else if (liveSpouseId != 0) {
            std::lock_guard lock(mutex_);
            activeSpouseFormId_ = liveSpouseId;
        }

        return RE::BSEventNotifyControl::kContinue;
    }

    void DawnguardVampireSpousePatch::ApplyVampireTransformationToSpouse(RE::FormID spouseFormID) {
        if (spouseFormID == 0) {
            return;
        }
        auto* actor = RE::TESForm::LookupByID<RE::Actor>(spouseFormID);
        if (!actor || actor->IsDeleted()) {
            std::lock_guard lock(mutex_);
            pendingTurnedSpouses_.insert(spouseFormID);
            MARAS_LOG_DEBUG(
                "[DawnguardVampireSpousePatch] Deferred vampire spells/keywords for unloaded spouse {:08X}",
                spouseFormID);
            return;
        }
        ApplyVampireTransformationToActor(actor);
    }

    void DawnguardVampireSpousePatch::ApplyVampireTransformationToActor(RE::Actor* actor) {
        if (!actor || actor->IsDeleted()) {
            return;
        }

        if (playerTurnedVampireFaction_ && !actor->IsInFaction(playerTurnedVampireFaction_)) {
            Utils::AddToFaction(actor, playerTurnedVampireFaction_, 0);
        }

        std::size_t addedSpells = 0;
        for (auto* spell : vampireSpells_) {
            if (spell && !actor->HasSpell(spell)) {
                actor->AddSpell(spell);
                ++addedSpells;
            }
        }

        EnsureVampireKeywordsOnActor(actor);

        MARAS_LOG_INFO(
            "[DawnguardVampireSpousePatch] Finalized Dawnguard vampire transformation for spouse {} ({:08X}): "
            "addedSpells={}",
            actor->GetName() ? actor->GetName() : "Unknown", actor->GetFormID(), addedSpells);
    }

    void DawnguardVampireSpousePatch::EnsureVampireKeywordsOnActor(RE::Actor* actor) {
        if (!actor || actor->IsDeleted()) {
            return;
        }
        auto* base = actor->GetActorBase();
        if (!base || base->IsDeleted()) {
            return;
        }

        const RE::FormID baseId = base->GetFormID();
        auto addTrackedKeyword = [&](RE::BGSKeyword* kw) {
            if (!kw || base->HasKeyword(kw)) {
                return;
            }
            if (base->AddKeyword(kw)) {
                if (!IsDynamicFormID(baseId)) {
                    std::lock_guard lock(mutex_);
                    const bool alreadyRecorded = std::any_of(
                        appliedKeywords_.begin(), appliedKeywords_.end(),
                        [baseId, kw](const AppliedBaseKeyword& e) {
                            return e.baseFormID == baseId && e.keyword == kw;
                        });
                    if (!alreadyRecorded) {
                        appliedKeywords_.push_back(AppliedBaseKeyword{ baseId, kw });
                    }
                }
            }
        };

        addTrackedKeyword(actorTypeUndeadKeyword_);
        addTrackedKeyword(vampireKeyword_);
    }

}  // namespace MARAS::Engine
