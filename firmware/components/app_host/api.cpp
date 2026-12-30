#include "bonobos.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <sys/stat.h>
#include <unistd.h>

#include "app_fonts.hpp"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "flash_files.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ha_link.hpp"
#include "haptic_service.h"
#include "app_host.hpp"
#include "package.hpp"
#include "round_ui.hpp"
#include "settings.hpp"
#include "control_panel.hpp"
#include "xlinx/icons.hpp"
#include "xlinx/link.hpp"
#include "xlinx_link.hpp"

namespace round_ui = esp_brookesia::apps::round_ui;

static_assert(BOS_SCREEN == round_ui::SCREEN && BOS_COLOR_TEXT == round_ui::COLOR_TEXT &&
              BOS_COLOR_HINT == round_ui::COLOR_HINT && BOS_COLOR_ACCENT == round_ui::COLOR_ACCENT);

// Settings

static constexpr size_t MAX_SETTINGS = 64 * 1024;

static std::string data_folder(const std::string &id)
{
    return std::string(flash_files::ROOT) + "/data/" + id;
}

bos_self::bos_self(std::string app_id): id(std::move(app_id))
{
    if (const auto saved = app_host::read_whole_file(data_folder(id) + "/settings.json", MAX_SETTINGS)) {
        settings = cJSON_ParseWithLength(saved->data(), saved->size());
    }
    if (!cJSON_IsObject(settings)) {
        cJSON_Delete(settings);
        settings = cJSON_CreateObject();
    }
}

bos_self::~bos_self()
{
    save();
    cJSON_Delete(settings);
    bos_xlinx_draws(this, nullptr);
}

std::string bos_self::folder() const
{
    return data_folder(id);
}

void bos_self::save()
{
    if (!changed) {
        return;
    }
    changed = false;
    const std::string folder = this->folder(), path = folder + "/settings.json", incoming = folder + "/settings.tmp";
    mkdir((std::string(flash_files::ROOT) + "/data").c_str(), 0775);
    mkdir(folder.c_str(), 0775);
    char *text = cJSON_Print(settings);
    FILE *file = text ? fopen(incoming.c_str(), "wb") : nullptr;
    bool saved = file && fputs(text, file) >= 0;
    if (file) {
        saved = fclose(file) == 0 && saved;
    }
    cJSON_free(text);
    if (!saved || rename(incoming.c_str(), path.c_str()) != 0) {
        ESP_LOGE(id.c_str(), "The settings could not be saved");
        unlink(incoming.c_str());
    }
}

static void set(bos_self_t *self, const char *name, cJSON *value)
{
    const cJSON *old = cJSON_GetObjectItemCaseSensitive(self->settings, name);
    if (cJSON_Compare(old, value, true)) {
        cJSON_Delete(value);
        return;
    }
    if (old) {
        cJSON_ReplaceItemInObjectCaseSensitive(self->settings, name, value);
    } else {
        cJSON_AddItemToObject(self->settings, name, value);
    }
    self->changed = true;
}

int bos_get_int(bos_self_t *self, const char *name, int otherwise)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(self->settings, name);
    return cJSON_IsNumber(item) ? item->valueint : otherwise;
}

void bos_set_int(bos_self_t *self, const char *name, int value)
{
    set(self, name, cJSON_CreateNumber(value));
}

size_t bos_get_text(bos_self_t *self, const char *name, const char *otherwise, char *text, size_t size)
{
    const char *found = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(self->settings, name));
    return strlcpy(text, found ? found : otherwise, size);
}

void bos_set_text(bos_self_t *self, const char *name, const char *text)
{
    set(self, name, cJSON_CreateString(text));
}

void bos_log(bos_self_t *self, const char *format, ...)
{
    char line[160];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    ESP_LOGI(self->id.c_str(), "%s", line);
}

void bos_memory(bos_memory_t *memory)
{
    // The one that draws, also when the dial's task asks. The LVGL adapter names it so, and keeps it for as long as the device runs
    static TaskHandle_t s_lvgl;
    s_lvgl = s_lvgl ? s_lvgl : xTaskGetHandle("lvgl");
    *memory = {
        .free = heap_caps_get_free_size(MALLOC_CAP_DEFAULT),
        .free_inside = heap_caps_get_free_size(MALLOC_CAP_DEFAULT | MALLOC_CAP_INTERNAL),
        .stack_never_used = s_lvgl ? uxTaskGetStackHighWaterMark(s_lvgl) : 0,
    };
}

void bos_buzz(const uint16_t *pattern_ms, size_t count)
{
    haptic_play(pattern_ms, count);
}

void bos_hide_microphone(bool hidden)
{
    control_panel::set_hidden(hidden);
}

void bos_menu(bos_self_t *self, void (*fill)(lv_obj_t *page), void (*turn)(int steps))
{
    self->menu = {fill, turn};
    if (self->in_front) {
        control_panel::set_menu(self->menu);
    }
}

void bos_two_fingers(bos_self_t *self, void (*on)(bos_two_fingers_t what))
{
    self->two_fingers = on;
}

void bos_menu_close(bos_self_t *self)
{
    if (self->in_front) {
        control_panel::close_menu();
    }
}

// Home Assistant

int bos_ha_watch(const char *entity)
{
    return static_cast<int>(ha_link::watch(entity));
}

void bos_ha_get(int entity, bos_ha_state_t *state)
{
    const ha_link::Snapshot now = ha_link::get(entity);
    *state = {.connected = now.connected, .connected_ms = now.connected_ms, .known = now.known, .state = {}};
    strlcpy(state->state, now.state.c_str(), sizeof(state->state));
}

uint32_t bos_ha_call(const char *name, const bos_ha_field_t *fields, size_t count)
{
    return bos_ha_call_and_ask(name, fields, count, "");
}

uint32_t bos_ha_call_and_ask(const char *name, const bos_ha_field_t *fields, size_t count, const char *answer)
{
    ha_link::Action action{.name = name, .data = {}, .templates = {}, .answer = answer};
    for (size_t i = 0; i < count; i++) {
        (fields[i].is_template ? action.templates : action.data).emplace_back(fields[i].name, fields[i].value);
    }
    return ha_link::call(std::move(action));
}

bos_ha_result_t bos_ha_result(uint32_t call)
{
    switch (ha_link::call_state(call)) {
    case ha_link::CallState::Done:
        return BOS_HA_DONE;
    case ha_link::CallState::Failed:
        return BOS_HA_FAILED;
    case ha_link::CallState::Lost:
        return BOS_HA_LOST;
    case ha_link::CallState::Waiting:
        break;
    }
    return BOS_HA_WAITING;
}

int bos_ha_watch_attribute(const char *entity, const char *attribute)
{
    return static_cast<int>(ha_link::watch(std::string(entity) + '#' + attribute));
}

size_t bos_ha_get_text(int entity, char *text, size_t size)
{
    return strlcpy(text, ha_link::get(entity).state.c_str(), size);
}

uint32_t bos_ha_ask(const char *question)
{
    // Templates are only rendered along with an action that returns something. This one just reads, and finds nothing.
    static constexpr bos_ha_field_t NOTHING[] = {
        {"start_time", "2026-01-01 00:00:00", false}, {"end_time", "2026-01-01 00:05:00", false},
        {"statistic_ids", "sensor.bonobos_none", false}, {"period", "hour", false}, {"types", "mean", false},
    };
    return bos_ha_call_and_ask("recorder.get_statistics", NOTHING, std::size(NOTHING), question);
}

size_t bos_ha_answer(uint32_t call, char *text, size_t size)
{
    cJSON *json = cJSON_Parse(ha_link::call_data(call).c_str());
    const cJSON *response = cJSON_GetObjectItemCaseSensitive(json, "response");
    size_t length;
    if (const char *plain = cJSON_GetStringValue(response)) {
        length = strlcpy(text, plain, size);
    } else {
        char *printed = response ? cJSON_PrintUnformatted(response) : nullptr;      // A number or a list
        length = strlcpy(text, printed ? printed : "", size);
        cJSON_free(printed);
    }
    cJSON_Delete(json);
    return length;
}

bool bos_ha_actions_answered(void)
{
    return ha_link::actions_answered();
}

// Looks

const lv_font_t *bos_font(int size)
{
    return app_fonts::get(std::min(size, 44));
}

const lv_font_t *bos_font_text(void)
{
    return app_fonts::text();
}

const lv_font_t *bos_font_symbols(int size)
{
    return app_fonts::built_in(std::min(size, 44));
}

const lv_font_t *bos_font_icons(int size)
{
    return app_fonts::icons(std::clamp(size, 12, 96));
}

bool bos_icon(const char *name, char text[4])
{
    text[0] = 0;
    return xlinx::icon_text(name, text);
}

lv_obj_t *bos_ui_plain(lv_obj_t *parent)
{
    return round_ui::create_plain(parent);
}

lv_obj_t *bos_ui_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color)
{
    return round_ui::create_label(parent, font, color);
}

lv_obj_t *bos_ui_title(lv_obj_t *page, const char *title, lv_event_cb_t back, void *user_data)
{
    return round_ui::create_title(page, title, back, user_data);
}

lv_obj_t *bos_ui_column(lv_obj_t *page)
{
    return round_ui::create_column(page);
}

void bos_ui_scroll(lv_obj_t *column, int steps)
{
    round_ui::scroll_column(column, steps);
}

lv_obj_t *bos_ui_row(lv_obj_t *column, const char *title, const char *value, lv_event_cb_t tapped, void *user_data)
{
    lv_obj_t *row = round_ui::create_row(column, nullptr, title, value, true).obj;
    lv_obj_add_event_cb(row, tapped, LV_EVENT_CLICKED, user_data);
    return row;
}

lv_obj_t *bos_ui_button(lv_obj_t *parent, const char *text, bool danger, lv_event_cb_t tapped, void *user_data)
{
    return round_ui::create_button(parent, nullptr, text, danger, tapped, user_data);
}

lv_obj_t *bos_ui_note(lv_obj_t *column, const char *text)
{
    lv_obj_t *note = round_ui::create_note(column);
    lv_label_set_text(note, text);
    return note;
}

void bos_ui_set_enabled(lv_obj_t *control, bool enabled)
{
    round_ui::set_enabled(control, enabled);
}

// xlinx

// This copy needs no lock of its own: apps are only called with the display lock held, also from the dial's task.
// What is read within one tick may come from different versions; the next tick puts that right.
static xlinx::LinkState::View s_xlinx;
static bool s_xlinx_stale = true;

static const xlinx::LinkState::View &xlinx_view()
{
    if (s_xlinx_stale || xlinx::Link::version() != s_xlinx.version) {
        s_xlinx = xlinx::Link::view();
        s_xlinx_stale = false;
    }
    return s_xlinx;
}

// Cut between characters, so that half of one is never drawn
template<size_t SIZE> static void copy_text(char (&to)[SIZE], const std::string &from)
{
    size_t length = std::min(from.size(), SIZE - 1);
    if (length < from.size()) {
        while (length > 0 && (static_cast<unsigned char>(from[length]) & 0xC0) == 0x80) {
            --length;
        }
    }
    std::memcpy(to, from.data(), length);
    to[length] = 0;
}

// A cut address would fetch something else, and a cut id would name something else
template<size_t SIZE> static bool copy_whole(char (&to)[SIZE], const std::string &from)
{
    const bool fits = from.size() < SIZE;
    strlcpy(to, fits ? from.c_str() : "", SIZE);
    return fits;
}

void bos_xlinx_status(bos_xlinx_status_t *status)
{
    const xlinx::LinkState::View &v = xlinx_view();
    *status = {};
    status->connected = v.connected;
    status->depth = v.state.depth;
    strlcpy(status->device_id, xlinx_link::device_id().c_str(), sizeof status->device_id);
    strlcpy(status->scene_id, v.state.scene_id.c_str(), sizeof status->scene_id);
    strlcpy(status->bound_app_id, v.state.bound_app_id.c_str(), sizeof status->bound_app_id);
    status->version = v.version;
}

bool bos_xlinx_trouble(bos_xlinx_trouble_t *trouble)
{
    const xlinx::Trouble *t = xlinx_view().trouble;
    *trouble = {};
    if (!t) {
        return false;
    }
    copy_text(trouble->title, t->title);
    copy_text(trouble->help, t->help);
    return true;
}

void bos_xlinx_scene_info(bos_xlinx_scene_info_t *info)
{
    const xlinx::LinkState::View &v = xlinx_view();
    *info = {};
    strlcpy(info->type, v.state.unreadable ? "unreadable" : v.state.scene_type.c_str(), sizeof info->type);
    info->selected_index = -1;
    info->total = -1;
    if (const auto &g = v.state.gallery) {
        info->count = static_cast<int>(g->items.size());
        info->selected_index = v.shown;
        info->window_start = g->window_start;
        info->total = g->total;
        info->more = g->more;
        info->app_away = g->app_away;
    } else if (const auto &r = v.state.rows) {
        info->count = static_cast<int>(r->items.size());
        info->selected_index = v.shown;
        info->window_start = r->window_start;
        info->total = r->total;
        info->more = r->more;
        info->app_away = r->app_away;
    }
    info->version = v.version;
}

bool bos_xlinx_item(int index, bos_xlinx_item_t *item)
{
    const xlinx::LinkState::View &v = xlinx_view();
    if (const auto &r = v.state.rows) {
        if (index < 0 || static_cast<size_t>(index) >= r->items.size()) {
            return false;
        }
        copy_text(item->id, r->items[static_cast<size_t>(index)].id);
        copy_text(item->label, r->items[static_cast<size_t>(index)].label);
        item->image[0] = 0;
        return true;
    }
    if (!v.state.gallery || index < 0 || static_cast<size_t>(index) >= v.state.gallery->items.size()) {
        return false;
    }
    const xlinx::GalleryItem &from = v.state.gallery->items[static_cast<size_t>(index)];
    copy_text(item->id, from.id);
    copy_text(item->label, from.label);
    copy_whole(item->image, from.image);
    return true;
}

static uint32_t s_marks_version = UINT32_MAX;    // Of the view whose marks an app has read, so it draws them and a tap may change one

bool bos_xlinx_item_mark(int index, bos_xlinx_item_mark_t *mark)
{
    const xlinx::DeviceState &s = xlinx_view().state;
    *mark = {};
    if (index < 0) {
        return false;
    }
    const auto at = static_cast<size_t>(index);
    if (s.rows && at < s.rows->items.size()) {
        copy_text(mark->state, s.rows->items[at].state);
        return true;
    }
    if (!s.gallery || at >= s.gallery->items.size()) {
        return false;
    }
    s_marks_version = s_xlinx.version;
    const xlinx::GalleryItem &from = s.gallery->items[at];
    mark->has_state = from.on.has_value();
    mark->on = from.on.value_or(false);
    copy_text(mark->state, from.state);
    return true;
}

void bos_xlinx_turn(int steps)
{
    xlinx::Link::turn(steps);
}

bool bos_xlinx_list(bos_xlinx_list_t *list)
{
    const xlinx::DeviceState &s = xlinx_view().state;
    *list = {};
    if (const auto &g = s.gallery) {
        copy_text(list->affordance, g->affordance);
        list->loading = g->loading;
        return true;
    }
    if (const auto &r = s.rows) {
        copy_text(list->affordance, r->affordance);
        copy_text(list->prompt, r->prompt);
        list->loading = r->loading;
        return true;
    }
    return false;
}

bool bos_xlinx_panel(bos_xlinx_panel_t *panel)
{
    const xlinx::LinkState::View &v = xlinx_view();
    *panel = {};
    panel->selected_index = -1;
    if (!v.state.panel) {
        return false;
    }
    const xlinx::Panel &from = *v.state.panel;
    copy_text(panel->title, from.title);
    copy_text(panel->text, from.text);
    copy_whole(panel->image, from.image);
    panel->count = static_cast<int>(from.entries.size());
    panel->selected_index = v.shown;
    panel->app_away = from.app_away;
    return true;
}

bool bos_xlinx_entry(int index, bos_xlinx_entry_t *entry)
{
    const xlinx::DeviceState &s = xlinx_view().state;
    *entry = {};
    if (!s.panel || index < 0 || static_cast<size_t>(index) >= s.panel->entries.size()) {
        return false;
    }
    const xlinx::PanelEntry &from = s.panel->entries[static_cast<size_t>(index)];
    const bool named = copy_whole(entry->id, from.id);
    copy_text(entry->label, from.label);
    entry->enabled = from.enabled && named;
    entry->has_state = from.on.has_value();
    entry->on = from.on.value_or(false);
    return true;
}

bool bos_xlinx_entry_icon(int index, char name[49], bool *alone)
{
    const xlinx::DeviceState &s = xlinx_view().state;
    name[0] = 0;
    *alone = false;
    if (!s.panel || index < 0 || static_cast<size_t>(index) >= s.panel->entries.size()) {
        return false;
    }
    const xlinx::PanelEntry &from = s.panel->entries[static_cast<size_t>(index)];
    if (from.icon.empty() || from.icon.size() > 48) {
        return false;
    }
    strlcpy(name, from.icon.c_str(), 49);
    *alone = from.icon_alone;
    return true;
}

bool bos_xlinx_entry_more(int index, bos_xlinx_entry_more_t *more)
{
    const xlinx::DeviceState &s = xlinx_view().state;
    *more = {};
    if (!s.panel || index < 0 || static_cast<size_t>(index) >= s.panel->entries.size()) {
        return false;
    }
    const xlinx::PanelEntry &from = s.panel->entries[static_cast<size_t>(index)];
    more->reads = from.reads;
    more->assumed = from.assumed;
    more->read_first = from.read_first;
    return true;
}

void bos_xlinx_shows_all_of(const char *title, const char *text)
{
    // What an app read within one tick may come from different versions, and its copy may be cut. So its words say which it was
    const xlinx::DeviceState &s = xlinx_view().state;
    const bool all = title && text && s.panel && s.panel->title == title && s.panel->text == text;
    xlinx::Link::shows_all_of(all ? s.view : "");
}

bool bos_xlinx_value_assumed(void)
{
    const xlinx::DeviceState &s = xlinx_view().state;
    return s.value && s.value->assumed;
}

bool bos_xlinx_value(bos_xlinx_value_t *value)
{
    const xlinx::LinkState::View &v = xlinx_view();
    *value = {};
    if (!v.state.value) {
        return false;
    }
    const xlinx::Value &from = *v.state.value;
    copy_text(value->title, from.title);
    copy_whole(value->image, from.image);
    copy_text(value->unit, from.unit);
    value->value = v.value;
    value->min = from.min;
    value->max = from.max;
    value->step = from.step;
    value->app_away = from.app_away;
    return true;
}

bool bos_xlinx_value_more(bos_xlinx_value_more_t *more)
{
    const xlinx::DeviceState &s = xlinx_view().state;
    *more = {};
    if (!s.value) {
        return false;
    }
    copy_text(more->caption, s.value->caption);
    if (const std::optional<xlinx::Tap> &tap = s.value->tap; tap) {
        more->has_tap = true;
        copy_text(more->tap_label, tap->label);
        copy_whole(more->tap_icon, tap->icon);
        more->tap_enabled = tap->enabled;
        more->tap_has_state = tap->on.has_value();
        more->tap_on = tap->on.value_or(false);
    }
    return true;
}

bool bos_xlinx_notice(bos_xlinx_notice_t *notice)
{
    const xlinx::DeviceState &s = xlinx_view().state;
    *notice = {};
    if (!s.notice || !copy_whole(notice->id, s.notice->id)) {
        return false;
    }
    copy_text(notice->text, s.notice->text);
    notice->ok = s.notice->ok;
    return true;
}

bool bos_xlinx_notice_opens(char target[64])
{
    const xlinx::DeviceState &s = xlinx_view().state;
    std::memset(target, 0, 64);
    if (!s.notice || s.notice->opens.empty() || s.notice->opens.size() >= 64) {
        return false;                   // Cut, it would be another one
    }
    std::memcpy(target, s.notice->opens.data(), s.notice->opens.size());
    return true;
}

bool bos_xlinx_waiting(bos_xlinx_waiting_t *waiting)
{
    const xlinx::DeviceState &s = xlinx_view().state;
    *waiting = {};
    if (!s.waiting) {
        return false;
    }
    waiting->count = s.waiting->count;
    waiting->urgent = s.waiting->urgent;
    copy_whole(waiting->opens, s.waiting->opens);
    return true;
}

bool bos_xlinx_menu(bos_xlinx_menu_t *menu)
{
    const xlinx::LinkState::View &v = xlinx_view();
    *menu = {};
    if (!v.state.menu) {
        return false;
    }
    const xlinx::Menu &from = *v.state.menu;
    copy_text(menu->label, from.label);
    menu->open = from.open;
    // Scenes from before a gesture keep arriving after it. Nothing made since the start leaves nothing to wait for.
    menu->answered = v.menu_input == 0 || (from.ack && from.ack->boot == xlinx_link::boot() && from.ack->n >= v.menu_input);
    return true;
}

const char *bos_xlinx_state(size_t *length)
{
    const std::shared_ptr<const std::string> &said = xlinx_view().said;     // Lives as long as the copy of the view
    if (said) {
        s_marks_version = s_xlinx.version;
    }
    if (length) {
        *length = said ? said->size() : 0;
    }
    return said ? said->c_str() : nullptr;
}

void bos_xlinx_ahead(bos_xlinx_ahead_t *ahead)
{
    const xlinx::LinkState::View &v = xlinx_view();
    *ahead = {v.shown, v.value, v.state.panel && v.state.panel->editing};
}

bool bos_xlinx_ahead_of(const char *range, double *value)
{
    const auto &panel = xlinx_view().state.panel;
    if (!panel || !range) {
        return false;
    }
    for (const xlinx::PanelEntry &entry : panel->entries) {
        if (entry.range && entry.range->ahead && entry.range->affordance == range) {
            *value = *entry.range->ahead;
            return true;
        }
    }
    return false;
}

bool bos_xlinx_draws(bos_self_t *self, const char *json)
{
    static const bos_self_t *s_by = nullptr;    // The one whose words count: the last that said any
    if (!json) {
        if (s_by == self) {
            s_by = nullptr;
            xlinx::Link::draws("");
        }
        return true;
    }
    if (!xlinx::Link::draws(json)) {
        ESP_LOGW(self->id.c_str(), "This board can't show what the app says that it draws");
        return false;
    }
    s_by = self;
    return true;
}

void bos_xlinx_drag(const char *range, double share, const char *view)
{
    if (range && view) {
        xlinx::Link::drag(range, share, view);
    }
}

void bos_xlinx_press(const char *component)
{
    xlinx::Link::press(component, false);
}

void bos_xlinx_touch(const char *component, const char *gesture, const char *target)
{
    if (component && gesture) {
        // Of what the app read last, which is what the person saw
        const bool on_picture = s_marks_version == s_xlinx.version && (!target || !*target) && std::strcmp(component, "screen_touch") == 0;
        xlinx::Link::gesture(component, gesture, target ? target : "", on_picture ? s_xlinx.marked_item() : "");
        s_xlinx_stale = true;       // bos_xlinx_menu() needs its number, which alone doesn't raise the version
    }
}
