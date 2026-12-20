#include "flash_files.hpp"

#include "esp_littlefs.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace flash_files {

static const char *TAG = "flash_files";

esp_err_t init()
{
    esp_vfs_littlefs_conf_t config = {};
    config.base_path = ROOT;
    config.partition_label = "apps";
    // Never format by itself: that would silently remove everything installed
    esp_err_t err = esp_vfs_littlefs_register(&config);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Not available: %s. Run `tools/bonobos.py flash --files`", esp_err_to_name(err));
        return err;
    }
    size_t total = 0, used = 0;
    esp_littlefs_info("apps", &total, &used);
    ESP_LOGI(TAG, "%u of %u KB used", (unsigned)(used / 1024), (unsigned)(total / 1024));
    return ESP_OK;
}

void run(std::function<void()> job)
{
    auto *copy = new std::function<void()>(std::move(job));
    if (xTaskCreatePinnedToCore([](void *arg) {
        auto *job = static_cast<std::function<void()> *>(arg);
        (*job)();
        delete job;
        vTaskDelete(nullptr);
    }, "flash_files", 8 * 1024, copy, 2, nullptr, 0) != pdPASS) {
        (*copy)();
        delete copy;
    }
}

} // namespace flash_files
