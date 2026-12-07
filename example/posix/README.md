# Docking — a KAOS-RT POSIX example

**English** · [Русский](README.ru.md)

Pilot a capsule to the station. Each press of **Space** reduces speed by
1 m/s and uses one unit of fuel. Reach the station at 2 m/s or less while the
docking window is open. The station starts closed and switches between open
and closed every four seconds.

```text
Docking

------------------------->-------[ STATION ]
Distance: 8.00 m | Speed: 2 m/s | Fuel: 2
Docking window: OPEN (4 s until closing)

Space: brake   R: restart   Q: quit
Dock at 2 m/s or less while the window is open.
```

## Build and run

Run these commands from the repository root in a terminal.

```sh
cmake -S example/posix -B build/posix
cmake --build build/posix
./build/posix/kaos_posix_example
```

Press **Space** to brake, **R** to restart the capsule or **Q** to quit. Watch the
station countdown while you play. Press **R** and the countdown keeps going.

## How it works

- The capsule advances every 250 ms. At the station, if its speed is low enough,
  it sends `DOCK_REQUEST` and waits for the reply.
- The station counts down on its own one-second timer. It replies with
  `DOCK_ACCEPTED` or `DOCK_DENIED` according to its window. If the window changes
  on the same pass as the request, the station uses the new state.

`fsm_loop_service()` redraws only when the screen changes and waits for a key
with `poll()` for up to 50 ms. Each key can wake it immediately. The KAOS-RT
dispatcher runs both timers and state machines in the same thread.

## POSIX port

Use this port to develop application logic and integrate KAOS-RT with other
POSIX code on a host computer.

The port reads `CLOCK_MONOTONIC` and calculates logical ticks at
`FSM_TICK_FREQ_HZ`. `port_uptime_usec()` returns the microseconds elapsed
since `fsm_port_time_init()`. Critical sections use `pthread_mutex_t`.

A producer thread can model a peripheral interrupt when reusing the port. `append_event()` is the
only KAOS-RT API it may call. Keep KAOS-RT API calls out of POSIX signal
handlers because taking a mutex is unsafe in an asynchronous signal handler.

To reuse the port, add `fsm_port.c` to your build and put `example/posix/`
after your application's include directory in the header search path. The
port requires POSIX.1-2008 and the `pthread` library.
