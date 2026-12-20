/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdint.h>
#include <stdbool.h>

/* 32768 LF ticks/s and 16 MHz timer. Ratio HF/LF = 15625 / 32.
 * Positive means LF runs faster than expected relative to HF. */
static inline bool relative_ppm(uint32_t lf, uint32_t hf, int *ppm) {
    if (lf < 3 * 32768 || lf > 6 * 32768 || hf < 3 * 16000000 || hf > 6 * 16000000)
        return false;
    int64_t denominator = (int64_t)hf * 32;
    int64_t delta = (int64_t)lf * 15625 - denominator;
    *ppm = (delta * 1000000 + (delta < 0 ? -denominator : denominator) / 2) / denominator;
    return true;
}
