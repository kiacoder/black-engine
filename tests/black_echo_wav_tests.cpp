// Black Echo BAP-I001 deterministic CPU tests: bounded RIFF/WAVE PCM import.
// Portable, no audio hardware, no GPU, synthetic fixtures only (no
// copyrighted recordings). Mirrors the style of black_echo_tests.cpp.

#include "black_echo.h"
#include "black_echo_wav.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <limits>
#include <span>
#include <vector>
#include <fstream>
#include <chrono>
#include <algorithm>

namespace {
using namespace black::echo;
int failures = 0;
int checks = 0;
void Check(bool ok, const char* message) {
    ++checks;
    if (!ok) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
#define CHECK(x) Check(static_cast<bool>(x), #x)

// ---- synthetic WAV builders (little-endian, deterministic) ----
void PutU16LE(std::vector<std::uint8_t>& v, std::uint16_t x) {
    v.push_back(static_cast<std::uint8_t>(x & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 8) & 0xFF));
}
void PutU32LE(std::vector<std::uint8_t>& v, std::uint32_t x) {
    v.push_back(static_cast<std::uint8_t>(x & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 8) & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 16) & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 24) & 0xFF));
}
void PutTag(std::vector<std::uint8_t>& v, const char t[4]) {
    for (int i = 0; i < 4; ++i) v.push_back(static_cast<std::uint8_t>(t[i]));
}
struct WavParams {
    std::uint32_t sampleRate = 48000;
    std::uint16_t channels = 1;
    std::uint16_t bits = 16;
    std::uint16_t audioFormat = 1;
    std::vector<std::uint8_t> payload; // raw PCM payload (block-aligned)
    bool extraFmtBytes = false;
    bool addJunkChunk = false;
    bool addFactChunk = false;
    bool addListChunk = false;
    bool oddJunk = false;
};
std::vector<std::uint8_t> BuildWav(const WavParams& p) {
    std::vector<std::uint8_t> body;
    // fmt chunk
    PutTag(body, "fmt ");
    std::vector<std::uint8_t> fmt;
    PutU16LE(fmt, p.audioFormat);
    PutU16LE(fmt, p.channels);
    PutU32LE(fmt, p.sampleRate);
    std::uint32_t blockAlign = static_cast<std::uint32_t>(p.channels) * p.bits / 8u;
    PutU32LE(fmt, p.sampleRate * blockAlign); // byteRate
    PutU16LE(fmt, static_cast<std::uint16_t>(blockAlign));
    PutU16LE(fmt, p.bits);
    if (p.extraFmtBytes) { fmt.push_back(0); fmt.push_back(0); } // cbSize=0
    PutU32LE(body, static_cast<std::uint32_t>(fmt.size()));
    body.insert(body.end(), fmt.begin(), fmt.end());
    if ((fmt.size() & 1u) != 0) body.push_back(0);
    if (p.addJunkChunk) {
        PutTag(body, "JUNK");
        if (p.oddJunk) {
            PutU32LE(body, 3);
            body.push_back(1); body.push_back(2); body.push_back(3);
            body.push_back(0); // pad
        } else {
            PutU32LE(body, 4);
            body.push_back(9); body.push_back(9); body.push_back(9); body.push_back(9);
        }
    }
    if (p.addFactChunk) {
        PutTag(body, "fact");
        PutU32LE(body, 4);
        PutU32LE(body, 1);
    }
    if (p.addListChunk) {
        PutTag(body, "LIST");
        PutU32LE(body, 4);
        body.push_back('I'); body.push_back('N'); body.push_back('F'); body.push_back('O');
    }
    // data chunk
    PutTag(body, "data");
    PutU32LE(body, static_cast<std::uint32_t>(p.payload.size()));
    body.insert(body.end(), p.payload.begin(), p.payload.end());
    if ((p.payload.size() & 1u) != 0) body.push_back(0);
    std::vector<std::uint8_t> file;
    PutTag(file, "RIFF");
    PutU32LE(file, static_cast<std::uint32_t>(4 + body.size()));
    PutTag(file, "WAVE");
    file.insert(file.end(), body.begin(), body.end());
    return file;
}
std::vector<std::uint8_t> Mono16Payload(std::span<const std::int16_t> s) {
    std::vector<std::uint8_t> v;
    for (auto x : s) PutU16LE(v, static_cast<std::uint16_t>(x));
    return v;
}
bool Near(float a, float b, float eps = 1e-6f) {
    return std::fabs(a - b) <= eps;
}

void ValidDecodeShapes() {
    // 16-bit mono exact values: -32768 -> -1, 0 -> 0, 32767 -> ~0.99997
    {
        const std::array<std::int16_t, 4> src{-32768, -16384, 0, 32767};
        WavParams p; p.channels = 1; p.bits = 16;
        p.payload = Mono16Payload(src);
        auto file = BuildWav(p);
        WavInfoV1 info{};
        CHECK(InspectWavV1(file, info) == WavDecodeErrorV1::None);
        CHECK(info.sampleRate == 48000 && info.numChannels == 1 && info.bitsPerSample == 16);
        CHECK(info.frames == 4 && info.dataBytes == 8);
        CHECK(WavRequiredFloatsV1(info) == 4);
        std::vector<float> out(4, 99.0f);
        WavInfoV1 info2{};
        CHECK(DecodeWavIntoV1(file, out, &info2) == WavDecodeErrorV1::None);
        CHECK(info2.frames == 4);
        CHECK(Near(out[0], -1.0f, 1e-7f));
        CHECK(Near(out[1], -0.5f, 1e-7f));
        CHECK(out[2] == 0.0f);
        CHECK(Near(out[3], 32767.0f / 32768.0f, 1e-7f));
        // Mixer integration: view + validate + start + render.
        PcmClipViewV1 clip{};
        CHECK(WavInfoToClipV1(info2, out, clip));
        CHECK(clip.sampleRate == 48000 && clip.channels == PcmChannelsV1::Mono);
        ValidatedPcmClipV1 tok{};
        CHECK(ValidatePcmClipV1(clip, tok));
        MixerV1 mixer;
        CHECK(mixer.Prepare(48000, 2));
        VoiceHandleV1 h{};
        CHECK(mixer.Start(clip, {}, h));
        std::array<float, 8> stereo{};
        CHECK(mixer.Render(stereo));
        CHECK(Near(stereo[0], -1.0f, 1e-6f) && Near(stereo[1], -1.0f, 1e-6f));
        CHECK(Near(stereo[6], 32767.0f / 32768.0f, 1e-6f));
    }
    // 8-bit mono: unsigned centre 128.
    {
        WavParams p; p.channels = 1; p.bits = 8; p.sampleRate = 8000;
        p.payload = {0, 128, 255, 64};
        auto file = BuildWav(p);
        WavInfoV1 info{};
        CHECK(InspectWavV1(file, info) == WavDecodeErrorV1::None);
        CHECK(info.sampleRate == 8000 && info.frames == 4);
        std::vector<float> out(4);
        CHECK(DecodeWavIntoV1(file, out, nullptr) == WavDecodeErrorV1::None);
        CHECK(out[0] == -1.0f);
        CHECK(out[1] == 0.0f);
        CHECK(Near(out[2], 127.0f / 128.0f, 1e-7f));
        CHECK(Near(out[3], -64.0f / 128.0f, 1e-7f));
        PcmClipViewV1 clip{}; CHECK(WavInfoToClipV1(info, out, clip));
        ValidatedPcmClipV1 tok{}; CHECK(ValidatePcmClipV1(clip, tok));
    }
    // 24-bit mono incl. sign extension extremes.
    {
        WavParams p; p.channels = 1; p.bits = 24; p.sampleRate = 44100;
        // frames: -8388608, -1, 0, 8388607
        p.payload = {
            0x00,0x00,0x80,  0xFF,0xFF,0xFF,  0x00,0x00,0x00,  0xFF,0xFF,0x7F};
        auto file = BuildWav(p);
        WavInfoV1 info{};
        CHECK(InspectWavV1(file, info) == WavDecodeErrorV1::None);
        std::vector<float> out(4);
        CHECK(DecodeWavIntoV1(file, out, nullptr) == WavDecodeErrorV1::None);
        CHECK(out[0] == -1.0f);
        CHECK(Near(out[1], -1.0f / 8388608.0f, 1e-9f));
        CHECK(out[2] == 0.0f);
        CHECK(Near(out[3], 8388607.0f / 8388608.0f, 1e-7f));
    }
    // 32-bit mono extremes.
    {
        WavParams p; p.channels = 1; p.bits = 32; p.sampleRate = 192000;
        p.payload = {
            0x00,0x00,0x00,0x80,  0x00,0x00,0x00,0x00,
            0xFF,0xFF,0xFF,0x7F,  0xFF,0xFF,0xFF,0xFF};
        auto file = BuildWav(p);
        WavInfoV1 info{};
        CHECK(InspectWavV1(file, info) == WavDecodeErrorV1::None);
        CHECK(info.sampleRate == 192000);
        std::vector<float> out(4);
        CHECK(DecodeWavIntoV1(file, out, nullptr) == WavDecodeErrorV1::None);
        CHECK(out[0] == -1.0f);
        CHECK(out[1] == 0.0f);
        CHECK(out[2] == 1.0f); // 2^31-1 rounds to 1.0f in binary32 (documented)
        CHECK(Near(out[3], -1.0f / 2147483648.0f, 1e-9f));
    }
    // Stereo 16-bit interleaving + unknown chunks skipped.
    {
        WavParams p; p.channels = 2; p.bits = 16; p.sampleRate = 48000;
        p.addJunkChunk = true; p.addFactChunk = true; p.addListChunk = true;
        p.extraFmtBytes = true;
        // 2 frames: (L0,R0)=(0,32767), (L1,R1)=(-32768,16384)
        std::vector<std::uint8_t> pay;
        PutU16LE(pay, 0); PutU16LE(pay, 32767);
        PutU16LE(pay, static_cast<std::uint16_t>(-32768)); PutU16LE(pay, 16384);
        p.payload = pay;
        auto file = BuildWav(p);
        WavInfoV1 info{};
        CHECK(InspectWavV1(file, info) == WavDecodeErrorV1::None);
        CHECK(info.numChannels == 2 && info.frames == 2);
        CHECK(WavRequiredFloatsV1(info) == 4);
        std::vector<float> out(4);
        CHECK(DecodeWavIntoV1(file, out, nullptr) == WavDecodeErrorV1::None);
        CHECK(out[0] == 0.0f && Near(out[1], 32767.0f/32768.0f, 1e-7f));
        CHECK(out[2] == -1.0f && Near(out[3], 0.5f, 1e-7f));
        PcmClipViewV1 clip{}; CHECK(WavInfoToClipV1(info, out, clip));
        CHECK(clip.channels == PcmChannelsV1::Stereo);
        ValidatedPcmClipV1 tok{}; CHECK(ValidatePcmClipV1(clip, tok));
        // Stereo render with pan hard-left duplicates correctly.
        MixerV1 mixer; CHECK(mixer.Prepare(48000, 1));
        VoiceHandleV1 h{}; CHECK(mixer.Start(clip, {1.0f, -1.0f, false}, h));
        std::array<float, 4> so{}; CHECK(mixer.Render(so));
        CHECK(Near(so[0], 0.0f, 1e-6f) && Near(so[1], 0.0f, 1e-6f));
    }
    // Stereo 8-bit + odd-size JUNK padding path.
    {
        WavParams p; p.channels = 2; p.bits = 8; p.oddJunk = true;
        p.addJunkChunk = true;
        p.payload = {0, 255, 128, 128}; // 2 frames, blockAlign=2
        auto file = BuildWav(p);
        WavInfoV1 info{};
        CHECK(InspectWavV1(file, info) == WavDecodeErrorV1::None);
        CHECK(info.frames == 2);
        std::vector<float> out(4);
        CHECK(DecodeWavIntoV1(file, out, nullptr) == WavDecodeErrorV1::None);
        CHECK(out[0] == -1.0f && Near(out[1], 127.0f/128.0f, 1e-7f));
        CHECK(out[2] == 0.0f && out[3] == 0.0f);
    }
    // Supported sample-rate boundaries.
    for (std::uint32_t rate : {std::uint32_t{8000}, std::uint32_t{11025}, std::uint32_t{22050}, std::uint32_t{44100}, std::uint32_t{48000}, std::uint32_t{96000}, std::uint32_t{192000}}) {
        WavParams p; p.sampleRate = rate; p.channels = 1; p.bits = 16;
        p.payload = Mono16Payload(std::array<std::int16_t,1>{0});
        auto file = BuildWav(p);
        WavInfoV1 info{};
        CHECK(InspectWavV1(file, info) == WavDecodeErrorV1::None);
        CHECK(info.sampleRate == rate);
    }
}

void Rejections() {
    WavInfoV1 info{};
    std::vector<float> tiny(8, 0.0f);
    CHECK(InspectWavV1({}, info) == WavDecodeErrorV1::EmptyInput);
    CHECK(DecodeWavIntoV1({}, tiny, nullptr) == WavDecodeErrorV1::EmptyInput);
    // Not RIFF / RF64 / RIFX / bad WAVE.
    {
        auto good = BuildWav(WavParams{});
        auto bad = good;
        bad[0]='R'; bad[1]='I'; bad[2]='F'; bad[3]='X';
        CHECK(InspectWavV1(bad, info) == WavDecodeErrorV1::NotRiff);
        bad = good; bad[0]='R'; bad[1]='F'; bad[2]='6'; bad[3]='4';
        CHECK(InspectWavV1(bad, info) == WavDecodeErrorV1::NotRiff);
        bad = good; bad[0]='X'; CHECK(InspectWavV1(bad, info) == WavDecodeErrorV1::NotRiff);
        bad = good; bad[8]='X'; CHECK(InspectWavV1(bad, info) == WavDecodeErrorV1::NotWave);
        // ds64 present -> unsupported (RF64 follow-up).
        std::vector<std::uint8_t> rf;
        PutTag(rf, "RIFF"); PutU32LE(rf, 4+8+12+8+16); PutTag(rf, "WAVE");
        PutTag(rf, "ds64"); PutU32LE(rf, 12);
        for (int i=0;i<12;++i) rf.push_back(0);
        PutTag(rf, "fmt "); PutU32LE(rf, 16);
        PutU16LE(rf, 1); PutU16LE(rf, 1); PutU32LE(rf, 48000);
        PutU32LE(rf, 96000); PutU16LE(rf, 2); PutU16LE(rf, 16);
        CHECK(InspectWavV1(rf, info) == WavDecodeErrorV1::UnsupportedFormat);
    }
    // Truncated headers and chunks.
    {
        auto good = BuildWav(WavParams{});
        for (std::size_t cut : {std::size_t{0}, std::size_t{5}, std::size_t{11}}) {
            std::vector<std::uint8_t> t(good.begin(), good.begin() + cut);
            CHECK(InspectWavV1(t, info) == WavDecodeErrorV1::Truncated ||
                  InspectWavV1(t, info) == WavDecodeErrorV1::EmptyInput);
        }
        // RIFF size claims more than present.
        auto over = good;
        over[4]=0xFF; over[5]=0xFF; over[6]=0xFF; over[7]=0x7F;
        CHECK(InspectWavV1(over, info) == WavDecodeErrorV1::Truncated);
        // Truncated payload: shrink file by 1.
        auto trunc = good; trunc.pop_back();
        CHECK(InspectWavV1(trunc, info) == WavDecodeErrorV1::Truncated);
        // Missing pad byte after odd data.
        WavParams p; p.channels=1; p.bits=8; p.payload={1,2,3}; // 3 bytes odd
        auto odd = BuildWav(p);
        CHECK(InspectWavV1(odd, info) == WavDecodeErrorV1::None);
        auto noPad = odd; noPad.pop_back();
        CHECK(InspectWavV1(noPad, info) == WavDecodeErrorV1::Truncated);
    }
    // Missing fmt / missing data / empty data / duplicate fmt.
    {
        std::vector<std::uint8_t> noFmt;
        PutTag(noFmt,"RIFF"); PutU32LE(noFmt, 4+8+4); PutTag(noFmt,"WAVE");
        PutTag(noFmt,"data"); PutU32LE(noFmt, 4); noFmt.insert(noFmt.end(),{1,2,3,4});
        CHECK(InspectWavV1(noFmt, info) == WavDecodeErrorV1::MissingFmt);
        std::vector<std::uint8_t> noData;
        PutTag(noData,"RIFF"); PutU32LE(noData, 4+8+16); PutTag(noData,"WAVE");
        PutTag(noData,"fmt "); PutU32LE(noData, 16);
        PutU16LE(noData,1); PutU16LE(noData,1); PutU32LE(noData,48000);
        PutU32LE(noData,96000); PutU16LE(noData,2); PutU16LE(noData,16);
        CHECK(InspectWavV1(noData, info) == WavDecodeErrorV1::MissingData);
        WavParams p; p.payload={};
        auto empty = BuildWav(p);
        CHECK(InspectWavV1(empty, info) == WavDecodeErrorV1::EmptyData);
        // duplicate fmt
        auto good = BuildWav(WavParams{});
        std::vector<std::uint8_t> dup;
        PutTag(dup,"RIFF");
        // body = fmt + fmt + data(empty-> use 2-byte payload)
        std::vector<std::uint8_t> body;
        PutTag(body,"fmt "); PutU32LE(body,16);
        PutU16LE(body,1); PutU16LE(body,1); PutU32LE(body,48000);
        PutU32LE(body,96000); PutU16LE(body,2); PutU16LE(body,16);
        PutTag(body,"fmt "); PutU32LE(body,16);
        PutU16LE(body,1); PutU16LE(body,1); PutU32LE(body,48000);
        PutU32LE(body,96000); PutU16LE(body,2); PutU16LE(body,16);
        PutTag(body,"data"); PutU32LE(body,2); body.push_back(0); body.push_back(0);
        PutU32LE(dup, static_cast<std::uint32_t>(4+body.size()));
        PutTag(dup,"WAVE"); dup.insert(dup.end(), body.begin(), body.end());
        CHECK(InspectWavV1(dup, info) == WavDecodeErrorV1::BadChunk);
    }
    // Unsupported format tags / channels / bits / rates / bad alignment.
    {
        for (std::uint16_t tag : {std::uint16_t{0}, std::uint16_t{2}, std::uint16_t{3}, std::uint16_t{6}, std::uint16_t{7}, std::uint16_t{17}, std::uint16_t{0xFFFE}}) {
            WavParams p; p.audioFormat = tag; p.payload = {0,0};
            auto f = BuildWav(p);
            CHECK(InspectWavV1(f, info) == WavDecodeErrorV1::UnsupportedFormat);
        }
        for (std::uint16_t ch : {std::uint16_t{0}, std::uint16_t{3}, std::uint16_t{4}, std::uint16_t{6}}) {
            WavParams p; p.channels = ch;
            std::uint32_t ba = static_cast<std::uint32_t>(ch)*2u;
            std::vector<std::uint8_t> pay(ba, 0);
            p.payload = pay;
            // BuildWav computes byteRate from ch; but for ch>2 Inspect must reject channels first.
            auto f = BuildWav(p);
            auto e = InspectWavV1(f, info);
            CHECK(e == WavDecodeErrorV1::UnsupportedChannels || e == WavDecodeErrorV1::BadFmt);
        }
        for (std::uint16_t b : {std::uint16_t{0}, std::uint16_t{12}, std::uint16_t{20}, std::uint16_t{64}}) {
            WavParams p; p.bits = b; p.payload = {0,0,0,0};
            auto f = BuildWav(p);
            CHECK(InspectWavV1(f, info) == WavDecodeErrorV1::UnsupportedBits ||
                  InspectWavV1(f, info) == WavDecodeErrorV1::BadFmt);
        }
        for (std::uint32_t r : {std::uint32_t{0}, std::uint32_t{7999}, std::uint32_t{799}, std::uint32_t{193000}, std::uint32_t{384000}}) {
            WavParams p; p.sampleRate = r; p.payload = {0,0};
            auto f = BuildWav(p);
            CHECK(InspectWavV1(f, info) == WavDecodeErrorV1::UnsupportedRate);
        }
        // Bad byteRate / blockAlign.
        {
            auto f = BuildWav(WavParams{});
            // byteRate at file offset 12+8+8 = 28? RIFF(12)+fmt header(8)+8
            f[28] ^= 0xFF;
            CHECK(InspectWavV1(f, info) == WavDecodeErrorV1::BadFmt);
        }
        {
            auto f = BuildWav(WavParams{});
            f[32] ^= 0xFF; // blockAlign low byte
            CHECK(InspectWavV1(f, info) == WavDecodeErrorV1::BadFmt);
        }
        // fmt size < 16.
        {
            std::vector<std::uint8_t> v;
            PutTag(v,"RIFF"); PutU32LE(v, 4+8+10+8+2); PutTag(v,"WAVE");
            PutTag(v,"fmt "); PutU32LE(v,10);
            for(int i=0;i<10;++i) v.push_back(0);
            PutTag(v,"data"); PutU32LE(v,2); v.push_back(0); v.push_back(0);
            CHECK(InspectWavV1(v, info) == WavDecodeErrorV1::BadFmt);
        }
        // Misaligned data.
        {
            // hand-build: mono 16-bit but 3 payload bytes.
            std::vector<std::uint8_t> v;
            PutTag(v,"RIFF"); PutU32LE(v, 4+8+16+8+3+1); PutTag(v,"WAVE");
            PutTag(v,"fmt "); PutU32LE(v,16);
            PutU16LE(v,1); PutU16LE(v,1); PutU32LE(v,48000);
            PutU32LE(v,96000); PutU16LE(v,2); PutU16LE(v,16);
            PutTag(v,"data"); PutU32LE(v,3);
            v.push_back(1); v.push_back(2); v.push_back(3); v.push_back(0);
            CHECK(InspectWavV1(v, info) == WavDecodeErrorV1::MisalignedData);
        }
    }
    // Output too small / clip binding / error strings.
    {
        WavParams p; p.channels=1; p.bits=16;
        p.payload = Mono16Payload(std::array<std::int16_t,2>{0,0});
        auto f = BuildWav(p);
        std::vector<float> small(1);
        CHECK(DecodeWavIntoV1(f, small, nullptr) == WavDecodeErrorV1::OutputTooSmall);
        CHECK(std::string(WavErrorStringV1(WavDecodeErrorV1::None)) == "ok");
        CHECK(WavErrorStringV1(WavDecodeErrorV1::NotRiff) != nullptr);
        CHECK(WavErrorStringV1(WavDecodeErrorV1::UnsupportedFormat) != nullptr);
        CHECK(WavErrorStringV1(static_cast<WavDecodeErrorV1>(255)) != nullptr);
        WavInfoV1 good{}; CHECK(InspectWavV1(f, good) == WavDecodeErrorV1::None);
        std::vector<float> exact(2, 0.0f);
        CHECK(DecodeWavIntoV1(f, exact, nullptr) == WavDecodeErrorV1::None);
        PcmClipViewV1 clip{}; (void)clip;
        std::vector<float> wrong(3, 0.0f);
        CHECK(!WavInfoToClipV1(good, wrong, clip));
        CHECK(!WavInfoToClipV1(good, {}, clip));
        WavInfoV1 badRate = good; badRate.sampleRate = 1000;
        CHECK(!WavInfoToClipV1(badRate, exact, clip));
        WavInfoV1 badCh = good; badCh.numChannels = 3;
        CHECK(!WavInfoToClipV1(badCh, exact, clip));
        CHECK(WavInfoToClipV1(good, exact, clip));
        // Determinism: decode twice, identical.
        std::vector<float> a(2), b(2);
        CHECK(DecodeWavIntoV1(f, a, nullptr) == WavDecodeErrorV1::None);
        CHECK(DecodeWavIntoV1(f, b, nullptr) == WavDecodeErrorV1::None);
        CHECK(a == b);
        // Little-endian check: bytes {0x01,0x02} mono16 -> 0x0201 = 513.
        WavParams le; le.channels=1; le.bits=16; le.payload={0x01,0x02};
        auto lef = BuildWav(le);
        std::vector<float> lo(1);
        CHECK(DecodeWavIntoV1(lef, lo, nullptr) == WavDecodeErrorV1::None);
        CHECK(Near(lo[0], 513.0f/32768.0f, 1e-7f));
    }
    // TooLarge guard without allocation: file span over cap fails fast.
    {
        std::vector<std::uint8_t> huge;
        huge.resize(64, 0);
        // Fake a span larger than cap without allocating it: use a small
        // buffer but a size field? Instead verify the cap constant covers
        // full clip frames for all depths (compile-time property).
        static_assert(kWavMaxDataBytesV1 == 134'217'728);
        static_assert(kWavMaxFileBytesV1 == 134'217'728 + 4'194'304);
        CHECK(kWavMaxDataBytesV1 / 8u >= kMaxClipFramesV1); // stereo 32-bit
        CHECK(huge.size() < kWavMaxFileBytesV1);
    }
    // All decoded samples are mixer-valid (finite, in [-1,1]).
    {
        WavParams p; p.channels=2; p.bits=24; p.sampleRate=48000;
        p.payload = {0x00,0x00,0x80, 0xFF,0xFF,0x7F,
                     0x00,0x00,0x00, 0xFF,0xFF,0xFF};
        auto f = BuildWav(p);
        std::vector<float> out(4);
        CHECK(DecodeWavIntoV1(f, out, nullptr) == WavDecodeErrorV1::None);
        for (float s : out) CHECK(std::isfinite(s) && s >= -1.0f && s <= 1.0f);
        WavInfoV1 inf{}; CHECK(InspectWavV1(f, inf) == WavDecodeErrorV1::None);
        PcmClipViewV1 clip{}; CHECK(WavInfoToClipV1(inf, out, clip));
        ValidatedPcmClipV1 tok{}; CHECK(ValidatePcmClipV1(clip, tok));
    }
}

void IndependentIntegerReference() {
    // Deterministic raw-code oracle across widths, channel layouts and rates.
    // Calculate expected values directly in a widened mathematical domain.
    std::uint32_t state=0x5EED1234u;
    for (std::uint16_t bits : {std::uint16_t{8},std::uint16_t{16},std::uint16_t{24},std::uint16_t{32}}) {
        const std::uint64_t range=std::uint64_t{1}<<bits;
        const std::uint64_t midpoint=range/2;
        for(std::uint16_t channels : {std::uint16_t{1},std::uint16_t{2}}) {
            for(std::uint32_t rate : {8000u,11025u,22050u,44100u,48000u,96000u,192000u}) {
                WavParams p; p.bits=bits; p.channels=channels; p.sampleRate=rate;
                p.addJunkChunk=true; p.oddJunk=true; p.extraFmtBytes=true;
                std::vector<float> expected;
                for(std::size_t n=0;n<65u*channels;++n) {
                    state=state*1664525u+1013904223u;
                    const std::uint64_t raw=n==0?0:n==1?midpoint:n==2?range-1:
                        static_cast<std::uint64_t>(state)%(range);
                    for(unsigned byte=0;byte<bits/8u;++byte)
                        p.payload.push_back(static_cast<std::uint8_t>(raw>>(byte*8u)));
                    const std::int64_t centered=bits==8
                        ? static_cast<std::int64_t>(raw)-static_cast<std::int64_t>(midpoint)
                        : static_cast<std::int64_t>(raw)-
                            (raw>=midpoint?static_cast<std::int64_t>(range):0);
                    expected.push_back(static_cast<float>(static_cast<double>(centered)/
                                                          static_cast<double>(midpoint)));
                }
                const auto wav=BuildWav(p);
                WavInfoV1 info{};
                std::vector<float> decoded(expected.size()+1,9.0f);
                CHECK(InspectWavV1(wav,info)==WavDecodeErrorV1::None);
                CHECK(info.frames==65 && info.numChannels==channels && info.sampleRate==rate);
                CHECK(DecodeWavIntoV1(wav,decoded,&info)==WavDecodeErrorV1::None);
                for(std::size_t n=0;n<expected.size();++n) CHECK(decoded[n]==expected[n]);
                CHECK(decoded.back()==9.0f);
                WavDecodedClipV1 owned;
                CHECK(DecodeWavPcmV1(wav,owned)==WavDecodeErrorV1::None);
                CHECK(owned.samples==expected);
                ValidatedPcmClipV1 token{}; CHECK(owned.Validate(token));
            }
        }
    }
}

void StrictLayoutAndOwnedImport() {
    WavParams p; p.channels=1; p.bits=8; p.payload={0,128,255};
    const auto good=BuildWav(p);
    WavInfoV1 info{};
    CHECK(InspectWavV1(good,info)==WavDecodeErrorV1::None);
    CHECK(WavRequiredFloatsV1(info)==3);
    const auto originalInfo=info;
    auto fixRiffSize=[](std::vector<std::uint8_t>& b) {
        const auto size=static_cast<std::uint32_t>(b.size()-8);
        for(unsigned i=0;i<4;++i) b[4+i]=static_cast<std::uint8_t>(size>>(i*8u));
    };
    auto expect=[&](const std::vector<std::uint8_t>& b,WavDecodeErrorV1 error) {
        WavInfoV1 unchanged=originalInfo;
        std::array<float,3> samples{9,9,9};
        CHECK(InspectWavV1(b,unchanged)==error);
        CHECK(DecodeWavIntoV1(b,samples,&unchanged)==error);
        CHECK((samples==std::array<float,3>{9,9,9}));
        CHECK(unchanged.dataOffset==originalInfo.dataOffset &&
              unchanged.frames==originalInfo.frames && unchanged.sampleRate==originalInfo.sampleRate);
    };
    auto bad=good; bad.pop_back(); fixRiffSize(bad);
    expect(bad,WavDecodeErrorV1::Truncated); // missing required pad, even when RIFF length matches
    bad=good; bad.push_back(0);
    expect(bad,WavDecodeErrorV1::BadChunk);
    bad=good; bad.push_back(0); fixRiffSize(bad);
    expect(bad,WavDecodeErrorV1::Truncated); // incomplete header at end
    bad=good; PutTag(bad,"data"); PutU32LE(bad,2); bad.push_back(0); bad.push_back(0);
    fixRiffSize(bad); expect(bad,WavDecodeErrorV1::BadChunk);
    auto reordered=good;
    std::rotate(reordered.begin()+12,reordered.begin()+36,reordered.end());
    CHECK(InspectWavV1(reordered,info)==WavDecodeErrorV1::None);
    std::array<float,5> extra{9,9,9,9,9};
    CHECK(DecodeWavIntoV1(reordered,extra,&info)==WavDecodeErrorV1::None);
    CHECK(extra[0]==-1.0f && extra[1]==0.0f && extra[2]==127.0f/128.0f &&
          extra[3]==9.0f && extra[4]==9.0f);
    CHECK(InspectWavV1(good,info,{good.size()-1,3})==WavDecodeErrorV1::TooLarge);
    CHECK(InspectWavV1(good,info,{good.size(),2})==WavDecodeErrorV1::TooManyFrames);
    CHECK(InspectWavV1(good,info,{good.size(),3,1})==WavDecodeErrorV1::TooManyChunks);
    CHECK(InspectWavV1(good,info,{good.size(),3,2})==WavDecodeErrorV1::None);
    for(std::size_t cut=0;cut<good.size();++cut) {
        std::array<float,3> untouched{7,7,7};
        CHECK(DecodeWavIntoV1(std::span(good).first(cut),untouched,nullptr)!=WavDecodeErrorV1::None);
        CHECK((untouched==std::array<float,3>{7,7,7}));
    }
    // A caller-owned float array can also serve as byte storage via its
    // object representation. Refuse overlapping input/output transactionally.
    std::vector<float> storage((good.size()+sizeof(float)-1)/sizeof(float),0);
    std::memcpy(storage.data(),good.data(),good.size());
    const auto* asBytes=reinterpret_cast<const std::uint8_t*>(storage.data());
    CHECK(DecodeWavIntoV1({asBytes,good.size()},storage,nullptr)==WavDecodeErrorV1::OverlappingOutput);
    CHECK(std::memcmp(storage.data(),good.data(),good.size())==0);
    WavDecodedClipV1 clip;
    CHECK(DecodeWavPcmV1(good,clip)==WavDecodeErrorV1::None);
    const auto previous=clip.samples;
    CHECK(DecodeWavPcmV1(bad,clip)!=WavDecodeErrorV1::None);
    CHECK(clip.samples==previous);
    CHECK(clip.View().samples.size()==3);
    ValidatedPcmClipV1 token{};
    CHECK(clip.Validate(token));
    MixerV1 mixer; CHECK(mixer.Prepare(48000,1));
    VoiceHandleV1 voice{}; CHECK(mixer.StartValidated(token,{},voice));
    std::array<float,6> mixed{};
    CHECK(mixer.Render(mixed));
    CHECK(mixed[0]==-1.0f && mixed[1]==-1.0f && mixed[4]==127.0f/128.0f);
    CHECK(!mixer.IsActive(voice));
    auto forged=clip.info; forged.dataBytes=0;
    PcmClipViewV1 view{}; CHECK(!WavInfoToClipV1(forged,clip.samples,view));

    const auto base=std::filesystem::temp_directory_path();
    const auto nonce=std::chrono::steady_clock::now().time_since_epoch().count();
    const auto dir=base/("black_echo_wav_test_"+std::to_string(nonce));
    std::error_code ec;
    const bool created=std::filesystem::create_directory(dir,ec);
    CHECK(created && !ec); if(!created || ec) return;
    struct Cleanup {
        std::filesystem::path dir;
        ~Cleanup(){std::error_code e; std::filesystem::remove_all(dir,e);}
    } cleanup{dir};
    const auto path=dir/std::filesystem::path(u8"sample_\u03a9.wav");
    {
        std::ofstream out(path,std::ios::binary);
        out.write(reinterpret_cast<const char*>(good.data()),
                  static_cast<std::streamsize>(good.size()));
        CHECK(static_cast<bool>(out));
    }
    CHECK(LoadWavPcmFileV1(path,clip)==WavDecodeErrorV1::None);
    CHECK(clip.samples==previous);
    CHECK(LoadWavPcmFileV1(path,clip,{good.size()-1,3})==WavDecodeErrorV1::TooLarge);
    CHECK(LoadWavPcmFileV1(dir/"missing.wav",clip)==WavDecodeErrorV1::IoError);
    auto embeddedNull=path.native();
    embeddedNull.push_back(std::filesystem::path::value_type{});
    CHECK(LoadWavPcmFileV1(std::filesystem::path(embeddedNull),clip)==WavDecodeErrorV1::IoError);
    CHECK(clip.samples==previous);
}

} // namespace

int main() {
    ValidDecodeShapes();
    Rejections();
    StrictLayoutAndOwnedImport();
    IndependentIntegerReference();
    std::cout << "checks=" << checks << " failures=" << failures << '\n';
    if (WavErrorStringV1(WavDecodeErrorV1::None) == nullptr) { std::cerr << "null string\n"; return 1; }
    return failures == 0 ? 0 : 1;
}
