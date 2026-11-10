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
#include "CustomSyntaxNode_Android.h"
#include "MLCustomViewGenerator.h"
#include "RenderDocumentBuilder.h"
#include "ImageSyntaxNode_Android.h"
#include "jni_helper.h"
#include "MLLayoutConfig.h"

#include <algorithm>

namespace md {

std::shared_ptr<RenderDocumentBuilder> AndroidRenderDocumentBuilderFactory::create(const std::shared_ptr<MLBuildParam>& buildParam, const std::shared_ptr<MLCustomViewGenerator>& customViewGenerator, const std::string& errorContent, const std::shared_ptr<const MarkdownLayoutStyle>& style) {
    if (!buildParam || !customViewGenerator) return {};
    const std::shared_ptr<RenderDocumentBuilder> builder = std::make_shared<RenderDocumentBuilder>();
    builder->callback = [errorContent](const std::string& message) { JNIValueBridge::reportParseError(errorContent, message); };
    builder->setBuildParam(buildParam);
    builder->setLayoutStyle(style ? *style : MLLayoutConfig::Instance().snapshot());

    builder->setParagraphLayoutRuntime(createParagraphLayoutRuntime(buildParam));
    builder->setCustomHtmlTagPredicate([customViewGenerator](const std::string& name) {
        return customViewGenerator->interceptTag(name);
    });
    builder->setCustomNodeFactory([buildParam, customViewGenerator](const std::string& name, const std::map<std::string, std::string>& attributes) -> std::shared_ptr<SyntaxNode> {
        if (name == "img") return std::make_shared<ImageSyntaxNode_Android>(name, attributes, buildParam, customViewGenerator);
        if (customViewGenerator->interceptTag(name)) return std::make_shared<CustomSyntaxNode_Android>(name, attributes, customViewGenerator);
        return nullptr;
    });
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
