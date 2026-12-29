//
//  AndroidRenderDocumentBuilderFactory.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidRenderDocumentBuilderFactory.h"

#include "AndroidFontAssetProvider_Android.h"
#include "AndroidFontCatalogHost_Android.h"
#include "AndroidParagraphLayoutRuntimeFactory.h"
#include "Font.h"
#include "SyntaxNode.h"
#include "MLCustomViewGenerator.h"
#include "RenderDocumentBuilder.h"
#include "jni_helper.h"
#include "MLLayoutConfig.h"

#include <algorithm>

namespace md {

std::shared_ptr<RenderDocumentBuilder> AndroidRenderDocumentBuilderFactory::create(const std::shared_ptr<MLBuildParam>& buildParam, const std::shared_ptr<MLCustomViewGenerator>& customViewGenerator, const std::string& errorContent, const std::shared_ptr<const MarkdownLayoutStyle>& style) {
    if (!buildParam || !customViewGenerator) return {};
    const std::shared_ptr<RenderDocumentBuilder> builder = std::make_shared<RenderDocumentBuilder>();
    builder->callback = [errorContent](const std::string& message) { JNIValueBridge::reportParseError(errorContent, message); };
    builder->setPrefersSplitPlan(true);
    builder->setBuildParam(std::make_shared<MLBuildParam>(*buildParam));
    customViewGenerator->configureAppearance(*builder);
    builder->setLayoutStyle(style ? *style : MLLayoutConfig::Instance().snapshot());

    builder->setParagraphLayoutRuntime(createParagraphLayoutRuntime(buildParam));
    MarkdownExtensionOptions extensions;
    extensions.allowedCustomHtmlTags = customViewGenerator->allowedTags();
    extensions.overrides.push_back({MarkdownExtensionId::LatexMathSpans, buildParam->enableMath});
    builder->setExtensionOptions(extensions);
    builder->setCustomElementRegistry(customViewGenerator->snapshot(builder->buildParam()));
    return builder;
}

std::shared_ptr<ParagraphLayoutRuntime> AndroidRenderDocumentBuilderFactory::createParagraphLayoutRuntime(const std::shared_ptr<MLBuildParam>& buildParam) {
    if (!buildParam) return {};
    AndroidFontCatalogRequest fontRequest;
    if (!buildParam->fontName.empty()) fontRequest.preferredFamilies.push_back(buildParam->fontName);
    fontRequest.weight = (buildParam->style & Font::BOLD) != 0 ? 700 : 400;
    fontRequest.italic = (buildParam->style & Font::ITALIC) != 0;
    AndroidParagraphLayoutRuntimeFactory paragraphRuntimeFactory(AndroidFontCatalogHost::registry(), AndroidPlatformFontProvider::runtime(), std::move(fontRequest));
    return paragraphRuntimeFactory.create(std::max(1, static_cast<int>(buildParam->fontSize)));
}

} // namespace md
