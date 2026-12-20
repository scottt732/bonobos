/*
 * SPDX-FileCopyrightText: 2026 Waveshare
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include "level_ring.hpp"
#include "SettingsPage.hpp"

namespace esp_brookesia::apps {

/**
 * @brief A percentage set on an arc around the screen, by touch or by the dial
 */
class LevelPage: public SettingsPage {
public:
    struct Config {
        const char *title;
        const void *list_icon;
        const LevelRing::Config &level;
    };

    explicit LevelPage(const Config &config);

    const char *title() const override
    {
        return _config.title;
    }
    const void *icon() const override
    {
        return _config.list_icon;
    }
    std::string summary() const override;
    void open(lv_obj_t *root) override;
    void close() override;
    void dial(int steps) override;

private:
    Config _config;
    LevelRing _ring;
};

} // namespace esp_brookesia::apps
