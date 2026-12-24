#include "bonobos.h"

#include <algorithm>
#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "ha_link.hpp"
#include "misc/cache/instance/lv_image_cache.h"
#include "picture_decoder.h"
#include "xlinx_link.hpp"
#include "xlinx_settings.hpp"

static const char *TAG = "pictures";
static constexpr int HOME_ASSISTANT_PORT = 8123;
// Wi-Fi sometimes stalls in the middle of a picture. TCP then waits longer and longer, up to 17 seconds were
// seen, while asking again takes about one. So give up early: the app asks again.
static constexpr int CONNECT_MS = 2500;
static constexpr int ANSWER_MS = 5000;
static constexpr int STALL_MS = 2000;                   // Without anything new
static constexpr int READ_MS = 250;
static constexpr int PIECE = 4096;
static constexpr int BASE_MS = 3000, BYTES_PER_MS = 25;  // For the whole picture
static constexpr int SLOW_MS = 2000;
static constexpr size_t MAX_SIZE = 6 * 1024 * 1024;
static constexpr size_t FIRST_SIZE = 256 * 1024;        // Grows when the length isn't announced
static constexpr int MAX_SIDE = 1024;

struct Load {
    std::string address;
    int cover;
    std::atomic<bos_picture_state_t> state = BOS_PICTURE_WAITING;
    picture_image_t picture = {};
    lv_image_dsc_t image = {};

    ~Load() { picture_image_free(&picture); }
};

struct bos_picture {
    std::shared_ptr<Load> load;
};

static std::mutex s_mutex;
static std::deque<std::weak_ptr<Load>> s_queue;
static TaskHandle_t s_task;

struct Buffer {
    uint8_t *data = nullptr;
    size_t size = 0;
    ~Buffer() { free(data); }
};

// Stays connected from one picture to the next, as connecting can take longer than the picture. Only for picture_task.
static esp_http_client_handle_t s_client;

static void hang_up()
{
    if (s_client) {
        esp_http_client_cleanup(s_client);
        s_client = nullptr;
    }
}

// Asks for a picture. Returns the announced length, 0 if there is none, or less when there was no answer.
static int64_t ask(const std::string &address, const std::function<int()> &passed, int &connected)
{
    const bool again = s_client != nullptr;
    if (again) {
        esp_http_client_set_timeout_ms(s_client, CONNECT_MS);
        if (esp_http_client_set_url(s_client, address.c_str()) != ESP_OK) {
            hang_up();
        }
    }
    if (!s_client) {
        esp_http_client_config_t config = {};
        config.url = address.c_str();
        config.timeout_ms = CONNECT_MS;
        config.buffer_size = 4096;
        if (!xlinx_link::certificate().empty()) {       // Counts for https:// only
            config.cert_pem = xlinx_link::certificate().c_str();
            config.common_name = xlinx_link::CERTIFICATE_NAME;
        }
        s_client = esp_http_client_init(&config);
    }
    int64_t announced = -1;
    if (s_client && esp_http_client_open(s_client, 0) == ESP_OK) {
        connected = passed();
        esp_http_client_set_timeout_ms(s_client, ANSWER_MS);
        announced = esp_http_client_fetch_headers(s_client);
    }
    if (announced < 0) {
        hang_up();
        if (again && announced != -ESP_ERR_HTTP_EAGAIN) {   // The other side hung up in the meantime
            return ask(address, passed, connected);
        }
    }
    return announced;
}

// Encrypted ones only from where the certificate for xlinx is from (see ask)
static bool can_load(const std::string &address)
{
    return address.starts_with("http://") ||
           (address.starts_with("https://") && !xlinx_link::certificate().empty());
}

// The address may hold a secret, so it stays out of the log
static bool download(const std::shared_ptr<Load> &load, const std::string &address, Buffer &buffer)
{
    const int64_t began = esp_timer_get_time();
    const auto passed = [began] { return static_cast<int>((esp_timer_get_time() - began) / 1000); };
    bool ok = false;
    int connected = -1;
    const int64_t announced = ask(address, passed, connected);
    if (esp_http_client_handle_t client = s_client) {
        const int status = esp_http_client_get_status_code(client), answered = passed();
        size_t room = announced > 0 ? static_cast<size_t>(announced) : FIRST_SIZE;
        if (status == 200 && room <= MAX_SIZE && (buffer.data = picture_buffer_alloc(room))) {
            esp_http_client_set_timeout_ms(client, READ_MS);
            int progress = answered;
            // Nobody else has it once the app let go of it
            while (load.use_count() > 1 && passed() - progress < STALL_MS &&
                   passed() - answered < BASE_MS + static_cast<int>(room / BYTES_PER_MS)) {
                if (buffer.size == room) {
                    if (announced > 0) {
                        break;
                    }
                    uint8_t *larger = room * 2 <= MAX_SIZE ? picture_buffer_alloc(room * 2) : nullptr;
                    if (!larger) {
                        buffer.size = 0;
                        break;
                    }
                    memcpy(larger, buffer.data, room);
                    free(buffer.data);
                    buffer.data = larger;
                    room *= 2;
                }
                const int got = esp_http_client_read(client, reinterpret_cast<char *>(buffer.data) + buffer.size,
                                                     static_cast<int>(std::min<size_t>(room - buffer.size, PIECE)));
                if (got == -ESP_ERR_HTTP_EAGAIN) {
                    continue;
                }
                if (got <= 0) {
                    break;
                }
                progress = passed();
                buffer.size += got;
            }
            ok = buffer.size > 0 && esp_http_client_is_complete_data_received(client);
        }
        const int done = passed();
        if (load.use_count() > 1 && (!ok || done > SLOW_MS)) {
            ESP_LOGW(TAG, "%s: status %d, %u of %d bytes. Connected after %d ms, answered after %d, ended after %d",
                     ok ? "Slow" : "Not loaded", status, static_cast<unsigned>(buffer.size),
                     static_cast<int>(announced), connected, answered, done);
        }
    } else {
        ESP_LOGW(TAG, "%s for a picture after %d ms", connected < 0 ? "No connection" : "No answer", passed());
    }
    if (!ok) {
        hang_up();                      // The rest of this one could still arrive
    }
    return ok;
}

static bool fetch(const std::shared_ptr<Load> &wanted)
{
    Load &load = *wanted;
    std::string address = load.address;
    if (address.starts_with("/")) {
        const std::string home = ha_link::address();
        if (home.empty()) {
            return false;
        }
        address = "http://" + home + ":" + std::to_string(HOME_ASSISTANT_PORT) + address;
    }
    Buffer buffer;
    if (!can_load(address) || !download(wanted, address, buffer)) {
        return false;
    }
    const char *reason;
    if (picture_decode_memory(buffer.data, buffer.size, load.cover, MAX_SIDE, &load.picture, &reason) != ESP_OK) {
        ESP_LOGW(TAG, "Not shown: %s", reason ? reason : "it can't be read");
        return false;
    }
    load.image.header.magic = LV_IMAGE_HEADER_MAGIC;
    load.image.header.cf = LV_COLOR_FORMAT_RGB565;
    load.image.header.w = load.picture.width;
    load.image.header.h = load.picture.height;
    load.image.header.stride = load.picture.width * 2;
    load.image.data_size = load.picture.width * load.picture.height * 2;
    load.image.data = reinterpret_cast<const uint8_t *>(load.picture.pixels);
    return true;
}

static void picture_task(void *)
{
    picture_decoder_init();
    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        while (true) {
            std::shared_ptr<Load> load;
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                if (s_queue.empty()) {
                    break;
                }
                load = s_queue.front().lock();      // Null when nobody wants it any more
                s_queue.pop_front();
            }
            if (load) {
                load->state = fetch(load) ? BOS_PICTURE_READY : BOS_PICTURE_FAILED;
            }
        }
    }
}

bos_picture_t *bos_picture_load(const char *address, int cover)
{
    auto load = std::make_shared<Load>();
    load->address = address;
    load->cover = cover;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_queue.push_back(load);
    }
    if (!s_task) {
        xTaskCreatePinnedToCoreWithCaps(picture_task, "pictures", 12 * 1024, nullptr, 4, &s_task, 0, MALLOC_CAP_SPIRAM);
    }
    if (s_task) {
        xTaskNotifyGive(s_task);
    } else {
        load->state = BOS_PICTURE_FAILED;
    }
    return new bos_picture{std::move(load)};
}

bos_picture_state_t bos_picture_state(const bos_picture_t *picture)
{
    return picture->load->state;
}

const lv_image_dsc_t *bos_picture_image(const bos_picture_t *picture)
{
    return picture->load->state == BOS_PICTURE_READY ? &picture->load->image : nullptr;
}

void bos_picture_free(bos_picture_t *picture)
{
    if (picture && bos_picture_image(picture)) {
        lv_image_cache_drop(bos_picture_image(picture));
    }
    delete picture;
}
