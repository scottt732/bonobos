#pragma once

#include "GroupPage.hpp"

namespace esp_brookesia::apps {

/**
 * @brief Storage and Update
 */
class SystemPage: public GroupPage {
public:
    SystemPage();
    const char *title() const override
    {
        return "System";
    }
    const void *icon() const override;
    std::string summary() const override;
};

} // namespace esp_brookesia::apps
