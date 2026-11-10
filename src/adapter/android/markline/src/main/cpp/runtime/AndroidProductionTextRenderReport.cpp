//
//  AndroidProductionTextRenderReport.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidProductionTextRenderReport.h"

namespace md {

bool AndroidProductionTextRenderReport::ready() const {
    return decision == AndroidProductionTextRenderDecision::CommittedRenderPlan && publishable && failedCommands == 0;
}

const char* androidProductionTextRenderDecisionName(AndroidProductionTextRenderDecision decision) {
    switch (decision) {
        case AndroidProductionTextRenderDecision::CommittedRenderPlan:
            return "committed-render-plan";
        case AndroidProductionTextRenderDecision::RetryCurrentGeneration:
            return "retry-current-generation";
        case AndroidProductionTextRenderDecision::FallbackRenderer:
            return "fallback-renderer";
    }
    return "fallback-renderer";
}

} // namespace md
