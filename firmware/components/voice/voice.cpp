#include "voice.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <optional>
#include <vector>
#include "audio_service.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"
#include "ha_link.hpp"
#include "neighbors.hpp"
#include "speech_end.hpp"
#include "wake_word.hpp"

namespace voice {

using ha_link::VoiceEvent;

static const char *TAG = "voice";
static constexpr int RATE = 16000;
static constexpr size_t FRAME = RATE / 50;              // 20 ms
static constexpr size_t REPLY_BUFFER = RATE * 2 * 4;    // Four seconds; Home Assistant sends 0.4 s ahead
static constexpr size_t REPLY_PREFILL = RATE * 2 * 7 / 10;  // 0.7 s before it starts, and again after it ran out
static constexpr int READY_TIMEOUT_MS = 5000;
static constexpr int LISTEN_TIMEOUT_MS = 20000;
static constexpr int THINK_TIMEOUT_MS = 45000;
static constexpr int REPLY_GAP_TIMEOUT_MS = 8000;
static constexpr int ERROR_MS = 4000;

static TaskHandle_t s_task;
static audio_client_handle_t s_audio;
static StreamBufferHandle_t s_reply;
static std::atomic<bool> s_enabled = true;
static std::atomic<bool> s_cancel;
static std::atomic<bool> s_finish;
static std::atomic<bool> s_accept_reply;
static std::atomic<bool> s_asked;                       // To listen now
static std::atomic<Ear> s_ear = Ear::Off;
static std::atomic<const char *(*)()> s_busy = nullptr;
static float s_room = 0;                                // Loudness before a wake word, or 0
static std::vector<int16_t> s_early;                    // Said while other devices were asked who is closer
static std::optional<Claim> s_claim;                    // When this device was the closest, until that is certain

// What Home Assistant has told us about the current request
static std::atomic<bool> s_ready, s_refused, s_speech_ended, s_run_ended, s_reply_coming, s_reply_ended, s_failed;

static std::mutex s_mutex;      // Guards what follows
static Status s_status;
static std::string s_conversation_id;
static bool s_continue = false;

static int64_t now_ms()
{
    return esp_timer_get_time() / 1000;
}

static void set_state(State state)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    s_status.state = state;
    s_status.level = 0;
}

static void fail(const std::string &why)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    // The first reason is the useful one
    if (!s_failed) {
        s_status.text = why;
        s_failed = true;
    }
}

static std::string find(const ha_link::VoiceHandler::Data &data, const char *name)
{
    for (const auto &[key, value] : data) {
        if (key == name) {
            return value;
        }
    }
    return {};
}

// ---- On the network task: take note and return ----

static void on_event(VoiceEvent event, const ha_link::VoiceHandler::Data &data)
{
    ESP_LOGI(TAG, "Event %d", static_cast<int>(event));
    switch (event) {
    case VoiceEvent::Error: {
        const std::string code = find(data, "code");
        ESP_LOGW(TAG, "Assist: %s: %s", code.c_str(), find(data, "message").c_str());
        fail(code == "stt-no-text-recognized" ? "Sorry, I didn't catch that." : find(data, "message"));
        break;
    }
    case VoiceEvent::SpeechEnd:
        s_speech_ended = true;
        break;
    case VoiceEvent::SttEnd: {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_status.heard = find(data, "text");
        s_speech_ended = true;
        break;
    }
    case VoiceEvent::IntentEnd: {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_conversation_id = find(data, "conversation_id");
        s_continue = find(data, "continue_conversation") == "1";
        break;
    }
    case VoiceEvent::TtsStart: {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_status.text = find(data, "text");
        break;
    }
    case VoiceEvent::TtsEnd:
        s_reply_coming = s_reply_coming || !find(data, "url").empty();
        break;
    case VoiceEvent::AudioStart:
        s_reply_coming = true;
        break;
    case VoiceEvent::AudioEnd:
        s_reply_ended = true;
        break;
    case VoiceEvent::RunEnd:
        s_run_ended = true;
        break;
    default:
        break;
    }
}

static void on_audio(const uint8_t *pcm, size_t size)
{
    if (s_accept_reply && xStreamBufferSend(s_reply, pcm, size, 0) != size) {
        ESP_LOGW(TAG, "Reply arrived faster than it plays");
    }
}

static const ha_link::VoiceHandler HANDLER = {
    [](bool ok) { (ok ? s_ready : s_refused) = true; },
    on_event,
    on_audio,
    [] { fail("Lost the connection to Home Assistant."); },
};

// ---- On the voice task ----

static bool stopped()
{
    return s_cancel || s_failed;
}

// In decibels, 0 to 90
static float loudness_of(const int16_t *mono)
{
    float sum = 0;
    for (size_t i = 0; i < FRAME; i++) {
        sum += static_cast<float>(mono[i]) * mono[i];
    }
    return 10 * std::log10(sum / FRAME + 1);
}

// The microphones as one channel, plus how loud it is
static bool read_sound(int16_t *mono, float &db)
{
    static int16_t stereo[FRAME * 2];
    if (audio_client_read(s_audio, stereo, sizeof(stereo)) != ESP_OK) {
        return false;
    }
    for (size_t i = 0; i < FRAME; i++) {
        mono[i] = static_cast<int16_t>((stereo[2 * i] + stereo[2 * i + 1]) / 2);
    }
    db = loudness_of(mono);
    return true;
}

static bool read_microphone(int16_t *mono, float &db)
{
    if (!read_sound(mono, db)) {
        fail("Another app is using the microphone.");
        return false;
    }
    std::lock_guard<std::mutex> lock(s_mutex);
    s_status.level = std::clamp((db - 30) / 40, 0.0f, 1.0f);
    return true;
}

static void listen()
{
    static int16_t mono[FRAME];
    std::vector<int16_t> early = std::move(s_early);    // Said before Home Assistant was ready
    s_early = {};
    const int64_t started = now_ms();
    bool sending = false;
    float db = 0;
    SpeechEnd speech = s_room > 0 ? SpeechEnd(s_room) : SpeechEnd();
    s_room = 0;         // It only counts for what follows the wake word
    for (size_t i = 0; i < early.size(); i += FRAME) {
        speech.add(loudness_of(early.data() + i));
    }
    const char *why = "Home Assistant heard the end";
    while (!stopped() && !s_speech_ended) {
        if (!read_microphone(mono, db)) {
            return;
        }
        if (s_claim && now_ms() - s_claim->at_ms > 2 * Claims::WINDOW_MS) {
            s_claim.reset();
        } else if (s_claim && neighbors::overtaken(*s_claim)) {
            s_cancel = true;
            return;
        }
        const bool ended = speech.add(db);
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            s_status.hearing = speech.heard();
        }
        if (sending) {
            ha_link::voice_audio(mono, FRAME, false);
        } else if (s_ready) {
            ESP_LOGI(TAG, "Ready after %d ms", static_cast<int>(now_ms() - started));
            early.insert(early.end(), mono, mono + FRAME);
            for (size_t i = 0; i < early.size(); i += FRAME) {
                ha_link::voice_audio(early.data() + i, FRAME, false);
            }
            early = {};
            sending = true;
        } else {
            early.insert(early.end(), mono, mono + FRAME);
            if (s_refused || now_ms() - started > READY_TIMEOUT_MS) {
                fail("Home Assistant didn't start listening.");
            }
        }
        // Not before everything said so far is on its way
        if (sending && (ended || s_finish || now_ms() - started > LISTEN_TIMEOUT_MS)) {
            why = s_finish ? "tapped" : ended ? "the voice stopped" : "time ran out";
            break;
        }
    }
    ESP_LOGI(TAG, "Listened for %d ms, %s. Room %d dB, voice %d dB", static_cast<int>(now_ms() - started), why,
             static_cast<int>(speech.room()), static_cast<int>(speech.voice()));
    if (!stopped()) {
        ha_link::voice_audio(nullptr, 0, true);
    }
}

// Waits for the answer and plays it
static void answer()
{
    static int16_t mono[FRAME], stereo[FRAME * 2];
    const int64_t asked = now_ms();
    while (!stopped() && xStreamBufferBytesAvailable(s_reply) < REPLY_PREFILL && !s_reply_ended) {
        if (s_run_ended && !s_reply_coming) {
            return;         // Nothing to say
        }
        if (now_ms() - asked > THINK_TIMEOUT_MS) {
            fail("Home Assistant took too long to answer.");
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (stopped()) {
        return;
    }
    ESP_LOGI(TAG, "Answer after %d ms", static_cast<int>(now_ms() - asked));
    set_state(State::Speaking);
    int64_t last_sound = now_ms();
    int gaps = 0;
    bool refilling = false;
    while (!stopped()) {
        // One pause is easier to follow than many short ones
        const size_t waiting = xStreamBufferBytesAvailable(s_reply);
        if (!refilling && waiting < sizeof(mono) && !s_reply_ended) {
            refilling = true;
            gaps++;
        } else if (refilling && (waiting >= REPLY_PREFILL || s_reply_ended)) {
            refilling = false;
        }
        const size_t got = refilling ? 0 : xStreamBufferReceive(s_reply, mono, sizeof(mono), 0) / sizeof(mono[0]);
        if (got > 0) {
            last_sound = now_ms();
        } else if ((s_reply_ended && !refilling) || now_ms() - last_sound > REPLY_GAP_TIMEOUT_MS) {
            break;
        }
        std::fill(mono + got, mono + FRAME, 0);     // Silence through a gap
        for (size_t i = 0; i < FRAME; i++) {
            stereo[2 * i] = stereo[2 * i + 1] = mono[i];
        }
        if (audio_client_write(s_audio, stereo, sizeof(stereo)) != ESP_OK) {
            return;
        }
    }
    ESP_LOGI(TAG, "Reply played with %d gaps", gaps);
    // Push the last words out of the sound hardware's own buffer before it is closed
    std::fill(stereo, stereo + FRAME * 2, 0);
    for (int i = 0; i < 10 && !stopped(); i++) {
        audio_client_write(s_audio, stereo, sizeof(stereo));
    }
}

static void converse()
{
    std::string conversation_id;
    bool again = true;
    while (again && !s_cancel) {
        s_accept_reply = false;
        s_finish = false;
        s_ready = s_refused = s_speech_ended = s_run_ended = s_reply_coming = s_reply_ended = s_failed = false;
        xStreamBufferReset(s_reply);
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            s_status = {};
            s_status.state = State::Listening;
            s_continue = false;
        }
        s_accept_reply = true;
        if (!ha_link::voice_start(conversation_id)) {
            fail(ha_link::get(0).connected ? "Assist isn't set up for this device yet." : "Not connected to Home Assistant.");
        } else if (audio_client_acquire(s_audio) != ESP_OK) {
            fail("The microphone isn't available.");
        }
        if (!stopped()) {
            listen();
        }
        if (!stopped()) {
            set_state(State::Thinking);
            answer();
        }
        s_accept_reply = false;
        if (stopped()) {
            ha_link::voice_abort();
        }
        std::lock_guard<std::mutex> lock(s_mutex);
        again = s_continue && !s_failed;
        conversation_id = s_conversation_id;
    }
    audio_client_release(s_audio);
    if (s_failed && !s_cancel) {
        ESP_LOGW(TAG, "%s", status().text.c_str());
        set_state(State::Error);
        for (int waited = 0; waited < ERROR_MS && !s_cancel; waited += 50) {
            vTaskDelay(pdMS_TO_TICKS(50));
        }
    }
    set_state(State::Idle);
}

// After a wake word. Whether this device is the one to answer, as far as it can tell by now.
static bool is_closest(const std::string &word, const Loudness &loudness)
{
    static int16_t mono[FRAME];
    const auto tenths = loudness.tenths();
    if (!tenths) {
        return true;
    }
    const Claim mine = neighbors::claim(word, *tenths);
    if (neighbors::count() == 0) {
        return true;            // Nobody to wait for
    }
    float db = 0;
    int frames = 0;
    s_early.clear();
    while (!s_asked && now_ms() - mine.at_ms < Claims::WINDOW_MS && read_sound(mono, db)) {
        s_early.insert(s_early.end(), mono, mono + FRAME);
        if (++frames <= 2) {
            neighbors::repeat(mine);
        }
    }
    if (!s_asked && !neighbors::won(mine)) {
        s_early.clear();
        return false;
    }
    s_claim = mine;
    return true;
}

// Returns when someone asked to listen, with a wake word or otherwise, or when it can't hear for now
static void wait_for_word(wake_word::Ears &ears)
{
    static constexpr int REPORT_FRAMES = 60 * 50;       // A minute
    static constexpr float ROOM_RISE = 0.005f, ROOM_FALL = 0.2f;        // So that the word itself doesn't count
    static int16_t mono[FRAME];
    // Music and calls go first. Taking the sound would stop them.
    if (audio_service_owner_name() || audio_client_acquire(s_audio) != ESP_OK) {
        s_ear = Ear::Waiting;
        return;
    }
    s_ear = Ear::Listening;
    ears.forget();
    float db = 0, room = 0;
    Loudness loudness;
    int64_t busy_us = 0, longest_us = 0;
    int frames = 0;
    while (!s_asked && s_enabled && ha_link::is_enabled() && wake_word::ears().get() == &ears && read_sound(mono, db)) {
        room = room == 0 ? db : room + (db - room) * (db < room ? ROOM_FALL : ROOM_RISE);
        loudness.add(db);
        const int64_t before = esp_timer_get_time();
        const std::string word = ears.hear(mono, FRAME);
        const int64_t took = esp_timer_get_time() - before;
        busy_us += took;
        longest_us = std::max(longest_us, took);
        if (++frames == REPORT_FRAMES) {
            ESP_LOGI(TAG, "Wake words take %d%% of a core, %d us at most", static_cast<int>(busy_us / (frames * 200LL)),
                     static_cast<int>(longest_us));
            busy_us = longest_us = frames = 0;
        }
        if (word.empty()) {
            continue;
        }
        const auto busy = s_busy.load();
        if (const char *why = busy ? busy() : nullptr) {
            ESP_LOGI(TAG, "Heard \"%s\", but: %s", word.c_str(), why);
            continue;
        }
        ESP_LOGI(TAG, "Heard \"%s\"", word.c_str());
        if (!is_closest(word, loudness)) {
            ears.forget();
            loudness.clear();
            continue;
        }
        s_room = room;
        s_asked = true;
    }
    if (!s_asked) {
        audio_client_release(s_audio);
    }
}

static void voice_task(void *)
{
    static constexpr int LOOK_AGAIN_MS = 500;
    while (true) {
        while (!s_asked) {
            if (const auto ears = wake_word::ears(); !ears || !ha_link::is_enabled()) {     // Nobody to tell
                s_ear = Ear::Off;
            } else if (!s_enabled) {
                s_ear = Ear::Muted;
            } else {
                wait_for_word(*ears);
            }
            if (!s_asked) {
                ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(LOOK_AGAIN_MS));
            }
        }
        s_cancel = false;
        converse();
        s_asked = false;                // Forget taps made meanwhile
        s_claim.reset();
        s_early = {};
        ulTaskNotifyTake(pdTRUE, 0);
    }
}

esp_err_t init()
{
    const audio_client_config_t config = {.name = "voice", .on_preempt = nullptr, .user_ctx = nullptr};
    ESP_RETURN_ON_ERROR(audio_client_register(&config, &s_audio), TAG, "Audio unavailable");
    s_reply = xStreamBufferCreateWithCaps(REPLY_BUFFER, 1, MALLOC_CAP_SPIRAM);
    ESP_RETURN_ON_FALSE(s_reply, ESP_ERR_NO_MEM, TAG, "No memory for replies");
    ESP_RETURN_ON_FALSE(xTaskCreatePinnedToCore(voice_task, "voice", 12 * 1024, nullptr, 8, &s_task, 0) == pdPASS,
                        ESP_ERR_NO_MEM, TAG, "No memory for the task");
    ha_link::set_voice_handler(&HANDLER);
    return ESP_OK;
}

void set_enabled(bool enabled)
{
    s_enabled = enabled;
}

bool is_enabled()
{
    return s_enabled;
}

void start()
{
    if (s_task && s_enabled) {
        s_asked = true;
        xTaskNotifyGive(s_task);
    }
}

void find_neighbors()
{
    neighbors::start();
}

int neighbors_count()
{
    return neighbors::count();
}

Ear ear()
{
    return s_ear;
}

void set_busy_check(const char *(*busy)())
{
    s_busy = busy;
}

void tap()
{
    const Status now = status();
    if (now.state == State::Listening && now.hearing) {
        s_finish = true;
    } else {
        s_cancel = true;
    }
}

Status status()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_status;
}

} // namespace voice
