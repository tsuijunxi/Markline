//
//  stream_build_scheduler_test.cpp
//  Markline
//
//  Created by tsuijunxi on 12/15/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "StreamBuildScheduler.h"
#include "PlaybackBuildBudget.h"
#include <cmath>
#include <limits>
#include <cassert>
#include <iostream>

using namespace md;
static void ready(const StreamBuildScheduler& p, uint64_t now) { assert(p.decide(true, now).kind == StreamBuildDecisionKind::Ready); }
// Controlled online model: input is faster than playback, a build takes 12ms,
// and all accumulated input is selected at build start. This checks the actual
// tradeoff (fewer builds without starvation), rather than only estimator values.
struct Simulation { int builds = 0; int waitingMilliseconds = 0; };
static Simulation simulate(double lead, int inputInterval) {
    Simulation result;
    double received = 0, built = 0, played = 0, selected = 0;
    int readyAt = -1;
    bool started = false;
    const int lastInput = 99 * inputInterval;
    for (int now = 0; now <= lastInput + 1000; ++now) {
        if (now <= lastInput && now % inputInterval == 0) received += 5;
        if (readyAt >= 0 && now >= readyAt) { built = selected; readyAt = -1; started = true; }
        if (started) {
            const double take = std::min(0.05, std::max(0.0, built - played));
            played += take;
            if (take < 0.05 - 1e-8 && received > built && now < lastInput) ++result.waitingMilliseconds;
        }
        if (readyAt < 0 && received > built &&
            (!started || now >= lastInput || (built - played) / 50 <= lead)) {
            selected = received; readyAt = now + 12; ++result.builds;
        }
    }
    return result;
}
int main() {
    for (auto mode : {StreamBuildSchedulingPolicy::Adaptive, StreamBuildSchedulingPolicy::Coalesced, StreamBuildSchedulingPolicy::PlaybackBuffered}) {
        StreamBuildScheduler p({mode, 80});
        assert(p.decide(false, 0).kind == StreamBuildDecisionKind::Idle);
        p.setDemand(false); ready(p, 0); // A consumer cannot suppress first content.
        p.started(0); p.published();
        if (mode == StreamBuildSchedulingPolicy::PlaybackBuffered)
            assert(p.decide(true, 1).kind == StreamBuildDecisionKind::DemandBlocked);
        p.setDemand(true);
        if (mode != StreamBuildSchedulingPolicy::Coalesced) ready(p, 1);
        else {
            for (uint64_t input = 20; input < 80; input += 20) {
                p.inputChanged(false, false); // Continuous input does not reset a debounce deadline.
                auto d = p.decide(true, input);
                assert(d.kind == StreamBuildDecisionKind::Wait && d.delayMilliseconds == 80 - input);
            }
            ready(p, 80);
            ready(p, 500); // Slow input has no unnecessary extra wait.
        }
        p.setDemand(false); p.inputChanged(false, true); ready(p, 1); // Final never waits for playback.
        p.started(2); p.published();
        p.inputChanged(true, false); p.inputChanged(false, false); ready(p, 3); // Appends preserve replacement urgency.
        p.started(3);
        ready(p, 4); // Failed/empty first replacement does not leave stale output as the baseline.
        p.published(); p.setDemand(true);
        if (mode == StreamBuildSchedulingPolicy::Coalesced) assert(p.decide(true, 4).kind == StreamBuildDecisionKind::Wait);
    }
    StreamBuildScheduler p({StreamBuildSchedulingPolicy::PlaybackBuffered, 80});
    p.started(10); p.published(); p.setDemand(false);
    assert(p.decide(true, 10000).kind == StreamBuildDecisionKind::DemandBlocked);
    p.setDemand(true); ready(p, 10000); // Demand wakes eligible work immediately.
    p.started(10000); p.published();
    ready(p, 9999); // Playback safety demand bypasses fixed throttling, even in clock rollback.
    StreamBuildScheduler bounded({StreamBuildSchedulingPolicy::Coalesced, UINT32_MAX});
    bounded.started(0); bounded.published(); assert(bounded.decide(true, 1).delayMilliseconds == 999);
    StreamBuildScheduler zero({StreamBuildSchedulingPolicy::Coalesced, 0});
    zero.started(0); zero.published(); ready(zero, 0);
    PlaybackBuildBudget budget;
    assert(budget.leadSeconds() == 0.5);
    budget.observePreparation(0.010); budget.observeMount(0.002);
    assert(std::abs(budget.leadSeconds() - 0.068) < 1e-12);
    budget.observePreparation(0.100); // A slow build raises the safety lead immediately.
    assert(std::abs(budget.leadSeconds() - 0.203) < 1e-12);
    budget.observePreparation(0.001); // Fast builds do not instantly erase a recent spike.
    assert(std::abs(budget.leadSeconds() - 0.188) < 1e-12);
    const auto valid = budget.leadSeconds();
    budget.observePreparation(std::numeric_limits<double>::quiet_NaN());
    budget.observeMount(-1); assert(budget.leadSeconds() == valid);
    // With known constant 10ms build latency, the 68ms lead leaves positive
    // buffer at completion. A fixed 80ms throttle could violate that deadline.
    p.started(1000); p.published(); p.setDemand(true); ready(p, 1010);
    PlaybackBuildBudget measured;
    measured.observePreparation(0.010); measured.observeMount(0.002);
    for (int interval : {10, 15, 20, 25}) {
        const auto baseline = simulate(0.5, interval);
        const auto deadline = simulate(measured.leadSeconds(), interval);
        assert(deadline.builds < baseline.builds);
        assert(deadline.waitingMilliseconds == 0);
        assert(baseline.waitingMilliseconds == 0);
    }
    std::cout << "stream scheduling: first/final/replacement urgency, continuous/slow input, demand, idle and bounds OK\n";
}
