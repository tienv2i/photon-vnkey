// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

namespace photon {
    enum class XClient {
        None,
        Wine,
        WordCraft,
        Wps
    };

    struct XTarget {
        uint32_t window = 0;
        uint8_t  key    = 0;
        bool     system = false;
        XClient  client = XClient::None;

        bool     focused() const;
        bool     erase() const;
    };

    XClient xClient(std::string_view frontend, std::string_view name);
    XTarget focusedTarget(XClient client);
}
