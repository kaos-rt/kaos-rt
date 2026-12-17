/*
 * Copyright 2026 Morozov Oleg and Chirkov Boris
 * SPDX-License-Identifier: Apache-2.0
 *
 * KAOS-RT core implementation.
 *
 * Language baseline: ISO C17.
 */

#include <stddef.h>
#include <stdint.h>

#include "fsm.h"

#ifndef FSM_PORT_ATOMIC_EVENTS
#define FSM_PORT_ATOMIC_EVENTS 0
#endif

#ifndef FSM_PORT_EVENT_TABLE_ATTR
#define FSM_PORT_EVENT_TABLE_ATTR
#endif

#if (FSM_PORT_ATOMIC_EVENTS != 0)
#include <stdatomic.h>

typedef _Atomic uint32_t fsm_pending_events_t;

_Static_assert(sizeof(fsm_pending_events_t) == sizeof(uint32_t), "Pending events must fit in one word");
#ifndef FSM_PORT_ATOMIC_EVENTS_CHECK
#define FSM_PORT_ATOMIC_EVENTS_CHECK __atomic_always_lock_free(sizeof(fsm_pending_events_t), 0)
#endif
__extension__ _Static_assert(FSM_PORT_ATOMIC_EVENTS_CHECK, "Pending event atomics must be lock-free");
#else
typedef volatile uint32_t fsm_pending_events_t;
#endif

typedef struct
{
    /* Application state and its coalescing event bitmap. */
    uint32_t state;
    fsm_pending_events_t events_set;
    fsm_t callback;
} fsm_ev_t;

typedef struct
{
    fsm_time_t due;
    fsm_duration_t period;
    /* An empty mask marks an inactive slot, including retired slots. */
    fsm_events_t events;
    fsm_id_t fsm;
    uint32_t generation_low;
    uint16_t generation_high;
} fsm_timer_t;

#define FSM_TIMER_WORDS (((FSM_TIMER_COUNT) + 31U) / 32U)

/* All mutable kernel state remains private to this translation unit. */
static FSM_PORT_EVENT_TABLE_ATTR fsm_ev_t fsm_table[FSM_LAST];
static fsm_timer_t fsm_time_table[FSM_TIMER_COUNT];
/* One bit per reusable slot. Retired slots and unused high bits stay clear. */
static uint32_t fsm_timer_free[FSM_TIMER_WORDS];
static fsm_time_t fsm_last_time;
/* Lower bound on the time from fsm_last_time to the next expiry. */
static fsm_duration_t fsm_timer_wait;
static uint32_t fsm_timer_next_slot;

#if (FSM_PROFILE_ENABLE != 0)
static fsm_profile_fsm_t fsm_profile_fsm[FSM_LAST];
static fsm_profile_system_t fsm_profile_system;
#endif

/* Private validation and default behavior. */
static uint32_t valid_fsm(fsm_id_t fsm)
{
    return (uint32_t)((uint32_t)fsm < (uint32_t)FSM_LAST);
}

static uint32_t valid_event(fsm_event_t event)
{
    return (uint32_t)((uint32_t)event < (uint32_t)FSM_EVENT_COUNT);
}

/* The caller serializes any accompanying callback or state changes. */
static inline void clear_fsm_events(uint32_t fsm)
{
#if (FSM_PORT_ATOMIC_EVENTS != 0)
    atomic_store_explicit(&fsm_table[fsm].events_set, UINT32_C(0), memory_order_relaxed);
#else
    fsm_table[fsm].events_set = UINT32_C(0);
#endif
}

static inline fsm_events_t take_fsm_events(uint32_t fsm)
{
    fsm_events_t events;

#if (FSM_PORT_EVENT_POLL_REQUIRES_IRQ_LOCK == 0)
#if (FSM_PORT_ATOMIC_EVENTS != 0)
    events.mask = atomic_load_explicit(&fsm_table[fsm].events_set, memory_order_relaxed);
#else
    events.mask = fsm_table[fsm].events_set;
#endif
    if (events.mask == UINT32_C(0))
    {
        return events;
    }
#endif

    /* Take a fresh snapshot and clear it as one indivisible operation. */
#if (FSM_PORT_ATOMIC_EVENTS != 0)
    events.mask = atomic_exchange_explicit(&fsm_table[fsm].events_set, UINT32_C(0), memory_order_acquire);
#else
    fsm_irq_state_t irq_state = fsm_port_irq_save();
    events.mask = fsm_table[fsm].events_set;

    clear_fsm_events(fsm);
    fsm_port_irq_restore(irq_state);
#endif

    return events;
}

#if (FSM_PROFILE_ENABLE != 0)
static inline void increment_event_counter(uint32_t *counter)
{
#if (FSM_PORT_ATOMIC_EVENTS != 0)
    /* The foreground reads and resets these counters with IRQs excluded. */
    (void)__atomic_fetch_add(counter, UINT32_C(1), __ATOMIC_RELAXED);
#else
    *counter += UINT32_C(1);
#endif
}
#endif

/* Event API. append_event() is the only public API permitted from an ISR. */
static void post_events(fsm_id_t fsm, fsm_events_t events)
{
#if (FSM_PORT_ATOMIC_EVENTS == 0)
    fsm_irq_state_t irq_state = fsm_port_irq_save();
#endif

#if (FSM_PORT_ATOMIC_EVENTS != 0)
    const uint32_t previous = atomic_fetch_or_explicit(&fsm_table[(uint32_t)fsm].events_set, events.mask, memory_order_release);
#else
    const uint32_t previous = fsm_table[(uint32_t)fsm].events_set;
    fsm_table[(uint32_t)fsm].events_set = previous | events.mask;
#endif

#if (FSM_PROFILE_ENABLE != 0)
    increment_event_counter(&fsm_profile_system.event_posts);
    if ((previous & events.mask) != UINT32_C(0))
    {
        increment_event_counter(&fsm_profile_system.coalesced_event_posts);
    }
#else
    (void)previous;
#endif

#if (FSM_PORT_ATOMIC_EVENTS == 0)
    fsm_port_irq_restore(irq_state);
#endif
}

fsm_status_t append_event(fsm_id_t fsm, fsm_event_t event)
{
    if (valid_fsm(fsm) == UINT32_C(0))
    {
        return FSM_STATUS_INVALID_FSM;
    }

    if (valid_event(event) == UINT32_C(0))
    {
        return FSM_STATUS_INVALID_EVENT;
    }

#ifdef FSM_PORT_HAS_SINGLE_EVENT_POST
    fsm_port_post_single_event(&fsm_table[(uint32_t)fsm].events_set, (uint32_t)event);
#else
    post_events(fsm, to_events_set(event));
#endif

    return FSM_STATUS_OK;
}

fsm_status_t remove_event(fsm_id_t fsm, fsm_event_t event)
{
    if (valid_fsm(fsm) == UINT32_C(0))
    {
        return FSM_STATUS_INVALID_FSM;
    }

    if (valid_event(event) == UINT32_C(0))
    {
        return FSM_STATUS_INVALID_EVENT;
    }

    {
        fsm_events_t events = to_events_set(event);

#if (FSM_PORT_ATOMIC_EVENTS != 0)
        (void)atomic_fetch_and_explicit(&fsm_table[(uint32_t)fsm].events_set, ~events.mask, memory_order_relaxed);
#else
        fsm_irq_state_t irq_state = fsm_port_irq_save();

        fsm_table[(uint32_t)fsm].events_set &= ~events.mask;

        fsm_port_irq_restore(irq_state);
#endif
    }

    return FSM_STATUS_OK;
}

fsm_status_t remove_events(fsm_id_t fsm)
{
    if (valid_fsm(fsm) == UINT32_C(0))
    {
        return FSM_STATUS_INVALID_FSM;
    }

    {
#if (FSM_PORT_ATOMIC_EVENTS == 0)
        fsm_irq_state_t irq_state = fsm_port_irq_save();
#endif

        clear_fsm_events((uint32_t)fsm);

#if (FSM_PORT_ATOMIC_EVENTS == 0)
        fsm_port_irq_restore(irq_state);
#endif
    }

    return FSM_STATUS_OK;
}

/* A removed slot remains dispatchable, but deliberately has no side effects. */
static uint32_t null_fsm(uint32_t state, fsm_events_t events)
{
    (void)events;
    return state;
}

/* Optional application service hook. A strong application definition overrides this no-op. */
FSM_PORT_WEAK void fsm_loop_service(void)
{
}

/* Release and restart preserve the generation, including its terminal value. */
static void reset_timer_slot(uint32_t slot)
{
    fsm_timer_t *const timer = &fsm_time_table[slot];

    timer->events = FSM_EVENTS_NONE;

    if ((timer->generation_low != UINT32_MAX) || (timer->generation_high != UINT16_MAX))
    {
        fsm_timer_free[slot / 32U] |= UINT32_C(1) << (slot % 32U);
    }
}

/* Kernel initialization and time accounting. */
void start_fsm(void)
{
    uint32_t i;
    fsm_irq_state_t irq_state;

    /* Rebuild the free map from the generations retained across restarts. */
    for (i = 0U; i < FSM_TIMER_WORDS; ++i)
    {
        fsm_timer_free[i] = 0U;
    }

    for (i = UINT32_C(0); i < (uint32_t)FSM_TIMER_COUNT; ++i)
    {
        reset_timer_slot(i);
    }

    /* Serialize table/profile reset with concurrent append_event() calls. */
    irq_state = fsm_port_irq_save();

    for (i = UINT32_C(0); i < (uint32_t)FSM_LAST; ++i)
    {
        fsm_table[i].callback = null_fsm;
        clear_fsm_events(i);
        fsm_table[i].state = UINT32_C(0);

#if (FSM_PROFILE_ENABLE != 0)
        fsm_profile_fsm[i] = (fsm_profile_fsm_t){0};
#endif
    }

#if (FSM_PROFILE_ENABLE != 0)
    fsm_profile_system = (fsm_profile_system_t){0};
#endif

    fsm_port_irq_restore(irq_state);

    /* Port initialization stays outside the bounded table critical section. */
    fsm_port_time_init();
    fsm_last_time = fsm_port_time_now();
    fsm_timer_wait.ticks = UINT32_MAX;
    fsm_timer_next_slot = UINT32_C(0);

#if (FSM_PROFILE_ENABLE != 0)
    fsm_port_profile_init();
#endif
}

static fsm_duration_t elapsed_time(void)
{
    fsm_time_t now = fsm_port_time_now();
    fsm_duration_t elapsed = fsm_time_elapsed(fsm_last_time, now);

    fsm_last_time = now;

    return elapsed;
}

/* FSM lifecycle and diagnostic state access. */
fsm_t set_fsm(fsm_id_t fsm, fsm_t callback)
{
    if ((valid_fsm(fsm) == UINT32_C(0)) || (callback == NULL))
    {
        return NULL;
    }

    fsm_t previous = fsm_table[(uint32_t)fsm].callback;

    if (previous == NULL)
    {
        /* A zero-initialized slot has not yet been prepared by start_fsm(). */
        return NULL;
    }

    /* Timers belong to the old callback and must not reach the replacement. */
    remove_timers(fsm);

    fsm_irq_state_t irq_state = fsm_port_irq_save();
    fsm_table[(uint32_t)fsm].callback = callback;
    fsm_table[(uint32_t)fsm].state = UINT32_C(0);
    clear_fsm_events((uint32_t)fsm);
    fsm_port_irq_restore(irq_state);

    return previous;
}

fsm_t remove_fsm(fsm_id_t fsm)
{
    if (valid_fsm(fsm) == UINT32_C(0))
    {
        return NULL;
    }

    fsm_t previous = fsm_table[(uint32_t)fsm].callback;

    if (previous == NULL)
    {
        return NULL;
    }

    remove_timers(fsm);

    fsm_irq_state_t irq_state = fsm_port_irq_save();
    fsm_table[(uint32_t)fsm].callback = null_fsm;
    fsm_table[(uint32_t)fsm].state = UINT32_C(0);
    clear_fsm_events((uint32_t)fsm);
    fsm_port_irq_restore(irq_state);

    return previous;
}

fsm_status_t get_fsm_state(fsm_id_t fsm, uint32_t *state)
{
    if (valid_fsm(fsm) == UINT32_C(0))
    {
        return FSM_STATUS_INVALID_FSM;
    }

    if (state == NULL)
    {
        return FSM_STATUS_NULL_ARGUMENT;
    }

    *state = fsm_table[(uint32_t)fsm].state;

    return FSM_STATUS_OK;
}

#if (FSM_PROFILE_ENABLE != 0)
fsm_status_t fsm_profile_get_fsm(fsm_id_t fsm, fsm_profile_fsm_t *profile)
{
    fsm_irq_state_t irq_state;

    if (valid_fsm(fsm) == UINT32_C(0))
    {
        return FSM_STATUS_INVALID_FSM;
    }

    if (profile == NULL)
    {
        return FSM_STATUS_NULL_ARGUMENT;
    }

    irq_state = fsm_port_irq_save();
    *profile = fsm_profile_fsm[(uint32_t)fsm];
    fsm_port_irq_restore(irq_state);

    return FSM_STATUS_OK;
}

fsm_status_t fsm_profile_get_system(fsm_profile_system_t *profile)
{
    fsm_irq_state_t irq_state;

    if (profile == NULL)
    {
        return FSM_STATUS_NULL_ARGUMENT;
    }

    irq_state = fsm_port_irq_save();
    *profile = fsm_profile_system;
    fsm_port_irq_restore(irq_state);

    return FSM_STATUS_OK;
}
#endif

/* Timer allocation and lifetime. */
static inline uint32_t fsm_timer_generation_matches(const fsm_timer_t timer[static 1], fsm_timer_id_t id)
{
    return (uint32_t)((timer->generation_low == id.generation_low)
                      && (timer->generation_high == id.generation_high));
}

/*
 * A generation never wraps. After 2^48 - 1 uses the slot is permanently
 * retired, so an obsolete timer ID can never identify a later timer.
 */
static uint32_t next_timer_generation(const fsm_timer_t timer[static 1], uint32_t generation_low[static 1], uint16_t generation_high[static 1])
{
    *generation_low = timer->generation_low;
    *generation_high = timer->generation_high;

    if ((*generation_low == UINT32_MAX) && (*generation_high == UINT16_MAX))
    {
        return UINT32_C(0);
    }

    if (*generation_low == UINT32_MAX)
    {
        *generation_low = UINT32_C(0);
        *generation_high = (uint16_t)(*generation_high + UINT16_C(1));
    }
    else
    {
        *generation_low += UINT32_C(1);
    }

    return UINT32_C(1);
}

static uint32_t find_free_timer_slot(void)
{
    const uint32_t first = fsm_timer_next_slot / 32U;
    const uint32_t first_bits = fsm_timer_free[first];
    uint32_t word = first;
    uint32_t bits = first_bits & (UINT32_MAX << (fsm_timer_next_slot % 32U));

    /* Preserve round-robin order. On wrap, include the skipped low bits. */
    while (bits == 0U)
    {
        ++word;
        if (word == FSM_TIMER_WORDS)
        {
            word = 0U;
        }
        if (word == first)
        {
            bits = first_bits;
            break;
        }
        bits = fsm_timer_free[word];
    }

    if (bits == 0U)
    {
        return FSM_TIMER_COUNT;
    }

    /* Locate the lowest set bit in five steps without a lookup table. */
    uint32_t slot = word * 32U;
    for (uint32_t step = 16U; step != 0U; step >>= 1U)
    {
        if ((bits & ((UINT32_C(1) << step) - 1U)) == 0U)
        {
            bits >>= step;
            slot += step;
        }
    }
    return slot;
}

static inline uint32_t valid_timer_args(fsm_id_t fsm, fsm_duration_t delay, fsm_events_t events)
{
    if ((valid_fsm(fsm) == UINT32_C(0)) || (delay.ticks == UINT32_C(0))
        || (fsm_events_is_empty(events) != UINT32_C(0)) || (fsm_events_are_valid(events) == UINT32_C(0)))
    {
        return 0U;
    }

    if ((fsm_table[(uint32_t)fsm].callback == NULL) || (fsm_table[(uint32_t)fsm].callback == null_fsm))
    {
        return 0U;
    }

    return 1U;
}

static inline fsm_timer_id_t allocate_timer(fsm_id_t fsm, fsm_duration_t period, fsm_events_t events, uint32_t remaining)
{
    const uint32_t slot = find_free_timer_slot();
    if (slot == FSM_TIMER_COUNT)
    {
#if (FSM_PROFILE_ENABLE != 0)
        fsm_profile_system.timer_allocation_failures += UINT32_C(1);
#endif
        return FSM_TIMER_INVALID_ID;
    }

    fsm_timer_t *const timer = &fsm_time_table[slot];
    fsm_timer_id_t id = { .slot = (uint16_t)slot };
    if (next_timer_generation(timer, &id.generation_low, &id.generation_high) == 0U)
    {
        return FSM_TIMER_INVALID_ID;
    }

    fsm_timer_free[slot / 32U] &= ~(UINT32_C(1) << (slot % 32U));
    timer->due.ticks = fsm_last_time.ticks + remaining;
    timer->period = period;
    timer->events = events;
    timer->fsm = fsm;
    timer->generation_low = id.generation_low;
    timer->generation_high = id.generation_high;

    if (remaining < fsm_timer_wait.ticks)
    {
        fsm_timer_wait.ticks = remaining;
    }

#if (FSM_PROFILE_ENABLE != 0)
    ++fsm_profile_system.active_timers;
    if (fsm_profile_system.active_timers > fsm_profile_system.peak_active_timers)
    {
        fsm_profile_system.peak_active_timers = fsm_profile_system.active_timers;
    }
#endif

    fsm_timer_next_slot = (slot + 1U == FSM_TIMER_COUNT) ? 0U : (slot + 1U);
    return id;
}

static fsm_timer_id_t add_timer_internal(fsm_id_t fsm, fsm_duration_t delay, fsm_duration_t period, fsm_events_t events)
{
    if (valid_timer_args(fsm, delay, events) == 0U)
    {
        return FSM_TIMER_INVALID_ID;
    }

    /* The deadline may wrap, but its distance from the last sample must fit. */
    const fsm_time_t now = fsm_port_time_now();
    const fsm_duration_t elapsed = fsm_time_elapsed(fsm_last_time, now);
    if (delay.ticks > (UINT32_MAX - elapsed.ticks))
    {
        return FSM_TIMER_INVALID_ID;
    }

    return allocate_timer(fsm, period, events, elapsed.ticks + delay.ticks);
}

static uint32_t has_free_timer_slots(uint32_t count)
{
    /* Only reusable slots have a set bit. Stop as soon as the group fits. */
    uint32_t found = 0U;
    for (uint32_t word = 0U; (word < FSM_TIMER_WORDS) && (found < count); ++word)
    {
        uint32_t bits = fsm_timer_free[word];
        while ((bits != 0U) && (found < count))
        {
            bits &= bits - 1U;
            ++found;
        }
    }
    return (uint32_t)(found == count);
}

uint32_t add_timers(const fsm_timer_spec_t *rows, uint32_t count, fsm_timer_id_t *ids)
{
    if ((rows == NULL) || (count == 0U) || (count > FSM_TIMER_COUNT))
    {
        return 0U;
    }

    uint32_t longest_delay = 0U;
    for (uint32_t i = 0U; i < count; ++i)
    {
        const fsm_timer_spec_t *row = &rows[i];
        const fsm_timer_kind_t expected_kind = (row->period.ticks == 0U) ? FSM_TIMER_ONCE : FSM_TIMER_PERIODICAL;
        if ((row->kind != expected_kind) || (valid_timer_args(row->fsm, row->delay, row->events) == 0U))
        {
            return 0U;
        }
        if (row->delay.ticks > longest_delay)
        {
            longest_delay = row->delay.ticks;
        }
    }

    if (has_free_timer_slots(count) == 0U)
    {
#if (FSM_PROFILE_ENABLE != 0)
        fsm_profile_system.timer_allocation_failures += UINT32_C(1);
#endif
        return 0U;
    }

    const fsm_time_t base = fsm_port_time_now();
    const uint32_t elapsed = fsm_time_elapsed(fsm_last_time, base).ticks;
    if (longest_delay > (UINT32_MAX - elapsed))
    {
        return 0U;
    }

    /* Only the main context can change the pool. Each checked row now has
     * a reusable slot, even if an IRQ posts an event during allocation. */
    for (uint32_t i = 0U; i < count; ++i)
    {
        const fsm_timer_spec_t *row = &rows[i];
        const fsm_timer_id_t id = allocate_timer(row->fsm, row->period, row->events, elapsed + row->delay.ticks);
        if (ids != NULL)
        {
            ids[i] = id;
        }
    }
    return 1U;
}

fsm_timer_id_t add_timer(fsm_id_t fsm, fsm_duration_t delay, fsm_events_t events)
{
    return add_timer_internal(fsm, delay, (fsm_duration_t){ .ticks = UINT32_C(0) }, events);
}

fsm_timer_id_t add_periodical_timer(fsm_id_t fsm, fsm_duration_t period, fsm_events_t events)
{
    return add_timer_internal(fsm, period, period, events);
}

fsm_timer_id_t add_periodical_timer_after(fsm_id_t fsm, fsm_duration_t delay, fsm_duration_t period, fsm_events_t events)
{
    if (period.ticks == UINT32_C(0))
    {
        return FSM_TIMER_INVALID_ID;
    }

    return add_timer_internal(fsm, delay, period, events);
}

static inline void clear_timer_slot(uint32_t slot)
{
    reset_timer_slot(slot);

#if (FSM_PROFILE_ENABLE != 0)
    fsm_profile_system.active_timers -= UINT32_C(1);
#endif
}

fsm_timer_result_t remove_timer(fsm_timer_id_t timer_id)
{
    uint32_t slot;

    if (fsm_timer_is_valid(timer_id) == UINT32_C(0))
    {
        return FSM_TIMER_NOT_FOUND;
    }

    slot = timer_id.slot;

    if ((fsm_time_table[slot].events.mask != UINT32_C(0))
        && (fsm_timer_generation_matches(&fsm_time_table[slot], timer_id) != UINT32_C(0)))
    {
        clear_timer_slot(slot);

        return FSM_TIMER_REMOVED;
    }

    return FSM_TIMER_NOT_FOUND;
}

void remove_timers(fsm_id_t fsm)
{
    uint32_t i;

    if ((valid_fsm(fsm) == UINT32_C(0)) || (fsm_table[(uint32_t)fsm].callback == null_fsm))
    {
        return;
    }

    for (i = UINT32_C(0); i < (uint32_t)FSM_TIMER_COUNT; ++i)
    {
        if ((fsm_time_table[i].events.mask != UINT32_C(0)) && (fsm_time_table[i].fsm == fsm))
        {
            clear_timer_slot(i);
        }
    }
}

static void service_timers(fsm_duration_t elapsed)
{
    /* Cancelling the earliest timer may trigger one harmless early scan. */
    if (elapsed.ticks < fsm_timer_wait.ticks)
    {
        fsm_timer_wait.ticks -= elapsed.ticks;
        return;
    }

    const uint32_t now = fsm_last_time.ticks;
    uint32_t nearest = UINT32_MAX;

    for (uint32_t slot = 0U; slot < FSM_TIMER_COUNT; ++slot)
    {
        fsm_timer_t *const timer = &fsm_time_table[slot];
        if (timer->events.mask == 0U)
        {
            continue;
        }

        /* A deadline falls in (previous, now] iff its unsigned age is below elapsed. */
        uint32_t late = now - timer->due.ticks;
        if (late < elapsed.ticks)
        {
            post_events(timer->fsm, timer->events);
#if (FSM_PROFILE_ENABLE != 0)
            ++fsm_profile_system.timer_expirations;
#endif

            if (timer->period.ticks == 0U)
            {
                clear_timer_slot(slot);
                continue;
            }

            /* Keep the original phase even when several periods were missed. */
            if (late >= timer->period.ticks)
            {
#if (FSM_PROFILE_ENABLE != 0)
                fsm_profile_system.timer_missed_periods += late / timer->period.ticks;
#endif
                late %= timer->period.ticks;
            }
            timer->due.ticks = now + (timer->period.ticks - late);
        }

        const uint32_t until = timer->due.ticks - now;
        if (until < nearest)
        {
            nearest = until;
        }
    }

    fsm_timer_wait.ticks = nearest;
}

/* Dispatcher. One pass services the hook, timers, then FSMs in ascending ID order. */
void main_fsm(void)
{
    for (;;)
    {
        uint32_t i;

#if (FSM_PROFILE_ENABLE != 0)
        fsm_profile_tick_t loop_start = fsm_port_profile_now();
#endif

        fsm_loop_service();

#if (FSM_PROFILE_ENABLE != 0)
        fsm_profile_tick_t timer_service_start = fsm_port_profile_now();
#endif

        fsm_duration_t elapsed = elapsed_time();

        if (elapsed.ticks != UINT32_C(0))
        {
            service_timers(elapsed);
        }

#if (FSM_PROFILE_ENABLE != 0)
        {
            fsm_profile_tick_t timer_service_ticks = fsm_port_profile_now() - timer_service_start;

            if (timer_service_ticks > fsm_profile_system.max_timer_service_ticks)
            {
                fsm_profile_system.max_timer_service_ticks = timer_service_ticks;
            }
        }
#endif

        for (i = UINT32_C(0); i < (uint32_t)FSM_LAST; ++i)
        {
            fsm_events_t events = take_fsm_events(i);

            if (events.mask != UINT32_C(0))
            {
                uint32_t state;

#if (FSM_PROFILE_ENABLE != 0)
                fsm_profile_tick_t callback_start = fsm_port_profile_now();
#endif
                state = fsm_table[i].callback(fsm_table[i].state, events);

                /* Keep the reset state after self-removal and clear any pending events. */
                if (fsm_table[i].callback == null_fsm)
                {
#if (FSM_PORT_ATOMIC_EVENTS == 0)
                    const fsm_irq_state_t irq_state = fsm_port_irq_save();
#endif

                    clear_fsm_events(i);

#if (FSM_PORT_ATOMIC_EVENTS == 0)
                    fsm_port_irq_restore(irq_state);
#endif
                }
                else
                {
                    fsm_table[i].state = state;
                }

#if (FSM_PROFILE_ENABLE != 0)
                {
                    fsm_profile_tick_t callback_ticks = fsm_port_profile_now() - callback_start;

                    fsm_profile_fsm[i].calls += UINT32_C(1);
                    fsm_profile_fsm[i].total_ticks += (uint64_t)callback_ticks;

                    if (callback_ticks > fsm_profile_fsm[i].max_ticks)
                    {
                        fsm_profile_fsm[i].max_ticks = callback_ticks;
                    }
                }
#endif
            }
        }

#if (FSM_PROFILE_ENABLE != 0)
        {
            fsm_profile_tick_t loop_ticks = fsm_port_profile_now() - loop_start;

            fsm_profile_system.main_loops += UINT64_C(1);

            if (loop_ticks > fsm_profile_system.max_loop_ticks)
            {
                fsm_profile_system.max_loop_ticks = loop_ticks;
            }
        }
#endif

#if (FSM_TEST_ENABLE != 0)
        break;
#endif
    }
}

#if (FSM_TEST_ENABLE != 0)
/* Test-only access remains absent from every firmware build. */
void fsm_test_run_once(void)
{
    main_fsm();
}
#endif
