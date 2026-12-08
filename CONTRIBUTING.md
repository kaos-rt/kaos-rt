# Contributing to KAOS-RT

**English** · [Русский](CONTRIBUTING.ru.md)

KAOS-RT aims to be a lightweight kernel that is easy to understand. A good
change makes the system more useful while keeping its execution model simple
and making important conditions clear to users.

Read the [kernel contract](docs/KAOS-RT-CONTRACT.md) before changing the kernel.
For changes to the public API or to event, timer, or state machine lifecycle
semantics, first describe the proposed use case in an issue discussion.

## What to Submit

- A fix with a reproducible description of the problem.
- A minimal example of a practical use case.
- A documentation clarification that removes ambiguity.
- A small kernel improvement with a clear rationale and a way to verify it.

Submit functional changes, refactoring, and bulk formatting in separate
requests.

## Kernel Boundaries

The kernel uses static allocation, cooperative execution, and a fixed order of
state machine service. Changes to `fsm.c` and `fsm.h` must preserve these
properties and keep platform dependencies, hidden dynamic allocation, extra
threads of execution, and blocking waits out of the kernel.

A state machine callback and `fsm_loop_service()` each perform a bounded step
of work. Changes to the public API require a corresponding contract update and
a suitable example.

## New or Updated Hardware Ports

Hardware ports live in separate demo repositories. Submit port changes in the
demo repository for the target platform. [List of examples](README.md#examples)

Describe the port in the demo README or the pull request description.

- The exact microcontroller model or supported family.
- The compiler and any required language extensions.
- The logical tick source and its counter width.
- The mechanism used to implement the critical section.
- The board configuration parameter for the time source frequency.
- Known limitations and how to verify the port on the target platform.

The hardware time source frequency belongs to the board's clock configuration.
The port must leave it without a default. See the [porting guide](docs/PORTING.md).

## Checks Before Submitting

Include the following in the pull request description:

- The purpose of the change and the affected files.
- The build configuration.
- The checks you ran and their results.
- The target platform for port or example changes.

Verify changes to the kernel, events, or timers in an application scenario.
Verify port changes on the corresponding target platform when it is available.

`KAOS_STRICT_WARNINGS` enables strict compiler diagnostics by default for the
POSIX build.

## Documentation and License

Keep the README brief. Describe kernel requirements in the contract and
platform-specific limitations alongside the relevant port. Add a code comment
when it explains a non-obvious decision, an API precondition, or a hardware
constraint.

By submitting a contribution, you confirm that you have the right to
contribute it under the Apache License 2.0. Include third-party code only when
its license is compatible and all required notices are present.
