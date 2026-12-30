#include "black_echo_wasapi.h"
#include "black_echo_wasapi_recovery.h"
#include "black_echo_spatial.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <string_view>
#include <vector>
#include <chrono>
#include <thread>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <audioclient.h>

namespace {
using namespace black::echo;
int failures = 0;
int checks = 0;
void Check(bool ok, const char* message) {
    ++checks;
    if (!ok) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
void Contracts() {
    MixerV1 mixer;
    const auto initial = PlayWasapiV1(mixer, 1);
    Check(!initial && initial.stage == WasapiStageV1::InvalidRequest &&
          initial.mixedFrames == 0 && initial.submittedFrames == 0, "unprepared mixer");
    Check(mixer.Prepare(48000, 2), "prepare");
    const std::array<float, 2> data{.25f, -.25f};
    VoiceHandleV1 voice{};
    Check(mixer.Start({data, 48000, PcmChannelsV1::Mono}, {}, voice), "start");
    for (const auto count : {std::uint64_t{0}, std::uint64_t{48000} *
             kMaxWasapiPlaybackSecondsV1 + 1, (std::numeric_limits<std::uint64_t>::max)()}) {
        const auto invalid = PlayWasapiV1(mixer, count);
        Check(!invalid && invalid.stage == WasapiStageV1::InvalidRequest &&
              invalid.result != 0 && invalid.mixedFrames == 0 && invalid.submittedFrames == 0 &&
              !invalid.drained && mixer.IsActive(voice), "invalid count leaves mixer untouched");
    }
    std::array<float, 4> out{};
    Check(mixer.Render(out) && out == std::array<float, 4>{.25f,.25f,-.25f,-.25f},
          "exact unchanged cursor");
    Check(!mixer.IsActive(voice), "voice finished");
    Check(std::string_view(WasapiStageNameV1(WasapiStageV1::Complete)) == "complete", "stage name");
    AudioControlV1 control;
    control.RequestStop();
    const auto stopped=StreamWasapiV1(mixer,control);
    Check(stopped && stopped.stoppedByRequest && stopped.cancelledBeforeStart &&
          stopped.mixedFrames==0 && stopped.discardedFrames==0 &&
          control.SessionState()==AudioSessionStateV1::Finished &&
          !control.StreamRunning(), "pre-stopped continuous stream does not open endpoint");
    Check(mixer.Start({data,48000,PcmChannelsV1::Mono},{},voice), "new voice after stopped stream");
    const auto reused=StreamWasapiV1(mixer,control);
    Check(!reused && reused.stage==WasapiStageV1::InvalidRequest &&
          mixer.IsActive(voice), "reused finished queue rejected without mutating mixer");
    AudioControlV1 claimed;
    Check(claimed.TryClaimStreamFromOwner(), "claim manually");
    const auto duplicate=StreamWasapiV1(mixer,claimed);
    Check(!duplicate && duplicate.stage==WasapiStageV1::InvalidRequest &&
          mixer.IsActive(voice) && claimed.SessionState()==AudioSessionStateV1::Starting,
          "duplicate owner rejected without ending incumbent");
    claimed.FinishStreamFromOwner();
    MixerV1 unprepared;
    AudioControlV1 terminal;
    const auto failure=StreamWasapiV1(unprepared,terminal);
    Check(!failure && failure.stage==WasapiStageV1::InvalidRequest &&
          terminal.SessionState()==AudioSessionStateV1::Finished &&
          !terminal.TrySetOutputMuted(true), "terminal failure closes control session");
    WasapiPlaybackV1 lost;
    lost.stage=WasapiStageV1::Padding;
    for(const HRESULT hr : {AUDCLNT_E_DEVICE_INVALIDATED,AUDCLNT_E_RESOURCES_INVALIDATED,
                           AUDCLNT_E_SERVICE_NOT_RUNNING}) {
        lost.result=static_cast<std::int32_t>(hr);
        Check(IsRetryableWasapiFailureV1(lost),"endpoint invalidation/service stopped is retryable");
    }
    lost.stage=WasapiStageV1::Mix;
    Check(!IsRetryableWasapiFailureV1(lost),"DSP failures do not retry even with endpoint HRESULT");
    lost.stage=WasapiStageV1::Endpoint;
    lost.result=static_cast<std::int32_t>(HRESULT_FROM_WIN32(ERROR_NOT_FOUND));
    Check(IsRetryableWasapiFailureV1(lost),"missing endpoint can be retried");
    lost.stage=WasapiStageV1::AcquireBuffer;
    Check(!IsRetryableWasapiFailureV1(lost),"unrelated missing object does not retry");
    lost.result=static_cast<std::int32_t>(E_INVALIDARG);
    Check(!IsRetryableWasapiFailureV1(lost),"invalid arguments do not retry");
    AudioControlV1 recoveryCancelled;
    recoveryCancelled.RequestStop();
    const auto recovery=StreamWasapiRecoveringV1(mixer,recoveryCancelled);
    Check(recovery.terminal&&recovery.terminal.cancelledBeforeStart&&recovery.attempts==1&&
          recovery.failures==0&&recovery.mixedFrames==0&&recovery.terminal.renderedBlocks==0,
          "cancelled recovery opens no endpoint");
    std::cout << (failures ? "FAIL " : "PASS ") << checks
              << " WASAPI contract checks (no endpoint opened)\n";
}

// A single quiet, windowed 440-Hz diagnostic signal, not music.
// No recording, no modifications to endpoint/session volume or mute state.
int Device(std::uint32_t rate) {
    const std::size_t frames = rate / 2;
    const std::size_t fade = rate / 50;
    std::vector<float> clip(frames);
    for (std::size_t i = 0; i < frames; ++i) {
        const double envelope = std::min({1.0, double(i)/fade, double(frames - 1 - i)/fade});
        clip[i] = static_cast<float>(0.06 * envelope *
            std::sin(2.0 * std::numbers::pi_v<double> * 440.0 * double(i) / rate));
    }
    MixerV1 mixer;
    VoiceHandleV1 voice{};
    if (!mixer.Prepare(rate, 4) || !mixer.Start({clip, rate, PcmChannelsV1::Mono}, {}, voice))
        return 1;
    const auto result = PlayWasapiV1(mixer, frames);
    std::cout << "WASAPI stage=" << WasapiStageNameV1(result.stage)
              << " HRESULT=0x" << std::hex << static_cast<std::uint32_t>(result.result) << std::dec
              << " rate=" << result.sampleRate << " buffer=" << result.endpointBufferFrames
              << " mixRate=" << result.endpointMixRate << " mixChannels=" << result.endpointMixChannels
              << " mixed=" << result.mixedFrames << " submitted=" << result.submittedFrames
              << " packets=" << result.packets << " events=" << result.events
              << " emptyPadding=" << result.emptyPaddingWhileStreaming
              << " streamLatency100ns=" << result.streamLatency100ns
              << " drained=" << result.drained << '\n';
    if (result.endpointUnavailable) {
        std::cout << "SKIP: no default Windows render endpoint\n";
        return 77;
    }
    if (!result || result.mixedFrames != frames || result.submittedFrames != frames ||
        result.packets == 0 || result.endpointBufferFrames == 0 || mixer.IsActive(voice))
        return 1;
    std::cout << "PASS: actual Windows shared endpoint accepted and drained PCM (not acoustic capture)\n";
    return 0;
}
// Real producer/owner interaction, opt-in. A low-level periodic diagnostic
// signal starts, changes gain/pan, stops, then drains the shared queue.
int Continuous() {
    constexpr std::uint32_t rate=48000;
    std::array<float,rate/10> clip{};
    for (std::size_t i=0;i<clip.size();++i)
        clip[i]=static_cast<float>(0.025*std::sin(2.0*std::numbers::pi_v<double>*440.0*double(i)/rate));
    ValidatedPcmClipV1 token;
    MixerV1 mixer;
    AudioControlV1 control;
    if (!ValidatePcmClipV1({clip,rate,PcmChannelsV1::Mono},token) || !mixer.Prepare(rate,4))
        return 1;
    WasapiPlaybackV1 result;
    std::atomic<bool> done{false};
    std::thread owner([&]{
        result=StreamWasapiV1(mixer,control);
        done.store(true,std::memory_order_release);
    });
    using namespace std::chrono_literals;
    const auto readyDeadline=std::chrono::steady_clock::now()+3s;
    while (!control.StreamRunning() && !done.load(std::memory_order_acquire) &&
           std::chrono::steady_clock::now()<readyDeadline) std::this_thread::sleep_for(5ms);
    bool accepted=control.StreamRunning();
    if (accepted) {
        accepted=control.TryStart(0,token,{1,0,true});
        std::this_thread::sleep_for(180ms);
        accepted=control.TrySetParams(0,{.5f,1,true}) && accepted;
        std::this_thread::sleep_for(180ms);
        accepted=control.TryStop(0) && accepted;
        std::this_thread::sleep_for(100ms);
    }
    control.RequestStop();
    owner.join();
    std::cout << "continuous stage=" << WasapiStageNameV1(result.stage)
              << " frames=" << result.submittedFrames << " mixed=" << result.mixedFrames
              << " commands=" << result.commandsApplied << '/' << result.commandsRejected
              << " stopped=" << result.stoppedByRequest << " drained=" << result.drained << '\n';
    if (result.endpointUnavailable) return 77;
    if (!accepted || !result || !result.stoppedByRequest || result.commandsApplied!=3 ||
        result.commandsRejected!=0 || result.submittedFrames<rate/4 ||
        result.mixedFrames!=result.submittedFrames || control.StreamRunning() ||
        mixer.ActiveVoiceCount()!=0) return 1;
    std::cout << "PASS: continuous owner-thread playback with concurrent game controls\n";
    return 0;
}
int SpatialDevice(bool acoustic=false) {
    constexpr std::uint32_t rate=48000;
    std::array<float,rate/10> clip{};
    for (std::size_t i=0;i<clip.size();++i)
        clip[i]=static_cast<float>((acoustic ? 0.02 : 0.025)*std::sin(2.0*std::numbers::pi_v<double>*440.0*double(i)/rate)+
            (acoustic ? 0.005*std::sin(2.0*std::numbers::pi_v<double>*4800.0*double(i)/rate) : 0.0));
    ValidatedPcmClipV1 token;
    MixerV1 mixer;
    AudioControlV1 control;
    PreparedSpatialListenerV1 listener;
    SpatialEmitterV1 emitter;
    emitter.loop=true;
    emitter.farDistance=8;
    emitter.transitionMilliseconds=acoustic ? 20u : 0u;
    const AcousticOccluderV1 wall{{-.5f,-1,-.8f},{.5f,1,-.4f},30,60};
    unsigned blocked=0,clear=0;
    if (!ValidatePcmClipV1({clip,rate,PcmChannelsV1::Mono},token) ||
        !mixer.Prepare(rate,4) || !PrepareSpatialListenerV1({},listener)) return 1;
    WasapiPlaybackV1 result;
    std::atomic<bool> done{false};
    std::thread owner([&]{
        result=StreamWasapiV1(mixer,control);
        done.store(true,std::memory_order_release);
    });
    using namespace std::chrono_literals;
    const auto readyDeadline=std::chrono::steady_clock::now()+3s;
    while (!control.StreamRunning() && !done.load(std::memory_order_acquire) &&
           std::chrono::steady_clock::now()<readyDeadline) std::this_thread::sleep_for(5ms);
    bool accepted=control.StreamRunning();
    constexpr std::uint32_t updates=12;
    if (accepted) {
        for (std::uint32_t i=0;i<=updates;++i) {
            // Left-to-right arc, with an increasing distance on its second half.
            const double a=std::numbers::pi_v<double>*(double(i)/updates-.5);
            const double distance=1.0+3.0*std::max(0.0,double(i)/updates-.5);
            emitter.position={float(distance*std::sin(a)),0,float(-distance*std::cos(a))};
            SpatialEvaluationV1 value{};
            if (acoustic) {
                AcousticEvaluationV1 path;
                accepted=EvaluateAcousticEmitterV1(listener,emitter,
                    std::span<const AcousticOccluderV1>(&wall,1),path)&&accepted;
                value=path.spatial;
                if(path.occluders) ++blocked; else ++clear;
            } else accepted=EvaluateSpatialEmitterV1(listener,emitter,value) && accepted;
            accepted=(i==0 ? control.TryStart(0,token,value.voice) :
                      control.TrySetParams(0,value.voice)) && accepted;
            std::this_thread::sleep_for(65ms);
        }
        accepted=control.TryStop(0) && accepted;
        std::this_thread::sleep_for(90ms);
    }
    control.RequestStop();
    owner.join();
    std::cout << (acoustic ? "occlusion stage=" : "spatial stage=") << WasapiStageNameV1(result.stage)
              << " frames=" << result.submittedFrames << " commands="
              << result.commandsApplied << '/' << result.commandsRejected
              << " stopped=" << result.stoppedByRequest << " drained=" << result.drained << '\n';
    if (result.endpointUnavailable) return 77;
    if (acoustic) std::cout << "blocked=" << blocked << " clear=" << clear << '\n';
    if (!accepted || !result || !result.stoppedByRequest || (acoustic && (!blocked || !clear)) ||
        result.commandsApplied!=updates+2 || result.commandsRejected!=0 ||
        result.submittedFrames<rate/2 || result.mixedFrames!=result.submittedFrames ||
        control.StreamRunning() || mixer.ActiveVoiceCount()!=0) return 1;
    std::cout << (acoustic ? "PASS: direct-path occlusion, smoothed controls, real shared output\n" :
                            "PASS: moving mono emitter, positional voice controls, real shared output\n");
    return 0;
}

// Opt-in: geometry-derived wet-only streaming delay rendered into a bounded
// diagnostic PCM clip, then played through the actual shared endpoint.
// This is not yet a live per-voice reflection path or acoustic capture.
int ReflectionDevice() {
    constexpr std::uint32_t rate=48000;
    constexpr std::size_t frames=rate*3/4,pulse=rate/100;
    PreparedSpatialListenerV1 listener;
    SpatialEmitterV1 emitter;
    emitter.position={2,0,0};emitter.nearDistance=50;emitter.farDistance=100;
    const std::array<AcousticReflectorV1,2> walls{{
        {{-8,-2,-12},{8,2,-12},.8f,.8f},
        {{-8,-2,20},{8,2,20},.6f,.5f}}};
    ReflectionEvaluationV1 paths;
    if(!PrepareSpatialListenerV1({},listener)||
       !EvaluateFirstReflectionsV1(listener,emitter,walls,{},paths)||paths.count!=2) return 1;
    std::array<ReflectionTapV1,2> taps{paths.paths[0].tap,paths.paths[1].tap};
    std::vector<float> input(frames),output(2*frames),history(ReflectionDelayV1::RequiredHistoryFrames(rate));
    for(std::size_t i=0;i<pulse;++i) {
        const double env=std::sin(std::numbers::pi_v<double>*double(i)/double(pulse-1));
        input[rate/20+i]=static_cast<float>(.06*env*env*std::sin(2*std::numbers::pi_v<double>*880*double(i)/rate));
    }
    ReflectionDelayV1 delay;
    if(!delay.Prepare(rate,history)||!delay.SetTaps(taps)) return 1;
    for(std::size_t offset=0;offset<frames;) {
        const auto count=std::min(kMaxBlockFramesV1,frames-offset);
        if(!delay.Render(std::span<const float>(input).subspan(offset,count),
                         std::span<float>(output).subspan(2*offset,2*count))) return 1;
        offset+=count;
    }
    double wetEnergy=0;
    for(float sample:output) wetEnergy+=double(sample)*sample;
    if(!(wetEnergy>0)) return 1;
    for(std::size_t i=0;i<frames;++i) {
        output[2*i]+=input[i]*.5f;output[2*i+1]+=input[i]*.5f;
    }
    MixerV1 mixer;VoiceHandleV1 voice;
    if(!mixer.Prepare(rate,1)||!mixer.Start({output,rate,PcmChannelsV1::Stereo},{},voice)) return 1;
    const auto result=PlayWasapiV1(mixer,frames);
    std::cout << "reflection stage=" << WasapiStageNameV1(result.stage)
              << " frames=" << result.submittedFrames << " paths=" << paths.count
              << " delays_ms=" << taps[0].delaySeconds*1000 << '/' << taps[1].delaySeconds*1000
              << " wet_energy=" << wetEnergy << " drained=" << result.drained << '\n';
    if(result.endpointUnavailable) return 77;
    if(!result||!result.drained||result.mixedFrames!=frames||result.submittedFrames!=frames||mixer.IsActive(voice))
        return 1;
    std::cout << "PASS: geometry-derived reflection PCM accepted and drained by real shared output\n";
    return 0;
}

// Opt-in: geometry-derived taps travel through the ordinary SPSC voice
// queue and are mixed live, including an explicit release and tail drain.
int LiveReflectionDevice() {
    constexpr std::uint32_t rate=48000;
    std::array<float,rate/5> clip{};
    constexpr std::size_t pulse=rate/100;
    for(std::size_t i=0;i<pulse;++i) {
        const double env=std::sin(std::numbers::pi_v<double>*double(i)/double(pulse-1));
        clip[i]=static_cast<float>(.06*env*env*std::sin(2*std::numbers::pi_v<double>*880*double(i)/rate));
    }
    MixerV1 mixer;AudioControlV1 controls;ValidatedPcmClipV1 token;
    PreparedSpatialListenerV1 listener;
    if(!mixer.Prepare(rate,2)||!ValidatePcmClipV1({clip,rate,PcmChannelsV1::Mono},token)||
       !PrepareSpatialListenerV1({},listener)) return 1;
    std::vector<float> history(mixer.RequiredReflectionStorageFloats());
    if(!mixer.PrepareReflections(history)) return 1;
    SpatialEmitterV1 emitter;emitter.position={2,0,0};emitter.nearDistance=50;emitter.farDistance=100;
    emitter.loop=true;emitter.transitionMilliseconds=30;
    std::array<AcousticReflectorV1,2> walls{{
        {{-8,-2,-12},{8,2,-12},.8f,.8f},
        {{-8,-2,20},{8,2,20},.6f,.5f}}};
    WasapiPlaybackV1 result;
    std::atomic<bool> done{false};
    std::thread owner([&]{result=StreamWasapiV1(mixer,controls);done.store(true,std::memory_order_release);});
    using namespace std::chrono_literals;
    const auto deadline=std::chrono::steady_clock::now()+3s;
    while(!controls.StreamRunning()&&!done.load(std::memory_order_acquire)&&
          std::chrono::steady_clock::now()<deadline) std::this_thread::sleep_for(5ms);
    bool accepted=controls.StreamRunning();
    constexpr unsigned updates=6;
    if(accepted) {
        for(unsigned i=0;i<updates;++i) {
            walls[0].minimum.z=walls[0].maximum.z=-12.0f-float(i);
            SpatialEvaluationV1 direct;ReflectionEvaluationV1 paths;
            if(!EvaluateSpatialEmitterV1(listener,emitter,direct)||
               !EvaluateFirstReflectionsV1(listener,emitter,walls,{},paths)||paths.count!=2) {accepted=false;break;}
            direct.voice.reflectionCount=static_cast<std::uint32_t>(paths.count);
            for(std::size_t j=0;j<paths.count;++j) direct.voice.reflections[j]=paths.paths[j].tap;
            accepted=(i==0 ? controls.TryStart(0,token,direct.voice) : controls.TrySetParams(0,direct.voice))&&accepted;
            std::this_thread::sleep_for(100ms);
        }
        accepted=controls.TryRelease(0)&&accepted;
        // Longer than the max allowed tap delay plus decay guard.
        std::this_thread::sleep_for(320ms);
    }
    controls.RequestStop();owner.join();
    std::cout << "live reflection stage=" << WasapiStageNameV1(result.stage)
              << " frames=" << result.submittedFrames << " commands=" << result.commandsApplied
              << '/' << result.commandsRejected << " drained=" << result.drained << '\n';
    if(result.endpointUnavailable) return 77;
    if(!accepted||!result||!result.drained||!result.stoppedByRequest||
       result.commandsApplied!=updates+1||result.commandsRejected!=0||
       result.mixedFrames!=result.submittedFrames||result.submittedFrames<rate/2||mixer.ActiveVoiceCount()!=0)
        return 1;
    std::cout << "PASS: live queued reflection updates and release on real shared output\n";
    return 0;
}
int LiveRoomReverbDevice() {
    constexpr std::uint32_t rate=48000;
    std::array<float,rate/10> clip{};
    // Quiet, short nonmusical diagnostic pulse; room tail is generated live.
    for(std::size_t i=0;i<rate/100;++i) clip[i]=.035f*std::exp(-float(i)/80.f)*(i%2?1.f:-1.f);
    MixerV1 mixer;VoiceHandleV1 voice;VoiceParamsV1 params;params.reverbSend=1;
    if(!mixer.Prepare(rate,1)) return 1;
    std::vector<float> storage(mixer.RequiredRoomReverbStorageFloats());
    if(!mixer.PrepareRoomReverb(storage)||!mixer.SetRoomReverb({.7f,.3f,.5f,0})||
       !mixer.Start({clip,rate,PcmChannelsV1::Mono},params,voice)) return 1;
    constexpr std::size_t frames=rate;
    const auto result=PlayWasapiV1(mixer,frames);
    std::cout << "room reverb stage=" << WasapiStageNameV1(result.stage)
              << " frames=" << result.submittedFrames << " storage_floats=" << storage.size()
              << " tail_active=" << mixer.RoomReverbTailActive() << " drained=" << result.drained << '\n';
    if(result.endpointUnavailable) return 77;
    if(!result||!result.drained||result.mixedFrames!=frames||result.submittedFrames!=frames||
       mixer.IsActive(voice)||mixer.RoomReverbTailActive()) return 1;
    std::cout << "PASS: live algorithmic room reverb rendered and drained on shared endpoint\n";
    return 0;
}
// Actual low-level, short diagnostic tone. No changes to system volume/mute.
// Two fresh queue lifetimes on the same prepared/reprepared mixer; not a
// physical endpoint disconnection or a captured acoustic measurement.
int OutputControlsDevice(bool recovering=false) {
    constexpr std::uint32_t rate=48000;
    std::array<float,rate/10> clip{};
    for(std::size_t i=0;i<clip.size();++i)
        clip[i]=static_cast<float>(.02*std::sin(2.0*std::numbers::pi_v<double>*440.0*double(i)/rate));
    ValidatedPcmClipV1 token;
    MixerV1 mixer;
    if(!ValidatePcmClipV1({clip,rate,PcmChannelsV1::Mono},token)) return 1;
    using namespace std::chrono_literals;
    for(unsigned sessionIndex=0;sessionIndex<2;++sessionIndex) {
        AudioControlV1 controls;
        if(!mixer.Prepare(rate,2)||!controls.TryStart(0,token,{1,0,true})||
           !controls.TrySetOutputMuted(true)) return 1;
        WasapiPlaybackV1 result;
        WasapiRecoveryResultV1 recovery;
        std::atomic<bool> done{false};
        std::thread owner([&]{
            if (recovering) {
                recovery=StreamWasapiRecoveringV1(mixer,controls,{2,25});
                result=recovery.terminal;
            } else result=StreamWasapiV1(mixer,controls);
            done.store(true,std::memory_order_release);
        });
        const auto readyDeadline=std::chrono::steady_clock::now()+3s;
        while(!controls.StreamRunning()&&!done.load(std::memory_order_acquire)&&
              std::chrono::steady_clock::now()<readyDeadline) std::this_thread::sleep_for(5ms);
        bool accepted=controls.StreamRunning();
        if(accepted) {
            accepted=controls.TrySetOutputGain({.5f,15})&&controls.TrySetOutputMuted(false,30);
            std::this_thread::sleep_for(250ms);
            accepted=controls.TrySetOutputMuted(true)&&accepted;
            std::this_thread::sleep_for(100ms);
        }
        controls.RequestStop();
        owner.join();
        std::cout<<"output controls session="<<sessionIndex+1<<" stage="<<WasapiStageNameV1(result.stage)
                 <<" frames="<<result.submittedFrames<<" mixed="<<result.mixedFrames
                 <<" commands="<<result.commandsApplied<<'/'<<result.commandsRejected
                 <<" drained="<<result.drained<<" finished="<<(controls.SessionState()==AudioSessionStateV1::Finished)
                 <<" buffer="<<result.endpointBufferFrames
                 <<" reported_latency_100ns="<<result.streamLatency100ns
                 <<" latency_reported="<<result.streamLatencyReported
                 <<" max_owner_block_ns="<<result.maxOwnerBlockNanoseconds
                 <<" blocks="<<result.renderedBlocks<<" over_budget="<<result.ownerBlocksOverBudget
                 <<" empty_padding_observations="<<result.emptyPaddingWhileStreaming
                 <<" recovery_attempts="<<recovery.attempts<<'\n';
        if(recovering && (recovery.attempts!=1||recovery.failures!=0||
           recovery.mixedFrames!=result.mixedFrames||recovery.commandsApplied!=result.commandsApplied))
            return 1;
        if(result.endpointUnavailable) return 77;
        if(!accepted||!result||!result.stoppedByRequest||result.cancelledBeforeStart||
           result.commandsApplied!=5||result.commandsRejected!=0||
           result.submittedFrames<rate/5||result.submittedFrames!=result.mixedFrames||
           result.renderedBlocks==0||result.ownerBlocksOverBudget>result.renderedBlocks||
           controls.SessionState()!=AudioSessionStateV1::Finished||
           !mixer.OutputMuted()||mixer.ActiveVoiceCount()!=0||controls.TrySetOutputMuted(false)) return 1;
    }
    std::cout<<"PASS: two explicit shared endpoint sessions with master gain/mute and fresh controls\n";
    return 0;
}
// Explicit native test: muted PCM, real shared endpoint creation/teardown,
// either one injected HRESULT (automatable) or a human's physical device
// disconnect/reconnect. Never disables or resets a system device.
int ReopenDevice(bool injected) {
    constexpr std::uint32_t rate=48000;
    const std::array<float,8> clip{.125f,.25f,.375f,.5f,.375f,.25f,.125f,0};
    ValidatedPcmClipV1 token;
    MixerV1 mixer;AudioControlV1 controls;
    if(!mixer.Prepare(rate,2)||!ValidatePcmClipV1({clip,rate,PcmChannelsV1::Mono},token)||
       !controls.TryStart(0,token,{1,0,true})||!controls.TrySetOutputMuted(true))return 1;
    WasapiRecoveryResultV1 report;
    std::atomic<bool> done{false};
    std::thread owner([&]{
        report=injected?detail::RunWasapiInjectedReopenForTestV1(mixer,controls,{1,200}):
                        StreamWasapiRecoveringV1(mixer,controls,{8,1000});
        done.store(true,std::memory_order_release);
    });
    using namespace std::chrono_literals;
    bool initialRunning=false,recovering=false,resumed=false,accepted=false;
    const auto deadline=std::chrono::steady_clock::now()+(injected?4s:30s);
    while(!done.load(std::memory_order_acquire)&&std::chrono::steady_clock::now()<deadline){
        const auto state=controls.SessionState();
        if(state==AudioSessionStateV1::Running&&!initialRunning&&!recovering){
            initialRunning=true;
            if(!injected)std::cout<<"Ready: disconnect then reconnect the active USB audio endpoint within eight seconds. No audio is played.\n"<<std::flush;
        }
        if(state==AudioSessionStateV1::Recovering&&!recovering&&(injected||initialRunning)){
            recovering=true;accepted=controls.TrySetOutputGain({.5f,10});
            std::cout<<"Recovering: gain update queued\n"<<std::flush;
        }
        if(recovering&&state==AudioSessionStateV1::Running){
            resumed=true;std::this_thread::sleep_for(150ms);break;
        }
        std::this_thread::sleep_for(5ms);
    }
    controls.RequestStop();owner.join();
    std::cout<<"reopen mode="<<(injected?"injected":"physical")
             <<" attempts="<<report.attempts<<" failures="<<report.failures
             <<" failure_stage="<<WasapiStageNameV1(report.lastFailure.stage)
             <<" failure_hresult=0x"<<std::hex<<static_cast<std::uint32_t>(report.lastFailure.result)<<std::dec
             <<" fault_injected="<<report.lastFailure.injectedFailure
             <<" uncertain_frames="<<report.mixedFramesInFailedAttempts
             <<" mixed="<<report.mixedFrames<<" submitted="<<report.submittedFrames
             <<" commands="<<report.commandsApplied<<'/'<<report.commandsRejected
             <<" terminal_stage="<<WasapiStageNameV1(report.terminal.stage)
             <<" drained="<<report.terminal.drained<<'\n';
    if(!initialRunning&&!recovering&&report.terminal.endpointUnavailable){
        std::cout<<"SKIP: no default render endpoint\n";return 77;
    }
    if(!injected&&initialRunning&&!report.failures&&report.terminal){
        std::cout<<"SKIP: no physical endpoint invalidation observed\n";return 77;
    }
    if(!recovering||!resumed||!accepted||!report.terminal||!report.terminal.stoppedByRequest||
       report.attempts<2||report.failures==0||report.mixedFramesInFailedAttempts==0||
       report.commandsApplied!=3||report.commandsRejected!=0||!mixer.OutputMuted()||
       mixer.ActiveVoiceCount()!=0||controls.SessionState()!=AudioSessionStateV1::Finished)return 1;
    if(injected&&(report.attempts!=2||report.failures!=1||!report.lastFailure.injectedFailure||
       report.terminal.injectedFailure||report.lastFailure.stage!=WasapiStageV1::Padding||
       report.lastFailure.result!=static_cast<std::int32_t>(AUDCLNT_E_DEVICE_INVALIDATED)))return 1;
    if(!injected&&report.lastFailure.injectedFailure)return 1;
    std::cout<<"PASS: real endpoint reopened after "<<(injected?"injected invalidation (not physical loss)":"observed physical invalidation")<<'\n';
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--native-reopen-injected") return ReopenDevice(true);
    if (argc == 2 && std::string_view(argv[1]) == "--physical-reopen") return ReopenDevice(false);
    if (argc == 2 && std::string_view(argv[1]) == "--output-controls") return OutputControlsDevice();
    if (argc == 2 && std::string_view(argv[1]) == "--recovering") return OutputControlsDevice(true);
    if (argc == 2 && std::string_view(argv[1]) == "--device") return Device(48000);
    if (argc == 2 && std::string_view(argv[1]) == "--device-44100") return Device(44100);
    if (argc == 2 && std::string_view(argv[1]) == "--continuous") return Continuous();
    if (argc == 2 && std::string_view(argv[1]) == "--spatial") return SpatialDevice();
    if (argc == 2 && std::string_view(argv[1]) == "--occlusion") return SpatialDevice(true);
    if (argc == 2 && std::string_view(argv[1]) == "--reflection") return ReflectionDevice();
    if (argc == 2 && std::string_view(argv[1]) == "--live-reflection") return LiveReflectionDevice();
    if (argc == 2 && std::string_view(argv[1]) == "--room-reverb") return LiveRoomReverbDevice();
    if (argc != 1) { std::cerr << "usage: black_echo_wasapi_tests [--device|--device-44100|--continuous|--spatial|--occlusion|--reflection|--live-reflection|--room-reverb|--output-controls|--recovering|--native-reopen-injected|--physical-reopen]\n"; return 2; }
    Contracts();
    return failures ? 1 : 0;
}
