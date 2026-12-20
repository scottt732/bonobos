#pragma once

#include <memory>
#include <vector>

#include "SettingsPage.hpp"
#include "app_fonts.hpp"
#include "wallpaper.hpp"

namespace esp_brookesia::apps {

/**
 * @brief The wallpaper and the font, each picked from a full-screen preview
 *
 * The dial moves through what is on the memory card, starting with the built-in choice.
 */
class AppearancePage: public SettingsPage {
public:
    const char *title() const override
    {
        return "Appearance";
    }
    const void *icon() const override;
    std::string summary() const override;
    void open(lv_obj_t *root) override;
    void close() override;
    bool back() override;
    void dial(int steps) override;

private:
    enum class Kind {
        Wallpaper,
        Font,
    };

    lv_obj_t *_root = nullptr;
    lv_obj_t *_column = nullptr;
    lv_obj_t *_wallpaper_value = nullptr;
    lv_obj_t *_font_value = nullptr;

    // The open picker
    Kind _kind = Kind::Wallpaper;
    lv_obj_t *_picker = nullptr;
    lv_obj_t *_image = nullptr;
    lv_obj_t *_sample = nullptr;
    lv_obj_t *_sample_number = nullptr;
    lv_obj_t *_message = nullptr;
    lv_obj_t *_name = nullptr;
    lv_obj_t *_button = nullptr;
    lv_obj_t *_dialog = nullptr;
    lv_timer_t *_settle = nullptr;
    std::vector<std::string> _choices;          // The first is empty: the built-in one
    int _index = 0;
    bool _listed = false;
    bool _ready = false;                        // The preview shown is the choice at _index
    std::shared_ptr<int> _request;              // A late answer to an older request is dropped
    lv_image_dsc_t _image_source = {};
    wallpaper::Pixels _pixels;
    std::shared_ptr<app_fonts::Typeface> _typeface;

    std::string chosen() const;
    void refreshRows();
    void openPicker(Kind kind);
    void closePicker();
    void showChoices(std::vector<std::string> found);
    void showName();
    void clearPreview();
    void requestPreview();
    void showWallpaper(wallpaper::Pixels pixels);
    void showFont(std::shared_ptr<app_fonts::Typeface> typeface);
    void showMessage(const char *text);
    void refreshButton();
    void use();

    static void dialog_cb(lv_event_t *e);
};

} // namespace esp_brookesia::apps
