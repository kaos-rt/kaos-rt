# KAOS-RT

**English** · [Русский](README.ru.md)

[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE)
![Language: ISO C17](https://img.shields.io/badge/language-ISO%20C17-informational.svg)
![C++ API: C++17](https://img.shields.io/badge/C%2B%2B%20API-C%2B%2B17-2563eb)
[![MCU demos: Arm and RISC-V](https://img.shields.io/badge/MCU%20demos-Arm%20%26%20RISC--V-0f766e)](#examples)
[![Run locally: POSIX](https://img.shields.io/badge/Run%20locally-POSIX-6366f1)](example/posix/)

KAOS-RT is a lightweight cooperative kernel for single-core 32-bit
microcontrollers. It lets you build firmware as a set of finite state machines.
Each state machine receives a mask of pending events, performs a short step,
and returns its next state. State machines and timers use static memory and
are serviced in a fixed order.

The kernel is suitable for devices that work with sensors, interfaces, relays,
actuators, and communication protocols. Events trigger short steps in the
application logic.

## When to Choose KAOS-RT

KAOS-RT is designed for single-core, event-driven systems that use cooperative
scheduling. It fits applications that can express their work as short state
machine steps and need a clear execution order, static memory allocation, and
behavior that is easy to analyze.

## Key Features

- **Static memory.** The number of state machine and timer slots is set at build time.
- **Events.** Each state machine supports up to 32 event types. Repeated posts of the same pending event coalesce. `append_event()` can be called from an interrupt handler.
- **Timers.** One-shot and periodic timers post an event mask when they expire.
- **Dispatcher.** State machines are serviced in ascending ID order.
- **Platform interface.** The kernel includes a [POSIX port](example/posix/README.md#posix-port). The hardware demos provide their own ports.

## Getting Started

1. Add `fsm.c`, `fsm.h`, `fsm_config.h`, and the port for your platform to your project.
2. Set the hardware time source frequency in your board configuration if the selected port requires it.
3. Define your application's `fsm_id_t` and `fsm_event_t` in `fsm_instance.h`.
4. Initialize the platform and call `start_fsm()`.
5. Register your state machine callbacks with `set_fsm()`.
6. Call `main_fsm()` from `main()`.

### Examples

- [STM32F407 demo](https://github.com/kaos-rt/kaos-rt-demo-stm32f407) — STM32CubeMX, HAL, and VS Code. Periodic uptime output over RTT or USART1 with DMA.
- [CH32V203C8T6 demo](https://github.com/kaos-rt/kaos-rt-demo-ch32v203c8) — MounRiver Studio 2. Periodic uptime output over SDI or USART1 with DMA.
- [Docking (POSIX)](example/posix/README.md) — terminal game with two state machines and two timers.

## Repository Layout

| File or directory | Purpose |
|---|---|
| `fsm.c`, `fsm.h` | Kernel and public API. |
| `fsm_config.h` | Kernel build configuration. |
| [`udiv.c`](udiv.c), [`udiv.h`](udiv.h) | Optional unsigned 64/16 and 64/32 division with remainder. |
| [`modules/`](modules/README.md) | Optional modules. |
| `example/posix/` | POSIX port and runnable example for a PC. |
| `docs/` | Kernel contract and porting guide. |

## Documentation

- [KAOS-RT contract](docs/KAOS-RT-CONTRACT.md)
- [Porting guide](docs/PORTING.md)
- [Contributing guide](CONTRIBUTING.md)

Integrators are responsible for validating
KAOS-RT in the target product and meeting their project's requirements.

## License

KAOS-RT is distributed under the [Apache License 2.0](LICENSE).
