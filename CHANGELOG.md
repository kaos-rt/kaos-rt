# Changelog

Dates refer to changes on `main`.

## Unreleased

- Added `add_periodical_timers()` to start periodic timers from one clock
  sample. Each `fsm_periodical_timer_t` specifies its own delay, period,
  recipient and events. The call starts all timers or leaves the pool
  unchanged. Pass `NULL` if individual handles are unnecessary.

- **Breaking change.** The ring buffer and queue now use the `fsm_` prefix.
  Include `fsm_ring_buffer.h` and `fsm_queue.h` and compile `fsm_ring_buffer.c`.
  Replace `kaos_ring_*` and `kaos_queue_*` with `fsm_ring_*` and `fsm_queue_*`
  in function and type names. Rebuild all callers.

## 2026-12-14 — Timers and unsigned division

- Added `add_periodical_timer_after(fsm, delay, period, events)` to stagger
  the first expirations of periodic timers. Both durations must be positive.
  The existing `add_periodical_timer()` still waits one full period before
  the first expiration.
- Timers now store absolute deadlines. The dispatcher skips the timer table
  until the next scheduled check, then scans all slots. Allow for a full
  scan when estimating worst-case response time.
- Timer allocation now searches a bitmap of free slots. The bitmap and
  the next-check interval add 8 bytes of static RAM for up to 32 slots,
  plus 4 bytes for each additional group of up to 32 slots.
- Added optional [unsigned division](udiv.h) helpers `divmod_u64_u16()` and
  `divmod_u64_u32()`. Both return the quotient and remainder for a nonzero divisor.

## 2026-12-08 — State machine removal

- When a callback removes its own state machine, the dispatcher now skips
  a redundant state reset. Ports using atomic events also avoid masking
  interrupts during the final cleanup of pending events.

## 2026-12-07 — Ports, examples and buffers

- **Build change.** Removed the top-level `port/` directory. The POSIX port
  now lives in [`example/posix/`](example/posix/). The
  [STM32F407](https://github.com/kaos-rt/kaos-rt-demo-stm32f407) and
  [CH32V203](https://github.com/kaos-rt/kaos-rt-demo-ch32v203c8) demos
  provide their own hardware ports.
- Replaced the threaded POSIX example with [Docking](example/posix/README.md),
  a terminal game driven by two state machines and two timers.
- Added a [byte ring buffer and a fixed-size record queue](modules/README.md).
  The queue supports removal from either end.

## 2026-12-04 — C++ and port integration

- [C++17 applications](docs/PORTING.md#c-integration) can now include
  `fsm.h` and call the C API. Continue to compile `fsm.c` as C17.
- Ports now select how the kernel updates pending events. The default
  implementation masks interrupts. Ports can opt into lock-free atomics
  or provide a dedicated operation for posting a single event.

## 2026-12-03 — Hardware event handling

- Added atomic event operations on CH32 and support for posting individual
  events through SRAM bit-band on STM32F407.
- Fixed interrupt state preservation in the CH32V20x and CH32V30x ports.

## 2026-10-08 — Initialization

- Fixed a race between `start_fsm()` and concurrent event posting.
- Registration, removal and timer creation now reject calls before the
  first `start_fsm()`. The compiler checks the range of `FSM_TICK_FREQ_HZ`.

## 2026-09-30 — Timer handles

- Extended timer generation counters to 48 bits. `start_fsm()` invalidates
  existing handles and preserves the counters. The kernel retires a slot
  before its counter can wrap and make an old handle valid again.

## 2026-09-29 — Timer ownership

- Timer creation now rejects unregistered state machines.
- **API change.** Treat `fsm_timer_id_t` as an opaque handle. Check the
  result of timer creation with `fsm_timer_is_valid()`.

## 2026-09-28 — Time and event types

- **API change.** Use `fsm_time_t` for timestamps and `fsm_duration_t` for
  delays and periods. Replace `fsm_time_from_ms()` with `fsm_duration_from_ms()`.
- Callbacks now receive an `fsm_events_t` mask. Use `fsm_event_t` for a
  single event ID and `to_events_set()` to build a mask from it.

## 2026-08-27 — Uptime

- Added `port_uptime_usec()` to read uptime in microseconds.

## 2026-08-23 — Initial implementation

- Introduced the cooperative dispatcher, event masks, one-shot and periodic
  timers, and optional profiling.
