#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace black::rhi::detail {

// Emscripten GLsizeiptr/GLintptr travel through a signed wasm32 ABI.
inline bool WebGLBufferSizeValid(std::uint64_t size) noexcept {
    return size != 0 && size <= static_cast<std::uint64_t>((std::numeric_limits<std::int32_t>::max)());
}
inline bool WebGLByteRangeValid(std::uint64_t capacity, std::uint64_t offset,
                                std::uint64_t bytes, const void* data) noexcept {
    return data && bytes != 0 && offset <= capacity && bytes <= capacity - offset;
}

// WebGL2 has no base-instance draw in core. Rebase the four matrix
// attributes to the requested 64-byte record before each run. Refuse a
// complete run if it extends beyond the logical buffer, before narrowing.
inline bool WebGL2InstanceOffset(std::uint64_t capacity, std::uint32_t stride,
                                 std::uint32_t first, std::uint32_t count,
                                 std::uint32_t& byteOffset) noexcept {
    if (!WebGLBufferSizeValid(capacity) || stride!=64 || !count ||
        count>static_cast<std::uint32_t>((std::numeric_limits<std::int32_t>::max)()))return false;
    const auto records=capacity/stride;
    if (first>=records || count>records-first)return false;
    byteOffset=static_cast<std::uint32_t>(static_cast<std::uint64_t>(first)*stride);
    return true;
}

// Native logical index storage is R32_UINT, but WebGL1 only uploads uint16.
// Stage every affected index before touching the live CPU shadow/GPU buffer.
// Refusing a single out-of-range value must leave both completely unchanged.
inline bool PrepareWebGL1IndexPatch(std::span<const std::uint8_t> shadow,
    std::size_t offset, std::span<const std::uint8_t> input,
    std::size_t& firstIndex, std::vector<std::uint16_t>& converted) {
    if (shadow.size()%4 || !WebGLByteRangeValid(shadow.size(),offset,input.size(),input.data()))
        return false;
    const auto first=offset/4, end=offset+input.size(), last=end/4+(end%4!=0);
    std::vector<std::uint16_t> candidate(last-first);
    for (std::size_t i=first;i<last;++i) {
        const auto start=i*4;
        std::uint8_t bytes[4]{};
        std::memcpy(bytes,shadow.data()+start,4);
        const auto lo=(std::max)(start,offset), hi=(std::min)(start+4,end);
        std::memcpy(bytes+(lo-start),input.data()+(lo-offset),hi-lo);
        // R32_UINT in wasm is little-endian; decode explicit bytes for the
        // standalone CPU oracle as well.
        const std::uint32_t index=static_cast<std::uint32_t>(bytes[0]) |
            (static_cast<std::uint32_t>(bytes[1])<<8) |
            (static_cast<std::uint32_t>(bytes[2])<<16) |
            (static_cast<std::uint32_t>(bytes[3])<<24);
        if (index>65535) return false;
        candidate[i-first]=static_cast<std::uint16_t>(index);
    }
    firstIndex=first;
    converted=std::move(candidate);
    return true;
}
} // namespace black::rhi::detail
