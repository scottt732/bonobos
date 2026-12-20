/*
 * SPDX-FileCopyrightText: 2024-2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <limits>
#include <memory>
#if __has_include("src/misc/lv_area.h")
#include "src/misc/lv_area.h"
#else
#include "misc/lv_area.h"
#endif
#include "esp_brookesia_systems_internal.h"
#if !ESP_BROOKESIA_PHONE_APP_LAUNCHER_ENABLE_DEBUG_LOG
#   define ESP_BROOKESIA_UTILS_DISABLE_DEBUG_LOG
#endif
#include "phone/private/esp_brookesia_phone_utils.hpp"
#include "systems/base/esp_brookesia_base_context.hpp"
#include "lvgl/esp_brookesia_lv_helper.hpp"
#include <algorithm>
#include "esp_brookesia_app_launcher.hpp"

#define ESP_BROOKESIA_APP_LAUNCHER_SPOT_INACTIVE_STATE     LV_STATE_DEFAULT
#define ESP_BROOKESIA_APP_LAUNCHER_SPOT_ACTIVE_STATE       LV_STATE_USER_1

using namespace std;
using namespace esp_brookesia::gui;

namespace esp_brookesia::systems::phone {

AppLauncher::AppLauncher(base::Context &core, const AppLauncherData &data):
    _system_context(core),
    _data(data),
    _table_current_page_index(-1),
    _table_page_icon_count_max(0),
    _table_page_pad_row(0),
    _table_page_pad_column(0),
    _main_obj(nullptr),
    _table_obj(nullptr),
    _indicator_obj(nullptr)
{
}

AppLauncher::~AppLauncher()
{
    ESP_UTILS_LOGD("Destroy(0x%p)", this);
    if (!del()) {
        ESP_UTILS_LOGE("Delete failed");
    }
}

bool AppLauncher::begin(lv_obj_t *parent)
{
    gui::LvObjSharedPtr main_obj = nullptr;
    gui::LvObjSharedPtr table_obj = nullptr;
    gui::LvObjSharedPtr indicator_obj = nullptr;
    vector <MixObject> mix_objs;

    ESP_UTILS_LOGD("Begin(0x%p)", this);
    ESP_UTILS_CHECK_NULL_RETURN(parent, false, "Invalid parent");
    ESP_UTILS_CHECK_FALSE_RETURN(!checkInitialized(), false, "Initialized");

    /* Create objects */
    // Main
    main_obj = ESP_BROOKESIA_LV_OBJ(obj, parent);
    ESP_UTILS_CHECK_NULL_RETURN(main_obj, false, "Create main_obj failed");
    // Table
    table_obj = ESP_BROOKESIA_LV_OBJ(obj, main_obj.get());
    ESP_UTILS_CHECK_NULL_RETURN(table_obj, false, "Create table_obj failed");
    // Spot
    indicator_obj = ESP_BROOKESIA_LV_OBJ(obj, main_obj.get());
    ESP_UTILS_CHECK_NULL_RETURN(indicator_obj, false, "Create indicator_obj failed");
    // Mix objects
    for (int i = 0; i < _data.table.default_num; i++) {
        ESP_UTILS_CHECK_FALSE_RETURN(createMixObject(table_obj, indicator_obj, mix_objs), false,
                                     "Create mix object failed");
    }

    /* Setup objects style */
    // Main
    lv_obj_add_style(main_obj.get(), _system_context.getDisplay().getCoreContainerStyle(), 0);
    // Table
    lv_obj_add_style(table_obj.get(), _system_context.getDisplay().getCoreContainerStyle(), 0);
    lv_obj_align(table_obj.get(), LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_flex_flow(table_obj.get(), LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(table_obj.get(), LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollbar_mode(table_obj.get(), LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_snap_x(table_obj.get(), LV_SCROLL_SNAP_CENTER);
    lv_obj_clear_flag(table_obj.get(), LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(table_obj.get(), onPageTouchEventCallback, LV_EVENT_RELEASED, this);
    for (const lv_event_code_t code : {LV_EVENT_PRESSED, LV_EVENT_LONG_PRESSED, LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST,
                                       LV_EVENT_CLICKED}) {
        lv_obj_add_event_cb(table_obj.get(), onEditTouchEventCallback, code, this);
    }
    // Indicator
    lv_obj_add_style(indicator_obj.get(), _system_context.getDisplay().getCoreContainerStyle(), 0);
    lv_obj_set_flex_flow(indicator_obj.get(), LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(indicator_obj.get(), LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    // Event
    ESP_UTILS_CHECK_FALSE_RETURN(_system_context.registerDateUpdateEventCallback(onDataUpdateEventCallback, this), false,
                                 "Register data update event callback failed");

    /* Save objects */
    _main_obj = main_obj;
    _table_obj = table_obj;
    _indicator_obj = indicator_obj;
    _mix_objs = mix_objs;

    /* Update */
    ESP_UTILS_CHECK_FALSE_GOTO(updateByNewData(), err, "Update failed");

    /* Other operations */
    ESP_UTILS_CHECK_FALSE_RETURN(scrollToPage(0), false, "Change to default screen failed");
    ESP_UTILS_CHECK_FALSE_RETURN(updateActiveSpot(), false, "Update active spot failed");

    return true;

err:
    ESP_UTILS_CHECK_FALSE_RETURN(del(), false, "Delete failed");

    return false;
}

bool AppLauncher::del(void)
{
    bool ret = true;

    ESP_UTILS_LOGD("Delete(0x%p)", this);

    if (!checkInitialized()) {
        return true;
    }

    if (_system_context.checkCoreInitialized() && !_system_context.unregisterDateUpdateEventCallback(onDataUpdateEventCallback, this)) {
        ESP_UTILS_LOGE("Unregister data update event callback failed");
        ret = false;
    }

    if (_track_timer) {
        lv_timer_delete(_track_timer);
        _track_timer = nullptr;
    }
    _ghost = _done_button = nullptr;
    _editing = _holding = false;
    _held = -1;
    _order.clear();

    _main_obj.reset();
    _table_obj.reset();
    _indicator_obj.reset();
    _mix_objs.clear();
    _id_mix_icon_map.clear();

    return ret;
}

bool AppLauncher::addIcon(uint8_t page_index, const AppLauncherIcon::Info &info)
{
    ESP_UTILS_LOGD("Add icon(%d)", info.id);
    ESP_UTILS_CHECK_FALSE_RETURN(checkInitialized(), false, "Not initialized");
    ESP_UTILS_CHECK_NULL_RETURN(info.name, false, "Invalid icon name");
    ESP_UTILS_CHECK_FALSE_RETURN(!_id_mix_icon_map.contains(info.id), false, "Icon exists");

    MixIcon mix_icon = {};
    mix_icon.icon = make_shared<AppLauncherIcon>(_system_context, info, _data.icon);
    ESP_UTILS_CHECK_NULL_RETURN(mix_icon.icon, false, "Create icon failed");
    ESP_UTILS_CHECK_FALSE_RETURN(mix_icon.icon->begin(_mix_objs[0].page_obj.get()), false, "Begin icon failed");
    _id_mix_icon_map.emplace(info.id, mix_icon);
    _order.push_back(info.id);
    if (_editing) {
        endEdit();
    }
    ESP_UTILS_CHECK_FALSE_RETURN(arrange(), false, "Arrange failed");
    if (_hooks.changed) {
        _hooks.changed();
    }

    return true;
}

bool AppLauncher::removeIcon(int id)
{
    ESP_UTILS_LOGD("Remove icon(%d)", id);
    ESP_UTILS_CHECK_FALSE_RETURN(checkInitialized(), false, "Not initialized");
    ESP_UTILS_CHECK_FALSE_RETURN(_id_mix_icon_map.contains(id), false, "Icon not found");

    if (_held == id) {
        letGo();
    }
    _id_mix_icon_map.erase(id);
    std::erase(_order, id);
    ESP_UTILS_CHECK_FALSE_RETURN(arrange(), false, "Arrange failed");
    if (_hooks.changed) {
        _hooks.changed();
    }

    return true;
}

// Puts every icon where its place in the order says, with as many pages as that takes
bool AppLauncher::arrange(void)
{
    const size_t per_page = _table_page_icon_count_max;
    ESP_UTILS_CHECK_FALSE_RETURN(per_page > 0, false, "No room for icons");
    const size_t pages = max<size_t>(_data.table.default_num, (_order.size() + per_page - 1) / per_page);

    while (_mix_objs.size() < pages) {
        ESP_UTILS_CHECK_FALSE_RETURN(createMixObject(_table_obj, _indicator_obj, _mix_objs), false,
                                     "Create mix object failed");
        ESP_UTILS_CHECK_FALSE_RETURN(updateMixByNewData(_mix_objs.size() - 1, _mix_objs), false,
                                     "Update mix object style failed");
    }
    for (size_t i = 0; i < _order.size(); i++) {
        MixIcon &mix_icon = _id_mix_icon_map.at(_order[i]);
        lv_obj_t *page = _mix_objs[i / per_page].page_obj.get();
        lv_obj_t *icon = mix_icon.icon->getObject();
        if (lv_obj_get_parent(icon) != page) {
            lv_obj_set_parent(icon, page);
        }
        mix_icon.current_page_index = i / per_page;
    }
    for (size_t i = 0; i < _order.size(); i++) {        // Now that each page has its own
        lv_obj_move_to_index(_id_mix_icon_map.at(_order[i]).icon->getObject(), i % per_page);
    }
    while (_mix_objs.size() > pages) {
        ESP_UTILS_CHECK_FALSE_RETURN(destoryMixObject(_mix_objs.size() - 1, _mix_objs), false,
                                     "Destroy mix object failed");
    }
    // Other pages move when one is added or removed
    const int page = std::clamp(_table_current_page_index, 0, (int)_mix_objs.size() - 1);
    _table_current_page_index = -1;
    return scrollToPage(page);
}

void AppLauncher::setOrder(const std::vector<int> &order)
{
    std::vector<int> sorted;
    for (const std::vector<int> *ids : std::initializer_list<const std::vector<int> *>{&order, &_order}) {
        for (const int id : *ids) {
            if (_id_mix_icon_map.contains(id) && std::find(sorted.begin(), sorted.end(), id) == sorted.end()) {
                sorted.push_back(id);
            }
        }
    }
    _order = sorted;
    arrange();
}

bool AppLauncher::scrollToPage(uint8_t index)
{
    ESP_UTILS_LOGD("Scroll to page(%d)", index);
    ESP_UTILS_CHECK_FALSE_RETURN(checkInitialized(), false, "Not initialized");
    ESP_UTILS_CHECK_VALUE_RETURN(index, 0, (int)_mix_objs.size() - 1, false, "Table index out of range");

    if (_table_current_page_index == index) {
        return true;
    }

    lv_obj_update_layout(_table_obj.get());
    lv_obj_add_flag(_table_obj.get(), LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_scroll_to_view_recursive(_mix_objs[index].page_obj.get(), _data.flags.enable_table_scroll_anim ?
                                    LV_ANIM_ON : LV_ANIM_OFF);
    lv_obj_clear_flag(_table_obj.get(), LV_OBJ_FLAG_SCROLLABLE);

    _table_current_page_index = index;

    ESP_UTILS_CHECK_FALSE_RETURN(updateActiveSpot(), false, "Update active spot failed");

    return true;
}

bool AppLauncher::scrollToRightPage(void)
{
    ESP_UTILS_LOGD("Current page is %d, scroll to right page", _table_current_page_index);
    ESP_UTILS_CHECK_FALSE_RETURN(checkInitialized(), false, "Not initialized");

    int next_page_index = _table_current_page_index + 1;
    if (next_page_index >= (int)_mix_objs.size()) {
        ESP_UTILS_LOGD("The current page is the last page");
        return true;
    }

    // Avoid click the next page icon when the scroll is not finished
    ESP_UTILS_CHECK_FALSE_RETURN(
        togglePageIconClickable(next_page_index, false), false, "Toggle next page icon clickable failed"
    );

    return scrollToPage(next_page_index);
}

bool AppLauncher::scrollToLeftPage(void)
{
    ESP_UTILS_LOGD("Current page is %d, scroll to left page", _table_current_page_index);
    ESP_UTILS_CHECK_FALSE_RETURN(checkInitialized(), false, "Not initialized");

    int next_page_index = _table_current_page_index - 1;
    if (next_page_index < 0) {
        ESP_UTILS_LOGD("The current page is the last page");
        return true;
    }

    // Avoid click the next page icon when the scroll is not finished
    ESP_UTILS_CHECK_FALSE_RETURN(
        togglePageIconClickable(next_page_index, false), false, "Toggle next page icon clickable failed"
    );

    return scrollToPage(next_page_index);
}

bool AppLauncher::checkVisible(void) const
{
    ESP_UTILS_CHECK_FALSE_RETURN(checkInitialized(), false, "Not initialized");

    return lv_obj_is_visible(_main_obj.get());
}

bool AppLauncher::checkPointInsideMain(lv_point_t &point) const
{
    lv_area_t area = {};

    ESP_UTILS_CHECK_FALSE_RETURN(checkInitialized(), false, "Not initialized");

    lv_obj_refr_pos(_main_obj.get());
    lv_obj_get_coords(_main_obj.get(), &area);

    return _lv_area_is_point_on(&area, &point, lv_obj_get_style_radius(_main_obj.get(), LV_PART_MAIN));
}

bool AppLauncher::calibrateData(const gui::StyleSize &screen_size, const base::Display &display, AppLauncherData &data)
{
    int parent_w = 0;
    int parent_h = 0;
    const gui::StyleSize *parent_size = nullptr;

    ESP_UTILS_LOGD("Calibrate data");

    /* Main */
    parent_size = &screen_size;
    parent_w = parent_size->width;
    parent_h = parent_size->height;
    ESP_UTILS_CHECK_FALSE_RETURN(display.calibrateCoreObjectSize(*parent_size, data.main.size), false,
                                 "Invalid main size");
    ESP_UTILS_CHECK_VALUE_RETURN(data.main.y_start, 0, parent_h - 1, false, "Invalid main y start");
    ESP_UTILS_CHECK_VALUE_RETURN(data.main.y_start + data.main.size.height, 1, parent_h, false,
                                 "Main height is out of range");

    /* Table */
    parent_size = &data.main.size;
    parent_w = parent_size->width;
    parent_h = parent_size->height;
    ESP_UTILS_CHECK_FALSE_RETURN(data.table.default_num > 0, false, "Invalid table default number");
    ESP_UTILS_CHECK_FALSE_RETURN(display.calibrateCoreObjectSize(*parent_size, data.table.size), false,
                                 "Invalid table size");

    /* Spot */
    parent_size = &data.main.size;
    parent_w = parent_size->width;
    parent_h = parent_size->height;
    // Main
    ESP_UTILS_CHECK_FALSE_RETURN(display.calibrateCoreObjectSize(*parent_size, data.indicator.main_size), false,
                                 "Invalid spot main size");
    ESP_UTILS_CHECK_VALUE_RETURN(data.indicator.main_layout_column_pad, 1, parent_w, false,
                                 "Invalid spot main layout column pad");
    ESP_UTILS_CHECK_VALUE_RETURN(data.indicator.main_layout_bottom_offset, 0, parent_h, false,
                                 "Invalid spot main layout bottom offset");
    // Icon
    parent_size = &data.indicator.main_size;
    parent_w = parent_size->width;
    parent_h = parent_size->height;
    ESP_UTILS_CHECK_FALSE_RETURN(display.calibrateCoreObjectSize(*parent_size, data.indicator.spot_inactive_size), false,
                                 "Invalid spot icon inactive size");
    ESP_UTILS_CHECK_FALSE_RETURN(display.calibrateCoreObjectSize(*parent_size, data.indicator.spot_active_size), false,
                                 "Invalid spot icon active size");

    /* Launcher Icon */
    // Main
    parent_size = &data.table.size;
    parent_w = parent_size->width;
    parent_h = parent_size->height;
    ESP_UTILS_CHECK_FALSE_RETURN(display.calibrateCoreObjectSize(*parent_size, data.icon.main.size), false,
                                 "Invalid launcher icon main size");
    ESP_UTILS_CHECK_VALUE_RETURN(data.icon.main.layout_row_pad, 1, data.icon.main.size.height, false,
                                 "Invalid launcher icon main layout row pad");
    // Image
    parent_size = &data.icon.main.size;
    parent_w = parent_size->width;
    parent_h = parent_size->height;
    ESP_UTILS_CHECK_FALSE_RETURN(display.calibrateCoreObjectSize(*parent_size, data.icon.image.default_size), false,
                                 "Invalid launcher icon image default size");
    ESP_UTILS_CHECK_FALSE_RETURN(display.calibrateCoreObjectSize(*parent_size, data.icon.image.press_size), false,
                                 "Invalid launcher icon image press size");
    // Label
    ESP_UTILS_CHECK_FALSE_RETURN(display.calibrateCoreFont(nullptr, data.icon.label.text_font), false,
                                 "Invalid label text font");

    return true;
}

bool AppLauncher::createMixObject(gui::LvObjSharedPtr &table_obj, gui::LvObjSharedPtr &indicator_obj,
                                  vector<MixObject> &mix_objs)
{
    gui::LvObjSharedPtr page_main_obj = nullptr;
    gui::LvObjSharedPtr page_obj = nullptr;
    gui::LvObjSharedPtr spot_obj = nullptr;

    ESP_UTILS_LOGD("Create mix object");
    ESP_UTILS_CHECK_NULL_RETURN(table_obj.get(), false, "Invalid table object");
    ESP_UTILS_CHECK_NULL_RETURN(indicator_obj.get(), false, "Invalid indicator object");

    page_main_obj = ESP_BROOKESIA_LV_OBJ(obj, table_obj.get());
    ESP_UTILS_CHECK_NULL_RETURN(page_main_obj, false, "Create page_main_obj failed");
    page_obj = ESP_BROOKESIA_LV_OBJ(obj, page_main_obj.get());
    ESP_UTILS_CHECK_NULL_RETURN(page_obj, false, "Create page_obj failed");
    spot_obj = ESP_BROOKESIA_LV_OBJ(obj, indicator_obj.get());
    ESP_UTILS_CHECK_NULL_RETURN(spot_obj, false, "Create spot_obj failed");

    lv_obj_add_style(page_main_obj.get(), _system_context.getDisplay().getCoreContainerStyle(), 0);
    lv_obj_add_flag(page_main_obj.get(), LV_OBJ_FLAG_EVENT_BUBBLE);

    lv_obj_center(page_obj.get());
    lv_obj_add_style(page_obj.get(), _system_context.getDisplay().getCoreContainerStyle(), 0);
    lv_obj_set_flex_flow(page_obj.get(), LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(page_obj.get(), LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_clear_flag(page_obj.get(), LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(page_obj.get(), LV_OBJ_FLAG_EVENT_BUBBLE);

    lv_obj_add_style(spot_obj.get(), _system_context.getDisplay().getCoreContainerStyle(), 0);
    lv_obj_set_style_radius(spot_obj.get(), LV_RADIUS_CIRCLE, 0);

    mix_objs.push_back({0, page_main_obj, page_obj, spot_obj});

    return true;
}

bool AppLauncher::destoryMixObject(uint8_t index, vector <MixObject> &mix_objs)
{
    ESP_UTILS_LOGD("Destroy mix object(%d)", index);
    ESP_UTILS_CHECK_VALUE_RETURN(index, 0, (int)mix_objs.size() - 1, false, "Table page index out of range");
    ESP_UTILS_CHECK_FALSE_RETURN(checkInitialized(), false, "Not initialized");

    mix_objs.erase(mix_objs.begin() + index);

    return true;
}

bool AppLauncher::updateMixByNewData(uint8_t index, vector<MixObject> &mix_objs)
{
    ESP_UTILS_LOGD("Update mix object(%d) style", index);
    ESP_UTILS_CHECK_VALUE_RETURN(index, 0, (int)mix_objs.size() - 1, false, "Table page index out of range");

    gui::LvObjSharedPtr &page_main_obj = mix_objs[index].page_main_obj;
    gui::LvObjSharedPtr &page_obj = mix_objs[index].page_obj;
    gui::LvObjSharedPtr &spot_obj = mix_objs[index].spot_obj;

    // Table
    lv_obj_set_size(page_main_obj.get(), _data.table.size.width, _data.table.size.height);
    // lv_obj_set_size(page_obj.get(), _table_page_width, _table_page_height);
    lv_obj_set_style_pad_row(page_obj.get(), _table_page_pad_row, 0);
    lv_obj_set_style_pad_ver(page_obj.get(), _table_page_pad_row, 0);
    lv_obj_set_style_pad_column(page_obj.get(), _table_page_pad_column, 0);
    lv_obj_set_style_pad_hor(page_obj.get(), _table_page_pad_column, 0);
    lv_obj_set_size(page_obj.get(), _data.table.size.width, _data.table.size.height);
    // Indicator
    lv_obj_set_size(spot_obj.get(), _data.indicator.spot_inactive_size.width, _data.indicator.spot_inactive_size.height);
    lv_obj_set_style_bg_color(spot_obj.get(), lv_color_hex(_data.indicator.spot_active_background_color.color),
                              ESP_BROOKESIA_APP_LAUNCHER_SPOT_ACTIVE_STATE);
    lv_obj_set_style_bg_opa(spot_obj.get(), _data.indicator.spot_active_background_color.opacity,
                            ESP_BROOKESIA_APP_LAUNCHER_SPOT_ACTIVE_STATE);
    lv_obj_set_style_bg_color(spot_obj.get(), lv_color_hex(_data.indicator.spot_inactive_background_color.color),
                              ESP_BROOKESIA_APP_LAUNCHER_SPOT_INACTIVE_STATE);
    lv_obj_set_style_bg_opa(spot_obj.get(), _data.indicator.spot_inactive_background_color.opacity,
                            ESP_BROOKESIA_APP_LAUNCHER_SPOT_INACTIVE_STATE);

    return true;
}

bool AppLauncher::togglePageIconClickable(uint8_t page_index, bool clickable)
{
    ESP_UTILS_LOGD("Toggle page(%d) icon %s", page_index, clickable ? "clickable" : "unclickable");
    ESP_UTILS_CHECK_VALUE_RETURN(page_index, 0, (int)_mix_objs.size() - 1, false, "Table page index out of range");

    for (auto &icon : _id_mix_icon_map) {
        if (icon.second.current_page_index == page_index) {
            ESP_UTILS_CHECK_FALSE_RETURN(
                icon.second.icon->toggleClickable(clickable), false, "Toggle icon clickable failed"
            );
        }
    }

    return true;
}

bool AppLauncher::toggleCurrentPageIconClickable(bool clickable)
{
    ESP_UTILS_CHECK_FALSE_RETURN(checkInitialized(), false, "Not initialized");
    ESP_UTILS_LOGD("Toggle current page icon %s", clickable ? "clickable" : "unclickable");

    return togglePageIconClickable(_table_current_page_index, clickable);
}

bool AppLauncher::updateActiveSpot(void)
{
    ESP_UTILS_LOGD("Update active spot");
    ESP_UTILS_CHECK_FALSE_RETURN(checkInitialized(), false, "Not initialized");

    for (size_t i = 0; i < _mix_objs.size(); i++) {
        if ((int)i == _table_current_page_index) {
            lv_obj_add_state(_mix_objs[i].spot_obj.get(), ESP_BROOKESIA_APP_LAUNCHER_SPOT_ACTIVE_STATE);
            lv_obj_set_size(_mix_objs[i].spot_obj.get(), _data.indicator.spot_active_size.width,
                            _data.indicator.spot_active_size.height);
        } else {
            lv_obj_clear_state(_mix_objs[i].spot_obj.get(), ESP_BROOKESIA_APP_LAUNCHER_SPOT_ACTIVE_STATE);
            lv_obj_set_size(_mix_objs[i].spot_obj.get(), _data.indicator.spot_inactive_size.width,
                            _data.indicator.spot_inactive_size.height);
        }
    }

    return true;
}

bool AppLauncher::updateByNewData(void)
{
    uint8_t app_num_hor = 0;
    uint8_t app_num_ver = 0;

    ESP_UTILS_LOGD("Update(0x%p)", this);
    ESP_UTILS_CHECK_FALSE_RETURN(checkInitialized(), false, "Not initialized");

    // Calculate the max amount of app's icons in column and row.
    app_num_hor = _data.table.size.width / _data.icon.main.size.width;
    app_num_ver = _data.table.size.height / _data.icon.main.size.height;
    ESP_UTILS_CHECK_FALSE_RETURN(app_num_hor > 0 && app_num_ver > 0, false, "Invalid app number");
    // Save the new table pad size and icon count max
    _table_page_pad_column = (_data.table.size.width - app_num_hor * _data.icon.main.size.width) / (app_num_hor + 1);
    _table_page_pad_row = (_data.table.size.height - app_num_ver * _data.icon.main.size.height) / (app_num_ver + 1);
    _table_page_icon_count_max = app_num_hor * app_num_ver;

    /* Update object style */
    // Main
    lv_obj_set_size(_main_obj.get(), _data.main.size.width, _data.main.size.height);
    lv_obj_align(_main_obj.get(), LV_ALIGN_TOP_MID, 0, _data.main.y_start);
    // Table
    lv_obj_set_size(_table_obj.get(), _data.table.size.width, _data.table.size.height);
    // Indicator
    lv_obj_set_size(_indicator_obj.get(), _data.indicator.main_size.width, _data.indicator.main_size.height);
    lv_obj_set_style_pad_column(_indicator_obj.get(), _data.indicator.main_layout_column_pad, 0);
    lv_obj_align(_indicator_obj.get(), LV_ALIGN_BOTTOM_MID, 0, -_data.indicator.main_layout_bottom_offset);
    // Mix
    for (size_t i = 0; i < _mix_objs.size(); i++) {
        ESP_UTILS_CHECK_FALSE_RETURN(updateMixByNewData(i, _mix_objs), false, "Update mix object(%d) style failed",
                                     (int)i);
    }
    // Icon
    for (auto &id_icon : _id_mix_icon_map) {
        ESP_UTILS_CHECK_FALSE_RETURN(id_icon.second.icon->updateByNewData(), false, "Update icon style failed");
    }
    ESP_UTILS_CHECK_FALSE_RETURN(arrange(), false, "Arrange failed");

    return true;
}

void AppLauncher::onDataUpdateEventCallback(lv_event_t *event)
{
    AppLauncher *app_launcher = nullptr;

    ESP_UTILS_LOGD("Data update event callback");
    ESP_UTILS_CHECK_NULL_EXIT(event, "Invalid event object");

    app_launcher = (AppLauncher *)lv_event_get_user_data(event);
    ESP_UTILS_CHECK_NULL_EXIT(app_launcher, "Invalid app launcher object");

    ESP_UTILS_CHECK_FALSE_EXIT(app_launcher->updateByNewData(), "Update object style failed");
}

void AppLauncher::onPageTouchEventCallback(lv_event_t *event)
{
    AppLauncher *app_launcher = nullptr;

    ESP_UTILS_CHECK_NULL_EXIT(event, "Invalid event object");

    app_launcher = (AppLauncher *)lv_event_get_user_data(event);
    ESP_UTILS_CHECK_NULL_EXIT(app_launcher, "Invalid app launcher object");

    ESP_UTILS_LOGD("On page touch event callback");

    // Reset the clickable of the current page icon
    ESP_UTILS_CHECK_FALSE_EXIT(
        app_launcher->toggleCurrentPageIconClickable(true), "Toggle current page icon clickable failed"
    );
}

// ---- Arranging ----

static constexpr int MOVE_THRESHOLD = 12;           // A finger that stays within this isn't moving
static constexpr int EDGE = 46;                     // Held this close to the side, the page turns
static constexpr uint32_t EDGE_MS = 600, TRACK_MS = 20;

int AppLauncher::iconAt(const lv_obj_t *image) const
{
    for (const auto &[id, mix_icon] : _id_mix_icon_map) {
        if (mix_icon.icon->getImageObject() == image) {
            return id;
        }
    }
    return -1;
}

void AppLauncher::startEdit(void)
{
    if (!checkInitialized() || _editing) {
        return;
    }
    _editing = true;
    _just_started = true;
    for (auto &[id, mix_icon] : _id_mix_icon_map) {
        std::function<void()> remove;
        if (_hooks.removable && _hooks.remove && _hooks.removable(id)) {
            remove = [this, id = id]() {
                _hooks.remove(id);
            };
        }
        mix_icon.icon->setEditing(true, std::move(remove));
    }
    if (!_done_button) {
        _done_button = lv_obj_create(_main_obj.get());
        lv_obj_remove_style_all(_done_button);
        lv_obj_set_size(_done_button, 120, 46);
        lv_obj_align(_done_button, LV_ALIGN_BOTTOM_MID, 0, -14);
        lv_obj_set_style_radius(_done_button, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(_done_button, lv_color_hex(0x3D9BFF), 0);
        lv_obj_set_style_bg_opa(_done_button, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_opa(_done_button, LV_OPA_70, LV_STATE_PRESSED);
        lv_obj_add_event_cb(_done_button, [](lv_event_t *event) {
            static_cast<AppLauncher *>(lv_event_get_user_data(event))->endEdit();
        }, LV_EVENT_CLICKED, this);
        lv_obj_t *label = lv_label_create(_done_button);
        lv_label_set_text_static(label, "Done");
        lv_obj_set_style_text_font(label, (const lv_font_t *)_data.icon.label.text_font.font_resource, 0);
        lv_obj_set_style_text_color(label, lv_color_white(), 0);
        lv_obj_center(label);
    }
    lv_obj_remove_flag(_done_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(_indicator_obj.get(), LV_OBJ_FLAG_HIDDEN);
}

void AppLauncher::endEdit(void)
{
    if (!_editing) {
        return;
    }
    letGo();
    _editing = false;
    for (auto &[id, mix_icon] : _id_mix_icon_map) {
        mix_icon.icon->setEditing(false, nullptr);
    }
    lv_obj_add_flag(_done_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(_indicator_obj.get(), LV_OBJ_FLAG_HIDDEN);
}

void AppLauncher::hold(int id)
{
    letGo();
    _held = id;
    _holding = true;
    _moved = false;
    _at_edge = 0;
    _track_timer = lv_timer_create([](lv_timer_t *timer) {
        static_cast<AppLauncher *>(lv_timer_get_user_data(timer))->track();
    }, TRACK_MS, this);
}

void AppLauncher::letGo(void)
{
    if (_track_timer) {
        lv_timer_delete(_track_timer);
        _track_timer = nullptr;
    }
    if (_ghost) {
        lv_obj_delete(_ghost);
        _ghost = nullptr;
    }
    const auto found = _id_mix_icon_map.find(_held);
    _held = -1;
    if (found != _id_mix_icon_map.end()) {
        lv_obj_set_style_opa(found->second.icon->getObject(), LV_OPA_COVER, 0);
        if (_moved && _hooks.changed) {
            _hooks.changed();
        }
    }
    _moved = false;
}

// Moves the held icon along with the finger, and to the place below it
void AppLauncher::track(void)
{
    const auto found = _id_mix_icon_map.find(_held);
    if (!_indev || found == _id_mix_icon_map.end() || !checkVisible()) {
        letGo();
        return;
    }
    lv_point_t point;
    lv_indev_get_point(_indev, &point);
    if (!_ghost) {
        if (abs(point.x - _pressed_at.x) < MOVE_THRESHOLD && abs(point.y - _pressed_at.y) < MOVE_THRESHOLD) {
            return;
        }
        lv_obj_t *image = found->second.icon->getImageObject();
        _ghost = lv_image_create(_main_obj.get());
        lv_image_set_src(_ghost, lv_image_get_src(image));
        lv_image_set_scale(_ghost, lv_image_get_scale(image));
        lv_image_set_inner_align(_ghost, LV_IMAGE_ALIGN_CENTER);
        lv_obj_set_size(_ghost, lv_obj_get_width(image), lv_obj_get_height(image));
        lv_obj_remove_flag(_ghost, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_opa(found->second.icon->getObject(), LV_OPA_TRANSP, 0);
    }
    lv_area_t main, table;
    lv_obj_get_coords(_main_obj.get(), &main);
    lv_obj_get_coords(_table_obj.get(), &table);
    lv_obj_set_pos(_ghost, point.x - main.x1 - lv_obj_get_width(_ghost) / 2, point.y - main.y1 - lv_obj_get_height(_ghost) / 2);

    // To another page
    const int turn = point.x < table.x1 + EDGE ? -1 : point.x > table.x2 - EDGE ? 1 : 0;
    if (turn == 0) {
        _at_edge = 0;
    } else if (_at_edge == 0) {
        _at_edge = lv_tick_get() | 1;
    } else if (lv_tick_elaps(_at_edge) > EDGE_MS) {
        _at_edge = lv_tick_get() | 1;
        scrollToPage(std::clamp(_table_current_page_index + turn, 0, (int)_mix_objs.size() - 1));
    }

    const int columns = _data.table.size.width / _data.icon.main.size.width;
    const int rows = _table_page_icon_count_max / columns;
    const int column = std::clamp((int)((point.x - table.x1) * columns / lv_area_get_width(&table)), 0, columns - 1);
    const int row = std::clamp((int)((point.y - table.y1) * rows / lv_area_get_height(&table)), 0, rows - 1);
    const int place = std::min(_table_current_page_index * _table_page_icon_count_max + row * columns + column,
                               (int)_order.size() - 1);
    if (_order[place] != _held) {
        std::erase(_order, _held);
        _order.insert(_order.begin() + place, _held);
        _moved = true;
        arrange();
    }
}

void AppLauncher::onEditTouchEventCallback(lv_event_t *event)
{
    auto *launcher = static_cast<AppLauncher *>(lv_event_get_user_data(event));
    lv_indev_t *indev = lv_indev_active();
    if (!indev) {
        return;
    }
    lv_point_t point;
    lv_indev_get_point(indev, &point);
    const bool still = abs(point.x - launcher->_pressed_at.x) < MOVE_THRESHOLD &&
                       abs(point.y - launcher->_pressed_at.y) < MOVE_THRESHOLD;
    const int icon = launcher->iconAt(lv_event_get_target_obj(event));

    switch (lv_event_get_code(event)) {
    case LV_EVENT_PRESSED:
        launcher->_indev = indev;
        launcher->_pressed_at = point;
        launcher->_just_started = false;
        launcher->_holding = false;
        if (launcher->_editing && icon >= 0) {
            launcher->hold(icon);
        }
        break;
    case LV_EVENT_LONG_PRESSED:
        if (!launcher->_editing && still) {
            launcher->startEdit();
            launcher->_holding = true;
            if (icon >= 0) {
                launcher->hold(icon);
            }
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        launcher->letGo();
        break;
    case LV_EVENT_CLICKED:
        if (launcher->_editing && !launcher->_just_started && icon < 0 && still) {
            launcher->endEdit();
        }
        break;
    default:
        break;
    }
}

} // namespace esp_brookesia::systems::phone
