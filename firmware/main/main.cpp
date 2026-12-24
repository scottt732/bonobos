/*
 * SPDX-FileCopyrightText: 2023-2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#include "esp_brookesia.hpp"
#include "boost/thread.hpp"
#ifdef ESP_UTILS_LOG_TAG
#   undef ESP_UTILS_LOG_TAG
#endif
#define ESP_UTILS_LOG_TAG "Main"
#include "esp_lib_utils.h"

#include "esp_event.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include "esp_wifi.h"
#include "esp_extconn.h"
#include "hal/cache_ll.h"

#include "board_app.h"
#include "audio_service.h"
#include "storage_service.h"
#include "dial_service.h"
#include "bt_service.h"
#include "haptic_service.h"
#include "power_service.h"
#include "time_service.h"
#include "wifi_service.h"

#include "Settings.hpp"
#include "Market.hpp"
#include "github.hpp"
#include "releases.hpp"
#include "splash.hpp"
#include "home_screen.hpp"
#include "app_host.hpp"
#include "control_panel.hpp"
#include "two_fingers_service.hpp"
#include "ha_link.hpp"
#include "updater.hpp"
#include "app_fonts.hpp"
#include "card_files.hpp"
#include "flash_files.hpp"
#include "host_link.hpp"
#include "os_config.hpp"
#include "wallpaper.hpp"
#include "voice.hpp"
#include "wake_word.hpp"
#include "xlinx_link.hpp"
#include "esp_heap_caps.h"
#include <algorithm>
#include <memory>

using namespace esp_brookesia;
using namespace esp_brookesia::gui;
using namespace esp_brookesia::systems::phone;

constexpr bool EXAMPLE_SHOW_MEM_INFO = true;

/* Turns home screen pages. Apps that use the dial attach above this listener while in front. */
static void launcher_dial_cb(int steps, void *user_ctx)
{
    Phone *phone = static_cast<Phone *>(user_ctx);
    auto &display = phone->getDisplay();
    AppLauncher *launcher = display.getAppLauncher();
    RecentsScreen *recents = display.getRecentsScreen();
    // An app that ignores the dial, or the recents screen, may be in front of the launcher
    if ((lv_screen_active() != display.getMainScreen()) || !launcher->checkVisible() ||
            ((recents != nullptr) && recents->checkVisible())) {
        return;
    }
    const int last_page = launcher->getPageNum() - 1;
    launcher->scrollToPage(std::clamp(launcher->getActiveScreenIndex() + steps, 0, last_page));
}

/* The apps that are open, for the control panel. All with the LVGL lock. */
static Phone *s_phone;

static std::vector<control_panel::OpenApp> list_open_apps()
{
    std::vector<control_panel::OpenApp> apps;
    auto &manager = s_phone->getManager();
    for (int i = 0; i < manager.getRunningAppCount(); i++) {
        if (const systems::base::App *app = manager.getRunningAppByIdenx(i)) {
            apps.push_back({app->getId(), app->getName(), app->getLauncherIcon().resource});
        }
    }
    std::sort(apps.begin(), apps.end(), [](const auto &a, const auto &b) { return a.id < b.id; });
    return apps;
}

static void send_to_app(int id, systems::base::Context::AppEventType type)
{
    systems::base::Context::AppEventData event = {.id = id, .type = type, .data = nullptr};
    // One that moves a faucet, say, must finish first
    if (!app_host::busy() && s_phone->getManager().getRunningAppById(id)) {
        s_phone->sendAppEvent(&event);
    }
}

static size_t s_signal_sensor, s_network_sensor;

/* Seldom, as Home Assistant keeps every change for days. Called every second. */
static void tell_home_assistant(const wifi_service_info_t &wifi)
{
    static constexpr int PERIOD_S = 60;
    static int countdown = 0;
    if (wifi.state != WIFI_SERVICE_CONNECTED) {
        countdown = 0;
    } else if (--countdown <= 0) {
        countdown = PERIOD_S;
        wifi_service_details_t details;
        wifi_service_get_details(&details);
        ha_link::publish(s_signal_sensor, details.rssi_average ? std::to_string(details.rssi_average) : "");
        ha_link::publish(s_network_sensor, details.ssid);
    }
}

/*
 * ESP-IDF 6.1 picks a cache setting with which the ESP32-P4 can fail to reach its memory while the other core waits in a
 * short loop: "Store access fault" at good addresses, mostly at the first start after an update, which undoes the update.
 * This sets the L1 data cache back to what the chip starts with, before the second core matters. Written for ESP-IDF 6.1.1,
 * and not needed any more once that has its own fix: https://github.com/espressif/esp-idf/issues/19369
 */
__attribute__((constructor(101))) static void avoid_cache_livelock()
{
    cache_ll_preload_set_strategy(1, CACHE_TYPE_DATA, CACHE_LL_ID_ALL, CACHE_LL_PRELOAD_UNTIL_FETCH_DONE);
}

extern "C" void app_main(void)
{
    host_link::keep_log();
    esp_log_level_set("rpc_rsp", ESP_LOG_ERROR);
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    /* Board Manager mounts SPIFFS and brings up the display, touch and codec */
    ESP_ERROR_CHECK(board_app_init());
    splash::show();

    ESP_ERROR_CHECK(board_audio_init());

    /* The vibration motor is optional feedback; the apps work without it */
    if (haptic_service_init() != ESP_OK) {
        ESP_LOGW(ESP_UTILS_LOG_TAG, "Vibration motor unavailable");
    }
    /* The clock is right before Wi-Fi connects when the RTC kept counting through a reset */
    if (time_service_init() != ESP_OK) {
        ESP_LOGW(ESP_UTILS_LOG_TAG, "RTC unavailable");
    }
    if (power_service_init() != ESP_OK) {
        ESP_LOGW(ESP_UTILS_LOG_TAG, "Battery state unavailable");
    }

    /* Apps share the codec through the audio service; it restores the saved volume */
    ESP_ERROR_CHECK(audio_service_init());

    /* Before the Home Assistant link starts, so that it offers the microphone and speaker */
    if ((err = voice::init()) != ESP_OK) {
        ESP_LOGE(ESP_UTILS_LOG_TAG, "Voice init failed: %s", esp_err_to_name(err));
    }

    /* Bluetooth and Wi-Fi run on the ESP32 co-processor, which must be up first */
    bool network = false;
    esp_extconn_config_t extconn_cfg = ESP_EXTCONN_CONFIG_DEFAULT();
    err = esp_extconn_init(&extconn_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(ESP_UTILS_LOG_TAG, "Wireless co-processor init failed: %s", esp_err_to_name(err));
    } else {
        if ((err = bt_service_init()) != ESP_OK) {
            ESP_LOGE(ESP_UTILS_LOG_TAG, "Bluetooth init failed: %s", esp_err_to_name(err));
        }
        /* Joins the saved network again when Wi-Fi was left on */
        if ((err = wifi_service_init()) != ESP_OK) {
            ESP_LOGE(ESP_UTILS_LOG_TAG, "Wi-Fi init failed: %s", esp_err_to_name(err));
        } else {
            network = true;
            s_signal_sensor = ha_link::add_sensor({
                .id = "wifi_signal", .name = "Wi-Fi signal", .number = true, .unit = "dBm",
                .device_class = "signal_strength", .step = 5,
            });
            s_network_sensor = ha_link::add_sensor({
                .id = "wifi_network", .name = "Wi-Fi network", .icon = "mdi:wifi",
            });
            if ((err = ha_link::start("BonobOS", BOARD_MODEL)) != ESP_OK) {
                ESP_LOGE(ESP_UTILS_LOG_TAG, "Home Assistant link failed: %s", esp_err_to_name(err));
            }
            voice::find_neighbors();
        }
    }

    /* The co-processor link enables the SDMMC IO supply, so mount the card after it */
    ESP_ERROR_CHECK(storage_service_init());
    card_files::start();
    if (flash_files::init() == ESP_OK) {
        releases::recover();
        os_config::load();
        /* Its settings are in os_config. Without them it stays off. */
        if (network && (err = xlinx_link::start()) != ESP_OK && err != ESP_ERR_NOT_FOUND) {
            ESP_LOGE(ESP_UTILS_LOG_TAG, "xlinx link failed: %s", esp_err_to_name(err));
        }
    }

    /* On unless someone turned it off, also when the settings can't be read */
    ha_link::enable(os_config::get(esp_brookesia::apps::Settings::homeAssistantKey()).value_or("on") != "off");

    ESP_UTILS_LOGI("Starting BonobOS");

    esp_lv_adapter_config_t lv_adapter_cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG();

    // Keep LVGL on core 1 with a larger stack; high-resolution UI and app switching can
    // otherwise starve the GUI task or overflow the default stack. The stack stays in internal
    // RAM: apps save settings to NVS from LVGL callbacks, and a flash write asserts when the
    // writing task's stack is in PSRAM.
    lv_adapter_cfg.task_stack_size = 16 * 1024;
    lv_adapter_cfg.task_priority = 10;
    lv_adapter_cfg.task_core_id = 1;
    lv_adapter_cfg.stack_in_psram = false;

    /* Configure display */
    lv_display_t *disp = board_display_start(&lv_adapter_cfg, splash::hand_over);
    ESP_UTILS_CHECK_NULL_EXIT(disp, "Start display failed");

    app_fonts::start();

    /* Dial steps are delivered under the LVGL lock, so start them once LVGL runs */
    ESP_ERROR_CHECK(dial_service_init());
    two_fingers::start();

    /* Configure GUI lock */
    LvLock::registerCallbacks([](int timeout_ms) {
        bool locked = board_display_lock(timeout_ms);
        ESP_UTILS_CHECK_FALSE_RETURN(locked, false, "Lock failed (timeout_ms: %d)", timeout_ms);

        return true;
    }, []() {
        board_display_unlock();
        return true;
    });

    /* Create a phone object */
    Phone *phone = new (std::nothrow) Phone();
    ESP_UTILS_CHECK_NULL_EXIT(phone, "Create phone failed");

    {
        // When operating on non-GUI tasks, should acquire a lock before operating on LVGL
        LvLockGuard gui_guard;

        /* Begin the phone */
        // The home screen uses the font picked in Settings too
        auto stylesheet = std::make_unique<Stylesheet>(ESP_BROOKESIA_PHONE_466_466_DARK_STYLESHEET());
        auto &text = stylesheet->core.display.text;
        for (int i = 0; i < text.default_fonts_num; i++) {
            const int size = text.default_fonts[i].size_px;
            text.default_fonts[i] = StyleFont::CUSTOM_SIZE(size, app_fonts::get(std::min(size, 44)));
        }
        ESP_UTILS_CHECK_FALSE_EXIT(
            phone->addStylesheet(*stylesheet),
            "Add 466x466 stylesheet failed"
        );
        ESP_UTILS_CHECK_FALSE_EXIT(phone->begin(), "Begin failed");
        // assert(phone->getDisplay().showContainerBorder() && "Show container border failed");

        /* Init and install apps from registry */
        std::vector<systems::base::Manager::RegistryAppInfo> inited_apps;
        ESP_UTILS_CHECK_FALSE_EXIT(phone->initAppFromRegistry(inited_apps), "Init app registry failed");
        ESP_UTILS_CHECK_FALSE_EXIT(phone->installAppFromRegistry(inited_apps), "Install app registry failed");

        app_host::start(*phone);
        github::start();
        auto *market = new esp_brookesia::apps::Market();
        ESP_UTILS_CHECK_FALSE_EXIT(phone->installApp(market) >= 0, "Start Market failed");
        market->start();
        esp_brookesia::apps::Settings::setBusyCheck(app_host::busy);
        auto settings_app = esp_brookesia::apps::Settings::requestInstance();
        ESP_UTILS_CHECK_FALSE_EXIT(phone->installApp(settings_app), "Start Settings failed");

        home_screen::start(*phone);
        ESP_ERROR_CHECK(dial_service_attach(launcher_dial_cb, phone));
        control_panel::start(app_host::busy);
        s_phone = phone;
        control_panel::set_open_apps({
            list_open_apps,
            [](int id) { send_to_app(id, systems::base::Context::AppEventType::START); },
            [](int id) { send_to_app(id, systems::base::Context::AppEventType::STOP); },
        });
        phone->getManager().setGestureBlocker(control_panel::is_shown);
        voice::create_ui();
        voice::set_busy_check(app_host::busy);
        wake_word::start();
        wallpaper::start(phone->getDisplay().getMainScreenObject());

        splash::finish();

        /* Create a timer to update the clock */
        lv_timer_create([](lv_timer_t *t) {
            static constexpr int BATTERY_PERIOD_S = 10;
            static int battery_countdown = 0;
            time_t now;
            struct tm timeinfo;
            Phone *phone = (Phone *)t->user_data;

            ESP_UTILS_CHECK_NULL_EXIT(phone, "Invalid phone");
            StatusBar *status_bar = phone->getDisplay().getStatusBar();

            if (time_service_is_valid()) {
                time(&now);
                localtime_r(&now, &timeinfo);
                ESP_UTILS_CHECK_FALSE_EXIT(status_bar->setClock(timeinfo.tm_hour, timeinfo.tm_min),
                                           "Refresh status bar failed");
            } else {
                status_bar->clearClock();
            }

            // Without a battery the board runs from USB and shows no battery icon
            if (--battery_countdown <= 0) {
                battery_countdown = BATTERY_PERIOD_S;
                power_battery_t battery;
                if (power_service_get_battery(&battery) == ESP_OK && battery.present) {
                    status_bar->setBatteryPercent(battery.charging, battery.percent);
                } else {
                    status_bar->hideBatteryIcon();
                }
            }

            wifi_service_info_t wifi;
            wifi_service_get_info(&wifi);
            updater::confirm_running(wifi.state == WIFI_SERVICE_CONNECTED || host_link::tethered());
            tell_home_assistant(wifi);
        }, 1000, phone);
    }

    /* Last, as it can cover the screen at any time, unless an app objects */
    host_link::start(app_host::busy, releases::forget_replaced);
    releases::start(app_host::busy);

    wifi_service_set_roaming([] {
        return voice::status().state == voice::State::Idle && !host_link::network_in_use() && !app_host::busy();
    });

    if constexpr (EXAMPLE_SHOW_MEM_INFO) {
        esp_utils::thread_config_guard thread_config({
            .name = "mem_info",
            .stack_size = 4096,
        });
        boost::thread([ = ]() {
            char buffer[128];    /* Make sure buffer is enough for `sprintf` */
            size_t internal_free = 0;
            size_t internal_total = 0;
            size_t external_free = 0;
            size_t external_total = 0;

            while (1) {
                internal_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
                internal_total = heap_caps_get_total_size(MALLOC_CAP_INTERNAL);
                external_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
                external_total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
                snprintf(
                    buffer,
                    sizeof(buffer),
                    "\t           Biggest /     Free /    Total\n"
                    "\t  SRAM : [%8zu / %8zu / %8zu]\n"
                    "\t PSRAM : [%8zu / %8zu / %8zu]",
                    heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), internal_free, internal_total,
                    heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM), external_free, external_total
                );
                ESP_UTILS_LOGI("\n%s", buffer);

                boost::this_thread::sleep_for(boost::chrono::seconds(60));
            }
        }).detach();
    }

    ESP_UTILS_LOGI("Of the main task's stack, %u bytes were never used", (unsigned)uxTaskGetStackHighWaterMark(nullptr));
}
