#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>
#include <type_traits>

namespace black::limits {

// Shared safety ceilings, not hardware capability claims. Different budgets
// retain separate labels even when their numeric ceilings happen to match.
enum class Kind : std::size_t {
    LocalLights, ObjPartitions, StaticParts, StaticVertices, StaticIndices,
    SurfaceDimension, JpegDimension, JpegPixels, JpegEncodedBytes,
    ObjGeometryEntries, Count
};
struct Spec { std::string_view name; std::uint64_t maximum; };
inline constexpr std::array<Spec, static_cast<std::size_t>(Kind::Count)> kSpecs{{
    {"local-lights",65536}, {"obj-partitions",4096}, {"static-parts",4096},
    {"static-vertices",12'000'000}, {"static-indices",12'000'000},
    {"surface-dimension",16384}, {"jpeg-dimension",8192}, {"jpeg-pixels",16ull*1024*1024},
    {"jpeg-encoded-bytes",32ull*1024*1024}, {"obj-geometry-entries",2'000'000}
}};
constexpr Spec Describe(Kind kind) noexcept {
    const auto i=static_cast<std::size_t>(kind);
    return i<kSpecs.size()?kSpecs[i]:Spec{"invalid-kind",0};
}
constexpr std::uint64_t Maximum(Kind kind) noexcept {return Describe(kind).maximum;}
struct LimitExceeded {
    Kind kind{};
    std::uint64_t observed=0;
    std::uint64_t maximum=0;
};
struct Telemetry {
    LimitExceeded largestRejected{};
    std::uint64_t rejections=0;
};
namespace detail {
struct Counter {
    std::atomic<std::uint64_t> rejected{0}, largest{0};
};
inline std::array<Counter,static_cast<std::size_t>(Kind::Count)> counters{};
inline thread_local std::optional<LimitExceeded> lastExceeded;
}
inline LimitExceeded RecordExceeded(Kind kind, std::uint64_t observed) noexcept {
    const auto i=static_cast<std::size_t>(kind);
    const auto maximum=Maximum(kind);
    // Never manufacture a rejection if an in-budget value is passed.
    if (i<detail::counters.size() && observed>maximum) {
        detail::lastExceeded=LimitExceeded{kind,observed,maximum};
        auto& c=detail::counters[i];
        auto previous=c.largest.load(std::memory_order_relaxed);
        while(previous<observed && !c.largest.compare_exchange_weak(previous,observed,
                std::memory_order_relaxed,std::memory_order_relaxed)) {}
        c.rejected.fetch_add(1,std::memory_order_relaxed);
    }
    return {kind,observed,maximum};
}
// Pure in constexpr evaluation; valid runtime calls never touch atomics.
// Rejected runtime calls expose a named structured record and counters.
constexpr bool Within(Kind kind,std::uint64_t observed) noexcept {
    if (static_cast<std::size_t>(kind)>=kSpecs.size()) return false;
    if (observed<=Maximum(kind)) return true;
    if (!std::is_constant_evaluated()) (void)RecordExceeded(kind,observed);
    return false;
}
// Exact most recent budget rejection on this thread. Consume before invoking
// an operation if a client needs to distinguish an unrelated failure.
inline std::optional<LimitExceeded> ConsumeLastExceeded() noexcept {
    const auto result=detail::lastExceeded;
    detail::lastExceeded.reset();
    return result;
}
// Concurrent snapshots are observational rather than transactional; largest is
// monotonic and rejection counts do not allocate, throw, or include asset data.
inline Telemetry Snapshot(Kind kind) noexcept {
    const auto i=static_cast<std::size_t>(kind);
    if(i>=detail::counters.size())return {{kind,0,0},0};
    const auto& c=detail::counters[i];
    return {{kind,c.largest.load(std::memory_order_relaxed),Maximum(kind)},
             c.rejected.load(std::memory_order_relaxed)};
}
constexpr std::uint64_t SaturatingAdd(std::uint64_t a,std::uint64_t b) noexcept {
    const auto max=(std::numeric_limits<std::uint64_t>::max)();
    return b>max-a?max:a+b;
}
} // namespace black::limits
