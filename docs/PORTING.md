# Porting KAOS-RT to a New Platform

**English** · [Русский](PORTING.ru.md)

A port connects the kernel to the microcontroller architecture. The
application supplies its own logic and uses the same public KAOS-RT API across
ports.

## Port Files and Interface

Keep the port in the application or in a separate port repository. A minimal
port provides `fsm_port.h`. Add `fsm_port.c` if the implementation needs code
with external linkage. The kernel repository includes the [POSIX port](../example/posix/README.md#posix-port)
as a reference.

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

## C++ integration

Compile `fsm.c` and the port's `.c` files as C17 and include `fsm.h` directly
in C++17 application code. Use the same port, `fsm_instance.h`, configuration
defines, and target ABI when compiling both languages. Define callbacks and
an application override of `fsm_loop_service()` with C linkage. Keep C++
exceptions within C++ code. Use `-std=gnu17` for C files if your SDK headers
require GNU C extensions, as some WCH SDK versions do.

In a custom port, keep headers included by `fsm.h` usable in both languages.
Use `FSM_STATIC_ASSERT` for shared compile-time checks and declare functions
implemented in C with C linkage.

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

### Converting a 64-bit counter

On 32-bit targets, [`udiv.c`](../udiv.c) can save Flash by avoiding runtime
helpers for 64-bit division. Compile it as C17 and include [`udiv.h`](../udiv.h)
only if the port needs it. The header also supports C++17.

Use `divmod_u64_u16()` for divisors in `1..UINT16_MAX` and `divmod_u64_u32()`
for divisors in `1..UINT32_MAX`. Check the range before narrowing the divisor.

For a 96 MHz counter and a 100 kHz logical clock, take one consistent
`uint64_t` snapshot named `counter`.

```c
const uint32_t logical_ticks = (uint32_t)divmod_u64_u16(counter, 960U).quotient;
const uint64_t uptime_us = divmod_u64_u16(counter, 96U).quotient;
const udiv_result_t elapsed = divmod_u64_u32(counter, 96000000U);
const uint64_t uptime_s = elapsed.quotient;
const uint32_t subsecond_counts = elapsed.remainder;
```

`logical_ticks` wraps modulo 2³². If only whole seconds are needed, use
`divmod_u64_u16(counter >> 11, 46875U).quotient` to keep just the 64/16
function. Since `96000000 = 2048 × 46875`, the quotient is unchanged.
The remainder then refers to the shifted counter.

For a configurable tick rate, replace `960U` with `COUNTS_PER_TICK`. Check
the ratio before narrowing it. Here `COUNTER_HZ` is the board's counter frequency.

```c
#define COUNTS_PER_TICK (COUNTER_HZ / FSM_TICK_FREQ_HZ)

_Static_assert((FSM_TICK_FREQ_HZ > 0U) &&
               ((COUNTER_HZ % FSM_TICK_FREQ_HZ) == 0U) &&
               (COUNTS_PER_TICK >= 1U) && (COUNTS_PER_TICK <= UINT16_MAX),
               "Counts per tick must be an integer in 1..65535");
```

Both functions round down. Use `fsm_duration_from_units()` for durations. It rounds up,
checks for overflow and accepts a 32-bit divisor such as `1000000U` for microseconds.

## Critical Section

`fsm_port_irq_save()` saves the interrupt enable state and enters a critical
section. `fsm_port_irq_restore()` restores the exact saved state. Nested calls
must preserve the outer critical section.

The port must ensure that posting an event from an interrupt is atomic with
respect to the dispatcher's capture of the pending event mask. If polling the
mask without a lock is unsafe on the platform, set
`FSM_PORT_EVENT_POLL_REQUIRES_IRQ_LOCK` to `1`.

A port may select `FSM_PORT_ATOMIC_EVENTS=1` when the required aligned
32-bit atomic operations use native instructions
without software retries or library calls on aligned words in normal RAM.
Use `FSM_PORT_ATOMIC_EVENTS=0` to select the IRQ-masked implementation. Posting and capturing use
release/acquire ordering. In the atomic mode, profiling increments the
32-bit event counters with relaxed atomic add operations. The port must
provide these operations without software retries or library calls. Taking
a profiling snapshot, resetting the counters, and changing the FSM table
still use critical sections.

The kernel checks the selected C atomics with `__atomic_always_lock_free()` by
default. A port with a verified narrower set of native word operations may
provide `FSM_PORT_ATOMIC_EVENTS_CHECK` as a compile-time expression instead.

A port may define `FSM_PORT_HAS_SINGLE_EVENT_POST` and provide a
`static inline void fsm_port_post_single_event(volatile uint32_t *pending, uint32_t event)`
to post one validated event. The port can use `FSM_PORT_EVENT_TABLE_ATTR` to
place the FSM table in the required memory. Enable this hook only in
configurations where it preserves the event and profiling contracts.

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
