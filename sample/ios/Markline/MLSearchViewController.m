//
//  MLSearchViewController.m
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MLSearchViewController.h"
#import <Markline/Markline.h>

@interface MLSearchViewController () <UISearchBarDelegate>
@property (nonatomic, strong) UISearchBar *searchBar;
@property (nonatomic, strong) UISwitch *caseSwitch;
@property (nonatomic, strong) UILabel *statusLabel;
@property (nonatomic, strong) UIScrollView *scrollView;
@property (nonatomic, strong) MarklineView *marklineView;
@property (nonatomic, strong) MarklineDocument *document;
@property (nonatomic, strong) NSOperationQueue *worker;
@property (nonatomic, assign) NSUInteger searchRevision;
@property (nonatomic, assign) NSUInteger buildRevision;
@property (nonatomic, assign) CGFloat requestedWidth;
@property (nonatomic, assign) BOOL active;
@end

@implementation MLSearchViewController

- (void)viewDidLoad {
    [super viewDidLoad];
    self.title = @"正文搜索";
    self.view.backgroundColor = UIColor.systemBackgroundColor;
    self.worker = [[NSOperationQueue alloc] init];
    self.worker.maxConcurrentOperationCount = 1;
    self.worker.qualityOfService = NSQualityOfServiceUserInitiated;

    self.searchBar = [[UISearchBar alloc] init];
    self.searchBar.placeholder = @"搜索正文";
    self.searchBar.searchBarStyle = UISearchBarStyleMinimal;
    self.searchBar.showsCancelButton = YES;
    self.searchBar.delegate = self;
    self.searchBar.accessibilityIdentifier = @"search-query-ios";

    UILabel *caseLabel = [[UILabel alloc] init];
    caseLabel.text = @"区分大小写";
    self.caseSwitch = [[UISwitch alloc] init];
    self.caseSwitch.accessibilityLabel = caseLabel.text;
    [self.caseSwitch addTarget:self action:@selector(scheduleSearch) forControlEvents:UIControlEventValueChanged];
    UIStackView *options = [[UIStackView alloc] initWithArrangedSubviews:@[caseLabel, self.caseSwitch]];
    options.axis = UILayoutConstraintAxisHorizontal;
    options.alignment = UIStackViewAlignmentCenter;
    options.distribution = UIStackViewDistributionEqualSpacing;

    self.statusLabel = [[UILabel alloc] init];
    self.statusLabel.font = [UIFont systemFontOfSize:14];
    self.statusLabel.textColor = UIColor.secondaryLabelColor;
    self.statusLabel.text = @"构建中";
    self.statusLabel.accessibilityIdentifier = @"search-status-ios";
    self.scrollView = [[UIScrollView alloc] init];
    self.scrollView.keyboardDismissMode = UIScrollViewKeyboardDismissModeOnDrag;
    UIStackView *stack = [[UIStackView alloc] initWithArrangedSubviews:@[self.searchBar, options, self.statusLabel, self.scrollView]];
    stack.axis = UILayoutConstraintAxisVertical;
    stack.spacing = 12;
    stack.translatesAutoresizingMaskIntoConstraints = NO;
    [self.view addSubview:stack];
    [NSLayoutConstraint activateConstraints:@[
        [stack.leadingAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.leadingAnchor constant:16],
        [stack.trailingAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.trailingAnchor constant:-16],
        [stack.topAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.topAnchor],
        [stack.bottomAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.bottomAnchor],
    ]];
}

- (void)viewWillAppear:(BOOL)animated {
    [super viewWillAppear:animated];
    self.active = YES;
    if (self.document) [self scheduleSearch];
}

- (void)viewWillDisappear:(BOOL)animated {
    [super viewWillDisappear:animated];
    self.active = NO;
    ++self.searchRevision;
    [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(searchDocument) object:nil];
    [self.searchBar resignFirstResponder];
}

- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGFloat width = CGRectGetWidth(self.view.safeAreaLayoutGuide.layoutFrame) - 32;
    if (width <= 0 || fabs(width - self.requestedWidth) < 0.5) return;
    self.requestedWidth = width;
    NSUInteger revision = ++self.buildRevision;
    ++self.searchRevision;
    [self.marklineView clearSearchHighlights];
    self.statusLabel.text = @"构建中";
    MarklineParam *param = [[MarklineParam alloc] init];
    param.content = [self source];
    param.maxWidth = width;
    param.fontSize = 16;
    __weak typeof(self) weakSelf = self;
    [self.worker addOperationWithBlock:^{
        MarklineDocument *document = [MarklineEngine buildDocumentWithParam:param];
        dispatch_async(dispatch_get_main_queue(), ^{
            MLSearchViewController *controller = weakSelf;
            if (!controller || revision != controller.buildRevision) return;
            if (!document) {
                controller.statusLabel.text = @"构建失败";
                return;
            }
            MarklineView *view = [[MarklineView alloc] initWithDocument:document];
            if (!view) {
                controller.statusLabel.text = @"构建失败";
                return;
            }
            [controller.marklineView removeFromSuperview];
            controller.document = document;
            controller.marklineView = view;
            view.translatesAutoresizingMaskIntoConstraints = NO;
            [controller.scrollView addSubview:view];
            [NSLayoutConstraint activateConstraints:@[
                [view.leadingAnchor constraintEqualToAnchor:controller.scrollView.contentLayoutGuide.leadingAnchor],
                [view.trailingAnchor constraintEqualToAnchor:controller.scrollView.contentLayoutGuide.trailingAnchor],
                [view.topAnchor constraintEqualToAnchor:controller.scrollView.contentLayoutGuide.topAnchor],
                [view.bottomAnchor constraintEqualToAnchor:controller.scrollView.contentLayoutGuide.bottomAnchor],
                [view.widthAnchor constraintEqualToAnchor:controller.scrollView.frameLayoutGuide.widthAnchor],
                [view.heightAnchor constraintEqualToConstant:document.height],
            ]];
            [controller scheduleSearch];
        });
    }];
}

- (void)searchBar:(UISearchBar *)searchBar textDidChange:(NSString *)searchText {
    [self scheduleSearch];
}

- (void)searchBarSearchButtonClicked:(UISearchBar *)searchBar {
    [searchBar resignFirstResponder];
    [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(searchDocument) object:nil];
    [self searchDocument];
}

- (void)searchBarCancelButtonClicked:(UISearchBar *)searchBar {
    searchBar.text = @"";
    [searchBar resignFirstResponder];
    [self scheduleSearch];
}

- (void)scheduleSearch {
    ++self.searchRevision;
    [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(searchDocument) object:nil];
    [self.marklineView clearSearchHighlights];
    if (!self.document) return;
    self.statusLabel.text = self.searchBar.text.length ? @"搜索中" : @"0 处匹配";
    if (self.active && self.searchBar.text.length) [self performSelector:@selector(searchDocument) withObject:nil afterDelay:0.2];
}

- (void)searchDocument {
    if (!self.active || !self.document || !self.searchBar.text.length) return;
    MarklineDocument *source = self.document;
    NSString *query = [self.searchBar.text copy];
    BOOL sensitive = self.caseSwitch.on;
    NSUInteger ticket = ++self.searchRevision;
    __weak typeof(self) weakSelf = self;
    [self.worker addOperationWithBlock:^{
        NSArray<MarklineSelectionSnapshot *> *matches = [source findText:query caseSensitive:sensitive limit:1000];
        dispatch_async(dispatch_get_main_queue(), ^{
            MLSearchViewController *controller = weakSelf;
            // Query order and source-document identity are checked independently.
            if (!controller.active || ticket != controller.searchRevision || source != controller.document) return;
            if (![controller.marklineView applySearchResults:matches fromDocument:source]) return;
            controller.marklineView.activeSearchResultIndex = matches.count ? 0 : -1;
            controller.statusLabel.text = [NSString stringWithFormat:@"%lu 处匹配", (unsigned long)matches.count];
        });
    }];
}

- (NSString *)source {
    return @"# Markline 文档\n\n"
        @"共享排版内核负责字形、换行与基线，平台负责画布和原生控件。\n\n"
        @"阅读 **排版原理** 与 [Guide](https://example.com/source-only \"metadata-only\")。\n\n"
        @"Guide 记录构建参数、布局结果和文档生命周期。\n\n"
        @"## 多语言\n\nStraße 与 STRASSE；组合重音 é；中文和 العربية 123。\n\n"
        @"## 阶段\n\n| 内容 | 参考 |\n| --- | --- |\n| 字体与换行 | Guide |\n| 片段与索引 | 排版结果 |\n\n"
        @"## 代码\n\n```kotlin\nval title = \"Guide\"\nval paragraph = \"排版\"\n```\n\n"
        @"文档发布后，绘制和交互使用同一版排版结果。";
}

- (void)dealloc {
    [_worker cancelAllOperations];
}

@end
