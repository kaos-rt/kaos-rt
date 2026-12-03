# STM32F407 port

**English** · [Русский](README.ru.md)

TIM2 provides a free-running 32-bit time base at 1 MHz for both microsecond
uptime and KAOS-RT timer ticks. Before using this port on another STM32F4
device, check the register addresses, TIM2 availability and counter width,
and the clock tree.

## Integration

Add `fsm.c` and `port/stm32f407/fsm_port.c` to your sources. Add the KAOS-RT
root, `port/stm32f407/`, and the directory containing the application's
`stm32f407_min.h` to the include path. That header must define `RCC`, `TIM2`,
`RCC_APB1ENR_TIM2EN`, `TIM_CR1_CEN`, and `TIM_EGR_UG`. A minimal header is
available in [the example's include directory](../../example/stm32f407-black-board/Inc/).

Set the actual TIM2 input clock in the board's build configuration before
including `fsm.h`.

```c
#define FSM_TIMER_CLOCK_HZ  UINT32_C(16000000)
```

Use the APB1 timer clock. With an APB1 prescaler of 1, it is `PCLK1`. With a
higher prescaler, it is `2 × PCLK1`. The frequency must be a multiple of
1 MHz, and the calculated prescaler setting must fit in the TIM2 16-bit
prescaler register. `FSM_TICK_FREQ_HZ` must divide 1 MHz exactly and be at
most 1 MHz. The port checks these constraints at compile time.

`start_fsm()` configures TIM2 and starts it at 1 MHz. The overflow IRQ extends
the hardware counter to 64 bits. `port_uptime_usec()` returns that count in
microseconds, and `fsm_port_time_now()` converts it to KAOS-RT ticks. Reserve
TIM2 and its IRQ for this port.

Call `port_uptime_usec()` from the main execution context, including FSM
callbacks. An IRQ, NMI, or HardFault handler could preempt the TIM2 handler
and observe an inconsistent overflow flag and high word. In the main
context, a short critical section protects the snapshot. The overflow IRQ
must be serviced within one full counter cycle, about 71.6 minutes at 1 MHz.
The peripheral cannot distinguish multiple unserviced overflows.

Route the TIM2 interrupt to the port's `TIM2_IRQHandler` in the vector table.
Set its priority before calling `start_fsm()`. The board configuration owns
that priority.

## Critical sections and profiling

The port uses `PRIMASK` to briefly mask all maskable interrupts, then
restores the saved state. `append_event()` is the only public KAOS-RT
function that may be called from an IRQ.

With `FSM_PROFILE_ENABLE` enabled, the port measures elapsed core cycles
using DWT `CYCCNT`. Use these readings for diagnostics and verify timing
requirements on the target board.

A complete minimal project is available for the
[STM32F407ZET6 Black Board](../../example/stm32f407-black-board/).

### Posting a single event through bit-band

Define `FSM_PORT_BITBAND_EVENTS=1` when building the kernel for STM32F407.
In the Black Board example, set the CMake option `KAOS_BITBAND_EVENTS=ON`.
With profiling disabled, `append_event()` sets one bit in an SRAM1 or SRAM2
event mask with a single 32-bit write to its bit-band alias address, without
masking interrupts.

The linker places the FSM table from `.bss.kaos_events` inside the zeroed
`.bss` and checks that the entire table lies in the range from
`0x20000000` inclusive to `0x20020000` exclusive. In a custom linker script,
copy the placement rule, the `ASSERT`, and the definition of
`__kaos_bitband_alias_base` from the
[example linker script](../../example/stm32f407-black-board/stm32f407xe_flash.ld).
The startup code must zero this section along with the rest of `.bss`.

With profiling enabled, posting a single event uses a critical section.
Taking and clearing the entire event mask always runs in one critical section.
