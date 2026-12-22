// sdks/esp-idf/xlinx/xlinx_core/src/link.cpp
#include "xlinx/link.hpp"

#include <cstring>
#include <memory>
#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mqtt_client.h"

namespace xlinx {
namespace {

constexpr const char *TAG = "xlinx";

struct Shared {
    std::unique_ptr<LinkState> state;
    LinkSettings settings;
    Outgoing will;
    esp_mqtt_client_handle_t client = nullptr;
    SemaphoreHandle_t lock = nullptr;
    std::string topic, body;          // A message arriving in pieces
};

Shared *s_shared = nullptr;

uint32_t now_ms() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }

struct Locked {
    Locked() { xSemaphoreTake(s_shared->lock, portMAX_DELAY); }
    ~Locked() { xSemaphoreGive(s_shared->lock); }
};

void send(const std::vector<Outgoing> &out)
{
    for (const Outgoing &o : out) {
        esp_mqtt_client_enqueue(s_shared->client, o.topic.c_str(), o.payload.data(), static_cast<int>(o.payload.size()),
                                o.qos, o.retain ? 1 : 0, true);
    }
}

void on_event(void *, esp_event_base_t, int32_t id, void *data)
{
    auto *event = static_cast<esp_mqtt_event_handle_t>(data);
    if (id == MQTT_EVENT_CONNECTED) {
        std::vector<Outgoing> out;
        std::vector<std::string> topics;
        {
            Locked locked;
            out = s_shared->state->on_connected();
            topics = s_shared->state->subscriptions();
        }
        for (const std::string &t : topics) {
            esp_mqtt_client_subscribe(s_shared->client, t.c_str(), 1);
        }
        send(out);
        ESP_LOGI(TAG, "connected");
    } else if (id == MQTT_EVENT_DISCONNECTED) {
        Locked locked;
        s_shared->state->on_disconnected();
    } else if (id == MQTT_EVENT_DATA) {
        if (event->current_data_offset == 0) {
            s_shared->topic.assign(event->topic, event->topic_len);
            s_shared->body.clear();
        }
        if (event->total_data_len > static_cast<int>(LinkState::MAX_MESSAGE)) {
            if (event->current_data_offset == 0) {      // Never kept, but the screen should say so
                Locked locked;
                s_shared->state->on_message(s_shared->topic, nullptr, event->total_data_len);
            }
            return;
        }
        s_shared->body.append(event->data, event->data_len);
        if (event->current_data_offset + event->data_len >= event->total_data_len) {
            Locked locked;
            s_shared->state->on_message(s_shared->topic, s_shared->body.data(), s_shared->body.size());
        }
    }
}

void run(void *)
{
    for (;;) {
        std::vector<Outgoing> out;
        {
            Locked locked;
            out = s_shared->state->tick(now_ms());
        }
        send(out);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

} // namespace

esp_err_t Link::start(LinkConfig config, LinkSettings settings)
{
    if (s_shared) {
        return ESP_ERR_INVALID_STATE;
    }
    s_shared = new Shared();
    s_shared->lock = xSemaphoreCreateMutex();
    s_shared->state = std::make_unique<LinkState>(std::move(config));
    s_shared->settings = std::move(settings);
    s_shared->will = s_shared->state->will();

    esp_mqtt_client_config_t cfg = {};
    cfg.broker.address.uri = s_shared->settings.uri.c_str();
    if (std::strncmp(cfg.broker.address.uri, "mqtts://", 8) == 0) {
        // A broker reached over the internet must use mqtts://; check it against the IDF bundle
        cfg.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
    }
    cfg.credentials.username = s_shared->settings.username.c_str();
    cfg.credentials.authentication.password = s_shared->settings.password.c_str();
    cfg.session.keepalive = 20;
    cfg.session.last_will.topic = s_shared->will.topic.c_str();
    cfg.session.last_will.msg = s_shared->will.payload.c_str();
    cfg.session.last_will.msg_len = static_cast<int>(s_shared->will.payload.size());
    cfg.session.last_will.qos = 1;
    cfg.session.last_will.retain = 1;
    cfg.network.reconnect_timeout_ms = 2000;
    cfg.buffer.size = 8192;
    cfg.task.stack_size = 6144;
    s_shared->client = esp_mqtt_client_init(&cfg);
    if (!s_shared->client) {
        return ESP_FAIL;
    }
    esp_mqtt_client_register_event(s_shared->client, MQTT_EVENT_ANY, on_event, nullptr);
    // Internal RAM (xTaskCreate's default), like every task here that may touch flash
    if (xTaskCreate(run, "xlinx", 4096, nullptr, 4, nullptr) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return esp_mqtt_client_start(s_shared->client);
}

void Link::turn(int steps)
{
    if (s_shared) {
        Locked locked;
        s_shared->state->turn(steps, now_ms());
    }
}

void Link::gesture(const char *name, const std::string &target)
{
    if (s_shared) {
        Locked locked;
        s_shared->state->gesture(name, target, now_ms());
    }
}

void Link::gesture(const char *component, const char *name, const std::string &target)
{
    if (s_shared) {
        Locked locked;
        s_shared->state->gesture(component, name, target, now_ms());
    }
}

void Link::press(const char *component, bool held)
{
    if (s_shared) {
        Locked locked;
        s_shared->state->press(component, held, now_ms());
    }
}

uint32_t Link::version()
{
    if (!s_shared) {
        return 0;
    }
    Locked locked;
    return s_shared->state->version(now_ms());
}

LinkState::View Link::view()
{
    if (!s_shared) {
        return {};
    }
    Locked locked;
    return s_shared->state->view(now_ms());
}

} // namespace xlinx
