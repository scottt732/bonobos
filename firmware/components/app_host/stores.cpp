#include "stores.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <utility>
#include <unistd.h>

#include "cJSON.h"
#include "esp_log.h"
#include "esp_secure_boot.h"
#include "flash_files.hpp"
#include "app_host.hpp"
#include "package.hpp"

namespace stores {

static const char *TAG = "stores";
static constexpr size_t MAX_FILE = 64 * 1024;
static constexpr size_t KEY_SIZE = 64;
static const Store OFFICIAL = {
    .key = "43d0425547e0869cdcc30ac940dc81ad02d659d6e75c4f2f418cee462138ad00",
    .name = "BonobOS Marketplace",
    .repository = "scottt732/bonobos-marketplace",
};

static std::mutex s_mutex;
static std::vector<Store> s_added;

static std::string path(const char *name)
{
    return std::string(flash_files::ROOT) + "/" + name;
}

static std::string text_of(const cJSON *item, const char *name)
{
    const char *text = cJSON_GetStringValue(cJSON_GetObjectItem(item, name));
    return text ? text : "";
}

const std::string &own_key()
{
    static const std::string s_key = [] {
        esp_image_sig_public_key_digests_t keys = {};
        const bool found = esp_secure_boot_get_signature_blocks_for_running_app(true, &keys) == ESP_OK && keys.num_digests > 0;
        return found ? app_host::to_hex(std::string(reinterpret_cast<const char *>(keys.key_digests[0]), 32)) : std::string();
    }();
    return s_key;
}

void load()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    const auto saved = app_host::read_whole_file(path("stores.json"), MAX_FILE);
    cJSON *root = saved ? cJSON_ParseWithLength(saved->data(), saved->size()) : nullptr;
    const cJSON *item;
    s_added.clear();
    cJSON_ArrayForEach(item, root) {
        Store store = {text_of(item, "key"), text_of(item, "name"), text_of(item, "repository")};
        if (store.key.size() == KEY_SIZE) {
            s_added.push_back(std::move(store));
        }
    }
    cJSON_Delete(root);
}

static bool save()
{
    cJSON *root = cJSON_CreateArray();
    for (const Store &store : s_added) {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "key", store.key.c_str());
        cJSON_AddStringToObject(item, "name", store.name.c_str());
        cJSON_AddStringToObject(item, "repository", store.repository.c_str());
        cJSON_AddItemToArray(root, item);
    }
    char *json = cJSON_Print(root);
    cJSON_Delete(root);
    const std::string incoming = path("stores.new");
    FILE *file = json ? fopen(incoming.c_str(), "wb") : nullptr;
    bool saved = file && fputs(json, file) >= 0;
    if (file) {
        saved = fclose(file) == 0 && saved;
    }
    cJSON_free(json);
    saved = saved && rename(incoming.c_str(), path("stores.json").c_str()) == 0;
    if (!saved) {
        ESP_LOGE(TAG, "The stores could not be saved");
        unlink(incoming.c_str());
    }
    return saved;
}

bool trusted(const std::string &key)
{
    if (key.size() != KEY_SIZE) {
        return false;
    }
    std::lock_guard<std::mutex> lock(s_mutex);
    return key == own_key() || key == OFFICIAL.key ||
           std::any_of(s_added.begin(), s_added.end(), [&](const Store &store) { return store.key == key; });
}

std::vector<Store> list()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    std::vector<Store> all = {OFFICIAL};
    all.insert(all.end(), s_added.begin(), s_added.end());
    return all;
}

bool add(const Store &store)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    if (store.key.size() != KEY_SIZE || store.key == OFFICIAL.key || store.key == own_key()) {
        return false;
    }
    const std::vector<Store> before = s_added;
    std::erase_if(s_added, [&](const Store &old) { return old.key == store.key; });
    s_added.push_back(store);
    if (!save()) {
        s_added = before;
        return false;
    }
    ESP_LOGI(TAG, "Allowed %s (%s)", store.name.c_str(), code(store.key).c_str());
    return true;
}

bool remove(const std::string &key)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    const std::vector<Store> before = s_added;
    if (std::erase_if(s_added, [&](const Store &old) { return old.key == key; }) == 0) {
        return false;
    }
    if (!save()) {
        s_added = before;
        return false;
    }
    return true;
}

bool set_repository(const std::string &key, const std::string &repository)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    for (Store &store : s_added) {
        if (store.key == key) {
            const std::string before = std::exchange(store.repository, repository);
            if (before != repository && !save()) {
                store.repository = before;
                return false;
            }
            return true;
        }
    }
    return key == OFFICIAL.key && repository == OFFICIAL.repository;
}

bool valid(const Store &store)
{
    const auto all = [](const std::string &text, auto allowed) { return std::all_of(text.begin(), text.end(), allowed); };
    return store.key.size() == KEY_SIZE && all(store.key, [](unsigned char c) { return isdigit(c) || (c >= 'a' && c <= 'f'); }) &&
           store.repository.size() <= 140 &&
           (store.repository.empty() || std::count(store.repository.begin(), store.repository.end(), '/') == 1) &&
           all(store.repository, [](unsigned char c) { return isalnum(c) || strchr("-_./", c); });
}

std::string code(const std::string &key)
{
    std::string text;
    for (size_t i = 0; i < 16 && i < key.size(); i++) {
        text += i && i % 4 == 0 ? " " : "";
        text += static_cast<char>(toupper(static_cast<unsigned char>(key[i])));
    }
    return text;
}

} // namespace stores
