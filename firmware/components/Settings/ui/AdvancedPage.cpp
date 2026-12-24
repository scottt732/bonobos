#include "AdvancedPage.hpp"

#include "BrokerPage.hpp"

namespace esp_brookesia::apps {

AdvancedPage::AdvancedPage(const char *(*busy)())
{
    add(std::make_unique<BrokerPage>(busy));
}

const void *AdvancedPage::icon() const
{
    return LV_SYMBOL_LIST;
}

std::string AdvancedPage::summary() const
{
    return "xlinx";
}

} // namespace esp_brookesia::apps
