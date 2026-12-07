/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * State machine and event IDs for the POSIX docking game.
 */

#ifndef FSM_INSTANCE_H_
#define FSM_INSTANCE_H_

typedef enum
{
    FSM_DOCKING,
    FSM_STATION,
    FSM_LAST
} fsm_id_t;

typedef enum
{
    DOCKING_BRAKE,
    DOCKING_RESTART,
    DOCKING_TICK,
    STATION_TICK,
    DOCK_REQUEST,
    DOCK_ACCEPTED,
    DOCK_DENIED,
    FSM_EVENT_COUNT
} fsm_event_t;

#endif /* FSM_INSTANCE_H_ */
