// sdks/esp-idf/xlinx/xlinx_core/test/link/main/main.cpp
// The real link.cpp with the real MQTT library, on a computer. Says each change of the connection; see check.py.
#include <cstdio>
#include <cstdlib>
#include <sys/time.h>
#include <unistd.h>
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "xlinx/link.hpp"

static esp_netif_t *s_net, *s_cable;

static std::string setting(const char *name)
{
    const char *value = std::getenv(name);
    return value ? value : "";
}

// These two ESP-IDF doesn't have on a computer. While the file NO_NETWORK is there, there is no network.
// While the file CABLE is there, a second one goes before the first.
extern "C" int64_t esp_timer_get_time()
{
    static timeval first;
    timeval now;
    gettimeofday(&now, nullptr);
    if (first.tv_sec == 0) {
        first = now;
    }
    return (now.tv_sec - first.tv_sec) * 1000000LL + now.tv_usec - first.tv_usec;
}

extern "C" esp_netif_t *esp_netif_get_default_netif()
{
    if (access(setting("NO_NETWORK").c_str(), F_OK) == 0) {
        return nullptr;
    }
    return access(setting("CABLE").c_str(), F_OK) == 0 ? s_cable : s_net;
}

static esp_netif_t *make_network(const char *key)
{
    static esp_netif_ip_info_t ip = {};
    ip.ip.addr = 0x0100007f;
    esp_netif_inherent_config_t base = {};
    base.flags = ESP_NETIF_FLAG_AUTOUP;
    base.ip_info = &ip;
    base.if_key = key;
    static int stack[8];                // Only has to be there
    esp_netif_config_t config = {};
    config.base = &base;
    config.stack = reinterpret_cast<const esp_netif_netstack_config_t *>(stack);
    return esp_netif_new(&config);
}

extern "C" void app_main()
{
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ESP_ERROR_CHECK(esp_netif_init());
    s_net = make_network("WIFI_STA_DEF");
    s_cable = make_network("CABLE");
    ESP_ERROR_CHECK(xlinx::Link::start({"xlinx", "knob-test", "9c41e0", {"{\"components\":[]}", "{\"surfaces\":[]}", "{}"}},
                                       {setting("URI"), setting("LOGIN"), setting("PASSWORD")}));
    const double end = std::atof(setting("SECONDS").c_str()), press_at = std::atof(setting("PRESS_AT").c_str());
    bool pressed = press_at == 0;
    uint32_t version = 0;
    for (double now = 0; now < end; now = esp_timer_get_time() / 1e6) {
        if (xlinx::Link::version() != version) {
            const auto view = xlinx::Link::view();
            version = view.version;
            std::printf("STATE %s\n", view.trouble ? view.trouble->key : view.connected ? "in" : "out");
        }
        if (!pressed && now > press_at) {
            pressed = true;
            xlinx::Link::press("press", false);
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    std::fflush(stdout);
    std::_Exit(0);
}
