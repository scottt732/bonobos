/*
 * SPDX-FileCopyrightText: 2026 Waveshare
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include "GroupPage.hpp"

namespace esp_brookesia::apps {

/**
 * @brief What the device is and what it runs, and Licenses
 */
class AboutPage: public GroupPage {
public:
    AboutPage();
    const char *title() const override
    {
        return "About";
    }
    const void *icon() const override;
    std::string summary() const override;

protected:
    void fill(lv_obj_t *column) override;
};

} // namespace esp_brookesia::apps
