#include "black_echo_wav.h"

#include <cstdint>
#include <algorithm>
#include <fstream>
#include <functional>
#include <new>
#include <stdexcept>
#include <utility>

namespace black::echo {
namespace {

[[nodiscard]] constexpr std::uint16_t ReadU16LE(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>(p[0]) |
           (static_cast<std::uint16_t>(p[1]) << 8);
}

[[nodiscard]] constexpr std::uint32_t ReadU32LE(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

[[nodiscard]] constexpr bool FourCC(const std::uint8_t* p, char a, char b, char c,
                                    char d) noexcept {
    return p[0] == static_cast<std::uint8_t>(a) &&
           p[1] == static_cast<std::uint8_t>(b) &&
           p[2] == static_cast<std::uint8_t>(c) &&
           p[3] == static_cast<std::uint8_t>(d);
}

// Checked: offset + add <= limit without overflow (all in 64-bit space).
[[nodiscard]] constexpr bool Fits(std::uint64_t offset, std::uint64_t add,
                                  std::uint64_t limit) noexcept {
    return add <= limit && offset <= limit - add;
}

struct FmtFields {
    std::uint16_t audioFormat = 0;
    std::uint16_t numChannels = 0;
    std::uint32_t sampleRate = 0;
    std::uint32_t byteRate = 0;
    std::uint16_t blockAlign = 0;
    std::uint16_t bitsPerSample = 0;
};

// Shared container scan. On success fills fmt/data and returns None.
// Never allocates, never writes floats.
[[nodiscard]] WavDecodeErrorV1 Scan(std::span<const std::uint8_t> file,
                                    FmtFields& fmt, bool& fmtFound,
                                    std::size_t& dataOffset,
                                    std::uint32_t& dataBytes,
                                    bool& dataFound, WavDecodeLimitsV1 limits) noexcept {
    fmt = FmtFields{};
    fmtFound = false;
    dataFound = false;
    dataOffset = 0;
    dataBytes = 0;

    if (file.empty()) return WavDecodeErrorV1::EmptyInput;
    if (file.size() > std::min(kWavMaxFileBytesV1, limits.maxFileBytes)) return WavDecodeErrorV1::TooLarge;
    if (file.size() < 12) return WavDecodeErrorV1::Truncated;

    const std::uint8_t* b = file.data();
    const std::size_t n = file.size();

    // RF64 is a distinct container ("RF64" + ds64), not RIFF. Reject with a
    // directed message rather than a generic parse failure.
    if (FourCC(b, 'R', 'F', '6', '4')) return WavDecodeErrorV1::NotRiff;
    // RIFX is big-endian; this decoder is little-endian only.
    if (FourCC(b, 'R', 'I', 'F', 'X')) return WavDecodeErrorV1::NotRiff;
    if (!FourCC(b, 'R', 'I', 'F', 'F')) return WavDecodeErrorV1::NotRiff;

    const std::uint32_t riffSize = ReadU32LE(b + 4);
    // riffSize counts bytes after the 8-byte RIFF header.
    const std::uint64_t riffEnd64 = std::uint64_t{8} + riffSize;
    if (riffSize < 4) return WavDecodeErrorV1::BadChunk;
    if (riffEnd64 > n) return WavDecodeErrorV1::Truncated;
    if (riffEnd64 != n) return WavDecodeErrorV1::BadChunk;
    const std::size_t riffEnd = static_cast<std::size_t>(riffEnd64);

    if (!FourCC(b + 8, 'W', 'A', 'V', 'E')) return WavDecodeErrorV1::NotWave;

    std::size_t offset = 12;
    std::size_t chunks = 0;
    while (offset < riffEnd) {
        if (++chunks > std::min(kWavMaxChunksV1, limits.maxChunks))
            return WavDecodeErrorV1::TooManyChunks;
        if (riffEnd - offset < 8) return WavDecodeErrorV1::Truncated;
        const std::uint8_t* h = b + offset;
        const std::uint32_t size = ReadU32LE(h + 4);
        const std::uint64_t chunkEnd64 = std::uint64_t{offset} + 8 + size;
        if (chunkEnd64 > riffEnd || chunkEnd64 > n)
            return WavDecodeErrorV1::Truncated;
        const std::size_t chunkEnd = static_cast<std::size_t>(chunkEnd64);
        // Odd-size chunks carry one pad byte (not counted in `size`).
        const std::size_t next = chunkEnd + (size & 1u);
        if (next > riffEnd) return WavDecodeErrorV1::Truncated;
        if (next <= offset) return WavDecodeErrorV1::BadChunk; // overflow guard

        if (FourCC(h, 'f', 'm', 't', ' ')) {
            if (fmtFound) return WavDecodeErrorV1::BadChunk; // duplicate fmt
            if (size < kWavMinFmtBytesV1) return WavDecodeErrorV1::BadFmt;
            const std::uint8_t* f = b + offset + 8;
            FmtFields cur{};
            cur.audioFormat = ReadU16LE(f + 0);
            cur.numChannels = ReadU16LE(f + 2);
            cur.sampleRate = ReadU32LE(f + 4);
            cur.byteRate = ReadU32LE(f + 8);
            cur.blockAlign = ReadU16LE(f + 12);
            cur.bitsPerSample = ReadU16LE(f + 14);
            if (cur.audioFormat != 1) return WavDecodeErrorV1::UnsupportedFormat;
            if (size != 16 && (size != 18 || ReadU16LE(f + 16) != 0))
                return WavDecodeErrorV1::BadFmt;
            if (cur.numChannels != 1 && cur.numChannels != 2)
                return WavDecodeErrorV1::UnsupportedChannels;
            if (cur.bitsPerSample != 8 && cur.bitsPerSample != 16 &&
                cur.bitsPerSample != 24 && cur.bitsPerSample != 32)
                return WavDecodeErrorV1::UnsupportedBits;
            if (cur.sampleRate < kMinSampleRateV1 ||
                cur.sampleRate > kMaxSampleRateV1)
                return WavDecodeErrorV1::UnsupportedRate;
            const std::uint16_t expectAlign = static_cast<std::uint16_t>(
                (std::uint32_t{cur.numChannels} * cur.bitsPerSample) / 8u);
            if (cur.blockAlign == 0 || cur.blockAlign != expectAlign)
                return WavDecodeErrorV1::BadFmt;
            const std::uint64_t expectRate =
                std::uint64_t{cur.sampleRate} * cur.blockAlign;
            if (cur.byteRate != expectRate)
                return WavDecodeErrorV1::BadFmt;
            fmt = cur;
            fmtFound = true;
        } else if (FourCC(h, 'd', 'a', 't', 'a')) {
            if (dataFound) return WavDecodeErrorV1::BadChunk;
            if (size > kWavMaxDataBytesV1) return WavDecodeErrorV1::TooLarge;
            dataOffset = offset + 8;
            dataBytes = size;
            dataFound = true;
        } else if (FourCC(h, 'd', 's', '6', '4')) {
            // ds64 inside a RIFF file means an RF64-style large-file layout.
            return WavDecodeErrorV1::UnsupportedFormat;
        } else {
            // Unknown chunks (LIST, fact, bext, smpl, cue, JUNK, ...) are
            // skipped after bounds validation. `fact` is skipped rather
            // than rejected: integer PCM (tag 1) needs no fact payload, and
            // the format tag itself already rejects compressed layouts.
        }
        if (next < offset + 8) return WavDecodeErrorV1::BadChunk;
        offset = next;
    }

    if (!fmtFound) return WavDecodeErrorV1::MissingFmt;
    if (!dataFound) return WavDecodeErrorV1::MissingData;
    if (dataBytes == 0) return WavDecodeErrorV1::EmptyData;
    const std::uint32_t blockAlign =
        static_cast<std::uint32_t>((std::uint32_t{fmt.numChannels} *
                                    fmt.bitsPerSample) /
                                   8u);
    if (blockAlign == 0) return WavDecodeErrorV1::BadFmt;
    if (dataBytes % blockAlign != 0)
        return WavDecodeErrorV1::MisalignedData;
    const std::uint32_t frames = dataBytes / blockAlign;
    if (frames == 0) return WavDecodeErrorV1::EmptyData;
    if (frames > std::min(kMaxClipFramesV1, limits.maxFrames))
        return WavDecodeErrorV1::TooManyFrames;
    if (!Fits(dataOffset, dataBytes, n)) return WavDecodeErrorV1::Truncated;
    return WavDecodeErrorV1::None;
}

} // namespace

const char* WavErrorStringV1(WavDecodeErrorV1 error) noexcept {
    switch (error) {
    case WavDecodeErrorV1::None: return "ok";
    case WavDecodeErrorV1::EmptyInput: return "empty input: no file bytes";
    case WavDecodeErrorV1::TooLarge:
        return "file or data chunk exceeds bounded BAP-I001 size cap (128 MiB data / file + 4 MiB)";
    case WavDecodeErrorV1::NotRiff:
        return "not RIFF: expected 'RIFF' (RF64/'RF64', RIFX big-endian and W64 are separate follow-ups, not accepted here)";
    case WavDecodeErrorV1::NotWave: return "not WAVE: expected 'WAVE' form type";
    case WavDecodeErrorV1::Truncated:
        return "truncated file: chunk claims bytes past end of input (or missing pad byte)";
    case WavDecodeErrorV1::BadChunk:
        return "bad chunk layout: duplicate fmt/data, trailing bytes or invalid RIFF layout";
    case WavDecodeErrorV1::MissingFmt: return "missing 'fmt ' chunk";
    case WavDecodeErrorV1::BadFmt:
        return "bad 'fmt ': size < 16 or byteRate/blockAlign inconsistent with rate/channels/bits";
    case WavDecodeErrorV1::UnsupportedFormat:
        return "unsupported audio format: only integer PCM tag 1 is accepted (float tag 3, A-law, Mu-law, ADPCM, EXTENSIBLE 0xFFFE and ds64/RF64 are follow-ups)";
    case WavDecodeErrorV1::UnsupportedChannels:
        return "unsupported channels: only mono (1) and stereo (2) are accepted";
    case WavDecodeErrorV1::UnsupportedBits:
        return "unsupported bits-per-sample: only 8/16/24/32-bit integer PCM";
    case WavDecodeErrorV1::UnsupportedRate:
        return "unsupported sample rate: only 8000..192000 Hz (Black Echo mixer bounds)";
    case WavDecodeErrorV1::BadAlignment:
        return "bad alignment: internal block-align error";
    case WavDecodeErrorV1::MissingData: return "missing 'data' chunk";
    case WavDecodeErrorV1::EmptyData: return "empty 'data' chunk (zero payload bytes)";
    case WavDecodeErrorV1::MisalignedData:
        return "misaligned 'data': payload size is not a multiple of block-align";
    case WavDecodeErrorV1::TooManyFrames:
        return "too many frames: data exceeds configured or Black Echo clip bound";
    case WavDecodeErrorV1::TooManyChunks:
        return "too many RIFF chunks: exceeds configured or hard layout bound";
    case WavDecodeErrorV1::OutputTooSmall:
        return "output buffer too small for decoded frames * channels";
    case WavDecodeErrorV1::OverlappingOutput:
        return "source and decoded PCM storage must not overlap";
    case WavDecodeErrorV1::IoError: return "file open/read failed or size changed";
    case WavDecodeErrorV1::AllocationFailed: return "PCM or input allocation failed";
    }
    return "unknown WAV error";
}

WavDecodeErrorV1 InspectWavV1(std::span<const std::uint8_t> file,
                              WavInfoV1& info, WavDecodeLimitsV1 limits) noexcept {
    FmtFields fmt{};
    bool fmtFound = false;
    std::size_t dataOffset = 0;
    std::uint32_t dataBytes = 0;
    bool dataFound = false;
    const WavDecodeErrorV1 err =
        Scan(file, fmt, fmtFound, dataOffset, dataBytes, dataFound, limits);
    if (err != WavDecodeErrorV1::None) return err;
    const std::uint32_t blockAlign = static_cast<std::uint32_t>(
        (std::uint32_t{fmt.numChannels} * fmt.bitsPerSample) / 8u);
    WavInfoV1 out{};
    out.sampleRate = fmt.sampleRate;
    out.numChannels = fmt.numChannels;
    out.bitsPerSample = fmt.bitsPerSample;
    out.frames = dataBytes / blockAlign;
    out.dataBytes = dataBytes;
    out.dataOffset = dataOffset;
    info = out;
    return WavDecodeErrorV1::None;
}

WavDecodeErrorV1 DecodeWavIntoV1(std::span<const std::uint8_t> file,
                                 std::span<float> pcmOut,
                                 WavInfoV1* infoOut, WavDecodeLimitsV1 limits) noexcept {
    FmtFields fmt{};
    bool fmtFound = false;
    std::size_t dataOffset = 0;
    std::uint32_t dataBytes = 0;
    bool dataFound = false;
    const WavDecodeErrorV1 err =
        Scan(file, fmt, fmtFound, dataOffset, dataBytes, dataFound, limits);
    if (err != WavDecodeErrorV1::None) return err;

    const std::uint32_t blockAlign = static_cast<std::uint32_t>(
        (std::uint32_t{fmt.numChannels} * fmt.bitsPerSample) / 8u);
    const std::uint32_t frames = dataBytes / blockAlign;
    const std::uint64_t required =
        std::uint64_t{frames} * fmt.numChannels;
    if (required > pcmOut.size()) return WavDecodeErrorV1::OutputTooSmall;
    const auto less = std::less<const void*>{};
    if (less(file.data(), pcmOut.data() + static_cast<std::size_t>(required)) &&
        less(pcmOut.data(), file.data() + file.size()))
        return WavDecodeErrorV1::OverlappingOutput;

    const std::uint8_t* b = file.data();
    const std::uint32_t bytesPerSample = fmt.bitsPerSample / 8u;
    float* dst = pcmOut.data();

    // Decode outside any real-time callback into caller-owned storage.
    // Little-endian interpretation is manual so the result is identical on
    // big- and little-endian hosts.
    for (std::uint32_t f = 0; f < frames; ++f) {
        const std::size_t frameBase = dataOffset + std::size_t{f} * blockAlign;
        for (std::uint32_t ch = 0; ch < fmt.numChannels; ++ch) {
            const std::size_t sOff =
                frameBase + std::size_t{ch} * bytesPerSample;
            const std::uint8_t* s = b + sOff;
            float v = 0.0f;
            switch (fmt.bitsPerSample) {
            case 8: {
                // Unsigned 8-bit, centre 128.
                const int u = static_cast<int>(s[0]);
                v = static_cast<float>(u - 128) * (1.0f / 128.0f);
                break;
            }
            case 16: {
                const std::uint16_t u = ReadU16LE(s);
                const std::int32_t signedValue = u >= 0x8000u
                    ? static_cast<std::int32_t>(u) - 0x10000 : u;
                v = static_cast<float>(signedValue) * (1.0f / 32768.0f);
                break;
            }
            case 24: {
                std::int32_t x = static_cast<std::int32_t>(s[0]) |
                                 (static_cast<std::int32_t>(s[1]) << 8) |
                                 (static_cast<std::int32_t>(s[2]) << 16);
                if (x >= 0x00800000) x -= 0x01000000;
                v = static_cast<float>(x) * (1.0f / 8388608.0f);
                break;
            }
            case 32: {
                const std::uint32_t u =
                    static_cast<std::uint32_t>(s[0]) |
                    (static_cast<std::uint32_t>(s[1]) << 8) |
                    (static_cast<std::uint32_t>(s[2]) << 16) |
                    (static_cast<std::uint32_t>(s[3]) << 24);
                const std::int64_t signedValue = u >= 0x80000000u
                    ? static_cast<std::int64_t>(u) - 0x100000000LL : u;
                // 2^-31 normalisation: -2^31 -> -1.0 exactly; +2^31-1
                // rounds to +1.0f in binary32, still inside [-1, 1].
                v = static_cast<float>(static_cast<double>(signedValue) *
                                       (1.0 / 2147483648.0));
                break;
            }
            default: return WavDecodeErrorV1::UnsupportedBits; // unreachable
            }
            dst[std::size_t{f} * fmt.numChannels + ch] = v;
        }
    }

    if (infoOut != nullptr) {
        WavInfoV1 out{};
        out.sampleRate = fmt.sampleRate;
        out.numChannels = fmt.numChannels;
        out.bitsPerSample = fmt.bitsPerSample;
        out.frames = frames;
        out.dataBytes = dataBytes;
        out.dataOffset = dataOffset;
        *infoOut = out;
    }
    return WavDecodeErrorV1::None;
}

bool WavInfoToClipV1(const WavInfoV1& info, std::span<const float> pcm,
                     PcmClipViewV1& clip) noexcept {
    if (info.numChannels != 1 && info.numChannels != 2) return false;
    if (info.frames == 0 || info.frames > kMaxClipFramesV1) return false;
    if (info.sampleRate < kMinSampleRateV1 ||
        info.sampleRate > kMaxSampleRateV1)
        return false;
    if (info.bitsPerSample != 8 && info.bitsPerSample != 16 &&
        info.bitsPerSample != 24 && info.bitsPerSample != 32) return false;
    const std::size_t required = WavRequiredFloatsV1(info);
    if (required == 0 || pcm.size() != required ||
        info.dataBytes != required * (info.bitsPerSample / 8u)) return false;
    PcmClipViewV1 view{};
    view.samples = pcm;
    view.sampleRate = info.sampleRate;
    view.channels = (info.numChannels == 1) ? PcmChannelsV1::Mono
                                           : PcmChannelsV1::Stereo;
    clip = view;
    return true;
}

WavDecodeErrorV1 DecodeWavPcmV1(std::span<const std::uint8_t> file,
                                   WavDecodedClipV1& output,
                                   WavDecodeLimitsV1 limits) noexcept {
    WavDecodedClipV1 decoded;
    auto error = InspectWavV1(file, decoded.info, limits);
    if (error != WavDecodeErrorV1::None) return error;
    try {
        decoded.samples.resize(WavRequiredFloatsV1(decoded.info));
    } catch (const std::bad_alloc&) {
        return WavDecodeErrorV1::AllocationFailed;
    } catch (const std::length_error&) {
        return WavDecodeErrorV1::AllocationFailed;
    }
    error = DecodeWavIntoV1(file, decoded.samples, &decoded.info, limits);
    if (error != WavDecodeErrorV1::None) return error;
    output = std::move(decoded);
    return WavDecodeErrorV1::None;
}

WavDecodeErrorV1 LoadWavPcmFileV1(const std::filesystem::path& path,
                                    WavDecodedClipV1& output,
                                    WavDecodeLimitsV1 limits) noexcept {
    try {
        if (path.empty() || path.native().find(std::filesystem::path::value_type{}) !=
                std::filesystem::path::string_type::npos) return WavDecodeErrorV1::IoError;
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file) return WavDecodeErrorV1::IoError;
        const auto end = file.tellg();
        if (end < 0) return WavDecodeErrorV1::IoError;
        const auto size = static_cast<std::uint64_t>(static_cast<std::streamoff>(end));
        if (size > std::min(kWavMaxFileBytesV1, limits.maxFileBytes))
            return WavDecodeErrorV1::TooLarge;
        if (size == 0) return WavDecodeErrorV1::EmptyInput;
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
        file.seekg(0, std::ios::beg);
        if (!file) return WavDecodeErrorV1::IoError;
        file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
        if (!file || file.gcount() != static_cast<std::streamsize>(size))
            return WavDecodeErrorV1::IoError;
        char extra = 0;
        if (file.get(extra) || !file.eof() || file.bad())
            return WavDecodeErrorV1::IoError;
        return DecodeWavPcmV1(bytes, output, limits);
    } catch (const std::bad_alloc&) {
        return WavDecodeErrorV1::AllocationFailed;
    } catch (const std::length_error&) {
        return WavDecodeErrorV1::AllocationFailed;
    } catch (...) {
        return WavDecodeErrorV1::IoError;
    }
}

} // namespace black::echo
