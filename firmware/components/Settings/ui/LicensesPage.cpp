#include "LicensesPage.hpp"

#include "app_fonts.hpp"
#include "round_ui.hpp"

namespace esp_brookesia::apps {

/* A label has to lay out all of its text for each change, so a long license is cut into pieces */
static constexpr size_t PIECE = 1500;

const void *LicensesPage::icon() const
{
    return LV_SYMBOL_FILE;
}

std::string LicensesPage::summary() const
{
    return "Software, fonts and more";
}

void LicensesPage::open(lv_obj_t *root)
{
    _root = root;
    lv_obj_t *note = round_ui::create_note(pushColumn());
    lv_label_set_text(note, "Looking for licenses...");
    _request = std::make_shared<int>(0);
    licenses::find([this, request = std::weak_ptr<int>(_request)](std::vector<licenses::Entry> entries) {
        if (request.lock()) {
            _entries = std::move(entries);
            showTypes();
        }
    });
}

void LicensesPage::close()
{
    // The objects go with the page
    _request.reset();
    _columns.clear();
    _entries.clear();
    _root = nullptr;
}

bool LicensesPage::back()
{
    if (_columns.size() <= 1) {
        return false;
    }
    _request.reset();
    lv_obj_delete(_columns.back());
    _columns.pop_back();
    lv_obj_remove_flag(_columns.back(), LV_OBJ_FLAG_HIDDEN);
    return true;
}

void LicensesPage::dial(int steps)
{
    round_ui::scroll_column(_columns.back(), steps);
}

lv_obj_t *LicensesPage::pushColumn()
{
    lv_obj_t *column = round_ui::create_column(_root);
    lv_obj_move_to_index(column, _columns.size());      // Below the title
    if (!_columns.empty()) {
        lv_obj_add_flag(_columns.back(), LV_OBJ_FLAG_HIDDEN);
    }
    _columns.push_back(column);
    return column;
}

static size_t index_of(lv_event_t *e)
{
    return reinterpret_cast<size_t>(lv_obj_get_user_data(lv_event_get_current_target_obj(e)));
}

void LicensesPage::showTypes()
{
    lv_obj_t *column = _columns.front();
    lv_obj_clean(column);
    if (_entries.empty()) {
        lv_label_set_text(round_ui::create_note(column), "No licenses are installed.");
        return;
    }
    for (size_t first = 0, next; first < _entries.size(); first = next) {
        for (next = first; next < _entries.size() && _entries[next].type == _entries[first].type; next++) {
        }
        const std::string count = std::to_string(next - first);
        round_ui::Row row = round_ui::create_row(column, nullptr, _entries[first].type.c_str(), count.c_str(), true);
        lv_obj_set_user_data(row.obj, reinterpret_cast<void *>(first));
        lv_obj_add_event_cb(row.obj, [](lv_event_t *e) {
            static_cast<LicensesPage *>(lv_event_get_user_data(e))->openType(index_of(e));
        }, LV_EVENT_CLICKED, this);
    }
}

void LicensesPage::openType(size_t first)
{
    lv_obj_t *column = pushColumn();
    round_ui::create_section(column, _entries[first].type.c_str());
    for (size_t i = first; i < _entries.size() && _entries[i].type == _entries[first].type; i++) {
        const licenses::Entry &entry = _entries[i];
        std::string value = entry.app;
        if (!entry.terms.empty()) {
            value += (value.empty() ? "" : ", ") + entry.terms;
        }
        round_ui::Row row = round_ui::create_row(column, nullptr, entry.name.c_str(), value.c_str(), true);
        lv_obj_set_user_data(row.obj, reinterpret_cast<void *>(i));
        lv_obj_add_event_cb(row.obj, [](lv_event_t *e) {
            static_cast<LicensesPage *>(lv_event_get_user_data(e))->openText(index_of(e));
        }, LV_EVENT_CLICKED, this);
    }
}

void LicensesPage::openText(size_t index)
{
    lv_obj_t *column = pushColumn();
    lv_obj_set_style_pad_row(column, 0, LV_PART_MAIN);
    lv_obj_t *heading = round_ui::create_label(column, app_fonts::get(22), round_ui::COLOR_TEXT);
    lv_obj_set_width(heading, round_ui::CARD_WIDTH - 40);
    lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_margin_bottom(heading, 10, LV_PART_MAIN);
    lv_label_set_text(heading, _entries[index].name.c_str());

    _request = std::make_shared<int>(0);
    licenses::read(_entries[index], [this, column, request = std::weak_ptr<int>(_request)](std::string text) {
        if (!request.lock()) {
            return;
        }
        while (!text.empty()) {
            // Between paragraphs, so that the pieces read as one text
            size_t end = text.size() > PIECE ? text.find("\n\n", PIECE) : std::string::npos;
            end = end == std::string::npos ? text.size() : end;
            lv_obj_t *note = round_ui::create_note(column);
            lv_obj_set_style_margin_bottom(note, lv_font_get_line_height(app_fonts::text()), LV_PART_MAIN);
            lv_label_set_text(note, text.substr(0, end).c_str());
            text.erase(0, end + 2);
        }
    });
}

} // namespace esp_brookesia::apps
