//
//  GenerationObserverRegistry.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace md {

struct GenerationObserverNotification {
    uint64_t generation = 0;
    size_t observerCount = 0;
    uint64_t sequence = 0;
};

// Shared generation observer semantics used by platform font providers.
class GenerationObserverRegistry {
public:
    using Observer = std::function<void(uint64_t)>;

    class Subscription {
    public:
        Subscription() = default;
        Subscription(GenerationObserverRegistry* registry, uint64_t id) : registry_(registry), id_(id) {}
        Subscription(const Subscription&) = delete;
        Subscription& operator=(const Subscription&) = delete;
        Subscription(Subscription&& other) noexcept : registry_(other.registry_), id_(other.id_) {
            other.registry_ = nullptr;
            other.id_ = 0;
        }
        Subscription& operator=(Subscription&& other) noexcept {
            if (this == &other) return *this;
            reset();
            registry_ = other.registry_;
            id_ = other.id_;
            other.registry_ = nullptr;
            other.id_ = 0;
            return *this;
        }
        ~Subscription() { reset(); }
        void reset() {
            if (registry_ && id_ != 0) registry_->remove(id_);
            registry_ = nullptr;
            id_ = 0;
        }
        bool valid() const { return registry_ != nullptr && id_ != 0; }
    private:
        GenerationObserverRegistry* registry_ = nullptr;
        uint64_t id_ = 0;
    };

    Subscription subscribe(Observer observer) {
        return Subscription(this, add(std::move(observer)));
    }

    uint64_t add(Observer observer) {
        if (!observer) return 0;
        std::lock_guard<std::mutex> lock(mutex_);
        const uint64_t id = nextId_++;
        auto entry = std::make_shared<Entry>();
        entry->observer = std::move(observer);
        observers_.emplace(id, std::move(entry));
        return id;
    }

    void remove(uint64_t id) {
        if (id == 0) return;
        std::shared_ptr<Entry> entry;
        std::unique_lock<std::mutex> lock(mutex_);
        auto found = observers_.find(id);
        if (found == observers_.end()) return;
        entry = found->second;
        observers_.erase(found);
        entry->idle.wait(lock, [&entry]() { return entry->active == 0; });
    }

    // Snapshot under the lock, invoke observers outside it, then drain before removal returns.
    GenerationObserverNotification notify(uint64_t generation) {
        std::vector<std::shared_ptr<Entry>> entries;
        GenerationObserverNotification notification;
        notification.generation = generation;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            notification.sequence = ++notificationSequence_;
            notification.observerCount = observers_.size();
            for (const auto& pair : observers_) {
                ++pair.second->active;
                entries.push_back(pair.second);
            }
            lastNotification_ = notification;
        }
        for (const auto& entry : entries) if (entry->observer) entry->observer(generation);
        for (const auto& entry : entries) {
            std::lock_guard<std::mutex> lock(mutex_);
            if (entry->active > 0) --entry->active;
            entry->idle.notify_all();
        }
        return notification;
    }

    GenerationObserverNotification lastNotification() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return lastNotification_;
    }

    size_t size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return observers_.size();
    }

private:
    struct Entry {
        Observer observer;
        size_t active = 0;
        std::condition_variable idle;
    };

    mutable std::mutex mutex_;
    uint64_t nextId_ = 1;
    std::unordered_map<uint64_t, std::shared_ptr<Entry>> observers_;
    GenerationObserverNotification lastNotification_;
    uint64_t notificationSequence_ = 0;
};

}
