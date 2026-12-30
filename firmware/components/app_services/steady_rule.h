/*
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

/* What to believe of a counter that a motor disturbs. Knows nothing of the chip, so its test runs on a computer. */

/* SYSTIMER counts the 40 MHz XTAL through its fixed 2.5 divider */
#define STEADY_COUNTS_PER_US    16
/* The CPU's cycles and the counter aren't read in the same moment. Further apart than this is no delay */
#define STEADY_MARGIN           (1000 * STEADY_COUNTS_PER_US)

typedef enum {
    STEADY_FINE,
    STEADY_BACK,        // Less than it was before
    STEADY_AHEAD,       // More than the time that went by allows
} steady_verdict_t;

/* How far the counter should have moved, by the CPU's cycles. They come from the CPU's PLL, which the motor leaves
 * alone. Both readings have to be of the same core, and less than 11 s apart at 360 MHz */
static inline __attribute__((always_inline)) uint32_t steady_elapsed(uint32_t cycles_before, uint32_t cycles_now,
                                                                     uint32_t cycles_per_us)
{
    return (cycles_now - cycles_before) / cycles_per_us * STEADY_COUNTS_PER_US;
}

static inline __attribute__((always_inline)) steady_verdict_t steady_judge(uint64_t last, uint64_t value, uint32_t elapsed)
{
    if (value < last) {
        return STEADY_BACK;
    }
    return value - last > (uint64_t)elapsed + STEADY_MARGIN ? STEADY_AHEAD : STEADY_FINE;
}

/* The value to go by: the counter's own, or where it should be if it can't be right. Never less than the last one, and one
 * wrong reading doesn't outlive itself */
static inline __attribute__((always_inline)) uint64_t steady_believe(uint64_t last, uint64_t value, uint32_t elapsed)
{
    return steady_judge(last, value, elapsed) == STEADY_FINE ? value : last + elapsed;
}

/* The same for one who asks at any moment and not in turn, so a reading may be a little less than expected, too */
static inline __attribute__((always_inline)) bool steady_is_near(uint64_t expected, uint64_t value)
{
    const uint64_t apart = value > expected ? value - expected : expected - value;
    return apart <= STEADY_MARGIN;
}
