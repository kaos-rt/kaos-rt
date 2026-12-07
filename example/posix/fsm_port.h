/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * KAOS-RT: POSIX port for host applications.
 *
 * Logical time source: CLOCK_MONOTONIC.
 * Critical sections: pthread_mutex_t.
 * Platform dependencies: POSIX.1-2008 and pthread.
 */

#ifndef FSM_PORT_H_
#define FSM_PORT_H_

#include <stdint.h>

#define FSM_PORT_EVENT_POLL_REQUIRES_IRQ_LOCK  1

#if defined(__clang__) || defined(__GNUC__)
#define FSM_PORT_WEAK __attribute__((weak))
#else
#define FSM_PORT_WEAK
#endif

typedef uint32_t fsm_irq_state_t;
typedef uint32_t fsm_profile_tick_t;

#ifdef __cplusplus
extern "C" {
#endif

void fsm_port_time_init(void);
fsm_time_t fsm_port_time_now(void);
uint64_t port_uptime_usec(void);
void fsm_port_profile_init(void);
fsm_profile_tick_t fsm_port_profile_now(void);
fsm_irq_state_t fsm_port_irq_save(void);
void fsm_port_irq_restore(fsm_irq_state_t state);

#ifdef __cplusplus
}
#endif

#endif /* FSM_PORT_H_ */
