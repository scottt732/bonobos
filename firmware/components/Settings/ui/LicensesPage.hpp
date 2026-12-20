#pragma once

#include <memory>
#include <vector>

#include "SettingsPage.hpp"
#include "licenses.hpp"

namespace esp_brookesia::apps {

/**
 * @brief The licenses of what is on the device: types, then names, then the text
 */
class LicensesPage: public SettingsPage {
public:
    const char *title() const override
    {
        return "Licenses";
    }
    const void *icon() const override;
    std::string summary() const override;
    void open(lv_obj_t *root) override;
    void close() override;
    bool back() override;
    void dial(int steps) override;

private:
    lv_obj_t *_root = nullptr;
    std::vector<lv_obj_t *> _columns;           // One per level, the open one last
    std::vector<licenses::Entry> _entries;
    std::shared_ptr<int> _request;              // A late answer after leaving is dropped

    lv_obj_t *pushColumn();
    void showTypes();
    void openType(size_t first);
    void openText(size_t index);
};

} // namespace esp_brookesia::apps
