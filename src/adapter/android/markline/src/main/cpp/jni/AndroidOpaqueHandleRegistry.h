//
//  AndroidOpaqueHandleRegistry.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <jni.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace md {

enum class AndroidOpaqueHandleDomain : uint8_t { Builder = 0x21, RenderDocument = 0x22, CustomGenerator = 0x23, Stream = 0x24, ContainerLayout = 0x25 };

class AndroidOpaqueHandleCodec final {
public:
    static jlong encode(AndroidOpaqueHandleDomain domain, uint64_t sequence);
    static bool belongsToDomain(jlong handle, AndroidOpaqueHandleDomain domain);

private:
    static uint16_t processSalt();
};

struct AndroidOpaqueHandleTelemetry {
    size_t live = 0;
    uint64_t inserted = 0;
    uint64_t capacityRejected = 0;
    uint64_t removed = 0;
    uint64_t invalidRemove = 0;
    uint64_t drained = 0;
    uint64_t drainCalls = 0;
};

template <typename T, AndroidOpaqueHandleDomain Domain>
class AndroidOpaqueHandleRegistry {
public:
    explicit AndroidOpaqueHandleRegistry(size_t maxEntries = 4096) : maxEntries_(maxEntries) {}

    jlong insert(const std::shared_ptr<T>& value) {
        if (!value) return 0;
        std::lock_guard<std::mutex> lock(mutex_);
        if (maxEntries_ == 0 || values_.size() >= maxEntries_) {
#if defined(DEBUG) && DEBUG
            ++capacityRejected_;
#endif
            return 0;
        }
        for (size_t attempt = 0; attempt <= values_.size(); ++attempt) {
            const uint64_t sequence = next_.fetch_add(1) & kSequenceMask;
            if (sequence == 0) continue;
            const jlong handle = AndroidOpaqueHandleCodec::encode(Domain, sequence);
            if (values_.find(handle) != values_.end()) continue;
            values_.emplace(handle, value);
#if defined(DEBUG) && DEBUG
            ++inserted_;
#endif
            return handle;
        }
        return 0;
    }

    std::shared_ptr<T> acquire(jlong handle) const {
        if (!belongsToDomain(handle)) return std::shared_ptr<T>();
        std::lock_guard<std::mutex> lock(mutex_);
        const auto found = values_.find(handle);
        return found == values_.end() ? std::shared_ptr<T>() : found->second;
    }

    bool remove(jlong handle) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!belongsToDomain(handle)) {
#if defined(DEBUG) && DEBUG
            ++invalidRemove_;
#endif
            return false;
        }
        const bool didRemove = values_.erase(handle) == 1;
#if defined(DEBUG) && DEBUG
        if (didRemove) ++removed_; else ++invalidRemove_;
#endif
        return didRemove;
    }

    size_t size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return values_.size();
    }

    size_t drain() {
        std::lock_guard<std::mutex> lock(mutex_);
        const size_t removed = values_.size();
        values_.clear();
#if defined(DEBUG) && DEBUG
        drained_ += removed; ++drainCalls_;
#endif
        return removed;
    }

    AndroidOpaqueHandleTelemetry telemetry() const {
        std::lock_guard<std::mutex> lock(mutex_);
        AndroidOpaqueHandleTelemetry result;
        result.live = values_.size();
        // Live size is registry state; cumulative counters are Debug-only.
#if defined(DEBUG) && DEBUG
        result.inserted = inserted_;
        result.capacityRejected = capacityRejected_;
        result.removed = removed_;
        result.invalidRemove = invalidRemove_;
        result.drained = drained_;
        result.drainCalls = drainCalls_;
#endif
        return result;
    }

private:
    bool belongsToDomain(jlong handle) const {
        return AndroidOpaqueHandleCodec::belongsToDomain(handle, Domain);
    }

    static constexpr uint64_t kSequenceMask = (1ULL << 40) - 1;
    const size_t maxEntries_;
    mutable std::mutex mutex_;
    std::unordered_map<jlong, std::shared_ptr<T> > values_;
    std::atomic<uint64_t> next_{1};
#if defined(DEBUG) && DEBUG
    uint64_t inserted_ = 0;
    uint64_t capacityRejected_ = 0;
    uint64_t removed_ = 0;
    uint64_t invalidRemove_ = 0;
    uint64_t drained_ = 0;
    uint64_t drainCalls_ = 0;
#endif
};

}
