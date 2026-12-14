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

        if (entries_.size() >= capacity_) {
            index_.erase(entries_.back().first);
            entries_.pop_back();
        }

        entries_.emplace_front(std::move(key), std::move(value));
        index_.emplace(entries_.front().first, entries_.begin());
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
