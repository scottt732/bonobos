/*
 * SPDX-FileCopyrightText: 2026 Waveshare
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define WIFI_SERVICE_SSID_MAX       33      /*!< 32 bytes and the terminator */
#define WIFI_SERVICE_PASSWORD_MAX   64
#define WIFI_SERVICE_SCAN_MAX       16
#define WIFI_SERVICE_POINTS_MAX     8

typedef enum {
    WIFI_SERVICE_OFF,           /*!< Switched off */
    WIFI_SERVICE_IDLE,          /*!< On, but no network saved or the last attempt gave up */
    WIFI_SERVICE_CONNECTING,
    WIFI_SERVICE_CONNECTED,     /*!< Has an IP address */
} wifi_service_state_t;

typedef enum {
    WIFI_SERVICE_FAIL_NONE,
    WIFI_SERVICE_FAIL_PASSWORD, /*!< The network turned the password down */
    WIFI_SERVICE_FAIL_NOT_FOUND,/*!< The network is not in range */
    WIFI_SERVICE_FAIL_OTHER,
} wifi_service_fail_t;

typedef struct {
    wifi_service_state_t state;
    wifi_service_fail_t fail;   /*!< Why the last attempt failed, while IDLE */
    char ssid[WIFI_SERVICE_SSID_MAX];   /*!< Network in use, or the saved one; empty when none is saved */
    int8_t rssi;                /*!< Signal while connected, in dBm */
    char ip[16];                /*!< While connected */
} wifi_service_info_t;

typedef struct {
    char ssid[WIFI_SERVICE_SSID_MAX];
    int8_t rssi;
    bool secure;                /*!< Needs a password */
} wifi_service_ap_t;

/** An access point of the network in use */
typedef struct {
    uint8_t bssid[6];
    uint8_t channel;
    int8_t rssi;                /*!< dBm */
    bool in_use;
} wifi_service_point_t;

/** Whether it changes to another access point of the network, and why not */
typedef enum {
    WIFI_SERVICE_ROAM_GOOD,     /*!< Not needed */
    WIFI_SERVICE_ROAM_LOOKING,  /*!< Needed, but nothing is known yet */
    WIFI_SERVICE_ROAM_ALONE,    /*!< No other one is in range */
    WIFI_SERVICE_ROAM_NO_GAIN,  /*!< The best other one is not enough better */
    WIFI_SERVICE_ROAM_SOON,     /*!< Found one */
} wifi_service_roam_t;

/** For finding out why the network is slow or gone. What is not known is empty or 0. */
typedef struct {
    char host[WIFI_SERVICE_SSID_MAX];   /*!< Name that the router gets, and with .local the one on the network */
    uint8_t mac[6];
    bool connected;             /*!< What follows is only set then */
    char ssid[WIFI_SERVICE_SSID_MAX];
    uint8_t bssid[6];           /*!< The access point */
    uint8_t channel;
    int8_t rssi;                /*!< dBm, from the last 10 seconds, or 2 while watched. 0 for not measured. */
    int8_t rssi_average;        /*!< Over the last minute or so */
    const char *standard;       /*!< Such as "Wi-Fi 4" */
    const char *security;
    char ip[16];
    char netmask[16];
    char gateway[16];
    char dns[2][16];
    char dhcp_server[16];       /*!< Empty with a fixed address */
    uint32_t lease_s;           /*!< How long that server lends the address */
    uint32_t connected_s;
    uint32_t joins;             /*!< Times it connected since the start */
    bool changed;               /*!< To another access point of this network, since the start */
    uint8_t changed_from[6];
    uint32_t changed_s;         /*!< How long ago */
    wifi_service_roam_t roam;
    int roam_gain;              /*!< How much better the best other one was, in dB */
    int roam_needed;            /*!< and how much it takes */
} wifi_service_details_t;

/**
 * @brief  Bring up the Wi-Fi driver and switch it on again if it was on before
 *
 *         The co-processor link must be up. With Wi-Fi on, the saved network is joined and
 *         joined again whenever the connection drops; the clock is set from the network once
 *         there is an IP address.
 */
esp_err_t wifi_service_init(void);

/**
 * @brief  Switch Wi-Fi on or off; kept across reboots
 */
esp_err_t wifi_service_set_enabled(bool enabled);

void wifi_service_get_info(wifi_service_info_t *info);

void wifi_service_get_details(wifi_service_details_t *details);

/**
 * @brief  Access points of the network in use that were heard within the last half minute, strongest first
 *
 *         Only complete while watched: otherwise nothing looks for them as long as the signal is good.
 *
 * @return Number of access points copied
 */
int wifi_service_get_points(wifi_service_point_t *points, int max);

/**
 * @brief  Measure the signal and look for other access points more often, for as long as someone watches
 *
 *         Changing to a better one then doesn't wait for minutes either.
 */
void wifi_service_watch_signal(bool on);

/**
 * @brief  Change to a clearly stronger access point of the same network, when the signal is weak
 *
 * @param  allowed  Whether the connection may be gone for a few seconds now. Called from other tasks.
 */
void wifi_service_set_roaming(bool (*allowed)(void));

/**
 * @brief  Look for networks in the background; wifi_service_get_scan() has them when done
 */
esp_err_t wifi_service_scan(void);

bool wifi_service_is_scanning(void);

/**
 * @brief  Networks from the last scan, strongest first, one entry per name
 *
 * @param  generation  Set to a number that changes with every finished scan
 * @return Number of networks copied
 */
int wifi_service_get_scan(wifi_service_ap_t *aps, int max, uint32_t *generation);

/**
 * @brief  Join a network and save it for later; password may be NULL for open networks
 */
esp_err_t wifi_service_connect(const char *ssid, const char *password);

/**
 * @brief  Leave the saved network and forget it
 */
esp_err_t wifi_service_forget(void);

#ifdef __cplusplus
}
#endif
