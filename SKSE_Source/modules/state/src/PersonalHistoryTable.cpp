#include "maras/state/PersonalHistoryTable.h"

#include <algorithm>
#include <utility>

namespace MARAS::State {

    void PersonalHistoryTable::TrimToCapacity(std::vector<PersonalHistoryEntry>& entries) noexcept {
        if (entries.size() > kMaxEntriesPerActor) {
            const auto excess = static_cast<std::ptrdiff_t>(entries.size() - kMaxEntriesPerActor);
            entries.erase(entries.begin(), entries.begin() + excess);
        }
    }

    void PersonalHistoryTable::Append(ActorId subject, PersonalHistoryEntry entry) {
        if (subject.IsNull() || subject.IsUnknownFather()) {
            return;
        }
        if (entry.seqId == 0) {
            entry.seqId = ++nextSeqId_;
        } else if (entry.seqId > nextSeqId_) {
            nextSeqId_ = entry.seqId;
        }
        auto& vec = entriesByActor_[subject];
        vec.push_back(std::move(entry));
        TrimToCapacity(vec);
    }

    void PersonalHistoryTable::ImportEntry(ActorId subject, PersonalHistoryEntry entry) {
        if (subject.IsNull() || subject.IsUnknownFather()) {
            return;
        }
        if (entry.seqId > nextSeqId_) {
            nextSeqId_ = entry.seqId;
        }
        auto& vec = entriesByActor_[subject];
        vec.push_back(std::move(entry));
        TrimToCapacity(vec);
    }

    void PersonalHistoryTable::SetNextSeqId(std::uint64_t nextSeqId) noexcept {
        if (nextSeqId > nextSeqId_) {
            nextSeqId_ = nextSeqId;
        }
    }

    void PersonalHistoryTable::RemapActorId(ActorId oldId, ActorId newId) {
        if (oldId.IsNull() || newId.IsNull() || oldId == newId) {
            return;
        }

        // Move subject's own history entries to newId (merging & sorting by seqId if newId already has entries)
        if (const auto it = entriesByActor_.find(oldId); it != entriesByActor_.end()) {
            std::vector<PersonalHistoryEntry> moved = std::move(it->second);
            entriesByActor_.erase(it);

            auto& dst = entriesByActor_[newId];
            dst.insert(dst.end(), std::make_move_iterator(moved.begin()), std::make_move_iterator(moved.end()));
            std::stable_sort(dst.begin(), dst.end(), [](const PersonalHistoryEntry& a, const PersonalHistoryEntry& b) {
                return a.seqId < b.seqId;
            });
            TrimToCapacity(dst);
        }

        // Remap relatedActor references across all actors' logs
        for (auto& [subject, vec] : entriesByActor_) {
            (void)subject;
            for (auto& entry : vec) {
                if (entry.relatedActor == oldId) {
                    entry.relatedActor = newId;
                }
            }
        }
    }

    void PersonalHistoryTable::EraseActor(ActorId subject) noexcept {
        entriesByActor_.erase(subject);
    }

    void PersonalHistoryTable::Clear() noexcept {
        entriesByActor_.clear();
        nextSeqId_ = 0;
    }

    const std::vector<PersonalHistoryEntry>* PersonalHistoryTable::FindForActor(ActorId subject) const noexcept {
        if (const auto it = entriesByActor_.find(subject); it != entriesByActor_.end()) {
            return &it->second;
        }
        return nullptr;
    }

    bool PersonalHistoryTable::HasActor(ActorId subject) const noexcept {
        return entriesByActor_.contains(subject);
    }

}  // namespace MARAS::State
