/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * KAOS-RT docking game for a POSIX terminal.
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <inttypes.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#include "fsm.h"

enum
{
    DOCKING_FLIGHT,
    DOCKING_WAITING,
    DOCKING_DOCKED,
    DOCKING_DENIED,
    DOCKING_TOO_FAST,
    DOCKING_STOPPED,
};

enum
{
    STATION_CLOSED,
    STATION_OPEN,
};

enum
{
    TRACK_WIDTH = 32,
    START_DISTANCE = 40 * 4, /* Quarter metres. */
    MAX_DOCKING_SPEED = 2,
    STATION_WINDOW_SECONDS = 4,
    INPUT_WAIT_MS = 50,
};

typedef struct
{
    uint32_t distance;
    uint32_t speed;
    uint32_t fuel;
} flight_t;

static const flight_t initial_flight = { .distance = START_DISTANCE, .speed = 8U, .fuel = 8U };
static flight_t flight;
static uint32_t station_seconds = STATION_WINDOW_SECONDS;
static bool redraw;
static struct termios saved_terminal;
static volatile sig_atomic_t quit_requested;

static int setup_terminal(void);
static void restore_terminal(void);
static void request_quit(int signal_number);
static void draw_game(void);
static uint32_t docking_fsm(uint32_t state, fsm_events_t events);
static uint32_t station_fsm(uint32_t state, fsm_events_t events);

int main(void)
{
    if (setup_terminal() == -1)
    {
        return EXIT_FAILURE;
    }

    flight = initial_flight;
    redraw = true;

    start_fsm();
    (void)set_fsm(FSM_DOCKING, docking_fsm);
    (void)set_fsm(FSM_STATION, station_fsm);
    (void)add_periodical_timer(FSM_DOCKING, fsm_duration_from_ms(250U), to_events_set(DOCKING_TICK));
    (void)add_periodical_timer(FSM_STATION, fsm_duration_from_ms(1000U), to_events_set(STATION_TICK));
    main_fsm();

    return EXIT_SUCCESS;
}

static int setup_terminal(void)
{
    if (tcgetattr(STDIN_FILENO, &saved_terminal) == -1)
    {
        fputs("Run this game in an interactive terminal.\n", stderr);
        return -1;
    }

    struct sigaction action = { .sa_handler = request_quit };
    (void)sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) == -1 || sigaction(SIGTERM, &action, NULL) == -1)
    {
        perror("sigaction");
        return -1;
    }

    if (atexit(restore_terminal) != 0)
    {
        fputs("Could not register terminal cleanup.\n", stderr);
        return -1;
    }

    struct termios terminal = saved_terminal;
    terminal.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
    terminal.c_cc[VMIN] = 1;
    terminal.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &terminal) == -1)
    {
        perror("tcsetattr");
        return -1;
    }

    return 0;
}

static void restore_terminal(void)
{
    (void)tcsetattr(STDIN_FILENO, TCSANOW, &saved_terminal);
}

static void request_quit(int signal_number)
{
    (void)signal_number;
    quit_requested = 1;
}

void fsm_loop_service(void)
{
    if (quit_requested != 0)
    {
        exit(EXIT_SUCCESS);
    }

    if (redraw)
    {
        draw_game();
        redraw = false;
    }

    /* Yield briefly while waiting for a key or the next timer tick. */
    struct pollfd input = { .fd = STDIN_FILENO, .events = POLLIN };
    const int ready = poll(&input, 1, INPUT_WAIT_MS);
    if (ready == 0)
    {
        return;
    }

    char key;
    const ssize_t count = ready > 0 ? read(STDIN_FILENO, &key, sizeof(key)) : -1;
    if (count == 0)
    {
        exit(EXIT_SUCCESS);
    }
    if (count == -1)
    {
        if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
        {
            return;
        }
        perror("stdin");
        exit(EXIT_FAILURE);
    }

    switch (key)
    {
        case ' ':
            (void)append_event(FSM_DOCKING, DOCKING_BRAKE);
            break;
        case 'r':
        case 'R':
            (void)append_event(FSM_DOCKING, DOCKING_RESTART);
            break;
        case 'q':
        case 'Q':
            exit(EXIT_SUCCESS);
        default:
            break;
    }
}

static uint32_t docking_fsm(uint32_t state, fsm_events_t events)
{
    if (have_event(events, DOCKING_RESTART) != 0U)
    {
        flight = initial_flight;
        redraw = true;
        return DOCKING_FLIGHT;
    }
    if (state == DOCKING_WAITING)
    {
        if (have_event(events, DOCK_ACCEPTED) != 0U)
        {
            redraw = true;
            return DOCKING_DOCKED;
        }
        if (have_event(events, DOCK_DENIED) != 0U)
        {
            redraw = true;
            return DOCKING_DENIED;
        }
    }
    if (state != DOCKING_FLIGHT)
    {
        return state;
    }

    if (have_event(events, DOCKING_BRAKE) != 0U && flight.fuel > 0U)
    {
        --flight.fuel;
        --flight.speed;
        redraw = true;
        if (flight.speed == 0U)
        {
            return DOCKING_STOPPED;
        }
    }

    if (have_event(events, DOCKING_TICK) != 0U)
    {
        /* At a 250 ms tick, 1 m/s moves the capsule by one quarter metre. */
        redraw = true;
        if (flight.distance <= flight.speed)
        {
            flight.distance = 0U;
            if (flight.speed > MAX_DOCKING_SPEED)
            {
                return DOCKING_TOO_FAST;
            }
            (void)append_event(FSM_STATION, DOCK_REQUEST);
            return DOCKING_WAITING;
        }
        flight.distance -= flight.speed;
    }

    return state;
}

static uint32_t station_fsm(uint32_t state, fsm_events_t events)
{
    if (have_event(events, STATION_TICK) != 0U)
    {
        --station_seconds;
        if (station_seconds == 0U)
        {
            station_seconds = STATION_WINDOW_SECONDS;
            state = state == STATION_CLOSED ? STATION_OPEN : STATION_CLOSED;
        }
        redraw = true;
    }
    if (have_event(events, DOCK_REQUEST) != 0U)
    {
        /* Use the new window if its timer tick arrives with the request. */
        (void)append_event(FSM_DOCKING, state == STATION_OPEN ? DOCK_ACCEPTED : DOCK_DENIED);
    }

    return state;
}

static void draw_game(void)
{
    uint32_t state = DOCKING_FLIGHT;
    (void)get_fsm_state(FSM_DOCKING, &state);
    uint32_t station_state = STATION_CLOSED;
    (void)get_fsm_state(FSM_STATION, &station_state);

    char track[TRACK_WIDTH + 2];
    memset(track, '-', sizeof(track) - 1U);
    const uint32_t position = TRACK_WIDTH * (START_DISTANCE - flight.distance) / START_DISTANCE;
    track[position] = '>';
    track[sizeof(track) - 1U] = '\0';

    printf("\x1b[H\x1b[JDocking\n\n");
    printf("%s[ STATION ]\n", track);
    printf("Distance: %" PRIu32 ".%02" PRIu32 " m | Speed: %" PRIu32 " m/s | Fuel: %" PRIu32 "\n",
           flight.distance / 4U, (flight.distance % 4U) * 25U, flight.speed, flight.fuel);
    printf("Docking window: %s (%" PRIu32 " s until %s)\n",
           station_state == STATION_OPEN ? "OPEN" : "CLOSED", station_seconds,
           station_state == STATION_OPEN ? "closing" : "opening");
    puts("\nSpace: brake   R: restart   Q: quit");

    switch (state)
    {
        case DOCKING_WAITING:
            puts("Waiting for station clearance.");
            break;
        case DOCKING_DOCKED:
            puts("Docked!");
            break;
        case DOCKING_DENIED:
            puts("Docking denied. The window was closed.");
            break;
        case DOCKING_TOO_FAST:
            puts("Approach too fast.");
            break;
        case DOCKING_STOPPED:
            puts("Stopped short.");
            break;
        default:
            printf("Dock at %u m/s or less while the window is open.\n", (unsigned int)MAX_DOCKING_SPEED);
            break;
    }

    (void)fflush(stdout);
}
