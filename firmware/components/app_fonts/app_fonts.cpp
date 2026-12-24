#include "app_fonts.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <map>
#include <sys/stat.h>

#include "board_app.h"
#include "cbin_font.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "flash_files.hpp"
#include "os_config.hpp"
#include "xlinx/icons.hpp"

namespace app_fonts {

static const char *TAG = "app_fonts";
static constexpr const char *CONFIG_KEY = "font";
static constexpr const char *FOLDER = "fonts";
#define FLASH_FOLDER "/flash/fonts"
static constexpr const char *TEXT_FILE = FLASH_FOLDER "/text_20.bin";
static constexpr size_t MAX_FONT_SIZE = 8 * 1024 * 1024;
static constexpr size_t CACHED_GLYPHS = 96, CACHED_ICONS = 24;
static constexpr uint64_t PROVEN_US = 10 * 1000 * 1000;
static constexpr uint32_t TRYING = 0x464F4E54;

static const lv_font_t *s_text = &lv_font_montserrat_20;
static std::shared_ptr<Typeface> s_typeface;
static std::vector<std::string> s_flash_fonts;      // Never changes after start()
// Survives a crash, but not losing power. Says that a font from the card is in use and unproven.
RTC_NOINIT_ATTR static uint32_t s_trying;

const lv_font_t *built_in(int size)
{
    switch (size) {
    case 8: return &lv_font_montserrat_8;
    case 10: return &lv_font_montserrat_10;
    case 12: return &lv_font_montserrat_12;
    case 14: return &lv_font_montserrat_14;
    case 16: return &lv_font_montserrat_16;
    case 18: return &lv_font_montserrat_18;
    case 22: return &lv_font_montserrat_22;
    case 24: return &lv_font_montserrat_24;
    case 26: return &lv_font_montserrat_26;
    case 28: return &lv_font_montserrat_28;
    case 30: return &lv_font_montserrat_30;
    case 32: return &lv_font_montserrat_32;
    case 34: return &lv_font_montserrat_34;
    case 36: return &lv_font_montserrat_36;
    case 38: return &lv_font_montserrat_38;
    case 40: return &lv_font_montserrat_40;
    case 42: return &lv_font_montserrat_42;
    case 44: return &lv_font_montserrat_44;
    default: return &lv_font_montserrat_20;
    }
}

// The built-in ones have little more than ASCII, so what they lack comes from the font for text
static const lv_font_t *with_symbols(int size)
{
    static std::map<const lv_font_t *, lv_font_t> s_copies;     // The originals can't be written to
    const lv_font_t *original = built_in(size);
    if (s_text == &lv_font_montserrat_20) {
        return original;
    }
    const auto [copy, added] = s_copies.try_emplace(original, *original);
    if (added) {
        copy->second.fallback = s_text;
    }
    return &copy->second;
}

const lv_font_t *get(int size)
{
    const lv_font_t *font = s_typeface ? s_typeface->get(size, with_symbols(size)) : nullptr;
    return font ? font : with_symbols(size);
}

const lv_font_t *text()
{
    // Kept apart from get(20), which falls back to a font without Chinese
    const lv_font_t *font = s_typeface ? s_typeface->get(-20, s_text) : nullptr;
    return font ? font : s_text;
}

const lv_font_t *icons(int size)
{
    static std::map<int, lv_font_t *> s_sizes;
    const auto [at, added] = s_sizes.try_emplace(size, nullptr);
    if (!at->second) {
        size_t bytes;
        const uint8_t *data = xlinx::icon_font(&bytes);
        at->second = lv_tiny_ttf_create_data_ex(data, bytes, size, LV_FONT_KERNING_NONE, CACHED_ICONS);
    }
    return at->second ? at->second : built_in(size);
}

static uint32_t be32(const uint8_t *p)
{
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}

// LVGL's reader trusts the file, so check that it has what the reader uses, all inside the file
static bool is_sound(const card_files::Bytes &bytes)
{
    const uint8_t *data = bytes.data.get();
    if (!data || bytes.size < 12) {
        return false;
    }
    const uint32_t kind = be32(data);
    if (kind != 0x00010000 && kind != be32(reinterpret_cast<const uint8_t *>("true")) &&
            kind != be32(reinterpret_cast<const uint8_t *>("OTTO"))) {
        return false;
    }
    const size_t tables = data[4] << 8 | data[5];
    if (12 + tables * 16 > bytes.size) {
        return false;
    }
    int found = 0;
    for (size_t i = 0; i < tables; i++) {
        const uint8_t *table = data + 12 + i * 16;
        const uint64_t offset = be32(table + 8), length = be32(table + 12);
        if (offset + length > bytes.size) {
            return false;
        }
        const std::string name(reinterpret_cast<const char *>(table), 4);
        found += name == "cmap" || name == "head" || name == "hhea" || name == "hmtx" || name == "maxp";
    }
    return found == 5;
}

std::shared_ptr<Typeface> Typeface::create(card_files::Bytes bytes)
{
    if (!is_sound(bytes)) {
        return nullptr;
    }
    std::shared_ptr<Typeface> typeface(new Typeface());
    typeface->_bytes = std::move(bytes);
    const lv_font_t *font = typeface->get(20, built_in(20));
    // Odd measurements would push everything else off the screen
    return font && font->line_height >= 10 && font->line_height <= 60 ? typeface : nullptr;
}

Typeface::~Typeface()
{
    for (auto &[size, font] : _sizes) {
        if (font) {
            lv_tiny_ttf_destroy(font);
        }
    }
}

const lv_font_t *Typeface::get(int size, const lv_font_t *fallback)
{
    auto found = _sizes.find(size);
    if (found == _sizes.end()) {
        lv_font_t *font = lv_tiny_ttf_create_data_ex(_bytes.data.get(), _bytes.size, std::abs(size),
                          LV_FONT_KERNING_NONE, CACHED_GLYPHS);
        if (font) {
            font->fallback = fallback;
        }
        found = _sizes.emplace(size, font).first;
    }
    return found->second;
}

static bool on_flash(const std::string &path)
{
    return path.starts_with("/");
}

// The chip can't map flash beyond 16 MB, where these files are, so fonts are used from PSRAM.
// The calling task's stack must be in internal RAM.
static card_files::Bytes read_flash(const std::string &path)
{
    card_files::Bytes bytes;
    FILE *file = fopen(path.c_str(), "rb");
    if (!file) {
        return bytes;
    }
    struct stat info;
    if (fstat(fileno(file), &info) == 0 && info.st_size > 0) {
        const size_t size = info.st_size;
        std::shared_ptr<uint8_t> data(static_cast<uint8_t *>(heap_caps_malloc(size, MALLOC_CAP_SPIRAM)), free);
        if (data && fread(data.get(), 1, size, file) == size) {
            bytes = {data, size};
        }
    }
    fclose(file);
    return bytes;
}

static void load_text()
{
    static card_files::Bytes bytes = read_flash(TEXT_FILE);
    lv_font_t *font = bytes.data ? cbin_font_create(bytes.data.get()) : nullptr;
    if (!font) {
        ESP_LOGW(TAG, "%s can't be loaded; only plain English text will show", TEXT_FILE);
        return;
    }
    font->fallback = &lv_font_montserrat_20;
    s_text = font;
}

static void list_flash()
{
    DIR *dir = opendir(FLASH_FOLDER);
    if (!dir) {
        return;
    }
    while (const dirent *entry = readdir(dir)) {
        const std::string name = entry->d_name;
        if (name.ends_with(".ttf")) {
            s_flash_fonts.push_back(std::string(FLASH_FOLDER "/") + name);
        }
    }
    closedir(dir);
    std::sort(s_flash_fonts.begin(), s_flash_fonts.end());
}

static bool crashed()
{
    switch (esp_reset_reason()) {
    case ESP_RST_PANIC:
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
        return true;
    default:
        return false;
    }
}

void start()
{
    load_text();
    list_flash();
    const bool failed = s_trying == TRYING && crashed();
    s_trying = 0;
    const std::string path = chosen();
    if (path.empty()) {
        return;
    }
    if (failed) {
        ESP_LOGE(TAG, "The device crashed while starting with %s; back to the built-in font", path.c_str());
        choose("");
        return;
    }

    s_trying = TRYING;
    auto bytes = on_flash(path) ? read_flash(path) : card_files::read(path, MAX_FONT_SIZE);
    board_display_lock(-1);
    s_typeface = Typeface::create(std::move(bytes));
    board_display_unlock();
    if (!s_typeface) {
        // The choice stays, for when the card is back
        ESP_LOGW(TAG, "%s can't be loaded; using the built-in font", path.c_str());
        s_trying = 0;
        return;
    }
    ESP_LOGI(TAG, "Using %s", path.c_str());
    esp_timer_create_args_t args = {};
    args.callback = [](void *) {
        s_trying = 0;
    };
    args.name = "font_proven";
    esp_timer_handle_t timer;
    ESP_ERROR_CHECK(esp_timer_create(&args, &timer));
    ESP_ERROR_CHECK(esp_timer_start_once(timer, PROVEN_US));
}

std::string chosen()
{
    return os_config::get(CONFIG_KEY).value_or("");
}

bool choose(const std::string &path)
{
    return os_config::set(CONFIG_KEY, path);
}

void list(std::function<void(std::vector<std::string>)> done)
{
    card_files::run([done = std::move(done)] {
        auto found = s_flash_fonts;
        for (auto &path : card_files::list(FOLDER, {".ttf", ".otf"})) {
            found.push_back(std::move(path));
        }
        board_display_lock(-1);
        done(std::move(found));
        board_display_unlock();
    });
}

static void finish(card_files::Bytes bytes, const std::function<void(std::shared_ptr<Typeface>)> &done)
{
    board_display_lock(-1);
    done(Typeface::create(std::move(bytes)));
    board_display_unlock();
}

void load(const std::string &path, std::function<void(std::shared_ptr<Typeface>)> done)
{
    if (!on_flash(path)) {
        card_files::run([path, done = std::move(done)] {
            finish(card_files::read(path, MAX_FONT_SIZE), done);
        });
        return;
    }
    flash_files::run([path, done = std::move(done)] {
        finish(read_flash(path), done);
    });
}

} // namespace app_fonts
