//
//  MarklineCustomContent.m
//  Markline
//
//  Created by tsuijunxi on 12/13/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineCustomContent.h"

@implementation CustomViewParam
@end

@implementation MarklineMarkdownContent
- (instancetype)initWithIdentifier:(NSString *)identifier source:(NSString *)source {
    if (!identifier.length || !source) [NSException raise:NSInvalidArgumentException format:@"Markdown content requires an identifier and source"];
    if ((self = [super init])) { _identifier = [identifier copy]; _source = [source copy]; }
    return self;
}
@end

@implementation MarklineCustomContainerLayout
- (instancetype)initWithMarkdownRect:(CGRect)rect height:(CGFloat)height {
    if ((self = [super init])) { _markdownRect = rect; _height = height; }
    return self;
}
@end

@implementation CustomContainerParam
- (instancetype)initWithContent:(MarklineContainerContentBlock)content layout:(MarklineContainerLayoutBlock)layout render:(MarklineContainerRenderBlock)render {
    if (!content || !layout || !render) [NSException raise:NSInvalidArgumentException format:@"Container callbacks are required"];
    if ((self = [super init])) {
        _content = [content copy]; _containerLayout = [layout copy]; _containerRender = [render copy];
        self.renderFunc = ^UIView *(NSDictionary *attrs, double width, double height, double depth) { return render(attrs, width, height, CGRectZero); };
    }
    return self;
}
@end

@implementation MarklineCustomViewMeasureContext
- (instancetype)initWithMinimumSize:(CGSize)minimumSize maximumSize:(CGSize)maximumSize
                           fontName:(NSString *)fontName fontSize:(double)fontSize fontStyle:(MarklineFontStyle)fontStyle {
    if ((self = [super init])) {
        _minimumSize = minimumSize;
        _maximumSize = maximumSize;
        _fontName = [fontName copy];
        _fontSize = fontSize;
        _fontStyle = fontStyle;
    }
    return self;
}
@end
