# Porting KAOS-RT to a New Platform

**English** · [Русский](PORTING.ru.md)

A port connects the kernel to the microcontroller architecture. The
application supplies its own logic and uses the same public KAOS-RT API across
ports.

## Port Files and Interface

Place the port in `port/<mcu_family>/`. A minimal port provides `fsm_port.h`.
Add `fsm_port.c` in the same directory if the implementation needs code with
external linkage.

The port header defines:

- `fsm_irq_state_t` and `fsm_profile_tick_t`
- `fsm_port_time_init()` and `fsm_port_time_now()`
- `fsm_port_irq_save()` and `fsm_port_irq_restore()`
- `fsm_port_profile_init()` and `fsm_port_profile_now()`
- `FSM_PORT_WEAK`
- `FSM_PORT_EVENT_POLL_REQUIRES_IRQ_LOCK`

The kernel declares `fsm_time_t` and `fsm_duration_t` before including
`fsm_port.h`. The port returns `fsm_time_t`, and application code specifies
intervals using `fsm_duration_t`.

## Time

`fsm_port_time_now()` returns the low 32 bits of a monotonic logical tick
counter. `FSM_TICK_FREQ_HZ` sets the tick rate. The selected time source must
run continuously after `fsm_port_time_init()`.

The hardware time source frequency depends on the microcontroller and clock
tree. Set it in the board configuration or build settings. The port must leave
it without a default.

For a hardware timer, the port checks its frequency, prescaler width, and
free-running mode at compile time. Timer servicing in KAOS-RT runs in the
dispatcher and does not use a hardware timer callback.

If the port extends a counter in an overflow interrupt, document the allowed
uptime calling contexts, the order of reads of the low word and overflow flag,
the maximum interrupt latency, and what happens when `start_fsm()` is called
again. The interval for which interrupts are masked must be shorter
than one full hardware counter period. The physical uptime scale is independent of `FSM_TICK_FREQ_HZ`. If
logical time and uptime share a source, the conversion must preserve
monotonicity and `fsm_time_t` wraparound arithmetic.

## Critical Section

`fsm_port_irq_save()` saves the interrupt enable state and enters a critical
section. `fsm_port_irq_restore()` restores the exact saved state. Nested calls
must preserve the outer critical section.

The port must ensure that posting an event from an interrupt is atomic with
respect to the dispatcher's capture of the pending event mask. If polling the
mask without a lock is unsafe on the platform, set
`FSM_PORT_EVENT_POLL_REQUIRES_IRQ_LOCK` to `1`.

The CH32V20x and CH32V30x ports select `FSM_PORT_ATOMIC_EVENTS=1` when
the target has the full RISC-V A extension. A port may select this option only
when its C atomics emit native operations without software retries or library
calls on aligned words in normal RAM. Use `FSM_PORT_ATOMIC_EVENTS=0` to
select the IRQ-masked implementation. Posting and capturing use
release/acquire ordering. Profiling still masks IRQs when updating the
event counters. Changes to the FSM table still use critical sections.

## Profiling

The profiling functions return monotonic ticks from a suitable hardware or
system counter. They are required when `FSM_PROFILE_ENABLE == 1`. In a release
build with `FSM_PROFILE_ENABLE == 0`, they have no effect on application
behavior.

## Weak Function

`FSM_PORT_WEAK` expands to the compiler's weak symbol attribute. It marks the
default empty implementation of `fsm_loop_service()` so application code can
override it.

## Verifying a New Port

Before using a port in a product, verify:

1. Time source startup and monotonicity.
2. Preservation of interrupt state across nested critical sections.
3. Event posting from a real interrupt handler.
4. Creation and expiry of both one-shot and periodic timers.
5. Agreement between the timer frequency and the board's clock configuration.

Name the port directory after the supported microcontroller or family.
For example, `stm32f407` identifies a port specifically for STM32F407.
