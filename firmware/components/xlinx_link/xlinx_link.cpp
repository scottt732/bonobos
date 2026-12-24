#include "xlinx_link.hpp"

#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "os_config.hpp"
#include "xlinx_settings.hpp"
#include "xlinx/input.hpp"
#include "xlinx/link.hpp"

extern const char xlinx_json_start[] asm("_binary_xlinx_json_start");
extern const char xlinx_json_end[] asm("_binary_xlinx_json_end");

namespace xlinx_link {

static const char *TAG = "xlinx_link";
static std::string s_device_id, s_boot, s_certificate;

std::string device_id()
{
    return s_device_id;
}

std::string boot()
{
    return s_boot;
}

std::string own_id()
{
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_BASE);
    return device_id_from_mac(mac);
}

std::string broker()
{
    const auto settings = settings_from([](const char *key) { return os_config::get(key); });
    return settings ? address_of(settings->uri) : "";
}

const std::string &certificate()
{
    return s_certificate;
}

esp_err_t start()
{
    auto settings = settings_from([](const char *key) { return os_config::get(key); });
    if (!settings) {
        ESP_LOGI(TAG, "No broker set: run tools/bonobos.py xlinx");
        return ESP_ERR_NOT_FOUND;
    }
    s_device_id = own_id();
    s_certificate = settings->certificate;
    // The embedded text ends with a NUL that is not part of the JSON
    const size_t board_len = static_cast<size_t>(xlinx_json_end - xlinx_json_start) - 1;
    auto caps = xlinx::capabilities_from_board(xlinx_json_start, board_len, s_device_id, settings->key);
    if (!caps) {
        ESP_LOGE(TAG, "xlinx.json is not a board description");
        return ESP_ERR_INVALID_STATE;
    }
    s_boot = xlinx::make_boot_id(esp_random());
    xlinx::LinkConfig config{settings->prefix, s_device_id, s_boot, *caps};
    // Without a name and password that may be in the address: computers can read the log
    const size_t host = settings->uri.find('@');
    ESP_LOGI(TAG, "%s (boot %s) to %s", s_device_id.c_str(), s_boot.c_str(),
             settings->uri.c_str() + (host == std::string::npos ? 0 : host + 1));
    return xlinx::Link::start(std::move(config), {settings->uri, settings->username, settings->password,
                                                  settings->certificate, CERTIFICATE_NAME});
}

} // namespace xlinx_link
