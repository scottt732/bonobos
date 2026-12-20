#include "WakeWordPage.hpp"

#include "round_ui.hpp"
#include "voice.hpp"

namespace esp_brookesia::apps {

static constexpr uint32_t REFRESH_MS = 200;
static constexpr int WORTH_SHOWING = 20;        // Percent. Below that it is just the room.

const void *WakeWordPage::icon() const
{
    return LV_SYMBOL_AUDIO;
}

std::string WakeWordPage::summary() const
{
    return wake_word::ears() ? "On" : "Off";
}

void WakeWordPage::open(lv_obj_t *root)
{
    _column = round_ui::create_column(root);
    _status = round_ui::create_note(_column);
    _error = round_ui::create_note(_column);
    lv_obj_set_style_text_color(_error, lv_color_hex(round_ui::COLOR_DANGER), LV_PART_MAIN);
    lv_obj_add_flag(_error, LV_OBJ_FLAG_HIDDEN);
    _words = round_ui::create_note(_column);
    lv_label_set_text(_words, "Looking for wake words...");
    lv_obj_t *note = round_ui::create_note(_column);
    lv_label_set_text(note, "Say one to ask Home Assistant something. Until then, no sound leaves this device.\n\n"
                      "Add your own on the memory card, in the folder wakewords: a microWakeWord model (.tflite) "
                      "and its .json with the same name.");
    _timer = lv_timer_create([](lv_timer_t *timer) {
        static_cast<WakeWordPage *>(lv_timer_get_user_data(timer))->refresh();
    }, REFRESH_MS, this);
    refresh();
    request();
}

void WakeWordPage::close()
{
    _request.reset();
    lv_timer_delete(_timer);
    _timer = nullptr;
    _column = _status = _words = _error = nullptr;
    _rows.clear();
    _choices.clear();
}

void WakeWordPage::dial(int steps)
{
    round_ui::scroll_column(_column, steps);
}

void WakeWordPage::refresh()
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
}

void WakeWordPage::request()
{
    _request = std::make_shared<int>(0);
    wake_word::list([this, request = std::weak_ptr<int>(_request)](std::vector<wake_word::Word> words) {
        if (request.lock()) {
            show(std::move(words));
        }
    });
}

void WakeWordPage::show(std::vector<wake_word::Word> words)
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
void WakeWordPage::apply(Choice &choice)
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
