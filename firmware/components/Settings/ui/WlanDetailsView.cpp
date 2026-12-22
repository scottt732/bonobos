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
// Looking for access points slows the network down. This is enough for a walk through the house.
static constexpr uint32_t WATCHED_MS = 5 * 60 * 1000;
static constexpr const char *UNKNOWN = "-";
static constexpr const char *HEADINGS[] = {
    "Signal", "Changing access point", "Last change", "Network", "Access point", "Channel", "Security", "IP address", "DHCP", "Subnet mask", "Gateway", "DNS",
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
        if (i == SIGNAL) {
            create_points();
        }
    }
    // Network names may be Chinese
    lv_obj_set_style_text_font(_facts[NETWORK], app_fonts::text(), LV_PART_MAIN);
    round_ui::create_title(_root, "Diagnostics", back_cb, user_data);
    refresh();
    _timer = lv_timer_create([](lv_timer_t *timer) {
        static_cast<WlanDetailsView *>(lv_timer_get_user_data(timer))->refresh();
    }, REFRESH_MS, this);
}

WlanDetailsView::~WlanDetailsView()
{
    watch(false);
    lv_timer_delete(_timer);
    lv_obj_delete(_root);
}

// "• 4E:79  channel 1    -61 dBm", with the dot at the one in use
void WlanDetailsView::create_points()
{
    static constexpr int DOT = 10;
    _points_heading = round_ui::create_label(_column, app_fonts::get(16), round_ui::COLOR_HINT);
    lv_label_set_text(_points_heading, "Access points in range");
    lv_obj_set_style_margin_top(_points_heading, 6, LV_PART_MAIN);
    for (Point &point : _points) {
        point.row = round_ui::create_plain(_column);
        lv_obj_set_size(point.row, round_ui::CARD_WIDTH - 20, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(point.row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(point.row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(point.row, 10, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(point.row, 3, LV_PART_MAIN);
        point.dot = round_ui::create_plain(point.row);
        lv_obj_set_size(point.dot, DOT, DOT);
        lv_obj_set_style_radius(point.dot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_color(point.dot, lv_color_hex(round_ui::COLOR_ACCENT), LV_PART_MAIN);
        point.name = round_ui::create_label(point.row, app_fonts::get(20), round_ui::COLOR_TEXT);
        lv_obj_set_flex_grow(point.name, 1);
        point.signal = round_ui::create_label(point.row, app_fonts::get(20), round_ui::COLOR_TEXT);
    }
}

void WlanDetailsView::watch(bool on)
{
    if (on != _watching) {
        _watching = on;
        wifi_service_watch_signal(on);
        lv_label_set_text(_points_heading, on ? "Access points in range" : "Access points. Touch to look again");
    }
}

void WlanDetailsView::refresh_roaming(const wifi_service_details_t &info)
{
    char text[LINE] = "";
    switch (info.connected ? info.roam : WIFI_SERVICE_ROAM_LOOKING) {
    case WIFI_SERVICE_ROAM_GOOD:
        snprintf(text, sizeof(text), "Not needed, the signal is good enough");
        break;
    case WIFI_SERVICE_ROAM_LOOKING:
        snprintf(text, sizeof(text), info.connected ? "Looking for a better one" : "");
        break;
    case WIFI_SERVICE_ROAM_ALONE:
        snprintf(text, sizeof(text), "No other one in range");
        break;
    case WIFI_SERVICE_ROAM_NO_GAIN:
        if (info.roam_gain > 0) {
            snprintf(text, sizeof(text), "The best other one is %d dB better. It takes %d.", info.roam_gain, info.roam_needed);
        } else {
            snprintf(text, sizeof(text), "No better one in range");
        }
        break;
    case WIFI_SERVICE_ROAM_SOON:
        snprintf(text, sizeof(text), "Found a better one. Changes once nothing needs the network.");
        break;
    }
    set(ROAMING, text);
}

void WlanDetailsView::refresh_points()
{
    wifi_service_point_t points[WIFI_SERVICE_POINTS_MAX];
    const int count = wifi_service_get_points(points, WIFI_SERVICE_POINTS_MAX);
    lv_obj_set_flag(_points_heading, LV_OBJ_FLAG_HIDDEN, count == 0);
    for (int i = 0; i < WIFI_SERVICE_POINTS_MAX; i++) {
        const Point &shown = _points[i];
        lv_obj_set_flag(shown.row, LV_OBJ_FLAG_HIDDEN, i >= count);
        if (i >= count) {
            continue;
        }
        const wifi_service_point_t &point = points[i];
        lv_label_set_text_fmt(shown.name, "%02X:%02X  channel %u", point.bssid[4], point.bssid[5], point.channel);
        lv_label_set_text_fmt(shown.signal, "%d dBm", point.rssi);
        lv_obj_set_style_bg_opa(shown.dot, point.in_use ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_MAIN);
        const lv_color_t color = lv_color_hex(point.in_use ? round_ui::COLOR_TEXT : round_ui::COLOR_HINT);
        lv_obj_set_style_text_color(shown.name, color, LV_PART_MAIN);
        lv_obj_set_style_text_color(shown.signal, color, LV_PART_MAIN);
    }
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

    watch(lv_obj_get_screen(_root) == lv_screen_active() && lv_display_get_inactive_time(nullptr) < WATCHED_MS);
    refresh_points();
    refresh_roaming(info);
    if (info.changed) {
        print_time(time, sizeof(time), info.changed_s);
        snprintf(text, sizeof(text), "From %02X:%02X, %s%s", info.changed_from[4], info.changed_from[5],
                 info.changed_s < 60 ? "just now" : time, info.changed_s < 60 ? "" : " ago");
    }
    set(CHANGED, info.changed ? text : "None since the start");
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
