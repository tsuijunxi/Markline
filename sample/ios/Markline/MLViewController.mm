//
//  MLViewController.mm
//  Markline
//
//  Created by tsuijunxi on 03/13/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MLViewController.h"
#import "MLDetailViewController.h"
#import "MLPerformanceViewController.h"
#import "MLChatViewController.h"
#import "MLBusinessCardViewController.h"
#import "MLTextBenchmarkViewController.h"
#import "MLLargeMessageProfileViewController.h"
#import <Markline/Markline.h>
#include <string>


@interface MLViewController ()
@property (nonatomic, strong) NSMutableArray *dataSource;
@end

@implementation MLViewController

- (void)viewDidAppear:(BOOL)animated {
    [super viewDidAppear:animated];
    static BOOL streamProfileStarted = NO;
    if (!streamProfileStarted && [NSProcessInfo.processInfo.arguments containsObject:@"--markline-large-message-profile"]) {
        streamProfileStarted = YES;
        [self.navigationController pushViewController:[MLLargeMessageProfileViewController new] animated:NO];
        return;
    }
    static BOOL cardStarted = NO;
    if (!cardStarted && [NSProcessInfo.processInfo.arguments containsObject:@"--markline-business-card"]) {
        cardStarted = YES;
        [self.navigationController pushViewController:[MLBusinessCardViewController new] animated:NO];
        return;
    }
    static BOOL benchmarkStarted = NO;
    if (@available(iOS 16.0, *)) {
        if (!benchmarkStarted && [NSProcessInfo.processInfo.arguments containsObject:@"--markline-text-benchmark"]) {
            benchmarkStarted = YES;
            [self.navigationController pushViewController:[MLTextBenchmarkViewController new] animated:NO];
        }
    }
}

- (void)viewDidLoad {
    [super viewDidLoad];
    self.title = @"Markline Demo (Objective-C)";
    [self.tableView registerClass:[UITableViewCell class] forCellReuseIdentifier:@"UITableViewCell"];
    self.dataSource = @[@"Markline 扩展语法", @"Markline 生产样例集", @"Markline 流式渲染", @"Markline QA 聊天", @"大消息测试", @"文字性能对比（三个口径）", @"业务组合卡片", @"大消息流式统计"].mutableCopy;
    
}


#pragma mark - Table view data source

- (NSInteger)numberOfSectionsInTableView:(UITableView *)tableView {
    return 1;
}

- (NSInteger)tableView:(UITableView *)tableView numberOfRowsInSection:(NSInteger)section {
    return self.dataSource.count;
}

- (CGFloat)tableView:(UITableView *)tableView heightForRowAtIndexPath:(NSIndexPath *)indexPath {
    return 44;
}

- (UITableViewCell *)tableView:(UITableView *)tableView cellForRowAtIndexPath:(NSIndexPath *)indexPath {
    UITableViewCell *cell = [tableView dequeueReusableCellWithIdentifier:@"UITableViewCell" forIndexPath:indexPath];
    cell.textLabel.text = self.dataSource[indexPath.row];
    return cell;
}

- (void)tableView:(UITableView *)tableView didSelectRowAtIndexPath:(NSIndexPath *)indexPath {
    switch (indexPath.row) {
        case 0: {
            MLDetailViewController *vc = [[MLDetailViewController alloc] init];
            vc.plistName = @"markline_extended_grammar.plist";
            [self.navigationController pushViewController:vc animated:YES];
            break;
        }
        case 1: {
            MLDetailViewController *vc = [[MLDetailViewController alloc] init];
            vc.plistName = @"markline_production_gallery.plist";
            [self.navigationController pushViewController:vc animated:YES];
            break;
        }
        case 2: {
            MLPerformanceViewController *vc = [[MLPerformanceViewController alloc] init];
            [self.navigationController pushViewController:vc animated:YES];
            break;
        }
            
        case 3: {
            [self.navigationController pushViewController:[MLChatViewController new] animated:YES];
            break;
        }
        case 4: {
            MLDetailViewController *vc = [[MLDetailViewController alloc] init];
            vc.title = @"大消息测试";
            vc.plistName = @"markline_production_gallery.plist";
            vc.combinesSamples = YES;
            [self.navigationController pushViewController:vc animated:YES];
            break;
        }
        case 5: {
            if (@available(iOS 16.0, *)) {
                [self.navigationController pushViewController:[MLTextBenchmarkViewController new] animated:YES];
            }
            break;
        }
        case 6: {
            [self.navigationController pushViewController:[MLBusinessCardViewController new] animated:YES];
            break;
        }
        case 7: {
            [self.navigationController pushViewController:[MLLargeMessageProfileViewController new] animated:YES];
            break;
        }
        default:
            break;
    }
}

@end
