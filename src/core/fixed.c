#include "fixed.h"

/* 257-entry quarter-wave sine LUT in Q16.16 (0..90 degrees inclusive) */
static const int32_t g_sin_q16_lut[257] = {
        0,   402,   804,  1206,  1608,  2010,  2412,  2814,
     3216,  3617,  4019,  4420,  4821,  5222,  5623,  6023,
     6424,  6824,  7224,  7623,  8022,  8421,  8820,  9218,
     9616, 10014, 10411, 10808, 11204, 11600, 11996, 12391,
    12785, 13180, 13573, 13966, 14359, 14751, 15143, 15534,
    15924, 16314, 16703, 17091, 17479, 17867, 18253, 18639,
    19024, 19409, 19792, 20175, 20557, 20939, 21320, 21699,
    22078, 22457, 22834, 23210, 23586, 23961, 24335, 24708,
    25080, 25451, 25821, 26190, 26558, 26925, 27291, 27656,
    28020, 28383, 28745, 29106, 29466, 29824, 30182, 30538,
    30893, 31248, 31600, 31952, 32303, 32652, 33000, 33347,
    33692, 34037, 34380, 34721, 35062, 35401, 35738, 36075,
    36410, 36744, 37076, 37407, 37736, 38064, 38391, 38716,
    39040, 39362, 39683, 40002, 40320, 40636, 40951, 41264,
    41576, 41886, 42194, 42501, 42806, 43110, 43412, 43713,
    44011, 44308, 44604, 44898, 45190, 45480, 45769, 46056,
    46341, 46624, 46906, 47186, 47464, 47741, 48015, 48288,
    48559, 48828, 49095, 49361, 49624, 49886, 50146, 50404,
    50660, 50914, 51166, 51417, 51665, 51911, 52156, 52398,
    52639, 52878, 53114, 53349, 53581, 53812, 54040, 54267,
    54491, 54714, 54934, 55152, 55368, 55582, 55794, 56004,
    56212, 56418, 56621, 56823, 57022, 57219, 57414, 57607,
    57798, 57986, 58172, 58356, 58538, 58718, 58896, 59071,
    59244, 59415, 59583, 59750, 59914, 60075, 60235, 60392,
    60547, 60700, 60851, 60999, 61145, 61288, 61429, 61568,
    61705, 61839, 61971, 62101, 62228, 62353, 62476, 62596,
    62714, 62830, 62943, 63054, 63162, 63268, 63372, 63473,
    63572, 63668, 63763, 63854, 63944, 64031, 64115, 64197,
    64277, 64354, 64429, 64501, 64571, 64639, 64704, 64766,
    64827, 64884, 64940, 64993, 65043, 65091, 65137, 65180,
    65220, 65259, 65294, 65328, 65358, 65387, 65413, 65436,
    65457, 65476, 65492, 65505, 65516, 65525, 65531, 65535,
    65536
};

fx16_t fx_mul(fx16_t a, fx16_t b) {
#ifdef RM_SGDK_BUILD
    bool neg = ((a ^ b) < 0);
    uint32_t ua = (a < 0) ? (uint32_t)(-(a + 1)) + 1u : (uint32_t)a;
    uint32_t ub = (b < 0) ? (uint32_t)(-(b + 1)) + 1u : (uint32_t)b;
    uint16_t ah = (uint16_t)(ua >> 16);
    uint16_t al = (uint16_t)(ua & 0xFFFFu);
    uint16_t bh = (uint16_t)(ub >> 16);
    uint16_t bl = (uint16_t)(ub & 0xFFFFu);

    uint32_t hh = (uint32_t)ah * (uint32_t)bh;
    if (hh >= 0x8000u) {
        return neg ? FX_MIN : FX_MAX;
    }
    uint32_t hl = (uint32_t)ah * (uint32_t)bl;
    uint32_t lh = (uint32_t)al * (uint32_t)bh;
    uint32_t ll = ((uint32_t)al * (uint32_t)bl) >> 16;

    uint32_t mag = (hh << 16) + hl;
    if (mag < (hh << 16)) return neg ? FX_MIN : FX_MAX;
    uint32_t prev = mag;
    mag += lh;
    if (mag < prev) return neg ? FX_MIN : FX_MAX;
    prev = mag;
    mag += ll;
    if (mag < prev || mag > 0x7FFFFFFFu) {
        return neg ? FX_MIN : FX_MAX;
    }
    return neg ? -(fx16_t)mag : (fx16_t)mag;
#else
    int64_t prod = (int64_t)a * (int64_t)b;
    return fx_sat64(prod >> FX_SHIFT);
#endif
}

#ifdef RM_SGDK_BUILD
static inline uint16_t md_divu16(uint32_t num, uint16_t den, uint16_t *rem_out) {
    uint32_t res = num;
    __asm__ volatile ("divu.w %1, %0" : "+d"(res) : "d"(den) : "cc");
    if (rem_out != 0) {
        *rem_out = (uint16_t)(res >> 16);
    }
    return (uint16_t)(res & 0xFFFFu);
}
#endif

fx16_t fx_div(fx16_t a, fx16_t b) {
    if (b == 0) {
        return (a >= 0) ? FX_MAX : FX_MIN;
    }
#ifdef RM_SGDK_BUILD
    bool neg = ((a ^ b) < 0);
    uint32_t ua = (a < 0) ? (uint32_t)(-(a + 1)) + 1u : (uint32_t)a;
    uint32_t ub = (b < 0) ? (uint32_t)(-(b + 1)) + 1u : (uint32_t)b;
    while (ub > 0xFFFFu) {
        ua >>= 1;
        ub >>= 1;
    }
    if (ub == 0u) ub = 1u;
    uint16_t den = (uint16_t)ub;
    uint32_t hi = ua >> 16;
    uint16_t r1 = 0u;
    uint16_t q1 = md_divu16(hi, den, &r1);
    if (q1 >= 0x8000u) {
        return neg ? FX_MIN : FX_MAX;
    }
    uint32_t mid = ((uint32_t)r1 << 16) | (ua & 0xFFFFu);
    uint16_t q0 = md_divu16(mid, den, 0);
    uint32_t mag = ((uint32_t)q1 << 16) | (uint32_t)q0;
    if (mag > 0x7FFFFFFFu) {
        return neg ? FX_MIN : FX_MAX;
    }
    return neg ? -(fx16_t)mag : (fx16_t)mag;
#else
    int64_t num = ((int64_t)a) << FX_SHIFT;
    return fx_sat64(num / (int64_t)b);
#endif
}

fx16_t fx_lerp(fx16_t a, fx16_t b, fx16_t t) {
    if (a == b) return a;
    return a + fx_mul(b - a, t);
}

fx16_t fx_sqrt(fx16_t x) {
    if (x <= 0) {
        return 0;
    }
#ifdef RM_SGDK_BUILD
    uint32_t val = (uint32_t)x;
    uint8_t out_shift = 8u;
    if (val < 0x10000u) {
        val <<= 16;
        out_shift = 0u;
    } else if (val < 0x1000000u) {
        val <<= 8;
        out_shift = 4u;
    }
    uint32_t res = 0u;
    uint32_t bit = 1u << 30;
    while (bit > val) {
        bit >>= 2;
    }
    while (bit != 0u) {
        if (val >= res + bit) {
            val -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    res <<= out_shift;
    if (res > (uint32_t)FX_MAX) {
        return FX_MAX;
    }
    return (fx16_t)res;
#else
    uint64_t val = ((uint64_t)(uint32_t)x) << FX_SHIFT;
    uint64_t res = 0;
    uint64_t bit = 1ULL << 46;
    while (bit > val) {
        bit >>= 2;
    }
    while (bit != 0) {
        if (val >= res + bit) {
            val -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    if (res > (uint64_t)FX_MAX) {
        return FX_MAX;
    }
    return (fx16_t)res;
#endif
}

fx16_t fx_sin(int32_t angle1024) {
    int32_t a = angle1024 & RM_ANGLE_MASK;
    int32_t quadrant = a >> 8;
    int32_t idx = a & 255;
    switch (quadrant) {
        case 0:
            return g_sin_q16_lut[idx];
        case 1:
            return g_sin_q16_lut[256 - idx];
        case 2:
            return -g_sin_q16_lut[idx];
        default:
            return -g_sin_q16_lut[256 - idx];
    }
}

fx16_t fx_cos(int32_t angle1024) {
    return fx_sin(angle1024 + RM_ANGLE_QUARTER);
}

void rm_rng_seed(RmRng *rng, uint32_t seed) {
    rng->state = (seed == 0u) ? 0x6D2B79F5u : seed;
}

uint32_t rm_rng_next(RmRng *rng) {
    uint32_t x = rng->state;
    if (x == 0u) {
        x = 0x6D2B79F5u;
    }
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng->state = x;
    return x;
}

uint32_t rm_rng_permille(RmRng *rng) {
    return rm_rng_next(rng) % 1000u;
}
