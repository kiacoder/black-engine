// CPU-only deterministic qualification of the production GL fence tracker.
#include "rhi/rhi_gl_completion.h"
#include <cassert>
#include <iostream>
#include <map>
#include <set>

using black::rhi::detail::GlCompletion;
using black::rhi::detail::GlFencePoll;
int main() {
    GlCompletion<unsigned, 4> timeline;
    unsigned next = 0;
    bool allocationFails = false;
    std::map<unsigned, GlFencePoll> states;
    std::set<unsigned> live;
    auto create = [&]() {
        if (allocationFails) return 0u;
        live.insert(++next);
        states[next] = GlFencePoll::Pending;
        return next;
    };
    auto poll = [&](unsigned sync) { assert(live.contains(sync)); return states.at(sync); };
    auto destroy = [&](unsigned sync) { assert(live.erase(sync) == 1); };
    auto issue = [&] { return timeline.Issue(create, poll, destroy); };

    assert(issue() == 1 && timeline.Known() == 0);
    assert(issue() == 2 && timeline.PollCompleted(poll, destroy) == 0);
    states[1] = GlFencePoll::Complete;
    assert(timeline.PollCompleted(poll, destroy) == 1);
    states[2] = GlFencePoll::Failed;
    assert(timeline.PollCompleted(poll, destroy) == 1 && live.empty());

    allocationFails = true;
    assert(issue() == 3 && timeline.Known() == 1);
    assert(!timeline.WaitThrough(3, poll, destroy));
    allocationFails = false;
    timeline.TrackLatest(create, destroy);
    assert(live.size() == 1);
    assert(!timeline.WaitThrough(3, poll, destroy));
    states[next] = GlFencePoll::Complete;
    assert(timeline.WaitThrough(3, poll, destroy) && timeline.Known() == 3);
    assert(!timeline.WaitThrough(4, poll, destroy));

    for (unsigned i = 4; i <= 200; ++i) {
        assert(issue() == i);
        assert(live.size() <= 4 && timeline.Known() == 3);
    }
    const unsigned oldest = *live.begin();
    states[oldest] = GlFencePoll::Complete;
    assert(timeline.PollCompleted(poll, destroy) == 4);
    states[next] = GlFencePoll::Complete;
    assert(timeline.WaitThrough(200, poll, destroy));
    assert(timeline.Known() == 200 && live.empty());

    assert(issue() == 201 && issue() == 202);
    timeline.ProveAll(destroy);
    assert(timeline.Known() == 202 && live.empty());
    assert(issue() == 203);
    timeline.Clear(destroy);
    assert(live.empty() && timeline.Known() == 202);
    std::cout << "PASS: bounded GL marker tracking, no false completions, allocation failure, timeout, coalescing, explicit proof and teardown\n";
}
