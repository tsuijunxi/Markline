//
//  GenerationCostLruCache.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
namespace md {
template <typename T> class GenerationCostLruCache {
public:
    GenerationCostLruCache(size_t maxCost, size_t maxEntries) : maxCost_(maxCost), maxEntries_(maxEntries) {}

    std::shared_ptr<const T> get(const std::string& key, uint64_t generation) {
        std::lock_guard<std::mutex> lock(mutex_); auto found = entries_.find(key);
        if (found == entries_.end() || found->second.generation != generation) return {};
        recency_.erase(found->second.recency); recency_.push_front(key); found->second.recency = recency_.begin(); return found->second.value;
    }

    bool put(const std::string& key, uint64_t generation, size_t cost, std::shared_ptr<const T> value) {
        if (!value || key.empty() || cost == 0 || cost > maxCost_ || maxEntries_ == 0) return false;
        std::lock_guard<std::mutex> lock(mutex_); auto old = entries_.find(key);
        if (old != entries_.end()) { currentCost_ -= old->second.cost; recency_.erase(old->second.recency); entries_.erase(old); }
        recency_.push_front(key); entries_.emplace(key, Entry{std::move(value), generation, cost, recency_.begin()}); currentCost_ += cost;
        while ((!maxCost_ || currentCost_ > maxCost_ || entries_.size() > maxEntries_) && !recency_.empty()) { const std::string victim = recency_.back(); auto found = entries_.find(victim); if (found != entries_.end()) { currentCost_ -= found->second.cost; entries_.erase(found); } recency_.pop_back(); }
        return entries_.find(key) != entries_.end();
    }

    void invalidateBeforeGeneration(uint64_t generation) {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto it = entries_.begin(); it != entries_.end();) {
            if (it->second.generation < generation) {
                currentCost_ -= it->second.cost;
                recency_.erase(it->second.recency);
                it = entries_.erase(it);
            }
            else ++it;
        }
    }

    void clear() {
        std::lock_guard<std::mutex> lock(mutex_);
        entries_.clear();
        recency_.clear();
        currentCost_ = 0;
    }

    size_t size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return entries_.size();
    }

    size_t cost() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return currentCost_;
    }

private:
    struct Entry {
        std::shared_ptr<const T> value;
        uint64_t generation;
        size_t cost;
        typename std::list<std::string>::iterator recency;
    };

    size_t maxCost_;
    size_t maxEntries_;
    size_t currentCost_ = 0;
    mutable std::mutex mutex_;
    std::list<std::string> recency_;
    std::unordered_map<std::string, Entry> entries_;
};
}
