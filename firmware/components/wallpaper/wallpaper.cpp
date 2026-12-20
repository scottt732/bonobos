#include "wallpaper.hpp"

#include <algorithm>
#include <cstdlib>
#include <sys/stat.h>

#include "board_app.h"
#include "card_files.hpp"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "os_config.hpp"
#include "picture_decoder.h"
#include "src/misc/cache/instance/lv_image_cache.h"

namespace wallpaper {

static const char *TAG = "wallpaper";
static constexpr const char *CONFIG_KEY = "wallpaper";
static constexpr const char *FOLDER = "pictures";
static constexpr int MAX_SIDE = 1400;
static constexpr const char *DEFAULTS[] = {"wallpaper.jpg", "wallpaper.jpeg", "wallpaper.png"};

// All guarded by the LVGL lock
static lv_obj_t *s_screen;
static lv_image_dsc_t s_image;
static Pixels s_pixels;
static std::string s_current;

static void show(const std::string &path, Pixels pixels)
{
    lv_obj_set_style_bg_image_src(s_screen, nullptr, LV_PART_MAIN);
    lv_image_cache_drop(&s_image);
    if (pixels) {
        describe(s_image, pixels);
        lv_obj_set_style_bg_image_src(s_screen, &s_image, LV_PART_MAIN);
    }
    s_pixels = std::move(pixels);
    s_current = path;
}

static std::vector<std::string> defaults()
{
    std::vector<std::string> found;
    card_files::Hold card;
    struct stat info;
    for (const char *path : DEFAULTS) {
        if (card && stat(card_files::full_path(path).c_str(), &info) == 0) {
            found.push_back(path);
        }
    }
    return found;
}

static Pixels decode(const std::string &path)
{
    card_files::Hold card;
    if (!card) {
        return nullptr;
    }
    picture_image_t picture;
    const char *reason;
    picture_decoder_init();
    const esp_err_t err = picture_decode_file(card_files::full_path(path).c_str(), SIZE, MAX_SIDE, &picture, &reason,
    [](void *hold) {
        static_cast<card_files::Hold *>(hold)->release();
    }, &card);
    if (err != ESP_OK) {
        return nullptr;
    }

    Pixels pixels(static_cast<uint16_t *>(heap_caps_aligned_alloc(64, SIZE * SIZE * 2, MALLOC_CAP_SPIRAM)), free);
    if (pixels) {
        // The middle square of the picture fills the screen
        const int side = std::min(picture.width, picture.height);
        picture_resample(&picture, (picture.width - side) / 2, (picture.height - side) / 2, side, side, pixels.get(),
                         SIZE, SIZE);
    }
    picture_image_free(&picture);
    return pixels;
}

static void load_chosen()
{
    std::optional<std::string> chosen = os_config::get(CONFIG_KEY);
    if (!chosen) {
        const auto found = defaults();
        chosen = found.empty() ? "" : found.front();
    }
    Pixels pixels = chosen->empty() ? nullptr : decode(*chosen);
    ESP_LOGI(TAG, "%s", pixels ? chosen->c_str() : "None");
    board_display_lock(-1);
    // Another may have been chosen meanwhile
    if (os_config::get(CONFIG_KEY).value_or(*chosen) == *chosen) {
        show(*chosen, pixels);
    }
    board_display_unlock();
}

void start(lv_obj_t *screen)
{
    s_screen = screen;
    card_files::run_with_card(load_chosen);
}

std::string current()
{
    return s_current;
}

void list(std::function<void(std::vector<std::string>)> done)
{
    card_files::run([done = std::move(done)] {
        std::vector<std::string> found = defaults();
        for (auto &path : card_files::list(FOLDER, {".jpg", ".jpeg", ".png"})) {
            found.push_back(std::move(path));
        }
        board_display_lock(-1);
        done(std::move(found));
        board_display_unlock();
    });
}

void load(const std::string &path, std::function<void(Pixels)> done)
{
    card_files::run([path, done = std::move(done)] {
        Pixels pixels = decode(path);
        board_display_lock(-1);
        done(std::move(pixels));
        board_display_unlock();
    });
}

void use(const std::string &path, Pixels pixels)
{
    os_config::set(CONFIG_KEY, path);
    show(path, std::move(pixels));
}

void describe(lv_image_dsc_t &image, const Pixels &pixels)
{
    image = {};
    image.header.magic = LV_IMAGE_HEADER_MAGIC;
    image.header.cf = LV_COLOR_FORMAT_RGB565;
    image.header.w = SIZE;
    image.header.h = SIZE;
    image.header.stride = SIZE * 2;
    image.data_size = SIZE * SIZE * 2;
    image.data = reinterpret_cast<const uint8_t *>(pixels.get());
}

} // namespace wallpaper
