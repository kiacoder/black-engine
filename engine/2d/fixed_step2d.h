#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace black::two_d {
struct FixedStepResult2D {
    std::uint32_t steps=0;
    double alpha=0; // interpolation fraction in [0,1)
    double dropped_seconds=0;
};
class FixedStep2D {
    double step_=1.0/60.0;
    std::uint32_t max_steps_=8;
    double remainder_=0;
public:
    FixedStep2D() noexcept = default;
#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
    // Legacy throwing conveniences remain available in exception-enabled builds.
    explicit FixedStep2D(double step,std::uint32_t max_steps=8) {
        if (!try_configure(step,max_steps))
            throw std::invalid_argument("invalid fixed step configuration");
    }
#endif
    // Successful reconfiguration resets the accumulator; failure changes nothing.
    [[nodiscard]] bool try_configure(double step,std::uint32_t max_steps=8) noexcept {
        if (!std::isfinite(step) || step<=0 || !max_steps ||
            !std::isfinite(step*double(max_steps))) return false;
        step_=step;
        max_steps_=max_steps;
        reset();
        return true;
    }
    double step_seconds() const noexcept { return step_; }
    void reset() noexcept { remainder_=0; }
    // Invalid elapsed values leave both the accumulator and output unchanged.
    [[nodiscard]] bool try_advance(double elapsed,FixedStepResult2D& out) noexcept {
        if (!std::isfinite(elapsed) || elapsed<0) return false;
        const double budget=step_*double(max_steps_);
        const double accepted=std::min(elapsed,budget);
        FixedStepResult2D r{};
        r.dropped_seconds=elapsed-accepted;
        // Work in dimensionless step units; split the quotient consistently.
        const double units=accepted>=budget?double(max_steps_):
            std::min(accepted/step_,double(max_steps_));
        double whole=0;
        const double fraction=std::modf(units,&whole);
        r.steps=static_cast<std::uint32_t>(whole);
        double phase=remainder_+fraction;
        if (phase>=1.0) {
            phase-=1.0;
            if (r.steps<max_steps_) ++r.steps;
            else r.dropped_seconds+=step_;
        }
        remainder_=std::min(phase,std::nextafter(1.0,0.0));
        r.alpha=remainder_;
        out=r;
        return true;
    }
#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
    FixedStepResult2D advance(double elapsed) {
        FixedStepResult2D result{};
        if (!try_advance(elapsed,result))
            throw std::invalid_argument("invalid frame delta");
        return result;
    }
#endif
};
} // namespace black::two_d
