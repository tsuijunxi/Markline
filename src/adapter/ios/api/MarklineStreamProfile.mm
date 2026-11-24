//
//  MarklineStreamProfile.mm
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#import "MarklineStreamProfileInternal.h"
#include "StreamDocumentBuildContext.h"
#include "DiagnosticConfig.h"

@interface MarklineStreamProfile ()
@property (nonatomic, assign, readwrite) MarklineStreamParseMode parseMode;
@property (nonatomic, assign, readwrite) NSUInteger inputBytes;
@property (nonatomic, assign, readwrite) NSUInteger parsedBytes;
@property (nonatomic, assign, readwrite) NSUInteger blockCount;
@property (nonatomic, assign, readwrite) NSUInteger reusedASTBlockCount;
@property (nonatomic, assign, readwrite) NSUInteger reusedRenderObjectBlockCount;
@property (nonatomic, assign, readwrite) BOOL renderObjectReuseEnabled;
@property (nonatomic, assign, readwrite) NSTimeInterval reuseCheckDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval cloneDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval renderObjectBuildDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval measureLayoutDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval layoutSetupDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval measureDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval placementDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval nodeIdentityDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval fragmentProjectionDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval interactionIndexDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval publicationDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval parseDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval parserDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval astCloneDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval snapshotDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval layoutDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval prepareDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval baselineCommitDuration;
@property (nonatomic, assign, readwrite) NSTimeInterval totalDuration;
@property (nonatomic, copy, readwrite) NSString *fallbackReason;
@property (nonatomic, copy, readwrite) NSDictionary<NSString *, NSNumber *> *buildMetrics;
@end

@implementation MarklineStreamProfile
- (instancetype)init {
    if ((self = [super init])) { _fallbackReason = @""; _buildMetrics = @{}; }
    return self;
}
@end

static MarklineStreamParseMode parseMode(md::StreamParseMode value) {
    switch (value) {
        case md::StreamParseMode::Full: return MarklineStreamParseModeFull;
        case md::StreamParseMode::Incremental: return MarklineStreamParseModeIncremental;
        case md::StreamParseMode::Reused: return MarklineStreamParseModeReused;
        case md::StreamParseMode::FullFallback: return MarklineStreamParseModeFullFallback;
    }
    return MarklineStreamParseModeFull;
}

MarklineStreamProfile *MLMakeStreamProfile(const md::StreamBuildProfile& value) {
    MarklineStreamProfile *profile = [[MarklineStreamProfile alloc] init];
    profile.parseMode = parseMode(value.parse.mode);
    profile.inputBytes = value.parse.inputBytes;
    profile.parsedBytes = value.parse.parsedBytes;
    profile.blockCount = value.parse.blockCount;
    profile.reusedASTBlockCount = value.parse.reusedAstBlockCount;
    profile.reusedRenderObjectBlockCount = value.reusedRenderObjectBlockCount;
    profile.renderObjectReuseEnabled = value.renderObjectReuseEnabled;
#if MARKLINE_DEBUG_DIAGNOSTICS
    profile.reuseCheckDuration = static_cast<NSTimeInterval>(value.reuseCheckNanoseconds) / 1000000000.0;
    profile.cloneDuration = static_cast<NSTimeInterval>(value.cloneNanoseconds) / 1000000000.0;
    profile.renderObjectBuildDuration = static_cast<NSTimeInterval>(value.renderObjectBuildNanoseconds) / 1000000000.0;
    profile.measureLayoutDuration = static_cast<NSTimeInterval>(value.measureLayoutNanoseconds) / 1000000000.0;
    profile.layoutSetupDuration = static_cast<NSTimeInterval>(value.layoutSetupNanoseconds) / 1000000000.0;
    profile.measureDuration = static_cast<NSTimeInterval>(value.measureNanoseconds) / 1000000000.0;
    profile.placementDuration = static_cast<NSTimeInterval>(value.placementNanoseconds) / 1000000000.0;
    profile.nodeIdentityDuration = static_cast<NSTimeInterval>(value.nodeIdentityNanoseconds) / 1000000000.0;
    profile.fragmentProjectionDuration = static_cast<NSTimeInterval>(value.fragmentProjectionNanoseconds) / 1000000000.0;
    profile.interactionIndexDuration = static_cast<NSTimeInterval>(value.interactionIndexNanoseconds) / 1000000000.0;
    profile.publicationDuration = static_cast<NSTimeInterval>(value.publicationNanoseconds) / 1000000000.0;
    profile.parseDuration = static_cast<NSTimeInterval>(value.parse.parseNanoseconds) / 1000000000.0;
    profile.parserDuration = static_cast<NSTimeInterval>(value.parse.parserNanoseconds) / 1000000000.0;
    profile.astCloneDuration = static_cast<NSTimeInterval>(value.parse.astCloneNanoseconds) / 1000000000.0;
    profile.snapshotDuration = static_cast<NSTimeInterval>(value.parse.snapshotNanoseconds) / 1000000000.0;
    profile.layoutDuration = static_cast<NSTimeInterval>(value.layoutNanoseconds) / 1000000000.0;
#endif
    profile.prepareDuration = static_cast<NSTimeInterval>(value.prepareNanoseconds) / 1000000000.0;
    profile.baselineCommitDuration = static_cast<NSTimeInterval>(value.baselineCommitNanoseconds) / 1000000000.0;
    profile.totalDuration = static_cast<NSTimeInterval>(value.totalNanoseconds) / 1000000000.0;
    profile.fallbackReason = [[NSString alloc] initWithBytes:value.parse.fallbackReason.data() length:value.parse.fallbackReason.size() encoding:NSUTF8StringEncoding] ?: @"";
#if MARKLINE_DEBUG_DIAGNOSTICS
    const auto values = value.metrics.values();
    if (!values.empty()) {
        NSMutableDictionary<NSString *, NSNumber *> *metrics = [NSMutableDictionary dictionaryWithCapacity:values.size()];
        for (const auto& entry : values) {
            NSString *key = [[NSString alloc] initWithBytes:entry.first.data() length:entry.first.size() encoding:NSUTF8StringEncoding];
            if (key) metrics[key] = @(entry.second);
        }
        profile.buildMetrics = metrics;
    }
#endif
    return profile;
}
