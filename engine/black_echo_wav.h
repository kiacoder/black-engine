#pragma once

// Black Echo BAP-I001: bounded native RIFF/WAVE PCM import (M1 narrow scope).
//
// Decodes canonical RIFF/WAVE integer PCM into the existing Black Echo audio
// representation (normalized interleaved float PCM for `MixerV1`).
//
// Supported: mono/stereo, 8/16/24/32-bit integer PCM (format tag 1), sample
// rates 8000..192000 Hz (same bounds as `kMin/MaxSampleRateV1`), bounded file
// sizes, checked chunk sizes, odd-byte chunk padding, unknown-chunk skipping.
//
// Explicitly rejected (separate follow-ups, not silent coercion):
//   RF64 / ds64 large-file container, W64, RIFX big-endian, WAVE_FORMAT_IEEE
//   float (tag 3), A-law/Mu-law, ADPCM, WAVE_FORMAT_EXTENSIBLE (tag 0xFFFE),
//   >2 channels, other bit depths, streaming, resampling.
//
// Ownership / threading contract (reuses existing architecture):
//   * `InspectWavV1` / `DecodeWavIntoV1` never allocate, never touch the
//     audio device, never run inside `MixerV1::Render`. Call them on a game,
//     worker or import thread with caller-owned storage.
//   * The caller owns both the source file bytes and the destination float
//     buffer. Decoded PCM must remain alive and immutable while any voice
//     uses it, exactly like any other `PcmClipViewV1` storage.
//   * The decoder does not run in Render; validate once with
//     `ValidatePcmClipV1` (or `WavInfoToClipV1` + `ValidatePcmClipV1`) on the
//     control side before `Start` / `StartValidated`.
//
// Portable CPU only: manual little-endian loads, no audio hardware or GPU.
// Memory inspection/decode use no OS calls; the optional file helper uses
// standard filesystem/stream operations on the worker side.

#include <cstddef>
#include <cstdint>
#include <span>
#include <filesystem>
#include <vector>

#include "black_echo.h"

namespace black::echo {

// Bounded resource usage: the memory decoder never allocates or reads past
// these caps. Files larger than the cap fail closed with `TooLarge` before
// any per-chunk work, so a hostile 4 GiB RIFF size field cannot trigger a
// large allocation or a long scan.
//
// 128 MiB data cap covers the full `kMaxClipFramesV1` (16,777,216 frames)
// for every supported depth at stereo:
//   16,777,216 frames * 2 ch * 4 bytes (32-bit) = 134,217,728 bytes.
// The file cap adds 4 MiB of slack for headers / padding / skipped chunks.
inline constexpr std::size_t kWavMaxDataBytesV1 = 134'217'728;
inline constexpr std::size_t kWavMaxFileBytesV1 = 134'217'728 + 4'194'304;
inline constexpr std::uint32_t kWavMinFmtBytesV1 = 16;
inline constexpr std::size_t kWavMaxChunksV1 = 65'536;

enum class WavDecodeErrorV1 : std::uint8_t {
    None = 0,
    EmptyInput,
    TooLarge,
    NotRiff,
    NotWave,
    Truncated,
    BadChunk,
    MissingFmt,
    BadFmt,
    UnsupportedFormat,
    UnsupportedChannels,
    UnsupportedBits,
    UnsupportedRate,
    BadAlignment,
    MissingData,
    EmptyData,
    MisalignedData,
    TooManyFrames,
    TooManyChunks,
    OutputTooSmall,
    OverlappingOutput,
    IoError,
    AllocationFailed,
};

// Caller may lower these bounds; raising them never raises the hard cap.
struct WavDecodeLimitsV1 {
    std::size_t maxFileBytes = kWavMaxFileBytesV1;
    std::size_t maxFrames = kMaxClipFramesV1;
    std::size_t maxChunks = kWavMaxChunksV1;
};

// Decoded stream description. `dataOffset`/`dataBytes` locate the raw PCM
// payload inside the source file span (for diagnostics only).
struct WavInfoV1 {
    std::uint32_t sampleRate = 0;
    std::uint16_t numChannels = 0;
    std::uint16_t bitsPerSample = 0;
    std::uint32_t frames = 0;
    std::uint32_t dataBytes = 0;
    std::size_t dataOffset = 0;
};

// Human-readable, static-storage reason string. Never null.
[[nodiscard]] const char* WavErrorStringV1(WavDecodeErrorV1 error) noexcept;

// Validate the RIFF/WAVE container and report stream metadata without
// decoding samples. No allocation, no floating-point work.
[[nodiscard]] WavDecodeErrorV1 InspectWavV1(std::span<const std::uint8_t> file,
                                            WavInfoV1& info,
                                            WavDecodeLimitsV1 limits = {}) noexcept;

// Destination float count for an inspected stream (frames * channels).
[[nodiscard]] constexpr std::size_t
WavRequiredFloatsV1(const WavInfoV1& info) noexcept {
    if ((info.numChannels != 1 && info.numChannels != 2) ||
        info.frames == 0 || info.frames > kMaxClipFramesV1) return 0;
    return static_cast<std::size_t>(info.frames) * info.numChannels;
}

// Full validate + decode. Re-inspects the container (so the file must still
// be intact), then writes exactly `WavRequiredFloatsV1(info)` interleaved
// normalized floats in [-1, 1] into `pcmOut`. Fails closed without partial
// writes on any error, including insufficient
// output capacity or overlap between source bytes and destination samples.
// If `infoOut` is non-null it must point to a distinct valid object outside
// source and output storage. It receives the inspected stream description on
// success; on failure it is left untouched.
[[nodiscard]] WavDecodeErrorV1
DecodeWavIntoV1(std::span<const std::uint8_t> file, std::span<float> pcmOut,
                WavInfoV1* infoOut, WavDecodeLimitsV1 limits = {}) noexcept;

// Build a mixer clip view over already-decoded caller-owned PCM described by
// `info`. Requires `pcm.size() == frames * channels` exactly so trailing or
// truncated storage cannot be misbound. Returns false without touching
// `clip` on mismatch. The caller must still pass the view through
// `ValidatePcmClipV1` before playback (one full finite/range scan on the
// control side, never inside `Render`).
[[nodiscard]] bool WavInfoToClipV1(const WavInfoV1& info,
                                   std::span<const float> pcm,
                                   PcmClipViewV1& clip) noexcept;

// Worker-side convenience layer. Owns the samples; a clip passed to the mixer
// must remain alive and immutable until every voice/control owner finishes.
struct WavDecodedClipV1 {
    WavInfoV1 info{};
    std::vector<float> samples{};
    [[nodiscard]] PcmClipViewV1 View() const noexcept {
        PcmClipViewV1 result{};
        (void)WavInfoToClipV1(info, samples, result);
        return result;
    }
    [[nodiscard]] bool Validate(ValidatedPcmClipV1& output) const noexcept {
        return ValidatePcmClipV1(View(), output);
    }
};

// Allocating worker operations. Failure leaves the previous clip unchanged.
// Do not use from MixerV1::Render or the device callback.
[[nodiscard]] WavDecodeErrorV1 DecodeWavPcmV1(std::span<const std::uint8_t> file,
                                              WavDecodedClipV1& output,
                                              WavDecodeLimitsV1 limits = {}) noexcept;
[[nodiscard]] WavDecodeErrorV1 LoadWavPcmFileV1(const std::filesystem::path& path,
                                               WavDecodedClipV1& output,
                                               WavDecodeLimitsV1 limits = {}) noexcept;

// V1 grammar: exactly one RIFF/WAVE container, one fmt and one nonempty
// data chunk (either order), 16-byte PCM fmt or 18-byte fmt with cbSize=0.
// Unknown chunks are skipped after bounds checks. No trailing bytes or
// absent odd-chunk pad, no duplicate fmt/data or RF64/RIFX/float/extensible.
// No resampling, streaming, compressed codecs or direct device access.
} // namespace black::echo
