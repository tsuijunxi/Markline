//
//  MLBusinessCardViewController.m
//  Markline
//
//  Created by tsuijunxi on 12/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MLBusinessCardViewController.h"
#import <Markline/Markline.h>
#import "MLSampleTheme.h"
#import <math.h>

/// Main-thread render phase. Business owns gallery/buttons, Markline renders the body slot.
@interface MLBusinessCardView : UIView
@property (nonatomic) BOOL favorite;
@property (nonatomic, copy) void (^favoriteChanged)(BOOL);
- (instancetype)initWithWidth:(CGFloat)width height:(CGFloat)height expanded:(BOOL)expanded onExpand:(dispatch_block_t)onExpand;
@end

@implementation MLBusinessCardView {
    UIScrollView *_gallery;
    NSArray<UIImageView *> *_images;
    UIButton *_favorite;
    UIButton *_expand;
    dispatch_block_t _onExpand;
}
- (instancetype)initWithWidth:(CGFloat)width height:(CGFloat)height expanded:(BOOL)expanded onExpand:(dispatch_block_t)onExpand {
    if ((self = [super initWithFrame:CGRectMake(0, 0, width, height)])) {
        self.backgroundColor = UIColor.systemBackgroundColor;
        self.layer.cornerRadius = 14;
        self.layer.borderWidth = 1;
        self.layer.borderColor = UIColor.separatorColor.CGColor;
        _onExpand = [onExpand copy];
        _gallery = [UIScrollView new];
        _gallery.showsHorizontalScrollIndicator = NO;
        _gallery.accessibilityLabel = @"旅行图片列表，可以左右滑动";
        [self addSubview:_gallery];
        NSMutableArray *images = [NSMutableArray array];
        NSArray *names = @[@"card_forest", @"card_river", @"card_mountain"];
        NSArray *labels = @[@"森林", @"溪流", @"山野"];
        for (NSUInteger index = 0; index < names.count; ++index) {
            UIImageView *image = [[UIImageView alloc] initWithImage:[UIImage imageNamed:names[index]]];
            image.contentMode = UIViewContentModeScaleAspectFill;
            image.clipsToBounds = YES;
            image.layer.cornerRadius = 8;
            image.isAccessibilityElement = YES;
            image.accessibilityLabel = labels[index];
            [_gallery addSubview:image];
            [images addObject:image];
        }
        _images = images;
        _favorite = [UIButton buttonWithType:UIButtonTypeSystem];
        [_favorite setTitle:@"收藏" forState:UIControlStateNormal];
        [_favorite setTitle:@"已收藏" forState:UIControlStateSelected];
        [_favorite addTarget:self action:@selector(toggleFavorite:) forControlEvents:UIControlEventTouchUpInside];
        [self addSubview:_favorite];
        _expand = [UIButton buttonWithType:UIButtonTypeSystem];
        [_expand setTitle:expanded ? @"收起正文" : @"展开正文" forState:UIControlStateNormal];
        [_expand addTarget:self action:@selector(toggleExpanded) forControlEvents:UIControlEventTouchUpInside];
        [self addSubview:_expand];
    }
    return self;
}
- (void)layoutSubviews {
    [super layoutSubviews];
    self.layer.borderColor = [UIColor.separatorColor resolvedColorWithTraitCollection:self.traitCollection].CGColor;
    CGFloat inner = self.bounds.size.width - 32;
    _gallery.frame = CGRectMake(16, 16, inner, 128);
    for (NSUInteger index = 0; index < _images.count; ++index) _images[index].frame = CGRectMake(index * 218, 0, 208, 128);
    _gallery.contentSize = CGSizeMake(_images.count * 218 - 10, 128);
    CGFloat buttonWidth = (inner - 8) / 2;
    CGFloat buttonY = self.bounds.size.height - 60;
    _favorite.frame = CGRectMake(16, buttonY, buttonWidth, 44);
    _expand.frame = CGRectMake(16 + buttonWidth + 8, buttonY, buttonWidth, 44);
}
- (BOOL)favorite { return _favorite.selected; }
- (void)setFavorite:(BOOL)favorite { _favorite.selected = favorite; }
- (void)toggleFavorite:(UIButton *)button {
    button.selected = !button.selected;
    if (self.favoriteChanged) self.favoriteChanged(button.selected);
}
- (void)toggleExpanded { if (_onExpand) _onExpand(); }
@end

@implementation MLBusinessCardViewController {
    UIScrollView *_scroll;
    MarklineView *_documentView;
    dispatch_queue_t _worker;
    NSUInteger _generation;
    CGFloat _requestedWidth;
    BOOL _expanded;
    BOOL _favorite;
}

- (void)viewDidLoad {
    [super viewDidLoad];
    self.title = @"业务组合卡片";
    self.view.backgroundColor = UIColor.systemGroupedBackgroundColor;
    _worker = dispatch_queue_create("com.markline.sample.business-card", DISPATCH_QUEUE_SERIAL);
    _scroll = [[UIScrollView alloc] initWithFrame:self.view.bounds];
    _scroll.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    _scroll.alwaysBounceVertical = YES;
    [self.view addSubview:_scroll];
}

- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGFloat width = _scroll.bounds.size.width - 32;
    if (width > 32 && fabs(width - _requestedWidth) > 0.5) { _requestedWidth = width; [self rebuild]; }
}

- (void)traitCollectionDidChange:(UITraitCollection *)previous {
    [super traitCollectionDidChange:previous];
    if (previous && [self.traitCollection hasDifferentColorAppearanceComparedToTraitCollection:previous] && _requestedWidth > 32) [self rebuild];
}

- (void)rebuild {
    CGFloat width = _requestedWidth;
    NSUInteger generation = ++_generation;
    BOOL expanded = _expanded;
    MarklineParam *appearance = [MarklineParam new];
    MLSampleApplyTheme(appearance, self.traitCollection);
    __weak typeof(self) weakSelf = self;
    dispatch_async(_worker, ^{
        @autoreleasepool {
            MarklineCustomElementProvider *binding = [[MarklineCustomElementProvider alloc] initWithDeclaration:^MarklineCustomElementDeclaration *(MarklineCustomElementRequest *request) {
                NSString *body = request.body;
                NSString *opening = @"<markdown id=\"description\">";
                NSRange start = [body rangeOfString:opening];
                NSString *source = @"";
                if (start.location != NSNotFound) {
                    NSUInteger first = NSMaxRange(start);
                    NSRange close = [body rangeOfString:@"</markdown>" options:0 range:NSMakeRange(first, body.length - first)];
                    source = [body substringWithRange:NSMakeRange(first, (close.location == NSNotFound ? body.length : close.location) - first)];
                }
                return [[MarklineCustomElementDeclaration alloc] initWithMarkdownIdentifier:@"description" source:source];
            } prepare:^MarklinePreparedCustomElement *(MarklineCustomElementRequest *request, MarklineCustomElementContext *context) {
                CGSize body = [context measureMarkdownWithWidth:context.maximumSize.width - 32];
                return [[MarklinePreparedCustomElement alloc] initWithWidth:context.maximumSize.width height:156 + body.height + 76 depth:0 markdownRect:CGRectMake(16, 156, body.width, body.height) accessibilityText:@"" factory:^UIView *(CGSize size, CGRect markdownRect) {
                double w = size.width, h = size.height;
                MLBusinessCardView *card = [[MLBusinessCardView alloc] initWithWidth:w height:h expanded:expanded onExpand:^{
                    MLBusinessCardViewController *owner = weakSelf;
                    if (owner) { owner->_expanded = !owner->_expanded; [owner rebuild]; }
                }];
                MLBusinessCardViewController *owner = weakSelf;
                card.favorite = owner ? owner->_favorite : NO;
                card.favoriteChanged = ^(BOOL selected) {
                    MLBusinessCardViewController *current = weakSelf;
                    if (current) current->_favorite = selected;
                };
                return card;
                }];
            } concurrent:NO];

            MarklineParam *param = [MarklineParam new];
            NSString *extra = expanded ? @"\n\n### 出发前的准备\n\n1. 带上饮用水、雨衣和充电宝。\n2. 林间小路注意防滑，与同伴保持联系。\n3. 日落前返回集合点，带走沿途产生的垃圾。" : @"";
            param.content = [NSString stringWithFormat:@"# 业务组合卡片\n\n这段文字属于同一份 Markdown，可以从这里连续选择到卡片正文。\n\n<business-card id=\"trip\">\n<image-gallery />\n<markdown id=\"description\">\n\n## 周末山野计划\n\n**集合时间：** 周六 08:30，*轻装出发*。\n\n- 顶部图片可以左右滑动。\n- 中间正文支持 **粗体**、*斜体*、列表和 `行内代码`。\n- 底部两个按钮完全由业务处理。\n\n> 山野有约，一起走进自然。%@\n\n</markdown>\n<action-buttons />\n</business-card>\n\n卡片后的正文也属于同一文档，选区和复制顺序保持连续。", extra];
            param.maxWidth = width;
            param.fontSize = 16;
            param.foregroundColor = appearance.foregroundColor;
            param.backgroundColor = appearance.backgroundColor;
            param.layoutStyle = appearance.layoutStyle;
            param.allowedCustomHTMLTags = @[@"business-card"];
            param.customElements = @[[MarklineCustomElementRegistration tag:@"business-card" structure:MarklineCustomElementStructureMarkdownContainer provider:binding]];
            MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];

            dispatch_async(dispatch_get_main_queue(), ^{
                MLBusinessCardViewController *owner = weakSelf;
                if (!owner || generation != owner->_generation) return;
                if (!document) {
                    owner.navigationItem.prompt = @"卡片准备失败";
                    return;
                }
                [owner->_documentView removeFromSuperview];
                owner->_documentView = [[MarklineView alloc] initWithDocument:document];
                owner->_documentView.backgroundColor = UIColor.systemBackgroundColor;
                owner->_documentView.frame = CGRectMake(16, 16, width, document.height);
                [owner->_scroll addSubview:owner->_documentView];
                owner->_scroll.contentSize = CGSizeMake(owner->_scroll.bounds.size.width, document.height + 40);
            });
        }
    });
}
@end
