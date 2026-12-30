#pragma once
#ifdef MARKLINE_NODE_HOST_TEST
#include <node_api.h>
#else
#include <napi/native_api.h>
#endif
#include <memory>
#include <string>
#include <vector>

#include "markline_custom_element.h"

namespace markline_harmony {
struct CustomElementInput {
    int32_t kind = 0, structure = 0;
    uint32_t flags = 0;
    std::string tag;
    std::shared_ptr<MarklineCustomElementHandler> handler;
};
std::vector<CustomElementInput> readCustomElements(napi_env env, napi_value values);
std::vector<MarklineCustomElementDefinition> elementDefinitions(const std::vector<CustomElementInput>& elements);
napi_value completeCustomElement(napi_env env, napi_callback_info info);
napi_value measureCustomElement(napi_env env, napi_callback_info info);
napi_value customElementHosts(napi_env env, const MarklineDocument* document,
                              const MarklineDocument* previous, napi_value mainHosts);
}  // namespace markline_harmony
