#include "cable_network.hpp"

#include <atomic>
#include <cstring>
#include <mutex>

#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "lwip/esp_netif_net_stack.h"
#include "lwip/pbuf.h"
#include "time_service.h"

namespace host_link::cable_network {

static const char *TAG = "cable_net";
static constexpr int PRIORITY = 200;            // Wi-Fi has 100
static constexpr int MTU = 1500;
static constexpr int WAITING = 48;              // Packets to send. More are dropped, and TCP slows down.
static constexpr size_t STACK = 4 * 1024;

static esp_netif_t *s_netif;
static QueueHandle_t s_waiting;                 // Of std::string *
static std::atomic<bool> s_on = false;
static std::mutex s_sending;
static std::function<void(const std::string &)> s_send;

// The next four run in the network's own task, which must not wait for the cable

static esp_err_t transmit(void *, void *data, size_t size)
{
    auto *packet = new std::string(static_cast<const char *>(data), size);
    if (!s_on || xQueueSend(s_waiting, &packet, 0) != pdTRUE) {
        delete packet;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

static err_t output(netif *interface, pbuf *packet, const ip4_addr_t *)
{
    std::string whole(packet->tot_len, '\0');
    pbuf_copy_partial(packet, whole.data(), packet->tot_len, 0);
    return esp_netif_transmit(static_cast<esp_netif_t *>(interface->state), whole.data(), whole.size()) == ESP_OK ?
           ERR_OK : ERR_MEM;
}

static err_t output_ip6(netif *, pbuf *, const ip6_addr_t *)
{
    return ERR_RTE;         // The computer passes on IPv4 only
}

static err_t init(netif *interface)
{
    interface->name[0] = 'c';
    interface->name[1] = 'b';
    interface->mtu = MTU;
    interface->output = output;
    interface->output_ip6 = output_ip6;
    return ERR_OK;
}

static esp_err_t input(void *handle, void *data, size_t size, void *)
{
    auto *interface = static_cast<netif *>(handle);
    pbuf *packet = pbuf_alloc(PBUF_RAW, size, PBUF_RAM);
    if (!packet) {
        return ESP_ERR_NO_MEM;
    }
    pbuf_take(packet, data, size);
    if (interface->input(packet, interface) != ERR_OK) {
        pbuf_free(packet);
        return ESP_FAIL;
    }
    return ESP_OK;
}

static void send_waiting(void *)
{
    std::string *packet;
    while (xQueueReceive(s_waiting, &packet, portMAX_DELAY) == pdTRUE) {
        {
            std::lock_guard lock(s_sending);
            if (s_send) {
                s_send(*packet);
            }
        }
        delete packet;
    }
}

static bool create()
{
    // An address range for documentation, which no real network uses
    esp_netif_ip_info_t address = {};
    address.ip.addr = ESP_IP4TOADDR(192, 0, 2, 2);
    address.gw.addr = ESP_IP4TOADDR(192, 0, 2, 1);
    address.netmask.addr = ESP_IP4TOADDR(255, 255, 255, 0);
    esp_netif_inherent_config_t base = {};
    base.flags = ESP_NETIF_FLAG_AUTOUP;
    base.ip_info = &address;
    base.if_key = "CABLE";
    base.if_desc = "cable";
    base.route_prio = PRIORITY;
    static int handle;                          // Must be something
    esp_netif_driver_ifconfig_t driver = {};
    driver.handle = &handle;
    driver.transmit = transmit;
    esp_netif_netstack_config_t stack = {};
    stack.lwip.init_fn = init;
    stack.lwip.input_fn = input;
    const esp_netif_config_t config = {.base = &base, .driver = &driver, .stack = &stack};

    s_waiting = xQueueCreate(WAITING, sizeof(std::string *));
    s_netif = s_waiting ? esp_netif_new(&config) : nullptr;
    return s_netif && xTaskCreate(send_waiting, "cable_net", STACK, nullptr, 5, nullptr) == pdPASS;
}

bool start(std::function<void(const std::string &)> send)
{
    if (s_on) {
        return true;
    }
    static const bool created = create();
    if (!created) {
        ESP_LOGE(TAG, "Out of memory");
        return false;
    }
    {
        std::lock_guard lock(s_sending);
        s_send = std::move(send);
    }
    // Names are looked up by the computer as well, as its VPN may know more of them
    esp_netif_dns_info_t dns = {};
    dns.ip.type = ESP_IPADDR_TYPE_V4;
    dns.ip.u_addr.ip4.addr = ESP_IP4TOADDR(192, 0, 2, 1);
    s_on = true;
    esp_netif_action_start(s_netif, nullptr, 0, nullptr);
    esp_netif_set_dns_info(s_netif, ESP_NETIF_DNS_MAIN, &dns);
    ESP_LOGI(TAG, "Using the computer's network");
    time_service_start_sync();                  // Encrypted connections need the time
    return true;
}

void stop()
{
    if (!s_on.exchange(false)) {
        return;
    }
    esp_netif_action_stop(s_netif, nullptr, 0, nullptr);
    std::lock_guard lock(s_sending);
    s_send = nullptr;
    ESP_LOGI(TAG, "No longer using the computer's network");
}

bool is_on()
{
    return s_on;
}

void receive(const std::string &packet)
{
    if (s_on && !packet.empty() && packet.size() <= MTU) {
        esp_netif_receive(s_netif, const_cast<char *>(packet.data()), packet.size(), nullptr);
    }
}

} // namespace host_link::cable_network
