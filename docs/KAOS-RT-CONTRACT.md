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
`remove_fsm()` return `NULL`, and timer creation returns
`FSM_TIMER_INVALID_ID`. Call `main_fsm()` after initialization from a single
owner. Recursive calls are prohibited.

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

A timer belongs to a state machine and posts its configured event mask on
expiry. A one-shot timer releases its slot on expiry. A periodic timer maintains
its phase. Multiple missed periods coalesce into one pending event notification.

For public functions that operate on a state machine, the state machine ID is
the first argument, followed by the operation parameters and events.
`fsm_time_t` represents a timestamp and `fsm_duration_t` a duration. These
types are incompatible in C. A timer accepts only an `fsm_duration_t`, which
can be obtained from `fsm_duration_from_*()` or constructed explicitly.

Timer creation requires a registered state machine, a nonzero delay, and a
valid, nonempty event mask. It returns `FSM_TIMER_INVALID_ID` for an invalid
state machine ID, an unregistered state machine, a zero delay, an empty or
invalid event mask, an overflow in the internal deadline calculation, or lack
of an available slot. Unavailable slots include occupied and permanently
exhausted slots. The public API reports all these failures with the same
result. `FSM_TIMER_COUNT` sets the number of slots at compile time.
`fsm_timer_id_t` is a distinct handle type. Keep it separate from integers,
timestamps, and durations. Check the result of timer creation with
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

A one-shot timer's handle becomes stale on expiry. `remove_timer()` returns
`FSM_TIMER_REMOVED` only for a matching active timer. An invalid or stale
handle, including a handle for a timer that was already removed or has already
expired, yields `FSM_TIMER_NOT_FOUND`. Removal prevents future expirations.
Events already posted to the state machine remain pending.

Timer creation checks at most `FSM_TIMER_COUNT` slots. `remove_timer()`
accesses one slot. `remove_timers()` and timer servicing perform at most
`FSM_TIMER_COUNT` iterations per call or pass. Retired slots remain part of the
allocator's bounded scan.

The logical tick sets timer resolution. Tick quantization can result in expiry
up to one tick earlier than the requested physical interval. If a minimum
interval is required, add a quantization margin or use a hardware deadline.
The upper bound on handling latency depends separately on callbacks,
interrupts, and how often the dispatcher runs a pass.

If a state machine depends on a timer, check the result of `add_timer()` or
`add_periodical_timer()` with `fsm_timer_is_valid()` and handle failure. If
failure is acceptable, you may explicitly discard the result and should explain
why next to the call.

Use `fsm_time_elapsed()` to compute the difference between two timestamps.
It handles one wrap of the 32-bit counter. The time between the timestamps must
be less than one full counter period, since a full wrap produces the same
difference as a zero interval.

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
required type and size. Passing `NULL` is an API error that returns
`FSM_STATUS_NULL_ARGUMENT`. Compiler annotations provide early diagnostics
alongside the runtime check.
