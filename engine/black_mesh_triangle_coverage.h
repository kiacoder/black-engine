#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace black::mesh::detail {

// Exact single-visit coverage of the dense source-triangle ID domain.
// The word count uses division before rounding to avoid overflow at UINT32_MAX.
class ExactTriangleCoverage {
public:
    explicit ExactTriangleCoverage(std::uint32_t count)
        : words_(WordCount(count), 0u), count_(count) {}

    static constexpr std::size_t WordCount(std::uint32_t count) noexcept {
        return std::size_t(count / 64u) + (count % 64u != 0u ? 1u : 0u);
    }

    bool Visit(std::uint32_t id) noexcept {
        if (id >= count_) return false;
        // A sorted initial run needs no read-modify-write to the same word.
        // Materialize that prefix once if IDs subsequently arrive out of order.
        if (prefixMode_) {
            if (id < prefix_) return false;
            if (id == prefix_) {
                ++prefix_;
                return true;
            }
            const auto fullWords = std::size_t(prefix_ / 64u);
            std::fill_n(words_.begin(), fullWords, UINT64_MAX);
            const auto tail = prefix_ % 64u;
            if (tail != 0u)
                words_[fullWords] = (std::uint64_t{1} << tail) - 1u;
            prefixMode_ = false;
        }
        auto& word = words_[id / 64u];
        const auto bit = std::uint64_t{1} << (id % 64u);
        if ((word & bit) != 0u) return false;
        word |= bit;
        return true;
    }

    bool Complete() const noexcept {
        if (prefixMode_) return prefix_ == count_;
        const auto fullWords = std::size_t(count_ / 64u);
        for (std::size_t i = 0; i < fullWords; ++i)
            if (words_[i] != UINT64_MAX) return false;
        const auto tail = count_ % 64u;
        return tail == 0u || words_[fullWords] == ((std::uint64_t{1} << tail) - 1u);
    }
    std::size_t StorageBytes() const noexcept {
        return words_.size() * sizeof(std::uint64_t);
    }

private:
    std::vector<std::uint64_t> words_;
    std::uint32_t count_ = 0;
    std::uint32_t prefix_ = 0;
    bool prefixMode_ = true;
};

} // namespace black::mesh::detail
