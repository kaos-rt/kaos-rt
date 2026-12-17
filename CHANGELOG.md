# Changelog

## December 2026

- **Timers.** `add_periodical_timer_after()` sets the initial delay independently
  of the period. `add_timers()` starts one-shot and periodic timers together
  from a single clock reading. If any row fails, no timers are created.
- **Timer overhead.** The dispatcher skips full scans between scheduled checks.
  Static RAM usage increases by 8 bytes for 1–32 slots and 4 bytes per additional
  block of up to 32 slots.
- **Breaking change.** The new [ring buffer and queue](modules/README.md) use
  `fsm_` instead of `kaos_`. Update file names, types and function calls.
- **Ports.** The POSIX port moved to [the Docking example](example/posix/).
  Hardware ports now ship with the [STM32F407](https://github.com/kaos-rt/kaos-rt-demo-stm32f407)
  and [CH32V203](https://github.com/kaos-rt/kaos-rt-demo-ch32v203c8) demos.
- **Events.** CH32 ports support atomic event updates. STM32F407 supports
  single-event posting via bit-band. Fixed IRQ state restoration on CH32.
- **[C++17](docs/PORTING.md#c-integration).** Include `fsm.h` directly in C++.
  Compile `fsm.c` as C17.
- **[Unsigned division](udiv.h).** Added 64/16-bit and 64/32-bit division
  with remainder.

## October 2026

- Fixed a race between `start_fsm()` and event posting. Call `start_fsm()`
  before registering or removing state machines or creating timers.

## September 2026

- **Breaking changes.** Use `fsm_time_t` for timestamps and `fsm_duration_t`
  for durations. Replace `fsm_time_from_ms()` with `fsm_duration_from_ms()`.
  Callbacks receive an `fsm_events_t` mask. Convert an event ID with `to_events_set()`.
- **Timers.** Timers require a registered state machine. Use `fsm_timer_is_valid()`
  to check whether creation succeeded. Stale handles cannot affect new timers,
  even after a kernel restart.
- **Uptime.** Ports can expose microsecond uptime through `port_uptime_usec()`.

## August 2026

- Initial kernel with cooperative dispatch, event masks, one-shot and periodic
  timers, and optional profiling.
