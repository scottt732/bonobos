#pragma once

#include <memory>
#include <vector>

#include "SettingsPage.hpp"
#include "assistant.hpp"
#include "wake_word.hpp"

namespace esp_brookesia::apps {

/**
 * @brief Who answers when someone talks to the device, and which wake words make it listen
 */
class VoicePage: public SettingsPage {
public:
    const char *title() const override
    {
        return "Voice";
    }
    const void *icon() const override;
    std::string summary() const override;
    void open(lv_obj_t *root) override;
    void close() override;
    bool back() override;
    void dial(int steps) override;

private:
    struct Choice {
        VoicePage *page;
        wake_word::Word word;
        lv_obj_t *control = nullptr;
        bool wanted = false;                    // What the switch shows. The device may still be getting there.
        bool busy = false;
    };

    lv_obj_t *_root = nullptr;
    lv_obj_t *_column = nullptr;
    lv_obj_t *_status = nullptr;
    lv_obj_t *_assistant = nullptr;             // Row with its name
    lv_obj_t *_assistant_name = nullptr;
    lv_obj_t *_assistant_note = nullptr;
    lv_obj_t *_try = nullptr;
    lv_obj_t *_words = nullptr;                 // Note shown before the words
    lv_obj_t *_error = nullptr;
    lv_timer_t *_timer = nullptr;
    std::vector<lv_obj_t *> _rows;
    std::vector<std::unique_ptr<Choice>> _choices;
    std::shared_ptr<int> _request;              // Gone when the page closed

    lv_obj_t *_list = nullptr;                  // Column with the assistants to choose from, over the other one
    lv_obj_t *_list_note = nullptr;
    std::vector<voice::AssistantOption> _options;       // As shown there
    std::vector<lv_obj_t *> _option_rows;
    std::vector<lv_obj_t *> _marks;

    void request();
    void show(std::vector<wake_word::Word> words);
    void refresh();
    void refreshAssistant();
    void openList();
    void fillList(const std::vector<voice::AssistantOption> &options);
    void mark(const std::string &chosen);
    void apply(Choice &choice);
};

} // namespace esp_brookesia::apps
