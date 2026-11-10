//
//  AndroidDocumentHandleRegistry.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidDocumentHandleRegistry.h"

#include "AndroidOpaqueHandleRegistry.h"

namespace md {
namespace {
AndroidOpaqueHandleRegistry<RenderDocument, AndroidOpaqueHandleDomain::RenderDocument> documentRegistry;
}
jlong AndroidDocumentHandleRegistry::insert(const std::shared_ptr<RenderDocument>& document) {
    return documentRegistry.insert(document);
}
std::shared_ptr<RenderDocument> AndroidDocumentHandleRegistry::acquire(jlong handle) {
    return documentRegistry.acquire(handle);
}
bool AndroidDocumentHandleRegistry::remove(jlong handle) {
    return documentRegistry.remove(handle);
}
size_t AndroidDocumentHandleRegistry::size() {
    return documentRegistry.size();
}
size_t AndroidDocumentHandleRegistry::drain() {
    return documentRegistry.drain();
}
AndroidOpaqueHandleTelemetry AndroidDocumentHandleRegistry::telemetry() {
    return documentRegistry.telemetry();
}
}
