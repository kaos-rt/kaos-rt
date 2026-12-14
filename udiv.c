/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * Exact unsigned quotient and remainder without 64-bit division.
 */

#include "udiv.h"

#if defined(__ARM_ARCH_6M__) || (defined(__riscv) && (__riscv_xlen == 32) && !defined(__riscv_div))

/* Share one shift-and-subtract loop on cores without a hardware divider. */
udiv_result_t divmod_u64_u32(uint64_t dividend, uint32_t divisor)
{
    uint32_t high = (uint32_t)(dividend >> 32);
    uint32_t low = (uint32_t)dividend;
    uint32_t remainder = 0U;

    for (uint32_t i = 0U; i < 64U; ++i)
    {
        /* Keep bit 32 of the shifted remainder until the subtraction. */
        const uint32_t carry = remainder >> 31;
        remainder = (remainder << 1) | (high >> 31);
        high = (high << 1) | (low >> 31);
        low <<= 1;

        if ((carry != 0U) || (remainder >= divisor))
        {
            /* Unsigned subtraction consumes the carry modulo 2^32. */
            remainder -= divisor;
            ++low;
        }
    }

    return (udiv_result_t){ .quotient = ((uint64_t)high << 32) | low, .remainder = remainder };
}

udiv_result_t divmod_u64_u16(uint64_t dividend, uint16_t divisor)
{
    return divmod_u64_u32(dividend, divisor);
}

#else

udiv_result_t divmod_u64_u16(uint64_t dividend, uint16_t divisor)
{
    const uint32_t high = (uint32_t)(dividend >> 32);
    const uint32_t low = (uint32_t)dividend;

    /*
     * Carry the remainder (< divisor) into the next 16-bit digit.
     * The partial dividend is at most divisor * 65536 - 1 <= 0xFFFEFFFF,
     * so each new quotient digit fits in 16 bits.
     */
    const uint32_t mid = ((high % divisor) << 16) | (low >> 16);
    const uint32_t last = ((mid % divisor) << 16) | (low & UINT32_C(0xFFFF));

    const uint32_t quotient_low = ((mid / divisor) << 16) | (last / divisor);
    const uint64_t quotient = ((uint64_t)(high / divisor) << 32) | quotient_low;
    const uint32_t remainder = (uint32_t)(dividend - quotient * divisor);
    return (udiv_result_t){ .quotient = quotient, .remainder = remainder };
}

#if (defined(__GNUC__) || defined(__clang__)) && (defined(__ARM_FEATURE_CLZ) || defined(__riscv_zbb))
#define UDIV_USE_CLZ 1
#else
#define UDIV_USE_CLZ 0
#endif

udiv_result_t divmod_u64_u32(uint64_t dividend, uint32_t divisor)
{
    const uint32_t high = (uint32_t)(dividend >> 32);
    const uint32_t quotient_high = high / divisor;
    const uint64_t tail = ((uint64_t)(high % divisor) << 32) | (uint32_t)dividend;

    /*
     * Set the top bit of d. Scaling the tail is safe since tail < divisor * 2^32.
     * Without a hardware CLZ, use the largest multiple that fits in a word.
     */
#if UDIV_USE_CLZ
    const uint32_t shift = (uint32_t)__builtin_clz(divisor);
    const uint32_t scale = UINT32_C(1) << shift;
#else
    const uint32_t scale = UINT32_MAX / divisor;
#endif
    const uint32_t d = divisor * scale;
    const uint64_t scaled = tail * scale;
    uint32_t remainder = (uint32_t)(scaled >> 32);
    uint32_t low = (uint32_t)scaled;

    for (uint32_t i = 0U; i < 2U; ++i)
    {
        /*
         * Using the leading half of d overestimates the quotient digit by at most two.
         * The estimate is at most 65537, so right fits even for a low half of 65535.
         */
        uint32_t digit = remainder / (d >> 16);
        const uint32_t left = ((remainder % (d >> 16)) << 16) | (low >> 16);
        const uint32_t right = digit * (d & UINT32_C(0xFFFF));

        if (right > left)
        {
            uint32_t excess = right - left;
            --digit;
            if (excess > d)
            {
                --digit;
                excess -= d;
            }
            remainder = d - excess;
        }
        else
        {
            remainder = left - right;
        }

        /* Replace the consumed input digit with the corrected quotient digit. */
        low = (low << 16) | digit;
    }

    const uint64_t quotient = ((uint64_t)quotient_high << 32) | low;
#if UDIV_USE_CLZ
    remainder >>= shift;
#else
    /* Recover the original remainder without another division by scale. */
    remainder = (uint32_t)(dividend - quotient * divisor);
#endif
    return (udiv_result_t){ .quotient = quotient, .remainder = remainder };
}

#endif
