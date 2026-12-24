#pragma once

#include "GroupPage.hpp"

namespace esp_brookesia::apps {

/**
 * @brief What most people never need: how the device reaches xlinx
 */
class AdvancedPage: public GroupPage {
public:
    explicit AdvancedPage(const char *(*busy)());
    const char *title() const override
    {
        return "Advanced";
    }
    const void *icon() const override;
    std::string summary() const override;
};

} // namespace esp_brookesia::apps
