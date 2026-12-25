/**
 * @file core/lru_cache.h
 * @brief Bounded O(1) least-recently-used cache container.
 */
#pragma once

#include <cstddef>
#include <list>
#include <unordered_map>
#include <utility>

namespace KartaCore {

template <typename Key, typename Value>
class LruCache {
  public:
    explicit LruCache(size_t maxEntries) : capacity_(maxEntries) {}

    LruCache(const LruCache&) = delete;
    LruCache& operator=(const LruCache&) = delete;
    LruCache(LruCache&&) = delete;
    LruCache& operator=(LruCache&&) = delete;

    Value* find(const Key& key) {
        const auto it = index_.find(key);
        if (it == index_.end())
            return nullptr;

        entries_.splice(entries_.begin(), entries_, it->second);
        return &it->second->second;
    }

    void put(Key key, Value value) {
        if (capacity_ == 0)
            return;

        if (const auto it = index_.find(key); it != index_.end()) {
            it->second->second = std::move(value);
            entries_.splice(entries_.begin(), entries_, it->second);
            return;
        }

        // Stage the new node so construction or index insertion failures leave
        // entries_ and index_ completely unchanged and synchronized.
        EntryList staged;
        staged.emplace_front(std::move(key), std::move(value));

        const auto [indexIt, inserted] = index_.emplace(staged.front().first, staged.begin());
        if (!inserted) {
            indexIt->second->second = std::move(staged.front().second);
            entries_.splice(entries_.begin(), entries_, indexIt->second);
            return;
        }

        entries_.splice(entries_.begin(), staged, staged.begin());

        if (entries_.size() > capacity_) {
            try {
                index_.erase(entries_.back().first);
            } catch (...) {
                index_.erase(indexIt);
                entries_.pop_front();
                throw;
            }
            entries_.pop_back();
        }
    }

    void clear() {
        index_.clear();
        entries_.clear();
    }

    size_t size() const {
        return entries_.size();
    }

    bool empty() const {
        return entries_.empty();
    }

    size_t capacity() const {
        return capacity_;
    }

  private:
    using EntryList = std::list<std::pair<Key, Value>>;

    size_t                                                     capacity_ = 0;
    EntryList                                                  entries_;
    std::unordered_map<Key, typename EntryList::iterator>      index_;
};

} // namespace KartaCore
