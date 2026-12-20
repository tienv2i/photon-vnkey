// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>

extern "C" std::size_t pv_compose(const char*, std::size_t, std::uint32_t, char*, std::size_t);

namespace photon {
    constexpr std::size_t maxKeys = 64;

    struct Options {
        bool vni;
        bool freeTone;
        bool modern;
        int  wMode;
        bool brackets;
        bool toneFirst;
        bool autoRestore;

        // Keep the bit layout in sync with bamboo-rs/src/lib.rs.
        unsigned flags(bool raw) const {
            unsigned w = wMode == 1 ? 8 : wMode == 2 ? 16 : 0;
            return (vni ? 1 : 0) | (freeTone ? 0 : 2) | (modern ? 0 : 4) | w | (brackets ? 32 : 0) | (toneFirst ? 64 : 0) | (autoRestore ? 128 : 0) | (raw ? 256 : 0);
        }
    };
}
