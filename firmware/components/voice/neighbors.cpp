#include "neighbors.hpp"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <string_view>

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

namespace voice::neighbors {

static const char *TAG = "neighbors";
static constexpr int PORT = 2330;
static constexpr int64_t HELLO_MS = 5 * 60 * 1000, RETRY_MS = 5000, FORGET_MS = 30 * 60 * 1000;
static constexpr size_t MAX_PACKET = 512, MAX_NEIGHBORS = 16, MAX_ID = 64;

static int s_socket = -1;
static std::string s_id;
static std::mutex s_mutex;                          // Guards what follows
static std::map<uint32_t, int64_t> s_neighbors;     // Address, and when it was last heard
static Claims s_claims;

static int64_t now_ms()
{
    return esp_timer_get_time() / 1000;
}

static std::string name_of(uint32_t address)
{
    char text[16];
    const in_addr in = {.s_addr = address};
    return inet_ntoa_r(in, text, sizeof(text));
}

static bool send_to(uint32_t address, const std::string &packet)
{
    sockaddr_in to = {};
    to.sin_family = AF_INET;
    to.sin_port = htons(PORT);
    to.sin_addr.s_addr = address;
    return sendto(s_socket, packet.data(), packet.size(), MSG_DONTWAIT, reinterpret_cast<sockaddr *>(&to), sizeof(to)) >= 0;
}

static std::string hello()
{
    return R"({"ks":"wake","v":1,"hello":true,"id":")" + s_id + "\"}";
}

static void received(const char *data, size_t size, uint32_t from)
{
    const std::unique_ptr<cJSON, decltype(&cJSON_Delete)> json(cJSON_ParseWithLength(data, size), cJSON_Delete);
    const auto text = [&](const char *key) -> std::string_view {
        const char *value = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(json.get(), key));
        return value ? value : "";
    };
    const cJSON *version = cJSON_GetObjectItemCaseSensitive(json.get(), "v");
    const std::string_view id = text("id");
    if (text("ks") != "wake" || !cJSON_IsNumber(version) || version->valueint != 1 || id.empty() || id.size() > MAX_ID ||
            id == s_id) {
        return;
    }
    const bool is_hello = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(json.get(), "hello"));
    const cJSON *energy = cJSON_GetObjectItemCaseSensitive(json.get(), "e");
    const cJSON *number = cJSON_GetObjectItemCaseSensitive(json.get(), "n");
    const bool is_claim = !is_hello && !text("p").empty() && cJSON_IsNumber(number) && cJSON_IsNumber(energy) &&
                          std::abs(energy->valuedouble) < 1000;
    if (!is_hello && !is_claim) {
        return;
    }
    bool is_new = false;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        const int64_t now = now_ms();
        std::erase_if(s_neighbors, [&](const auto &known) { return now - known.second > FORGET_MS; });
        is_new = !s_neighbors.contains(from);
        if (!is_new || s_neighbors.size() < MAX_NEIGHBORS) {
            s_neighbors[from] = now;
        }
        if (is_claim) {
            s_claims.add({
                .device = std::string(id),
                .number = static_cast<int64_t>(number->valuedouble),
                .word = plain_word(std::string(text("p"))),
                .tenths = static_cast<int>(std::lround(energy->valuedouble * 10)),
                .address = name_of(from),
                .at_ms = now,
            });
        }
    }
    if (is_new) {
        ESP_LOGI(TAG, "%s listens for wake words too", name_of(from).c_str());
        send_to(from, hello());
    }
}

static void task(void *)
{
    sockaddr_in here = {};
    here.sin_family = AF_INET;
    here.sin_port = htons(PORT);
    while (true) {
        s_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (s_socket >= 0 && bind(s_socket, reinterpret_cast<sockaddr *>(&here), sizeof(here)) == 0) {
            break;
        }
        ESP_LOGW(TAG, "No socket: %s", strerror(errno));
        if (s_socket >= 0) {
            close(s_socket);
        }
        vTaskDelay(pdMS_TO_TICKS(RETRY_MS));
    }
    const int yes = 1;
    setsockopt(s_socket, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes));
    const timeval wait = {.tv_sec = 1, .tv_usec = 0};
    setsockopt(s_socket, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
    int64_t next_hello = 0;
    while (true) {
        if (now_ms() >= next_hello) {
            // It fails while there is no network
            next_hello = now_ms() + (send_to(INADDR_BROADCAST, hello()) ? HELLO_MS : RETRY_MS);
        }
        static char packet[MAX_PACKET];
        sockaddr_in from = {};
        socklen_t from_size = sizeof(from);
        const int size = recvfrom(s_socket, packet, sizeof(packet), 0, reinterpret_cast<sockaddr *>(&from), &from_size);
        if (size > 0) {
            received(packet, size, from.sin_addr.s_addr);
        } else if (size < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
}

void start()
{
    char id[17];
    snprintf(id, sizeof(id), "%08lx%08lx", static_cast<unsigned long>(esp_random()), static_cast<unsigned long>(esp_random()));
    s_id = id;
    if (xTaskCreatePinnedToCoreWithCaps(task, "neighbors", 6 * 1024, nullptr, 6, nullptr, 0, MALLOC_CAP_SPIRAM) != pdPASS) {
        ESP_LOGE(TAG, "No memory for the task");
    }
}

int count()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    const int64_t now = now_ms();
    return std::count_if(s_neighbors.begin(), s_neighbors.end(), [&](const auto &known) {
        return now - known.second <= FORGET_MS;
    });
}

void repeat(const Claim &claim)
{
    if (s_socket < 0) {
        return;
    }
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "ks", "wake");
    cJSON_AddNumberToObject(json, "v", 1);
    cJSON_AddStringToObject(json, "id", claim.device.c_str());
    cJSON_AddNumberToObject(json, "n", claim.number);
    cJSON_AddStringToObject(json, "p", claim.word.c_str());
    cJSON_AddNumberToObject(json, "e", claim.tenths / 10.0);
    char *text = cJSON_PrintUnformatted(json);
    cJSON_Delete(json);
    if (!text) {
        return;
    }
    const std::string packet = text;
    cJSON_free(text);
    // Wi-Fi repeats what is sent to one device until it arrives, but not what is sent to all
    std::vector<uint32_t> to = {INADDR_BROADCAST};
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        for (const auto &[address, heard] : s_neighbors) {
            to.push_back(address);
        }
    }
    for (const uint32_t address : to) {
        send_to(address, packet);
    }
}

Claim claim(const std::string &word, int tenths)
{
    const Claim made = {
        .device = s_id,
        .number = esp_random() >> 2,
        .word = plain_word(word),
        .tenths = tenths,
        .address = {},
        .at_ms = now_ms(),
    };
    repeat(made);
    return made;
}

bool won(const Claim &mine)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    const Claim *better = s_claims.better(mine);
    if (better) {
        ESP_LOGI(TAG, "%s answers. It heard %.1f dB, this device %.1f dB", better->address.c_str(), better->tenths / 10.0,
                 mine.tenths / 10.0);
    } else {
        ESP_LOGI(TAG, "This device answers with %.1f dB. Others that heard it: %d", mine.tenths / 10.0, s_claims.rivals(mine));
    }
    return !better;
}

bool overtaken(const Claim &mine)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    const Claim *better = s_claims.better_late(mine);
    if (better) {
        ESP_LOGI(TAG, "%s answers after all. It heard %.1f dB, this device %.1f dB", better->address.c_str(),
                 better->tenths / 10.0, mine.tenths / 10.0);
    }
    return better;
}

} // namespace voice::neighbors
