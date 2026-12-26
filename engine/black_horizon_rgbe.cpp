#include "black_horizon_rgbe.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <limits>
#include <locale>
#include <sstream>
#include <string_view>
#include <utility>

namespace black::horizon {
namespace {

constexpr std::size_t kMaxFileBytes = 64ull << 20;
constexpr std::size_t kMaxHeaderBytes = 16ull << 10;
constexpr std::uint64_t kMaxPixels = 16ull << 20;
constexpr std::uint32_t kMaxDimension = 16384;

bool Fail(std::string& error, const char* why) {
    error = why;
    return false;
}

bool ReadAsciiLine(std::span<const std::uint8_t> bytes,
                   std::size_t& cursor, std::string_view& line) {
    const std::size_t start = cursor;
    while (cursor < bytes.size() && bytes[cursor] != '\n') {
        const auto c = bytes[cursor];
        // Radiance metadata is text; reject binary in its header.
        if (c == 0 || (c < 32 && c != '\r' && c != '\t') || c > 126)
            return false;
        ++cursor;
        if (cursor > kMaxHeaderBytes) return false;
    }
    if (cursor == bytes.size()) return false;
    std::size_t count = cursor - start;
    if (count && bytes[start + count - 1] == '\r') --count;
    line = std::string_view(
        reinterpret_cast<const char*>(bytes.data() + start),count);
    ++cursor; // LF
    return true;
}

bool ReadPositiveSize(std::string_view token, std::uint32_t& out) {
    std::uint32_t v = 0;
    const auto* first = token.data();
    const auto* last = first + token.size();
    if (token.empty()) return false;
    const auto result = std::from_chars(first,last,v);
    if (result.ec != std::errc{} || result.ptr != last ||
        !v || v > kMaxDimension) return false;
    out = v;
    return true;
}

bool ReadPositiveDouble(std::string_view token, double& out) {
    // Single-threaded older libc++ has integer from_chars but no floating
    // overload. Keep the same strict positive decimal grammar on every host:
    // no leading sign/whitespace, locale separator, hex, NaN or suffix.
    std::size_t cursor = 0;
    const auto digits = [&] {
        const auto start = cursor;
        while (cursor < token.size() &&
               token[cursor] >= '0' && token[cursor] <= '9') ++cursor;
        return cursor != start;
    };
    bool hasDigits = digits();
    if (cursor < token.size() && token[cursor] == '.') {
        ++cursor;
        hasDigits = digits() || hasDigits;
    }
    if (!hasDigits) return false;
    if (cursor < token.size() && (token[cursor] == 'e' || token[cursor] == 'E')) {
        ++cursor;
        if (cursor < token.size() && (token[cursor] == '+' || token[cursor] == '-'))
            ++cursor;
        if (!digits()) return false;
    }
    if (cursor != token.size()) return false;

    // Header lines are already bounded to 16 KiB. A per-stream classic
    // locale avoids process-wide locale changes and retains decimal rounding.
    std::istringstream input{std::string(token)};
    input.imbue(std::locale::classic());
    double value = 0.0;
    input >> std::noskipws >> value;
    if (!input || !input.eof() || !std::isfinite(value) || value <= 0.0)
        return false;
    out = value;
    return true;
}

bool ParseResolution(std::string_view line,
                     char& majorAxis, char& minorAxis,
                     char& majorSign, char& minorSign,
                     std::uint32_t& major, std::uint32_t& minor) {
    std::array<std::string_view,4> tok{};
    std::size_t count=0, cursor=0;
    while (cursor<line.size()) {
        while (cursor<line.size() && (line[cursor]==' ' || line[cursor]=='\t'))
            ++cursor;
        if (cursor==line.size()) break;
        const auto begin=cursor;
        while (cursor<line.size() && line[cursor]!=' ' && line[cursor]!='\t')
            ++cursor;
        if (count==tok.size()) return false;
        tok[count++]=line.substr(begin,cursor-begin);
    }
    if (count!=4 || tok[0].size()!=2 || tok[2].size()!=2) return false;
    majorSign=tok[0][0]; minorSign=tok[2][0];
    majorAxis=tok[0][1]; minorAxis=tok[2][1];
    if ((majorSign!='+' && majorSign!='-') ||
        (minorSign!='+' && minorSign!='-') ||
        ((majorAxis!='X' && majorAxis!='Y') ||
         (minorAxis!='X' && minorAxis!='Y')) ||
        majorAxis==minorAxis) return false;
    return ReadPositiveSize(tok[1],major) && ReadPositiveSize(tok[3],minor);
}

bool DecodeRleScanline(std::span<const std::uint8_t> bytes,
                       std::size_t& cursor, std::uint32_t width,
                       std::vector<std::array<std::uint8_t,4>>& scanline) {
    if (bytes.size()-cursor < 4) return false;
    if (bytes[cursor]!=2 || bytes[cursor+1]!=2 ||
        (bytes[cursor+2] & 0x80u) ||
        (static_cast<std::uint32_t>(bytes[cursor+2])<<8 | bytes[cursor+3])!=width)
        return false;
    cursor+=4;
    for (std::uint32_t channel=0;channel<4;++channel) {
        std::uint32_t col=0;
        while (col<width) {
            if (cursor>=bytes.size()) return false;
            const auto token=bytes[cursor++];
            if (token==0 || token==128) return false;
            if (token>128) {
                const std::uint32_t run=token-128;
                if (run>width-col || cursor>=bytes.size()) return false;
                const auto value=bytes[cursor++];
                for (std::uint32_t j=0;j<run;++j)
                    scanline[col++][channel]=value;
            } else {
                const std::uint32_t literal=token;
                if (literal>width-col || bytes.size()-cursor<literal)
                    return false;
                for (std::uint32_t j=0;j<literal;++j)
                    scanline[col++][channel]=bytes[cursor++];
            }
        }
    }
    return true;
}

} // namespace

bool DecodeRadianceHdr(std::span<const std::uint8_t> bytes,
                       DecodedRadianceHdr& out,std::string& error) {
    out = {};
    error.clear();
    if (bytes.empty() || bytes.size()>kMaxFileBytes)
        return Fail(error,"Radiance HDR input is empty or exceeds the 64 MiB limit");

    std::size_t cursor=0;
    std::string_view line;
    if (!ReadAsciiLine(bytes,cursor,line) ||
        (line!="#?RADIANCE" && line!="#?RGBE"))
        return Fail(error,"Radiance HDR requires #?RADIANCE or #?RGBE signature");

    bool hasFormat=false;
    double exposure=1.0;
    bool terminated=false;
    for (unsigned fields=0;fields<1024;++fields) {
        if (!ReadAsciiLine(bytes,cursor,line))
            return Fail(error,"Radiance HDR header is truncated, malformed, or too large");
        if (line.empty()) { terminated=true;break; }
        if (line.starts_with("FORMAT=")) {
            if (hasFormat || line!="FORMAT=32-bit_rle_rgbe")
                return Fail(error,"Only one RGBE FORMAT=32-bit_rle_rgbe field is supported");
            hasFormat=true;
        } else if (line.starts_with("EXPOSURE=")) {
            double value=0;
            if (!ReadPositiveDouble(line.substr(9),value) ||
                !std::isfinite(exposure*value) ||
                exposure*value <= 0.0)
                return Fail(error,"Invalid cumulative Radiance EXPOSURE value");
            exposure *= value;
        } else if (line.starts_with("PRIMARIES=") ||
                   line.starts_with("COLORCORR=")) {
            return Fail(error,"Custom primaries/COLORCORR require unsupported color management");
        }
        // Other metadata, e.g. command comments, GAMMA, VIEW, are retained
        // neither as pixel transformations nor as exposure changes.
    }
    if (!terminated || !hasFormat)
        return Fail(error,"Missing Radiance RGBE format or header terminator");
    char majorAxis=0,minorAxis=0,majorSign=0,minorSign=0;
    std::uint32_t major=0,minor=0;
    if (!ReadAsciiLine(bytes,cursor,line) ||
        !ParseResolution(line,majorAxis,minorAxis,majorSign,minorSign,
                         major,minor))
        return Fail(error,"Invalid Radiance HDR resolution orientation");
    const std::uint32_t width=majorAxis=='X'?major:minor;
    const std::uint32_t height=majorAxis=='Y'?major:minor;
    const std::uint64_t pixels=static_cast<std::uint64_t>(width)*height;
    if (pixels > kMaxPixels)
        return Fail(error,"Radiance HDR would exceed the pixel memory cap");

    const bool modernRle=minor>=8 && minor<=32767 &&
        bytes.size()-cursor>=4 &&
        bytes[cursor]==2 && bytes[cursor+1]==2 &&
        !(bytes[cursor+2] & 0x80u);
    if (modernRle) {
        const auto encodedLength =
            (static_cast<std::uint32_t>(bytes[cursor+2])<<8) | bytes[cursor+3];
        if (encodedLength != minor)
            return Fail(error,"Radiance RLE scanline width does not match resolution");
    } else if (bytes.size()-cursor != pixels*4u) {
        return Fail(error,"Flat Radiance RGBE stream is truncated or has trailing bytes");
    }

    DecodedRadianceHdr image;
    image.width=width;
    image.height=height;
    image.cumulativeExposure=exposure;
    image.rgb32f.resize(static_cast<std::size_t>(pixels)*3u);
    std::vector<std::array<std::uint8_t,4>> scanline(minor);

    for (std::uint32_t lineIndex=0;lineIndex<major;++lineIndex) {
        if (modernRle) {
            if (!DecodeRleScanline(bytes,cursor,minor,scanline))
                return Fail(error,"Invalid or truncated Radiance per-channel RLE scanline");
        } else {
            for (auto& pixel:scanline) {
                if (bytes.size()-cursor<4u)
                    return Fail(error,"Truncated Radiance RGBE pixel");
                for (std::uint32_t channel=0;channel<4;++channel)
                    pixel[channel]=bytes[cursor++];
                // The old sentinel-run encoding must not be misread
                // as actual pixel radiance.
                if (pixel[0]==1 && pixel[1]==1 && pixel[2]==1)
                    return Fail(error,"Old Radiance RGBE sentinel-run compression unsupported");
            }
        }
        for (std::uint32_t col=0;col<minor;++col) {
            // Make the two forward-orientation cases explicit for strict
            // compilers. The original precedence and mapping are unchanged.
            const bool majorForward = (majorSign=='-' && majorAxis=='Y') ||
                                      (majorSign=='+' && majorAxis=='X');
            const bool minorForward = (minorSign=='-' && minorAxis=='Y') ||
                                      (minorSign=='+' && minorAxis=='X');
            const std::uint32_t majorPosition = majorForward
                ? lineIndex : major-1u-lineIndex;
            const std::uint32_t minorPosition = minorForward
                ? col : minor-1u-col;
            const std::uint32_t x=majorAxis=='X'?majorPosition:minorPosition;
            const std::uint32_t y=majorAxis=='Y'?majorPosition:minorPosition;
            const auto& rgbe=scanline[col];
            const std::size_t index=(static_cast<std::size_t>(y)*width+x)*3u;
            if (rgbe[3]==0) {
                for (int ch=0;ch<3;++ch) image.rgb32f[index+ch]=0.0f;
                continue;
            }
            const double scale=std::ldexp(1.0,
                static_cast<int>(rgbe[3])-136) / exposure;
            for (std::uint32_t ch=0;ch<3;++ch) {
                const double linear=(static_cast<double>(rgbe[ch])+0.5)*scale;
                if (!std::isfinite(linear) ||
                    linear>static_cast<double>(std::numeric_limits<float>::max()))
                    return Fail(error,"Decoded RGBE radiance exceeds finite RGB32F range");
                image.rgb32f[index+ch]=static_cast<float>(linear);
            }
        }
    }
    if (cursor!=bytes.size())
        return Fail(error,"Radiance HDR has trailing bytes after final scanline");
    out=std::move(image);
    return true;
}

bool LoadRadianceHdrFile(const std::filesystem::path& file,
                         DecodedRadianceHdr& out,std::string& error) {
    out={};
    error.clear();
    std::ifstream stream(file,std::ios::binary|std::ios::ate);
    if (!stream)
        return Fail(error,"Unable to open Radiance HDR file");
    const auto fileSize=stream.tellg();
    if (fileSize<=0 || static_cast<std::uint64_t>(fileSize)>kMaxFileBytes)
        return Fail(error,"Radiance HDR file is empty or exceeds the 64 MiB cap");
    const auto size=static_cast<std::size_t>(fileSize);
    std::vector<std::uint8_t> bytes(size);
    stream.seekg(0,std::ios::beg);
    if (!stream.read(reinterpret_cast<char*>(bytes.data()),
                     static_cast<std::streamsize>(size)))
        return Fail(error,"Radiance HDR file read failed");
    return DecodeRadianceHdr(bytes,out,error);
}

} // namespace black::horizon
