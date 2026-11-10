//
//  TextDecorationRenderNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "RenderNode.h"

namespace md {

enum class TextDecoration {
    Underline,
    StrikeThrough
};

class TextDecorationRenderNode final : public RenderNode {
public:
    TextDecorationRenderNode(std::unique_ptr<RenderNode> content, TextDecoration decoration, const RenderNodeMetadata& metadata = {});

    std::unique_ptr<RenderNode> clone() const override;
    IntrinsicSize measure(const MeasureContext& context) override;
    void layout(const LayoutContext& context) override;

private:
    static void applyDecorationStyle(RenderNode& object, TextDecoration decoration);
    void collectTextRects(const RenderNode& object, double parentX, double parentY, std::vector<FrameRect>& rects) const;
    std::vector<FrameRect> decorationRules(const RenderNode& content) const;

    TextDecoration decoration_;
    double decorationThickness_ = 1.0;
    double underlineBottomOffset_ = 1.0;
    std::shared_ptr<Color> decorationColor_;
};

} // namespace md
