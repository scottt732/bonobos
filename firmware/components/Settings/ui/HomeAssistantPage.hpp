#pragma once

#include "../home_status.hpp"
#include "GroupPage.hpp"

namespace esp_brookesia::apps {

/**
 * @brief Whether Home Assistant may use this device, how that stands, and Voice
 */
class HomeAssistantPage: public GroupPage {
public:
    static constexpr const char *KEY = "home_assistant";       // In os_config: "off", or else it is on

    /** busy says why an app can't be cut off now, or null */
    explicit HomeAssistantPage(const char *(*busy)());
    const char *title() const override
    {
        return "Home Assistant";
    }
    const void *icon() const override;
    std::string summary() const override;

protected:
    void fill(lv_obj_t *column) override;
    void fillEnd(lv_obj_t *column) override;
    void refresh() override;

private:
    const char *(*_busy)();
    lv_obj_t *_switch = nullptr;
    lv_obj_t *_text = nullptr;
    lv_obj_t *_error = nullptr;
    lv_obj_t *_by_hand = nullptr;       // How to add it where Home Assistant can't find it

    void turn(bool on);
};

} // namespace esp_brookesia::apps
