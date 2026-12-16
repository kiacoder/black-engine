#pragma once
#include "replay2d.h"

namespace black::two_d::sample {
// Save compatibility is separate from the trace encoding. Change this when
// the course or its simulation rules change.
inline constexpr auto best_run_filename="course-v1.trace"; // legacy Underpass name
inline void validate_best_run(const InputTrace2D& trace,Course2D course=Course2D::classic) {
    if (!trace.ticks()) throw std::invalid_argument("empty personal-best trace");
    ReferenceGame2D verifier(course);
    replay_trace_2d(verifier,trace);
    if (verifier.snapshot().win_tick!=trace.ticks())
        throw std::invalid_argument("personal best must end on its first winning tick");
}
inline InputTrace2D read_best_run(std::istream& stream,Course2D course=Course2D::classic) {
    auto trace=decode_trace_2d(stream);
    validate_best_run(trace,course);
    return trace;
}
} // namespace black::two_d::sample
