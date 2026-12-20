#include "AppearancePage.hpp"

#include <algorithm>

#include "card_files.hpp"
#include "esp_system.h"
#include "round_ui.hpp"
#include "src/misc/cache/instance/lv_image_cache.h"

namespace esp_brookesia::apps {

static constexpr uint32_t SETTLE_MS = 200;      // Nothing is read from the card while the dial still turns
static constexpr int NAME_Y = 338;
static constexpr int BUTTON_Y = 378;
static constexpr int SAMPLE_SIZE = 30;
static constexpr int SAMPLE_NUMBER_SIZE = 44;

const void *AppearancePage::icon() const
{
    return LV_SYMBOL_EYE_OPEN;
}

std::string AppearancePage::summary() const
{
    return "Wallpaper and font";
}

static std::string wallpaper_name(const std::string &path)
{
    return path.empty() ? "None" : card_files::display_name(path);
}

static std::string font_name(const std::string &path)
{
    return path.empty() ? "Built-in" : card_files::display_name(path);
}

void AppearancePage::open(lv_obj_t *root)
{
    _root = root;
    _column = round_ui::create_column(root);
    round_ui::Row row = round_ui::create_row(_column, LV_SYMBOL_IMAGE, "Wallpaper", " ", true);
    _wallpaper_value = row.value;
    lv_obj_add_event_cb(row.obj, [](lv_event_t *e) {
        static_cast<AppearancePage *>(lv_event_get_user_data(e))->openPicker(Kind::Wallpaper);
    }, LV_EVENT_CLICKED, this);
    row = round_ui::create_row(_column, LV_SYMBOL_EDIT, "Font", " ", true);
    _font_value = row.value;
    lv_obj_add_event_cb(row.obj, [](lv_event_t *e) {
        static_cast<AppearancePage *>(lv_event_get_user_data(e))->openPicker(Kind::Font);
    }, LV_EVENT_CLICKED, this);
    lv_obj_t *note = round_ui::create_note(_column);
    lv_label_set_text(note, "Add your own on the memory card, in the folders pictures and fonts (.ttf or .otf).");
    refreshRows();
}

void AppearancePage::close()
{
    closePicker();
    _root = _column = _wallpaper_value = _font_value = nullptr;
}

bool AppearancePage::back()
{
    if (_dialog) {
        round_ui::dialog_close(_dialog);
        _dialog = nullptr;
        return true;
    }
    if (_picker) {
        closePicker();
        return true;
    }
    return false;
}

void AppearancePage::dial(int steps)
{
    if (_dialog) {
        return;
    }
    if (!_picker) {
        round_ui::scroll_column(_column, steps);
        return;
    }
    const int index = std::clamp(_index + steps, 0, static_cast<int>(_choices.size()) - 1);
    if (!_listed || index == _index) {
        return;
    }
    _index = index;
    _ready = false;
    _request.reset();
    showName();
    refreshButton();
    lv_timer_reset(_settle);
    lv_timer_resume(_settle);
}

std::string AppearancePage::chosen() const
{
    return _kind == Kind::Wallpaper ? wallpaper::current() : app_fonts::chosen();
}

void AppearancePage::refreshRows()
{
    lv_label_set_text(_wallpaper_value, wallpaper_name(wallpaper::current()).c_str());
    lv_label_set_text(_font_value, font_name(app_fonts::chosen()).c_str());
}

static lv_obj_t *create_line(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int width, int y)
{
    lv_obj_t *label = round_ui::create_label(parent, font, color);
    lv_obj_set_width(label, width);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_text(label, "");
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
    return label;
}

void AppearancePage::openPicker(Kind kind)
{
    if (_picker) {
        return;
    }
    _kind = kind;
    _picker = round_ui::create_plain(_root);
    lv_obj_set_size(_picker, round_ui::SCREEN, round_ui::SCREEN);
    lv_obj_set_style_bg_opa(_picker, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(_picker, lv_color_black(), LV_PART_MAIN);
    lv_obj_add_flag(_picker, LV_OBJ_FLAG_CLICKABLE);        // Covers the rows under it
    lv_obj_move_to_index(_picker, lv_obj_get_index(_column) + 1);     // Below the title

    _image = lv_image_create(_picker);
    lv_obj_center(_image);

    _sample = round_ui::create_label(_picker, app_fonts::get(SAMPLE_SIZE), round_ui::COLOR_TEXT);
    lv_obj_set_width(_sample, 360);
    lv_obj_set_style_text_align(_sample, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_text(_sample, "");
    lv_obj_align(_sample, LV_ALIGN_TOP_MID, 0, 130);
    _sample_number = round_ui::create_label(_picker, app_fonts::get(SAMPLE_NUMBER_SIZE), round_ui::COLOR_ACCENT);
    lv_label_set_text(_sample_number, "");
    lv_obj_align(_sample_number, LV_ALIGN_TOP_MID, 0, 250);

    _message = create_line(_picker, app_fonts::text(), round_ui::COLOR_HINT, 340, 210);

    // Readable over any picture
    _name = create_line(_picker, app_fonts::text(), round_ui::COLOR_TEXT, 290, NAME_Y);
    lv_obj_set_style_max_height(_name, lv_font_get_line_height(app_fonts::text()) + 4, LV_PART_MAIN);
    lv_obj_set_style_bg_color(_name, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_name, LV_OPA_60, LV_PART_MAIN);
    lv_obj_set_style_radius(_name, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(_name, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(_name, 2, LV_PART_MAIN);

    _button = round_ui::create_button(_picker, nullptr, "Use", false, [](lv_event_t *e) {
        static_cast<AppearancePage *>(lv_event_get_user_data(e))->use();
    }, this);
    lv_obj_set_width(_button, 180);
    lv_obj_align(_button, LV_ALIGN_TOP_MID, 0, BUTTON_Y);

    _settle = lv_timer_create([](lv_timer_t *timer) {
        lv_timer_pause(timer);
        static_cast<AppearancePage *>(lv_timer_get_user_data(timer))->requestPreview();
    }, SETTLE_MS, this);
    lv_timer_pause(_settle);

    _choices = {""};
    _index = 0;
    _listed = _ready = false;
    showName();
    refreshButton();
    showMessage("Reading the card...");
    _request = std::make_shared<int>(0);
    auto done = [this, request = std::weak_ptr<int>(_request)](std::vector<std::string> found) {
        if (request.lock()) {
            showChoices(std::move(found));
        }
    };
    if (kind == Kind::Wallpaper) {
        wallpaper::list(done);
    } else {
        app_fonts::list(done);
    }
}

void AppearancePage::closePicker()
{
    if (!_picker) {
        return;
    }
    _request.reset();
    lv_timer_delete(_settle);
    _settle = nullptr;
    if (_dialog) {
        round_ui::dialog_close(_dialog);
        _dialog = nullptr;
    }
    clearPreview();
    lv_obj_delete(_picker);
    _picker = _image = _sample = _sample_number = _message = _name = _button = nullptr;
    _choices.clear();
    refreshRows();
}

void AppearancePage::showChoices(std::vector<std::string> found)
{
    _choices.insert(_choices.end(), found.begin(), found.end());
    const auto now = std::find(_choices.begin(), _choices.end(), chosen());
    _index = now == _choices.end() ? 0 : now - _choices.begin();
    _listed = true;
    showName();
    requestPreview();
}

void AppearancePage::showName()
{
    const std::string &path = _choices[_index];
    std::string text = _kind == Kind::Wallpaper ? wallpaper_name(path) : font_name(path);
    lv_label_set_text(_name, text.c_str());
}

void AppearancePage::clearPreview()
{
    lv_image_set_src(_image, nullptr);
    lv_image_cache_drop(&_image_source);
    _pixels.reset();
    // The labels must let go of the font before it goes
    lv_label_set_text(_sample, "");
    lv_label_set_text(_sample_number, "");
    lv_obj_set_style_text_font(_sample, app_fonts::get(SAMPLE_SIZE), LV_PART_MAIN);
    lv_obj_set_style_text_font(_sample_number, app_fonts::get(SAMPLE_NUMBER_SIZE), LV_PART_MAIN);
    _typeface.reset();
    showMessage("");
}

void AppearancePage::requestPreview()
{
    const std::string path = _choices[_index];
    _request = std::make_shared<int>(0);
    std::weak_ptr<int> request = _request;
    if (_kind == Kind::Wallpaper) {
        if (path.empty()) {
            showWallpaper(nullptr);
            return;
        }
        wallpaper::load(path, [this, request](wallpaper::Pixels pixels) {
            if (request.lock()) {
                showWallpaper(std::move(pixels));
            }
        });
    } else {
        if (path.empty()) {
            showFont(nullptr);
            return;
        }
        // A large font takes a second or two
        clearPreview();
        showMessage("Loading...");
        app_fonts::load(path, [this, request](std::shared_ptr<app_fonts::Typeface> typeface) {
            if (request.lock()) {
                showFont(std::move(typeface));
            }
        });
    }
}

void AppearancePage::showWallpaper(wallpaper::Pixels pixels)
{
    clearPreview();
    _ready = pixels || _choices[_index].empty();
    if (pixels) {
        _pixels = std::move(pixels);
        wallpaper::describe(_image_source, _pixels);
        lv_image_set_src(_image, &_image_source);
    } else if (!_ready) {
        showMessage("This picture can't be shown.");
    } else if (_choices.size() == 1) {
        showMessage("No pictures on the card.");
    }
    refreshButton();
}

void AppearancePage::showFont(std::shared_ptr<app_fonts::Typeface> typeface)
{
    clearPreview();
    const bool built_in = _choices[_index].empty();
    _ready = typeface || built_in;
    if (_ready) {
        const lv_font_t *text = app_fonts::built_in(SAMPLE_SIZE);
        const lv_font_t *number = app_fonts::built_in(SAMPLE_NUMBER_SIZE);
        if (typeface) {
            _typeface = std::move(typeface);
            const lv_font_t *font = _typeface->get(SAMPLE_SIZE, text);
            text = font ? font : text;
            font = _typeface->get(SAMPLE_NUMBER_SIZE, number);
            number = font ? font : number;
        }
        lv_obj_set_style_text_font(_sample, text, LV_PART_MAIN);
        lv_obj_set_style_text_font(_sample_number, number, LV_PART_MAIN);
        lv_label_set_text(_sample, "Coffee maker\nFill to the line");
        lv_label_set_text(_sample_number, "12.5 oz");
    } else {
        showMessage("This font can't be used.");
    }
    refreshButton();
}

void AppearancePage::showMessage(const char *text)
{
    lv_label_set_text(_message, text);
}

void AppearancePage::refreshButton()
{
    const bool in_use = _listed && _choices[_index] == chosen();
    lv_label_set_text(lv_obj_get_child(_button, 0), in_use ? "In use" : "Use");
    round_ui::set_enabled(_button, _ready && !in_use);
}

void AppearancePage::use()
{
    if (!_ready || _dialog) {
        return;
    }
    if (_kind == Kind::Wallpaper) {
        wallpaper::use(_choices[_index], _pixels);
        refreshButton();
        return;
    }
    const std::string body = "The device restarts to use " + font_name(_choices[_index]) + ".";
    _dialog = round_ui::dialog_open("Change font?", body.c_str(), "Restart", false, dialog_cb, this);
}

void AppearancePage::dialog_cb(lv_event_t *e)
{
    auto *page = static_cast<AppearancePage *>(lv_event_get_user_data(e));
    const bool confirmed = round_ui::dialog_confirmed(e);
    round_ui::dialog_close(page->_dialog);
    page->_dialog = nullptr;
    if (!confirmed) {
        return;
    }
    if (app_fonts::choose(page->_choices[page->_index])) {
        esp_restart();
    }
    page->clearPreview();
    page->showMessage("The choice can't be saved.");
}

} // namespace esp_brookesia::apps
