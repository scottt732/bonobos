#pragma once

#include "SettingsPage.hpp"

namespace esp_brookesia::apps {

/**
 * @brief The firmware version, and the computers that may install updates over Wi-Fi
 *
 * Newer firmware from the internet is offered here and installed after a tap. A new computer can only ask to
 * be allowed while this page is open. Installing is covered by host_link's own screen.
 */
class UpdatePage: public SettingsPage {
public:
    const char *title() const override
    {
        return "Update";
    }
    const void *icon() const override;
    std::string summary() const override;
    void open(lv_obj_t *root) override;
    void close() override;
    bool back() override;
    void dial(int steps) override;
    void pause() override;

private:
    lv_obj_t *_column = nullptr;
    lv_obj_t *_dialog = nullptr;
    lv_timer_t *_timer = nullptr;
    size_t _shown = 0;
    int _revision = -1;

    void refresh();
    void build();
    void build_firmware();
};

} // namespace esp_brookesia::apps
