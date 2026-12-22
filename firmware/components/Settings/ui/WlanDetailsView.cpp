/*
 * SPDX-FileCopyrightText: 2026 Waveshare
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "app_fonts.hpp"
#include "round_ui.hpp"
#include "wifi_service.h"
#include "WlanDetailsView.hpp"

namespace esp_brookesia::apps {

static constexpr uint32_t REFRESH_MS = 2000;
static constexpr const char *UNKNOWN = "-";
static constexpr const char *HEADINGS[] = {
    "Signal", "Network", "Access point", "Channel", "Security", "IP address", "DHCP", "Subnet mask", "Gateway", "DNS",
    "Host name", "MAC address", "Connected",
};

// The same limits as for changing to another access point, in wifi_service.c
static const char *rate(int rssi)
{
    return rssi > -55 ? "very good" : rssi > -67 ? "good" : rssi > -75 ? "weak" : "poor";
}

static constexpr size_t LINE = 96;

static void print_mac(char (&text)[LINE], const uint8_t *mac)
{
    snprintf(text, sizeof(text), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

static void print_time(char *text, size_t size, uint32_t seconds)
{
    const unsigned minutes = seconds / 60, hours = minutes / 60, days = hours / 24;
    if (days > 1) {
        snprintf(text, size, "%u d %u h", days, hours % 24);
    } else if (hours && minutes % 60) {
        snprintf(text, size, "%u h %u min", hours, minutes % 60);
    } else if (hours) {
        snprintf(text, size, "%u h", hours);
    } else {
        snprintf(text, size, "%u min", minutes);
    }
}

WlanDetailsView::WlanDetailsView(lv_obj_t *parent, lv_event_cb_t back_cb, void *user_data)
{
    static_assert(sizeof(HEADINGS) / sizeof(HEADINGS[0]) == FACTS);
    _root = round_ui::create_plain(parent);
    lv_obj_set_size(_root, round_ui::SCREEN, round_ui::SCREEN);
    lv_obj_set_style_bg_opa(_root, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(_root, lv_color_black(), LV_PART_MAIN);
    lv_obj_add_flag(_root, LV_OBJ_FLAG_CLICKABLE);      // Covers the page under it
    _column = round_ui::create_column(_root);
    lv_obj_set_style_pad_row(_column, 2, LV_PART_MAIN);
    for (int i = 0; i < FACTS; i++) {
        _facts[i] = round_ui::create_fact(_column, HEADINGS[i], UNKNOWN);
    }
    // Network names may be Chinese
    lv_obj_set_style_text_font(_facts[NETWORK], app_fonts::text(), LV_PART_MAIN);
    round_ui::create_title(_root, "Diagnostics", back_cb, user_data);
    wifi_service_watch_signal(true);
    refresh();
    _timer = lv_timer_create([](lv_timer_t *timer) {
        static_cast<WlanDetailsView *>(lv_timer_get_user_data(timer))->refresh();
    }, REFRESH_MS, this);
}

WlanDetailsView::~WlanDetailsView()
{
    wifi_service_watch_signal(false);
    lv_timer_delete(_timer);
    lv_obj_delete(_root);
}

void WlanDetailsView::dial(int steps)
{
    round_ui::scroll_column(_column, steps);
}

void WlanDetailsView::set(Fact fact, const char *text)
{
    text = text[0] ? text : UNKNOWN;
    if (strcmp(lv_label_get_text(_facts[fact]), text) != 0) {
        lv_label_set_text(_facts[fact], text);
    }
}

void WlanDetailsView::refresh()
{
    wifi_service_details_t info;
    wifi_service_get_details(&info);
    char text[LINE], time[32];

    set(HOST, info.host);
    print_mac(text, info.mac);
    set(MAC, text);
    set(NETWORK, info.ssid);
    set(SECURITY, info.security);
    set(IP, info.ip);
    set(NETMASK, info.netmask);
    set(GATEWAY, info.gateway);
    if (!info.connected) {
        set(SIGNAL, "Not connected");
        for (const Fact fact : {ACCESS_POINT, CHANNEL, DHCP, DNS, CONNECTED}) {
            set(fact, "");
        }
        return;
    }
    snprintf(text, sizeof(text), "%d dBm, %s", info.rssi, rate(info.rssi));
    set(SIGNAL, info.rssi ? text : "");
    print_mac(text, info.bssid);
    set(ACCESS_POINT, text);
    snprintf(text, sizeof(text), "%u at %s GHz%s%s", info.channel, info.channel <= 14 ? "2.4" : "5",
             info.standard[0] ? ", " : "", info.standard);
    set(CHANNEL, text);
    if (info.dhcp_server[0]) {
        print_time(time, sizeof(time), info.lease_s);
        snprintf(text, sizeof(text), "From %s for %s", info.dhcp_server, time);
        set(DHCP, text);
    } else {
        set(DHCP, "Off");
    }
    snprintf(text, sizeof(text), "%s%s%s", info.dns[0], info.dns[0][0] && info.dns[1][0] ? "\n" : "", info.dns[1]);
    set(DNS, text);
    print_time(time, sizeof(time), info.connected_s);
    snprintf(text, sizeof(text), "For %s", time);
    if (info.joins > 1) {
        // More than now and then means that the signal is too weak or the access point has a problem
        snprintf(text, sizeof(text), "For %s, %u times since the start", time, static_cast<unsigned>(info.joins));
    }
    set(CONNECTED, text);
}

} // namespace esp_brookesia::apps
