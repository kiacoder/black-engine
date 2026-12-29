#include "frame_arena.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

namespace {
struct alignas(128) WideValue {
    std::uint64_t words[16]{};
};
}

int main() {
    int failures = 0;
    auto check = [&](bool condition, const char* message) {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            ++failures;
        }
    };

    black::FrameArena arena(32);
    check(arena.UsedBytes() == 0 && arena.CapacityBytes() == 32,
          "initial capacity and offset are reported");
    check(arena.AllocateBytes(0) == nullptr && arena.UsedBytes() == 0,
          "zero-byte allocation returns null without consuming space");
    check(arena.AllocateArray<std::uint32_t>(0) == nullptr && arena.UsedBytes() == 0,
          "zero-count array returns null without consuming space");

    auto* first = static_cast<std::uint8_t*>(arena.AllocateBytes(7, 1));
    check(first != nullptr && reinterpret_cast<std::uintptr_t>(first) % alignof(std::uint8_t) == 0,
          "one-byte alignment is accepted");
    if (first) std::memset(first, 0x3a, 7);

    auto* aligned = static_cast<std::uint8_t*>(arena.AllocateBytes(3, 16));
    check(aligned != nullptr && reinterpret_cast<std::uintptr_t>(aligned) % 16 == 0,
          "requested power-of-two alignment is honored");
    if (aligned) std::memset(aligned, 0x5c, 3);

    check(arena.AllocateBytes(1, 0) == nullptr, "zero alignment is rejected");
    check(arena.AllocateBytes(1, 3) == nullptr, "non-power-of-two alignment is rejected");
    const std::size_t usedBeforeOverflow = arena.UsedBytes();
    check(arena.AllocateBytes((std::numeric_limits<std::size_t>::max)(), 64) == nullptr,
          "overflow-sized allocation is rejected");
    check(arena.UsedBytes() == usedBeforeOverflow, "rejected allocations preserve arena offset");
    check(arena.AllocateArray<WideValue>((std::numeric_limits<std::size_t>::max)()) == nullptr,
          "typed-array multiplication overflow is rejected");

    auto* wide = arena.AllocateArray<WideValue>(2);
    check(wide != nullptr && reinterpret_cast<std::uintptr_t>(wide) % alignof(WideValue) == 0,
          "typed arrays honor over-64-byte element alignment");
    if (wide) {
        wide[0].words[0] = 0x12345678u;
        wide[1].words[15] = 0xabcdefu;
    }
    check(arena.CapacityBytes() >= arena.UsedBytes(), "capacity grows to cover allocations");
    check(first && first[0] == 0x3a && first[6] == 0x3a,
          "growth preserves earlier allocations");
    check(aligned && aligned[0] == 0x5c && aligned[2] == 0x5c,
          "growth preserves later prior allocations");

    const auto capacityBeforeReset = arena.CapacityBytes();
    arena.Reset();
    check(arena.UsedBytes() == 0 && arena.CapacityBytes() == capacityBeforeReset,
          "reset clears offset and retains backing capacity");
    auto* reused = arena.AllocateBytes(16, 64);
    check(reused != nullptr && reinterpret_cast<std::uintptr_t>(reused) % 64 == 0,
          "reset storage can be reused with default alignment");

    // Deterministic large-size rejection: this must fail before attempting a
    // huge allocation and leave the arena in a valid reusable state.
    arena.Reset();
    const std::size_t max = (std::numeric_limits<std::size_t>::max)();
    check(arena.AllocateBytes(max - 63, 64) == nullptr,
          "round-up overflow near SIZE_MAX is rejected");
    check(arena.UsedBytes() == 0, "near-overflow rejection is transactional");

    // A later block allocation must not invalidate pointers from earlier blocks.
    black::FrameArena stableArena(32);
    auto* retained = static_cast<std::uint8_t*>(stableArena.AllocateBytes(24, 8));
    check(retained != nullptr, "first stable block allocation succeeds");
    if (retained) retained[0] = 0x6d;
    auto* forceNextBlock = static_cast<std::uint8_t*>(stableArena.AllocateBytes(64, 16));
    check(forceNextBlock != nullptr && stableArena.CapacityBytes() > 32,
          "oversized request allocates an additional stable block");
    check(retained && retained[0] == 0x6d,
          "adding another block preserves prior allocation pointers and data");

    // Exercise varied alignments, retained pointer contents and reuse over
    // multiple frames. Fixed seed and small allocations keep CI reproducible.
    struct Span { std::uint8_t* data; std::size_t count; std::uint8_t marker; };
    black::FrameArena stress(64);
    std::uint32_t state = 0x61c0ffeeu;
    auto random = [&]() {
        state = state * 1664525u + 1013904223u;
        return state >> 8u;
    };
    bool spanOracle = true;
    for (unsigned frame = 0; frame < 8; ++frame) {
        std::vector<Span> live;
        for (unsigned i = 0; i < 128; ++i) {
            const std::size_t count = 1 + random() % 192;
            const std::size_t alignment = std::size_t{1} << (random() % 8);
            auto* p = static_cast<std::uint8_t*>(stress.AllocateBytes(count, alignment));
            if (!p || reinterpret_cast<std::uintptr_t>(p) % alignment != 0) {
                spanOracle = false;
                break;
            }
            const auto marker = static_cast<std::uint8_t>(i + 1);
            std::memset(p, marker, count);
            live.push_back({p, count, marker});
        }
        for (const auto& allocation : live)
            for (std::size_t i = 0; i < allocation.count; ++i)
                if (allocation.data[i] != allocation.marker) spanOracle = false;
        if (live.size() != 128 || stress.UsedBytes() > stress.CapacityBytes())
            spanOracle = false;
        const auto capacity = stress.CapacityBytes();
        stress.Reset();
        if (stress.UsedBytes() != 0 || stress.CapacityBytes() != capacity) spanOracle = false;
    }
    check(spanOracle, "1024 bounded varied-alignment allocations preserve every live byte across growth and reuse");

    // Transfer a multi-block arena, preserving live allocations and counters;
    // both moving from it and assigning over existing storage must leave the
    // source empty and independently reusable.
    black::FrameArena source(32);
    auto* a = static_cast<std::uint8_t*>(source.AllocateBytes(24, 1));
    auto* b = static_cast<std::uint8_t*>(source.AllocateBytes(80, 1));
    check(a && b, "move fixture allocations succeed");
    if (a) a[23] = 0x71;
    if (b) b[79] = 0x82;
    const auto sourceUsed = source.UsedBytes();
    const auto sourceCapacity = source.CapacityBytes();
    black::FrameArena moved(std::move(source));
    check(moved.UsedBytes() == sourceUsed && moved.CapacityBytes() == sourceCapacity,
          "move construction preserves arena counters");
    check(source.UsedBytes() == 0 && source.CapacityBytes() == 0,
          "move construction leaves source empty");
    auto* sourceReuse = static_cast<std::uint8_t*>(source.AllocateBytes(16, 1));
    check(sourceReuse && source.UsedBytes() == 16 && source.CapacityBytes() == 32,
          "moved-from source reuses its original growth preference without stale counters");
    if (sourceReuse) std::memset(sourceReuse, 0x93, 16);
    check(a && b && a[23] == 0x71 && b[79] == 0x82,
          "move construction preserves live allocation contents independently of source reuse");

    black::FrameArena destination(256);
    check(destination.AllocateBytes(128, 1) != nullptr,
          "move assignment fixture has backing storage to replace");
    destination = std::move(moved);
    check(destination.UsedBytes() == sourceUsed && destination.CapacityBytes() == sourceCapacity,
          "move assignment replaces rather than accumulates counters");
    check(moved.UsedBytes() == 0 && moved.CapacityBytes() == 0,
          "move assignment leaves source empty");
    moved.Reset();
    check(moved.AllocateBytes(8, 1) && moved.UsedBytes() == 8 && moved.CapacityBytes() == 32,
          "move-assigned source supports reset and reuse");
    check(a && b && a[23] == 0x71 && b[79] == 0x82,
          "move assignment preserves live allocation contents");
    auto& self = destination;
    destination = std::move(self);
    check(destination.UsedBytes() == sourceUsed && destination.CapacityBytes() == sourceCapacity
              && a && b && a[23] == 0x71 && b[79] == 0x82,
          "self move assignment preserves destination");
    // The first block has 8 spare bytes, but a transferred cursor must
    // not rewind to that block when the current block is already full.
    check(destination.AllocateBytes(7, 1) && destination.UsedBytes() == sourceUsed + 7
              && destination.CapacityBytes() > sourceCapacity,
          "moved-to allocator continues from its transferred current block");
    destination.Reset();
    check(destination.UsedBytes() == 0 && destination.AllocateBytes(8, 1),
          "moved-to allocator supports reset and reuse");

    check(std::is_nothrow_move_constructible_v<black::FrameArena>
              && std::is_nothrow_move_assignable_v<black::FrameArena>,
          "arena moves remain noexcept");
    std::cout << (failures ? "FrameArena tests FAILED\n" : "FrameArena tests passed\n");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
