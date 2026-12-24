/*
 * SPDX-FileCopyrightText: 2026 Waveshare
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  Called with the dial movement since the last call
 *
 *         `steps` is positive for clockwise and negative for counter-clockwise
 *         detents. It runs in the dial task with the LVGL lock held, so it may
 *         update widgets directly but must not block.
 */
typedef void (*dial_step_cb_t)(int steps, void *user_ctx);

/**
 * @brief  Start counting dial detents from the Board Manager dial GPIOs
 */
esp_err_t dial_service_init(void);

/**
 * @brief  Send dial steps to this callback until it is detached
 *
 *         Only the most recently attached callback receives steps, so a page that
 *         opens on top of another takes the dial over and hands it back on detach.
 */
esp_err_t dial_service_attach(dial_step_cb_t cb, void *user_ctx);

/**
 * @brief  Stop sending dial steps to a callback attached earlier
 */
void dial_service_detach(dial_step_cb_t cb, void *user_ctx);

/**
 * @brief  Milliseconds since the dial moved last, whoever got the steps; UINT32_MAX before it ever did
 */
uint32_t dial_service_rested_ms(void);

#ifdef __cplusplus
}
#endif
