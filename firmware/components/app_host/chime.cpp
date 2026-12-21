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

// What the task plays: a function of time and how many samples of it
struct Sound {
    float (*sample)(float seconds);
    size_t length;
};

// Bits of the task's notification
static constexpr uint32_t CHIME = 1, TONES = 2;

// The notes of bos_tones(). Written on the LVGL task, read by the chime task after it was notified.
static bos_tone_t s_tones[16];
static size_t s_tone_count;
static float s_tone_starts[std::size(s_tones) + 1];

// Each note a soft bell, back to back
static float tones(float seconds)
{
    size_t i = 0;
    while (i < s_tone_count && seconds >= s_tone_starts[i + 1]) {
        i++;
    }
    if (i == s_tone_count || s_tones[i].hz == 0) {
        return 0;
    }
    const float t = seconds - s_tone_starts[i];
    const float left = s_tone_starts[i + 1] - seconds;      // A short fade at the end, so notes don't click
    const float turn = 2 * static_cast<float>(M_PI) * s_tones[i].hz * t;
    return std::clamp(std::min({t * 400, left * 400, 1.0f}) * expf(-4 * t) *
                          (sinf(turn) + 0.3f * sinf(2.76f * turn)) * 0.7f,
                      -1.0f, 1.0f);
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
        uint32_t wanted = 0;
        xTaskNotifyWait(0, UINT32_MAX, &wanted, portMAX_DELAY);
        if ((wanted & TONES) && (wanted & CHIME)) {
            xTaskNotify(s_task, CHIME, eSetBits);       // The alarm comes after the notes
        }
        const Sound sound = wanted & TONES
                                ? Sound{tones, static_cast<size_t>(s_tone_starts[s_tone_count] * RATE)}
                                : Sound{bell, RATE * 12 / 10};
        if (audio_client_acquire_if(audio, nobody_talks, nullptr) != ESP_OK) {
            continue;
        }
        for (size_t at = 0; at < sound.length + RATE / 5; at += BLOCK) {      // Silence pushes the end out
            uint32_t waiting = 0;
            if (xTaskNotifyWait(0, 0, &waiting, 0) == pdTRUE && (waiting & TONES)) {
                break;          // New notes replace these. An alarm waits for the end, as it always did.
            }
            for (size_t i = 0; i < BLOCK; i++) {
                const float value =
                    at + i < sound.length ? sound.sample(static_cast<float>(at + i) / RATE) * LOUDNESS : 0;
                stereo[2 * i] = stereo[2 * i + 1] = static_cast<int16_t>(value);
            }
            if (audio_client_write(audio, stereo, sizeof(stereo)) != ESP_OK) {
                break;          // Someone started talking to the device
            }
        }
        audio_client_release(audio);
    }
}

static void play(uint32_t what)
{
    if (!s_task) {
        xTaskCreatePinnedToCore(chime_task, "chime", 4096, nullptr, 7, &s_task, 0);
    }
    if (s_task) {
        xTaskNotify(s_task, what, eSetBits);
    }
}

void bos_chime(void)
{
    if (!nobody_talks(nullptr)) {
        return;
    }
    static constexpr uint16_t BUZZ[] = {200, 100, 200, 100, 200};
    haptic_play(BUZZ, std::size(BUZZ));
    play(CHIME);
}

void bos_tones(const bos_tone_t *notes, size_t count)
{
    if (!notes || !count || !nobody_talks(nullptr)) {
        return;
    }
    s_tone_count = std::min(count, std::size(s_tones));
    float at = 0;
    for (size_t i = 0; i < s_tone_count; i++) {
        s_tones[i] = notes[i];
        s_tone_starts[i] = at;
        at = std::min(at + notes[i].ms / 1000.0f, 3.0f);
    }
    s_tone_starts[s_tone_count] = at;
    play(TONES);
}
