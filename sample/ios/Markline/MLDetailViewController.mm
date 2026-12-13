//
//  MLDetailViewController.mm
//  Markline
//
//  Created by tsuijunxi on 18/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MLDetailViewController.h"
#import "MLTableViewCell.h"
#import "MLSearchViewController.h"
#import <Markline/Markline.h>
#import "MLSampleTheme.h"

@interface MLDetailViewController () <MLTableViewCellDelegate>
@property (nonatomic, strong) UILabel *label;
@property (nonatomic, strong) UIActivityIndicatorView *loadingView;
@property (nonatomic, strong) NSMutableArray<MLTableViewCellModel *> *dataSource;
@property (nonatomic, strong) UIFont *font;
@property (nonatomic) NSUInteger buildGeneration;
@end

@implementation MLDetailViewController

- (void)viewDidLoad {
    [super viewDidLoad];
    [MarklineEngine registerFont:@"PingFangSC" regularName:@"PingFangSC-Regular" semiBoldName:@"PingFangSC-Semibold" boldName:@"PingFangSC-Bold"];
    
    self.view.backgroundColor = UIColor.systemBackgroundColor;
    self.navigationItem.rightBarButtonItem = [[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemSearch target:self action:@selector(showSearch)];
    self.navigationItem.rightBarButtonItem.accessibilityLabel = @"正文搜索";
    [self showTableView];
    self.loadingView = [[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleGray];
    self.loadingView.center = CGPointMake([UIScreen mainScreen].bounds.size.width * 0.5, [UIScreen mainScreen].bounds.size.height * 0.5 - 88);
    [self.view addSubview:self.loadingView];
    self.navigationItem.rightBarButtonItem.enabled = NO;
    [self loadData];
}

- (void)traitCollectionDidChange:(UITraitCollection *)previous {
    [super traitCollectionDidChange:previous];
    if (previous && [self.traitCollection hasDifferentColorAppearanceComparedToTraitCollection:previous]) [self loadData];
}

- (void)loadData {
    NSUInteger generation = ++self.buildGeneration;
    UITraitCollection *traits = self.traitCollection;
    [self.loadingView startAnimating];
    // Snapshot theme on the main thread; workers receive concrete colors.
    MarklineParam *appearance = [MarklineParam new];
    MLSampleApplyTheme(appearance, traits);
    dispatch_async(dispatch_get_global_queue(0, 0), ^{
        self.font = [UIFont systemFontOfSize:16];
        NSString *plistPath = [[NSBundle mainBundle] pathForResource:self.plistName ofType:nil];
        NSMutableArray *dataSource = [NSMutableArray array];
        NSArray<NSString *> *samples = [NSArray arrayWithContentsOfFile:plistPath];
        if (self.combinesSamples && samples.count > 0) {
            samples = @[[samples componentsJoinedByString:@"\n\n"]];
        }
        [samples enumerateObjectsUsingBlock:^(NSString * _Nonnull rawString, NSUInteger idx, BOOL * _Nonnull stop) {
            MLTableViewCellModel *model = [[MLTableViewCellModel alloc] init];
            model.rawString = rawString;
            model.index = idx + 1;
            model.param.foregroundColor = appearance.foregroundColor;
            model.param.backgroundColor = appearance.backgroundColor;
            model.param.layoutStyle = appearance.layoutStyle;
            model.document = [MarklineEngine buildDocumentWithParam:model.param];
            model.height = 24 + (model.document ? model.document.height : 0);
            [dataSource addObject:model];
        }];
        dispatch_async(dispatch_get_main_queue(), ^{
            if (generation != self.buildGeneration) return;
            CGPoint offset = self.tableView.contentOffset;
            self.dataSource = dataSource;
            self.navigationItem.rightBarButtonItem.enabled = dataSource.count > 0;
            [self.tableView reloadData];
            [self.tableView layoutIfNeeded];
            self.tableView.contentOffset = offset;
            [self.loadingView stopAnimating];
        });
    });
}

- (void)showSearch {
    if (self.dataSource.count == 0) return;
    // Include every sample on this page, including rows outside the viewport.
    NSMutableArray<NSString *> *contents = [NSMutableArray arrayWithCapacity:self.dataSource.count];
    for (MLTableViewCellModel *model in self.dataSource) {
        [contents addObject:model.rawString];
    }
    MarklineParam *param = [self.dataSource.firstObject.param copy];
    param.content = [contents componentsJoinedByString:@"\n\n"];
    [self.navigationController pushViewController:[[MLSearchViewController alloc] initWithParam:param] animated:YES];
}

- (void)showTableView {
    [self.tableView registerClass:[MLTableViewCell class] forCellReuseIdentifier:@"MLTableViewCell"];
    self.tableView.estimatedRowHeight = 0.f;
    self.tableView.frame = CGRectMake(0, 0, self.view.frame.size.width, self.view.frame.size.height);
    self.tableView.separatorStyle = UITableViewCellSeparatorStyleNone;
    self.tableView.delegate = self;
    self.tableView.dataSource = self;
}

#pragma mark - Table view data source

- (NSInteger)numberOfSectionsInTableView:(UITableView *)tableView {
    return 1;
}

- (NSInteger)tableView:(UITableView *)tableView numberOfRowsInSection:(NSInteger)section {
    return self.dataSource.count;
}

- (CGFloat)tableView:(UITableView *)tableView heightForRowAtIndexPath:(NSIndexPath *)indexPath {
    MLTableViewCellModel *model = self.dataSource[indexPath.row];
    return MAX(model.height, 0.f);
}

- (UITableViewCell *)tableView:(UITableView *)tableView cellForRowAtIndexPath:(NSIndexPath *)indexPath {
    MLTableViewCell *cell = [tableView dequeueReusableCellWithIdentifier:@"MLTableViewCell" forIndexPath:indexPath];
    cell.model = self.dataSource[indexPath.row];
    cell.delegate = (id<MLTableViewCellDelegate>)self;
    return cell;
}

#pragma mark - MLTableViewCellDelegate

- (void)isInSelecting:(BOOL)selecting {
    // Keep programmatic edge scrolling available while selection owns the drag.
    self.tableView.panGestureRecognizer.enabled = !selecting;
}

@end
