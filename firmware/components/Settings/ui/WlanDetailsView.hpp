/*
 * SPDX-FileCopyrightText: 2026 Waveshare
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include "lvgl.h"
#include "wifi_service.h"

namespace esp_brookesia::apps {

/**
 * @brief What there is to know about the Wi-Fi connection, over the WLAN page
 */
class WlanDetailsView {
public:
    WlanDetailsView(lv_obj_t *parent, lv_event_cb_t back_cb, void *user_data);
    ~WlanDetailsView();

    void dial(int steps);

private:
    enum Fact {
        SIGNAL, ROAMING, CHANGED, NETWORK, ACCESS_POINT, CHANNEL, SECURITY, IP, DHCP, NETMASK, GATEWAY, DNS, HOST, MAC, CONNECTED, FACTS
    };

    lv_obj_t *_root = nullptr;
    lv_obj_t *_column = nullptr;
    lv_obj_t *_facts[FACTS] = {};
    lv_obj_t *_points_heading = nullptr;
    struct Point {
        lv_obj_t *row, *dot, *name, *signal;
    } _points[WIFI_SERVICE_POINTS_MAX] = {};        // In range, the strongest first
    lv_timer_t *_timer = nullptr;
    bool _watching = false;

    void create_points();
    void refresh();
    void refresh_points();
    void refresh_roaming(const wifi_service_details_t &info);
    void watch(bool on);
    void set(Fact fact, const char *text);
};

} // namespace esp_brookesia::apps
