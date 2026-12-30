/*
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdbool.h>
#include "esp_attr.h"
#include "esp_cpu.h"
#include "esp_private/systimer.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "hal/systimer_hal.h"
#include "hal/systimer_ll.h"
#include "soc/soc_caps.h"
#include "steady_rule.h"
#include "steady_tick.h"

/* Far more than an answer takes, which is a few cycles of the crystal */
#define TRIES_BEFORE_ASKING_AGAIN   1000

/* What each core knows since its last tick. Only touched with this core's interrupts off */
typedef struct {
    uint64_t tick;          // Both counters, as believed at that tick
    uint64_t clock;
    uint32_t cycles;        // The core's own cycles then
    uint64_t said;          // What esp_timer was told last on this core
} known_t;

static DRAM_ATTR known_t s_known[SOC_CPU_CORES_NUM];
static DRAM_ATTR volatile uint32_t s_back[SOC_CPU_CORES_NUM];
static DRAM_ATTR volatile uint32_t s_ahead[SOC_CPU_CORES_NUM];
static DRAM_ATTR volatile uint32_t s_clock_wrong[SOC_CPU_CORES_NUM];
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

/* The spinning motor disturbs the system timer, see haptic_service.c. ESP-IDF isn't made for that, so the
 * linker puts this in the place of the chip's own function (--wrap in CMakeLists.txt). FreeRTOS' tick and
 * esp_timer read the time through it.
 *
 * - The timer sometimes doesn't answer. The chip's function asks once and waits, and esp_timer calls
 *   it with the interrupts off, so the motor isn't stopped either. This asks again. If it never answers,
 *   the interrupt watchdog restarts the chip, and its report names steady_counter_read.
 * - The counters jump back, for up to 500 us. FreeRTOS takes the ticks since the last one as an unsigned
 *   number: 1 less than before becomes 4 billion ticks to catch up with. That core never leaves the
 *   interrupt, and as each of these ticks feeds the interrupt watchdog, nothing restarts the chip. So
 *   a core's tick never sees it go back. Nor may it take a counter's word for a time that can't have come
 *   yet: every right one after it would look like a step back. The CPU's cycles say what is possible.
 * - Whoever asks esp_timer for the time in between is told one that is minutes off. A tap would have been
 *   held for that long, and a timer be due at once. Each tick notes that counter too, and the cycles since
 *   then say where it has to be. */
uint64_t __wrap_systimer_hal_get_counter_value(systimer_hal_context_t *hal, uint32_t counter);

static uint64_t IRAM_ATTR read_tick(void)
{
    // Only the tick's interrupt asks for this one: looked for in ESP-IDF 6.1.1. Without power management nothing makes up
    // for ticks after a sleep
    const int core = esp_cpu_get_core_id();
    known_t *known = &s_known[core];
    const uint32_t cycles = esp_cpu_get_cycle_count();
    const uint64_t tick = steady_counter_read(SYSTIMER_COUNTER_OS_TICK);
    const uint64_t clock = steady_counter_read(SYSTIMER_COUNTER_ESPTIMER);
    if (known->tick == 0) {
        known->tick = tick;
        known->clock = clock;
    } else {
        const uint32_t elapsed = steady_elapsed(known->cycles, cycles, esp_rom_get_cpu_ticks_per_us());
        const steady_verdict_t verdict = steady_judge(known->tick, tick, elapsed);
        if (verdict == STEADY_BACK) {
            s_back[core]++;
        } else if (verdict == STEADY_AHEAD) {
            s_ahead[core]++;
        }
        known->tick = steady_believe(known->tick, tick, elapsed);
        known->clock = steady_believe(known->clock, clock, elapsed);
    }
    known->cycles = cycles;
    return known->tick;
}

static uint64_t IRAM_ATTR read_clock(void)
{
    const int core = esp_cpu_get_core_id();
    known_t *known = &s_known[core];
    const uint32_t cycles = esp_cpu_get_cycle_count();
    uint64_t clock = steady_counter_read(SYSTIMER_COUNTER_ESPTIMER);
    if (known->tick == 0) {
        return clock;       // This core has no tick yet
    }
    const uint64_t expected = known->clock + steady_elapsed(known->cycles, cycles, esp_rom_get_cpu_ticks_per_us());
    if (!steady_is_near(expected, clock)) {
        s_clock_wrong[core]++;
        clock = expected;
    }
    // By cycles it can be a microsecond less than what was read before
    if (clock < known->said) {
        clock = known->said;
    }
    known->said = clock;
    return clock;
}

uint64_t IRAM_ATTR __wrap_systimer_hal_get_counter_value(systimer_hal_context_t *hal, uint32_t counter)
{
    (void)hal;
    // Anybody may ask, in a task that could go on on the other core
    const UBaseType_t before = portSET_INTERRUPT_MASK_FROM_ISR();
    const uint64_t value = counter == SYSTIMER_COUNTER_OS_TICK ? read_tick() : read_clock();
    portCLEAR_INTERRUPT_MASK_FROM_ISR(before);
    return value;
}

steady_tick_counts_t steady_tick_counts(void)
{
    steady_tick_counts_t counts = {
        .asked_again = s_asked_again,
    };
    for (int core = 0; core < SOC_CPU_CORES_NUM; core++) {
        counts.back += s_back[core];
        counts.ahead += s_ahead[core];
        counts.clock_wrong += s_clock_wrong[core];
    }
    return counts;
}
