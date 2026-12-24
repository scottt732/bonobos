#include "VoicePage.hpp"

#include <cstring>

#include "app_fonts.hpp"
#include "ha_link.hpp"
#include "round_ui.hpp"
#include "voice.hpp"

namespace esp_brookesia::apps {

static constexpr uint32_t REFRESH_MS = 200;
static constexpr int WORTH_SHOWING = 20;        // Percent. Below that it is just the room.

const void *VoicePage::icon() const
{
    return LV_SYMBOL_AUDIO;
}

std::string VoicePage::summary() const
{
    if (!ha_link::is_enabled()) {
        return "Off";
    }
    if (!wake_word::ears()) {
        return "Off";
    }
    const std::string name = voice::assistant_name();
    return name.empty() ? "On" : name;
}

void VoicePage::open(lv_obj_t *root)
{
    voice::assistant_opened();
    _root = root;
    _column = round_ui::create_column(root);
    _status = round_ui::create_note(_column);
    const round_ui::Row assistant = round_ui::create_row(_column, nullptr, "Assistant", " ", true);
    _assistant = assistant.obj;
    _assistant_name = assistant.value;
    lv_obj_add_event_cb(_assistant, [](lv_event_t *e) {
        static_cast<VoicePage *>(lv_event_get_user_data(e))->openList();
    }, LV_EVENT_CLICKED, this);
    _assistant_note = round_ui::create_note(_column);
    round_ui::create_section(_column, "Wake words");
    _error = round_ui::create_note(_column);
    lv_obj_set_style_text_color(_error, lv_color_hex(round_ui::COLOR_DANGER), LV_PART_MAIN);
    lv_obj_add_flag(_error, LV_OBJ_FLAG_HIDDEN);
    _words = round_ui::create_note(_column);
    lv_label_set_text(_words, "Looking for wake words...");
    _try = round_ui::create_button(_column, nullptr, "Try it", false, [](lv_event_t *) { voice::start(); }, nullptr);
    lv_obj_t *note = round_ui::create_note(_column);
    lv_label_set_text(note, "Say a wake word to ask Home Assistant something. Until then, no sound leaves this device.\n\n"
                      "Add your own on the memory card, in the folder wakewords: a microWakeWord model (.tflite) "
                      "and its .json with the same name.");
    _timer = lv_timer_create([](lv_timer_t *timer) {
        static_cast<VoicePage *>(lv_timer_get_user_data(timer))->refresh();
    }, REFRESH_MS, this);
    refresh();
    request();
}

void VoicePage::close()
{
    _request.reset();
    lv_timer_delete(_timer);
    _timer = nullptr;
    _root = _column = _status = _words = _error = _try = nullptr;
    _assistant = _assistant_name = _assistant_note = nullptr;
    _list = _list_note = nullptr;
    _options.clear();
    _option_rows.clear();
    _marks.clear();
    _rows.clear();
    _choices.clear();
}

bool VoicePage::back()
{
    if (!_list) {
        return false;
    }
    lv_obj_delete(_list);
    _list = _list_note = nullptr;
    _options.clear();
    _option_rows.clear();
    _marks.clear();
    lv_obj_remove_flag(_column, LV_OBJ_FLAG_HIDDEN);
    return true;
}

void VoicePage::dial(int steps)
{
    round_ui::scroll_column(_list ? _list : _column, steps);
}

static void set_text(lv_obj_t *label, const std::string &text)
{
    if (text != lv_label_get_text(label)) {
        lv_label_set_text(label, text.c_str());
    }
    lv_obj_set_flag(label, LV_OBJ_FLAG_HIDDEN, text.empty());
}

// What is in the way, or else what went wrong with a change
static void set_note(lv_obj_t *label, const voice::AssistantView &view)
{
    const bool error = view.note.empty();
    set_text(label, error ? view.error : view.note);
    lv_obj_set_style_text_color(label, lv_color_hex(error ? round_ui::COLOR_DANGER : round_ui::COLOR_HINT), LV_PART_MAIN);
}

void VoicePage::refreshAssistant()
{
    if (lv_obj_get_screen(_column) != lv_screen_active()) {
        return;         // Another app is in front, so there is nobody to keep asking for
    }
    const voice::AssistantView view = voice::assistant();
    set_text(_assistant_name, view.name);
    set_note(_assistant_note, view);
    round_ui::set_enabled(_assistant, view.changeable);
    if (!_list) {
        return;
    }
    set_note(_list_note, view);
    if (view.options != _options) {
        fillList(view.options);
    }
    for (lv_obj_t *row : _option_rows) {
        round_ui::set_enabled(row, view.changeable);
    }
    mark(view.chosen);
}

void VoicePage::openList()
{
    if (_list || lv_obj_has_state(_assistant, LV_STATE_DISABLED)) {
        return;
    }
    _list = round_ui::create_column(_root);
    lv_obj_move_to_index(_list, 1);             // Below the title
    lv_obj_add_flag(_column, LV_OBJ_FLAG_HIDDEN);
    round_ui::create_section(_list, "Who answers");
    _list_note = round_ui::create_note(_list);
    lv_label_set_text(round_ui::create_note(_list), "The same one answers every wake word, and Ask. Home Assistant keeps the "
                                                    "choice, so you can change it there too.");
    refreshAssistant();
}

void VoicePage::fillList(const std::vector<voice::AssistantOption> &options)
{
    for (lv_obj_t *row : _option_rows) {
        lv_obj_delete(row);
    }
    _option_rows.clear();
    _marks.clear();
    _options = options;
    int place = lv_obj_get_index(_list_note) + 1;
    for (size_t i = 0; i < _options.size(); i++) {
        const round_ui::Row row = round_ui::create_row(_list, nullptr, _options[i].name.c_str(), _options[i].about.c_str(), true);
        // Its name may be Chinese or have accents, and long ones often differ only at the end
        lv_obj_set_style_text_font(row.title, app_fonts::text(), LV_PART_MAIN);
        lv_obj_set_style_max_height(row.title, 2 * lv_font_get_line_height(app_fonts::text()), LV_PART_MAIN);
        lv_obj_set_style_text_font(row.control, app_fonts::built_in(20), LV_PART_MAIN);
        lv_obj_set_style_text_color(row.control, lv_color_hex(round_ui::COLOR_ACCENT), LV_PART_MAIN);
        lv_label_set_text(row.control, "");
        lv_obj_set_user_data(row.obj, reinterpret_cast<void *>(i));
        lv_obj_add_event_cb(row.obj, [](lv_event_t *e) {
            auto *page = static_cast<VoicePage *>(lv_event_get_user_data(e));
            lv_obj_t *row = lv_event_get_current_target_obj(e);
            if (lv_obj_has_state(row, LV_STATE_DISABLED)) {
                return;
            }
            const std::string &id = page->_options[reinterpret_cast<size_t>(lv_obj_get_user_data(row))].id;
            voice::choose_assistant(id);
            // At once. The rest waits for refresh(), which may replace the row that this is about.
            page->mark(id);
        }, LV_EVENT_CLICKED, this);
        lv_obj_move_to_index(row.obj, place++);
        _option_rows.push_back(row.obj);
        _marks.push_back(row.control);
    }
}

void VoicePage::mark(const std::string &chosen)
{
    for (size_t i = 0; i < _marks.size(); i++) {
        const char *text = _options[i].id == chosen ? LV_SYMBOL_OK : "";
        if (strcmp(lv_label_get_text(_marks[i]), text) != 0) {
            lv_label_set_text(_marks[i], text);
        }
    }
}

void VoicePage::refresh()
{
    std::string text;
    switch (voice::ear()) {
    case voice::Ear::Off:
        text = "No wake word is on.";
        break;
    case voice::Ear::Muted:
        text = "The microphone is off. Swipe down from the top to turn it on.";
        break;
    case voice::Ear::Waiting:
        text = "Paused while something else uses the sound.";
        break;
    case voice::Ear::Listening: {
        const int percent = static_cast<int>(wake_word::closeness() * 100);
        text = percent < WORTH_SHOWING ? "Listening. Say it to try." : "Sounded like it: " + std::to_string(percent) + "%";
        if (const int others = voice::neighbors_count()) {
            text += "\n" + std::to_string(others) + (others == 1 ? " other device listens" : " other devices listen") +
                    " too. The closest one answers.";
        }
        break;
    }
    }
    if (text != lv_label_get_text(_status)) {
        lv_label_set_text(_status, text.c_str());
    }
    round_ui::set_enabled(_try, voice::is_enabled());
    refreshAssistant();
}

void VoicePage::request()
{
    _request = std::make_shared<int>(0);
    wake_word::list([this, request = std::weak_ptr<int>(_request)](std::vector<wake_word::Word> words) {
        if (request.lock()) {
            show(std::move(words));
        }
    });
}

void VoicePage::show(std::vector<wake_word::Word> words)
{
    for (lv_obj_t *row : _rows) {
        lv_obj_delete_async(row);
    }
    _rows.clear();
    _choices.clear();
    lv_obj_set_flag(_words, LV_OBJ_FLAG_HIDDEN, !words.empty());
    lv_label_set_text(_words, "There are no wake words on this device.");
    int place = lv_obj_get_index(_words) + 1;
    for (wake_word::Word &word : words) {
        _choices.push_back(std::make_unique<Choice>(Choice{.page = this, .word = std::move(word)}));
        Choice *choice = _choices.back().get();
        const round_ui::Row row = round_ui::create_switch_row(_column, nullptr, choice->word.name.c_str(), [](lv_event_t *e) {
            auto *choice = static_cast<Choice *>(lv_event_get_user_data(e));
            choice->wanted = lv_obj_has_state(choice->control, LV_STATE_CHECKED);
            lv_obj_add_flag(choice->page->_error, LV_OBJ_FLAG_HIDDEN);
            choice->page->apply(*choice);
        }, choice);
        choice->control = row.control;
        choice->wanted = choice->word.in_use;
        round_ui::set_switch(row.control, choice->wanted);
        lv_obj_move_to_index(row.obj, place++);
        _rows.push_back(row.obj);
    }
}

// The switch answers at once. What it stands for takes a second, and it can be changed again meanwhile.
void VoicePage::apply(Choice &choice)
{
    if (choice.busy || choice.wanted == choice.word.in_use) {
        return;
    }
    choice.busy = true;
    const bool on = choice.wanted;
    wake_word::use(choice.word, on, [this, &choice, on, request = std::weak_ptr<int>(_request)](const char *error) {
        if (!request.lock()) {
            return;
        }
        choice.busy = false;
        if (error) {
            choice.wanted = choice.word.in_use;
            round_ui::set_switch(choice.control, choice.wanted);
            lv_label_set_text(_error, error);
            lv_obj_remove_flag(_error, LV_OBJ_FLAG_HIDDEN);
            return;
        }
        choice.word.in_use = on;
        apply(choice);
    });
}

} // namespace esp_brookesia::apps
