#include "updater.hpp"

#include <algorithm>
#include <cstring>

#include "board_id.h"
#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_rom_sys.h"
#include "esp_system.h"

namespace updater {

static const char *TAG = "updater";
static constexpr size_t SAVE_SIZE = 256 * 1024;     // Whole 64 KB blocks, which erase much faster than sectors
static constexpr int CONFIRM_S = 20;            // With a network, so that it can update again
static constexpr int CONFIRM_OFFLINE_S = 180;   // The network may simply be down

size_t max_size()
{
    const esp_partition_t *slot = esp_ota_get_next_update_partition(nullptr);
    return slot ? slot->size : 0;
}

const char *board()
{
    return custom_app_desc.board;
}

static constexpr size_t APP = sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t);

std::string version_of(const uint8_t *firmware, size_t size)
{
    esp_app_desc_t app;
    if (size < APP + sizeof(app)) {
        return "";
    }
    memcpy(&app, firmware + APP, sizeof(app));
    return app.magic_word == ESP_APP_DESC_MAGIC_WORD ? std::string(app.version, strnlen(app.version, sizeof(app.version))) : "";
}

std::string board_of(const uint8_t *firmware, size_t size)
{
    board_id_t id;
    if (size < APP + sizeof(esp_app_desc_t) + sizeof(id)) {
        return "";
    }
    memcpy(&id, firmware + APP + sizeof(esp_app_desc_t), sizeof(id));
    return id.magic == BOARD_ID_MAGIC ? std::string(id.board, strnlen(id.board, sizeof(id.board))) : "";
}

const char *save(const uint8_t *firmware, size_t size, const std::function<bool(int percent)> &progress)
{
    const esp_partition_t *slot = esp_ota_get_next_update_partition(nullptr);
    esp_app_desc_t app;
    if (!slot || size > slot->size || size < APP + sizeof(app)) {
        return "That firmware has the wrong size.";
    }
    memcpy(&app, firmware + APP, sizeof(app));
    if (app.magic_word != ESP_APP_DESC_MAGIC_WORD ||
            strncmp(app.project_name, esp_app_get_description()->project_name, sizeof(app.project_name)) != 0) {
        return "That is not firmware for the device.";
    }
    const std::string other = board_of(firmware, size);
    if (!other.empty() && other != board()) {
        return "That firmware is for another board.";
    }
    esp_ota_handle_t ota;
    esp_err_t err = esp_ota_begin(slot, OTA_WITH_SEQUENTIAL_WRITES, &ota);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Cannot start: %s", esp_err_to_name(err));
        return err == ESP_ERR_OTA_ROLLBACK_INVALID_STATE ? "The last update is still settling in. Try again in a minute."
                                                         : "The update could not be saved.";
    }
    for (size_t done = 0; done < size && err == ESP_OK;) {
        const size_t piece = std::min<size_t>(SAVE_SIZE, size - done);
        err = esp_ota_write(ota, firmware + done, piece);
        done += piece;
        if (err == ESP_OK && !progress(static_cast<int>(100ULL * done / size))) {
            esp_ota_abort(ota);
            return "Cancelled on the device.";
        }
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Not saved: %s", esp_err_to_name(err));
        esp_ota_abort(ota);
        return "The update could not be saved.";
    }
    err = esp_ota_end(ota);             // Checks the signature
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Not accepted: %s", esp_err_to_name(err));
        return "That firmware is damaged or not signed with your key.";
    }
    return esp_ota_set_boot_partition(slot) == ESP_OK ? nullptr : "The update could not be started.";
}

bool confirmed()
{
    esp_ota_img_states_t state;
    return esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) != ESP_OK || state != ESP_OTA_IMG_PENDING_VERIFY;
}

void confirm_running(bool connected)
{
    static bool s_done = false;
    static int s_seconds = 0;
    if (s_seconds == 0) {
        ESP_LOGI(TAG, "Running %s from %s", esp_app_get_description()->version, esp_ota_get_running_partition()->label);
        // Says why, also when it was other firmware that crashed and this one took its place
        const esp_reset_reason_t reason = esp_reset_reason();
        if (reason != ESP_RST_SW && reason != ESP_RST_POWERON) {
            ESP_LOGW(TAG, "Not a planned restart. The chip's reasons for its cores: %d and %d", static_cast<int>(esp_rom_get_reset_reason(0)),
                     static_cast<int>(esp_rom_get_reset_reason(1)));
            ESP_LOGW(TAG, "Not a planned restart: %s (%d)", reason == ESP_RST_PANIC ? "crash" :
                     reason == ESP_RST_INT_WDT || reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT ? "hung" :
                     reason == ESP_RST_BROWNOUT ? "too little power" : "other", reason);
        }
    }
    if (s_done || ++s_seconds < CONFIRM_S || (!connected && s_seconds < CONFIRM_OFFLINE_S)) {
        return;
    }
    s_done = true;
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
            state == ESP_OTA_IMG_PENDING_VERIFY) {
        ESP_LOGI(TAG, "The new firmware works; keeping it: %s",
                 esp_err_to_name(esp_ota_mark_app_valid_cancel_rollback()));
    }
}

} // namespace updater
