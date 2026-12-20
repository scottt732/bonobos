/*
 * SPDX-FileCopyrightText: 2024-2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>
#include "systems/base/esp_brookesia_base_context.hpp"
#include "lvgl/esp_brookesia_lv_helper.hpp"
#include "esp_brookesia_app_launcher_icon.hpp"

namespace esp_brookesia::systems::phone {

struct AppLauncherData {
    struct {
        int y_start;
        gui::StyleSize size;
    } main;
    struct {
        uint8_t default_num;
        gui::StyleSize size;
    } table;
    struct {
        gui::StyleSize main_size;
        uint8_t main_layout_column_pad;
        int main_layout_bottom_offset;
        gui::StyleSize spot_inactive_size;
        gui::StyleSize spot_active_size;
        gui::StyleColor spot_inactive_background_color;
        gui::StyleColor spot_active_background_color;
    } indicator;
    AppLauncherIcon::Data icon;
    struct {
        uint8_t enable_table_scroll_anim: 1;
    } flags;
};

/** Icons fill the pages in order, without gaps. Holding one lets the person move and remove them. */
class AppLauncher {
public:
    struct Hooks {
        std::function<bool(int id)> removable;
        std::function<void(int id)> remove;         // Asked for; call removeIcon() if it happens
        std::function<void()> changed;              // Another order, or other icons
    };

    AppLauncher(base::Context &core, const AppLauncherData &data);
    ~AppLauncher();

    bool begin(lv_obj_t *parent);
    bool del(void);

    bool addIcon(uint8_t page_index, const AppLauncherIcon::Info &info);
    bool removeIcon(int id);

    void setHooks(Hooks hooks)
    {
        _hooks = std::move(hooks);
    }
    const std::vector<int> &getOrder(void) const
    {
        return _order;
    }
    /** Below the icon, or empty */
    std::string getName(int id) const
    {
        const auto found = _id_mix_icon_map.find(id);
        return found == _id_mix_icon_map.end() ? "" : found->second.icon->getName();
    }
    /** Ids it doesn't have are ignored, and icons that are missing in it come last */
    void setOrder(const std::vector<int> &order);

    void startEdit(void);
    void endEdit(void);
    bool checkEditing(void) const
    {
        return _editing;
    }
    /** The finger went down on an icon to move it, so it doesn't turn pages */
    bool checkHoldingIcon(void) const
    {
        return _holding;
    }

    bool scrollToPage(uint8_t index);
    bool scrollToRightPage(void);
    bool scrollToLeftPage(void);

    bool checkInitialized(void) const
    {
        return (_main_obj != nullptr);
    }
    bool checkVisible(void) const;
    bool checkPointInsideMain(lv_point_t &point) const;
    uint8_t getActiveScreenIndex(void) const
    {
        return _table_current_page_index;
    }
    uint8_t getPageNum(void) const
    {
        return _mix_objs.size();
    }

    static bool calibrateData(const gui::StyleSize &screen_size, const base::Display &display, AppLauncherData &data);

private:
    struct MixObject {
        uint8_t page_icon_count;
        gui::LvObjSharedPtr page_main_obj;
        gui::LvObjSharedPtr page_obj;
        gui::LvObjSharedPtr spot_obj;
    };
    struct MixIcon {
        uint8_t current_page_index;
        std::shared_ptr<AppLauncherIcon> icon;
    };

    bool createMixObject(gui::LvObjSharedPtr &table_obj, gui::LvObjSharedPtr &indicator_obj,
                         std::vector<MixObject> &mix_objs);
    bool destoryMixObject(uint8_t index, std::vector<MixObject> &mix_objs);
    bool updateMixByNewData(uint8_t index, std::vector<MixObject> &mix_objs);
    bool togglePageIconClickable(uint8_t page_index, bool clickable);
    bool toggleCurrentPageIconClickable(bool clickable);
    bool updateActiveSpot(void);
    bool updateByNewData(void);

    bool arrange(void);
    void hold(int id);
    void track(void);
    void letGo(void);
    int iconAt(const lv_obj_t *image) const;

    static void onEditTouchEventCallback(lv_event_t *event);
    static void onDataUpdateEventCallback(lv_event_t *event);
    static void onPageTouchEventCallback(lv_event_t *event);

    // Core
    base::Context &_system_context;
    const AppLauncherData &_data;

    int _table_current_page_index;
    uint8_t _table_page_icon_count_max;
    int _table_page_pad_row;
    int _table_page_pad_column;
    gui::LvObjSharedPtr _main_obj;
    gui::LvObjSharedPtr _table_obj;
    gui::LvObjSharedPtr _indicator_obj;
    std::vector <MixObject> _mix_objs;
    std::map <int, MixIcon> _id_mix_icon_map;
    std::vector<int> _order;
    Hooks _hooks;

    // Arranging
    bool _editing = false;
    bool _holding = false;
    bool _moved = false;                    // Since the finger went down
    bool _just_started = false;             // The same touch that started it doesn't end it
    int _held = -1;                         // Icon under the finger, or -1
    uint32_t _at_edge = 0;                  // Since when, or 0
    lv_point_t _pressed_at = {};
    lv_indev_t *_indev = nullptr;
    lv_obj_t *_ghost = nullptr;             // What follows the finger
    lv_obj_t *_done_button = nullptr;       // Deleted with the launcher
    lv_timer_t *_track_timer = nullptr;
};

} // namespace esp_brookesia::systems::phone

using ESP_Brookesia_AppLauncherData_t [[deprecated("Use `esp_brookesia::systems::phone::AppLauncherData` instead")]] =
    esp_brookesia::systems::phone::AppLauncherData;
using ESP_Brookesia_AppLauncher [[deprecated("Use `esp_brookesia::systems::phone::AppLauncher` instead")]] =
    esp_brookesia::systems::phone::AppLauncher;
