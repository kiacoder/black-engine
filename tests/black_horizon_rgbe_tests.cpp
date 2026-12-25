#include "black_horizon_rgbe.h"
#include "black_horizon_environment_asset.h"
#include "black_horizon_rgbe_fixture.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <locale>
#include <span>
#include <string>
#include <vector>

using namespace black::horizon;

int main() {
    unsigned failures=0;
    auto check=[&](bool ok,const char* message) {
        if (!ok) {
            std::cerr<<"FAIL: "<<message<<"\n";
            ++failures;
        }
    };
    const auto fixture=rhi_test::MakeRadianceRleFixture();
    DecodedRadianceHdr decoded;
    std::string error;
    check(DecodeRadianceHdr(fixture,decoded,error),
          "modern RGBE RLE fixture decodes");
    check(error.empty() && decoded.width==16 && decoded.height==8 &&
          decoded.rgb32f.size()==16*8*3u && decoded.cumulativeExposure==1.0,
          "RLE dimensions, metadata, and RGB32F layout");
    if (decoded.rgb32f.size()==16*8*3u) {
        for (std::size_t i=0;i<decoded.rgb32f.size();i+=3) {
            check(std::abs(decoded.rgb32f[i] - 4.015625f)<0.0001f &&
                  std::abs(decoded.rgb32f[i+1]-1.015625f)<0.0001f &&
                  std::abs(decoded.rgb32f[i+2]-0.265625f)<0.0001f,
                  "RGBE exponent conversion and RLE run values");
        }
    }
    check(DecodeRadianceHdr(
        rhi_test::MakeRadianceRleFixture(16,8,
            "EXPOSURE=2\nEXPOSURE=4\nGAMMA=2.2\n"),
        decoded,error),"multiple exposures RGBE header accepted");
    check(decoded.cumulativeExposure==8.0 &&
          std::abs(decoded.rgb32f[0] - 4.015625f/8.0f)<0.00001f,
          "cumulative exposure is divided, gamma metadata ignored");

    // Floating exposure parsing must be strict and independent of locale,
    // including on older WASM libc++ without floating from_chars.
    struct CommaDecimal : std::numpunct<char> {
        char do_decimal_point() const override { return ','; }
        char do_thousands_sep() const override { return '.'; }
        std::string do_grouping() const override { return "\3"; }
    };
    const std::locale previous = std::locale::global(
        std::locale(std::locale::classic(), new CommaDecimal));
    for (const auto& pair : std::array<std::pair<const char*,double>,5>{{
        {"1.25e+1",12.5},{".5",0.5},{"2.",2.0},{"5E-1",0.5},{"001.5",1.5}
    }}) {
        const auto header = std::string("EXPOSURE=") + pair.first + "\n";
        const bool ok = DecodeRadianceHdr(rhi_test::MakeRadianceRleFixture(16,8,header),
                                          decoded,error);
        check(ok && decoded.cumulativeExposure == pair.second &&
            decoded.rgb32f.size()==16*8*3u &&
            std::abs(decoded.rgb32f[0]-4.015625f/pair.second)<0.00001,
            "positive decimal/scientific exposure is locale-independent");
    }
    std::locale::global(previous);

    // All eight valid orientation combinations: 2 choices for primary
    // axis, 2 for that axis sign and 2 for other axis sign.
    constexpr std::array<const char*,8> resolutions={
        "-Y 2 +X 2", "-Y 2 -X 2", "+Y 2 +X 2", "+Y 2 -X 2",
        "+X 2 -Y 2", "+X 2 +Y 2", "-X 2 -Y 2", "-X 2 +Y 2"
    };
    constexpr std::array<std::uint8_t,4> encodedExponent={129,130,130,131};
    constexpr std::array<std::uint8_t,4> encodedRed={128,128,192,128};
    for (auto resolution:resolutions) {
        const auto text=std::string_view(resolution);
        const bool majorY=text[1]=='Y';
        const char majorSign=text[0];
        const char minorSign=text[5];
        std::array<std::array<std::uint8_t,4>,4> filePixels{};
        for (std::uint32_t major=0;major<2;++major) {
            for (std::uint32_t minor=0;minor<2;++minor) {
                const auto majorIndex= (majorY ? majorSign=='-' : majorSign=='+')
                    ? major : 1u-major;
                const auto minorIndex= (majorY ? minorSign=='+' : minorSign=='-')
                    ? minor : 1u-minor;
                const auto x=majorY?minorIndex:majorIndex;
                const auto y=majorY?majorIndex:minorIndex;
                const auto canonicalIndex=y*2+x;
                filePixels[major*2+minor]={
                    encodedRed[canonicalIndex], 0, 0,
                    encodedExponent[canonicalIndex]
                };
            }
        }
        const auto raw=rhi_test::MakeRadianceFlatFixture(text,filePixels);
        check(DecodeRadianceHdr(raw,decoded,error),
              "flat RGBE orientation decodes");
        if (decoded.width==2 && decoded.height==2 &&
            decoded.rgb32f.size()==12) {
            const float values[4]={1.00390625f,2.0078125f,
                                   3.0078125f,4.015625f};
            for (std::uint32_t i=0;i<4;++i)
                check(std::abs(decoded.rgb32f[i*3]-values[i])<0.00001f,
                      "axis order/flip maps to canonical top-left RGB");
        }
    }

    // Mixed run + literal packets: RLE channels need not be pure runs.
    {
        auto mixed=rhi_test::MakeRadianceRleFixture();
        const std::string header="#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 8 +X 16\n";
        const std::size_t start=header.size()+4;
        mixed.erase(mixed.begin()+start,mixed.begin()+start+2);
        const std::array<std::uint8_t,6> split={3,128,129,130,141,128};
        mixed.insert(mixed.begin()+start,split.begin(),split.end());
        check(DecodeRadianceHdr(mixed,decoded,error),
              "mixed literal and run-length channels decode");
        if (decoded.rgb32f.size()>=16*8*3u)
            check(decoded.rgb32f[0]<decoded.rgb32f[3] &&
                  decoded.rgb32f[3]<decoded.rgb32f[6] &&
                  std::abs(decoded.rgb32f[9]-decoded.rgb32f[0])<0.00001f,
                  "mixed packet order preserved within scanline");
    }

    auto rejects=[&](std::vector<std::uint8_t> bytes,const char* message) {
        DecodedRadianceHdr result;
        std::string why;
        const bool accepted=DecodeRadianceHdr(bytes,result,why);
        check(!accepted && !why.empty() && result.rgb32f.empty(),message);
    };
    rejects({},"empty input rejected");
    rejects({'h','d','r','\n'},"missing magic rejected");
    {
        const std::string noFormat="#?RADIANCE\n\n-Y 1 +X 1\n";
        rejects({noFormat.begin(),noFormat.end()},"missing format rejected");
        const std::string badFormat=
            "#?RADIANCE\nFORMAT=32-bit_rle_xyze\n\n-Y 1 +X 1\n";
        rejects({badFormat.begin(),badFormat.end()},"XYZE color data rejected");
        const std::string duplicate=
            "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n"
            "FORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 1\n";
        rejects({duplicate.begin(),duplicate.end()},"duplicate format rejected");
    }
    rejects(rhi_test::MakeRadianceRleFixture(16,8,"EXPOSURE=0\n"),
            "zero exposure rejected");
    rejects(rhi_test::MakeRadianceRleFixture(16,8,"EXPOSURE=-2\n"),
            "negative exposure rejected");
    rejects(rhi_test::MakeRadianceRleFixture(16,8,"EXPOSURE=NaN\n"),
            "NaN exposure rejected");
    for (const char* token : {"+2"," 2","2 ","2e","2e+","1,5","0x1p0",
                               "1e309","1e-9999","2junk",".","inf"}) {
        const auto header = std::string("EXPOSURE=") + token + "\n";
        rejects(rhi_test::MakeRadianceRleFixture(16,8,header),
                "malformed or out-of-range exposure rejected");
    }
    rejects(rhi_test::MakeRadianceRleFixture(16,8,"EXPOSURE=1e200\nEXPOSURE=1e200\n"),
            "cumulative exposure overflow rejected");
    rejects(rhi_test::MakeRadianceRleFixture(16,8,"PRIMARIES=bad\n"),
            "unsupported color primaries rejected");
    rejects(rhi_test::MakeRadianceRleFixture(16,8,"COLORCORR=1 2 3\n"),
            "unsupported color correction rejected");
    {
        auto bad=fixture;
        bad.pop_back();
        rejects(bad,"truncated RLE scanline rejected");
        bad=fixture;
        bad.push_back(9);
        rejects(bad,"trailing bytes rejected");
        bad=fixture;
        const std::string header="#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 8 +X 16\n";
        bad[header.size()+3]=15;
        rejects(bad,"wrong declared scanline width rejected");
        bad=fixture;
        bad[header.size()+4]=128;
        rejects(bad,"zero-length RLE packet rejected");
        bad=fixture;
        bad[header.size()+4]=255;
        rejects(bad,"RLE run crossing scanline boundary rejected");
        bad=fixture;
        bad[header.size()+4]=20;
        rejects(bad,"RLE literal crossing scanline boundary rejected");
    }
    {
        const std::array<std::array<std::uint8_t,4>,1> sentinel={{
            {1,1,1,3}
        }};
        rejects(rhi_test::MakeRadianceFlatFixture(
            "-Y 1 +X 1",sentinel),"old sentinel run rejected");
    }

    // Real binary .hdr file, exercising filesystem read boundaries.
    const auto path=std::filesystem::temp_directory_path()/
        ("black_horizon_rgbe_"+std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count())+".hdr");
    {
        std::ofstream file(path,std::ios::binary);
        file.write(reinterpret_cast<const char*>(fixture.data()),
                   static_cast<std::streamsize>(fixture.size()));
        check(file.good(),"real HDR fixture written to disk");
    }
    DecodedRadianceHdr fromFile;
    check(LoadRadianceHdrFile(path,fromFile,error),
          "real Radiance .hdr file decoded via filesystem API");
    check(fromFile.width==16 && fromFile.height==8 &&
          fromFile.rgb32f.size()==16*8*3u &&
          std::abs(fromFile.rgb32f[0]-4.015625f)<0.00001f,
          "disk decoded RGB32F matches expected RGBE radiance");
    std::error_code ec;
    std::filesystem::remove(path,ec);
    check(!ec,"temporary HDR fixture cleanup");

    PreparedHdrCube prepared;
    check(PrepareHdrCubeFromEquirectangular(
        fromFile.rgb32f,fromFile.width,fromFile.height,64,2,
        prepared,error),"file-decoded panorama converts to GPU Cube staging");
    check(prepared.slices.size()==12 && !prepared.bytes.empty(),
          "real .hdr file produces 12 GPU upload slices");

    if (failures) std::cerr<<"H0.2C.3A RGBE decode failures: "<<failures<<"\n";
    else std::cout<<"H0.2C.3A RGBE: RLE, literal, all 8 orientations, "
        "EXPOSURE, strict failures, disk file, cube preparation verified\n";
    return failures?1:0;
}
