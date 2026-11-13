#include "process_diagnostics.h"
#include <cstdlib>
#include <iostream>

int main() {
    int failures = 0;
    auto check = [&](bool v, const char* m) {
        if (!v) { std::cerr << "FAIL: " << m << '\n'; ++failures; }
    };

    // RAM accounting must always work; two calls give a usable snapshot.
    const auto first = black::QueryProcessDiagnostics();
    check(first.ramWorkingSetBytes > 0, "working set is reported");
    check(first.ramPrivateBytes > 0, "private commit is reported");
    check(first.ramWorkingSetBytes <= first.ramPrivateBytes + (256ull << 20),
          "working set is not absurdly larger than private commit");

    // A second call must be safe (PDH query rebuild/collect paths).
    const auto second = black::QueryProcessDiagnostics();
    check(second.ramWorkingSetBytes > 0, "second query keeps RAM reporting");
    check(second.gpuUtilizationPercent >= 0.0, "utilization is never negative");
    if (!second.gpuCountersAvailable) {
        std::cout << "note: GPU counters unavailable in this environment; RAM paths verified only\n";
    }
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
