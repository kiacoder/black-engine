#pragma once

#include "black_echo.h"
#include "black_math.h"
#include <array>

namespace black::echo {

// Black Engine's right-handed world: +Y up, -Z forward by default. World
// distances use metres (or the same consistent scale for all inputs).
struct SpatialListenerV1 {
    math::Vec3 position{};
    math::Vec3 forward{0,0,-1};
    math::Vec3 up{0,1,0};
    math::Vec3 velocity{}; // metres per second
};

struct SpatialEmitterV1 {
    math::Vec3 position{};
    float gain=1.0f;
    float nearDistance=1.0f;  // full gain inside this radius
    float farDistance=50.0f;  // zero gain at and beyond this radius
    float rolloff=1.0f;       // inverse-distance factor, [0, 16]
    bool loop=false;
    math::Vec3 velocity{}; // metres per second
    float dopplerStrength=1.0f; // [0,1], zero disables
    std::uint32_t transitionMilliseconds=0; // optional mixer smoothing
};

struct SpatialEvaluationV1 {
    double distance=0;
    float attenuation=0;
    VoiceParamsV1 voice{};
};

// Game-side bounded axis-aligned acoustic proxies. A positive-length
// interior crossing accumulates material loss in dB per metre. Adjacent
// or overlapping boxes are independent authored layers (no union).
inline constexpr std::size_t kMaxAcousticOccludersV1 = 4096;
struct AcousticOccluderV1 {
    math::Vec3 minimum{};
    math::Vec3 maximum{};
    float broadLossDbPerMetre=0.0f; // [0,120], all frequencies
    float extraHighLossDbPerMetre=0.0f; // [0,120], relative to low band
};

struct AcousticEvaluationV1 {
    SpatialEvaluationV1 spatial{};
    double crossedMetres=0;
    std::uint32_t occluders=0;
    float transmission=1;
    float highFrequencyGain=1;
};

class PreparedSpatialListenerV1 {
public:
    [[nodiscard]] explicit operator bool() const noexcept { return valid_; }
private:
    std::array<double,3> position_{};
    std::array<double,3> right_{};
    std::array<double,3> velocity_{};
    bool valid_=false;
    friend bool PrepareSpatialListenerV1(SpatialListenerV1,PreparedSpatialListenerV1&) noexcept;
    friend bool EvaluateSpatialEmitterV1(const PreparedSpatialListenerV1&,SpatialEmitterV1,
                                         SpatialEvaluationV1&) noexcept;
    friend bool EvaluateAcousticEmitterV1(const PreparedSpatialListenerV1&,SpatialEmitterV1,
                                          std::span<const AcousticOccluderV1>,AcousticEvaluationV1&) noexcept;
};

// Prepare once per listener update. Non-unit forward/up are accepted;
// zero, nearly parallel, or nonfinite axes leave output unchanged.
[[nodiscard]] bool PrepareSpatialListenerV1(SpatialListenerV1 listener,
                                            PreparedSpatialListenerV1& output) noexcept;
// A mono point-source reference model: equal-power stereo pan from signed
// direction dot listener-right, centered continuously at coincident position;
// inverse-distance rolloff multiplied by a smooth finite-range fade. The
// result is ordinary VoiceParamsV1 for the game-side control queue. No
// front/back binaural discrimination, elevation cues, reflections
// or HRTF. Invalid parameters leave output unchanged.
[[nodiscard]] bool EvaluateSpatialEmitterV1(const PreparedSpatialListenerV1& listener,
                                            SpatialEmitterV1 emitter,
                                            SpatialEvaluationV1& output) noexcept;

// Query the finite direct listener-emitter segment (not an infinite ray).
// A face-only/edge-only tangent has zero interior length. Caller owns the
// immutable proxy list during the query; no allocation or render-time scene
// traversal. Invalid inputs leave output unchanged. No reflections yet.
[[nodiscard]] bool EvaluateAcousticEmitterV1(const PreparedSpatialListenerV1& listener,
                                             SpatialEmitterV1 emitter,
                                             std::span<const AcousticOccluderV1> occluders,
                                             AcousticEvaluationV1& output) noexcept;

} // namespace black::echo
