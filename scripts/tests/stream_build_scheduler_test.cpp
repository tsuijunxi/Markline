#include "StreamBuildScheduler.h"
#include <cassert>
#include <iostream>

using namespace md;
static void ready(const StreamBuildScheduler& p, uint64_t now) { assert(p.decide(true, now).kind == StreamBuildDecisionKind::Ready); }
int main() {
    for (auto mode : {StreamBuildSchedulingPolicy::Adaptive, StreamBuildSchedulingPolicy::Coalesced, StreamBuildSchedulingPolicy::PlaybackBuffered}) {
        StreamBuildScheduler p({mode, 80});
        assert(p.decide(false, 0).kind == StreamBuildDecisionKind::Idle);
        p.setDemand(false); ready(p, 0); // A consumer cannot suppress first content.
        p.started(0); p.published();
        if (mode == StreamBuildSchedulingPolicy::PlaybackBuffered)
            assert(p.decide(true, 1).kind == StreamBuildDecisionKind::DemandBlocked);
        p.setDemand(true);
        if (mode == StreamBuildSchedulingPolicy::Adaptive) ready(p, 1);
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
        if (mode != StreamBuildSchedulingPolicy::Adaptive) assert(p.decide(true, 4).kind == StreamBuildDecisionKind::Wait);
    }
    StreamBuildScheduler p({StreamBuildSchedulingPolicy::PlaybackBuffered, 80});
    p.started(10); p.published(); p.setDemand(false);
    assert(p.decide(true, 10000).kind == StreamBuildDecisionKind::DemandBlocked);
    p.setDemand(true); ready(p, 10000); // Demand wakes eligible work immediately.
    p.started(10000); p.published();
    assert(p.decide(true, 9999).delayMilliseconds == 80); // Defensive monotonic clock rollback.
    StreamBuildScheduler bounded({StreamBuildSchedulingPolicy::Coalesced, UINT32_MAX});
    bounded.started(0); bounded.published(); assert(bounded.decide(true, 1).delayMilliseconds == 999);
    StreamBuildScheduler zero({StreamBuildSchedulingPolicy::Coalesced, 0});
    zero.started(0); zero.published(); ready(zero, 0);
    std::cout << "stream scheduling: first/final/replacement urgency, continuous/slow input, demand, idle and bounds OK\n";
}
