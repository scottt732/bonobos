#include "os_config.hpp"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>

#include "cJSON.h"
#include "esp_log.h"

namespace os_config {

static const char *TAG = "os_config";
static constexpr const char *PATH = "/flash/config.json";
static constexpr const char *NEW_PATH = "/flash/config.new";
static constexpr size_t MAX_SIZE = 16 * 1024;

static std::mutex s_lock;
static std::map<std::string, std::string> s_values;

void load()
{
    std::lock_guard<std::mutex> guard(s_lock);
    FILE *file = fopen(PATH, "rb");
    if (!file) {
        return;
    }
    std::string text(MAX_SIZE, '\0');
    text.resize(fread(text.data(), 1, text.size(), file));
    fclose(file);
    cJSON *root = cJSON_ParseWithLength(text.data(), text.size());
    if (!cJSON_IsObject(root)) {
        ESP_LOGW(TAG, "%s can't be read; using the defaults", PATH);
    }
    const cJSON *item;
    cJSON_ArrayForEach(item, root) {
        if (cJSON_IsString(item)) {
            s_values[item->string] = item->valuestring;
        }
    }
    cJSON_Delete(root);
}

std::optional<std::string> get(const char *key)
{
    std::lock_guard<std::mutex> guard(s_lock);
    auto found = s_values.find(key);
    return found == s_values.end() ? std::nullopt : std::optional(found->second);
}

static bool save(const std::map<std::string, std::string> &values)
{
    cJSON *root = cJSON_CreateObject();
    for (const auto &[name, text] : values) {
        cJSON_AddStringToObject(root, name.c_str(), text.c_str());
    }
    char *json = cJSON_Print(root);
    cJSON_Delete(root);

    // Written beside the old one first, so losing power never loses the settings
    FILE *file = json ? fopen(NEW_PATH, "wb") : nullptr;
    bool saved = file && fputs(json, file) >= 0;
    if (file) {
        saved = fclose(file) == 0 && saved;
    }
    saved = saved && rename(NEW_PATH, PATH) == 0;
    cJSON_free(json);
    if (!saved) {
        ESP_LOGE(TAG, "Saving %s failed", PATH);
    }
    return saved;
}

bool set(const char *key, const std::string &value)
{
    std::lock_guard<std::mutex> guard(s_lock);
    s_values[key] = value;
    return save(s_values);
}

bool set_all(const std::map<std::string, std::string> &values)
{
    std::lock_guard<std::mutex> guard(s_lock);
    auto all = s_values;
    for (const auto &[key, value] : values) {
        all[key] = value;
    }
    if (!save(all)) {
        return false;
    }
    s_values = std::move(all);
    return true;
}

} // namespace os_config
