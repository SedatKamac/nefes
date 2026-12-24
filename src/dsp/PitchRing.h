// Nefes - open source vocal chain. SPDX-License-Identifier: AGPL-3.0-or-later
//
// Ring buffer addressed by absolute sample time, so no module ever depends on
// where a host block begins.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nefes {

template <class T>
class PitchRing {
public:
    void prepare(std::int64_t minimum)
    {
        std::size_t size = 1;
        while (static_cast<std::int64_t>(size) < minimum) size *= 2;
        data_.assign(size, T {});
        mask_ = size - 1;
    }
    void clear() noexcept { std::fill(data_.begin(), data_.end(), T {}); }
    T& operator[](std::int64_t i) noexcept { return data_[static_cast<std::size_t>(i) & mask_]; }
    const T& operator[](std::int64_t i) const noexcept { return data_[static_cast<std::size_t>(i) & mask_]; }

private:
    std::vector<T> data_ = std::vector<T>(1);
    std::size_t mask_ = 0;
};

} // namespace nefes
