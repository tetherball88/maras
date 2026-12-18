#include "maras/app/PersonalHistoryRecorder.h"

#include "maras/engine/ActorService.h"
#include "maras/foundation/DomainEnums.h"
#include "maras/foundation/StringUtils.h"
#include "maras/foundation/StrongIds.h"
#include "maras/state/SessionEpoch.h"
#include "maras/state/WorldStore.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace MARAS::App {

    namespace {

        [[nodiscard]] bool IsTrackedOrPlayerActor(const State::WorldStateSnapshot& snap, RE::FormID rawId) noexcept {
            if (rawId == 0 || rawId == Foundation::kUnknownFatherRawId) {
                return false;
            }
            if (rawId == Foundation::kPlayerRefRawId) {
                return true;
            }
            if (snap.actors && snap.actors->Find(State::RefId{ rawId }) != nullptr) {
                return true;
            }
            if (snap.lineage && snap.lineage->FindChild(State::ChildId{ rawId }) != nullptr) {
                return true;
            }
            if (snap.relationships && !snap.relationships->GetAdjacentPairs(State::ActorId{ rawId }).empty()) {
                return true;
            }
            return false;
        }

        [[nodiscard]] bool IsPairUndiscoveredSecretAffair(
            const State::WorldStateSnapshot& snap,
            State::ActorId a,
            State::ActorId b) noexcept {
            if (!snap.affairs || a.IsNull() || b.IsNull() || a == b) {
                return false;
            }
            auto hasSecret = [&](State::ActorId cheater, State::ActorId paramour) {
                for (const auto& rec : snap.affairs->GetByCheater(cheater)) {
                    if (rec.paramour == paramour &&
                        rec.isSecret &&
                        rec.affairStatus != Foundation::AffairStatus::Allowed &&
                        rec.affairStatus != Foundation::AffairStatus::EndedConfronted) {
                        return true;
                    }
                }
                return false;
            };
            return hasSecret(a, b) || hasSecret(b, a);
        }

        [[nodiscard]] std::string TruncateUtf8Safe(std::string_view input, std::size_t maxBytes) {
            if (input.size() <= maxBytes) {
                return std::string(input);
            }
            std::size_t len = maxBytes;
            // Avoid slicing in the middle of a multi-byte UTF-8 continuation byte
            while (len > 0 && (static_cast<unsigned char>(input[len]) & 0xC0u) == 0x80u) {
                --len;
            }
            return std::string(input.substr(0, len));
        }

        [[nodiscard]] std::string NormalizeReasonCode(std::string_view raw) {
            std::string norm = Foundation::StringUtils::ToLowerStd(raw);
            if (norm.empty()) {
                return "direct";
            }
            return TruncateUtf8Safe(norm, State::PersonalHistoryTable::kMaxCodeLen);
        }

        void AppendChildMilestoneForFamily(
            RE::FormID childId,
            const State::ChildRecord* child,
            std::string_view milestoneCode,
            std::string_view detailText,
            std::string_view secondaryText,
            RE::FormID extraActorId,
            State::PersonalHistorySecrecy baseSecrecy) {
            const float currentDay = PersonalHistoryRecorder::GetCurrentGameDay();
            const std::string code = NormalizeReasonCode(milestoneCode);
            const std::string detail = TruncateUtf8Safe(detailText, State::PersonalHistoryTable::kMaxTextLen);
            const std::string secondary =
                TruncateUtf8Safe(secondaryText, State::PersonalHistoryTable::kMaxSecondaryTextLen);

            std::vector<State::ActorId> recipients;
            std::unordered_set<std::uint32_t> seen;
            auto addRecipient = [&](RE::FormID rawId) {
                if (rawId != 0 && rawId != Foundation::kUnknownFatherRawId && seen.insert(rawId).second) {
                    recipients.emplace_back(rawId);
                }
            };

            addRecipient(childId);
            if (child) {
                addRecipient(child->guardians.slotA.raw());
                addRecipient(child->guardians.slotB.raw());
                addRecipient(child->bioMother.raw());
                addRecipient(child->presumedFather.raw());
                if (!child->bioFather.IsNull() && !child->bioFather.IsUnknownFather()) {
                    addRecipient(child->bioFather.raw());
                }
            }
            if (extraActorId != 0) {
                addRecipient(extraActorId);
            }

            State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
                auto& table = ws.personalHistory.Write();
                for (const State::ActorId recipient : recipients) {
                    State::PersonalHistoryEntry entry{};
                    entry.kind = State::PersonalHistoryKind::ChildMilestone;
                    entry.secrecy = baseSecrecy;
                    entry.gameDay = currentDay;
                    entry.relatedActor = State::ActorId{ childId };
                    entry.code = code;
                    entry.text = detail;
                    entry.secondaryText = secondary;

                    if (child &&
                        recipient != State::ActorId{ childId } &&
                        recipient == child->bioFather &&
                        recipient != child->bioMother &&
                        !child->guardians.HasGuardian(recipient) &&
                        child->paternitySecret.HasActiveSecret() &&
                        !child->paternitySecret.discovered) {
                        entry.secrecy = State::PersonalHistorySecrecy::SecretPaternity;
                    }

                    table.Append(recipient, std::move(entry));
                }
            });
        }

    }  // namespace

    float PersonalHistoryRecorder::GetCurrentGameDay() noexcept {
        if (auto* cal = RE::Calendar::GetSingleton()) {
            return cal->GetDaysPassed();
        }
        return 0.0f;
    }

    void PersonalHistoryRecorder::RecordAffectionDelta(
        RE::FormID npcId,
        float delta,
        std::string_view reason,
        std::int16_t resultingScore,
        RE::FormID relatedActorId,
        State::PersonalHistorySecrecy secrecyOverride,
        std::string_view detailText) {
        if (State::IsLegacyMigrationActive() ||
            npcId == 0 ||
            npcId == Foundation::kPlayerRefRawId ||
            npcId == Foundation::kUnknownFatherRawId ||
            Foundation::IsSyntheticChildRawId(npcId)) {
            return;
        }
        if (std::abs(delta) < 0.01f) {
            return;
        }

        const float currentDay = GetCurrentGameDay();
        const std::string code = NormalizeReasonCode(reason);
        State::PersonalHistorySecrecy secrecy = secrecyOverride;
        State::ActorId relActor{ relatedActorId };

        // Auto-detect pregnancy secrecy when pregnancy_conceived/pregnancy_lost affection fires
        if (secrecy == State::PersonalHistorySecrecy::Public &&
            (code.find("pregnancy") != std::string::npos)) {
            const auto snap = State::WorldStore::GetSingleton().Snapshot();
            if (snap && snap->lineage) {
                for (const auto& [cid, child] : snap->lineage->AllChildren()) {
                    if (child.stage == Foundation::ChildStage::Unborn &&
                        child.paternitySecret.isPregnancySecretForPartner &&
                        !child.paternitySecret.discovered &&
                        !child.paternitySecret.discoveredByPartner &&
                        (child.bioMother.raw() == npcId ||
                         child.bioFather.raw() == npcId ||
                         child.presumedFather.raw() == npcId)) {
                        secrecy = State::PersonalHistorySecrecy::SecretPregnancy;
                        relActor = cid.AsActorId();
                        break;
                    }
                }
            }
        }

        State::PersonalHistoryEntry entry{};
        entry.kind = State::PersonalHistoryKind::AffectionChange;
        entry.secrecy = secrecy;
        entry.gameDay = currentDay;
        entry.relatedActor = relActor;
        entry.delta = delta;
        entry.resultingScore = resultingScore;
        entry.code = code;
        if (!detailText.empty()) {
            entry.text = TruncateUtf8Safe(detailText, State::PersonalHistoryTable::kMaxTextLen);
        }

        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            ws.personalHistory.Write().Append(State::ActorId{ npcId }, std::move(entry));
        });
    }

    void PersonalHistoryRecorder::RecordLifeEvent(
        RE::FormID subjectId,
        std::string_view code,
        RE::FormID relatedActorId,
        std::string_view detailText,
        std::string_view secondaryText,
        State::PersonalHistorySecrecy secrecyOverride) {
        if (State::IsLegacyMigrationActive() ||
            subjectId == 0 ||
            subjectId == Foundation::kUnknownFatherRawId ||
            code.empty()) {
            return;
        }

        State::PersonalHistoryEntry entry{};
        entry.kind = State::PersonalHistoryKind::LifeEvent;
        entry.secrecy = secrecyOverride;
        entry.gameDay = GetCurrentGameDay();
        if (relatedActorId != 0 && relatedActorId != Foundation::kUnknownFatherRawId) {
            entry.relatedActor = State::ActorId{ relatedActorId };
        }
        entry.code = NormalizeReasonCode(code);
        entry.text = TruncateUtf8Safe(detailText, State::PersonalHistoryTable::kMaxTextLen);
        entry.secondaryText = TruncateUtf8Safe(secondaryText, State::PersonalHistoryTable::kMaxSecondaryTextLen);

        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            ws.personalHistory.Write().Append(State::ActorId{ subjectId }, std::move(entry));
        });
    }

    void PersonalHistoryRecorder::RecordLifeEventPair(
        RE::FormID actorA,
        std::string_view codeA,
        std::string_view detailA,
        RE::FormID actorB,
        std::string_view codeB,
        std::string_view detailB,
        State::PersonalHistorySecrecy secrecyOverride) {
        if (State::IsLegacyMigrationActive()) {
            return;
        }
        const bool validA = (actorA != 0 && actorA != Foundation::kUnknownFatherRawId && !codeA.empty());
        const bool validB = (actorB != 0 && actorB != Foundation::kUnknownFatherRawId && !codeB.empty() && actorB != actorA);
        if (!validA && !validB) {
            return;
        }

        const float currentDay = GetCurrentGameDay();
        auto makeEntry = [&](std::string_view code, RE::FormID relatedId, std::string_view detail) {
            State::PersonalHistoryEntry e{};
            e.kind = State::PersonalHistoryKind::LifeEvent;
            e.secrecy = secrecyOverride;
            e.gameDay = currentDay;
            if (relatedId != 0 && relatedId != Foundation::kUnknownFatherRawId) {
                e.relatedActor = State::ActorId{ relatedId };
            }
            e.code = NormalizeReasonCode(code);
            e.text = TruncateUtf8Safe(detail, State::PersonalHistoryTable::kMaxTextLen);
            return e;
        };

        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            auto& table = ws.personalHistory.Write();
            if (validA) {
                table.Append(State::ActorId{ actorA }, makeEntry(codeA, actorB, detailA));
            }
            if (validB) {
                table.Append(State::ActorId{ actorB }, makeEntry(codeB, actorA, detailB));
            }
        });
    }

    void PersonalHistoryRecorder::RecordRomanticMoment(
        RE::FormID npcId,
        std::string_view framework,
        std::string_view locationName) {
        if (State::IsLegacyMigrationActive() ||
            npcId == 0 ||
            npcId == Foundation::kPlayerRefRawId ||
            npcId == Foundation::kUnknownFatherRawId ||
            Foundation::IsSyntheticChildRawId(npcId)) {
            return;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        const bool isSecret =
            snap && IsPairUndiscoveredSecretAffair(*snap, State::ActorId::Player(), State::ActorId{ npcId });
        const State::PersonalHistorySecrecy secrecy =
            isSecret ? State::PersonalHistorySecrecy::SecretAffair : State::PersonalHistorySecrecy::Public;
        const float currentDay = GetCurrentGameDay();
        const std::string fwCode = NormalizeReasonCode(framework.empty() ? "awww" : framework);
        const std::string locText = TruncateUtf8Safe(locationName, State::PersonalHistoryTable::kMaxTextLen);

        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            auto& table = ws.personalHistory.Write();
            State::PersonalHistoryEntry forNpc{};
            forNpc.kind = State::PersonalHistoryKind::IntimateScene;
            forNpc.secrecy = secrecy;
            forNpc.gameDay = currentDay;
            forNpc.relatedActor = State::ActorId::Player();
            forNpc.code = fwCode;
            forNpc.text = locText;
            table.Append(State::ActorId{ npcId }, std::move(forNpc));

            State::PersonalHistoryEntry forPlayer{};
            forPlayer.kind = State::PersonalHistoryKind::IntimateScene;
            forPlayer.secrecy = secrecy;
            forPlayer.gameDay = currentDay;
            forPlayer.relatedActor = State::ActorId{ npcId };
            forPlayer.code = fwCode;
            forPlayer.text = locText;
            table.Append(State::ActorId::Player(), std::move(forPlayer));
        });
    }

    void PersonalHistoryRecorder::RecordAdultBereavement(
        RE::FormID deceasedId,
        const State::WorldStateSnapshot& preSnap) {
        if (State::IsLegacyMigrationActive() || deceasedId == 0 || deceasedId == Foundation::kPlayerRefRawId) {
            return;
        }

        const float currentDay = GetCurrentGameDay();
        const State::ActorId deadActor{ deceasedId };
        const std::string deadName = ActorSvc::GetName(deceasedId);

        struct PendingBereavement {
            State::ActorId recipient{};
            State::PersonalHistoryKind kind{ State::PersonalHistoryKind::LifeEvent };
            State::PersonalHistorySecrecy secrecy{ State::PersonalHistorySecrecy::Public };
            std::string code{};
        };
        std::vector<PendingBereavement> pending;
        std::unordered_set<RE::FormID> notifiedPartners;

        // 1. Surviving active romantic partners (Married -> widowed, Engaged/Dating/Lover -> partner_deceased)
        if (preSnap.relationships) {
            for (const auto& [partnerId, status] : preSnap.relationships->GetActivePartners(deadActor)) {
                if (partnerId.IsNull() || partnerId == deadActor || !notifiedPartners.insert(partnerId.raw()).second) {
                    continue;
                }
                const bool isSecret = IsPairUndiscoveredSecretAffair(preSnap, deadActor, partnerId);
                pending.push_back(PendingBereavement{
                    .recipient = partnerId,
                    .kind = State::PersonalHistoryKind::LifeEvent,
                    .secrecy = isSecret ? State::PersonalHistorySecrecy::SecretAffair
                                        : State::PersonalHistorySecrecy::Public,
                    .code = (status == Foundation::RelationshipStatus::Married) ? "widowed" : "partner_deceased",
                });
            }
        }

        // 2. Surviving children of the deceased adult (custodial or bio)
        if (preSnap.lineage) {
            for (const auto& [cid, child] : preSnap.lineage->AllChildren()) {
                if (cid.IsNull() || child.stage == Foundation::ChildStage::Unborn) {
                    continue;
                }
                const bool isGuardianOrMother =
                    child.guardians.HasGuardian(deadActor) || child.bioMother == deadActor;
                const bool isPresumed = (child.presumedFather == deadActor);
                const bool isSecretBioOnly =
                    !isGuardianOrMother && !isPresumed && child.bioFather == deadActor &&
                    child.paternitySecret.HasActiveSecret() && !child.paternitySecret.discovered;
                const bool isKnownBioFather = !isSecretBioOnly && child.bioFather == deadActor;

                if (!isGuardianOrMother && !isPresumed && !isKnownBioFather && !isSecretBioOnly) {
                    continue;
                }
                pending.push_back(PendingBereavement{
                    .recipient = cid.AsActorId(),
                    .kind = State::PersonalHistoryKind::ChildMilestone,
                    .secrecy = isSecretBioOnly ? State::PersonalHistorySecrecy::SecretPaternity
                                               : State::PersonalHistorySecrecy::Public,
                    .code = "parent_deceased",
                });
            }
        }

        if (pending.empty()) {
            return;
        }

        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            auto& table = ws.personalHistory.Write();
            for (auto& item : pending) {
                State::PersonalHistoryEntry e{};
                e.kind = item.kind;
                e.secrecy = item.secrecy;
                e.gameDay = currentDay;
                e.relatedActor = deadActor;
                e.code = std::move(item.code);
                e.text = deadName;
                table.Append(item.recipient, std::move(e));
            }
        });
    }

    void PersonalHistoryRecorder::RecordChildDeceased(
        const State::ChildRecord& preDeathChild,
        std::string_view resolvedName) {
        if (State::IsLegacyMigrationActive() || preDeathChild.childId.IsNull()) {
            return;
        }
        AppendChildMilestoneForFamily(
            preDeathChild.childId.raw(),
            &preDeathChild,
            State::PersonalHistoryCodes::kChildDeceased,
            resolvedName,
            {},
            0,
            State::PersonalHistorySecrecy::Public);
    }

    void PersonalHistoryRecorder::RecordChildMilestone(
        RE::FormID childId,
        std::string_view milestoneCode,
        std::string_view detailText,
        std::string_view secondaryText,
        RE::FormID extraActorId,
        State::PersonalHistorySecrecy secrecyOverride) {
        if (State::IsLegacyMigrationActive() || childId == 0 || milestoneCode.empty()) {
            return;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap || !snap->lineage) {
            return;
        }

        const auto* child = snap->lineage->FindChild(State::ChildId{ childId });
        State::PersonalHistorySecrecy baseSecrecy = secrecyOverride;
        if (child && baseSecrecy == State::PersonalHistorySecrecy::Public) {
            const std::string code = NormalizeReasonCode(milestoneCode);
            if (code == "expecting" &&
                child->paternitySecret.isPregnancySecretForPartner &&
                !child->paternitySecret.discovered &&
                !child->paternitySecret.discoveredByPartner) {
                baseSecrecy = State::PersonalHistorySecrecy::SecretPregnancy;
            }
        }

        AppendChildMilestoneForFamily(
            childId, child, milestoneCode, detailText, secondaryText, extraActorId, baseSecrecy);
    }

    void PersonalHistoryRecorder::RecordChildCustodyChange(
        RE::FormID childId,
        RE::FormID guardianA,
        RE::FormID guardianB,
        RE::FormID removedOrDeceasedParent,
        std::string_view eventType,
        std::string_view reason,
        RE::FormID prevGuardianA,
        RE::FormID prevGuardianB,
        bool hasPrevGuardians) {
        if (State::IsLegacyMigrationActive() || childId == 0) {
            return;
        }

        const float currentDay = GetCurrentGameDay();
        const std::string evNorm = NormalizeReasonCode(eventType);
        const std::string reasonNorm = NormalizeReasonCode(reason);
        const bool isInherited = (evNorm == "inherited");
        const bool isDivorce = (evNorm == "custody_divorce" || reasonNorm == "divorce");

        auto resolveName = [](RE::FormID id) -> std::string {
            if (id == 0 || id == Foundation::kUnknownFatherRawId) {
                return {};
            }
            if (id == Foundation::kPlayerRefRawId) {
                if (auto* p = RE::PlayerCharacter::GetSingleton();
                    p && p->GetDisplayFullName() && p->GetDisplayFullName()[0] != '\0') {
                    return p->GetDisplayFullName();
                }
                return "Player";
            }
            return ActorSvc::GetName(id);
        };

        std::string guardianLabel;
        const std::string nameA = resolveName(guardianA);
        const std::string nameB = (guardianB != 0 && guardianB != guardianA) ? resolveName(guardianB) : "";
        if (!nameA.empty() && !nameB.empty()) {
            guardianLabel = nameA + " & " + nameB;
        } else if (!nameA.empty()) {
            guardianLabel = nameA;
        } else if (!nameB.empty()) {
            guardianLabel = nameB;
        }

        struct PendingCustodyEntry {
            State::ActorId recipient{};
            std::string code{};
            std::string text{};
        };
        std::vector<PendingCustodyEntry> pending;
        std::unordered_set<RE::FormID> seen;

        auto pushUnique = [&](RE::FormID id, std::string code, std::string text) {
            if (id != 0 && id != Foundation::kUnknownFatherRawId && seen.insert(id).second) {
                pending.push_back(PendingCustodyEntry{
                    .recipient = State::ActorId{ id },
                    .code = std::move(code),
                    .text = TruncateUtf8Safe(text, State::PersonalHistoryTable::kMaxTextLen),
                });
            }
        };

        auto isCurrentGuardian = [&](RE::FormID id) -> bool {
            return id != 0 && (id == guardianA || id == guardianB);
        };
        auto wasPrevGuardian = [&](RE::FormID id) -> bool {
            return hasPrevGuardians && id != 0 && (id == prevGuardianA || id == prevGuardianB);
        };

        // 1. Child entry: shows who now cares for them (or orphaned if no guardians remain)
        if (guardianA == 0 && guardianB == 0) {
            pushUnique(childId, "child_orphaned", reasonNorm);
        } else {
            pushUnique(childId, "custody_transferred", guardianLabel);
        }

        // 2. Current guardians:
        //    - Newly added guardians get custody_inherited (on death) or custody_gained.
        //    - Pre-existing guardians only get custody_retained_divorce on divorce; they never get
        //      a spurious "Gained custody" / "Inherited guardianship" entry when a co-guardian joins or dies.
        auto recordCurrentGuardian = [&](RE::FormID gId) {
            if (gId == 0) {
                return;
            }
            if (hasPrevGuardians) {
                if (!wasPrevGuardian(gId)) {
                    pushUnique(gId, isInherited ? "custody_inherited" : "custody_gained", reasonNorm);
                } else if (isDivorce) {
                    pushUnique(gId, "custody_retained_divorce", reasonNorm);
                }
            } else {
                const std::string fallbackCode = isInherited
                    ? "custody_inherited"
                    : (isDivorce ? "custody_retained_divorce" : "custody_gained");
                pushUnique(gId, fallbackCode, reasonNorm);
            }
        };
        recordCurrentGuardian(guardianA);
        if (guardianB != guardianA) {
            recordCurrentGuardian(guardianB);
        }

        // 3. Removed guardians (excluding the deceased parent on death-inheritance): lost custody
        auto recordRemovedGuardian = [&](RE::FormID rId) {
            if (rId == 0 || isCurrentGuardian(rId)) {
                return;
            }
            if (isInherited && rId == removedOrDeceasedParent) {
                return;
            }
            pushUnique(
                rId,
                isDivorce ? "custody_lost_divorce" : "custody_lost",
                guardianLabel);
        };
        if (hasPrevGuardians) {
            recordRemovedGuardian(prevGuardianA);
            if (prevGuardianB != prevGuardianA) {
                recordRemovedGuardian(prevGuardianB);
            }
        }
        recordRemovedGuardian(removedOrDeceasedParent);

        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            auto& table = ws.personalHistory.Write();
            for (auto& item : pending) {
                State::PersonalHistoryEntry entry{};
                entry.kind = State::PersonalHistoryKind::ChildMilestone;
                entry.secrecy = State::PersonalHistorySecrecy::Public;
                entry.gameDay = currentDay;
                entry.relatedActor = State::ActorId{ childId };
                entry.code = std::move(item.code);
                entry.text = std::move(item.text);
                table.Append(item.recipient, std::move(entry));
            }
        });
    }

    void PersonalHistoryRecorder::RecordIntimateScene(const IntimateSceneHistoryInfo& info) {
        if (State::IsLegacyMigrationActive() || !info.hadSex) {
            return;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        if (!snap) {
            return;
        }

        // Build deduplicated unordered pairs from sexualPairs (or fallback to allActorIds pairs if empty)
        std::vector<std::pair<RE::FormID, RE::FormID>> pairs;
        auto addPair = [&](RE::FormID a, RE::FormID b) {
            if (a == 0 || b == 0 || a == b) {
                return;
            }
            const auto lo = std::min(a, b);
            const auto hi = std::max(a, b);
            for (const auto& existing : pairs) {
                if (existing.first == lo && existing.second == hi) {
                    return;
                }
            }
            pairs.emplace_back(lo, hi);
        };

        if (!info.sexualPairs.empty()) {
            for (const auto& [a, b] : info.sexualPairs) {
                addPair(a, b);
            }
        } else {
            for (std::size_t i = 0; i < info.allActorIds.size(); ++i) {
                for (std::size_t j = i + 1; j < info.allActorIds.size(); ++j) {
                    addPair(info.allActorIds[i], info.allActorIds[j]);
                }
            }
        }

        if (pairs.empty()) {
            return;
        }

        const float currentDay = GetCurrentGameDay();
        const std::string fwCode = NormalizeReasonCode(info.framework.empty() ? "intimate" : info.framework);
        const std::string locText = TruncateUtf8Safe(info.locationName, State::PersonalHistoryTable::kMaxTextLen);

        struct PendingSceneEntry {
            State::ActorId subject{};
            State::PersonalHistoryEntry entry{};
        };
        std::vector<PendingSceneEntry> toAppend;

        auto isNonConsentVictim = [&](RE::FormID id) noexcept {
            return id != 0 &&
                   std::find(info.victimActorIds.begin(), info.victimActorIds.end(), id) !=
                       info.victimActorIds.end();
        };

        for (const auto& [rawA, rawB] : pairs) {
            if (isNonConsentVictim(rawA) || isNonConsentVictim(rawB)) {
                continue;
            }
            const bool trackA = IsTrackedOrPlayerActor(*snap, rawA);
            const bool trackB = IsTrackedOrPlayerActor(*snap, rawB);
            if (!trackA && !trackB) {
                continue;
            }

            const State::ActorId idA{ rawA };
            const State::ActorId idB{ rawB };
            const bool isSecret = IsPairUndiscoveredSecretAffair(*snap, idA, idB);
            const State::PersonalHistorySecrecy secrecy =
                isSecret ? State::PersonalHistorySecrecy::SecretAffair : State::PersonalHistorySecrecy::Public;

            if (trackA) {
                State::PersonalHistoryEntry e{};
                e.kind = State::PersonalHistoryKind::IntimateScene;
                e.secrecy = secrecy;
                e.gameDay = currentDay;
                e.relatedActor = idB;
                e.code = fwCode;
                e.text = locText;
                toAppend.push_back(PendingSceneEntry{ idA, std::move(e) });
            }
            if (trackB) {
                State::PersonalHistoryEntry e{};
                e.kind = State::PersonalHistoryKind::IntimateScene;
                e.secrecy = secrecy;
                e.gameDay = currentDay;
                e.relatedActor = idA;
                e.code = fwCode;
                e.text = locText;
                toAppend.push_back(PendingSceneEntry{ idB, std::move(e) });
            }
        }

        if (toAppend.empty()) {
            return;
        }

        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            auto& table = ws.personalHistory.Write();
            for (auto& item : toAppend) {
                table.Append(item.subject, std::move(item.entry));
            }
        });
    }

    void PersonalHistoryRecorder::RecordMarasMemory(
        RE::FormID actorId,
        std::string_view content,
        std::string_view memoryType,
        std::string_view emotion,
        std::string_view location,
        std::span<const std::uint32_t> relatedActors,
        State::PersonalHistorySecrecy secrecyOverride,
        RE::FormID secrecyRefId) {
        if (State::IsLegacyMigrationActive() ||
            actorId == 0 ||
            actorId == Foundation::kPlayerRefRawId ||
            content.empty()) {
            return;
        }

        const auto snap = State::WorldStore::GetSingleton().Snapshot();
        State::PersonalHistorySecrecy secrecy = secrecyOverride;
        State::ActorId relActor{ secrecyRefId };

        if (relActor.IsNull()) {
            for (const std::uint32_t rId : relatedActors) {
                if (rId != 0 && rId != actorId && rId != Foundation::kUnknownFatherRawId) {
                    relActor = State::ActorId{ rId };
                    break;
                }
            }
        }

        // Defense-in-depth secrecy upgrade if related actors involve an active secret affair or secret pregnancy
        if (snap && secrecy == State::PersonalHistorySecrecy::Public) {
            const State::ActorId subjectId{ actorId };
            for (const std::uint32_t rId : relatedActors) {
                if (rId == 0 || rId == actorId) {
                    continue;
                }
                const State::ActorId otherId{ rId };
                if (IsPairUndiscoveredSecretAffair(*snap, subjectId, otherId)) {
                    secrecy = State::PersonalHistorySecrecy::SecretAffair;
                    relActor = otherId;
                    break;
                }
                if (snap->lineage) {
                    if (const auto* child = snap->lineage->FindChild(State::ChildId{ rId })) {
                        if (child->stage == Foundation::ChildStage::Unborn &&
                            child->paternitySecret.isPregnancySecretForPartner &&
                            !child->paternitySecret.discovered &&
                            !child->paternitySecret.discoveredByPartner) {
                            secrecy = State::PersonalHistorySecrecy::SecretPregnancy;
                            relActor = otherId;
                            break;
                        }
                        if (child->paternitySecret.HasActiveSecret() && !child->paternitySecret.discovered) {
                            secrecy = State::PersonalHistorySecrecy::SecretPaternity;
                            relActor = otherId;
                            break;
                        }
                    }
                }
            }
        }

        State::PersonalHistoryEntry entry{};
        entry.kind = State::PersonalHistoryKind::MarasMemory;
        entry.secrecy = secrecy;
        entry.gameDay = GetCurrentGameDay();
        entry.relatedActor = relActor;
        entry.code = NormalizeReasonCode(memoryType.empty() ? "relationship" : memoryType);
        entry.text = TruncateUtf8Safe(content, State::PersonalHistoryTable::kMaxTextLen);
        // Pack emotion and location into secondaryText ("emotion|location") so UI can render both cleanly
        std::string sec;
        if (!emotion.empty()) {
            sec.append(emotion);
        }
        if (!location.empty()) {
            sec.push_back('|');
            sec.append(location);
        }
        entry.secondaryText = TruncateUtf8Safe(sec, State::PersonalHistoryTable::kMaxSecondaryTextLen);

        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            ws.personalHistory.Write().Append(State::ActorId{ actorId }, std::move(entry));
        });
    }

    void PersonalHistoryRecorder::RemapActorId(RE::FormID oldId, RE::FormID newId) {
        if (oldId == 0 || newId == 0 || oldId == newId) {
            return;
        }
        State::WorldStore::GetSingleton().Modify([&](State::WorldState& ws) {
            if (!ws.personalHistory->IsEmpty()) {
                ws.personalHistory.Write().RemapActorId(State::ActorId{ oldId }, State::ActorId{ newId });
            }
        });
    }

}  // namespace MARAS::App
