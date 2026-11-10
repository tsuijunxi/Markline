//
//  AndroidRenderDocumentBuilderFactory.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <memory>
#include <string>

namespace md {

class MLBuildParam;
class RenderDocumentBuilder;
class MLCustomViewGenerator;
class ParagraphLayoutRuntime;
struct MarkdownLayoutStyle;

class AndroidRenderDocumentBuilderFactory final {
public:
    static std::shared_ptr<RenderDocumentBuilder> create(const std::shared_ptr<MLBuildParam>& buildParam, const std::shared_ptr<MLCustomViewGenerator>& customViewGenerator, const std::string& errorContent, const std::shared_ptr<const MarkdownLayoutStyle>& style = {});
    static std::shared_ptr<ParagraphLayoutRuntime> createParagraphLayoutRuntime(const std::shared_ptr<MLBuildParam>& buildParam);
};

} // namespace md
