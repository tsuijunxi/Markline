//
//  MarklineEngineInternal.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#import "MarklineEngine.h"
#import "MarklineParam.h"
#import "MarklineDocument.h"

#ifdef __cplusplus

#include "LayoutEnvironment.h"
#import "MarklineConfig.h"

#include <memory>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace markline_detail {

// Configuration finishes under the same lock used by every build's start barrier.
class EngineConfiguration final {
public:
    void start() {
        std::lock_guard<std::recursive_mutex> lock(mutex_);
        if (configuring_) throw std::logic_error("Markline cannot build recursively inside global configuration");
        if (started_) return;
        apply(configuration_);
        configuration_ = {};
        started_ = true;
    }

    void set(std::function<void()> configuration) {
        std::lock_guard<std::recursive_mutex> lock(mutex_);
        if (configuring_) throw std::logic_error("Markline cannot replace global configuration recursively");
        if (started_) apply(configuration);
        else configuration_ = std::move(configuration);
    }

private:
    void apply(const std::function<void()>& configuration) {
        struct Guard {
            bool& active;
            explicit Guard(bool& value) : active(value) { active = true; }
            ~Guard() { active = false; }
        } guard(configuring_);
        if (configuration) configuration();
    }

    std::recursive_mutex mutex_;
    std::function<void()> configuration_;
    bool configuring_ = false;
    bool started_ = false;
};

}

namespace md {
class RenderDocumentBuilder;
class ParagraphLayoutRuntime;
}

@interface MarklineStyle (Internal)

- (md::MarkdownLayoutStyle)coreStyle;

+ (instancetype)styleWithCoreStyle:(const md::MarkdownLayoutStyle&)style;
@end

@interface MarklineParam (Presentation)

// Internal bridge metadata for rebuilding a partially displayed streaming document.
@property (nonatomic, assign) NSInteger presentationSourceEnd;
/// Internal geometry diagnostics can inspect construction nodes before release.
@property (nonatomic, assign) BOOL retainsLayoutForInspection;

@end

@interface MarklineDocument (PlaybackScheduling)
@property (nonatomic, assign) NSTimeInterval ml_streamBuildStartedAt;
@end

@interface MarklineEngine (Internal)

+ (MarklineParam *)snapshotParam:(MarklineParam *)param;

+ (std::shared_ptr<md::RenderDocumentBuilder>)buildDocumentBuilderWithParam:(MarklineParam *)param;

+ (std::shared_ptr<md::ParagraphLayoutRuntime>)paragraphLayoutRuntimeWithParam:(MarklineParam *)param;

+ (void)handleErrorWithContent:(NSString *)content message:(NSString *)message;
@end

#endif
