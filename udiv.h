/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Optional unsigned division for 32-bit targets. Compile udiv.c as C17.
 */

#ifndef UDIV_H_
#define UDIV_H_

#include <stdint.h>

typedef struct
{
    uint64_t quotient;
    uint32_t remainder;
} udiv_result_t;

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Return dividend / divisor and dividend % divisor for any uint64_t dividend.
 * The divisor must be nonzero and fit its parameter type before narrowing.
 * No initialization or shared state. Safe to call from both main code and an ISR.
 */
udiv_result_t divmod_u64_u16(uint64_t dividend, uint16_t divisor);
udiv_result_t divmod_u64_u32(uint64_t dividend, uint32_t divisor);

#ifdef __cplusplus
}
#endif

#endif /* UDIV_H_ */
