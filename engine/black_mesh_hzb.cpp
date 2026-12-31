#include "black_mesh_hzb.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <new>
#include <utility>

namespace black::mesh {
namespace {

bool CheckedPixelCount(
    std::uint32_t width,
    std::uint32_t height,
    std::uint64_t& out) noexcept {
    if (width == 0u || height == 0u) return false;
    out = static_cast<std::uint64_t>(width) * height;
    return out <= static_cast<std::uint64_t>(
        (std::numeric_limits<std::size_t>::max)());
}

bool CheckedAdd(
    std::uint64_t a,
    std::uint64_t b,
    std::uint64_t& out) noexcept {
    if (b > (std::numeric_limits<std::uint64_t>::max)() - a)
        return false;
    out = a + b;
    return true;
}

} // namespace

bool BlackMeshHzbPyramid::Valid() const noexcept {
    if (!sourceWidth || !sourceHeight || levels.empty() || depths.empty())
        return false;
    if (levels.front().width != sourceWidth ||
        levels.front().height != sourceHeight ||
        levels.front().offset != 0u)
        return false;

    std::uint64_t expectedOffset = 0u;
    std::uint32_t width = sourceWidth;
    std::uint32_t height = sourceHeight;
    for (const auto& level : levels) {
        if (level.width != width || level.height != height ||
            level.offset != expectedOffset)
            return false;
        std::uint64_t pixels = 0u;
        if (!CheckedPixelCount(width, height, pixels) ||
            !CheckedAdd(expectedOffset, pixels, expectedOffset) ||
            expectedOffset > depths.size())
            return false;
        if (width == 1u && height == 1u) break;
        width = (width + 1u) / 2u;
        height = (height + 1u) / 2u;
    }
    return width == 1u && height == 1u &&
           expectedOffset == depths.size() &&
           levels.back().width == 1u &&
           levels.back().height == 1u;
}

BlackMeshHzbBuildResult BuildBlackMeshHzbPyramid(
    std::span<const float> forwardDepth,
    std::uint32_t width,
    std::uint32_t height,
    BlackMeshHzbPyramid& output,
    std::string& error) {
    BlackMeshHzbBuildResult result;
    std::uint64_t basePixels = 0u;
    if (!CheckedPixelCount(width, height, basePixels)) {
        result.error = BlackMeshHzbError::invalidExtent;
        error = BlackMeshHzbErrorMessage(result.error);
        return result;
    }
    if (forwardDepth.size() != basePixels) {
        result.error = BlackMeshHzbError::sizeMismatch;
        error = BlackMeshHzbErrorMessage(result.error);
        return result;
    }
    for (const float depth : forwardDepth) {
        if (!std::isfinite(depth) || depth < 0.0f || depth > 1.0f) {
            result.error = BlackMeshHzbError::invalidDepth;
            error = BlackMeshHzbErrorMessage(result.error);
            return result;
        }
    }

    BlackMeshHzbPyramid next;
    next.sourceWidth = width;
    next.sourceHeight = height;
    try {
        std::uint64_t totalPixels = 0u;
        std::uint32_t w = width;
        std::uint32_t h = height;
        for (;;) {
            std::uint64_t levelPixels = 0u;
            if (!CheckedPixelCount(w, h, levelPixels) ||
                !CheckedAdd(totalPixels, levelPixels, totalPixels) ||
                totalPixels > static_cast<std::uint64_t>(
                    (std::numeric_limits<std::size_t>::max)())) {
                result.error = BlackMeshHzbError::allocationFailed;
                error = BlackMeshHzbErrorMessage(result.error);
                return result;
            }
            if (w == 1u && h == 1u) break;
            w = (w + 1u) / 2u;
            h = (h + 1u) / 2u;
        }

        next.depths.resize(static_cast<std::size_t>(totalPixels));
        next.levels.reserve(32u);
        std::copy(
            forwardDepth.begin(), forwardDepth.end(),
            next.depths.begin());

        std::uint64_t offset = 0u;
        w = width;
        h = height;
        for (;;) {
            next.levels.push_back({w, h, offset});
            const std::uint64_t currentPixels =
                static_cast<std::uint64_t>(w) * h;
            if (w == 1u && h == 1u) break;

            const std::uint32_t nextWidth = (w + 1u) / 2u;
            const std::uint32_t nextHeight = (h + 1u) / 2u;
            const std::uint64_t nextOffset = offset + currentPixels;
            for (std::uint32_t y = 0; y < nextHeight; ++y) {
                const std::uint32_t y0 = y * 2u;
                const std::uint32_t y1 =
                    (std::min)(y0 + 1u, h - 1u);
                for (std::uint32_t x = 0; x < nextWidth; ++x) {
                    const std::uint32_t x0 = x * 2u;
                    const std::uint32_t x1 =
                        (std::min)(x0 + 1u, w - 1u);
                    const auto at = [&](std::uint32_t sx,
                                        std::uint32_t sy) {
                        return next.depths[
                            static_cast<std::size_t>(
                                offset +
                                static_cast<std::uint64_t>(sy) * w +
                                sx)];
                    };
                    const float maximum = (std::max)(
                        (std::max)(at(x0, y0), at(x1, y0)),
                        (std::max)(at(x0, y1), at(x1, y1)));
                    next.depths[
                        static_cast<std::size_t>(
                            nextOffset +
                            static_cast<std::uint64_t>(y) * nextWidth +
                            x)] = maximum;
                }
            }
            offset = nextOffset;
            w = nextWidth;
            h = nextHeight;
        }
    } catch (const std::bad_alloc&) {
        result.error = BlackMeshHzbError::allocationFailed;
        error = BlackMeshHzbErrorMessage(result.error);
        return result;
    }

    if (!next.Valid()) {
        result.error = BlackMeshHzbError::allocationFailed;
        error = "HZB pyramid internal layout validation failed";
        return result;
    }
    output = std::move(next);
    error.clear();
    return result;
}

BlackMeshHzbVisibility TestBlackMeshHzbOcclusion(
    const BlackMeshHzbPyramid& pyramid,
    const BlackMeshHzbRect& rect,
    std::uint32_t* selectedLevel) noexcept {
    if (selectedLevel) *selectedLevel = 0u;
    if (!pyramid.Valid() ||
        rect.minX >= rect.maxX || rect.minY >= rect.maxY ||
        rect.maxX > pyramid.sourceWidth ||
        rect.maxY > pyramid.sourceHeight ||
        !std::isfinite(rect.nearestDepth) ||
        !std::isfinite(rect.depthBias) ||
        rect.nearestDepth < 0.0f || rect.nearestDepth > 1.0f ||
        rect.depthBias < 0.0f)
        return BlackMeshHzbVisibility::visible;

    const std::uint32_t spanX = rect.maxX - rect.minX;
    const std::uint32_t spanY = rect.maxY - rect.minY;
    const std::uint32_t maximumSpan = (std::max)(spanX, spanY);

    std::uint32_t level = 0u;
    std::uint32_t footprint = maximumSpan;
    while (footprint > 1u && level + 1u < pyramid.levels.size()) {
        footprint = (footprint + 1u) / 2u;
        ++level;
    }
    // A long, thin query can inherit unrelated clear depth from a coarse
    // square mip. Refine only high-aspect queries while the conservative
    // covering rectangle needs at most sixteen cells. Keep ordinary queries
    // on the previous mip policy and avoid overflow in the work-budget test.
    const std::uint32_t minimumSpan = (std::min)(spanX, spanY);
    if (maximumSpan / minimumSpan >= 4u) {
        while (level > 0u) {
            const std::uint32_t fine = level - 1u;
            const std::uint32_t columns = ((rect.maxX - 1u) >> fine) - (rect.minX >> fine) + 1u;
            const std::uint32_t rows = ((rect.maxY - 1u) >> fine) - (rect.minY >> fine) + 1u;
            if (columns > 16u / rows) break;
            level = fine;
        }
    }
    if (selectedLevel) *selectedLevel = level;

    const auto& hzb = pyramid.levels[level];
    const std::uint32_t minX = rect.minX >> level;
    const std::uint32_t minY = rect.minY >> level;
    const std::uint32_t maxX = (rect.maxX - 1u) >> level;
    const std::uint32_t maxY = (rect.maxY - 1u) >> level;
    if (minX >= hzb.width || minY >= hzb.height ||
        maxX >= hzb.width || maxY >= hzb.height)
        return BlackMeshHzbVisibility::visible;

    float farthestOccluder = 0.0f;
    for (std::uint32_t y = minY; y <= maxY; ++y) {
        for (std::uint32_t x = minX; x <= maxX; ++x) {
            const auto index = static_cast<std::size_t>(
                hzb.offset +
                static_cast<std::uint64_t>(y) * hzb.width + x);
            farthestOccluder =
                (std::max)(farthestOccluder, pyramid.depths[index]);
        }
    }

    return farthestOccluder + rect.depthBias < rect.nearestDepth
        ? BlackMeshHzbVisibility::occluded
        : BlackMeshHzbVisibility::visible;
}

bool BlackMeshHzbHistory::Publish(
    BlackMeshHzbPyramid pyramid,
    std::uint64_t cameraEpoch,
    std::uint64_t frameSerial) noexcept {
    if (!pyramid.Valid() || cameraEpoch == 0u || frameSerial == 0u)
        return false;
    pyramid_ = std::move(pyramid);
    cameraEpoch_ = cameraEpoch;
    frameSerial_ = frameSerial;
    valid_ = true;
    return true;
}

void BlackMeshHzbHistory::Invalidate() noexcept {
    valid_ = false;
    cameraEpoch_ = 0u;
    frameSerial_ = 0u;
}

bool BlackMeshHzbHistory::CanUse(
    std::uint64_t cameraEpoch,
    std::uint32_t width,
    std::uint32_t height) const noexcept {
    return valid_ && cameraEpoch != 0u &&
           cameraEpoch == cameraEpoch_ &&
           pyramid_.Valid() &&
           pyramid_.sourceWidth == width &&
           pyramid_.sourceHeight == height;
}

BlackMeshHzbVisibility BlackMeshHzbHistory::Test(
    std::uint64_t cameraEpoch,
    std::uint32_t currentWidth,
    std::uint32_t currentHeight,
    const BlackMeshHzbRect& rect,
    std::uint32_t* selectedLevel) const noexcept {
    if (!CanUse(cameraEpoch, currentWidth, currentHeight)) {
        if (selectedLevel) *selectedLevel = 0u;
        return BlackMeshHzbVisibility::visible;
    }
    return TestBlackMeshHzbOcclusion(
        pyramid_, rect, selectedLevel);
}

const char* BlackMeshHzbErrorMessage(BlackMeshHzbError error) noexcept {
    switch (error) {
    case BlackMeshHzbError::none:
        return "no error";
    case BlackMeshHzbError::invalidExtent:
        return "invalid HZB extent";
    case BlackMeshHzbError::sizeMismatch:
        return "HZB depth sample count does not match extent";
    case BlackMeshHzbError::invalidDepth:
        return "HZB depth contains non-finite or out-of-range forward-Z value";
    case BlackMeshHzbError::allocationFailed:
        return "HZB pyramid allocation failed";
    }
    return "unknown HZB error";
}

} // namespace black::mesh
