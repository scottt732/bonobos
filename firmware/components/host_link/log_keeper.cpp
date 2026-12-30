#include "log_keeper.hpp"
#include "last_words.hpp"

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>

#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

namespace log_keeper {

static constexpr uint32_t SIZE = 64 * 1024;

static char *s_ring;
static uint32_t s_end;                  // Characters written since the start
static SemaphoreHandle_t s_lock;
static vprintf_like_t s_serial;
static std::atomic<bool> s_serial_on = true;
RTC_NOINIT_ATTR static LastWords s_last_words;

static void keep(const std::string &text)
{
    for (const char c : text) {
        s_ring[s_end++ % SIZE] = c;
    }
}

static int write(const char *format, va_list arguments)
{
    static char line[256];              // Not on the stack: every task logs, and some have little
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(5)) == pdTRUE) {
        va_list copy;
        va_copy(copy, arguments);
        const int wanted = vsnprintf(line, sizeof(line), format, copy);
        va_end(copy);
        const int size = std::clamp(wanted, 0, static_cast<int>(sizeof(line)) - 1);
        for (int i = 0; i < size; i++) {
            const char c = i == size - 1 && wanted > size ? '\n' : line[i];
            const char kept = (c >= ' ' && c < 0x7f) || c == '\n' ? c : ' ';
            s_ring[s_end++ % SIZE] = kept;
            s_last_words.add(kept);
        }
        xSemaphoreGive(s_lock);
    }
    return s_serial_on ? s_serial(format, arguments) : 0;
}

void start()
{
    s_ring = static_cast<char *>(heap_caps_malloc(SIZE, MALLOC_CAP_SPIRAM));
    s_lock = xSemaphoreCreateMutex();
    if (s_ring && s_lock) {
        const std::string before = s_last_words.read();
        s_last_words.clear();
        if (!before.empty()) {
            keep("----- Before this start -----\n" + before + "\n----- This start -----\n");
        }
        s_serial = esp_log_set_vprintf(write);
    }
}

void set_serial(bool on)
{
    s_serial_on = on;
}

std::string read(uint32_t &from, size_t max_size)
{
    std::string text;
    if (!s_serial) {
        return text;
    }
    text.reserve(max_size);             // Nothing may log while this has the lock
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const uint32_t oldest = s_end > SIZE ? s_end - SIZE : 0;
    if (from < oldest || from > s_end) {
        from = oldest;
    }
    while (from < s_end && text.size() < max_size) {
        text += s_ring[from++ % SIZE];
    }
    xSemaphoreGive(s_lock);
    return text;
}

} // namespace log_keeper
