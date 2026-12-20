#include "bonobos.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <sys/stat.h>
#include <unistd.h>

#include "app_fonts.hpp"
#include "esp_log.h"
#include "flash_files.hpp"
#include "ha_link.hpp"
#include "haptic_service.h"
#include "package.hpp"
#include "round_ui.hpp"
#include "settings.hpp"
#include "control_panel.hpp"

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
