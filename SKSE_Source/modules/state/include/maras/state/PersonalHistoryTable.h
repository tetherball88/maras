#pragma once

#include "maras/foundation/StrongIds.h"
#include "maras/state/DomainTypes.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace MARAS::State {

    namespace PersonalHistoryCodes {
        inline constexpr std::string_view kRelationshipOpened = "relationship_opened";
        inline constexpr std::string_view kRelationshipClosed = "relationship_closed";
        inline constexpr std::string_view kMovedHome = "moved_home";
        inline constexpr std::string_view kChildMovedHome = "child_moved_home";
        inline constexpr std::string_view kCustodyTransferred = "custody_transferred";
        inline constexpr std::string_view kChildOrphaned = "child_orphaned";
        inline constexpr std::string_view kGrewChild = "grew_child";
        inline constexpr std::string_view kBecameAdult = "became_adult";
        inline constexpr std::string_view kChildDeceased = "child_deceased";
        inline constexpr std::string_view kParentDeceased = "parent_deceased";
        inline constexpr std::string_view kWidowed = "widowed";
        inline constexpr std::string_view kPartnerDeceased = "partner_deceased";
        inline constexpr std::string_view kPregnancyLost = "pregnancy_lost";
        inline constexpr std::string_view kProposalDeclined = "proposal_declined";
        inline constexpr std::string_view kProposalRejected = "proposal_rejected";
        inline constexpr std::string_view kChildDaedricBlessing = "child_daedric_blessing";
    }  // namespace PersonalHistoryCodes

    enum class PersonalHistoryKind : std::uint8_t {
        AffectionChange = 0,
        ChildMilestone = 1,
        MarasMemory = 2,
        IntimateScene = 3,
        LifeEvent = 4
    };

    enum class PersonalHistorySecrecy : std::uint8_t {
        Public = 0,
        SecretAffair = 1,
        SecretPregnancy = 2,
        SecretPaternity = 3,
        SecretBeastblood = 4,
        PrivateSecret = 5
    };

    struct PersonalHistoryEntry {
        std::uint64_t seqId{ 0 };
        PersonalHistoryKind kind{ PersonalHistoryKind::AffectionChange };
        PersonalHistorySecrecy secrecy{ PersonalHistorySecrecy::Public };
        float gameDay{ 0.0f };
        ActorId relatedActor{};
        float delta{ 0.0f };
        std::int16_t resultingScore{ -1 };
        std::string code{};
        std::string text{};
        std::string secondaryText{};

        bool operator==(const PersonalHistoryEntry&) const = default;
    };

    /**
     * Bounded per-actor chronological ring buffer persisted in optional `'HIS1'` extension inside `'AFCT'`.
     * Pure engine-free state table owned exclusively by `WorldState`.
     */
    class PersonalHistoryTable {
    public:
        static constexpr std::size_t kMaxEntriesPerActor = 50u;
        static constexpr std::uint32_t kMaxCodeLen = 128u;
        static constexpr std::uint32_t kMaxTextLen = 2048u;
        static constexpr std::uint32_t kMaxSecondaryTextLen = 256u;

        void Append(ActorId subject, PersonalHistoryEntry entry);
        void ImportEntry(ActorId subject, PersonalHistoryEntry entry);
        void SetNextSeqId(std::uint64_t nextSeqId) noexcept;
        void RemapActorId(ActorId oldId, ActorId newId);
        void EraseActor(ActorId subject) noexcept;
        void Clear() noexcept;

        [[nodiscard]] const std::vector<PersonalHistoryEntry>* FindForActor(ActorId subject) const noexcept;
        [[nodiscard]] bool HasActor(ActorId subject) const noexcept;
        [[nodiscard]] bool IsEmpty() const noexcept { return entriesByActor_.empty(); }
        [[nodiscard]] std::size_t ActorCount() const noexcept { return entriesByActor_.size(); }
        [[nodiscard]] std::uint64_t NextSeqId() const noexcept { return nextSeqId_; }

        [[nodiscard]] const std::unordered_map<ActorId, std::vector<PersonalHistoryEntry>>&
        AllEntries() const noexcept {
            return entriesByActor_;
        }

        bool operator==(const PersonalHistoryTable&) const = default;

    private:
        static void TrimToCapacity(std::vector<PersonalHistoryEntry>& entries) noexcept;

        std::uint64_t nextSeqId_{ 0 };
        std::unordered_map<ActorId, std::vector<PersonalHistoryEntry>> entriesByActor_;
    };

}  // namespace MARAS::State
