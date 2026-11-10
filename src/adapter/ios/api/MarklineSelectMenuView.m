//
//  MarklineSelectMenuView.m
//  Markline
//
//  Created by tsuijunxi on 2026/8/2.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineSelectMenuView.h"
#import "MarklineView.h"

static CGFloat const kItemWidth = 56.0;
static CGFloat const kMenuHeight = 44.0;
static CGFloat const kEdgeMargin = 8.0;


@interface MarklineSelectMenuView ()
@property (nonatomic, strong) UIScrollView *itemsView;
@end

@implementation MarklineSelectMenuView

- (instancetype)initWithFrame:(CGRect)frame {
    if (self = [super initWithFrame:frame]) {
        self.backgroundColor = [UIColor blackColor];
        self.layer.cornerRadius = 8.0;
        self.clipsToBounds = YES;
        _itemsView = [[UIScrollView alloc] init];
        _itemsView.showsHorizontalScrollIndicator = NO;
        [self addSubview:_itemsView];
    }
    return self;
}

- (void)hide {
    self.hidden = YES;
}

- (void)showAtRect:(CGRect)bound animated:(BOOL)animated {
    [self showAtRect:bound withinRect:self.superview.bounds animated:animated];
}

- (void)showAtRect:(CGRect)bound withinRect:(CGRect)viewport animated:(BOOL)animated {
    if (CGRectIsEmpty(viewport) || CGRectIsNull(viewport)) { [self hide]; return; }
    self.hidden = NO;
    for (UIView *view in _itemsView.subviews) [view removeFromSuperview];
    NSArray *identifiers = @[@"markline.copy", @"markline.selectAll", @"markline.cancel"];
    NSArray *titles = @[@"复制", @"全选", @"取消"];
    CGFloat contentWidth = 0;
    const CGFloat availableWidth = MAX(1, viewport.size.width - kEdgeMargin * 2);
    for (NSUInteger index = 0; index < titles.count + self.selectionActions.count; ++index) {
        MarklineSelectionAction *action = index < titles.count ? nil : self.selectionActions[index - titles.count];
        UIButton *button = [self buttonWithTitle:action ? action.title : titles[index] action:@selector(selectAction:)];
        button.accessibilityIdentifier = action ? action.identifier : identifiers[index];
        CGFloat width = MIN(availableWidth, MAX(kItemWidth, [button sizeThatFits:CGSizeZero].width + 24));
        button.frame = CGRectMake(contentWidth, 0, width, kMenuHeight);
        [_itemsView addSubview:button];
        contentWidth += width;
    }
    const CGFloat width = MIN(contentWidth, availableWidth);
    self.frame = CGRectMake(0, 0, width, kMenuHeight);
    _itemsView.frame = self.bounds;
    _itemsView.contentSize = CGSizeMake(contentWidth, kMenuHeight);
    const CGFloat minX = CGRectGetMinX(viewport) + kEdgeMargin + width * 0.5;
    const CGFloat maxX = MAX(minX, CGRectGetMaxX(viewport) - kEdgeMargin - width * 0.5);
    const CGFloat centerX = MIN(MAX(minX, CGRectGetMidX(bound)), maxX);
    const CGFloat aboveY = CGRectGetMinY(bound) - 8.0 - kMenuHeight * 0.5;
    const CGFloat belowY = CGRectGetMaxY(bound) + 8.0 + kMenuHeight * 0.5;
    const CGFloat minY = CGRectGetMinY(viewport) + kEdgeMargin + kMenuHeight * 0.5;
    const CGFloat maxY = MAX(minY, CGRectGetMaxY(viewport) - kEdgeMargin - kMenuHeight * 0.5);
    self.center = CGPointMake(ceil(centerX), ceil(MIN(MAX(aboveY >= minY ? aboveY : belowY, minY), maxY)));
    
    if (animated) {
        self.alpha = 0;
        [UIView animateWithDuration:0.4 animations:^{
            self.alpha = 1.0;
        } completion:^(BOOL finished) {
        }];
    }
}

#pragma mark - Action

- (void)selectAction:(UIButton *)button {
    if (self.hidden || button.superview != self.itemsView) return;
    [self hide];
    if ([self.delegate respondsToSelector:@selector(didSelectAction:)]) {
        [self.delegate didSelectAction:button.accessibilityIdentifier];
    }
}

- (UIButton *)buttonWithTitle:(NSString *)title action:(SEL)action {
    UIButton *button = [UIButton buttonWithType:UIButtonTypeSystem];
    button.titleLabel.font = [UIFont systemFontOfSize:15.0 weight:UIFontWeightMedium];
    [button setTitle:title forState:UIControlStateNormal];
    [button setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
    button.titleLabel.textAlignment = NSTextAlignmentCenter;
    button.titleLabel.adjustsFontSizeToFitWidth = YES;
    button.titleLabel.minimumScaleFactor = 0.75;
    [button addTarget:self action:action forControlEvents:UIControlEventTouchUpInside];
    button.exclusiveTouch = YES;
    return button;
}

@end
