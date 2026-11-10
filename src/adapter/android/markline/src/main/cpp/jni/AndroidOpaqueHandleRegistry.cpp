//
//  AndroidOpaqueHandleRegistry.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidOpaqueHandleRegistry.h"

#include <chrono>

namespace md {
uint16_t AndroidOpaqueHandleCodec::processSalt() {
    static const uint16_t salt = []() {
        const uint16_t value = static_cast<uint16_t>((static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()) ^
             reinterpret_cast<uintptr_t>(&AndroidOpaqueHandleCodec::processSalt)) & 0xffffU);
        return value == 0 ? static_cast<uint16_t>(0x5a17U) : value;
    }();
    return salt;
}

jlong AndroidOpaqueHandleCodec::encode(AndroidOpaqueHandleDomain domain, uint64_t sequence) {
    const uint64_t raw = (static_cast<uint64_t>(domain) << 56) | (static_cast<uint64_t>(processSalt()) << 40) | sequence;
    return static_cast<jlong>(raw);
}

bool AndroidOpaqueHandleCodec::belongsToDomain(jlong handle, AndroidOpaqueHandleDomain domain) {
    if (handle == 0) return false;
    const uint64_t raw = static_cast<uint64_t>(handle);
    return static_cast<uint8_t>(raw >> 56) == static_cast<uint8_t>(domain) && static_cast<uint16_t>((raw >> 40) & 0xffffU) == processSalt();
}

}
