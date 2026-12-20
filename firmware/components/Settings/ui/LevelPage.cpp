/*
 * SPDX-FileCopyrightText: 2026 Waveshare
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <cstdio>
#include "LevelPage.hpp"

namespace esp_brookesia::apps {

LevelPage::LevelPage(const Config &config) :
    _config(config)
{
}

std::string LevelPage::summary() const
{
    char text[8];
    snprintf(text, sizeof(text), "%d%%", _config.level.get());
    return text;
}

void LevelPage::open(lv_obj_t *root)
{
    _ring.create(root, _config.level);
}

void LevelPage::close()
{
    _ring.remove();
}

void LevelPage::dial(int steps)
{
    _ring.turn(steps);
}

} // namespace esp_brookesia::apps
