//
//  AndroidCustomGeneratorHandleRegistry.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidCustomGeneratorHandleRegistry.h"

#include "AndroidOpaqueHandleRegistry.h"

namespace md {
namespace {
AndroidOpaqueHandleRegistry<MLCustomViewGenerator, AndroidOpaqueHandleDomain::CustomGenerator> generatorRegistry;
}
jlong AndroidCustomGeneratorHandleRegistry::insert(const std::shared_ptr<MLCustomViewGenerator>& generator) {
    return generatorRegistry.insert(generator);
}
std::shared_ptr<MLCustomViewGenerator> AndroidCustomGeneratorHandleRegistry::acquire(jlong handle) {
    return generatorRegistry.acquire(handle);
}
bool AndroidCustomGeneratorHandleRegistry::remove(jlong handle) {
    return generatorRegistry.remove(handle);
}
size_t AndroidCustomGeneratorHandleRegistry::size() {
    return generatorRegistry.size();
}
size_t AndroidCustomGeneratorHandleRegistry::drain() {
    return generatorRegistry.drain();
}
AndroidOpaqueHandleTelemetry AndroidCustomGeneratorHandleRegistry::telemetry() {
    return generatorRegistry.telemetry();
}
}
