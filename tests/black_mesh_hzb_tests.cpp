#include "black_mesh_hzb.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

namespace {

int failures = 0;

// Keep the independent oracle's index arithmetic wide before multiplication.
// Oracle fixtures fit in size_t even on 32-bit targets.
constexpr std::uint64_t OraclePixelOffset(std::uint32_t row,
                                          std::uint32_t width,
                                          std::uint32_t column = 0u) noexcept {
    return static_cast<std::uint64_t>(row) * width + column;
}

static_assert(OraclePixelOffset(65536u, 65536u, 3u) == 4294967299ULL);

void Check(bool condition, const char* message) {
    if (condition) {
        std::cout << "PASS: " << message << '\n';
    } else {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

} // namespace

int main() {
    using namespace black::mesh;

    std::string error;
    BlackMeshHzbPyramid pyramid;
    std::vector<float> depth(16u, 0.2f);
    const auto built =
        BuildBlackMeshHzbPyramid(depth, 4u, 4u, pyramid, error);
    Check(static_cast<bool>(built) && error.empty() && pyramid.Valid(),
          "4x4 forward-Z pyramid builds");
    Check(pyramid.levels.size() == 3u &&
          pyramid.levels[0].width == 4u &&
          pyramid.levels[0].height == 4u &&
          pyramid.levels[1].width == 2u &&
          pyramid.levels[1].height == 2u &&
          pyramid.levels[2].width == 1u &&
          pyramid.levels[2].height == 1u,
          "power-of-two HZB dimensions reduce to 1x1");
    Check(!pyramid.depths.empty() && pyramid.depths.back() == 0.2f,
          "forward-Z HZB uses maximum-depth reduction");

    BlackMeshHzbRect full{
        0u, 0u, 4u, 4u, 0.8f, 1.0e-5f};
    std::uint32_t selectedLevel = UINT32_MAX;
    Check(TestBlackMeshHzbOcclusion(
              pyramid, full, &selectedLevel) ==
              BlackMeshHzbVisibility::occluded &&
          selectedLevel == 2u,
          "fully covered farther object is conservatively occluded");

    BlackMeshHzbRect equalDepth = full;
    equalDepth.nearestDepth = 0.2f;
    Check(TestBlackMeshHzbOcclusion(pyramid, equalDepth) ==
              BlackMeshHzbVisibility::visible,
          "equal-depth geometry fails open instead of self-occluding");

    BlackMeshHzbRect biased = full;
    biased.depthBias = 0.7f;
    Check(TestBlackMeshHzbOcclusion(pyramid, biased) ==
              BlackMeshHzbVisibility::visible,
          "depth bias makes occlusion harder rather than easier");

    depth[15] = 1.0f; // clear far-plane texel
    BlackMeshHzbPyramid withClear;
    Check(static_cast<bool>(
              BuildBlackMeshHzbPyramid(
                  depth, 4u, 4u, withClear, error)),
          "pyramid with clear-depth texel builds");
    Check(withClear.depths.back() == 1.0f &&
          TestBlackMeshHzbOcclusion(withClear, full) ==
              BlackMeshHzbVisibility::visible,
          "one clear texel poisons coarse occlusion conservatively");

    BlackMeshHzbRect coveredQuarter{
        0u, 0u, 2u, 2u, 0.8f, 1.0e-5f};
    Check(TestBlackMeshHzbOcclusion(
              withClear, coveredQuarter, &selectedLevel) ==
              BlackMeshHzbVisibility::occluded &&
          selectedLevel == 1u,
          "clear texel outside query footprint does not prevent valid occlusion");

    bool thinOcclusion=true, thinFailOpen=true;
    for (bool vertical:{false,true}) {
        const std::uint32_t w=vertical?16u:64u, h=vertical?64u:16u;
        std::vector<float> strip(static_cast<std::size_t>(w)*h,1.0f);
        for(std::uint32_t y=0;y<h;++y)
            for(std::uint32_t x=0;x<w;++x)
                if((vertical?x:y)<4u)strip[static_cast<std::size_t>(y)*w+x]=0.2f;
        BlackMeshHzbPyramid narrow;
        const BlackMeshHzbRect rect{0u,0u,vertical?1u:64u,vertical?64u:1u,0.8f,0.0f};
        if(!BuildBlackMeshHzbPyramid(strip,w,h,narrow,error)) {
            thinOcclusion=false;thinFailOpen=false;continue;
        }
        std::uint32_t narrowLevel=UINT32_MAX;
        thinOcclusion &= TestBlackMeshHzbOcclusion(narrow,rect,&narrowLevel)==
            BlackMeshHzbVisibility::occluded && narrowLevel==2u;
        const auto cols=((rect.maxX-1u)>>narrowLevel)-(rect.minX>>narrowLevel)+1u;
        const auto rows=((rect.maxY-1u)>>narrowLevel)-(rect.minY>>narrowLevel)+1u;
        thinOcclusion &= cols<=16u/rows;
        strip[0]=1.0f;
        if(!BuildBlackMeshHzbPyramid(strip,w,h,narrow,error)) {thinFailOpen=false;continue;}
        thinFailOpen &= TestBlackMeshHzbOcclusion(narrow,rect)==BlackMeshHzbVisibility::visible;
    }
    Check(thinOcclusion,"thin horizontal and vertical covered strips refine to 16 conservative mip cells");
    Check(thinFailOpen,"clear source pixel in either thin strip still fails open");

    std::vector<float> oddDepth(15u, 0.1f);
    oddDepth.back() = 0.9f;
    BlackMeshHzbPyramid odd;
    Check(static_cast<bool>(
              BuildBlackMeshHzbPyramid(
                  oddDepth, 3u, 5u, odd, error)) &&
          odd.Valid() &&
          odd.levels.size() == 4u &&
          odd.levels[0].width == 3u &&
          odd.levels[0].height == 5u &&
          odd.levels[1].width == 2u &&
          odd.levels[1].height == 3u &&
          odd.levels[2].width == 1u &&
          odd.levels[2].height == 2u &&
          odd.levels[3].width == 1u &&
          odd.levels[3].height == 1u &&
          odd.depths.back() == 0.9f,
          "odd HZB extents reduce with edge clamping and preserve maximum depth");

    BlackMeshHzbRect partiallyOffscreen{
        0u, 0u, 5u, 4u, 0.9f, 0.0f};
    Check(TestBlackMeshHzbOcclusion(
              pyramid, partiallyOffscreen) ==
              BlackMeshHzbVisibility::visible,
          "partially off-screen query fails open");

    const auto preservedDepths = pyramid.depths;
    const auto preservedLevels = pyramid.levels;
    std::vector<float> invalidDepth(16u, 0.2f);
    invalidDepth[7] =
        (std::numeric_limits<float>::quiet_NaN)();
    const auto invalidBuild =
        BuildBlackMeshHzbPyramid(
            invalidDepth, 4u, 4u, pyramid, error);
    Check(!invalidBuild &&
          invalidBuild.error == BlackMeshHzbError::invalidDepth &&
          pyramid.depths == preservedDepths &&
          pyramid.levels.size() == preservedLevels.size(),
          "invalid depth input is rejected transactionally");

    BlackMeshHzbPyramid historyPyramid;
    std::vector<float> historyDepth(16u, 0.2f);
    Check(static_cast<bool>(
              BuildBlackMeshHzbPyramid(
                  historyDepth, 4u, 4u,
                  historyPyramid, error)),
          "temporal history fixture builds");

    BlackMeshHzbHistory history;
    Check(history.Publish(
              std::move(historyPyramid), 7u, 42u) &&
          history.Valid() &&
          history.CanUse(7u, 4u, 4u) &&
          !history.CanUse(7u, 3u, 4u),
          "temporal HZB history validates camera epoch and viewport");
    Check(history.Test(7u, 4u, 4u, full) ==
              BlackMeshHzbVisibility::occluded,
          "matching camera epoch may consume previous HZB");
    Check(history.Test(7u, 8u, 8u, full) ==
              BlackMeshHzbVisibility::visible,
          "viewport resize invalidates occlusion fail-open");
    Check(history.Test(8u, 4u, 4u, full) ==
              BlackMeshHzbVisibility::visible,
          "camera cut epoch mismatch invalidates occlusion fail-open");
    history.Invalidate();
    Check(!history.Valid() &&
          history.Test(7u, 4u, 4u, full) ==
              BlackMeshHzbVisibility::visible,
          "explicit temporal invalidation disables occlusion");

    // Independent source-pixel oracle, deterministic and bounded: every mip
    // texel must equal the maximum over its original source footprint, and
    // an occluded query must be occluded at full resolution as well.
    std::uint32_t seed = 0x4b1acafeu;
    auto random = [&]() {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 8u;
    };
    bool mipOracle = true, queryOracle = true;
    unsigned queries = 0, occluded = 0;
    for (std::uint32_t h = 1; h <= 19; h += 2) {
        for (std::uint32_t w = 1; w <= 21; w += 2) {
            std::vector<float> input(static_cast<std::size_t>(OraclePixelOffset(h, w)));
            for (float& value : input)
                value = static_cast<float>(random() % 33u) / 32.0f;
            BlackMeshHzbPyramid candidate;
            if (!BuildBlackMeshHzbPyramid(input, w, h, candidate, error) ||
                !candidate.Valid()) {
                mipOracle = false;
                continue;
            }
            std::uint32_t scale = 1;
            for (const auto& level : candidate.levels) {
                for (std::uint32_t y = 0; y < level.height; ++y) {
                    for (std::uint32_t x = 0; x < level.width; ++x) {
                        float expected = 0.0f;
                        for (std::uint32_t sy = y * scale; sy < (std::min)(h, (y + 1) * scale); ++sy)
                            for (std::uint32_t sx = x * scale; sx < (std::min)(w, (x + 1) * scale); ++sx)
                                expected = (std::max)(expected, input[static_cast<std::size_t>(OraclePixelOffset(sy, w, sx))]);
                        if (candidate.depths[static_cast<std::size_t>(level.offset + OraclePixelOffset(y, level.width, x))] != expected)
                            mipOracle = false;
                    }
                }
                scale *= 2;
            }
            for (unsigned n = 0; n < 64; ++n) {
                BlackMeshHzbRect rect{};
                rect.minX = random() % w;
                rect.minY = random() % h;
                rect.maxX = rect.minX + 1 + random() % (w - rect.minX);
                rect.maxY = rect.minY + 1 + random() % (h - rect.minY);
                rect.nearestDepth = static_cast<float>(random() % 33u) / 32.0f;
                rect.depthBias = 1.0f / 1024.0f;
                float farthest = 0;
                for (auto y = rect.minY; y < rect.maxY; ++y)
                    for (auto x = rect.minX; x < rect.maxX; ++x)
                        farthest = (std::max)(farthest, input[static_cast<std::size_t>(OraclePixelOffset(y, w, x))]);
                ++queries;
                std::uint32_t chosen=0;
                const auto verdict=TestBlackMeshHzbOcclusion(candidate,rect,&chosen);
                const auto sx=rect.maxX-rect.minX,sy=rect.maxY-rect.minY;
                if((std::max)(sx,sy)/(std::min)(sx,sy)>=4u) {
                    const auto columns=((rect.maxX-1u)>>chosen)-(rect.minX>>chosen)+1u;
                    const auto rows=((rect.maxY-1u)>>chosen)-(rect.minY>>chosen)+1u;
                    if(columns>16u/rows)queryOracle=false;
                }
                if (verdict == BlackMeshHzbVisibility::occluded) {
                    ++occluded;
                    if (!(farthest + rect.depthBias < rect.nearestDepth)) queryOracle = false;
                }
            }
        }
    }
    Check(mipOracle, "110 odd-sized pyramids match independent source-pixel max oracle");
    Check(queryOracle && queries == 7040u && occluded > 0u,
          "7040 bounded queries never falsely occlude versus full-resolution oracle");

    // Adversarial alternating 4-pixel occluder strips and 12-pixel clear
    // gaps, tested in both orientations. Compare the previous square-mip
    // policy to the new bounded cover and independent full-resolution truth.
    std::uint32_t stripSeed=0x92be643du;
    const auto stripRandom=[&]() {
        stripSeed=stripSeed*1664525u+1013904223u;return stripSeed>>8u;
    };
    unsigned stripQueries=0,truth=0,legacyHits=0,refinedHits=0;
    unsigned falseOcclusions=0,oldHitsLost=0,maxCells=0;
    for(bool vertical:{false,true}) {
        constexpr std::uint32_t w=128u,h=128u;
        std::vector<float> strip(static_cast<std::size_t>(w)*h,1.0f);
        for(std::uint32_t y=0;y<h;++y)
            for(std::uint32_t x=0;x<w;++x)
                if((vertical?x:y)%16u<4u)strip[static_cast<std::size_t>(OraclePixelOffset(y,w,x))]=0.2f;
        BlackMeshHzbPyramid stripes;
        if(!BuildBlackMeshHzbPyramid(strip,w,h,stripes,error))continue;
        for(unsigned i=0;i<10000;++i) {
            const auto thin=1u+stripRandom()%4u;
            const auto longside=4u*thin+stripRandom()%(129u-4u*thin);
            const auto rw=vertical?thin:longside,rh=vertical?longside:thin;
            const auto x=stripRandom()%(w-rw+1u),y=stripRandom()%(h-rh+1u);
            const BlackMeshHzbRect r{x,y,x+rw,y+rh,0.8f,0.0f};
            float fullMax=0.0f;
            for(auto yy=y;yy<r.maxY;++yy)
                for(auto xx=x;xx<r.maxX;++xx)
                    fullMax=(std::max)(fullMax,strip[static_cast<std::size_t>(OraclePixelOffset(yy,w,xx))]);
            const bool exact=fullMax<r.nearestDepth;
            std::uint32_t legacy=0u,footprint=longside;
            while(footprint>1u&&legacy+1u<stripes.levels.size()) {
                footprint=(footprint+1u)/2u;++legacy;
            }
            const auto& mip=stripes.levels[legacy];
            float coarseMax=0.0f;
            for(auto yy=y>>legacy;yy<=((r.maxY-1u)>>legacy);++yy)
                for(auto xx=x>>legacy;xx<=((r.maxX-1u)>>legacy);++xx)
                    coarseMax=(std::max)(coarseMax,stripes.depths[
                        static_cast<std::size_t>(mip.offset+OraclePixelOffset(yy,mip.width,xx))]);
            const bool old=coarseMax<r.nearestDepth;
            std::uint32_t refinedLevel=0;
            const bool refined=TestBlackMeshHzbOcclusion(stripes,r,&refinedLevel)==BlackMeshHzbVisibility::occluded;
            const auto cells=(((r.maxX-1u)>>refinedLevel)-(x>>refinedLevel)+1u)*
                             (((r.maxY-1u)>>refinedLevel)-(y>>refinedLevel)+1u);
            ++stripQueries;truth+=exact;legacyHits+=old;refinedHits+=refined;
            falseOcclusions+=refined&&!exact;oldHitsLost+=old&&!refined;maxCells=(std::max)(maxCells,cells);
        }
    }
    std::cout<<"HZB elongated-strip oracle: "<<stripQueries<<" queries, "<<truth<<" truly covered, "
             <<legacyHits<<" legacy occluded, "<<refinedHits<<" refined occluded, "
             <<falseOcclusions<<" false occlusions, "<<oldHitsLost<<" previous hits lost, "
             <<maxCells<<" max cells"<<std::endl;
    Check(stripQueries==20000u&&truth==3182u&&legacyHits==12u&&refinedHits>=1474u&&
          falseOcclusions==0u&&oldHitsLost==0u&&maxCells<=16u,
          "bounded refinement improves deterministic elongated-strip occlusion without unsafe culling");

    std::cout << (failures
        ? "Black-Mesh HZB tests FAILED\n"
        : "Black-Mesh HZB tests passed: conservative forward-Z max pyramid + temporal invalidation\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
