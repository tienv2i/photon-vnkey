// SPDX-FileCopyrightText: 2026 Photon VNKey contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine.h"
#include <fcitx/addonmanager.h>
class PhotonFactory final : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance *create(fcitx::AddonManager *manager) override {
        return createPhoton(manager->instance());
    }
};
FCITX_ADDON_FACTORY(PhotonFactory)
