#pragma once

// Device-independent owner/retry policy shared by WASAPI and deterministic
// tests. Actual endpoint creation and destruction stays in the attempt.
#include "black_echo_wasapi.h"
#include <limits>

namespace black::echo::detail {
inline constexpr std::int32_t kInvalidWasapiRequestV1 = -2147024809; // E_INVALIDARG

inline void AddSaturating(std::uint64_t& total, std::uint64_t value) noexcept {
    const auto limit = (std::numeric_limits<std::uint64_t>::max)();
    total += value > limit - total ? limit - total : value;
}

// Owner serialization: an attempt must release all endpoint resources before
// returning. The injected wait must check sticky cancellation. Only this
// wrapper ends the control session; a failed individual attempt never does.
template<class Attempt, class Retryable, class Wait>
[[nodiscard]] WasapiRecoveryResultV1 RunWasapiRecoveryV1(
    MixerV1& mixer, AudioControlV1& control, WasapiRecoveryOptionsV1 options,
    Attempt attempt, Retryable retryable, Wait wait) noexcept {
    WasapiRecoveryResultV1 report;
    report.terminal.result = kInvalidWasapiRequestV1;
    if (options.maxReopens > kMaxWasapiReopensV1 ||
        options.retryDelayMilliseconds > kMaxWasapiRetryDelayMillisecondsV1 ||
        !control.TryClaimStreamFromOwner()) return report;
    struct Owner {
        MixerV1& mixer;
        AudioControlV1& control;
        ~Owner() { mixer.StopAll(); control.FinishStreamFromOwner(); }
    } owner{mixer,control};

    for (;;) {
        report.terminal = attempt(mixer,control);
        ++report.attempts;
        AddSaturating(report.mixedFrames,report.terminal.mixedFrames);
        AddSaturating(report.submittedFrames,report.terminal.submittedFrames);
        AddSaturating(report.commandsApplied,report.terminal.commandsApplied);
        AddSaturating(report.commandsRejected,report.terminal.commandsRejected);
        if (report.terminal) break;
        report.lastFailure = report.terminal;
        ++report.failures;
        AddSaturating(report.mixedFramesInFailedAttempts,report.terminal.mixedFrames);
        if (!retryable(report.terminal)) break;
        if (control.StopRequested()) {
            report.stoppedWhileRecovering = true;
            break;
        }
        // attempts includes the initial attempt, reopens does not.
        if (report.attempts > options.maxReopens) {
            report.retryBudgetExhausted = true;
            break;
        }
        control.SetStreamRecoveringFromOwner();
        if (!wait(control,options.retryDelayMilliseconds) || control.StopRequested()) {
            report.stoppedWhileRecovering = true;
            break;
        }
    }
    return report;
}
// Opt-in Windows regression seam: inject one invalidation immediately after
// a real endpoint starts, then reopen through the same owner policy. Never
// called by the production entry points; not a physical disconnect.
[[nodiscard]] WasapiRecoveryResultV1 RunWasapiInjectedReopenForTestV1(
    MixerV1& mixer,AudioControlV1& control,WasapiRecoveryOptionsV1 options) noexcept;
} // namespace black::echo::detail
