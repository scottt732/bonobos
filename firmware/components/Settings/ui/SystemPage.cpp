#include "SystemPage.hpp"

#include "StoragePage.hpp"
#include "UpdatePage.hpp"
#include "releases.hpp"

namespace esp_brookesia::apps {

SystemPage::SystemPage()
{
    add(std::make_unique<StoragePage>());
    add(std::make_unique<UpdatePage>());
}

const void *SystemPage::icon() const
{
    return LV_SYMBOL_SETTINGS;
}

std::string SystemPage::summary() const
{
    const std::string newer = releases::state().version;
    return newer.empty() ? "Storage, update" : newer + " is available";
}

} // namespace esp_brookesia::apps
