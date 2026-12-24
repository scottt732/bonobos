#include "GroupPage.hpp"

#include "round_ui.hpp"

namespace esp_brookesia::apps {

static constexpr uint32_t REFRESH_MS = 500;

void GroupPage::add(std::unique_ptr<SettingsPage> page)
{
    _pages.push_back(std::move(page));
}

void GroupPage::open(lv_obj_t *root)
{
    _root = root;
    _column = round_ui::create_column(root);
    fill(_column);
    for (size_t i = 0; i < _pages.size(); i++) {
        const round_ui::Row row = round_ui::create_row(_column, _pages[i]->icon(), _pages[i]->title(), " ", true);
        lv_obj_set_user_data(row.obj, reinterpret_cast<void *>(i));
        lv_obj_add_event_cb(row.obj, [](lv_event_t *e) {
            lv_obj_t *row = lv_event_get_current_target_obj(e);
            if (!lv_obj_has_state(row, LV_STATE_DISABLED)) {
                static_cast<GroupPage *>(lv_event_get_user_data(e))->openPage(reinterpret_cast<size_t>(lv_obj_get_user_data(row)));
            }
        }, LV_EVENT_CLICKED, this);
        _rows.push_back({row.obj, row.value, {}});
    }
    fillEnd(_column);
    _timer = lv_timer_create([](lv_timer_t *timer) {
        auto *group = static_cast<GroupPage *>(lv_timer_get_user_data(timer));
        // Another app may be in front, and then there is nobody to ask anything for
        if (!group->_page && lv_obj_get_screen(group->_column) == lv_screen_active()) {
            group->update();
        }
    }, REFRESH_MS, this);
    update();
}

void GroupPage::close()
{
    if (_page) {
        _page->close();
        _page = nullptr;
    }
    lv_timer_delete(_timer);
    _timer = nullptr;
    _root = _column = _page_root = nullptr;     // They go with the page
    _rows.clear();
}

void GroupPage::openPage(size_t index)
{
    if (_page) {
        return;
    }
    lv_obj_add_flag(_column, LV_OBJ_FLAG_HIDDEN);
    // Over the title of this one
    _page_root = round_ui::create_plain(_root);
    lv_obj_set_size(_page_root, round_ui::SCREEN, round_ui::SCREEN);
    lv_obj_set_style_bg_color(_page_root, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(_page_root, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_add_flag(_page_root, LV_OBJ_FLAG_CLICKABLE);
    _page = _pages[index].get();
    _page->open(_page_root);
    round_ui::create_title(_page_root, _page->title(), [](lv_event_t *e) {
        // The title belongs to the page that going back deletes
        lv_async_call([](void *user_data) {
            static_cast<GroupPage *>(user_data)->back();
        }, lv_event_get_user_data(e));
    }, this);
}

void GroupPage::closePage()
{
    _page->close();
    _page = nullptr;
    lv_obj_delete(_page_root);
    _page_root = nullptr;
    lv_obj_remove_flag(_column, LV_OBJ_FLAG_HIDDEN);
    update();
}

bool GroupPage::back()
{
    if (!_page) {
        return false;
    }
    if (!_page->back()) {
        closePage();
    }
    return true;
}

void GroupPage::dial(int steps)
{
    if (_page) {
        _page->dial(steps);
    } else {
        round_ui::scroll_column(_column, steps);
    }
}

void GroupPage::pause()
{
    if (_page) {
        _page->pause();
    }
}

void GroupPage::update()
{
    refresh();
    for (size_t i = 0; i < _rows.size(); i++) {
        const std::string value = _pages[i]->summary();
        if (value != _rows[i].shown) {
            _rows[i].shown = value;
            lv_label_set_text(_rows[i].value, value.c_str());
        }
        lv_obj_set_flag(_rows[i].value, LV_OBJ_FLAG_HIDDEN, value.empty());
    }
}

} // namespace esp_brookesia::apps
