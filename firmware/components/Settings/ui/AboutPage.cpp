/*
 * SPDX-FileCopyrightText: 2026 Waveshare
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <cstdio>
#include "app_fonts.hpp"
#include "esp_app_desc.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_idf_version.h"
#include "board_app.h"
#include "esp_psram.h"
#include "round_ui.hpp"
#include "AboutPage.hpp"
#include "LicensesPage.hpp"

LV_IMG_DECLARE(info);
LV_IMG_DECLARE(logo);

namespace esp_brookesia::apps {

AboutPage::AboutPage()
{
    add(std::make_unique<LicensesPage>());
}

const void *AboutPage::icon() const
{
    return &info;
}

std::string AboutPage::summary() const
{
    return std::string("Version ") + esp_app_get_description()->version;
}

void AboutPage::fill(lv_obj_t *column)
{
    lv_obj_set_style_pad_row(column, 2, LV_PART_MAIN);
    char text[64];

    lv_obj_t *image = lv_image_create(column);
    lv_image_set_src(image, &logo);
    lv_obj_set_style_margin_top(image, 4, LV_PART_MAIN);
    lv_obj_t *name = round_ui::create_label(column, app_fonts::get(28), round_ui::COLOR_TEXT);
    lv_label_set_text(name, "BonobOS");
    lv_obj_set_style_margin_bottom(name, 6, LV_PART_MAIN);

    const esp_app_desc_t *app = esp_app_get_description();
    snprintf(text, sizeof(text), "%s, %s", app->version, app->date);
    round_ui::create_fact(column, "Firmware", text);
    snprintf(text, sizeof(text), "ESP-IDF %s, ESP-Brookesia", esp_get_idf_version());
    round_ui::create_fact(column, "Software", text);
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    uint32_t flash_size = 0;
    esp_flash_get_size(nullptr, &flash_size);
    snprintf(text, sizeof(text), "ESP32-P4 v%d.%d, flash %u MB, PSRAM %u MB", chip.revision / 100, chip.revision % 100,
             (unsigned)(flash_size >> 20), (unsigned)(esp_psram_get_size() >> 20));
    round_ui::create_fact(column, "Device", BOARD_MAKER " " BOARD_MODEL);
    lv_obj_t *last = round_ui::create_fact(column, "Hardware", text);
    lv_obj_set_style_margin_bottom(last, 14, LV_PART_MAIN);     // Before the row
}

} // namespace esp_brookesia::apps
