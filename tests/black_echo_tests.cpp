#include "black_echo.h"
#include "black_echo_control.h"
#include "black_echo_spatial.h"
#include "black_echo_wasapi_recovery.h"
#include <numbers>
#include <chrono>
#include <thread>

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace {
using namespace black::echo;
constexpr std::uint32_t kRate = 48'000;
int failures = 0;
int checks = 0;
void Check(bool ok, const char* message) {
    ++checks;
    if (!ok) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
#define CHECK(expression) Check(static_cast<bool>(expression), #expression)

PcmClipViewV1 Mono(std::span<const float> samples) { return {samples, kRate, PcmChannelsV1::Mono}; }
PcmClipViewV1 Stereo(std::span<const float> samples) { return {samples, kRate, PcmChannelsV1::Stereo}; }

static_assert(!std::is_copy_constructible_v<MixerV1> && !std::is_move_constructible_v<MixerV1>);
static_assert(noexcept(std::declval<MixerV1&>().Render(std::span<float>{})));

void SilenceAndValidation() {
    MixerV1 mixer;
    constexpr std::array<float, 3> samples{.25f, -.5f, .75f};
    std::array<float, 4> output{19, 19, 19, 19};
    VoiceHandleV1 handle{9, 41};
    const VoiceHandleV1 sentinel = handle;
    CHECK(!mixer.Render(output));
    CHECK((output == std::array<float, 4>{19, 19, 19, 19}));
    CHECK(!mixer.Start(Mono(samples), {}, handle));
    CHECK(handle == sentinel);
    CHECK(!mixer.Prepare(kMinSampleRateV1 - 1, 1));
    CHECK(!mixer.Prepare(kMaxSampleRateV1 + 1, 1));
    CHECK(!mixer.Prepare(kRate, 0));
    CHECK(!mixer.Prepare(kRate, kMaxVoicesV1 + 1));
    CHECK(mixer.SampleRate() == 0 && mixer.Capacity() == 0 && mixer.ActiveVoiceCount() == 0);
    CHECK(mixer.Prepare(kMinSampleRateV1, 1));
    CHECK(mixer.Prepare(kMaxSampleRateV1, kMaxVoicesV1));
    CHECK(mixer.Prepare(kRate, 2));
    CHECK(mixer.SampleRate() == kRate && mixer.Capacity() == 2);
    CHECK(mixer.Render(output));
    CHECK((output == std::array<float, 4>{}));
    CHECK(mixer.Render({}));

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    const std::array<float, 2> invalidSamples[]{ {0, nan}, {0, inf}, {0, -inf}, {0, 1.01f}, {-1.01f, 0} };
    for (const auto& clip : invalidSamples) CHECK(!mixer.Start(Mono(clip), {}, handle));
    CHECK(!mixer.Start({samples, kRate + 1, PcmChannelsV1::Mono}, {}, handle));
    CHECK(!mixer.Start({samples, kRate, static_cast<PcmChannelsV1>(0)}, {}, handle));
    CHECK(!mixer.Start({samples, kRate, static_cast<PcmChannelsV1>(3)}, {}, handle));
    CHECK(!mixer.Start(Mono({}), {}, handle));
    CHECK(!mixer.Start(Stereo(samples), {}, handle));
    for (const VoiceParamsV1& p : {VoiceParamsV1{-1, 0, false}, {kMaxVoiceGainV1 + 1, 0, false},
                                 {nan, 0, false}, {inf, 0, false}, {1, -2, false}, {1, 2, false},
                                 {1, nan, false}, {1, inf, false}}) {
        CHECK(!mixer.Start(Mono(samples), p, handle));
    }
    CHECK(handle == sentinel && mixer.ActiveVoiceCount() == 0);
    CHECK(!mixer.Stop(handle) && !mixer.SetParams(handle, {}) && !mixer.IsActive(handle));

    std::array<float, 3> odd{17, 18, 19};
    CHECK(!mixer.Render(odd));
    CHECK((odd == std::array<float, 3>{17, 18, 19}));
    std::array<float, 2 * (kMaxBlockFramesV1 + 1)> oversized{};
    oversized.fill(17.0f);
    CHECK(!mixer.Render(oversized));
    CHECK(std::all_of(oversized.begin(), oversized.end(), [](float v) { return v == 17.0f; }));
}

void EndAndMix() {
    MixerV1 mixer;
    CHECK(mixer.Prepare(kRate, 4));
    constexpr std::array<float, 3> mono{.25f, -.5f, .75f};
    constexpr std::array<float, 6> stereo{.5f, -.25f, .25f, .125f, -.25f, -.125f};
    VoiceHandleV1 a, b;
    CHECK(mixer.Start(Mono(mono), {}, a));
    CHECK(mixer.ActiveVoiceCount() == 1 && mixer.IsActive(a));
    std::array<float, 8> out{};
    CHECK(mixer.Render(out));
    CHECK((out == std::array<float, 8>{.25f, .25f, -.5f, -.5f, .75f, .75f, 0, 0}));
    CHECK(!mixer.IsActive(a) && mixer.ActiveVoiceCount() == 0);
    CHECK(!mixer.Stop(a));

    CHECK(mixer.Start(Stereo(stereo), {.5f, .5f, false}, b));
    CHECK(b.slot == a.slot && b.generation != a.generation);
    CHECK(!mixer.IsActive(a) && !mixer.SetParams(a, {}));
    CHECK(mixer.Render(out));
    CHECK((out == std::array<float, 8>{.125f, -.125f, .0625f, .0625f, -.0625f, -.0625f, 0, 0}));
    CHECK(!mixer.IsActive(b));

    CHECK(mixer.Start(Mono(mono), {}, a));
    CHECK(mixer.Start(Stereo(stereo), {1, -1, false}, b));
    CHECK(mixer.ActiveVoiceCount() == 2);
    CHECK(mixer.Render(out));
    CHECK((out == std::array<float, 8>{.75f, .25f, -.25f, -.5f, .5f, .75f, 0, 0}));
    CHECK(mixer.ActiveVoiceCount() == 0);
}

void LoopStopAndReuse() {
    MixerV1 mixer;
    CHECK(mixer.Prepare(kRate, 1));
    constexpr std::array<float, 2> samples{.25f, -.5f};
    VoiceHandleV1 first, other{5, 43};
    const VoiceHandleV1 sentinel = other;
    CHECK(mixer.Start(Mono(samples), {1, -1, true}, first));
    CHECK(!mixer.Start(Mono(samples), {}, other));
    CHECK(other == sentinel && mixer.ActiveVoiceCount() == 1);
    std::array<float, 6> out{};
    CHECK(mixer.Render(out));
    CHECK((out == std::array<float, 6>{.25f, 0, -.5f, 0, .25f, 0}));
    CHECK(mixer.IsActive(first));
    CHECK(!mixer.SetParams(first, {-1, 1, false}));
    CHECK(mixer.Render(std::span<float>(out).first(4)));
    CHECK(out[0] == -.5f && out[1] == 0 && out[2] == .25f && out[3] == 0);
    CHECK(!mixer.Prepare(0, 4) && mixer.IsActive(first) && mixer.Capacity() == 1);
    CHECK(mixer.SetParams(first, {.5f, 1, false}));
    CHECK(mixer.Render(out));
    CHECK((out == std::array<float, 6>{0, -.25f, 0, 0, 0, 0}));
    CHECK(!mixer.IsActive(first) && mixer.ActiveVoiceCount() == 0);

    CHECK(mixer.Start(Mono(samples), {0, 0, true}, other));
    CHECK(!mixer.Stop(first) && mixer.IsActive(other));
    CHECK(mixer.Render(out));
    CHECK((out == std::array<float, 6>{}));
    CHECK(mixer.IsActive(other)); // muted voices still advance their cursor
    CHECK(mixer.SetParams(other, {1, 0, true}));
    CHECK(mixer.Render(std::span<float>(out).first(2)));
    CHECK(out[0] == -.5f && out[1] == -.5f);
    CHECK(mixer.Stop(other));
    CHECK(!mixer.Stop(other) && mixer.ActiveVoiceCount() == 0);
    CHECK(mixer.Render(out));
    CHECK((out == std::array<float, 6>{}));

    CHECK(mixer.Start(Mono(samples), {1, 0, true}, first));
    CHECK(mixer.Prepare(kRate, 2));
    CHECK(!mixer.IsActive(first) && mixer.ActiveVoiceCount() == 0);
    CHECK(mixer.Start(Mono(samples), {1, 0, true}, other));
    CHECK(first.slot == other.slot && first.generation != other.generation);
    CHECK(!mixer.Stop(first));
    mixer.StopAll();
    mixer.StopAll();
    CHECK(!mixer.IsActive(other) && mixer.ActiveVoiceCount() == 0);
}

void TransactionalOutput() {
    MixerV1 mixer;
    CHECK(mixer.Prepare(kRate, 2));
    // Disjoint subspans of the same array are valid; intersecting spans fail.
    std::array<float, 8> storage{.25f, -.5f, .75f, 0, 19, 19, 19, 19};
    VoiceHandleV1 voice;
    CHECK(mixer.Start(Mono(std::span<const float>(storage).first(4)), {}, voice));
    const auto original = storage;
    CHECK(!mixer.Render(std::span<float>(storage).subspan(2, 4)));
    CHECK(storage == original && mixer.IsActive(voice));
    CHECK(!mixer.Render(std::span<float>(storage).subspan(4, 3)));
    CHECK(storage == original && mixer.IsActive(voice));
    CHECK(mixer.Render(std::span<float>(storage).subspan(4, 4)));
    CHECK((storage == std::array<float, 8>{.25f, -.5f, .75f, 0, .25f, .25f, -.5f, -.5f}));
    std::array<float, 4> out{};
    CHECK(mixer.Render(out));
    CHECK((out == std::array<float, 4>{.75f, .75f, 0, 0}));
    CHECK(!mixer.IsActive(voice));

    // Refusal must not advance an earlier non-overlapping voice, even when
    // a later slot contains the overlapping source.
    constexpr std::array<float, 2> firstClip{.125f, .25f};
    VoiceHandleV1 first;
    CHECK(mixer.Start(Mono(firstClip), {}, first));
    CHECK(mixer.Start(Mono(std::span<const float>(storage).first(4)), {}, voice));
    const auto beforeTwo = storage;
    CHECK(!mixer.Render(std::span<float>(storage).subspan(2, 4)));
    CHECK(storage == beforeTwo && mixer.IsActive(first) && mixer.IsActive(voice));
    CHECK(mixer.Render(out));
    CHECK((out == std::array<float, 4>{.375f, .375f, -.25f, -.25f}));
    CHECK(!mixer.IsActive(first) && mixer.IsActive(voice));
    CHECK(mixer.Render(out));
    CHECK((out == std::array<float, 4>{.75f, .75f, 0, 0}));
    CHECK(mixer.ActiveVoiceCount() == 0);
}

void BlockEquivalence() {
    constexpr std::array<float, 3> mono{.125f, -.5f, .375f};
    constexpr std::array<float, 8> stereo{.25f, -.25f, .75f, -.5f, -.125f, .625f, 0, .125f};
    MixerV1 contiguous, partitioned;
    for (auto* mixer : {&contiguous, &partitioned}) {
        VoiceHandleV1 a, b, c;
        CHECK(mixer->Prepare(kRate, 3));
        CHECK(mixer->Start(Mono(mono), {.5f, -.5f, true}, a));
        CHECK(mixer->Start(Stereo(stereo), {1, .25f, true}, b));
        CHECK(mixer->Start(Mono(mono), {.25f, 0, false}, c));
    }
    std::array<float, 158> expected{}, actual{};
    CHECK(contiguous.Render(expected));
    std::size_t offset = 0;
    for (std::size_t frames : {1u, 0u, 3u, 7u, 9u, 16u, 2u, 41u}) {
        CHECK(partitioned.Render(std::span<float>(actual).subspan(offset, frames * 2)));
        offset += frames * 2;
    }
    CHECK(offset == actual.size() && actual == expected);
    CHECK(contiguous.ActiveVoiceCount() == 2 && partitioned.ActiveVoiceCount() == 2);
    std::array<float, 10> tailA{}, tailB{};
    CHECK(contiguous.Render(tailA) && partitioned.Render(tailB) && tailA == tailB);
}

void FiniteAndBounded() {
    MixerV1 mixer;
    CHECK(mixer.Prepare(kRate, kMaxVoicesV1));
    // Opposite high-gain voices cancel before final output clipping.
    constexpr std::array<float, 1> positive{.75f}, quiet{.25f}, negative{-.75f};
    VoiceHandleV1 handle;
    CHECK(mixer.Start(Mono(positive), {4, 0, false}, handle));
    CHECK(mixer.Start(Mono(quiet), {}, handle));
    CHECK(mixer.Start(Mono(negative), {4, 0, false}, handle));
    std::array<float, 2> sample{};
    CHECK(mixer.Render(sample));
    CHECK((sample == std::array<float, 2>{.25f, .25f}));

    constexpr std::array<float, 2> limits{1, -1};
    for (std::uint32_t i = 0; i < mixer.Capacity(); ++i)
        CHECK(mixer.Start(Stereo(limits), {kMaxVoiceGainV1, 0, true}, handle));
    CHECK(mixer.ActiveVoiceCount() == kMaxVoicesV1);
    const auto last = handle;
    CHECK(!mixer.Start(Stereo(limits), {}, handle) && handle == last);
    std::array<float, kMaxBlockFramesV1 * 2> block{};
    CHECK(mixer.Render(block));
    bool exact = true;
    for (std::size_t i = 0; i < block.size(); i += 2)
        exact = exact && std::isfinite(block[i]) && std::isfinite(block[i + 1]) &&
                block[i] == 1.0f && block[i + 1] == -1.0f;
    CHECK(exact);
    CHECK(mixer.ActiveVoiceCount() == kMaxVoicesV1 && mixer.IsActive(last));
    mixer.StopAll();
    CHECK(mixer.Render(block));
    CHECK(std::all_of(block.begin(), block.end(), [](float v) { return v == 0.0f; }));
}
void ControlQueue() {
    MixerV1 mixer;
    AudioControlV1 control;
    constexpr std::array<float,2> samples{.25f,-.5f};
    const std::array<float,1> bad{std::numeric_limits<float>::quiet_NaN()};
    ValidatedPcmClipV1 clip;
    CHECK(!clip && clip.SampleRate()==0);
    CHECK(ValidatePcmClipV1(Mono(samples),clip));
    CHECK(!ValidatePcmClipV1(Mono(bad),clip) && clip && clip.SampleRate()==kRate);
    CHECK(mixer.Prepare(kRate,2));
    CHECK(!control.TryStart(kMaxVoicesV1,clip));
    CHECK(!control.TryStart(0,{}));
    CHECK(!control.TryStart(0,clip,{-1,0,false}));
    CHECK(control.TryStart(0,clip,{1,0,true}));
    CHECK(control.TryStart(0,clip,{1,0,true}));
    auto receipt=control.ApplyPending(mixer);
    CHECK(receipt.applied==1 && receipt.rejected==1 && mixer.ActiveVoiceCount()==1);
    std::array<float,2> out{};
    CHECK((mixer.Render(out) && out==std::array<float,2>{.25f,.25f}));
    CHECK(control.TrySetParams(0,{.5f,1,true}));
    receipt=control.ApplyPending(mixer);
    CHECK(receipt.applied==1 && receipt.rejected==0);
    CHECK((mixer.Render(out) && out==std::array<float,2>{0,-.25f}));
    CHECK(control.TryStop(0) && control.TryStop(0));
    receipt=control.ApplyPending(mixer);
    CHECK(receipt.applied==1 && receipt.rejected==1 && mixer.ActiveVoiceCount()==0);
    CHECK((mixer.Render(out) && out==std::array<float,2>{}));
    for (std::uint32_t i=0;i<kAudioControlCapacityV1;++i) CHECK(control.TryStopAll());
    CHECK(!control.TryStopAll());
    for (std::uint32_t i=0;i<kAudioControlCapacityV1/kAudioControlBatchV1;++i) {
        receipt=control.ApplyPending(mixer);
        CHECK(receipt.applied==kAudioControlBatchV1 && receipt.rejected==0);
    }
    receipt=control.ApplyPending(mixer);
    CHECK(receipt.applied==0 && receipt.rejected==0);
    CHECK(control.TryStopAll());
    control.RequestStop();
    CHECK(control.StopRequested() && !control.TryStopAll() && !control.TryStart(1,clip));
    receipt=control.ApplyPending(mixer);
    CHECK(receipt.applied==0 && receipt.rejected==0);
    CHECK(!control.StreamRunning());
    control.SetStreamRunningFromOwner(true);
    CHECK(control.StreamRunning());
    control.SetStreamRunningFromOwner(false);
    CHECK(!control.StreamRunning());
}

void ConcurrentControlQueue() {
    constexpr std::array<float,2> samples{.25f,-.5f};
    ValidatedPcmClipV1 clip;
    CHECK(ValidatePcmClipV1(Mono(samples),clip));
    MixerV1 mixer;
    CHECK(mixer.Prepare(kRate,2));
    AudioControlV1 control;
    constexpr std::uint32_t repeats=10000;
    std::atomic<bool> done{false};
    std::jthread producer([&](std::stop_token stop){
        for (std::uint32_t i=0;i<repeats;++i) {
            while (!control.TryStart(0,clip,{1,0,true})) {
                if (stop.stop_requested()) { done.store(true,std::memory_order_release); return; }
                std::this_thread::yield();
            }
            while (!control.TrySetParams(0,{.5f,1,true})) {
                if (stop.stop_requested()) { done.store(true,std::memory_order_release); return; }
                std::this_thread::yield();
            }
            while (!control.TryStop(0)) {
                if (stop.stop_requested()) { done.store(true,std::memory_order_release); return; }
                std::this_thread::yield();
            }
        }
        done.store(true,std::memory_order_release);
    });
    std::uint32_t applied=0,rejected=0;
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while (std::chrono::steady_clock::now()<deadline) {
        const auto receipt=control.ApplyPending(mixer);
        applied+=receipt.applied; rejected+=receipt.rejected;
        if (done.load(std::memory_order_acquire) && applied+rejected==3*repeats) break;
        if (receipt.applied==0 && receipt.rejected==0) std::this_thread::yield();
    }
    producer.request_stop();
    producer.join();
    CHECK(applied==3*repeats && rejected==0 && mixer.ActiveVoiceCount()==0);
}
void SpatialPositionAndEnergy() {
    PreparedSpatialListenerV1 listener;
    SpatialEvaluationV1 value;
    SpatialEmitterV1 emitter;
    emitter.nearDistance=1;
    emitter.farDistance=21;
    CHECK(!listener && !EvaluateSpatialEmitterV1(listener,emitter,value));
    CHECK(PrepareSpatialListenerV1({},listener));
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,value));
    CHECK(value.distance==0 && value.attenuation==1 && value.voice.pan==0 &&
          value.voice.panLaw==PanLawV1::EqualPower);
    emitter.position={1,0,0};
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,value) && value.voice.pan==1);
    emitter.position={-1,0,0};
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,value) && value.voice.pan==-1);
    for (const black::math::Vec3 p : {black::math::Vec3{0,0,-1}, black::math::Vec3{0,0,1}, black::math::Vec3{0,1,0}}) {
        emitter.position=p;
        CHECK(EvaluateSpatialEmitterV1(listener,emitter,value) && value.voice.pan==0);
    }
    emitter.position={.001f,0,0};
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,value) && std::abs(value.voice.pan-.001f)<1e-6f);
    CHECK(PrepareSpatialListenerV1({{10,0,2},{2,0,0},{0,8,0}},listener));
    emitter.position={10,0,3};
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,value) && value.voice.pan==1);
    emitter.position={10,0,1};
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,value) && value.voice.pan==-1);

    // Every ordinary azimuth from a stationary listener, with an independent
    // equal-power mono channel-energy oracle through actual mixer output.
    CHECK(PrepareSpatialListenerV1({},listener));
    MixerV1 mixer;
    CHECK(mixer.Prepare(kRate,2));
    constexpr std::array<float,1> mono{.25f};
    VoiceHandleV1 voice{};
    CHECK(mixer.Start(Mono(mono),{1,0,true},voice));
    emitter.loop=true;
    for (int i=0;i<=720;++i) {
        const double a=std::numbers::pi_v<double>*double(i)/360.0;
        emitter.position={float(std::sin(a)),0,float(-std::cos(a))};
        CHECK(EvaluateSpatialEmitterV1(listener,emitter,value));
        CHECK(std::abs(double(value.voice.pan)-std::sin(a))<2e-6 && std::abs(value.attenuation-1)<2e-6);
        CHECK(mixer.SetParams(voice,value.voice));
        std::array<float,2> out{};
        CHECK(mixer.Render(out));
        CHECK(std::abs(double(out[0])*out[0]+double(out[1])*out[1]-.0625)<2e-7);
    }

    // Distance ramp and exact cutoff. Check the independent analytical curve
    // at a point then all samples for monotonic energy.
    emitter.position={11,0,0};
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,value) &&
          std::abs(value.attenuation-(.5f/11.0f))<1e-7f);
    float previous=1;
    for (int i=0;i<=220;++i) {
        emitter.position={float(i)*.1f,0,0};
        CHECK(EvaluateSpatialEmitterV1(listener,emitter,value));
        CHECK(value.attenuation<=previous && value.attenuation>=0);
        previous=value.attenuation;
    }
    CHECK(value.attenuation==0 && value.voice.gain==0);
    // With no inverse-distance term, the smooth finite fade still applies.
    emitter.position={11,0,0}; emitter.rolloff=0;
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,value) && value.attenuation==.5f);
    emitter.rolloff=1;
    const auto kept=value;
    emitter.farDistance=emitter.nearDistance;
    CHECK(!EvaluateSpatialEmitterV1(listener,emitter,value) && value.distance==kept.distance);
    emitter.farDistance=21;
    const float nan=std::numeric_limits<float>::quiet_NaN(),inf=std::numeric_limits<float>::infinity();
    emitter.position={nan,0,0};
    CHECK(!EvaluateSpatialEmitterV1(listener,emitter,value) && value.voice.gain==kept.voice.gain);
    emitter.position={0,0,1}; emitter.gain=inf;
    CHECK(!EvaluateSpatialEmitterV1(listener,emitter,value) && value.voice.pan==kept.voice.pan);
    emitter.gain=1;
    CHECK(!PrepareSpatialListenerV1({{},{0,0,0},{0,1,0}},listener));
    CHECK(!PrepareSpatialListenerV1({{},{0,0,-1},{0,0,1}},listener));
    CHECK(!PrepareSpatialListenerV1({{},{0,0,-1},{1e-8f,0,1}},listener));
    CHECK(!PrepareSpatialListenerV1({{inf,0,0},{0,0,-1},{0,1,0}},listener));
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,value) && value.voice.pan==0);
    // Finite float-world endpoints can have a distance beyond float range.
    const float high=(std::numeric_limits<float>::max)();
    CHECK(PrepareSpatialListenerV1({{-high,0,0},{0,0,-high},{0,high,0}},listener));
    emitter.position={high,0,0};
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,value) && std::isfinite(value.distance) &&
          value.distance>double(high) && value.attenuation==0 && value.voice.pan==1);
    // Queue consumes the same parameters; legacy linear defaults are unchanged.
    CHECK(PrepareSpatialListenerV1({},listener));
    emitter.position={1,0,0};
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,value));
    ValidatedPcmClipV1 clip;
    CHECK(ValidatePcmClipV1(Mono(mono),clip));
    AudioControlV1 control;
    mixer.StopAll();
    CHECK(control.TryStart(0,clip,value.voice));
    auto receipt=control.ApplyPending(mixer);
    CHECK(receipt.applied==1 && receipt.rejected==0);
    std::array<float,2> out{};
    CHECK((mixer.Render(out) && out==std::array<float,2>{0,.25f}));
    emitter.position={-1,0,0};
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,value) && control.TrySetParams(0,value.voice));
    receipt=control.ApplyPending(mixer);
    CHECK(receipt.applied==1 && receipt.rejected==0);
    CHECK((mixer.Render(out) && out==std::array<float,2>{.25f,0}));
    auto invalid=value.voice;invalid.panLaw=static_cast<PanLawV1>(0xff);
    CHECK(!IsValidVoiceParamsV1(invalid) && !control.TrySetParams(0,invalid));
    CHECK(!mixer.Start(Mono(mono),invalid,voice));
    CHECK((mixer.Render(out) && out==std::array<float,2>{.25f,0}));
}

void PlaybackRateAndTransitions() {
    constexpr std::array<float, 3> samples{0, .5f, 1};
    MixerV1 mixer;
    VoiceHandleV1 voice;
    CHECK(mixer.Prepare(kRate, 1));
    VoiceParamsV1 p;
    p.playbackRate=.5f;
    CHECK(mixer.Start(Mono(samples),p,voice));
    std::array<float,14> out{};
    CHECK(mixer.Render(out));
    constexpr std::array<float,7> expected{0,.25f,.5f,.75f,1,1,0};
    for (std::size_t i=0;i<expected.size();++i)
        CHECK(out[2*i]==expected[i]&&out[2*i+1]==expected[i]);
    CHECK(!mixer.IsActive(voice));
    p.loop=true;
    CHECK(mixer.Start(Mono(samples),p,voice));
    CHECK(mixer.Render(out));
    CHECK(out[10]==.5f&&out[11]==.5f&&out[12]==0&&out[13]==0);
    CHECK(mixer.Stop(voice));
    p.playbackRate=4;
    constexpr std::array<float,2> oneStereo{.25f,-.5f};
    CHECK(mixer.Start(Stereo(oneStereo),p,voice));
    CHECK(mixer.Render(out));
    for(std::size_t i=0;i<out.size();i+=2) CHECK(out[i]==.25f&&out[i+1]==-.5f);
    CHECK(mixer.Stop(voice));
    constexpr std::array<float,6> stereo{0,1,.5f,.5f,1,0};
    p.playbackRate=.5f;p.loop=false;
    CHECK(mixer.Start(Stereo(stereo),p,voice));
    CHECK(mixer.Render(out));
    CHECK(out[2]==.25f&&out[3]==.75f&&out[6]==.75f&&out[7]==.25f);
    CHECK(!mixer.IsActive(voice));
    p.playbackRate=2;
    CHECK(mixer.Start(Mono(samples),p,voice));
    CHECK(mixer.Render(out));
    CHECK(out[0]==0&&out[2]==1&&out[3]==1&&out[4]==0&&!mixer.IsActive(voice));

    constexpr std::array<float,1> constant{.5f};
    p={1,0,true};
    CHECK(mixer.Start(Mono(constant),p,voice));
    p.gain=0;p.transitionMilliseconds=1;
    CHECK(mixer.SetParams(voice,p));
    std::array<float,96> ramp{};
    CHECK(mixer.Render(std::span<float>(ramp).first(48)));
    CHECK(mixer.SetParams(voice,p)); // must not restart
    CHECK(mixer.Render(std::span<float>(ramp).subspan(48)));
    for(std::size_t i=0;i<48;++i) {
        const auto expectedGain=0.5*double(47-i)/48.0;
        CHECK(std::abs(double(ramp[2*i])-expectedGain)<1e-7&&ramp[2*i]==ramp[2*i+1]);
    }
    CHECK(ramp.back()==0);
    p.gain=1; p.pan=1;
    CHECK(mixer.SetParams(voice,p));
    CHECK(mixer.Render(ramp));
    CHECK(ramp[94]==0&&ramp[95]==.5f);
    p.pan=0;p.transitionMilliseconds=0;
    CHECK(mixer.SetParams(voice,p));
    CHECK(mixer.Render(out)&&out[0]==.5f&&out[1]==.5f);
    auto invalid=p;
    invalid.playbackRate=0;
    CHECK(!mixer.SetParams(voice,invalid));
    invalid.playbackRate=std::numeric_limits<float>::infinity();
    CHECK(!mixer.SetParams(voice,invalid));
    invalid.playbackRate=1;invalid.transitionMilliseconds=1001;
    CHECK(!mixer.SetParams(voice,invalid));
    CHECK(mixer.Render(out)&&out[0]==.5f&&out[1]==.5f);
    mixer.StopAll();

    // Independent rate-ramp oracle: each output uses current phase, then
    // advances by the newly ramped rate. Use a linear source away from wrap.
    std::array<float,256> linear{};
    for(std::size_t i=0;i<linear.size();++i) linear[i]=float(i)/256;
    p={1,0,false};
    CHECK(mixer.Start(Mono(linear),p,voice));
    p.playbackRate=2;p.transitionMilliseconds=1;
    CHECK(mixer.SetParams(voice,p));
    CHECK(mixer.Render(ramp));
    double phase=0;
    for(std::size_t i=0;i<48;++i) {
        CHECK(std::abs(double(ramp[2*i])-phase/256)<1e-7);
        phase += 1.0+double(i+1)/48;
    }
    CHECK(mixer.Render(out));
    CHECK(std::abs(double(out[0])-phase/256)<1e-7);
    mixer.StopAll();

    // Real producer queue copies and applies the new fields, not just gain.
    ValidatedPcmClipV1 token;
    CHECK(ValidatePcmClipV1(Mono(samples),token));
    AudioControlV1 control;
    p={1,0,true};p.playbackRate=.5f;
    CHECK(control.TryStart(0,token,p));
    auto receipt=control.ApplyPending(mixer);
    CHECK(receipt.applied==1&&receipt.rejected==0);
    CHECK(mixer.Render(out)&&out[2]==.25f&&out[4]==.5f&&out[6]==.75f);
    p.playbackRate=0;
    CHECK(!control.TrySetParams(0,p));
    p.playbackRate=2;p.transitionMilliseconds=1;
    CHECK(control.TrySetParams(0,p));
    receipt=control.ApplyPending(mixer);
    CHECK(receipt.applied==1&&receipt.rejected==0);
    CHECK(mixer.Render(ramp));
    CHECK(control.TryStop(0));
    receipt=control.ApplyPending(mixer);
    CHECK(receipt.applied==1&&mixer.ActiveVoiceCount()==0);

    // A rate ramp and a gain/pan ramp must be independent of block partition.
    MixerV1 split;
    CHECK(split.Prepare(kRate,1));
    VoiceHandleV1 other;
    p={.5f,0,true};
    CHECK(mixer.Start(Mono(samples),p,voice)&&split.Start(Mono(samples),p,other));
    p.playbackRate=1.75f;p.gain=.8f;p.pan=-.6f;p.transitionMilliseconds=3;
    CHECK(mixer.SetParams(voice,p)&&split.SetParams(other,p));
    std::array<float,512> all{},parts{};
    CHECK(mixer.Render(all));
    CHECK(split.Render(std::span<float>(parts).first(14)));
    CHECK(split.Render(std::span<float>(parts).subspan(14,202)));
    CHECK(split.Render(std::span<float>(parts).subspan(216)));
    CHECK(all==parts);
    // Retarget midway through a transition: first sample is one step from
    // current value, never from the stale starting gain.
    mixer.StopAll();p={1,0,true};
    CHECK(mixer.Start(Mono(constant),p,voice));
    p.gain=0;p.transitionMilliseconds=1;
    CHECK(mixer.SetParams(voice,p));
    CHECK(mixer.Render(std::span<float>(ramp).first(48)));
    p.gain=1;
    CHECK(mixer.SetParams(voice,p));
    CHECK(mixer.Render(ramp));
    CHECK(std::abs(ramp[0]-(.25f+.25f/48))<1e-7f&&ramp.back()==.5f);
}

void DopplerReference() {
    PreparedSpatialListenerV1 listener;
    SpatialListenerV1 pose;
    SpatialEmitterV1 emitter;
    SpatialEvaluationV1 v;
    emitter.position={10,0,0};
    CHECK(PrepareSpatialListenerV1(pose,listener));
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,v)&&v.voice.playbackRate==1);
    emitter.velocity={-30,0,0};
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,v)&&
          std::abs(v.voice.playbackRate-343.0/313.0)<1e-6);
    emitter.velocity={30,0,0};
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,v)&&
          std::abs(v.voice.playbackRate-343.0/373.0)<1e-6);
    emitter.velocity={0,30,0};
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,v)&&v.voice.playbackRate==1);
    emitter.velocity={};pose.velocity={30,0,0};
    CHECK(PrepareSpatialListenerV1(pose,listener));
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,v)&&
          std::abs(v.voice.playbackRate-373.0/343.0)<1e-6);
    emitter.velocity=pose.velocity;
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,v)&&v.voice.playbackRate==1);
    emitter.velocity={-30,0,0};emitter.dopplerStrength=.5f;
    emitter.transitionMilliseconds=20;
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,v)&&
          std::abs(v.voice.playbackRate-358.0/328.0)<1e-6&&v.voice.transitionMilliseconds==20);
    emitter.dopplerStrength=0;
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,v)&&v.voice.playbackRate==1);
    emitter.dopplerStrength=1;
    emitter.position={};
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,v)&&v.voice.playbackRate==1);
    const float max=(std::numeric_limits<float>::max)();
    pose.velocity={max,0,0};emitter.position={10,0,0};emitter.velocity={-max,0,0};
    CHECK(PrepareSpatialListenerV1(pose,listener));
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,v)&&v.voice.playbackRate==kMaxPlaybackRateV1);
    pose.velocity={-max,0,0};emitter.velocity={max,0,0};
    CHECK(PrepareSpatialListenerV1(pose,listener));
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,v)&&v.voice.playbackRate==kMinPlaybackRateV1);
    const auto kept=v;
    emitter.velocity={std::numeric_limits<float>::quiet_NaN(),0,0};
    CHECK(!EvaluateSpatialEmitterV1(listener,emitter,v)&&v.voice.playbackRate==kept.voice.playbackRate);
    emitter.velocity={};emitter.dopplerStrength=2;
    CHECK(!EvaluateSpatialEmitterV1(listener,emitter,v)&&v.voice.playbackRate==kept.voice.playbackRate);
    emitter.dopplerStrength=1;emitter.transitionMilliseconds=1001;
    CHECK(!EvaluateSpatialEmitterV1(listener,emitter,v)&&v.voice.playbackRate==kept.voice.playbackRate);
    pose.velocity={std::numeric_limits<float>::infinity(),0,0};
    CHECK(!PrepareSpatialListenerV1(pose,listener));
    emitter.transitionMilliseconds=0;
    CHECK(EvaluateSpatialEmitterV1(listener,emitter,v)&&v.voice.playbackRate==kMinPlaybackRateV1);
}

void AcousticDirectPath() {
    PreparedSpatialListenerV1 listener;
    SpatialListenerV1 pose;
    SpatialEmitterV1 emitter;
    emitter.position={10,0,0};emitter.nearDistance=11;emitter.farDistance=25;
    AcousticEvaluationV1 value;
    CHECK(PrepareSpatialListenerV1(pose,listener));
    CHECK(EvaluateAcousticEmitterV1(listener,emitter,{},value)&&
          value.occluders==0&&value.crossedMetres==0&&value.transmission==1&&
          value.highFrequencyGain==1&&value.spatial.voice.gain==1);
    AcousticOccluderV1 wall{{4,-1,-1},{6,1,1},10,20};
    std::array<AcousticOccluderV1,1> boxes{wall};
    CHECK(EvaluateAcousticEmitterV1(listener,emitter,boxes,value));
    CHECK(value.occluders==1&&std::abs(value.crossedMetres-2)<1e-12&&
          std::abs(value.transmission-.1f)<1e-7f&&std::abs(value.highFrequencyGain-.01f)<1e-7f);
    CHECK(value.spatial.voice.gain==value.transmission&&
          value.spatial.voice.highFrequencyGain==value.highFrequencyGain);
    auto original=value;
    // Reverse the segment: same path loss, reversed stereo direction.
    pose.position=emitter.position;emitter.position={};
    CHECK(PrepareSpatialListenerV1(pose,listener));
    CHECK(EvaluateAcousticEmitterV1(listener,emitter,boxes,value)&&
          value.transmission==original.transmission&&value.highFrequencyGain==original.highFrequencyGain);
    pose.position={};emitter.position={10,0,0};CHECK(PrepareSpatialListenerV1(pose,listener));
    std::array<AcousticOccluderV1,2> layered{wall,wall};
    layered[1].minimum.x=7;layered[1].maximum.x=8;
    CHECK(EvaluateAcousticEmitterV1(listener,emitter,layered,value)&&value.occluders==2&&
          std::abs(value.crossedMetres-3)<1e-12&&std::abs(value.transmission-std::pow(10.f,-1.5f))<1e-7f&&
          std::abs(value.highFrequencyGain-.001f)<1e-7f);
    // Segment that starts and ends inside a volume; only actual distance.
    boxes[0]={{-1,-1,-1},{11,1,1},1,2};
    CHECK(EvaluateAcousticEmitterV1(listener,emitter,boxes,value)&&
          value.crossedMetres==10&&value.occluders==1&&
          std::abs(value.transmission-std::pow(10.f,-.5f))<1e-7f);
    boxes[0]={{10,-1,-1},{12,1,1},20,20};
    CHECK(EvaluateAcousticEmitterV1(listener,emitter,boxes,value)&&value.occluders==0);
    boxes[0]={{4,0,-1},{6,1,1},20,20}; // parallel on face
    CHECK(EvaluateAcousticEmitterV1(listener,emitter,boxes,value)&&value.occluders==0);
    boxes[0]={{4,.1f,-1},{6,1,1},20,20};
    CHECK(EvaluateAcousticEmitterV1(listener,emitter,boxes,value)&&value.occluders==0);
    boxes[0]={{-6,-1,-1},{-4,1,1},20,20};
    CHECK(EvaluateAcousticEmitterV1(listener,emitter,boxes,value)&&value.occluders==0);
    boxes[0]=wall;emitter.position={10,10,0};boxes[0].maximum.y=10;
    CHECK(EvaluateAcousticEmitterV1(listener,emitter,boxes,value)&&value.occluders==1&&
          std::abs(value.crossedMetres-std::sqrt(8.0))<1e-12);
    emitter.position={};boxes[0]={{-1,-1,-1},{1,1,1},120,120};
    CHECK(EvaluateAcousticEmitterV1(listener,emitter,boxes,value)&&value.transmission==1&&value.occluders==0);
    emitter.position={10,0,0};
    // Analytic axis-aligned thickness across 201 placements.
    for(int i=-100;i<=100;++i) {
        const float x=float(i)*.1f;
        boxes[0]={{x,-1,-1},{x+1,1,1},6,12};
        const double thickness=std::max(0.0,std::min(10.0,double(x+1))-std::max(0.0,double(x)));
        CHECK(EvaluateAcousticEmitterV1(listener,emitter,boxes,value));
        CHECK(std::abs(value.crossedMetres-thickness)<2e-12&&
              std::abs(double(value.transmission)-std::pow(10.,-6*thickness/20))<1e-7&&
              std::abs(double(value.highFrequencyGain)-std::pow(10.,-12*thickness/20))<1e-7);
    }
    const auto kept=value;
    boxes[0]=wall;boxes[0].maximum.x=boxes[0].minimum.x;
    CHECK(!EvaluateAcousticEmitterV1(listener,emitter,boxes,value)&&value.occluders==kept.occluders);
    boxes[0]=wall;boxes[0].broadLossDbPerMetre=-1;
    CHECK(!EvaluateAcousticEmitterV1(listener,emitter,boxes,value)&&value.transmission==kept.transmission);
    boxes[0]=wall;boxes[0].extraHighLossDbPerMetre=std::numeric_limits<float>::quiet_NaN();
    CHECK(!EvaluateAcousticEmitterV1(listener,emitter,boxes,value)&&value.highFrequencyGain==kept.highFrequencyGain);
    std::array<AcousticOccluderV1,kMaxAcousticOccludersV1+1> many{};
    CHECK(!EvaluateAcousticEmitterV1(listener,emitter,many,value));
    std::fill(many.begin(),many.end(),wall);
    CHECK(EvaluateAcousticEmitterV1(listener,emitter,std::span<const AcousticOccluderV1>(many).first(kMaxAcousticOccludersV1),value)&&
          value.occluders==kMaxAcousticOccludersV1&&value.transmission==0&&value.highFrequencyGain==0);
}

void HighBandFilter() {
    MixerV1 mixer,split;
    CHECK(mixer.Prepare(kRate,1)&&split.Prepare(kRate,1));
    VoiceHandleV1 a,b;
    VoiceParamsV1 p;
    constexpr std::array<float,4> impulse{1,0,0,0};
    p.highFrequencyGain=0;
    CHECK(mixer.Start(Mono(impulse),p,a));
    std::array<float,8> out{};
    CHECK(mixer.Render(out));
    const double alpha=1-std::exp(-2*std::numbers::pi_v<double>*1000/kRate);
    for(std::size_t i=0;i<4;++i)
        CHECK(std::abs(out[2*i]-alpha*std::pow(1-alpha,double(i)))<1e-7&&out[2*i]==out[2*i+1]);
    p.highFrequencyGain=1;
    CHECK(mixer.Start(Mono(impulse),p,a)&&mixer.Render(out));
    CHECK((out==std::array<float,8>{1,1,0,0,0,0,0,0}));
    // Compare settled DC and Nyquist response to independent transfer function.
    constexpr std::array<float,2> alternating{.5f,-.5f};
    constexpr std::array<float,1> dc{.5f};
    p.loop=true;p.highFrequencyGain=.1f;
    CHECK(mixer.Start(Mono(alternating),p,a));
    std::array<float,1024> settled{};
    CHECK(mixer.Render(settled));
    const double high=.5*(.1+.9*alpha/(2-alpha));
    CHECK(std::abs(settled[1022]+high)<1e-7);
    CHECK(mixer.Stop(a)&&mixer.Start(Mono(dc),p,a)&&mixer.Render(settled));
    CHECK(std::abs(settled.back()-.5f)<1e-7);
    CHECK(mixer.Stop(a));
    // Stereo channels are independent, filter states reset on slot reuse.
    constexpr std::array<float,2> stereo{1,-1};
    p.highFrequencyGain=0;p.loop=false;
    CHECK(mixer.Start(Stereo(stereo),p,a));
    CHECK(mixer.Render(out)&&std::abs(out[0]-alpha)<1e-7&&std::abs(out[1]+alpha)<1e-7);
    CHECK(out[2]==0&&out[3]==0);
    // Sample-cadence filter gain transitions remain block invariant.
    p={1,0,true};
    CHECK(mixer.Start(Mono(alternating),p,a)&&split.Start(Mono(alternating),p,b));
    CHECK(mixer.Render(out)&&split.Render(out));
    p.highFrequencyGain=.2f;p.transitionMilliseconds=2;
    CHECK(mixer.SetParams(a,p)&&split.SetParams(b,p));
    std::array<float,512> all{},parts{};
    CHECK(mixer.Render(all)&&split.Render(std::span<float>(parts).first(48)));
    CHECK(split.SetParams(b,p)); // identical target does not restart
    CHECK(split.Render(std::span<float>(parts).subspan(48))&&all==parts);
    p.highFrequencyGain=2;CHECK(!mixer.SetParams(a,p));
    p.highFrequencyGain=std::numeric_limits<float>::infinity();CHECK(!mixer.SetParams(a,p));
    p.highFrequencyGain=-1;CHECK(!mixer.Start(Mono(dc),p,a));

    // Feed the geometric result into the actual bounded control queue.
    PreparedSpatialListenerV1 listener;
    CHECK(PrepareSpatialListenerV1({},listener));
    SpatialEmitterV1 emitter;emitter.position={0,0,-2};emitter.nearDistance=3;emitter.farDistance=5;
    AcousticOccluderV1 wall{{-1,-1,-1.5f},{1,1,-.5f},0,20};
    AcousticEvaluationV1 v;CHECK(EvaluateAcousticEmitterV1(listener,emitter,std::span<const AcousticOccluderV1>(&wall,1),v));
    ValidatedPcmClipV1 token;CHECK(ValidatePcmClipV1(Mono(alternating),token));
    v.spatial.voice.loop=true;
    AudioControlV1 controls;mixer.StopAll();
    CHECK(controls.TryStart(0,token,v.spatial.voice));
    auto receipt=controls.ApplyPending(mixer);
    CHECK(receipt.applied==1&&receipt.rejected==0&&mixer.Render(settled));
    CHECK(std::abs(settled[1022]+high*std::sqrt(.5))<1e-7);
    CHECK(EvaluateAcousticEmitterV1(listener,emitter,{},v));v.spatial.voice.loop=true;
    CHECK(controls.TrySetParams(0,v.spatial.voice));
    receipt=controls.ApplyPending(mixer);
    CHECK(receipt.applied==1&&receipt.rejected==0&&mixer.Render(out));
    CHECK(std::abs(out[0]-.5*std::sqrt(.5))<1e-7);
}

void ReflectionGeometry() {
    PreparedSpatialListenerV1 listener;
    SpatialListenerV1 pose;
    SpatialEmitterV1 emitter;emitter.position={2,0,0};emitter.nearDistance=20;emitter.farDistance=100;
    CHECK(PrepareSpatialListenerV1(pose,listener));
    AcousticReflectorV1 wall{{-10,-2,-3},{10,2,-3},.5f,.8f};
    std::array<AcousticReflectorV1,1> surfaces{wall};
    ReflectionEvaluationV1 value;
    CHECK(EvaluateFirstReflectionsV1(listener,emitter,surfaces,{},value)&&value.count==1&&value.eligibleCount==1);
    const auto path=value.paths[0];
    const double length=2*std::sqrt(10.0),delay=(length-2)/343;
    CHECK((path.bounce==std::array<double,3>{1,0,-3}));
    CHECK(std::abs(path.travelMetres-length)<1e-12&&std::abs(path.tap.delaySeconds-delay)<1e-12);
    CHECK(std::abs(path.tap.leftGain-.5*std::sqrt(.475))<1e-7&&
          std::abs(path.tap.rightGain-.5*std::sqrt(.525))<1e-7&&path.tap.highFrequencyGain==.8f);
    // Loss on only the first leg; reflection energy uses total travel and
    // both actual acoustic segments, not the direct line.
    AcousticOccluderV1 obstruction{{0,-1,-2},{1,1,-1},6,12};
    CHECK(EvaluateFirstReflectionsV1(listener,emitter,surfaces,
          std::span<const AcousticOccluderV1>(&obstruction,1),value)&&value.count==1);
    const double thickness=std::sqrt(10.0)/3;
    CHECK(std::abs(value.paths[0].tap.leftGain-path.tap.leftGain*std::pow(10.,-6*thickness/20))<1e-7);
    CHECK(std::abs(value.paths[0].tap.highFrequencyGain-.8*std::pow(10.,-12*thickness/20))<1e-7);
    // Same geometry reversed has identical path delay and reflected energy.
    pose.position=emitter.position;emitter.position={};CHECK(PrepareSpatialListenerV1(pose,listener));
    CHECK(EvaluateFirstReflectionsV1(listener,emitter,surfaces,{},value)&&value.count==1);
    CHECK(value.paths[0].tap.delaySeconds==path.tap.delaySeconds&&value.paths[0].tap.leftGain==path.tap.rightGain);
    pose.position={};emitter.position={2,0,0};CHECK(PrepareSpatialListenerV1(pose,listener));
    surfaces[0]={{2,-2,-3},{10,2,-3},.5f,.8f}; // finite reflector misses bounce
    CHECK(EvaluateFirstReflectionsV1(listener,emitter,surfaces,{},value)&&value.count==0);
    surfaces[0]={{1,-2,-3},{1,2,3},.5f,1}; // opposite sides
    CHECK(EvaluateFirstReflectionsV1(listener,emitter,surfaces,{},value)&&value.count==0);
    surfaces[0]={{0,-2,-3},{0,2,3},.5f,1}; // listener lies on plane
    CHECK(EvaluateFirstReflectionsV1(listener,emitter,surfaces,{},value)&&value.count==0);
    surfaces[0]=wall;emitter.farDistance=5;emitter.nearDistance=1;
    CHECK(EvaluateFirstReflectionsV1(listener,emitter,surfaces,{},value)&&value.count==0);
    emitter.farDistance=500;emitter.nearDistance=20;
    surfaces[0]={{-10,-2,-100},{10,2,-100},.5f,1}; // delay beyond 250 ms budget
    CHECK(EvaluateFirstReflectionsV1(listener,emitter,surfaces,{},value)&&value.count==0);
    // Sort nearest valid paths; equal-length candidates preserve input order.
    std::array<AcousticReflectorV1,12> many{};
    for(std::size_t i=0;i<many.size();++i) {
        const float z=-float(12-i);many[i]={{-10,-2,z},{10,2,z},.5f,1};
    }
    many[9]=many[10];
    CHECK(EvaluateFirstReflectionsV1(listener,emitter,many,{},value)&&
          value.count==kMaxReflectionTapsV1&&value.eligibleCount==many.size());
    CHECK(value.paths[0].surfaceIndex==11&&value.paths[1].surfaceIndex==9&&value.paths[2].surfaceIndex==10);
    for(std::size_t i=1;i<value.count;++i) CHECK(value.paths[i-1].travelMetres<=value.paths[i].travelMetres);
    const auto kept=value;
    surfaces[0]=wall;surfaces[0].maximum.z=-2;
    CHECK(!EvaluateFirstReflectionsV1(listener,emitter,surfaces,{},value)&&value.count==kept.count);
    surfaces[0]=wall;surfaces[0].maximum.x=surfaces[0].minimum.x;
    CHECK(!EvaluateFirstReflectionsV1(listener,emitter,surfaces,{},value)&&value.count==kept.count);
    surfaces[0]=wall;surfaces[0].reflectivity=2;
    CHECK(!EvaluateFirstReflectionsV1(listener,emitter,surfaces,{},value)&&value.count==kept.count);
    surfaces[0]=wall;surfaces[0].highFrequencyGain=std::numeric_limits<float>::quiet_NaN();
    CHECK(!EvaluateFirstReflectionsV1(listener,emitter,surfaces,{},value)&&value.count==kept.count);
    std::array<AcousticReflectorV1,kMaxReflectionSurfacesV1+1> excess{};
    CHECK(!EvaluateFirstReflectionsV1(listener,emitter,excess,{},value)&&value.count==kept.count);
    surfaces[0]=wall;obstruction.broadLossDbPerMetre=-1;
    CHECK(!EvaluateFirstReflectionsV1(listener,emitter,surfaces,
          std::span<const AcousticOccluderV1>(&obstruction,1),value)&&value.count==kept.count);
    // A real generated reflection tap feeds the streaming delay renderer.
    CHECK(EvaluateFirstReflectionsV1(listener,emitter,surfaces,{},value)&&value.count==1);
    ReflectionDelayV1 render;
    std::array<float,kRate/4+2> history{};
    CHECK(render.Prepare(kRate,history));
    auto tap=value.paths[0].tap;tap.highFrequencyGain=1;
    CHECK(render.SetTaps(std::span<const ReflectionTapV1>(&tap,1)));
    std::array<float,1024> impulse{};impulse[0]=1;
    std::array<float,2048> wet{};
    CHECK(render.Render(impulse,wet));
    const double frame=delay*kRate;const auto whole=static_cast<std::size_t>(frame);
    const double frac=frame-double(whole);
    for(std::size_t i=0;i<impulse.size();++i) {
        const double weight=i==whole ? 1-frac : (i==whole+1 ? frac : 0);
        CHECK(std::abs(wet[2*i]-weight*tap.leftGain)<1e-7&&
              std::abs(wet[2*i+1]-weight*tap.rightGain)<1e-7);
    }
}

void ReflectionDelayStreaming() {
    ReflectionDelayV1 delay,split;
    CHECK(ReflectionDelayV1::RequiredHistoryFrames(0)==0);
    CHECK(ReflectionDelayV1::RequiredHistoryFrames(192000)==48002);
    CHECK(ReflectionDelayV1::RequiredHistoryFrames(8001)==2003);
    std::array<float,2002> a{},b{};
    CHECK(!delay.Prepare(7999,a)&&!delay.Prepare(8001,a));
    CHECK(delay.Prepare(8000,a)&&split.Prepare(8000,b));
    std::array<ReflectionTapV1,2> taps{{{2.5/8000,.5f,.25f,1},{5.0/8000,0,.5f,1}}};
    CHECK(delay.SetTaps(taps)&&split.SetTaps(taps));
    std::array<float,8> impulse{1,0,0,0,0,0,0,0};
    std::array<float,16> wet{};
    CHECK(delay.Render(impulse,wet));
    CHECK((wet==std::array<float,16>{0,0,0,0,.25f,.125f,.25f,.125f,0,0,0,.5f,0,0,0,0}));
    // Compare wrap and partition on 4,096 frames, more than two ring lengths.
    CHECK(delay.Prepare(8000,a)&&split.Prepare(8000,b));
    taps[0]={.25,.25f,.5f,.1f};taps[1]={.12525,.5f,.25f,1};
    CHECK(delay.SetTaps(taps)&&split.SetTaps(taps));
    std::array<float,4096> input{};
    for(std::size_t i=0;i<input.size();++i) input[i]=float(int(i%17)-8)/8;
    std::array<float,8192> full{},parts{};
    CHECK(delay.Render(input,full));
    CHECK(split.Render(std::span<const float>(input).first(13),std::span<float>(parts).first(26)));
    CHECK(split.Render(std::span<const float>(input).subspan(13,2001),std::span<float>(parts).subspan(26,4002)));
    CHECK(split.Render(std::span<const float>(input).subspan(2014),std::span<float>(parts).subspan(4028)));
    CHECK(full==parts);
    // Invalid block is transactional, next valid sample remains in lockstep.
    std::array<float,2> invalid{0,std::numeric_limits<float>::quiet_NaN()};
    std::array<float,4> untouched{7,7,7,7};
    CHECK(!delay.Render(invalid,untouched)&&untouched[0]==7&&untouched[3]==7);
    CHECK(!delay.Render(impulse,std::span<float>(a).first(16)));
    CHECK(!delay.Render(std::span<const float>(a).first(8),wet));
    CHECK(!delay.Render(std::span<const float>(wet).first(8),wet));
    auto bad=taps;bad[0].delaySeconds=.251;CHECK(!delay.SetTaps(bad));
    bad=taps;bad[1].highFrequencyGain=-1;CHECK(!delay.SetTaps(bad));
    bad=taps;bad[0].leftGain=std::numeric_limits<float>::infinity();CHECK(!delay.SetTaps(bad));
    CHECK(delay.Render(impulse,wet));
    std::array<float,16> expected{};
    CHECK(split.Render(impulse,expected)&&wet==expected);
    CHECK(delay.SetTaps({})&&delay.Render(impulse,wet));
    CHECK(std::all_of(wet.begin(),wet.end(),[](float v){return v==0;}));
    CHECK(delay.Prepare(8000,a));
    // Max delay at ring wrap: one impulse exactly at sample 2000.
    ReflectionTapV1 last{.25,1,1,1};
    CHECK(delay.SetTaps(std::span<const ReflectionTapV1>(&last,1)));
    input.fill(0);input[0]=1;
    CHECK(delay.Render(input,full));
    for(std::size_t i=0;i<input.size();++i)
        CHECK(full[2*i]==(i==2000?1:0)&&full[2*i+1]==full[2*i]);
}

void LiveVoiceReflections() {
    constexpr std::uint32_t rate=8000;
    MixerV1 mixer;
    VoiceHandleV1 voice{};
    CHECK(mixer.Prepare(rate,2));
    CHECK(mixer.RequiredReflectionStorageFloats()==4004);
    std::array<float,4004> history{};history.fill(9);
    std::array<float,4> sample{1,0,0,0};
    PcmClipViewV1 clip{sample,rate,PcmChannelsV1::Mono};
    VoiceParamsV1 p;
    p.gain=.25f;p.reflectionCount=1;p.reflections[0]={2.5/rate,.5f,.25f,1};
    CHECK(!mixer.Start(clip,p,voice));
    CHECK(!mixer.PrepareReflections(std::span<float>(history).first(4003)));
    CHECK(mixer.PrepareReflections(history));
    CHECK(mixer.Start(clip,p,voice));
    CHECK(!mixer.PrepareReflections({}));
    std::array<float,16> out{};
    CHECK(mixer.Render(out));
    CHECK((out==std::array<float,16>{.25f,.25f,0,0,.25f,.125f,.25f,.125f,0,0,0,0,0,0,0,0}));
    CHECK(mixer.IsActive(voice)); // clip finished, still draining wet history
    CHECK(!mixer.Release(voice)&&!mixer.SetParams(voice,p));
    CHECK(mixer.Stop(voice)&&!mixer.IsActive(voice));
    // No stale slot data, and no output mutation if destination aliases history.
    constexpr std::array<float,1> silent{0};
    PcmClipViewV1 silence{silent,rate,PcmChannelsV1::Mono};
    CHECK(mixer.Start(silence,p,voice));
    CHECK(!mixer.Render(std::span<float>(history).first(16)));
    CHECK(mixer.Render(out)&&std::all_of(out.begin(),out.end(),[](float v){return v==0;}));
    CHECK(mixer.Stop(voice));
    CHECK(!mixer.Start({std::span<const float>(history).first(4),rate,PcmChannelsV1::Mono},p,voice));
    auto bad=p;bad.reflectionCount=9;CHECK(!mixer.Start(clip,bad,voice));
    bad=p;bad.reflections[0].delaySeconds=.251;CHECK(!mixer.Start(clip,bad,voice));
    bad=p;bad.reflections[0].highFrequencyGain=-1;CHECK(!mixer.Start(clip,bad,voice));
    // Natural end retains late echo even after the dry clip has ended.
    p.reflections[0]={.25,1,1,1};
    constexpr std::array<float,1> impulse{.5f};
    CHECK(mixer.Start({impulse,rate,PcmChannelsV1::Mono},p,voice));
    std::array<float,4400> tail{};
    CHECK(mixer.Render(tail));
    for(std::size_t i=0;i<tail.size()/2;++i) {
        const float expect=i==0?.125f:(i==2000?.5f:0);
        CHECK(tail[2*i]==expect&&tail[2*i+1]==expect);
    }
    CHECK(!mixer.IsActive(voice));
    // Explicit release of a looping source sends only its already-emitted
    // history down the wet path; hard Stop and StopAll keep old semantics.
    p.loop=true;p.reflections[0]={4.0/rate,1,0,1};
    CHECK(mixer.Start({impulse,rate,PcmChannelsV1::Mono},p,voice));
    CHECK(mixer.Render(std::span<float>(out).first(2))&&out[0]==.125f);
    CHECK(mixer.Release(voice)&&mixer.IsActive(voice));
    CHECK(mixer.Render(out));
    CHECK((out==std::array<float,16>{0,0,0,0,0,0,.5f,0,0,0,0,0,0,0,0,0}));
    mixer.StopAll();CHECK(mixer.ActiveVoiceCount()==0);
    // Warm history from a dry voice can be enabled later, and stereo dry
    // channel identity is preserved while wet history is mono average.
    constexpr std::array<float,2> stereo{1,-.5f};
    p={1,0,true};
    CHECK(mixer.Start({stereo,rate,PcmChannelsV1::Stereo},p,voice));
    CHECK(mixer.Render(std::span<float>(out).first(2))&&out[0]==1&&out[1]==-.5f);
    p.gain=0;p.reflectionCount=1;p.reflections[0]={1.0/rate,1,1,1};
    CHECK(mixer.SetParams(voice,p)&&mixer.Render(out)&&out[0]==.25f&&out[1]==.25f);
    CHECK(mixer.Stop(voice));

    // Sample-cadence tap fade-in/out and unchanged target behavior.
    p={0,0,true};
    CHECK(mixer.Start({impulse,rate,PcmChannelsV1::Mono},p,voice));
    p.reflectionCount=1;p.reflections[0]={0,1,1,1};p.transitionMilliseconds=1;
    CHECK(mixer.SetParams(voice,p));
    CHECK(mixer.Render(std::span<float>(out).first(8)));
    CHECK(mixer.SetParams(voice,p));
    CHECK(mixer.Render(std::span<float>(out).subspan(8)));
    for(std::size_t i=0;i<8;++i) CHECK(out[2*i]==.5f*float(i+1)/8&&out[2*i]==out[2*i+1]);
    p.reflectionCount=0;CHECK(mixer.SetParams(voice,p)&&mixer.Render(out));
    for(std::size_t i=0;i<8;++i) CHECK(out[2*i]==.5f*float(7-i)/8);
    CHECK(mixer.Stop(voice));

    // Moving tap, gain/filter ramp and wet history are block invariant.
    MixerV1 split;std::array<float,4004> otherHistory{};
    CHECK(split.Prepare(rate,2)&&split.PrepareReflections(otherHistory));
    VoiceHandleV1 other;
    p={.25f,0,true};p.reflectionCount=1;p.reflections[0]={2.5/rate,.5f,.2f,.4f};
    CHECK(mixer.Start(clip,p,voice)&&split.Start(clip,p,other));
    p.reflections[0]={8.25/rate,.1f,.5f,.8f};p.transitionMilliseconds=4;
    CHECK(mixer.SetParams(voice,p)&&split.SetParams(other,p));
    std::array<float,512> all{},parts{};
    CHECK(mixer.Render(all)&&split.Render(std::span<float>(parts).first(42)));
    CHECK(split.Render(std::span<float>(parts).subspan(42))&&all==parts);
    mixer.StopAll();split.StopAll();
    // Two simultaneous voices use disjoint ring storage even when slot reused.
    p={0,0,true};p.reflectionCount=1;p.reflections[0]={1.0/rate,1,0,1};
    CHECK(mixer.Start({impulse,rate,PcmChannelsV1::Mono},p,voice));
    constexpr std::array<float,1> negative{-.25f};
    p.reflections[0]={2.0/rate,0,1,1};
    CHECK(mixer.Start({negative,rate,PcmChannelsV1::Mono},p,other));
    CHECK(mixer.Render(out));
    CHECK(out[0]==0&&out[1]==0&&out[2]==.5f&&out[3]==0&&out[4]==.5f&&out[5]==-.25f);
    mixer.StopAll();
    // Queued release occupies logical ID until tail drains, then permits reuse.
    ValidatedPcmClipV1 token;
    CHECK(ValidatePcmClipV1({impulse,rate,PcmChannelsV1::Mono},token));
    AudioControlV1 controls;
    p={0,0,true};p.reflectionCount=1;p.reflections[0]={4.0/rate,.5f,.5f,1};
    CHECK(controls.TryStart(3,token,p));
    auto receipt=controls.ApplyPending(mixer);CHECK(receipt.applied==1);
    CHECK(mixer.Render(std::span<float>(out).first(2)));
    CHECK(controls.TryRelease(3)&&controls.TryStart(3,token,p));
    receipt=controls.ApplyPending(mixer);CHECK(receipt.applied==1&&receipt.rejected==1);
    CHECK(mixer.Render(tail)&&mixer.ActiveVoiceCount()==0);
    CHECK(controls.TryStart(3,token,p));
    receipt=controls.ApplyPending(mixer);CHECK(receipt.applied==1&&receipt.rejected==0);
    CHECK(controls.TryStop(3));
    receipt=controls.ApplyPending(mixer);CHECK(receipt.applied==1&&mixer.ActiveVoiceCount()==0);
    CHECK(mixer.PrepareReflections({}));
    CHECK(!mixer.Start(clip,p,voice));
    CHECK(mixer.Prepare(rate,2)&&mixer.RequiredReflectionStorageFloats()==4004);
    CHECK(!mixer.Start(clip,p,voice)); // Prepare detaches history
}
void RoomReverbReference() {
    constexpr std::uint32_t rate=8000;
    const auto needed=RoomReverbV1::RequiredStorageFloats(rate);
    CHECK(needed>1000&&needed<1500);
    CHECK(RoomReverbV1::RequiredStorageFloats(7999)==0);
    CHECK(RoomReverbV1::RequiredStorageFloats(192001)==0);
    CHECK(RoomReverbV1::RequiredStorageFloats(192000)<30000);
    RoomReverbV1 a,b;
    std::vector<float> memory(needed,12345.f),other(needed,-12345.f);
    CHECK(!a.Prepare(rate,std::span<float>(memory).first(needed-1)));
    CHECK(!a.SetParams({1,.4f,1,0}));
    CHECK(a.Prepare(rate,memory)&&b.Prepare(rate,other));
    CHECK(a.SetParams({1,.4f,1,0})&&b.SetParams({1,.4f,1,0}));
    constexpr std::size_t frames=rate*2;
    std::vector<float> input(frames),out(frames*2),split(frames*2);
    input[0]=1;
    auto render=[&](RoomReverbV1& room,const std::vector<float>& src,std::vector<float>& dst,std::size_t chunk){
        for(std::size_t at=0;at<src.size();) {
            const auto n=std::min(chunk,src.size()-at);
            CHECK(room.Process(std::span<const float>(src).subspan(at,n),std::span<float>(dst).subspan(at*2,n*2)));
            at+=n;
        }
    };
    render(a,input,out,4096);render(b,input,split,137);
    CHECK(out==split);
    // 29.7 ms at 8 kHz, rounded up to odd length 239; independent
    // input/output matrix coefficients yield the earliest .25 impulse.
    for(std::size_t i=0;i<239*2;++i) CHECK(out[i]==0);
    CHECK(out[239*2]==.25f&&out[239*2+1]==.25f);
    double early=0,late=0;
    for(std::size_t i=0;i<out.size();++i) {
        CHECK(std::isfinite(out[i])&&std::abs(out[i])<=1);
        if(i<rate/2*2)early+=double(out[i])*out[i];
        if(i>=rate*2)late+=double(out[i])*out[i];
    }
    CHECK(early>.1&&late<early*1.e-6&&!a.TailActive()&&!b.TailActive());
    // Longer requested decay retains greater energy in a fixed late window.
    CHECK(a.Prepare(rate,memory)&&a.SetParams({1,1.2f,1,0}));
    render(a,input,out,733);
    double longLate=0;
    for(std::size_t i=rate*2;i<out.size();++i)longLate+=double(out[i])*out[i];
    CHECK(longLate>late*10&&longLate>1.e-6);
    // A rebind/reset discards history without reading nonzero stale storage.
    a.ResetHistory();std::fill(input.begin(),input.end(),0.f);
    render(a,input,out,4096);CHECK(std::all_of(out.begin(),out.end(),[](float v){return v==0;}));
    // Invalid block and parameter requests do not advance or overwrite output.
    CHECK(a.Prepare(rate,memory)&&b.Prepare(rate,other));
    CHECK(a.SetParams({1,.5f,.5f,0})&&b.SetParams({1,.5f,.5f,0}));
    const auto nan=std::numeric_limits<float>::quiet_NaN();
    std::array<float,2> bad{1,nan};std::array<float,4> untouched{7,7,7,7};
    CHECK(!a.Process(bad,untouched)&&untouched[0]==7&&untouched[3]==7);
    CHECK(!a.SetParams({nan,.5f,.5f,0})&&!a.SetParams({1,.09f,.5f,0})&&!a.SetParams({1,8.1f,1,0}));
    CHECK(!a.Process(std::span<const float>(memory).first(2),untouched));
    CHECK(!a.Process(std::span<const float>(untouched).first(2),untouched));
    CHECK(!a.Process(std::span<const float>(input).first(2),std::span<float>(memory).first(4)));
    input[0]=1;render(a,input,out,101);render(b,input,split,4096);CHECK(out==split);
    // Mid-tail ramp is partition invariant; repeated identical target
    // updates must not restart it.
    CHECK(a.Prepare(rate,memory)&&b.Prepare(rate,other));
    CHECK(a.SetParams({1,1.2f,1,0})&&b.SetParams({1,1.2f,1,0}));
    std::array<float,800> pulse{};pulse[0]=1;
    std::array<float,1600> first{},second{};
    CHECK(a.Process(pulse,first)&&b.Process(pulse,second)&&first==second);
    const RoomReverbParamsV1 next{.3f,.2f,.1f,100};
    CHECK(a.SetParams(next)&&b.SetParams(next));
    std::fill(pulse.begin(),pulse.end(),0.f);
    CHECK(a.Process(pulse,first));
    CHECK(b.Process(std::span<const float>(pulse).first(201),std::span<float>(second).first(402)));
    CHECK(b.SetParams(next));
    CHECK(b.Process(std::span<const float>(pulse).subspan(201),std::span<float>(second).subspan(402)));
    CHECK(first==second);
    double damped=0;
    for(float sample:first)damped+=double(sample)*sample;
    CHECK(damped>0);
    // Independent high-band comparison with the same sequence and delay
    // geometry: damping must reduce late high-frequency difference energy.
    CHECK(a.Prepare(rate,memory)&&b.Prepare(rate,other));
    CHECK(a.SetParams({1,1.2f,1,0})&&b.SetParams({1,1.2f,0,0}));
    std::fill(input.begin(),input.end(),0.f);
    for(std::size_t i=0;i<800;++i)input[i]=(i&1u)?-.2f:.2f;
    render(a,input,out,521);render(b,input,split,257);
    double bright=0,absorbed=0;
    for(std::size_t i=rate*2/4;i<out.size();++i) if(i>=2) {
        const double x=double(out[i])-out[i-2],y=double(split[i])-split[i-2];
        bright+=x*x;absorbed+=y*y;
    }
    CHECK(bright>0&&absorbed<bright*.5);
    // Longest decay and maximum legal input remain finite and bounded.
    CHECK(a.Prepare(rate,memory)&&a.SetParams({1,8,1,0}));
    std::fill(input.begin(),input.end(),1.f);
    render(a,input,out,1024);CHECK(std::all_of(out.begin(),out.end(),[](float v){return std::isfinite(v)&&std::abs(v)<=1;}));
}
void LiveRoomReverb() {
    constexpr std::uint32_t rate=8000;
    MixerV1 mixer,reference;VoiceHandleV1 voice,other;
    CHECK(mixer.Prepare(rate,2)&&reference.Prepare(rate,2));
    std::vector<float> memory(mixer.RequiredRoomReverbStorageFloats(),2),bank(mixer.RequiredReflectionStorageFloats(),3);
    CHECK(mixer.PrepareRoomReverb(memory)&&mixer.PrepareReflections(bank));
    CHECK(!mixer.PrepareReflections(memory)&&!mixer.PrepareRoomReverb(bank)); // overlap bank
    std::array<float,1> impulse{.5f};
    PcmClipViewV1 clip{impulse,rate,PcmChannelsV1::Mono};
    VoiceParamsV1 p;p.reverbSend=1;
    CHECK(!reference.Start(clip,p,other));
    CHECK(!mixer.Start({std::span<const float>(memory).first(1),rate,PcmChannelsV1::Mono},p,other));
    CHECK(mixer.SetRoomReverb({1,.2f,1,0}));
    CHECK(mixer.Start(clip,p,voice));
    CHECK(!mixer.PrepareRoomReverb(memory)); // active voice
    std::vector<float> out(1024);
    CHECK(!mixer.Render(std::span<float>(memory).first(2))&&mixer.IsActive(voice));
    CHECK(mixer.Render(out)&&!mixer.IsActive(voice)&&mixer.RoomReverbTailActive());
    CHECK(out[0]==.5f&&out[1]==.5f&&out[2]==0);
    CHECK(out[239*2]==.125f&&out[239*2+1]==.125f);
    mixer.StopAll();CHECK(!mixer.RoomReverbTailActive());
    CHECK(mixer.Render(out)&&std::all_of(out.begin(),out.end(),[](float v){return v==0;}));
    // No send with a live bank is bit-exact dry against a legacy mixer.
    p.reverbSend=0;p.loop=true;
    CHECK(mixer.Start(clip,p,voice)&&reference.Start(clip,p,other));
    std::vector<float> dry(out.size());
    CHECK(mixer.Render(out)&&reference.Render(dry)&&out==dry);
    mixer.StopAll();reference.StopAll();
    // Live per-voice send and global room params through ordinary owner queue.
    AudioControlV1 controls;ValidatedPcmClipV1 token;
    CHECK(ValidatePcmClipV1(clip,token));p.reverbSend=1;p.loop=false;
    CHECK(controls.TrySetRoomReverb({.75f,.2f,.5f,4})&&controls.TryStart(3,token,p));
    CHECK(!controls.TrySetRoomReverb({2,.2f,1,0}));
    const auto receipts=controls.ApplyPending(mixer);CHECK(receipts.applied==2&&receipts.rejected==0);
    CHECK(mixer.Render(out)&&mixer.RoomReverbTailActive());
    CHECK(std::any_of(out.begin()+2,out.end(),[](float v){return v!=0;}));
    CHECK(controls.TryStopAll());CHECK(controls.ApplyPending(mixer).applied==1);
    CHECK(!mixer.RoomReverbTailActive());
    CHECK(mixer.Prepare(rate,2)&&!mixer.Start(clip,p,voice)); // Prepare detaches.
}
void MasterOutputAndMute() {
    const std::array<float,2> samples{.75f,-.5f};
    const PcmClipViewV1 clip{samples,8000,PcmChannelsV1::Stereo};
    MixerV1 left,right;
    CHECK(!left.SetOutputGain({.5f,0})&&!left.SetOutputMuted(true));
    CHECK(left.Prepare(8000,2)&&right.Prepare(8000,2));
    VoiceHandleV1 a{},b{};
    CHECK(left.Start(clip,{1,0,true},a)&&right.Start(clip,{1,0,true},b));
    CHECK(left.SetOutputGain({0,1})&&right.SetOutputGain({0,1}));
    std::array<float,16> all{},parts{};
    CHECK(left.Render(all));
    CHECK(right.Render(std::span(parts).first(6)));
    CHECK(right.Render(std::span(parts).subspan(6)));
    CHECK(all==parts);
    for(std::size_t frame=0;frame<8;++frame) {
        const float gain=float(7-frame)/8.f;
        CHECK(all[2*frame]==samples[0]*gain);
        CHECK(all[2*frame+1]==samples[1]*gain);
    }
    CHECK(left.SetOutputGain({.5f,0}));
    CHECK(!left.SetOutputGain({-1,0})&&!left.SetOutputGain({1.01f,0})&&
          !left.SetOutputGain({std::numeric_limits<float>::quiet_NaN(),0})&&
          !left.SetOutputGain({1,1001}));
    CHECK(!left.SetOutputMuted(true,1001)&&left.TargetOutputGain()==.5f&&!left.OutputMuted());
    CHECK(left.SetOutputMuted(true)&&left.OutputMuted());
    CHECK(left.SetOutputGain({.25f,500}));
    CHECK(left.Render(all)&&std::all_of(all.begin(),all.end(),[](float v){return v==0&&!std::signbit(v);}));
    CHECK(left.IsActive(a)&&left.TargetOutputGain()==.25f);
    CHECK(left.SetOutputMuted(false,1));
    CHECK(left.Render(all));
    for(std::size_t frame=0;frame<8;++frame) {
        const float gain=.25f*float(frame+1)/8.f;
        CHECK(all[2*frame]==samples[0]*gain);
        CHECK(all[2*frame+1]==samples[1]*gain);
    }
    // A gain transition follows silent rendered time, not active voice count.
    left.StopAll();CHECK(left.SetOutputGain({1,1}));
    CHECK(left.Render(all));
    CHECK(left.Start(clip,{1,0,true},a));
    std::array<float,2> pair{};
    CHECK(left.Render(pair)&&(pair==samples));
    CHECK(left.Start(clip,{1,0,true},b));
    CHECK(left.SetOutputGain({.5f,0}));
    CHECK(left.Render(pair)&&(pair==samples)); // before, not after, final hard clipping
    left.StopAll();CHECK(left.SetOutputMuted(true));
    CHECK(left.Prepare(8000,2)&&!left.OutputMuted()&&left.TargetOutputGain()==1.f);
}

void MutedWetTimeline() {
    constexpr std::uint32_t rate=8000;
    MixerV1 a,b;
    CHECK(a.Prepare(rate,1)&&b.Prepare(rate,1));
    std::vector<float> ar(a.RequiredReflectionStorageFloats()),br(b.RequiredReflectionStorageFloats());
    std::vector<float> aw(a.RequiredRoomReverbStorageFloats()),bw(b.RequiredRoomReverbStorageFloats());
    CHECK(a.PrepareReflections(ar)&&b.PrepareReflections(br)&&
          a.PrepareRoomReverb(aw)&&b.PrepareRoomReverb(bw));
    CHECK(a.SetRoomReverb({1,.2f,.75f,0})&&b.SetRoomReverb({1,.2f,.75f,0}));
    const std::array<float,1> pulse{.5f};
    VoiceParamsV1 p;p.reflectionCount=1;p.reflections[0]={.01,.5f,.5f,1};p.reverbSend=1;
    VoiceHandleV1 va{},vb{};
    CHECK(a.Start({pulse,rate,PcmChannelsV1::Mono},p,va)&&
          b.Start({pulse,rate,PcmChannelsV1::Mono},p,vb));
    std::array<float,2> oneA{},oneB{};
    CHECK(a.Render(oneA)&&b.Render(oneB)&&oneA==oneB);
    CHECK(a.SetOutputMuted(true));
    std::array<float,192> muted{},reference{};
    CHECK(a.Render(muted)&&b.Render(reference));
    CHECK(std::all_of(muted.begin(),muted.end(),[](float v){return v==0;}));
    CHECK(std::any_of(reference.begin(),reference.end(),[](float v){return v!=0;}));
    CHECK(a.RoomReverbTailActive()==b.RoomReverbTailActive());
    CHECK(a.SetOutputMuted(false,0));
    std::array<float,1024> resumed{},same{};
    CHECK(a.Render(resumed)&&b.Render(same)&&resumed==same);
    CHECK(std::any_of(same.begin(),same.end(),[](float v){return v!=0;}));
}

void MasterControlAndSessionContracts() {
    const std::array<float,1> samples{.5f};
    ValidatedPcmClipV1 token{};
    CHECK(ValidatePcmClipV1(Mono(samples),token));
    MixerV1 mixer;CHECK(mixer.Prepare(kRate,2));
    AudioControlV1 control;
    CHECK(control.SessionState()==AudioSessionStateV1::Unclaimed);
    CHECK(control.TryClaimStreamFromOwner()&&!control.TryClaimStreamFromOwner());
    CHECK(control.SessionState()==AudioSessionStateV1::Starting);
    control.SetStreamRunningFromOwner(true);
    CHECK(control.StreamRunning());
    CHECK(control.TryStart(0,token,{1,0,true}));
    CHECK(control.ApplyPending(mixer).applied==1);
    for(std::uint32_t i=0;i<kAudioControlCapacityV1;++i) CHECK(control.TrySetParams(0,{1,0,true}));
    CHECK(!control.TrySetOutputGain({.25f,0}));
    CHECK(control.TrySetOutputMuted(true)); // mailbox is independent of FIFO capacity
    const auto receipt=control.ApplyPending(mixer);
    CHECK(receipt.applied==kAudioControlBatchV1+1&&receipt.rejected==0&&mixer.OutputMuted());
    std::array<float,2> mixed{};
    CHECK(mixer.Render(mixed)&&(mixed==std::array<float,2>{0,0}));
    for(std::uint32_t i=1;i<kAudioControlCapacityV1/kAudioControlBatchV1;++i)
        CHECK(control.ApplyPending(mixer).applied==kAudioControlBatchV1);
    CHECK(control.TrySetOutputGain({.5f,0})&&control.TrySetOutputMuted(false,0));
    CHECK(control.ApplyPending(mixer).applied==2);
    CHECK(mixer.Render(mixed)&&(mixed==std::array<float,2>{.25f,.25f}));
    CHECK(control.TrySetOutputMuted(false,0)&&control.ApplyPending(mixer).applied==0);
    CHECK(!control.TrySetOutputMuted(false,1001)&&!control.TrySetOutputGain({2,0}));
    control.FinishStreamFromOwner();
    CHECK(!control.StreamRunning()&&control.StopRequested()&&control.SessionState()==AudioSessionStateV1::Finished);
    CHECK(!control.TryClaimStreamFromOwner()&&!control.TryStart(0,token)&&!control.TrySetOutputMuted(true));
    control.SetStreamRunningFromOwner(true);CHECK(!control.StreamRunning());
    // Simulated owner lifecycles, no device or endpoint failure claim.
    for(unsigned i=0;i<140;++i) {
        AudioControlV1 session;
        CHECK(session.TryClaimStreamFromOwner()&&!session.TryClaimStreamFromOwner());
        if(i%3==0) session.RequestStop();
        else if(i%3==1) {session.SetStreamRunningFromOwner(true);CHECK(session.StreamRunning());session.RequestStop();}
        // Third lane represents terminal owner failure before any ready state.
        session.FinishStreamFromOwner();
        CHECK(session.SessionState()==AudioSessionStateV1::Finished&&!session.StreamRunning());
        CHECK(session.StopRequested()&&!session.TryStopAll()&&!session.TryClaimStreamFromOwner());
    }
}

void ConcurrentMuteMailbox() {
    const std::array<float,1> samples{.5f};
    ValidatedPcmClipV1 token;
    CHECK(ValidatePcmClipV1(Mono(samples),token));
    MixerV1 mixer;AudioControlV1 controls;
    CHECK(mixer.Prepare(kRate,1)&&controls.TryStart(0,token,{1,0,true}));
    CHECK(controls.ApplyPending(mixer).applied==1);
    std::atomic<bool> done{false},ok{true};
    std::jthread producer([&]{
        for(unsigned i=0;i<4000;++i) {
            if(!controls.TrySetOutputMuted(i%2==0)) ok.store(false,std::memory_order_relaxed);
        }
        if(!controls.TrySetOutputMuted(true)) ok.store(false,std::memory_order_relaxed);
        done.store(true,std::memory_order_release);
    });
    bool valid=true;
    std::array<float,2> pair{};
    do {
        const auto receipt=controls.ApplyPending(mixer);
        valid=receipt.rejected==0&&mixer.Render(pair)&&
            pair[0]==pair[1]&&(pair[0]==0.f||pair[0]==.5f)&&valid;
    } while(!done.load(std::memory_order_acquire));
    producer.join();
    CHECK(valid&&ok.load(std::memory_order_relaxed));
    CHECK(controls.ApplyPending(mixer).rejected==0);
    CHECK(mixer.OutputMuted()&&mixer.Render(pair)&&(pair==std::array<float,2>{0,0}));
}

void RecoverableSessionContracts() {
    using detail::RunWasapiRecoveryV1;
    const auto retryable=[](const WasapiPlaybackV1& r) noexcept {
        return r.result==-7;
    };
    const auto noWait=[](AudioControlV1&,std::uint32_t) noexcept {return true;};
    MixerV1 mixer;
    const std::array<float,4> clip{.125f,.25f,.375f,.5f};
    ValidatedPcmClipV1 token;
    CHECK(ValidatePcmClipV1(Mono(clip),token));
    CHECK(mixer.Prepare(kRate,2));
    AudioControlV1 session;
    CHECK(session.TryStart(0,token,{1,0,true}));
    unsigned attempts=0, waits=0;
    const auto result=RunWasapiRecoveryV1(mixer,session,{3,20},
        [&](MixerV1& m,AudioControlV1& c) noexcept {
            WasapiPlaybackV1 r;
            CHECK(c.SessionState()==(attempts==0?AudioSessionStateV1::Starting:AudioSessionStateV1::Recovering));
            const auto receipt=c.ApplyPending(m);
            CHECK(receipt.applied==1&&receipt.rejected==0&&m.ActiveVoiceCount()==1);
            c.SetStreamRunningFromOwner(true);
            CHECK(c.StreamRunning());
            std::array<float,4> out{};
            CHECK(m.Render(out));
            r.commandsApplied=receipt.applied;
            r.mixedFrames=2;
            if(attempts++==0) {
                CHECK((out==std::array<float,4>{.125f,.125f,.25f,.25f}));
                r.stage=WasapiStageV1::ReleaseBuffer; r.result=-7;
                // Mixer already advanced, but delivery was not confirmed.
            } else {
                CHECK((out==std::array<float,4>{.1875f,.1875f,.25f,.25f}));
                r.stage=WasapiStageV1::Complete; r.submittedFrames=2;
                r.drained=true; r.stoppedByRequest=true;
                c.RequestStop();
            }
            return r;
        },retryable,[&](AudioControlV1& c,std::uint32_t delay) noexcept {
            ++waits;
            CHECK(c.SessionState()==AudioSessionStateV1::Recovering&&!c.StreamRunning()&&delay==20);
            CHECK(mixer.ActiveVoiceCount()==1);
            CHECK(c.TrySetOutputGain({.5f,0}));
            return true;
        });
    CHECK(result.terminal&&result.attempts==2&&result.failures==1&&waits==1);
    CHECK(result.lastFailure.stage==WasapiStageV1::ReleaseBuffer&&result.lastFailure.result==-7);
    CHECK(result.mixedFrames==4&&result.submittedFrames==2&&result.mixedFramesInFailedAttempts==2);
    CHECK(result.commandsApplied==2&&result.commandsRejected==0&&!result.retryBudgetExhausted);
    CHECK(session.SessionState()==AudioSessionStateV1::Finished&&session.StopRequested());
    CHECK(mixer.ActiveVoiceCount()==0&&!session.TrySetOutputMuted(true));

    // Invalid configuration and duplicate ownership must not touch the mixer.
    AudioControlV1 untouched;
    VoiceHandleV1 voice;
    CHECK(mixer.Start(Mono(clip),{},voice));
    const auto never=[](MixerV1&,AudioControlV1&) noexcept {
        CHECK(false); return WasapiPlaybackV1{};
    };
    auto invalid=RunWasapiRecoveryV1(mixer,untouched,{kMaxWasapiReopensV1+1,0},
                                    never,retryable,noWait);
    CHECK(invalid.attempts==0&&invalid.terminal.result==detail::kInvalidWasapiRequestV1);
    CHECK(untouched.SessionState()==AudioSessionStateV1::Unclaimed&&mixer.IsActive(voice));
    invalid=RunWasapiRecoveryV1(mixer,untouched,{0,kMaxWasapiRetryDelayMillisecondsV1+1},
                                never,retryable,noWait);
    CHECK(invalid.attempts==0&&mixer.IsActive(voice));
    CHECK(untouched.TryClaimStreamFromOwner());
    invalid=RunWasapiRecoveryV1(mixer,untouched,{},never,retryable,noWait);
    CHECK(invalid.attempts==0&&untouched.SessionState()==AudioSessionStateV1::Starting);
    CHECK(mixer.IsActive(voice));
    untouched.FinishStreamFromOwner();
    untouched.SetStreamRecoveringFromOwner();
    untouched.SetStreamRunningFromOwner(true);
    CHECK(untouched.SessionState()==AudioSessionStateV1::Finished);
    mixer.StopAll();

    // Repeated endpoint failures, non-retryable failures and cancellation.
    const auto failure=[](MixerV1&,AudioControlV1&) noexcept {
        WasapiPlaybackV1 r; r.stage=WasapiStageV1::Endpoint; r.result=-7; return r;
    };
    for(unsigned i=0;i<140;++i) {
        AudioControlV1 queue;
        unsigned backoffs=0;
        const auto exhausted=RunWasapiRecoveryV1(mixer,queue,{i%(kMaxWasapiReopensV1+1),0},
            failure,retryable,[&](AudioControlV1& c,std::uint32_t) noexcept {
                ++backoffs; CHECK(c.SessionState()==AudioSessionStateV1::Recovering); return true;
            });
        CHECK(exhausted.retryBudgetExhausted&&exhausted.attempts==backoffs+1);
        CHECK(exhausted.failures==exhausted.attempts&&!exhausted.terminal);
        CHECK(exhausted.attempts==1+i%(kMaxWasapiReopensV1+1));
        CHECK(queue.SessionState()==AudioSessionStateV1::Finished&&queue.StopRequested());
    }
    AudioControlV1 cancelled;
    const auto stopped=RunWasapiRecoveryV1(mixer,cancelled,{8,50},failure,retryable,
        [](AudioControlV1& c,std::uint32_t) noexcept {
            c.RequestStop(); return false;
        });
    CHECK(stopped.attempts==1&&stopped.stoppedWhileRecovering&&!stopped.retryBudgetExhausted);
    CHECK(!stopped.terminal&&cancelled.SessionState()==AudioSessionStateV1::Finished);
    AudioControlV1 fatal;
    const auto failed=RunWasapiRecoveryV1(mixer,fatal,{8,0},failure,
        [](const WasapiPlaybackV1&) noexcept{return false;},noWait);
    CHECK(failed.attempts==1&&failed.failures==1&&!failed.retryBudgetExhausted);
    const auto limit=(std::numeric_limits<std::uint64_t>::max)();
    auto total=limit-1; detail::AddSaturating(total,2);
    CHECK(total==limit);
}

} // namespace

int main() {
    RecoverableSessionContracts();
    ConcurrentMuteMailbox();
    MasterOutputAndMute();
    MutedWetTimeline();
    MasterControlAndSessionContracts();
    SilenceAndValidation();
    EndAndMix();
    LoopStopAndReuse();
    TransactionalOutput();
    BlockEquivalence();
    FiniteAndBounded();
    ControlQueue();
    ConcurrentControlQueue();
    SpatialPositionAndEnergy();
    PlaybackRateAndTransitions();
    DopplerReference();
    AcousticDirectPath();
    HighBandFilter();
    ReflectionGeometry();
    ReflectionDelayStreaming();
    LiveVoiceReflections();
    RoomReverbReference();
    LiveRoomReverb();
    if (failures != 0) {
        std::cerr << failures << '/' << checks << " Black Echo checks failed\n";
        return 1;
    }
    std::cout << "PASS Black Echo: " << checks << " checks (synthetic CPU PCM only)\n";
    return 0;
}
