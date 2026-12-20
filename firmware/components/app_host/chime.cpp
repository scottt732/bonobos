#include "bonobos.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "audio_service.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "haptic_service.h"
#include "voice.hpp"

static constexpr int RATE = 16000;
static constexpr size_t BLOCK = RATE / 50;      // 20 ms
static constexpr float LOUDNESS = 22000;

static TaskHandle_t s_task;

static bool nobody_talks(void *)
{
    return voice::status().state == voice::State::Idle;
}

// Three rising notes of a bell: loud at once, then fading
static float bell(float seconds)
{
    static constexpr struct { float at, pitch; } NOTES[] = {{0, 1047}, {0.16f, 1319}, {0.32f, 1568}};
    float sum = 0;
    for (const auto &note : NOTES) {
        const float t = seconds - note.at;
        if (t > 0) {
            const float turn = 2 * static_cast<float>(M_PI) * note.pitch * t;
            sum += std::min(t * 400, 1.0f) * expf(-5 * t) * (sinf(turn) + 0.3f * sinf(2.76f * turn));
        }
    }
    return std::clamp(sum * 0.7f, -1.0f, 1.0f);
}

static void chime_task(void *)
{
    static const audio_client_config_t CONFIG = {.name = "chime", .on_preempt = nullptr, .user_ctx = nullptr};
    audio_client_handle_t audio;
    if (audio_client_register(&CONFIG, &audio) != ESP_OK) {
        vTaskDelete(nullptr);
    }
    static int16_t stereo[BLOCK * 2];
    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (audio_client_acquire_if(audio, nobody_talks, nullptr) != ESP_OK) {
            continue;
        }
        static constexpr size_t LENGTH = RATE * 12 / 10;
        for (size_t at = 0; at < LENGTH + RATE / 5; at += BLOCK) {      // Silence pushes the end out
            for (size_t i = 0; i < BLOCK; i++) {
                const float value = at + i < LENGTH ? bell(static_cast<float>(at + i) / RATE) * LOUDNESS : 0;
                stereo[2 * i] = stereo[2 * i + 1] = static_cast<int16_t>(value);
            }
            if (audio_client_write(audio, stereo, sizeof(stereo)) != ESP_OK) {
                break;          // Someone started talking to the device
            }
        }
        audio_client_release(audio);
    }
}

void bos_chime(void)
{
    if (!nobody_talks(nullptr)) {
        return;
    }
    static constexpr uint16_t BUZZ[] = {200, 100, 200, 100, 200};
    haptic_play(BUZZ, std::size(BUZZ));
    if (!s_task) {
        xTaskCreatePinnedToCore(chime_task, "chime", 4096, nullptr, 7, &s_task, 0);
    }
    if (s_task) {
        xTaskNotifyGive(s_task);
    }
}
