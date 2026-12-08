//
//  MLTableViewCell.mm
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MLTableViewCell.h"
#import <Markline/Markline.h>

#define random(r, g, b, a) [UIColor colorWithRed:(r)/255.0 green:(g)/255.0 blue:(b)/255.0 alpha:(a)/255.0]
#define randomColor random(arc4random_uniform(256), arc4random_uniform(256), arc4random_uniform(256), arc4random_uniform(256))

@implementation MLTableViewCellModel
- (MarklineParam *)param {
    if (!_param) {
        auto func = ^CustomViewParam *(NSString* name, NSDictionary<NSString*, NSString*>* attributes) {
            if ([name isEqual:@"markline-input"]) {
                CustomViewParam *param = [[CustomViewParam alloc] init];
                param.layoutFunc = ^(NSDictionary * _Nonnull attributes, double * _Nonnull width, double * _Nonnull height, double * _Nonnull depth) {
                    *width = 45;
                    *height = 16;
                    *depth = -5;
                };
                param.renderFunc = ^UIView *(NSDictionary * _Nonnull attributes, double w, double h, double d) {
                    UITextField *textField = [[UITextField alloc] initWithFrame:CGRectMake(0, 0, w, h-d)];
                    textField.font = [UIFont systemFontOfSize:12];
                    textField.text = attributes[@"base"];
                    textField.backgroundColor = [UIColor yellowColor];
                    return textField;
                };
                return param;
            }
            return nil;
        };
        
        MarklineParam *param = [[MarklineParam alloc] init];
        param.fontSize = 14.f;
        param.fontName = @"PingFangSC";
        param.content = self.rawString;
        param.maxWidth = [UIScreen mainScreen].bounds.size.width - 32.f;
//        param.backgroundColor = randomColor;
        param.lineSpace = 0.35;
        param.align = MarklineAlignNatural;
        param.generatefunc = func;
        param.allowedCustomHTMLTags = @[@"markline-input"];
        param.enableSemanticContentRightToLeft = NO;
        _param = param;
    }
    return _param;
}
@end

@interface MLTableViewCell()
@property (nonatomic, strong) MarklineView *marklineView;
@end

static NSInteger const MLToastViewTag = 0x4D4B544F;

@implementation MLTableViewCell

- (instancetype)initWithStyle:(UITableViewCellStyle)style reuseIdentifier:(nullable NSString *)reuseIdentifier {
    if (self = [super initWithStyle:style reuseIdentifier:reuseIdentifier]) {
    }
    return self;
}

- (void)setModel:(MLTableViewCellModel *)model {
    _model = model;
    [self.marklineView removeFromSuperview];
    self.marklineView = [[MarklineView alloc] initWithDocument:model.document];
    self.marklineView.delegate = (id<MarklineViewDelegate>)self;
    [self.contentView addSubview:self.marklineView];
    [self setNeedsLayout];
}

- (void)layoutSubviews {
    [super layoutSubviews];
    self.marklineView.frame = CGRectMake(16, 12, MAX(0, CGRectGetWidth(self.contentView.bounds) - 32), MAX(0, CGRectGetHeight(self.contentView.bounds) - 24));
}

#pragma mark - MarklineViewDelegate

- (MarklineEventDisposition)marklineView:(MarklineView *)mkView handleEvent:(MarklineEvent *)event {
    if (![event isKindOfClass:[MarklineActivateEvent class]]) return MarklineEventDispositionContinue;
    MarklineActivateEvent *activateEvent = (MarklineActivateEvent *)event;
    NSString *elementName = nil;
    switch (activateEvent.target.role) {
        case MarklineEventTargetRoleLink: elementName = @"链接"; break;
        case MarklineEventTargetRoleImage: elementName = @"图片"; break;
        case MarklineEventTargetRoleTask: elementName = @"任务"; break;
        case MarklineEventTargetRoleNone: return MarklineEventDispositionContinue;
    }
    [self showToast:[NSString stringWithFormat:@"%@元素被点击", elementName]];
    return MarklineEventDispositionContinue;
}

- (void)marklineView:(MarklineView * _Nonnull)mkView didChangeState:(MarklineState)state {
    if (self.delegate) {
        [self.delegate isInSelecting:state == MarklineStateSelecting];
    }
}

- (void)showToast:(NSString *)message {
    UIWindow *container = self.window;
    if (!container) return;
    [[container viewWithTag:MLToastViewTag] removeFromSuperview];

    UILabel *toast = [[UILabel alloc] init];
    toast.tag = MLToastViewTag;
    toast.text = message;
    toast.textColor = UIColor.whiteColor;
    toast.backgroundColor = [UIColor.blackColor colorWithAlphaComponent:0.78];
    toast.font = [UIFont systemFontOfSize:14];
    toast.textAlignment = NSTextAlignmentCenter;
    toast.layer.cornerRadius = 6;
    toast.layer.masksToBounds = YES;
    toast.alpha = 0;

    CGSize textSize = [toast sizeThatFits:CGSizeMake(CGRectGetWidth(container.bounds) - 64, 44)];
    CGFloat width = MIN(CGRectGetWidth(container.bounds) - 32, textSize.width + 32);
    CGFloat height = MAX(40, textSize.height + 16);
    CGFloat bottom = container.safeAreaInsets.bottom + 56;
    toast.frame = CGRectMake((CGRectGetWidth(container.bounds) - width) * 0.5, CGRectGetHeight(container.bounds) - bottom - height, width, height);
    [container addSubview:toast];

    [UIView animateWithDuration:0.2 animations:^{
        toast.alpha = 1;
    } completion:^(BOOL finished) {
        [UIView animateWithDuration:0.2 delay:1.2 options:UIViewAnimationOptionCurveEaseInOut animations:^{
            toast.alpha = 0;
        } completion:^(BOOL innerFinished) {
            [toast removeFromSuperview];
        }];
    }];
}

@end
