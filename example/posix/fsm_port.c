/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * KAOS-RT: POSIX port for host applications.
 *
 * Logical time source: CLOCK_MONOTONIC.
 * Critical sections: pthread_mutex_t.
 * Platform dependencies: POSIX.1-2008 and pthread.
 */

#define _POSIX_C_SOURCE 200809L

#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>

#include "fsm.h"

#define FSM_POSIX_NS_PER_SECOND UINT64_C(1000000000)

static pthread_mutex_t fsm_posix_irq_mutex = PTHREAD_MUTEX_INITIALIZER;
static _Thread_local uint32_t fsm_posix_irq_depth;
static struct timespec fsm_posix_time_base;
static struct timespec fsm_posix_profile_base;

static struct timespec fsm_posix_clock_now(void)
{
    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
    {
        abort();
    }

    return now;
}

static uint64_t fsm_posix_elapsed_ns(struct timespec base, struct timespec now)
{
    uint64_t nanoseconds;

    if ((base.tv_sec < 0) || (now.tv_sec < base.tv_sec) ||
        ((now.tv_sec == base.tv_sec) && (now.tv_nsec < base.tv_nsec)))
    {
        abort();
    }

    uint64_t seconds = (uint64_t)now.tv_sec - (uint64_t)base.tv_sec;

    if (now.tv_nsec < base.tv_nsec)
    {
        --seconds;
        nanoseconds = FSM_POSIX_NS_PER_SECOND + (uint64_t)now.tv_nsec - (uint64_t)base.tv_nsec;
    }
    else
    {
        nanoseconds = (uint64_t)now.tv_nsec - (uint64_t)base.tv_nsec;
    }

    if (seconds > (UINT64_MAX - nanoseconds) / FSM_POSIX_NS_PER_SECOND)
    {
        abort();
    }

    return seconds * FSM_POSIX_NS_PER_SECOND + nanoseconds;
}

static uint64_t fsm_posix_read_elapsed_ns(void)
{
    const fsm_irq_state_t irq_state = fsm_port_irq_save();
    const struct timespec base = fsm_posix_time_base;
    const struct timespec now = fsm_posix_clock_now();
    fsm_port_irq_restore(irq_state);

    return fsm_posix_elapsed_ns(base, now);
}

void fsm_port_time_init(void)
{
    const fsm_irq_state_t irq_state = fsm_port_irq_save();
    fsm_posix_time_base = fsm_posix_clock_now();
    fsm_port_irq_restore(irq_state);
}

fsm_time_t fsm_port_time_now(void)
{
    const uint64_t elapsed_ns = fsm_posix_read_elapsed_ns();
    const uint32_t seconds = (uint32_t)(elapsed_ns / FSM_POSIX_NS_PER_SECOND);
    const uint64_t nanoseconds = elapsed_ns % FSM_POSIX_NS_PER_SECOND;
    const uint32_t whole_ticks = seconds * (uint32_t)FSM_TICK_FREQ_HZ;
    const uint32_t fractional_ticks = (uint32_t)((nanoseconds * (uint64_t)FSM_TICK_FREQ_HZ) / FSM_POSIX_NS_PER_SECOND);

    return (fsm_time_t){ .ticks = whole_ticks + fractional_ticks };
}

uint64_t port_uptime_usec(void)
{
    return fsm_posix_read_elapsed_ns() / UINT64_C(1000);
}

void fsm_port_profile_init(void)
{
    fsm_posix_profile_base = fsm_posix_clock_now();
}

fsm_profile_tick_t fsm_port_profile_now(void)
{
    return (fsm_profile_tick_t)fsm_posix_elapsed_ns(fsm_posix_profile_base, fsm_posix_clock_now());
}

fsm_irq_state_t fsm_port_irq_save(void)
{
    fsm_irq_state_t previous_state = UINT32_C(0);

    if (fsm_posix_irq_depth == UINT32_C(0))
    {
        if (pthread_mutex_lock(&fsm_posix_irq_mutex) != 0)
        {
            abort();
        }

        previous_state = UINT32_C(1);
    }

    fsm_posix_irq_depth += UINT32_C(1);

    return previous_state;
}

void fsm_port_irq_restore(fsm_irq_state_t state)
{
    if (fsm_posix_irq_depth == UINT32_C(0))
    {
        abort();
    }

    fsm_posix_irq_depth -= UINT32_C(1);

    if (state != UINT32_C(0))
    {
        if (fsm_posix_irq_depth != UINT32_C(0))
        {
            abort();
        }

        if (pthread_mutex_unlock(&fsm_posix_irq_mutex) != 0)
        {
            abort();
        }
    }

}
