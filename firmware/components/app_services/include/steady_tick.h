/*
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Since the start: each of these would have stopped a core for good */
typedef struct {
    uint32_t held;          // A tick saw the system timer go back, and was kept from it
    uint32_t asked_again;   // The system timer didn't answer the first time
} steady_tick_counts_t;

steady_tick_counts_t steady_tick_counts(void);

/* The system timer's counter, also while the motor disturbs it. From any core and any interrupt */
uint64_t steady_counter_read(uint32_t counter);

#ifdef __cplusplus
}
#endif
