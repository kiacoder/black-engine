#include "deferred_retirement.h"
#include <cstdlib>
#include <iostream>
#include <memory>

namespace {

// Probe object that counts live instances so tests can verify that retired
// items are genuinely released, not merely forgotten.
struct Probe {
    static int live;
    Probe() { ++live; }
    Probe(const Probe&) { ++live; }
    Probe& operator=(const Probe&) = delete;
    ~Probe() { --live; }
};
int Probe::live = 0;

} // namespace

int main() {
    int failures = 0;
    auto check = [&](bool v, const char* m) {
        if (!v) { std::cerr << "FAIL: " << m << '\n'; ++failures; }
    };

    check(black::DeferredRetirement<Probe>().Empty(), "fresh retirement queue is empty");

    // Pending items survive every sweep until tagged.
    {
        black::DeferredRetirement<Probe> retirement;
        retirement.Retire(Probe{});
        check(retirement.Size() == 1 && Probe::live == 1, "retire holds the item");
        check(retirement.Sweep(0) == 0 && retirement.Sweep(UINT64_MAX - 1) == 0, "untagged item survives sweeps");
        check(Probe::live == 1, "untagged item stays alive after sweeps");
        retirement.TagPendingWith(5);
        check(retirement.Sweep(4) == 0, "tagged item survives fence below its value");
        check(retirement.Sweep(5) == 1, "tagged item releases once fence reaches its value");
        check(retirement.Empty() && Probe::live == 0, "released item is destroyed");
    }

    // Tagging marks exactly the currently pending batch; later retires stay pending.
    {
        black::DeferredRetirement<Probe> retirement;
        retirement.Retire(Probe{});
        retirement.TagPendingWith(10);
        retirement.Retire(Probe{});
        check(retirement.Sweep(10) == 1 && retirement.Size() == 1, "only the tagged batch releases");
        check(Probe::live == 1, "later retirement stays alive");
        retirement.TagPendingWith(20);
        check(retirement.Sweep(15) == 0 && retirement.Sweep(20) == 1, "second batch waits for its own fence value");
        check(retirement.Empty() && Probe::live == 0, "queue empties after both batches release");
    }

    // Multiple items release together; Clear frees everything unconditionally.
    {
        black::DeferredRetirement<Probe> retirement;
        retirement.Retire(Probe{});
        retirement.Retire(Probe{});
        check(Probe::live == 2, "two items held");
        retirement.TagPendingWith(7);
        retirement.Retire(Probe{});
        check(retirement.Sweep(7) == 2 && Probe::live == 1, "batch releases together, pending item survives");
        retirement.Clear();
        check(retirement.Empty() && Probe::live == 0, "clear releases remaining items");
    }

    // Fence values occupy the full numeric domain; pending state is separate.
    // These are CPU policy tests, not actual GPU submission values.
    {
        black::DeferredRetirement<Probe> retirement;
        retirement.Retire(Probe{});
        retirement.TagPendingWith(UINT64_MAX);
        retirement.Retire(Probe{});
        check(retirement.Sweep(UINT64_MAX - 1) == 0, "upper-bound tag waits for completion");
        int callbackCount = 0;
        check(retirement.Sweep(UINT64_MAX, [&](Probe&&) { ++callbackCount; }) == 1 &&
              callbackCount == 1 && retirement.Size() == 1,
              "callback sweep releases tagged item but preserves pending item");
        retirement.TagPendingWith(0);
        check(retirement.Sweep(0) == 1 && retirement.Empty(),
              "explicit zero tag is distinct from pending state");
    }

    // Shared ownership: two held copies of one item keep it alive until both release.
    {
        black::DeferredRetirement<std::shared_ptr<int>> retirement;
        auto value = std::make_shared<int>(42);
        retirement.Retire(value);
        retirement.Retire(value);
        check(value.use_count() == 3, "both retirements own a copy");
        retirement.TagPendingWith(3);
        check(retirement.Sweep(3) == 2, "both copies release together");
        check(value.use_count() == 1, "shared item survives while caller holds it");
    }

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
