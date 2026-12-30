// sdks/esp-idf/xlinx/xlinx_core/src/link.cpp
#include "xlinx/link.hpp"

#include <atomic>
#include <cstring>
#include <optional>
#include <memory>
#include <mutex>
#include <unistd.h>
#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_tls.h"
#include "esp_tls_errors.h"
#include "failure_codes.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509.h"
#include "mqtt_client.h"
#include "sdkconfig.h"
#include "xlinx/route_watch.hpp"

namespace xlinx {
namespace {

constexpr const char *TAG = "xlinx";

static_assert(codes::NO_SUCH_NAME == ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME && codes::NO_SOCKET == ESP_ERR_ESP_TLS_CANNOT_CREATE_SOCKET
              && codes::NOT_REACHED == ESP_ERR_ESP_TLS_FAILED_CONNECT_TO_HOST && codes::TOO_LATE == ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT
              && codes::CLOSED == ESP_ERR_ESP_TLS_TCP_CLOSED_FIN && codes::HANDSHAKE_TOO_LATE == ESP_ERR_ESP_TLS_SERVER_HANDSHAKE_TIMEOUT
              && codes::HANDSHAKE_FAILED == ESP_ERR_MBEDTLS_SSL_HANDSHAKE_FAILED && codes::NOT_TLS == -MBEDTLS_ERR_SSL_INVALID_RECORD
              && codes::NO_KNOWN_ISSUER == -MBEDTLS_ERR_X509_FATAL_ERROR && codes::NOT_ACCEPTED == -MBEDTLS_ERR_X509_CERT_VERIFY_FAILED
              && codes::EXPIRED == MBEDTLS_X509_BADCERT_EXPIRED && codes::FUTURE == MBEDTLS_X509_BADCERT_FUTURE
              && codes::OTHER_NAME == MBEDTLS_X509_BADCERT_CN_MISMATCH && codes::NOT_TRUSTED == MBEDTLS_X509_BADCERT_NOT_TRUSTED);

// The broker says no to the same login again, and may shut out an account after so many tries
constexpr uint32_t REFUSED_WAIT_MS = 30'000;

struct Shared {
    std::unique_ptr<LinkState> state;
    LinkSettings settings;
    Outgoing will;
    esp_mqtt_client_handle_t client = nullptr;
    SemaphoreHandle_t lock = nullptr;
    std::string topic, body;          // A message arriving in pieces
    bool is_retained = false;
    // Only the client's own task uses these two
    bool is_in = false, is_explained = false;
    std::atomic<bool> is_refused = false;
    std::atomic<bool> is_pressed = false;       // Somebody did something, who may have put the login right
    esp_netif_t *tried = nullptr;               // Only the client's own task: the network of the connection being opened
    std::atomic<esp_netif_t *> used = nullptr;  // The one of the connection that is open
    std::atomic<bool> is_trying = false;        // The broker over another network, while the connection stays
    std::atomic<esp_netif_t *> reached = nullptr;   // It answers over this one
    std::atomic<bool> is_moving = false;        // Closed by us, for a better network
    std::atomic<bool> is_hurried = false;       // So there is nothing to wait for before the next try
};

Shared *s_shared = nullptr;
std::mutex s_starting;                          // Programs on the board may be there before the link
std::string s_program;                          // What one of them said until then: Link::draws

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

// What is wrong with the device's own network, or null
const char *network_trouble()
{
    esp_netif_t *net = esp_netif_get_default_netif();
    esp_netif_ip_info_t ip = {};
    if (net && esp_netif_get_ip_info(net, &ip) == ESP_OK && ip.ip.addr != 0) {
        return nullptr;
    }
    return esp_netif_get_handle_from_ifkey("WIFI_STA_DEF") ? "wifi.not_joined" : "network.offline";
}

// Without a network of its own, all else that goes wrong only looks like the broker's doing
void explain(const char *key)
{
    if (const char *own = network_trouble()) {
        key = own;
    }
    s_shared->is_explained = true;
    ESP_LOGW(TAG, "%s", key);
    Locked locked;
    s_shared->state->on_trouble(key);
}

void on_error(const esp_mqtt_error_codes_t &e)
{
    if (s_shared->is_in) {
        return explain("lost.closed");
    }
    const bool is_answer = e.error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED;
    explain(trouble_of({.answer = is_answer ? static_cast<int>(e.connect_return_code) : 0, .error = e.esp_tls_last_esp_err,
                        .tls_error = e.esp_tls_stack_err, .certificate = static_cast<uint32_t>(e.esp_tls_cert_verify_flags),
                        .socket_error = e.esp_transport_sock_errno, .own_certificate = !s_shared->settings.certificate.empty()}, !s_shared->settings.username.empty()));
    s_shared->is_refused = is_answer && (e.connect_return_code == MQTT_CONNECTION_REFUSE_BAD_USERNAME
                                         || e.connect_return_code == MQTT_CONNECTION_REFUSE_NOT_AUTHORIZED);
}

void on_event(void *, esp_event_base_t, int32_t id, void *data)
{
    auto *event = static_cast<esp_mqtt_event_handle_t>(data);
    if (id == MQTT_EVENT_BEFORE_CONNECT) {
        s_shared->is_explained = false;
        s_shared->is_hurried = false;
        s_shared->tried = esp_netif_get_default_netif();
    } else if (id == MQTT_EVENT_ERROR) {
        on_error(*event->error_handle);
    } else if (id == MQTT_EVENT_SUBSCRIBED) {
        if (event->error_handle->error_type == MQTT_ERROR_TYPE_SUBSCRIBE_FAILED) {
            ESP_LOGW(TAG, "rights.read");
            Locked locked;
            s_shared->state->on_trouble("rights.read");
        }
    } else if (id == MQTT_EVENT_CONNECTED) {
        s_shared->is_in = true;
        s_shared->used = s_shared->tried;
        s_shared->is_explained = false;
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
        const bool is_moving = s_shared->is_moving.exchange(false);
        s_shared->used = nullptr;
        // The library has no error for an answer that never came
        if (!s_shared->is_explained && !is_moving) {
            explain(s_shared->is_in ? "lost.silent" : "broker.silent");
        }
        s_shared->is_hurried = is_moving;
        s_shared->is_in = false;
        Locked locked;
        s_shared->state->on_disconnected();
    } else if (id == MQTT_EVENT_DATA) {
        if (event->current_data_offset == 0) {
            s_shared->topic.assign(event->topic, event->topic_len);
            s_shared->body.clear();
            s_shared->is_retained = event->retain;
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
            s_shared->state->on_message(s_shared->topic, s_shared->body.data(), s_shared->body.size(), s_shared->is_retained);
        }
    }
}

// Looking up a name and connecting can take seconds, so this has a task of its own
void try_broker(void *)
{
    {
        esp_netif_t *const over = esp_netif_get_default_netif();
        const std::optional<Place> place = place_of(s_shared->settings.uri);
        esp_tls_cfg_t config = {};
        config.timeout_ms = 5'000;
        // Only the library can make one: it writes the socket's error behind the end of an esp_tls_last_error_t
        esp_tls_t *const tls = esp_tls_init();
        esp_tls_error_handle_t error = nullptr;
        int socket = -1;
        if (place && tls && esp_tls_get_error_handle(tls, &error) == ESP_OK
                && esp_tls_plain_tcp_connect(place->host.c_str(), static_cast<int>(place->host.size()), place->port,
                                             &config, error, &socket) == ESP_OK) {
            close(socket);
            s_shared->reached = over;
        } else {
            ESP_LOGI(TAG, "the broker isn't reached over the other network");
        }
        esp_tls_conn_destroy(tls);
    }
    s_shared->is_trying = false;
    vTaskDelete(nullptr);
}

void run(void *)
{
    std::optional<uint32_t> refused_at;
    RouteWatch watch;
    for (;;) {
        std::vector<Outgoing> out;
        {
            Locked locked;
            out = s_shared->state->tick(now_ms());
        }
        send(out);
        if (s_shared->is_refused.exchange(false)) {
            // Only another task than the client's own can stop it
            esp_mqtt_client_stop(s_shared->client);
            s_shared->is_pressed = false;
            refused_at = now_ms();
        }
        if (refused_at && (s_shared->is_pressed || now_ms() - *refused_at >= REFUSED_WAIT_MS)) {
            refused_at.reset();
            esp_mqtt_client_start(s_shared->client);
        }
        esp_netif_t *const best = esp_netif_get_default_netif();
        // The one that works is kept until then: what looks better may not lead to the broker
        if (watch.should_try(s_shared->used, best, now_ms()) && !s_shared->is_trying.exchange(true)
                && xTaskCreate(try_broker, "xlinx_try", 4096, nullptr, 3, nullptr) != pdPASS) {
            s_shared->is_trying = false;
        }
        if (esp_netif_t *const reached = s_shared->reached.exchange(nullptr); reached && reached == best && s_shared->used && s_shared->used != best) {
            // It says goodbye to the broker, so nobody sees the device go
            ESP_LOGI(TAG, "moving to another network");
            s_shared->is_moving = true;
            esp_mqtt_client_disconnect(s_shared->client);
        }
        if (s_shared->is_hurried && esp_mqtt_client_reconnect(s_shared->client) == ESP_OK) {
            s_shared->is_hurried = false;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

} // namespace

esp_err_t Link::start(LinkConfig config, LinkSettings settings)
{
    if (s_shared) {
        return ESP_ERR_INVALID_STATE;
    }
    auto *shared = new Shared();
    shared->lock = xSemaphoreCreateMutex();
    shared->state = std::make_unique<LinkState>(std::move(config));
    shared->settings = std::move(settings);
    shared->will = shared->state->will();
    {
        std::lock_guard<std::mutex> one(s_starting);
        if (!shared->state->draws(s_program)) {
            ESP_LOGW(TAG, "The board can't be what its program says that it draws");
        }
        s_shared = shared;                      // Whole: others ask for its version all the time
    }

    esp_mqtt_client_config_t cfg = {};
    cfg.broker.address.uri = s_shared->settings.uri.c_str();
    if (std::strncmp(cfg.broker.address.uri, "mqtts://", 8) == 0) {
        if (!s_shared->settings.certificate.empty()) {
            cfg.broker.verification.certificate = s_shared->settings.certificate.c_str();
            if (!s_shared->settings.certificate_name.empty()) {
                cfg.broker.verification.common_name = s_shared->settings.certificate_name.c_str();
            }
        } else {
            // A broker reached over the internet must use mqtts://; check it against the IDF bundle
#if CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
            cfg.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
#else
            return ESP_ERR_NOT_SUPPORTED;   // Rather than a broker nobody has checked
#endif
        }
    }
    cfg.credentials.username = s_shared->settings.username.c_str();
    cfg.credentials.authentication.password = s_shared->settings.password.c_str();
    cfg.session.keepalive = 20;
    // The broker keeps nothing for a board that is away: "Open the gate" must not arrive when it is back an hour later
    cfg.session.disable_clean_session = false;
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

void Link::put(int steps)
{
    if (s_shared) {
        Locked locked;
        s_shared->state->put(steps, now_ms());
    }
}

void Link::turn(const std::string &control, int steps)
{
    if (s_shared) {
        Locked locked;
        s_shared->state->turn(control, steps, now_ms());
    }
}

void Link::move(const std::string &control, double share)
{
    if (s_shared) {
        Locked locked;
        s_shared->state->move(control, share, now_ms());
    }
}

void Link::gesture(const char *name, const std::string &target)
{
    if (s_shared) {
        Locked locked;
        s_shared->state->gesture(name, target, now_ms());
        s_shared->is_pressed = true;
    }
}

void Link::gesture(const char *component, const char *name, const std::string &target, const std::string &item, const std::string &hit)
{
    if (s_shared) {
        Locked locked;
        s_shared->state->gesture(component, name, target, now_ms(), item, hit);
        s_shared->is_pressed = true;
    }
}

void Link::drag(const std::string &range, double share, const std::string &view)
{
    if (s_shared) {
        Locked locked;
        s_shared->state->drag(range, share, view, now_ms());
    }
}

void Link::press(const char *component, bool held)
{
    if (s_shared) {
        Locked locked;
        s_shared->state->press(component, held, now_ms());
        s_shared->is_pressed = true;
    }
}

bool Link::draws(const std::string &json)
{
    std::lock_guard<std::mutex> one(s_starting);
    if (!s_shared) {
        s_program = json;
        return true;
    }
    Locked locked;
    return s_shared->state->draws(json);
}

void Link::shows_all_of(const std::string &view)
{
    if (s_shared) {
        Locked locked;
        s_shared->state->shows_all_of(view);
    }
}

void Link::readings(std::vector<Reading> readings)
{
    if (s_shared) {
        Locked locked;
        s_shared->state->readings(std::move(readings));
    }
}

void Link::offers(std::vector<Offer> offers)
{
    if (s_shared) {
        Locked locked;
        s_shared->state->offers(std::move(offers));
    }
}

std::vector<LinkState::Asked> Link::asked()
{
    if (!s_shared) {
        return {};
    }
    Locked locked;
    return s_shared->state->asked();
}

void Link::done(const LinkState::Asked &asked, bool ok)
{
    if (s_shared) {
        Locked locked;
        s_shared->state->done(asked, ok);
    }
}

void Link::refuse(const LinkState::Asked &asked, const std::string &why)
{
    if (s_shared) {
        Locked locked;
        s_shared->state->refuse(asked, why);
    }
}

std::map<std::string, Heard> Link::heard()
{
    if (!s_shared) {
        return {};
    }
    Locked locked;
    return s_shared->state->heard();
}

std::map<std::string, Happened> Link::happened()
{
    if (!s_shared) {
        return {};
    }
    Locked locked;
    return s_shared->state->happened();
}

std::optional<std::map<std::string, Heard>> Link::heard(uint32_t &seen)
{
    if (!s_shared) {
        return std::nullopt;
    }
    Locked locked;
    return s_shared->state->heard(seen);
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
