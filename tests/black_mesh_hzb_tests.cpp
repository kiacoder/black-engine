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
                if (TestBlackMeshHzbOcclusion(candidate, rect) == BlackMeshHzbVisibility::occluded) {
                    ++occluded;
                    if (!(farthest + rect.depthBias < rect.nearestDepth)) queryOracle = false;
                }
            }
        }
    }
    Check(mipOracle, "110 odd-sized pyramids match independent source-pixel max oracle");
    Check(queryOracle && queries == 7040u && occluded > 0u,
          "7040 bounded queries never falsely occlude versus full-resolution oracle");

    std::cout << (failures
        ? "Black-Mesh HZB tests FAILED\n"
        : "Black-Mesh HZB tests passed: conservative forward-Z max pyramid + temporal invalidation\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
