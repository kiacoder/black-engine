#include "black_echo_wasapi.h"
#include "black_echo_wasapi_recovery.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <thread>
#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <mmreg.h>

namespace black::echo {
namespace {
using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;

struct ComApartment {
    HRESULT status = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~ComApartment() { if (SUCCEEDED(status)) CoUninitialize(); }
};

struct EventHandle {
    HANDLE value = nullptr;
    ~EventHandle() { if (value) CloseHandle(value); }
};

struct ActiveStream {
    IAudioClient* client;
    bool started = false;
    ~ActiveStream() { if (started) (void)client->Stop(); }
};
} // namespace

const char* WasapiStageNameV1(WasapiStageV1 stage) noexcept {
    switch (stage) {
        case WasapiStageV1::Complete: return "complete";
        case WasapiStageV1::InvalidRequest: return "invalid request";
        case WasapiStageV1::ComInitialization: return "COM initialization";
        case WasapiStageV1::DeviceEnumerator: return "device enumerator";
        case WasapiStageV1::Endpoint: return "default render endpoint";
        case WasapiStageV1::ActivateClient: return "activate audio client";
        case WasapiStageV1::EventCreation: return "create event";
        case WasapiStageV1::InitializeStream: return "initialize shared stream";
        case WasapiStageV1::ConfigureEvent: return "configure event";
        case WasapiStageV1::BufferSize: return "buffer size";
        case WasapiStageV1::RenderService: return "render service";
        case WasapiStageV1::Padding: return "get padding";
        case WasapiStageV1::AcquireBuffer: return "acquire buffer";
        case WasapiStageV1::Mix: return "mix PCM";
        case WasapiStageV1::ReleaseBuffer: return "release buffer";
        case WasapiStageV1::Start: return "start stream";
        case WasapiStageV1::Wait: return "wait for audio event";
        case WasapiStageV1::Deadline: return "playback deadline";
        case WasapiStageV1::Stop: return "stop stream";
        case WasapiStageV1::Reset: return "reset unstarted stream";
    }
    return "unknown";
}

namespace {
WasapiPlaybackV1 RunWasapiAttemptV1(MixerV1& mixer, std::uint64_t frameCount,
                                    AudioControlV1* control,bool injectAfterStart=false) noexcept {
    const bool continuous = control != nullptr;
    WasapiPlaybackV1 result;
    result.sampleRate = mixer.SampleRate();
    const auto fail = [&](WasapiStageV1 stage, HRESULT hr) noexcept {
        result.stage = stage;
        result.result = static_cast<std::int32_t>(hr);
        return result;
    };
    if (mixer.Capacity() == 0 || result.sampleRate < kMinSampleRateV1 ||
        result.sampleRate > kMaxSampleRateV1 || (!continuous && (frameCount == 0 ||
        frameCount > std::uint64_t(result.sampleRate) * kMaxWasapiPlaybackSecondsV1)))
        return fail(WasapiStageV1::InvalidRequest, E_INVALIDARG);
    const auto cancelledWithoutStarting = [&]() noexcept {
        result.stage=WasapiStageV1::Complete;
        result.stoppedByRequest=true;
        result.cancelledBeforeStart=true;
        result.drained=true; // no queued packet, or reset already confirmed empty
        return result;
    };
    if (continuous && control->StopRequested()) return cancelledWithoutStarting();

    // Event outlives the initialized client; COM outlives every interface.
    ComApartment apartment;
    if (FAILED(apartment.status)) return fail(WasapiStageV1::ComInitialization, apartment.status);
    EventHandle event;
    ComPtr<IMMDeviceEnumerator> enumerator;
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(enumerator.GetAddressOf()));
    if (FAILED(hr)) return fail(WasapiStageV1::DeviceEnumerator, hr);
    ComPtr<IMMDevice> endpoint;
    hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, endpoint.GetAddressOf());
    if (FAILED(hr)) {
        result.endpointUnavailable = hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        return fail(WasapiStageV1::Endpoint, hr);
    }
    if (continuous && control->StopRequested()) return cancelledWithoutStarting();
    ComPtr<IAudioClient> client;
    hr = endpoint->Activate(__uuidof(IAudioClient), CLSCTX_INPROC_SERVER, nullptr,
                            reinterpret_cast<void**>(client.GetAddressOf()));
    if (FAILED(hr)) return fail(WasapiStageV1::ActivateClient, hr);
    event.value = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!event.value) return fail(WasapiStageV1::EventCreation, HRESULT_FROM_WIN32(GetLastError()));

    WAVEFORMATEX* mixFormat = nullptr;
    if (SUCCEEDED(client->GetMixFormat(&mixFormat)) && mixFormat) {
        result.endpointMixRate = mixFormat->nSamplesPerSec;
        result.endpointMixChannels = mixFormat->nChannels;
    }
    CoTaskMemFree(mixFormat);
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels = 2;
    format.nSamplesPerSec = result.sampleRate;
    format.wBitsPerSample = 32;
    format.nBlockAlign = 8;
    format.nAvgBytesPerSec = result.sampleRate * format.nBlockAlign;
    constexpr DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK |
        AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY |
        AUDCLNT_STREAMFLAGS_NOPERSIST;
    if (continuous && control->StopRequested()) return cancelledWithoutStarting();
    hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 0, 0, &format, nullptr);
    if (FAILED(hr)) return fail(WasapiStageV1::InitializeStream, hr);
    hr = client->SetEventHandle(event.value);
    if (FAILED(hr)) return fail(WasapiStageV1::ConfigureEvent, hr);
    UINT32 bufferFrames = 0;
    hr = client->GetBufferSize(&bufferFrames);
    if (FAILED(hr)) return fail(WasapiStageV1::BufferSize, hr);
    if (bufferFrames == 0 || bufferFrames > result.sampleRate)
        return fail(WasapiStageV1::BufferSize, E_UNEXPECTED);
    result.endpointBufferFrames = bufferFrames;
    REFERENCE_TIME latency = 0;
    const HRESULT latencyHr = client->GetStreamLatency(&latency);
    result.streamLatencyResult = static_cast<std::int32_t>(latencyHr);
    if (SUCCEEDED(latencyHr) && latency >= 0) {
        result.streamLatencyReported = true;
        result.streamLatency100ns = static_cast<std::uint64_t>(latency);
    }
    ComPtr<IAudioRenderClient> renderer;
    hr = client->GetService(IID_PPV_ARGS(renderer.GetAddressOf()));
    if (FAILED(hr)) return fail(WasapiStageV1::RenderService, hr);

    // Bounded scratch storage, independent of endpoint buffer size. Keep each
    // GetBuffer/ReleaseBuffer pair on this same owner thread.
    std::array<float, kMaxBlockFramesV1 * 2> scratch{};
    const auto submit = [&](UINT32 frames) noexcept -> bool {
        BYTE* destination = nullptr;
        HRESULT status = renderer->GetBuffer(frames, &destination);
        if (FAILED(status)) { (void)fail(WasapiStageV1::AcquireBuffer, status); return false; }
        if (!destination) {
            (void)renderer->ReleaseBuffer(0, 0);
            (void)fail(WasapiStageV1::AcquireBuffer, E_UNEXPECTED);
            return false;
        }
        UINT32 offset = 0;
        while (offset < frames) {
            const auto part = std::min<std::size_t>(frames - offset, kMaxBlockFramesV1);
            const auto samples = std::span<float>(scratch.data(), part * 2);
            const auto blockStart = Clock::now();
            if (continuous) {
                const auto receipt = control->ApplyPending(mixer);
                result.commandsApplied += receipt.applied;
                result.commandsRejected += receipt.rejected;
            }
            if (!mixer.Render(samples)) {
                (void)renderer->ReleaseBuffer(0, 0);
                (void)fail(WasapiStageV1::Mix, E_FAIL);
                return false;
            }
            const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
                Clock::now()-blockStart).count();
            const auto ns = static_cast<std::uint64_t>(std::max<std::int64_t>(0,elapsed));
            ++result.renderedBlocks;
            result.maxOwnerBlockNanoseconds = std::max(result.maxOwnerBlockNanoseconds,ns);
            if (ns > (std::uint64_t(part)*1'000'000'000ull)/result.sampleRate)
                ++result.ownerBlocksOverBudget;
            result.mixedFrames += part;
            std::memcpy(destination + std::size_t(offset) * format.nBlockAlign,
                        samples.data(), samples.size_bytes());
            offset += static_cast<UINT32>(part);
        }
        status = renderer->ReleaseBuffer(frames, 0);
        if (FAILED(status)) { (void)fail(WasapiStageV1::ReleaseBuffer, status); return false; }
        result.submittedFrames += frames;
        ++result.packets;
        return true;
    };
    const auto nextFrames = [&](UINT32 available) noexcept {
        if (continuous) return control->StopRequested() ? UINT32{0} : available;
        return static_cast<UINT32>(std::min<std::uint64_t>(
            available, frameCount - result.submittedFrames));
    };
    const UINT32 initial = nextFrames(bufferFrames);
    if (continuous && initial == 0) return cancelledWithoutStarting();
    if (!submit(initial)) return result;

    // Cancellation may arrive while initializing or rendering the first packet.
    // If already observed here, discard the unstarted queue rather than play it.
    if (continuous && control->StopRequested()) {
        hr=client->Reset();
        if (FAILED(hr)) return fail(WasapiStageV1::Reset,hr);
        UINT32 padding=0;
        hr=client->GetCurrentPadding(&padding);
        if (FAILED(hr)) return fail(WasapiStageV1::Padding,hr);
        if (padding!=0) return fail(WasapiStageV1::Reset,E_UNEXPECTED);
        result.discardedFrames=result.submittedFrames;
        return cancelledWithoutStarting();
    }

    ActiveStream stream{client.Get()};
    hr = client->Start();
    if (FAILED(hr)) return fail(WasapiStageV1::Start, hr);
    stream.started = true;
    if (continuous) control->SetStreamRunningFromOwner(true);
    // Regression-only path: simulate an invalidated refill after the initial
    // real submission/start. ActiveStream and COM destructors still execute
    // normally before any retry. Production attempts always pass false.
    if (injectAfterStart) {
        result.injectedFailure=true;
        return fail(WasapiStageV1::Padding,AUDCLNT_E_DEVICE_INVALIDATED);
    }
    const auto durationMs = (frameCount * 1000 + result.sampleRate - 1) / result.sampleRate;
    auto deadline = Clock::now() + std::chrono::milliseconds(durationMs + 5000);
    bool draining = false;
    for (;;) {
        const auto now = Clock::now();
        if (continuous && control->StopRequested() && !draining) {
            draining = true;
            result.stoppedByRequest = true;
            deadline = now + std::chrono::seconds(5);
        }
        if (now >= deadline)
            return fail(WasapiStageV1::Deadline, HRESULT_FROM_WIN32(ERROR_TIMEOUT));
        UINT32 padding = 0;
        hr = client->GetCurrentPadding(&padding);
        if (FAILED(hr)) return fail(WasapiStageV1::Padding, hr);
        if (padding > bufferFrames) return fail(WasapiStageV1::Padding, E_UNEXPECTED);
        if ((continuous ? draining : result.submittedFrames == frameCount) && padding == 0) {
            result.drained = true;
            break;
        }
        const UINT32 frames = nextFrames(bufferFrames - padding);
        if (frames != 0) {
            if (padding == 0) ++result.emptyPaddingWhileStreaming;
            if (!submit(frames)) return result;
            if (continuous && !draining) deadline = Clock::now() + std::chrono::seconds(5);
        }
        const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now());
        if (remaining.count() <= 0)
            return fail(WasapiStageV1::Deadline, HRESULT_FROM_WIN32(ERROR_TIMEOUT));
        const auto waitMs = static_cast<DWORD>(std::min<std::int64_t>(
            remaining.count(), continuous ? 50 : 1000));
        const DWORD wait = WaitForSingleObject(event.value, waitMs);
        if (wait == WAIT_OBJECT_0) { ++result.events; continue; }
        if (wait == WAIT_TIMEOUT) {
            // Poll the padding once more; a drain may finish without another
            // signal. The absolute deadline still bounds every iteration.
            continue;
        }
        return fail(WasapiStageV1::Wait, wait == WAIT_FAILED ?
                    HRESULT_FROM_WIN32(GetLastError()) : E_UNEXPECTED);
    }
    hr = client->Stop();
    if (FAILED(hr)) return fail(WasapiStageV1::Stop, hr);
    stream.started = false;
    result.stage = WasapiStageV1::Complete;
    result.result = 0;
    return result;
}
} // namespace

bool IsRetryableWasapiFailureV1(const WasapiPlaybackV1& result) noexcept {
    if (result.stage == WasapiStageV1::Endpoint &&
        result.result == static_cast<std::int32_t>(HRESULT_FROM_WIN32(ERROR_NOT_FOUND))) return true;
    // Only device/service failures on endpoint operations can be retried.
    // Invalid requests, DSP errors, timeouts and general driver errors stop.
    switch (result.stage) {
        case WasapiStageV1::DeviceEnumerator:
        case WasapiStageV1::Endpoint:
        case WasapiStageV1::ActivateClient:
        case WasapiStageV1::InitializeStream:
        case WasapiStageV1::ConfigureEvent:
        case WasapiStageV1::BufferSize:
        case WasapiStageV1::RenderService:
        case WasapiStageV1::Padding:
        case WasapiStageV1::AcquireBuffer:
        case WasapiStageV1::ReleaseBuffer:
        case WasapiStageV1::Start:
            return result.result == static_cast<std::int32_t>(AUDCLNT_E_DEVICE_INVALIDATED) ||
                   result.result == static_cast<std::int32_t>(AUDCLNT_E_RESOURCES_INVALIDATED) ||
                   result.result == static_cast<std::int32_t>(AUDCLNT_E_SERVICE_NOT_RUNNING);
        default: return false;
    }
}

namespace {
bool WaitForRecoveryV1(AudioControlV1& control, std::uint32_t milliseconds) noexcept {
    const auto deadline = Clock::now() + std::chrono::milliseconds(milliseconds);
    while (!control.StopRequested()) {
        const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(deadline-Clock::now());
        if (remaining.count() <= 0) return true;
        std::this_thread::sleep_for(std::min(remaining,std::chrono::milliseconds(10)));
    }
    return false;
}
} // namespace

WasapiPlaybackV1 PlayWasapiV1(MixerV1& mixer, std::uint64_t frameCount) noexcept {
    return RunWasapiAttemptV1(mixer, frameCount, nullptr);
}

WasapiRecoveryResultV1 StreamWasapiRecoveringV1(MixerV1& mixer, AudioControlV1& control,
                                                WasapiRecoveryOptionsV1 options) noexcept {
    return detail::RunWasapiRecoveryV1(mixer,control,options,
        [](MixerV1& m,AudioControlV1& c) noexcept {return RunWasapiAttemptV1(m,0,&c);},
        IsRetryableWasapiFailureV1,WaitForRecoveryV1);
}

WasapiRecoveryResultV1 detail::RunWasapiInjectedReopenForTestV1(
    MixerV1& mixer,AudioControlV1& control,WasapiRecoveryOptionsV1 options) noexcept {
    bool first=true;
    return RunWasapiRecoveryV1(mixer,control,options,
        [&first](MixerV1& m,AudioControlV1& c) noexcept {
            const bool inject=first;first=false;
            return RunWasapiAttemptV1(m,0,&c,inject);
        },IsRetryableWasapiFailureV1,WaitForRecoveryV1);
}

WasapiPlaybackV1 StreamWasapiV1(MixerV1& mixer, AudioControlV1& control) noexcept {
    return StreamWasapiRecoveringV1(mixer,control,{0,0}).terminal;
}
} // namespace black::echo
