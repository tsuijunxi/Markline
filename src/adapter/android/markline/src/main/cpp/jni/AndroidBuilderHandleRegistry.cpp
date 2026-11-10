//
//  AndroidBuilderHandleRegistry.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidBuilderHandleRegistry.h"

#include "AndroidOpaqueHandleRegistry.h"

namespace md {
namespace {
AndroidOpaqueHandleRegistry<RenderDocumentBuilder, AndroidOpaqueHandleDomain::Builder> registry;
}

jlong AndroidBuilderHandleRegistry::insert(const std::shared_ptr<RenderDocumentBuilder>& builder) {
    return registry.insert(builder);
}

std::shared_ptr<RenderDocumentBuilder> AndroidBuilderHandleRegistry::acquire(jlong handle) {
    return registry.acquire(handle);
}

bool AndroidBuilderHandleRegistry::remove(jlong handle) {
    return registry.remove(handle);
}

size_t AndroidBuilderHandleRegistry::size() {
    return registry.size();
}

size_t AndroidBuilderHandleRegistry::drain() {
    return registry.drain();
}

AndroidOpaqueHandleTelemetry AndroidBuilderHandleRegistry::telemetry() {
    return registry.telemetry();
}

}
