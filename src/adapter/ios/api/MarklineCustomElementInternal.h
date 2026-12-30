#pragma once

#include "CustomElement.h"
#import "MarklineCustomElement.h"

// Only the deterministic formula registration supports deferred first mount.
@interface MLViewportFormulaProvider : MarklineCustomElementProvider
@end

@class MarklineParam;
namespace md {
class RenderDocumentBuilder;
struct MLBuildParam;
}  // namespace md

@interface MarklineCustomElementRequest (Internal)
- (instancetype)initWithCoreRequest:(const md::CustomElementRequest&)request;
@end

@interface MarklineCustomElementContext (Internal)
- (instancetype)initWithCoreContext:(const md::CustomElementLayoutContext&)context;
- (void)expire;
@end

@interface MarklinePreparedCustomElement (Internal)
- (std::shared_ptr<const md::PreparedCustomElement>)coreElement;
@end

namespace md {
void configureCustomElements_iOS(RenderDocumentBuilder& builder, MarklineParam* param);
std::shared_ptr<const CustomElementProvider> builtinImageProvider_iOS(std::shared_ptr<MLBuildParam> param);
}  // namespace md
