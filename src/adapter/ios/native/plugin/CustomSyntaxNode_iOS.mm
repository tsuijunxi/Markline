//
//  CustomSyntaxNode_iOS.mm
//  Markline
//
//  Created by tsuijunxi on 6/5/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "CustomSyntaxNode_iOS.h"
#include "SpecNode.h"
#include "CustomContainerSpecNode.h"
#include "ValueBridge.h"
#include "ResourceSizing.h"

#include <utility>

// The engine paints/hit-tests the body; native chrome can only draw around it.
@interface MLContainerChromeView : UIView
@property (nonatomic) CGRect contentRect;
@property (nonatomic, strong) UIView *chrome;
@end
@implementation MLContainerChromeView
- (void)layoutSubviews {
    [super layoutSubviews];
    self.chrome.frame = self.bounds;
    CGRect body = self.contentRect;
    body.size.width = MAX(0, body.size.width); body.size.height = MAX(0, body.size.height);
    UIBezierPath *path = [UIBezierPath bezierPathWithRect:self.bounds];
    [path appendPath:[UIBezierPath bezierPathWithRect:body]];
    CAShapeLayer *mask = [CAShapeLayer layer]; mask.path = path.CGPath; mask.fillRule = kCAFillRuleEvenOdd;
    self.layer.mask = mask;
}
- (UIView *)hitTest:(CGPoint)point withEvent:(UIEvent *)event {
    if (CGRectContainsPoint(self.contentRect, point)) return nil;
    return [super hitTest:point withEvent:event];
}
@end

@interface MarklineCustomContainerLayoutContext ()
@property (nonatomic, readwrite) CGFloat maximumWidth;
@property (nonatomic, copy) CGSize (^measure)(CGFloat);
@property (nonatomic, strong) NSThread *ownerThread;
- (instancetype)initWithWidth:(CGFloat)width measure:(CGSize (^)(CGFloat))measure;
@end
@implementation MarklineCustomContainerLayoutContext
- (instancetype)initWithWidth:(CGFloat)width measure:(CGSize (^)(CGFloat))measure {
    if ((self = [super init])) { _maximumWidth = width; _measure = [measure copy]; _ownerThread = NSThread.currentThread; }
    return self;
}
- (CGSize)measureMarkdownWithWidth:(CGFloat)width {
    if (NSThread.currentThread != self.ownerThread || !self.measure) [NSException raise:NSInternalInconsistencyException format:@"Container layout context has expired"];
    return self.measure(width);
}
@end

namespace md {

std::shared_ptr<SpecNode> CustomSyntaxNode_iOS::buildSpecNode() {
    if (isCustomContainer()) {
        NSDictionary *info = ValueBridge::dictionary(mAttributes);
        auto rect = std::make_shared<FrameRect>();
        MarklineContainerRenderBlock original = mLayoutRender.containerRender;
        ViewRenderBlock wrapped = ^UIView *(NSDictionary *attrs, double width, double height, double depth) {
            MLContainerChromeView *host = [[MLContainerChromeView alloc] initWithFrame:CGRectMake(0, 0, width, height)];
            host.contentRect = CGRectMake(rect->x, rect->y, rect->width, rect->height);
            host.chrome = original(attrs, width, height, host.contentRect);
            [host addSubview:host.chrome];
            return host;
        };
        auto view = std::make_shared<View_iOS>(0, 0, 0, wrapped, info);
        auto source = std::make_shared<MarkdownRegionSource>();
        source->identifier = stableNodeId() + "/" + content_.identifier; source->source = content_.source; source->ownerRange = mSourceRange;
        MarklineContainerLayoutBlock layoutBlock = mLayoutRender.containerLayout;
        md::CustomContainerLayout layout = [info, layoutBlock](const CustomContainerLayoutContext& input) {
            MarklineCustomContainerLayoutContext *context = [[MarklineCustomContainerLayoutContext alloc] initWithWidth:input.maxWidth measure:^CGSize(CGFloat width) {
                return CGSizeMake(width, input.measureMarkdown(width));
            }];
            MarklineCustomContainerLayout *result;
            @try { result = layoutBlock(info, context); }
            @finally { context.measure = nil; }
            if (!result) throw std::invalid_argument("missing business container layout");
            const CGRect body = result.markdownRect;
            return CustomContainerGeometry{{body.origin.x, body.origin.y, body.size.width, body.size.height}, result.height};
        };
        std::vector<std::shared_ptr<SpecNode>> children;
        for (const auto& child : mChildren) if (child) children.push_back(child->buildSpecNode());
        return bindSpecNode(std::make_shared<CustomContainerSpecNode>(std::move(children), view, source, std::move(layout),
            [rect](const FrameRect& body) { *rect = body; }));
    }
    if ((!mLayoutRender.layoutBlock && !mLayoutRender.measureBlock) || !mLayoutRender.renderBlock) return SyntaxNode::buildSpecNode();
    std::string content = "";
    for (auto& node : mChildren) {
        content += node->getRawContent();
    }
    auto attributes = mAttributes;
    attributes["content"] = content;
    
    NSDictionary *info = ValueBridge::dictionary(attributes);
    ViewLayoutBlock legacy = [mLayoutRender.layoutBlock copy];
    CustomViewMeasure constrained = [mLayoutRender.measureBlock copy];
    CustomContentMeasure measure;
    if (constrained) measure = [info, constrained](const CustomContentMeasureContext& context) {
        double width = 0.0, height = 0.0, depth = 0.0;
        MarklineCustomViewMeasureContext *input = [[MarklineCustomViewMeasureContext alloc]
            initWithMinimumSize:CGSizeMake(context.constraints.minWidth, context.constraints.minHeight)
            maximumSize:CGSizeMake(context.constraints.maxWidth, context.constraints.maxHeight)
            fontName:ValueBridge::string(context.fontName) fontSize:context.fontSize
            fontStyle:static_cast<MarklineFontStyle>(context.fontStyle)];
        constrained(info, input, &width, &height, &depth);
        return ResourceSize{width, height, depth};
    };
    ResourceSize initialSize;
    if (!constrained) {
        legacy(info, &initialSize.width, &initialSize.height, &initialSize.depth);
        initialSize = initialSize.normalized();
    }
    auto view = std::make_shared<View_iOS>(initialSize.width, initialSize.height, initialSize.depth, mLayoutRender.renderBlock, info);
    auto element = std::make_shared<CustomSpecNode>(mName, attributes, std::move(view), std::move(measure));
    return bindSpecNode(element);
}

void CustomSyntaxNode_iOS::prepareCustomContent(const std::string& body,
    const std::function<std::shared_ptr<SyntaxNode>(const std::string&)>& parseMarkdown) {
    if (!isCustomContainer()) return;
    MarklineMarkdownContent *content = mLayoutRender.contentBlock(ValueBridge::dictionary(mAttributes), ValueBridge::string(body));
    if (!content || !content.identifier.length) throw std::invalid_argument("missing business Markdown content");
    content_.identifier = content.identifier.UTF8String;
    NSData *bytes = [content.source dataUsingEncoding:NSUTF8StringEncoding];
    content_.source.assign(static_cast<const char *>(bytes.bytes), bytes.length);
    replaceChildren(parseMarkdown(content_.source)->mChildren);
}

bool CustomSyntaxNode_iOS::isCustomInline() const {
    return !isCustomContainer() && (mLayoutRender.layoutBlock || mLayoutRender.measureBlock) && mLayoutRender.renderBlock;
}

} // namespace md
