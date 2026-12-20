/*
 * SPDX-FileCopyrightText: 2024-2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include "systems/base/esp_brookesia_base_context.hpp"
#include "assets/esp_brookesia_speaker_assets.h"

namespace esp_brookesia::systems::speaker {

/* Display */
constexpr int STYLESHEET_360_360_DARK_CORE_DISPLAY_BG_COLOR = 0x1A1A1A;
constexpr base::Display::Data STYLESHEET_360_360_DARK_CORE_DISPLAY_DATA = {
    .background = {
        .color = gui::StyleColor::COLOR(STYLESHEET_360_360_DARK_CORE_DISPLAY_BG_COLOR),
        .wallpaper_image_resource = NULL,
    },
    .text = {
        .default_fonts_num = 21,
        .default_fonts = {
            gui::StyleFont::CUSTOM_SIZE(8, &lv_font_montserrat_8),
            gui::StyleFont::CUSTOM_SIZE(10, &lv_font_montserrat_10),
            gui::StyleFont::CUSTOM_SIZE(12, &lv_font_montserrat_12),
            gui::StyleFont::CUSTOM_SIZE(14, &lv_font_montserrat_14),
            gui::StyleFont::CUSTOM_SIZE(16, &lv_font_montserrat_16),
            gui::StyleFont::CUSTOM_SIZE(18, &lv_font_montserrat_18),
            gui::StyleFont::CUSTOM_SIZE(20, &lv_font_montserrat_20),
            gui::StyleFont::CUSTOM_SIZE(22, &lv_font_montserrat_22),
            gui::StyleFont::CUSTOM_SIZE(24, &lv_font_montserrat_24),
            gui::StyleFont::CUSTOM_SIZE(26, &lv_font_montserrat_26),
            gui::StyleFont::CUSTOM_SIZE(28, &lv_font_montserrat_28),
            gui::StyleFont::CUSTOM_SIZE(30, &lv_font_montserrat_30),
            gui::StyleFont::CUSTOM_SIZE(32, &lv_font_montserrat_32),
            gui::StyleFont::CUSTOM_SIZE(34, &lv_font_montserrat_34),
            gui::StyleFont::CUSTOM_SIZE(36, &lv_font_montserrat_36),
            gui::StyleFont::CUSTOM_SIZE(38, &lv_font_montserrat_38),
            gui::StyleFont::CUSTOM_SIZE(40, &lv_font_montserrat_40),
            gui::StyleFont::CUSTOM_SIZE(42, &lv_font_montserrat_42),
            gui::StyleFont::CUSTOM_SIZE(44, &lv_font_montserrat_44),
            gui::StyleFont::CUSTOM_SIZE(46, &lv_font_montserrat_44),
            gui::StyleFont::CUSTOM_SIZE(48, &lv_font_montserrat_44),
        },
    },
    .container = {
        .styles = {
            { .outline_width = 1, .outline_color = gui::StyleColor::COLOR(0xeb3b5a), },
            { .outline_width = 2, .outline_color = gui::StyleColor::COLOR(0xfa8231), },
            { .outline_width = 1, .outline_color = gui::StyleColor::COLOR(0xf7b731), },
            { .outline_width = 2, .outline_color = gui::StyleColor::COLOR(0x20bf6b), },
            { .outline_width = 1, .outline_color = gui::StyleColor::COLOR(0x0fb9b1), },
            { .outline_width = 2, .outline_color = gui::StyleColor::COLOR(0x2d98da), },
        },
    },
};

/* Manager */
constexpr base::Manager::Data STYLESHEET_360_360_DARK_CORE_MANAGER_DATA = {
    .app = {
        .max_running_num = 1,
    },
    .flags = {
        .enable_app_save_snapshot = 0,
    },
};

/* Core */
constexpr const char *STYLESHEET_360_360_DARK_CORE_INFO_DATA_NAME = "360x360 Dark";
constexpr base::Context::Data STYLESHEET_360_360_DARK_CORE_DATA = {
    .name = STYLESHEET_360_360_DARK_CORE_INFO_DATA_NAME,
    .screen_size = gui::StyleSize::RECT(360, 360),
    .display = STYLESHEET_360_360_DARK_CORE_DISPLAY_DATA,
    .manager = STYLESHEET_360_360_DARK_CORE_MANAGER_DATA,
};

} // namespace esp_brookesia::systems::speaker
