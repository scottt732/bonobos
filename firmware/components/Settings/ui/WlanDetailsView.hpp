/*
 * SPDX-FileCopyrightText: 2026 Waveshare
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include "lvgl.h"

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
        SIGNAL, NETWORK, ACCESS_POINT, CHANNEL, SECURITY, IP, DHCP, NETMASK, GATEWAY, DNS, HOST, MAC, CONNECTED, FACTS
    };

    lv_obj_t *_root = nullptr;
    lv_obj_t *_column = nullptr;
    lv_obj_t *_facts[FACTS] = {};
    lv_timer_t *_timer = nullptr;

    void refresh();
    void set(Fact fact, const char *text);
};

} // namespace esp_brookesia::apps
