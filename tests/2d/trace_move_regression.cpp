#include "replay2d.h"
#include <iostream>
#include <sstream>
#include <utility>
using namespace black::two_d;
int main() {
    InputTrace2D original;
    original.append(InputTrace2D::max_ticks, 2);
    InputTrace2D moved(std::move(original));
    if (moved.ticks() != InputTrace2D::max_ticks || moved.runs().size() != 1) return 1;
    if (original.ticks() != 0 || !original.runs().empty()) {
        std::cerr << "Moved-from trace retains stale ticks: " << original.ticks() << '\n';
        return 2;
    }
    original.append(1, 8);
    InputTrace2D assigned;
    assigned.append(3, 1);
    assigned = std::move(original);
    if (assigned.ticks() != 1 || assigned.runs().size() != 1 || assigned.runs()[0].mask != 8) return 3;
    if (original.ticks() != 0 || !original.runs().empty()) return 4;
    auto* alias = &assigned;
    assigned = std::move(*alias);
    if (assigned.ticks() != 1 || assigned.runs().size() != 1) return 5;
    std::ostringstream encoded;
    encode_trace_2d(encoded, assigned);
    std::istringstream input(encoded.str());
    const auto decoded = decode_trace_2d(input);
    if (decoded.ticks() != assigned.ticks() || decoded.runs().size() != assigned.runs().size()) return 6;
    std::cout << "Input trace move/reuse PASS\n";
}
