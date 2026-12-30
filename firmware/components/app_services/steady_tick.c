/*
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdbool.h>
#include "esp_attr.h"
#include "esp_cpu.h"
#include "esp_private/systimer.h"
#include "hal/systimer_hal.h"
#include "hal/systimer_ll.h"
#include "soc/soc_caps.h"
#include "steady_tick.h"

/* Far more than an answer takes, which is a few cycles of the crystal */
#define TRIES_BEFORE_ASKING_AGAIN   1000

static DRAM_ATTR uint64_t s_last[SOC_CPU_CORES_NUM];
static DRAM_ATTR volatile uint32_t s_held[SOC_CPU_CORES_NUM];
static DRAM_ATTR volatile uint32_t s_asked_again;

uint64_t IRAM_ATTR steady_counter_read(uint32_t counter)
{
    systimer_ll_counter_snapshot(&SYSTIMER, counter);
    for (int tries = 0; !systimer_ll_is_counter_value_valid(&SYSTIMER, counter); tries++) {
        if (tries == TRIES_BEFORE_ASKING_AGAIN) {
            tries = 0;
            s_asked_again++;
            systimer_ll_counter_snapshot(&SYSTIMER, counter);
        }
    }
    // LO, HI, then LO again: another reader may take a new snapshot in between
    uint32_t lo;
    uint32_t hi;
    uint32_t lo_start = systimer_ll_get_counter_value_low(&SYSTIMER, counter);
    do {
        lo = lo_start;
        hi = systimer_ll_get_counter_value_high(&SYSTIMER, counter);
        lo_start = systimer_ll_get_counter_value_low(&SYSTIMER, counter);
    } while (lo_start != lo);
    return ((uint64_t)hi << 32) | lo;
}

/* The spinning motor disturbs the system timer, see haptic_service.c. Two things that ESP-IDF does
 * with it then never end, so the linker puts this in the place of the chip's own function (--wrap in
 * CMakeLists.txt). FreeRTOS' tick and esp_timer read the time through it.
 *
 * - The timer sometimes doesn't answer. The chip's function asks once and waits, and esp_timer calls
 *   it with the interrupts off, so the motor isn't stopped either. This asks again.
 * - The counter jumps back, for up to 500 us. FreeRTOS takes the ticks since the last one as an unsigned
 *   number: 1 less than before becomes 4 billion ticks to catch up with. That core never leaves the
 *   interrupt, and as each of these ticks feeds the interrupt watchdog, nothing restarts the chip. So
 *   a core's tick never sees it go back. */
uint64_t __wrap_systimer_hal_get_counter_value(systimer_hal_context_t *hal, uint32_t counter);

uint64_t IRAM_ATTR __wrap_systimer_hal_get_counter_value(systimer_hal_context_t *hal, uint32_t counter)
{
    (void)hal;
    const uint64_t value = steady_counter_read(counter);
    if (counter != SYSTIMER_COUNTER_OS_TICK) {
        return value;
    }
    // Only the tick's interrupt reads this one, so nothing on this core comes in between
    const int core = esp_cpu_get_core_id();
    if (value < s_last[core]) {
        s_held[core]++;
        return s_last[core];
    }
    s_last[core] = value;
    return value;
}

steady_tick_counts_t steady_tick_counts(void)
{
    uint32_t held = 0;
    for (int core = 0; core < SOC_CPU_CORES_NUM; core++) {
        held += s_held[core];
    }
    return (steady_tick_counts_t) {
        .held = held,
        .asked_again = s_asked_again,
    };
}
