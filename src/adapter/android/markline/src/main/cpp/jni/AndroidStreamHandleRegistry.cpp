#include "AndroidStreamHandleRegistry.h"

namespace md {
namespace {
AndroidOpaqueHandleRegistry<AndroidStreamRenderState, AndroidOpaqueHandleDomain::Stream> streamRegistry;
}

jlong AndroidStreamHandleRegistry::insert(const std::shared_ptr<AndroidStreamRenderState>& stream) { return streamRegistry.insert(stream); }
std::shared_ptr<AndroidStreamRenderState> AndroidStreamHandleRegistry::acquire(jlong handle) { return streamRegistry.acquire(handle); }
bool AndroidStreamHandleRegistry::remove(jlong handle) { return streamRegistry.remove(handle); }
size_t AndroidStreamHandleRegistry::drain() { return streamRegistry.drain(); }
AndroidOpaqueHandleTelemetry AndroidStreamHandleRegistry::telemetry() { return streamRegistry.telemetry(); }

} // namespace md
