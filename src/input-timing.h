// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstddef>

namespace photon {
    class InputTiming {
        std::array<uint64_t, 6> samples_{};
        std::size_t             next_ = 0;

      public:
        void observed(uint64_t elapsedUs) {
            samples_[next_] = std::min<uint64_t>(elapsedUs, 60000);
            next_           = (next_ + 1) % samples_.size();
        }

        uint64_t waitUs(uint64_t fallback) const {
            // Keep headroom for late reports, but let slow samples expire.
            const auto slowest = *std::max_element(samples_.begin(), samples_.end());
            return slowest ? std::clamp<uint64_t>(2 * slowest, 8000, 120000) : fallback;
        }

        void timeout(uint64_t waitedUs) {
            observed(waitedUs);
        }
    };
}
