#include "maras/domain/relationships/AwwwRules.h"

#include "maras/domain/relationships/AffectionEventRules.h"
#include "maras/domain/relationships/AffectionRules.h"
#include "maras/domain/relationships/RelationshipRules.h"
#include "maras/foundation/StringUtils.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <functional>

namespace MARAS::Domain::Relationships {

    namespace {

        constexpr std::string_view kRefuseFamilyWhat = "kisses lap";
        constexpr std::string_view kRefuseEstrangedWhat = "kisses actions";
        constexpr std::string_view kRefuseTroubledWhat = "kisses lap";

        constexpr std::string_view kLocRefuseFamily = "hud.awww_refuse_family";
        constexpr std::string_view kLocRefuseEstranged = "hud.awww_refuse_estranged";
        constexpr std::string_view kLocRefuseTroubled = "hud.awww_refuse_troubled";

        constexpr float kWeightFrench = 2.0f;
        constexpr float kWeightKiss = 1.5f;
        constexpr float kWeightLap = 1.5f;
        constexpr float kWeightPeck = 1.0f;
        constexpr float kWeightChin = 0.75f;
        constexpr float kWeightGentle = 0.5f;
        constexpr float kPenaltyPerRough = 0.75f;
        constexpr float kMinPositiveBase = 0.5f;
        constexpr float kMaxPositiveBase = 6.0f;
        constexpr float kMinimalPassiveDurationSeconds = 3.0f;
        constexpr float kMinimalPassiveBase = 1.0f;
        constexpr float kFightPenaltyBase = -5.0f;
        constexpr float kRoughScenePenaltyBase = -2.0f;

        [[nodiscard]] std::string_view TrimAscii(std::string_view s) noexcept {
            while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
                s.remove_prefix(1);
            }
            while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
                s.remove_suffix(1);
            }
            return s;
        }

        [[nodiscard]] int ParseNonNegInt(std::string_view val) noexcept {
            val = TrimAscii(val);
            if (val.empty()) {
                return 0;
            }
            int parsed = 0;
            const auto [ptr, ec] = std::from_chars(val.data(), val.data() + val.size(), parsed);
            if (ec != std::errc{} || ptr != val.data() + val.size() || parsed < 0) {
                return 0;
            }
            return parsed;
        }

        [[nodiscard]] bool ParseBoolFlag(std::string_view val) noexcept {
            val = TrimAscii(val);
            return val == "1" || Foundation::StringUtils::CaseInsensitiveEquals(val, "true");
        }

        void ForEachKeyValue(
            std::string_view strArg,
            const std::function<void(std::string_view key, std::string_view val)>& visitor) {
            std::size_t pos = 0;
            while (pos < strArg.size()) {
                const std::size_t next = strArg.find(';', pos);
                const std::string_view token =
                    (next == std::string_view::npos) ? strArg.substr(pos) : strArg.substr(pos, next - pos);
                const std::size_t eq = token.find('=');
                if (eq != std::string_view::npos) {
                    const std::string_view key = TrimAscii(token.substr(0, eq));
                    const std::string_view val = TrimAscii(token.substr(eq + 1));
                    if (!key.empty()) {
                        visitor(key, val);
                    }
                }
                if (next == std::string_view::npos) {
                    break;
                }
                pos = next + 1;
            }
        }

        [[nodiscard]] bool IsBlockedFamily(
            const State::WorldStateSnapshot& snap,
            ActorId actorId,
            bool isEngineFamilyWithPlayer,
            const State::IActorMetadataProvider* meta) noexcept {
            if (isEngineFamilyWithPlayer) {
                return true;
            }
            try {
                State::DefaultActorMetadataProvider fallbackMeta{};
                const auto& activeMeta = meta ? *meta : fallbackMeta;
                return AreMarasFamilyMembers(snap, activeMeta, actorId, ActorId::Player());
            } catch (...) {
                return false;
            }
        }

    }  // namespace

    AwwwTouchStartedEvent ParseAwwwTouchStartedArgs(std::string_view strArg, float numArg) {
        AwwwTouchStartedEvent out{};
        if (std::isfinite(numArg) && numArg > 0.0f) {
            out.countThisScene = static_cast<int>(std::lround(numArg));
        }

        ForEachKeyValue(strArg, [&](std::string_view key, std::string_view val) {
            if (Foundation::StringUtils::CaseInsensitiveEquals(key, "touch")) {
                out.touch = Foundation::StringUtils::ToLowerStd(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "rel")) {
                out.rel = Foundation::StringUtils::ToLowerStd(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "lover")) {
                out.lover = ParseBoolFlag(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "held")) {
                out.held = ParseBoolFlag(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "sit")) {
                out.sit = ParseBoolFlag(val);
            }
        });
        return out;
    }

    AwwwSceneEndedEvent ParseAwwwSceneEndedArgs(std::string_view strArg, float numArg) {
        AwwwSceneEndedEvent out{};
        if (std::isfinite(numArg) && numArg > 0.0f) {
            out.secondsTouched = numArg;
        }

        ForEachKeyValue(strArg, [&](std::string_view key, std::string_view val) {
            if (Foundation::StringUtils::CaseInsensitiveEquals(key, "end")) {
                out.endReason = Foundation::StringUtils::ToLowerStd(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "mood")) {
                out.mood = Foundation::StringUtils::ToLowerStd(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "rel")) {
                out.rel = Foundation::StringUtils::ToLowerStd(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "gentle")) {
                out.gentle = ParseNonNegInt(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "rough")) {
                out.rough = ParseNonNegInt(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "kisses")) {
                out.kisses = ParseNonNegInt(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "french")) {
                out.french = ParseNonNegInt(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "pecks")) {
                out.pecks = ParseNonNegInt(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "pokes")) {
                out.pokes = ParseNonNegInt(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "pinches")) {
                out.pinches = ParseNonNegInt(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "boops")) {
                out.boops = ParseNonNegInt(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "flicks")) {
                out.flicks = ParseNonNegInt(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "chin")) {
                out.chin = ParseNonNegInt(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "lap")) {
                out.lap = ParseNonNegInt(val);
            } else if (Foundation::StringUtils::CaseInsensitiveEquals(key, "asleep")) {
                out.asleep = ParseBoolFlag(val);
            }
        });
        return out;
    }

    bool IsAwwwRomanticTouch(std::string_view touch) noexcept {
        return Foundation::StringUtils::CaseInsensitiveEquals(touch, "kiss") ||
               Foundation::StringUtils::CaseInsensitiveEquals(touch, "french") ||
               Foundation::StringUtils::CaseInsensitiveEquals(touch, "peck") ||
               Foundation::StringUtils::CaseInsensitiveEquals(touch, "lap");
    }

    AwwwRefusalPlan ComputeAwwwRefusalPlan(
        const State::WorldStateSnapshot& snap,
        ActorId actorId,
        bool isEngineFamilyWithPlayer,
        const State::IActorMetadataProvider* meta) noexcept {
        AwwwRefusalPlan plan{};
        if (actorId.IsNull() || actorId.IsPlayer() || actorId.IsUnknownFather() || actorId.IsSyntheticChild()) {
            return plan;
        }

        if (IsBlockedFamily(snap, actorId, isEngineFamilyWithPlayer, meta)) {
            plan.mode = AwwwRefusalMode::BlockedFamily;
            plan.refuseWhat = kRefuseFamilyWhat;
            plan.reasonLocKey = kLocRefuseFamily;
            return plan;
        }

        if (!snap.relationships) {
            return plan;
        }

        const auto playerStatus = snap.relationships->GetStatus(actorId, ActorId::Player());
        if (!Foundation::IsActivePartnerStatus(playerStatus)) {
            return plan;
        }

        const int permAff = snap.affection
                                ? snap.affection->GetPermanent(actorId, kDefaultAffectionScore)
                                : kDefaultAffectionScore;
        const std::string_view threshold = GetAffectionThreshold(permAff);
        if (threshold == "estranged") {
            plan.mode = AwwwRefusalMode::Estranged;
            plan.refuseWhat = kRefuseEstrangedWhat;
            plan.reasonLocKey = kLocRefuseEstranged;
        } else if (threshold == "troubled") {
            plan.mode = AwwwRefusalMode::Troubled;
            plan.refuseWhat = kRefuseTroubledWhat;
            plan.reasonLocKey = kLocRefuseTroubled;
        }
        return plan;
    }

    AwwwAffectionOutcome EvaluateAwwwSceneEndedAffection(
        const State::WorldStateSnapshot& snap,
        ActorId targetId,
        const AwwwSceneEndedEvent& event,
        bool isEngineFamilyWithPlayer,
        const State::IActorMetadataProvider* meta) noexcept {
        AwwwAffectionOutcome out{};
        if (targetId.IsNull() || targetId.IsPlayer() || targetId.IsUnknownFather() || targetId.IsSyntheticChild()) {
            return out;
        }

        if (IsBlockedFamily(snap, targetId, isEngineFamilyWithPlayer, meta)) {
            return out;
        }

        const auto status = ResolvePlayerRelativeStatus(snap, targetId);
        if (!IsEligiblePlayerAffectionStatus(status)) {
            return out;
        }

        if (Foundation::StringUtils::CaseInsensitiveEquals(event.endReason, "fight")) {
            out.shouldApply = true;
            out.baseAffection = kFightPenaltyBase;
            out.isNegative = true;
            return out;
        }

        if (event.asleep) {
            return out;
        }

        const int positiveTouchCount =
            event.gentle + event.kisses + event.french + event.pecks + event.chin + event.lap;

        if (event.rough > 0 && event.rough > positiveTouchCount) {
            out.shouldApply = true;
            out.baseAffection = kRoughScenePenaltyBase;
            out.isNegative = true;
            return out;
        }

        const float rawScore =
            (static_cast<float>(event.french) * kWeightFrench) +
            (static_cast<float>(event.kisses) * kWeightKiss) +
            (static_cast<float>(event.lap) * kWeightLap) +
            (static_cast<float>(event.pecks) * kWeightPeck) +
            (static_cast<float>(event.chin) * kWeightChin) +
            (static_cast<float>(event.gentle) * kWeightGentle) -
            (static_cast<float>(event.rough) * kPenaltyPerRough);

        if (rawScore > 0.0f) {
            out.shouldApply = true;
            out.baseAffection = std::clamp(rawScore, kMinPositiveBase, kMaxPositiveBase);
            out.isNegative = false;
            return out;
        }

        if (positiveTouchCount == 0 && event.rough == 0 &&
            event.secondsTouched >= kMinimalPassiveDurationSeconds) {
            out.shouldApply = true;
            out.baseAffection = kMinimalPassiveBase;
            out.isNegative = false;
            return out;
        }

        return out;
    }

    std::vector<AwwwCheatingCandidate> EvaluateAwwwRomanticTouchCheating(
        const State::WorldStateSnapshot& snap,
        ActorId targetId,
        std::string_view touch) {
        std::vector<AwwwCheatingCandidate> out;
        if (!IsAwwwRomanticTouch(touch) ||
            targetId.IsNull() || targetId.IsPlayer() || targetId.IsUnknownFather() || targetId.IsSyntheticChild() ||
            !snap.relationships) {
            return out;
        }

        const bool enablePolygamy = snap.settings ? snap.settings->enablePlayerPolygamy : false;

        // 1. Player's absent closed main-tier partners (exempt when player polygamy is enabled)
        if (!enablePolygamy) {
            for (const auto& pairKey : snap.relationships->GetAdjacentPairs(ActorId::Player())) {
                const auto* edge = snap.relationships->FindEdge(pairKey);
                if (!edge || !Foundation::IsMainTierStatus(edge->status) || edge->isOpen) {
                    continue;
                }
                const ActorId victimId = pairKey.Other(ActorId::Player());
                if (victimId.IsNull() || victimId.IsPlayer() || victimId == targetId) {
                    continue;
                }
                out.push_back(AwwwCheatingCandidate{
                    .cheaterId = ActorId::Player(),
                    .victimId = victimId,
                    .affairPartnerId = targetId
                });
            }
        }

        // 2. Target NPC's absent closed main-tier NPC partners
        for (const auto& pairKey : snap.relationships->GetAdjacentPairs(targetId)) {
            const auto* edge = snap.relationships->FindEdge(pairKey);
            if (!edge || !Foundation::IsMainTierStatus(edge->status) || edge->isOpen) {
                continue;
            }
            const ActorId victimId = pairKey.Other(targetId);
            if (victimId.IsNull() || victimId.IsPlayer() || victimId == targetId) {
                continue;
            }
            out.push_back(AwwwCheatingCandidate{
                .cheaterId = targetId,
                .victimId = victimId,
                .affairPartnerId = ActorId::Player()
            });
        }

        std::sort(out.begin(), out.end(), [](const AwwwCheatingCandidate& a, const AwwwCheatingCandidate& b) {
            if (a.cheaterId.raw() != b.cheaterId.raw()) {
                return a.cheaterId.raw() < b.cheaterId.raw();
            }
            if (a.victimId.raw() != b.victimId.raw()) {
                return a.victimId.raw() < b.victimId.raw();
            }
            return a.affairPartnerId.raw() < b.affairPartnerId.raw();
        });

        return out;
    }

}  // namespace MARAS::Domain::Relationships
