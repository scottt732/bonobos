/*
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdbool.h>
#include "esp_attr.h"
#include "esp_cpu.h"
#include "esp_private/systimer.h"
#include "esp_rom_sys.h"
#include "hal/systimer_hal.h"
#include "hal/systimer_ll.h"
#include "soc/soc_caps.h"
#include "steady_rule.h"
#include "steady_tick.h"

/* Far more than an answer takes, which is a few cycles of the crystal */
#define TRIES_BEFORE_ASKING_AGAIN   1000

static DRAM_ATTR uint64_t s_last[SOC_CPU_CORES_NUM];
static DRAM_ATTR uint32_t s_last_cycles[SOC_CPU_CORES_NUM];
static DRAM_ATTR volatile uint32_t s_back[SOC_CPU_CORES_NUM];
static DRAM_ATTR volatile uint32_t s_ahead[SOC_CPU_CORES_NUM];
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
 *   it with the interrupts off, so the motor isn't stopped either. This asks again. If it never answers,
 *   the interrupt watchdog restarts the chip, and its report names steady_counter_read.
 * - The counter jumps back, for up to 500 us. FreeRTOS takes the ticks since the last one as an unsigned
 *   number: 1 less than before becomes 4 billion ticks to catch up with. That core never leaves the
 *   interrupt, and as each of these ticks feeds the interrupt watchdog, nothing restarts the chip. So
 *   a core's tick never sees it go back. Nor may it take a counter's word for a time that can't have come
 *   yet: every right one after it would look like a step back. The CPU's cycles say what is possible. */
uint64_t __wrap_systimer_hal_get_counter_value(systimer_hal_context_t *hal, uint32_t counter);

uint64_t IRAM_ATTR __wrap_systimer_hal_get_counter_value(systimer_hal_context_t *hal, uint32_t counter)
{
    (void)hal;
    const uint64_t value = steady_counter_read(counter);
    if (counter != SYSTIMER_COUNTER_OS_TICK) {
        return value;
    }
    // Only the tick's interrupt reads this one (looked for in ESP-IDF 6.1.1; without power management nothing makes up for
    // ticks after a sleep), so nothing on this core comes in between
    const int core = esp_cpu_get_core_id();
    const uint32_t cycles = esp_cpu_get_cycle_count();
    if (s_last[core] == 0) {
        s_last[core] = value;
    } else {
        const uint32_t elapsed = steady_elapsed(s_last_cycles[core], cycles, esp_rom_get_cpu_ticks_per_us());
        const steady_verdict_t verdict = steady_judge(s_last[core], value, elapsed);
        if (verdict == STEADY_BACK) {
            s_back[core]++;
        } else if (verdict == STEADY_AHEAD) {
            s_ahead[core]++;
        }
        s_last[core] = steady_believe(s_last[core], value, elapsed);
    }
    s_last_cycles[core] = cycles;
    return s_last[core];
}

steady_tick_counts_t steady_tick_counts(void)
{
    steady_tick_counts_t counts = {
        .asked_again = s_asked_again,
    };
    for (int core = 0; core < SOC_CPU_CORES_NUM; core++) {
        counts.back += s_back[core];
        counts.ahead += s_ahead[core];
    }
    return counts;
}
