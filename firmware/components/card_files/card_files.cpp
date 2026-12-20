#include "card_files.hpp"

#include <algorithm>
#include <cstdio>
#include <deque>
#include <dirent.h>
#include <mutex>
#include <strings.h>
#include <sys/stat.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "storage_service.h"

namespace card_files {

static const char *TAG = "card_files";
static constexpr size_t MAX_LISTED = 200;

static SemaphoreHandle_t s_card;
static bool s_ready;                                    // Guarded by s_card
static std::mutex s_jobs_lock;
static std::deque<std::function<void()>> s_jobs;        // Guarded by s_jobs_lock, like the next one
static std::vector<std::function<void()>> s_card_jobs;
static TaskHandle_t s_task;

Hold::Hold()
{
    xSemaphoreTake(s_card, portMAX_DELAY);
}

Hold::~Hold()
{
    release();
}

Hold::operator bool() const
{
    return _held && s_ready;
}

void Hold::release()
{
    if (_held) {
        _held = false;
        xSemaphoreGive(s_card);
    }
}

static void task(void *)
{
    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        while (true) {
            std::function<void()> job;
            {
                std::lock_guard<std::mutex> guard(s_jobs_lock);
                if (s_jobs.empty()) {
                    break;
                }
                job = std::move(s_jobs.front());
                s_jobs.pop_front();
            }
            job();
        }
    }
}

static void on_card(storage_event_t event, void *)
{
    // Waits for an open file to close, so the card is free once this returns
    xSemaphoreTake(s_card, portMAX_DELAY);
    s_ready = event == STORAGE_EVENT_SD_MOUNTED;
    xSemaphoreGive(s_card);
    if (event == STORAGE_EVENT_SD_MOUNTED) {
        std::vector<std::function<void()>> jobs;
        {
            std::lock_guard<std::mutex> guard(s_jobs_lock);
            jobs = s_card_jobs;
        }
        for (auto &job : jobs) {
            run(job);
        }
    }
}

void start()
{
    s_card = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(s_card ? ESP_OK : ESP_ERR_NO_MEM);
    s_ready = storage_sd_is_mounted();
    // Reading and decoding must not hold up the screen
    if (xTaskCreatePinnedToCoreWithCaps(task, "card_files", 12 * 1024, nullptr, 2, &s_task, 0, MALLOC_CAP_SPIRAM)
            != pdPASS) {
        ESP_LOGE(TAG, "No memory for the card task");
        s_task = nullptr;
    }
    if (storage_add_listener(on_card, nullptr) != ESP_OK) {
        ESP_LOGE(TAG, "Can't follow the card");
    }
}

void run(std::function<void()> job)
{
    if (!s_task) {
        return;
    }
    {
        std::lock_guard<std::mutex> guard(s_jobs_lock);
        s_jobs.push_back(std::move(job));
    }
    xTaskNotifyGive(s_task);
}

void run_with_card(std::function<void()> job)
{
    {
        std::lock_guard<std::mutex> guard(s_jobs_lock);
        s_card_jobs.push_back(job);
    }
    run(std::move(job));
}

std::string full_path(const std::string &path)
{
    return std::string(STORAGE_SD_ROOT "/") + path;
}

std::string display_name(const std::string &path)
{
    std::string name = path.substr(path.rfind('/') + 1);
    name = name.substr(0, name.rfind('.'));
    std::replace(name.begin(), name.end(), '_', ' ');
    return name;
}

std::vector<std::string> list(const char *folder, std::initializer_list<const char *> endings)
{
    std::vector<std::string> found;
    Hold card;
    DIR *dir = card ? opendir(full_path(folder).c_str()) : nullptr;
    if (!dir) {
        return found;
    }
    while (const dirent *entry = readdir(dir)) {
        const std::string name = entry->d_name;
        // macOS leaves a "._name" beside files it copies
        if (entry->d_type == DT_DIR || name[0] == '.' || found.size() >= MAX_LISTED) {
            continue;
        }
        for (const char *ending : endings) {
            const size_t length = strlen(ending);
            if (name.size() > length && strcasecmp(name.c_str() + name.size() - length, ending) == 0) {
                found.push_back(std::string(folder) + "/" + name);
                break;
            }
        }
    }
    closedir(dir);
    std::sort(found.begin(), found.end(), [](const std::string &a, const std::string &b) {
        return strcasecmp(a.c_str(), b.c_str()) < 0;
    });
    return found;
}

Bytes read(const std::string &path, size_t max_size)
{
    Bytes bytes;
    Hold card;
    FILE *file = card ? fopen(full_path(path).c_str(), "rb") : nullptr;
    if (!file) {
        return bytes;
    }
    struct stat info;
    if (fstat(fileno(file), &info) == 0 && info.st_size > 0 && static_cast<size_t>(info.st_size) <= max_size) {
        // Whole cache lines, so the card driver can read into it directly
        const size_t size = info.st_size;
        std::shared_ptr<uint8_t> data(
            static_cast<uint8_t *>(heap_caps_aligned_alloc(64, (size + 63) / 64 * 64, MALLOC_CAP_SPIRAM)), free);
        if (data && fread(data.get(), 1, size, file) == size) {
            bytes.data = data;
            bytes.size = size;
        }
    }
    fclose(file);
    return bytes;
}

} // namespace card_files
