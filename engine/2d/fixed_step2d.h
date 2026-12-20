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
    double step_;
    std::uint32_t max_steps_;
    double remainder_=0;
public:
    explicit FixedStep2D(double step=1.0/60.0,std::uint32_t max_steps=8)
        :step_(step),max_steps_(max_steps) {
        if (!std::isfinite(step) || step<=0 || !max_steps ||
            !std::isfinite(step*double(max_steps)))
            throw std::invalid_argument("invalid fixed step configuration");
    }
    double step_seconds() const noexcept { return step_; }
    void reset() noexcept { remainder_=0; }
    FixedStepResult2D advance(double elapsed) {
        if (!std::isfinite(elapsed) || elapsed<0)
            throw std::invalid_argument("invalid frame delta");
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
        return r;
    }
};
} // namespace black::two_d
