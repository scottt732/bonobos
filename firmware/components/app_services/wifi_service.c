/*
 * SPDX-FileCopyrightText: 2026 Waveshare
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "esp_check.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "lwip/dhcp.h"
#include "lwip/netif.h"
#include "nvs.h"
#include "time_service.h"
#include "wifi_service.h"

#define NVS_NAMESPACE       "storage"   // Where the Settings page kept the switch before this service
#define NVS_KEY_ENABLED     "wifi_en"
#define QUICK_RETRIES       3
#define RETRY_PERIOD_US     (30 * 1000 * 1000)  // After the quick retries, a dropped network is tried this often
#define WATCH_US            (2 * 1000 * 1000)   // While someone looks at the signal. Otherwise ROAM_CHECK_US.
#define SCAN_RECORDS_MAX    32
#define WATCH_LOOK_EVERY    3                   // Times of WATCH_US. Only on channels where this network was heard,
#define WATCH_LOOK_FULL     10                  // but every so many looks on all
#define SCAN_LOST_US        (15LL * 1000 * 1000)        // No search takes this long, so its end was missed
#define POINT_KEPT_US       (30LL * 1000 * 1000)
/* A search has to leave the channel in use. In between it goes back for this long, so that data still flows. */
#define SCAN_HOME_MS        100
/* Looking for a better access point of the same network, while the signal is weak and nothing needs it */
#define ROAM_CHECK_US       (10 * 1000 * 1000)
#define ROAM_BELOW          (-67)               // dBm. Better than this is good enough to stay.
#define ROAM_POOR           (-75)               // dBm. From here on pages and pictures take seconds.
#define ROAM_GAIN           8                   // dB. Less is not worth the seconds without a connection.
#define ROAM_GAIN_POOR      5                   // With a poor signal it is
#define ROAM_WAIT_MIN_US    (60LL * 1000 * 1000)        // Between looks: doubles while there is nothing better
#define ROAM_WAIT_MAX_US    (16LL * 60 * 1000 * 1000)
#define ROAM_WAIT_POOR_US   (2LL * 60 * 1000 * 1000)    // The longest with a poor signal
#define ROAM_BACK_US        (10LL * 60 * 1000 * 1000)   // Not back to the one just left before this

static const char *TAG = "wifi";

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static bool s_initialized;
static bool s_enabled;
static bool s_started;          // esp_wifi_start() done
static bool s_scanning;
static int64_t s_scan_started;
static wifi_service_state_t s_state = WIFI_SERVICE_OFF;
static wifi_service_fail_t s_fail;
static char s_ssid[WIFI_SERVICE_SSID_MAX];
static char s_ip[16];
static wifi_ap_record_t s_ap;   // The access point in use, as last heard. All 0 until then.
static int s_retries;
static wifi_service_ap_t s_aps[WIFI_SERVICE_SCAN_MAX];
static int s_ap_count;
static uint32_t s_scan_generation;
static esp_timer_handle_t s_retry_timer;
static esp_timer_handle_t s_roam_timer;
static esp_timer_handle_t s_watch_timer;
static bool (*volatile s_may_roam)(void);
static volatile bool s_looking;         // The scan that runs is for roaming
static int s_signal;                    // Smoothed, in dBm. 0 for not measured.
static int s_looked_at_signal;
static int64_t s_next_look;
static int64_t s_look_wait = ROAM_WAIT_MIN_US;
static uint8_t s_left[6];               // The access point before this one
static int64_t s_left_at;               // 0 for none
static esp_netif_t *s_netif;
static int64_t s_connected_at;
static uint32_t s_joins;
static struct {
    wifi_service_point_t point;
    int64_t heard_at;                   // 0 for a free place
} s_points[WIFI_SERVICE_POINTS_MAX];
static volatile bool s_watching;
static int s_watch_ticks;
static uint8_t s_better[6];             // What the last look found, while watching
static wifi_service_roam_t s_roam;      // As of the last look
static int s_roam_gain, s_roam_needed;

static bool load_enabled(void)
{
    nvs_handle_t nvs;
    int32_t value = 0;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs) == ESP_OK) {
        nvs_get_i32(nvs, NVS_KEY_ENABLED, &value);
        nvs_close(nvs);
    }
    return value != 0;
}

static void save_enabled(bool enabled)
{
    nvs_handle_t nvs;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs) == ESP_OK) {
        nvs_set_i32(nvs, NVS_KEY_ENABLED, enabled ? 1 : 0);
        nvs_commit(nvs);
        nvs_close(nvs);
    }
}

static void set_state(wifi_service_state_t state, wifi_service_fail_t fail)
{
    taskENTER_CRITICAL(&s_lock);
    s_state = state;
    s_fail = fail;
    if (state != WIFI_SERVICE_CONNECTED) {
        s_ip[0] = '\0';
    }
    taskEXIT_CRITICAL(&s_lock);
}

/* The driver keeps the network last joined in its own flash storage */
static bool get_saved_ssid(char *ssid)
{
    wifi_config_t config = {};
    ssid[0] = '\0';
    if (esp_wifi_get_config(WIFI_IF_STA, &config) == ESP_OK) {
        strlcpy(ssid, (const char *)config.sta.ssid, WIFI_SERVICE_SSID_MAX);
    }
    return ssid[0] != '\0';
}

/* What every join uses, also for networks saved by earlier firmware */
static void apply_join_options(wifi_config_t *config)
{
    // Any security the network offers is accepted; WPA3 networks may use either way of deriving the key
    config->sta.threshold.authmode = WIFI_AUTH_OPEN;
    config->sta.pmf_cfg.capable = true;
    config->sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    // Of several access points with this name, the strongest. Otherwise it is the first one found.
    config->sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    config->sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    // When that one refuses, the next one
    config->sta.failure_retry_cnt = 1;
}

static void connect_saved(void)
{
    char ssid[WIFI_SERVICE_SSID_MAX];
    if (!get_saved_ssid(ssid)) {
        set_state(WIFI_SERVICE_IDLE, WIFI_SERVICE_FAIL_NONE);
        return;
    }
    wifi_config_t config = {};
    if (esp_wifi_get_config(WIFI_IF_STA, &config) == ESP_OK && (config.sta.threshold.authmode != WIFI_AUTH_OPEN ||
            config.sta.sae_pwe_h2e != WPA3_SAE_PWE_BOTH || !config.sta.pmf_cfg.capable ||
            config.sta.scan_method != WIFI_ALL_CHANNEL_SCAN || config.sta.failure_retry_cnt != 1)) {
        apply_join_options(&config);
        esp_wifi_set_config(WIFI_IF_STA, &config);
    }
    taskENTER_CRITICAL(&s_lock);
    strlcpy(s_ssid, ssid, sizeof(s_ssid));
    taskEXIT_CRITICAL(&s_lock);
    set_state(WIFI_SERVICE_CONNECTING, WIFI_SERVICE_FAIL_NONE);
    ESP_LOGI(TAG, "Joining %s", ssid);
    const esp_err_t ret = esp_wifi_connect();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Join %s failed: %s", ssid, esp_err_to_name(ret));
        set_state(WIFI_SERVICE_IDLE, WIFI_SERVICE_FAIL_OTHER);
        esp_timer_stop(s_retry_timer);
        esp_timer_start_once(s_retry_timer, RETRY_PERIOD_US);
    }
}

static void retry_cb(void *arg)
{
    (void)arg;
    taskENTER_CRITICAL(&s_lock);
    const bool retry = s_enabled && s_state == WIFI_SERVICE_IDLE && s_fail != WIFI_SERVICE_FAIL_PASSWORD;
    taskEXIT_CRITICAL(&s_lock);
    if (retry) {
        s_retries = 0;
        connect_saved();
    }
}

static wifi_service_fail_t fail_from_reason(uint8_t reason)
{
    switch (reason) {
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_MIC_FAILURE:
        return WIFI_SERVICE_FAIL_PASSWORD;
    case WIFI_REASON_NO_AP_FOUND:
        return WIFI_SERVICE_FAIL_NOT_FOUND;
    default:
        return WIFI_SERVICE_FAIL_OTHER;
    }
}

/* Under the lock. The radio may also change by itself, when the access point tells it to. */
static void set_ap(const wifi_ap_record_t *ap)
{
    if (strcmp((const char *)ap->ssid, (const char *)s_ap.ssid) != 0) {
        memset(s_points, 0, sizeof(s_points));          // Of another network
        s_left_at = 0;
    } else if (memcmp(ap->bssid, s_ap.bssid, sizeof(ap->bssid)) != 0) {
        memcpy(s_left, s_ap.bssid, sizeof(s_left));
        s_left_at = esp_timer_get_time();
        s_roam = WIFI_SERVICE_ROAM_LOOKING;
        s_signal = 0;
    }
    s_ap = *ap;
}

/* Waits for the co-processor, which can take long just when Wi-Fi is bad. So never on the display's task. */
static bool hear_ap(wifi_ap_record_t *ap)
{
    if (s_scanning && esp_timer_get_time() - s_scan_started > SCAN_LOST_US) {
        ESP_LOGW(TAG, "A search never ended");
        s_looking = s_scanning = false;
    }
    if (s_state != WIFI_SERVICE_CONNECTED || s_scanning || esp_wifi_sta_get_ap_info(ap) != ESP_OK) {
        return false;
    }
    taskENTER_CRITICAL(&s_lock);
    set_ap(ap);
    taskEXIT_CRITICAL(&s_lock);
    s_signal = s_signal ? (s_signal * 3 + ap->rssi) / 4 : ap->rssi;
    return true;
}

/* Remembers which access points of this network there are */
static void note_points(const wifi_ap_record_t *records, int count)
{
    const int64_t now = esp_timer_get_time();
    taskENTER_CRITICAL(&s_lock);
    for (int i = 0; i < count; i++) {
        if (strcmp((const char *)records[i].ssid, s_ssid) != 0) {
            continue;
        }
        int place = 0;                  // Its own, or the one heard longest ago
        for (int j = 0; j < WIFI_SERVICE_POINTS_MAX; j++) {
            if (s_points[j].heard_at && memcmp(s_points[j].point.bssid, records[i].bssid, sizeof(records[i].bssid)) == 0) {
                place = j;
                break;
            }
            if (s_points[j].heard_at < s_points[place].heard_at) {
                place = j;
            }
        }
        wifi_service_point_t *point = &s_points[place].point;
        memcpy(point->bssid, records[i].bssid, sizeof(point->bssid));
        point->channel = records[i].primary;
        point->rssi = records[i].rssi;
        s_points[place].heard_at = now;
    }
    taskEXIT_CRITICAL(&s_lock);
}

/* Where it is worth looking for this network. 0 for everywhere. */
static uint16_t known_channels(void)
{
    uint16_t channels = 0;
    taskENTER_CRITICAL(&s_lock);
    for (int i = 0; i < WIFI_SERVICE_POINTS_MAX; i++) {
        if (s_points[i].heard_at && s_points[i].point.channel >= 1 && s_points[i].point.channel <= 14) {
            channels |= 1 << s_points[i].point.channel;
        }
    }
    taskEXIT_CRITICAL(&s_lock);
    return channels;
}

/* Looks for access points of the network in use. roam() has them when done. */
static bool look(const wifi_ap_record_t *ap, uint16_t channels)
{
    uint8_t ssid[sizeof(ap->ssid)];
    memcpy(ssid, ap->ssid, sizeof(ssid));
    const wifi_scan_config_t scan = {
        .ssid = ssid,
        // Bluetooth has the same radio about half of the time, so with less most access points stay unheard
        .scan_time.active = {.min = 80, .max = 150},
        .home_chan_dwell_time = SCAN_HOME_MS,
        .channel_bitmap.ghz_2_channels = channels,
    };
    s_looking = true;
    s_scan_started = esp_timer_get_time();
    s_scanning = true;
    if (esp_wifi_scan_start(&scan, false) != ESP_OK) {
        s_looking = s_scanning = false;
        return false;
    }
    return true;
}

static void watch_cb(void *arg)
{
    (void)arg;
    wifi_ap_record_t ap = {};
    if (!hear_ap(&ap) || !s_may_roam || !s_may_roam()) {
        return;
    }
    const int tick = s_watch_ticks++;
    if (tick % WATCH_LOOK_EVERY == 0) {
        look(&ap, tick % (WATCH_LOOK_EVERY * WATCH_LOOK_FULL) == 0 ? 0 : known_channels());
    }
}

static void roam_check_cb(void *arg)
{
    (void)arg;
    wifi_ap_record_t ap = {};
    if (!hear_ap(&ap)) {
        return;
    }
    const int64_t now = esp_timer_get_time();
    if (s_signal > ROAM_BELOW) {
        return;
    }
    if (s_signal < s_looked_at_signal - ROAM_GAIN) {
        s_look_wait = ROAM_WAIT_MIN_US;         // It got worse, perhaps because someone moved the device
        s_next_look = 0;
    }
    if (now < s_next_look || !s_may_roam || !s_may_roam()) {
        return;
    }
    if (!look(&ap, 0)) {
        return;
    }
    s_looked_at_signal = s_signal;
    const int64_t longest = s_signal <= ROAM_POOR ? ROAM_WAIT_POOR_US : ROAM_WAIT_MAX_US;
    s_look_wait = s_look_wait > longest ? longest : s_look_wait;
    s_next_look = now + s_look_wait;
    s_look_wait = s_look_wait * 2 > longest ? longest : s_look_wait * 2;
}

/* After that scan */
static void roam(void)
{
    uint16_t count = SCAN_RECORDS_MAX;
    wifi_ap_record_t *records = calloc(count, sizeof(*records));
    if (!records || esp_wifi_scan_get_ap_records(&count, records) != ESP_OK) {
        count = 0;
        esp_wifi_clear_ap_list();
    }
    note_points(records, count);
    s_looking = s_scanning = false;
    wifi_ap_record_t ap = {};
    const bool connected = s_state == WIFI_SERVICE_CONNECTED && esp_wifi_sta_get_ap_info(&ap) == ESP_OK;
    const wifi_ap_record_t *best = NULL;
    int own = s_signal;                 // As this look heard it, to compare like with like
    if (connected) {
        ESP_LOGI(TAG, "Signal %d dBm from ..%02x:%02x on channel %u. Heard %u of this network in %d ms:", s_signal, ap.bssid[4],
                 ap.bssid[5], ap.primary, count, (int)((esp_timer_get_time() - s_scan_started) / 1000));
    }
    for (int i = 0; connected && i < count; i++) {
        ESP_LOGI(TAG, "  ..%02x:%02x on channel %u: %d dBm", records[i].bssid[4], records[i].bssid[5], records[i].primary, records[i].rssi);
        if (memcmp(records[i].bssid, ap.bssid, sizeof(ap.bssid)) == 0) {
            own = records[i].rssi;
        } else if (strcmp((char *)records[i].ssid, (char *)ap.ssid) == 0 &&
                (!best || records[i].rssi > best->rssi)) {
            best = &records[i];
        }
    }
    const int gain = s_signal <= ROAM_POOR ? ROAM_GAIN_POOR : ROAM_GAIN;
    // Two that are about as strong would otherwise take turns, each time with seconds without a connection
    const bool just_left = best && s_left_at && esp_timer_get_time() - s_left_at < ROAM_BACK_US &&
                           memcmp(best->bssid, s_left, sizeof(s_left)) == 0;
    const int needed = just_left ? 2 * ROAM_GAIN : gain;
    bool better = s_signal && s_signal <= ROAM_BELOW && best && best->rssi >= own + needed;
    if (connected && count > 0) {
        s_roam = !best ? WIFI_SERVICE_ROAM_ALONE : better ? WIFI_SERVICE_ROAM_SOON : WIFI_SERVICE_ROAM_NO_GAIN;
        s_roam_gain = best ? best->rssi - own : 0;
        s_roam_needed = needed;
    }
    if (s_watching) {
        // With a look every few seconds, one that was heard well by chance would do. So twice in a row.
        const bool again = better && memcmp(best->bssid, s_better, sizeof(s_better)) == 0;
        memset(s_better, 0, sizeof(s_better));
        if (better) {
            memcpy(s_better, best->bssid, sizeof(s_better));
        }
        better = again;
    }
    if (better && s_may_roam && s_may_roam()) {
        ESP_LOGI(TAG, "Changing to the best other one");
        s_signal = 0;
        s_retries = 0;
        set_state(WIFI_SERVICE_CONNECTING, WIFI_SERVICE_FAIL_NONE);
        esp_wifi_disconnect();
        const esp_err_t ret = esp_wifi_connect();       // Takes the strongest
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Changing failed: %s", esp_err_to_name(ret));
            set_state(WIFI_SERVICE_IDLE, WIFI_SERVICE_FAIL_OTHER);
            esp_timer_stop(s_retry_timer);
            esp_timer_start_once(s_retry_timer, RETRY_PERIOD_US);
        }
    }
    free(records);
}

static int compare_points(const void *a, const void *b)
{
    return ((const wifi_service_point_t *)b)->rssi - ((const wifi_service_point_t *)a)->rssi;
}

static int compare_rssi(const void *a, const void *b)
{
    return ((const wifi_ap_record_t *)b)->rssi - ((const wifi_ap_record_t *)a)->rssi;
}

static void collect_scan(void)
{
    uint16_t count = SCAN_RECORDS_MAX;
    wifi_ap_record_t *records = calloc(count, sizeof(*records));
    // Fetching the records also frees the driver's copy, so it is done even after a failed scan
    if (!records || esp_wifi_scan_get_ap_records(&count, records) != ESP_OK) {
        count = 0;
        esp_wifi_clear_ap_list();
    }
    note_points(records, count);
    qsort(records, count, sizeof(*records), compare_rssi);
    wifi_service_ap_t aps[WIFI_SERVICE_SCAN_MAX];
    int n = 0;
    for (int i = 0; i < count; i++) {
        ESP_LOGI(TAG, "Found %s at %02x:%02x:%02x, channel %u, %d dBm, auth %d", (const char *)records[i].ssid,
                 records[i].bssid[3], records[i].bssid[4], records[i].bssid[5], records[i].primary, records[i].rssi,
                 records[i].authmode);
    }
    for (int i = 0; i < count && n < WIFI_SERVICE_SCAN_MAX; i++) {
        const char *ssid = (const char *)records[i].ssid;
        bool seen = ssid[0] == '\0';    // Hidden networks have no name to show
        for (int j = 0; j < n && !seen; j++) {
            seen = strcmp(aps[j].ssid, ssid) == 0;
        }
        if (!seen) {
            strlcpy(aps[n].ssid, ssid, sizeof(aps[n].ssid));
            aps[n].rssi = records[i].rssi;
            aps[n].secure = records[i].authmode != WIFI_AUTH_OPEN;
            n++;
        }
    }
    free(records);
    taskENTER_CRITICAL(&s_lock);
    memcpy(s_aps, aps, sizeof(aps[0]) * n);
    s_ap_count = n;
    s_scan_generation++;
    s_scanning = false;
    taskEXIT_CRITICAL(&s_lock);
}

static void event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT) {
        switch (id) {
        case WIFI_EVENT_STA_START:
            if (s_enabled) {
                connect_saved();
            }
            break;
        case WIFI_EVENT_STA_DISCONNECTED: {
            const wifi_event_sta_disconnected_t *event = data;
            ESP_LOGI(TAG, "Disconnected from %.32s, reason %u, rssi %d", (const char *)event->ssid, event->reason,
                     event->rssi);
            s_looking = s_scanning = false;     // The end of a search may not be reported any more
            // Our own disconnects, before joining another network or switching off
            if (!s_enabled || event->reason == WIFI_REASON_ASSOC_LEAVE) {
                break;
            }
            const wifi_service_fail_t fail = fail_from_reason(event->reason);
            if (fail != WIFI_SERVICE_FAIL_PASSWORD && s_retries < QUICK_RETRIES) {
                s_retries++;
                set_state(WIFI_SERVICE_CONNECTING, WIFI_SERVICE_FAIL_NONE);
                const esp_err_t ret = esp_wifi_connect();
                if (ret != ESP_OK) {
                    ESP_LOGW(TAG, "Retry failed: %s", esp_err_to_name(ret));
                }
                break;
            }
            ESP_LOGI(TAG, "Connect gave up (reason %u)", event->reason);
            s_retries = 0;
            set_state(WIFI_SERVICE_IDLE, fail);
            if (fail != WIFI_SERVICE_FAIL_PASSWORD) {
                esp_timer_stop(s_retry_timer);
                esp_timer_start_once(s_retry_timer, RETRY_PERIOD_US);
                s_scan_started = esp_timer_get_time();
                s_scanning = esp_wifi_scan_start(NULL, false) == ESP_OK;    // So that the log says what there is to join
            }
            break;
        }
        case WIFI_EVENT_SCAN_DONE:
            if (s_looking) {
                roam();
            } else {
                collect_scan();
            }
            break;
        default:
            break;
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = data;
        wifi_ap_record_t ap = {};
        const bool have_ap = esp_wifi_sta_get_ap_info(&ap) == ESP_OK;
        taskENTER_CRITICAL(&s_lock);
        s_state = WIFI_SERVICE_CONNECTED;
        s_fail = WIFI_SERVICE_FAIL_NONE;
        snprintf(s_ip, sizeof(s_ip), IPSTR, IP2STR(&event->ip_info.ip));
        if (have_ap) {
            set_ap(&ap);
            strlcpy(s_ssid, (const char *)ap.ssid, sizeof(s_ssid));
        }
        s_connected_at = esp_timer_get_time();
        s_joins++;
        taskEXIT_CRITICAL(&s_lock);
        s_signal = 0;
        s_retries = 0;
        ESP_LOGI(TAG, "Connected to %s, channel %u, %d dBm, " IPSTR, s_ssid, ap.primary, ap.rssi, IP2STR(&event->ip_info.ip));
        time_service_start_sync();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP) {
        if (s_state == WIFI_SERVICE_CONNECTED) {
            set_state(WIFI_SERVICE_CONNECTING, WIFI_SERVICE_FAIL_NONE);
        }
    }
}

esp_err_t wifi_service_init(void)
{
    if (s_initialized) {
        return ESP_OK;
    }
    esp_err_t ret = esp_netif_init();
    ESP_RETURN_ON_FALSE(ret == ESP_OK || ret == ESP_ERR_INVALID_STATE, ret, TAG, "Netif init failed");
    ret = esp_event_loop_create_default();
    ESP_RETURN_ON_FALSE(ret == ESP_OK || ret == ESP_ERR_INVALID_STATE, ret, TAG, "Event loop failed");
    s_netif = esp_netif_create_default_wifi_sta();
    ESP_RETURN_ON_FALSE(s_netif, ESP_FAIL, TAG, "Create station netif failed");
    const wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&config), TAG, "Wi-Fi init failed");
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), TAG, "Set station mode failed");
    // The name under which Home Assistant finds the device, so that the router's list has it too
    uint8_t mac[6];
    char host[WIFI_SERVICE_SSID_MAX];
    if (esp_wifi_get_mac(WIFI_IF_STA, mac) == ESP_OK) {
        snprintf(host, sizeof(host), "bonobos-%02x%02x%02x", mac[3], mac[4], mac[5]);
        esp_netif_set_hostname(s_netif, host);
    } else {
        ESP_LOGW(TAG, "No address yet, so no host name");
    }
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, event_handler, NULL), TAG,
                        "Register Wi-Fi events failed");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID, event_handler, NULL), TAG,
                        "Register IP events failed");
    const esp_timer_create_args_t retry_args = {
        .callback = retry_cb,
        .name = "wifi_retry",
    };
    ESP_RETURN_ON_ERROR(esp_timer_create(&retry_args, &s_retry_timer), TAG, "Create retry timer failed");
    const esp_timer_create_args_t roam_args = {
        .callback = roam_check_cb,
        .name = "wifi_roam",
        .skip_unhandled_events = true,
    };
    ESP_RETURN_ON_ERROR(esp_timer_create(&roam_args, &s_roam_timer), TAG, "Create roam timer failed");
    ESP_RETURN_ON_ERROR(esp_timer_start_periodic(s_roam_timer, ROAM_CHECK_US), TAG, "Start roam timer failed");
    const esp_timer_create_args_t watch_args = {
        .callback = watch_cb,
        .name = "wifi_watch",
        .skip_unhandled_events = true,
    };
    ESP_RETURN_ON_ERROR(esp_timer_create(&watch_args, &s_watch_timer), TAG, "Create watch timer failed");
    s_initialized = true;

    get_saved_ssid(s_ssid);
    s_enabled = load_enabled();
    ESP_LOGI(TAG, "Wi-Fi %s, saved network: %s", s_enabled ? "on" : "off", s_ssid[0] ? s_ssid : "none");
    if (s_enabled) {
        set_state(WIFI_SERVICE_IDLE, WIFI_SERVICE_FAIL_NONE);
        ret = esp_wifi_start();
        s_started = ret == ESP_OK;
        ESP_RETURN_ON_ERROR(ret, TAG, "Wi-Fi start failed");
    }
    return ESP_OK;
}

esp_err_t wifi_service_set_enabled(bool enabled)
{
    ESP_RETURN_ON_FALSE(s_initialized, ESP_ERR_INVALID_STATE, TAG, "Not initialized");
    if (enabled == s_enabled) {
        return ESP_OK;
    }
    s_enabled = enabled;
    save_enabled(enabled);
    esp_timer_stop(s_retry_timer);
    s_retries = 0;
    if (!enabled) {
        esp_wifi_disconnect();
        esp_wifi_stop();
        s_started = false;
        s_looking = false;
        taskENTER_CRITICAL(&s_lock);
        s_scanning = false;
        taskEXIT_CRITICAL(&s_lock);
        set_state(WIFI_SERVICE_OFF, WIFI_SERVICE_FAIL_NONE);
        return ESP_OK;
    }
    set_state(WIFI_SERVICE_IDLE, WIFI_SERVICE_FAIL_NONE);
    if (s_started) {
        connect_saved();
        return ESP_OK;
    }
    // The start event joins the saved network
    const esp_err_t ret = esp_wifi_start();
    s_started = ret == ESP_OK;
    return ret;
}

void wifi_service_get_info(wifi_service_info_t *info)
{
    taskENTER_CRITICAL(&s_lock);
    info->state = s_state;
    info->fail = s_fail;
    info->rssi = s_ap.rssi;
    strlcpy(info->ssid, s_ssid, sizeof(info->ssid));
    strlcpy(info->ip, s_ip, sizeof(info->ip));
    taskEXIT_CRITICAL(&s_lock);
}

static const char *standard_name(const wifi_ap_record_t *ap)
{
    return ap->phy_11ax ? "Wi-Fi 6" : ap->phy_11ac ? "Wi-Fi 5" : ap->phy_11n ? "Wi-Fi 4" : ap->phy_11g ? "802.11g" :
           ap->phy_11b ? "802.11b" : "";
}

static const char *security_name(wifi_auth_mode_t mode)
{
    switch (mode) {
    case WIFI_AUTH_OPEN:
        return "None";
    case WIFI_AUTH_WEP:
        return "WEP";
    case WIFI_AUTH_WPA_PSK:
        return "WPA";
    case WIFI_AUTH_WPA2_PSK:
    case WIFI_AUTH_WPA_WPA2_PSK:
        return "WPA2";
    case WIFI_AUTH_WPA3_PSK:
        return "WPA3";
    case WIFI_AUTH_WPA2_WPA3_PSK:
        return "WPA2 or WPA3";
    default:
        return "Other";
    }
}

static void get_dns(esp_netif_dns_type_t type, char *text, size_t size)
{
    esp_netif_dns_info_t dns = {};
    if (esp_netif_get_dns_info(s_netif, type, &dns) == ESP_OK && dns.ip.type == ESP_IPADDR_TYPE_V4 &&
            dns.ip.u_addr.ip4.addr != 0) {
        snprintf(text, size, IPSTR, IP2STR(&dns.ip.u_addr.ip4));
    }
}

/* On the network's own task, as switching Wi-Fi off frees what this reads */
static esp_err_t get_dhcp(void *context)
{
    wifi_service_details_t *details = context;
    const struct netif *lwip = esp_netif_get_netif_impl(s_netif);
    const struct dhcp *dhcp = lwip ? netif_dhcp_data(lwip) : NULL;
    if (dhcp) {
        ip4addr_ntoa_r(ip_2_ip4(&dhcp->server_ip_addr), details->dhcp_server, sizeof(details->dhcp_server));
        details->lease_s = dhcp->offered_t0_lease;
    }
    return ESP_OK;
}

void wifi_service_watch_signal(bool on)
{
    s_watching = on;
    if (s_watch_timer) {
        esp_timer_stop(s_watch_timer);
        s_watch_ticks = 0;
        memset(s_better, 0, sizeof(s_better));
        if (on) {
            esp_timer_start_periodic(s_watch_timer, WATCH_US);
        }
    }
}

void wifi_service_get_details(wifi_service_details_t *details)
{
    memset(details, 0, sizeof(*details));
    details->standard = details->security = "";
    if (!s_initialized) {
        return;
    }
    const char *host = NULL;
    if (esp_netif_get_hostname(s_netif, &host) == ESP_OK && host) {
        strlcpy(details->host, host, sizeof(details->host));
    }
    esp_netif_get_mac(s_netif, details->mac);
    taskENTER_CRITICAL(&s_lock);
    const wifi_ap_record_t ap = s_ap;
    details->joins = s_joins;
    details->connected = s_state == WIFI_SERVICE_CONNECTED;
    const int64_t connected_at = s_connected_at;
    details->changed = s_left_at != 0;
    details->changed_s = (esp_timer_get_time() - s_left_at) / 1000000;
    memcpy(details->changed_from, s_left, sizeof(details->changed_from));
    details->roam = s_signal > ROAM_BELOW ? WIFI_SERVICE_ROAM_GOOD : s_roam == WIFI_SERVICE_ROAM_GOOD ? WIFI_SERVICE_ROAM_LOOKING : s_roam;
    details->roam_gain = s_roam_gain;
    details->roam_needed = s_roam_needed;
    taskEXIT_CRITICAL(&s_lock);
    if (!details->connected) {
        return;
    }
    strlcpy(details->ssid, (const char *)ap.ssid, sizeof(details->ssid));
    memcpy(details->bssid, ap.bssid, sizeof(details->bssid));
    details->channel = ap.primary;
    details->rssi = ap.rssi;
    details->rssi_average = s_signal ? s_signal : ap.rssi;
    details->standard = standard_name(&ap);
    details->security = security_name(ap.authmode);
    details->connected_s = (esp_timer_get_time() - connected_at) / 1000000;

    esp_netif_ip_info_t ip = {};
    if (esp_netif_get_ip_info(s_netif, &ip) == ESP_OK) {
        snprintf(details->ip, sizeof(details->ip), IPSTR, IP2STR(&ip.ip));
        snprintf(details->netmask, sizeof(details->netmask), IPSTR, IP2STR(&ip.netmask));
        snprintf(details->gateway, sizeof(details->gateway), IPSTR, IP2STR(&ip.gw));
    }
    get_dns(ESP_NETIF_DNS_MAIN, details->dns[0], sizeof(details->dns[0]));
    get_dns(ESP_NETIF_DNS_BACKUP, details->dns[1], sizeof(details->dns[1]));
    esp_netif_dhcp_status_t status = ESP_NETIF_DHCP_INIT;
    if (esp_netif_dhcpc_get_status(s_netif, &status) == ESP_OK && status == ESP_NETIF_DHCP_STARTED) {
        esp_netif_tcpip_exec(get_dhcp, details);
    }
}

int wifi_service_get_points(wifi_service_point_t *points, int max)
{
    const int64_t now = esp_timer_get_time();
    int n = 0;
    taskENTER_CRITICAL(&s_lock);
    const bool connected = s_state == WIFI_SERVICE_CONNECTED;
    if (connected && max > 0) {
        // This one is measured more often than the rest
        points[n] = (wifi_service_point_t) {.channel = s_ap.primary, .rssi = s_ap.rssi, .in_use = true};
        memcpy(points[n].bssid, s_ap.bssid, sizeof(s_ap.bssid));
        n++;
    }
    for (int i = 0; i < WIFI_SERVICE_POINTS_MAX && n < max; i++) {
        const wifi_service_point_t *point = &s_points[i].point;
        if (s_points[i].heard_at && now - s_points[i].heard_at < POINT_KEPT_US &&
                !(connected && memcmp(point->bssid, s_ap.bssid, sizeof(s_ap.bssid)) == 0)) {
            points[n++] = *point;
        }
    }
    taskEXIT_CRITICAL(&s_lock);
    qsort(points, n, sizeof(*points), compare_points);
    return n;
}

void wifi_service_set_roaming(bool (*allowed)(void))
{
    s_may_roam = allowed;
}

esp_err_t wifi_service_scan(void)
{
    ESP_RETURN_ON_FALSE(s_started, ESP_ERR_INVALID_STATE, TAG, "Wi-Fi is off");
    if (s_scanning) {
        return ESP_OK;
    }
    // A scan would get in the way of joining a network
    if (s_state == WIFI_SERVICE_CONNECTING) {
        return ESP_ERR_INVALID_STATE;
    }
    // Fails while a connection is being set up; the caller asks again later
    const wifi_scan_config_t scan = {
        .home_chan_dwell_time = SCAN_HOME_MS,
    };
    const esp_err_t ret = esp_wifi_scan_start(&scan, false);
    if (ret == ESP_OK) {
        taskENTER_CRITICAL(&s_lock);
        s_scan_started = esp_timer_get_time();
        s_scanning = true;
        taskEXIT_CRITICAL(&s_lock);
    }
    return ret;
}

bool wifi_service_is_scanning(void)
{
    return s_scanning;
}

int wifi_service_get_scan(wifi_service_ap_t *aps, int max, uint32_t *generation)
{
    taskENTER_CRITICAL(&s_lock);
    const int n = s_ap_count < max ? s_ap_count : max;
    memcpy(aps, s_aps, sizeof(aps[0]) * n);
    if (generation) {
        *generation = s_scan_generation;
    }
    taskEXIT_CRITICAL(&s_lock);
    return n;
}

esp_err_t wifi_service_connect(const char *ssid, const char *password)
{
    ESP_RETURN_ON_FALSE(s_initialized, ESP_ERR_INVALID_STATE, TAG, "Not initialized");
    ESP_RETURN_ON_FALSE(ssid && ssid[0] && strlen(ssid) < WIFI_SERVICE_SSID_MAX, ESP_ERR_INVALID_ARG, TAG, "Bad SSID");
    ESP_RETURN_ON_FALSE(!password || strlen(password) < WIFI_SERVICE_PASSWORD_MAX, ESP_ERR_INVALID_ARG, TAG,
                        "Password too long");
    wifi_config_t config = {};
    strlcpy((char *)config.sta.ssid, ssid, sizeof(config.sta.ssid));
    if (password) {
        strlcpy((char *)config.sta.password, password, sizeof(config.sta.password));
    }
    apply_join_options(&config);

    esp_timer_stop(s_retry_timer);
    s_retries = 0;
    taskENTER_CRITICAL(&s_lock);
    strlcpy(s_ssid, ssid, sizeof(s_ssid));
    taskEXIT_CRITICAL(&s_lock);
    set_state(WIFI_SERVICE_CONNECTING, WIFI_SERVICE_FAIL_NONE);
    ESP_LOGI(TAG, "Joining %s with a %u-character password", ssid, password ? (unsigned)strlen(password) : 0);
    if (s_started) {
        if (s_scanning) {
            esp_wifi_scan_stop();
        }
        esp_wifi_disconnect();
    }
    ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_STA, &config), TAG, "Set config failed");
    if (!s_enabled) {
        s_enabled = true;
        save_enabled(true);
    }
    if (!s_started) {
        // The start event joins the network just saved
        const esp_err_t ret = esp_wifi_start();
        s_started = ret == ESP_OK;
        return ret;
    }
    const esp_err_t ret = esp_wifi_connect();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Join %s failed: %s", ssid, esp_err_to_name(ret));
        set_state(WIFI_SERVICE_IDLE, WIFI_SERVICE_FAIL_OTHER);
        esp_timer_stop(s_retry_timer);
        esp_timer_start_once(s_retry_timer, RETRY_PERIOD_US);
    }
    return ret;
}

esp_err_t wifi_service_forget(void)
{
    ESP_RETURN_ON_FALSE(s_initialized, ESP_ERR_INVALID_STATE, TAG, "Not initialized");
    esp_timer_stop(s_retry_timer);
    if (s_started) {
        esp_wifi_disconnect();
    }
    wifi_config_t config = {};
    const esp_err_t ret = esp_wifi_set_config(WIFI_IF_STA, &config);
    taskENTER_CRITICAL(&s_lock);
    s_ssid[0] = '\0';
    taskEXIT_CRITICAL(&s_lock);
    set_state(s_enabled ? WIFI_SERVICE_IDLE : WIFI_SERVICE_OFF, WIFI_SERVICE_FAIL_NONE);
    return ret;
}
