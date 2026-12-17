# KAOS-RT Contract

**English** · [Русский](KAOS-RT-CONTRACT.ru.md)

This document defines the responsibilities of the kernel, the port, and the
application. Use it alongside the public API in `fsm.h`.

## KAOS-SRS-001 — Execution Model

KAOS-RT is designed for one main execution context and interrupt handlers on a
single-core 32-bit microcontroller. All kernel resources have fixed sizes set at
compile time. The kernel uses static allocation throughout.

The first call to `start_fsm()` must precede state machine registration, timer
creation, and enabling event sources. Before that call, `set_fsm()` and
`remove_fsm()` return `NULL`. Single-timer calls return `FSM_TIMER_INVALID_ID`
and `add_timers()` returns `0`. Call `main_fsm()` after initialization
from a single owner. Recursive calls are prohibited.

Subsequent calls to `start_fsm()` are allowed only from the main context,
outside the dispatcher, callbacks, and `fsm_loop_service()`. The call clears
state machines, timers, and profiling data, and reinitializes the port clock.
The reset of event masks and profiling data is synchronized with concurrent
calls to `append_event()`. Events posted before the reset are discarded.
Application buffers retain their contents.

The dispatcher services state machines in ascending `fsm_id_t` order. Lower IDs
receive their events earlier in each pass.

## KAOS-SRS-002 — State Machine Callbacks

A state machine callback runs until it returns control to the dispatcher. It
must perform one bounded step of application work and then return.

A callback must not wait for a peripheral, DMA, a flag, or an event. Delays,
`WFI`, recursion, dynamic allocation, blocking logging, and unbounded polling
are prohibited. Split a long operation into steps and resume it on a subsequent
event.

The dispatcher calls `fsm_loop_service()` at the start of each pass. The
application may provide its own implementation, subject to the same rules as a
state machine callback.

When callback states are represented by an enumeration and handled with a
`switch`, list all valid states explicitly. An unknown value must bring the
state machine to a defined, safe initial state. Enable `-Wswitch-enum` or an
equivalent diagnostic when building the application. This diagnostic checks an
enum-typed expression. For a named type `state_t`, use
`switch ((state_t)state)`. With `switch (state)`, the expression has type
`uint32_t` and omitted enum states go undetected. Provide a `default` branch to
handle unknown values even when casting to the enum. The `default` branch
preserves the `-Wswitch-enum` diagnostics for missing enumerators.

## KAOS-SRS-003 — Events and Interrupts

Each state machine has a 32-bit event mask. `fsm_event_t` values start at zero,
and `FSM_EVENT_COUNT` ranges from 1 to 32. Bits numbered `FSM_EVENT_COUNT`
and above must be clear.

`fsm_event_t` is a single event number. `fsm_events_t` is an event mask.
These types are incompatible in C. Use `to_events_set()` to construct a mask
and `fsm_events_union()` to combine masks.
`have_event()` returns a predicate normalized to `0` or `1`. Compare the
result with zero and use it as a Boolean value.

An event bit represents a pending condition. Repeated posts of the same pending
bit coalesce. Use an application-owned FIFO, counter, or buffer to carry
individual frames, commands, pulses, or other data. Use `append_event()` to
signal that data is ready.

`append_event()` is the only kernel API function allowed from an interrupt
handler. Manage state machines, events, and timers from the main context, a
state machine callback, or `fsm_loop_service()`.

## KAOS-SRS-004 — State Machine Lifecycle

`set_fsm()` installs the callback for a statically allocated slot and starts a
new lifecycle for that slot. It clears the previous callback's state, pending
events, and timers. `remove_fsm()` replaces the callback with a safe no-op
function and releases the slot's timers.

A callback may call `remove_fsm()` for its own slot. That call removes its
timers immediately. Final cleanup of the state and pending events occurs after
the callback returns. The callback itself continues to run until it returns.

A callback must not call `set_fsm()` for its own slot. Another state machine or
`fsm_loop_service()` can replace it.

## KAOS-SRS-005 — Timers

A timer belongs to a state machine. The dispatcher checks deadlines after
`fsm_loop_service()` and before calling state machines. When it processes an
expiry, it posts the configured event mask and releases the slot of a one-shot
timer. Until then, the timer can still be cancelled even if its deadline has
passed.

Rearming a one-shot timer from a callback is not equivalent to using a periodic
timer. Each call to `add_timer()` measures the delay from the current logical
tick. With the same delay, rearming one tick after the scheduled expiry shifts
the next expiry by one tick. These shifts accumulate.

`add_periodical_timer_after(fsm, delay, period, events)` sets the first
deadline `delay` ticks after the time sampled during this call. Both durations
must be positive. The initial delay may be shorter than, equal to, or longer
than the period. `add_periodical_timer(fsm, period, events)` uses the period
as the initial delay.

For a start tick `t`, periodic deadlines are `t + delay + k × period` for
`k = 0, 1, 2, …`, modulo 2³². A late pass posts the mask once and advances
to the first scheduled deadline strictly after the sample. For example, with
a delay of 3 ticks and a period of 10 ticks, a first check at tick 25 after
creation posts once and leaves the next deadline at tick 33.

Separate calls sample time independently. Equal delays do not guarantee equal
deadlines. Staggering the first deadlines of timers with the same period can
reduce peak load. If a pass covers both deadlines, it processes both groups.
If both post the same bit to the same state machine, the callback sees it
once, even if neither timer missed a period.

For public functions that operate on a state machine, the state machine ID is
the first argument, followed by the operation parameters and events.
`fsm_time_t` represents a timestamp and `fsm_duration_t` a duration. These
types are incompatible in C. A timer accepts only an `fsm_duration_t`, which
can be obtained from `fsm_duration_from_*()` or constructed explicitly.

Timer creation requires a registered state machine, a valid nonempty event
mask, a positive initial delay and, for periodic timers, a positive period.
A single-timer call returns `FSM_TIMER_INVALID_ID` for invalid arguments,
an excessive initial delay or a pool with no reusable slot. `FSM_TIMER_COUNT` sets
the pool size from 1 to 256 at compile time.

The initial delay plus the ticks elapsed since the dispatcher's last time sample
must not exceed `UINT32_MAX`. The initial sample is taken in `start_fsm()`.
With `add_periodical_timer_after()` and periodic rows in `add_timers()`, the period
independently ranges from 1 to `UINT32_MAX` ticks. The deadline wraps modulo
2³² and may fall on tick zero.

`fsm_timer_id_t` is a distinct handle type. Keep it separate from integers,
timestamps, and durations. Check the result of a single-timer call with
`fsm_timer_is_valid()`. A stale handle must never be used to control a new
timer. An eight-byte handle contains a 16-bit slot index and a 48-bit generation
split across two integer fields. Generation zero is invalid. A structurally
valid handle may refer to an inactive timer.
The generation counter never wraps. After `2^48 - 1` allocations, the slot is
permanently retired. As long as the kernel's static state is retained
continuously, a stale handle cannot match a later timer. Calling `start_fsm()`
again invalidates all previously issued handles and preserves the slots'
generations and exhaustion status. Discard all previously issued handles after a
program restart, a hardware reset, or loss of kernel state.

Processing an expiry invalidates a one-shot timer's handle. A periodic timer
keeps its handle across expirations. `remove_timer()` returns `FSM_TIMER_REMOVED`
only for a matching active timer. An invalid or stale handle yields
`FSM_TIMER_NOT_FOUND`. Removal prevents future expirations.
Events already posted to the state machine remain pending.

For `N = FSM_TIMER_COUNT`, a free-slot search examines at most `ceil(N / 32)`
bitmap words. `remove_timer()` checks at most one slot. `remove_timers()` scans up to
`N` slots.

The dispatcher skips the timer table until the next scheduled check. At that
check it scans `N` slots and determines the next deadline. Adding a timer
can bring the check forward. Cancelling the earliest timer can cause one
extra scan at its former deadline. When bounding latency, include a full scan
and the cost of processing all timers that can expire in one pass.

The logical tick sets timer resolution. Tick quantization can result in expiry
up to one tick earlier than the requested physical interval. If a minimum
interval is required, add a quantization margin or use a hardware deadline.
The upper bound on handling latency depends separately on callbacks,
interrupts, and how often the dispatcher runs a pass.

If a state machine depends on a timer, check the result of the call and
handle failure. If failure is acceptable, you may explicitly discard the
result and should explain why next to the call.

Use `fsm_time_elapsed()` to compute the difference between two timestamps.
The elapsed time must be less than 2³² ticks. This limit also applies between
consecutive dispatcher samples, starting with the sample in `start_fsm()`.
A full counter period is indistinguishable from a zero interval.

### Starting timers together

`add_timers(rows, count, ids)` creates 1 to `FSM_TIMER_COUNT` independent
timers, one slot per row. All delays start at the same clock reading inside
the call. The group may contain both one-shot and periodic timers.

Each `fsm_timer_spec_t` row requires a positive `delay`. The period must be
zero for `FSM_TIMER_ONCE` and positive for `FSM_TIMER_PERIODICAL`. All other
combinations are invalid. If a periodic interval converts to zero,
`add_timers()` rejects the entire group.

On success the function returns `1`, creates all timers and writes handles in
row order if `ids` is supplied. On failure it returns `0` and leaves timers
and `ids` unchanged.
The input array must remain unchanged until return and must not overlap
the output array. The kernel retains no pointers to either array.

## KAOS-SRS-006 — Port and Configuration

The port provides a monotonic source of logical ticks, a critical section that
coordinates interrupts with the dispatcher, and a source of profiling ticks.
The implementation accounts for the target microcontroller, compiler, and clock
tree.

Configure `FSM_TICK_FREQ_HZ`, `FSM_TIMER_COUNT`, and the diagnostics flags before
building the kernel. `FSM_TICK_FREQ_HZ` is an integer constant in the range
`1..UINT32_MAX`. The port checks any additional constraints on its time scale.
The hardware time source frequency depends on the microcontroller and clock tree
and must be supplied in the board configuration or build settings. The port
must leave it without a default. The parameter name depends on the port,
for example `FSM_TIMER_CLOCK_HZ` or `FSM_SYSTICK_CLOCK_HZ`.

A port may also provide `port_uptime_usec()` for application code. It returns
local monotonic uptime in microseconds, independent of `FSM_TICK_FREQ_HZ` and
the state of KAOS-RT logical timers. The port defines the allowed calling
contexts, the continuous operating limit, and the conditions for a consistent
read of the hardware counter. See the port's documentation for hardware-specific
limits.

The optional functions `divmod_u64_u16(n, d)` and `divmod_u64_u32(n, d)` in
[`udiv.h`](../udiv.h) accept any `uint64_t` dividend. Before narrowing the
divisor, the caller must check that it is in `1..UINT16_MAX` or
`1..UINT32_MAX`, respectively. Division by zero is outside the contract.

Both return a `udiv_result_t` with the integer quotient rounded down
(`uint64_t quotient`) and the remainder (`uint32_t remainder`).
For every valid input, `n = quotient × d + remainder` and `0 <= remainder < d`.
The functions require no initialization, kernel configuration or shared state.
Main code and interrupt handlers may call them concurrently. The port must
provide a consistent counter snapshot.

With profiling disabled, the kernel contains no profiling fields or
measurement calls. Argument validation and state protection remain active.

`FSM_TEST_ENABLE` makes `main_fsm()` execute a single pass and exposes the test
API. A value of `1` is reserved for test builds and is prohibited in
production firmware.

See the [porting guide](PORTING.md) for how to create a port.

## KAOS-SRS-007 — Application Responsibilities

The kernel provides the dispatch model described here. The application is
responsible for its own logic, whether event coalescing is acceptable, buffer
sizes, clock configuration, failure handling, and validation on the target
platform.

Output pointers passed to the public API must point to an object of the
required type and size. The optional `ids` array in `add_timers()`
may be `NULL`. Functions returning `fsm_status_t` report `FSM_STATUS_NULL_ARGUMENT`
when a required output pointer is `NULL`. Compiler annotations provide early diagnostics
alongside the runtime check.
