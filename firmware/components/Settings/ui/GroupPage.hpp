#pragma once

#include <memory>
#include <vector>

#include "SettingsPage.hpp"

namespace esp_brookesia::apps {

/**
 * @brief A page with rows that open other pages, and what fill() and fillEnd() put around them
 */
class GroupPage: public SettingsPage {
public:
    void open(lv_obj_t *root) override;
    void close() override;
    bool back() override;
    void dial(int steps) override;
    void pause() override;

protected:
    /** In the constructor */
    void add(std::unique_ptr<SettingsPage> page);
    /** Builds what comes before the rows */
    virtual void fill(lv_obj_t *column) {}
    virtual void fillEnd(lv_obj_t *column) {}
    /** When it opens, after a page in it closed, and then twice a second while someone can see it */
    virtual void refresh() {}
    /** Shows what is true now, at once */
    void update();
    lv_obj_t *row(size_t index) const
    {
        return _rows[index].obj;
    }

private:
    struct RowParts {
        lv_obj_t *obj;
        lv_obj_t *value;
        std::string shown;      // The label itself may have cut it short
    };

    std::vector<std::unique_ptr<SettingsPage>> _pages;
    std::vector<RowParts> _rows;
    lv_obj_t *_root = nullptr;
    lv_obj_t *_column = nullptr;
    lv_timer_t *_timer = nullptr;
    SettingsPage *_page = nullptr;      // The open one in here
    lv_obj_t *_page_root = nullptr;

    void openPage(size_t index);
    void closePage();
};

} // namespace esp_brookesia::apps
