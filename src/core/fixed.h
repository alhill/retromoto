#ifndef RM_CORE_FIXED_H
#define RM_CORE_FIXED_H

#ifndef RM_HAS_SGDK_TYPES
#include <stdint.h>
#ifdef RM_SGDK_BUILD
#ifndef RM_SGDK_BOOL_DEFINED
#define RM_SGDK_BOOL_DEFINED 1
typedef unsigned char bool;
#define true 1
#define false 0
#endif
#else
#include <stdbool.h>
#endif
#else
typedef long long int64_t;
typedef unsigned long long uint64_t;
#endif

/* Signed Q16.16 fixed-point type: range [-32768.0, +32767.99998] */
typedef int32_t fx16_t;

#define FX_SHIFT 16
#define FX_ONE ((fx16_t)(1 << FX_SHIFT))
#define FX_HALF ((fx16_t)(1 << (FX_SHIFT - 1)))
#define FX_ZERO ((fx16_t)0)
#define FX_MAX ((fx16_t)0x7FFFFFFF)
#define FX_MIN ((fx16_t)(-0x7FFFFFFF - 1))

#define FX_FROM_INT(v) ((fx16_t)((int32_t)(v) * 65536))
#define FX_FROM_MILLI(m) ((fx16_t)(((int64_t)(m) * 65536LL) / 1000LL))
#define FX_TO_INT(x) ((int32_t)((x) >> FX_SHIFT))
#define FX_ROUND_INT(x) ((int32_t)(((x) >= 0) ? (((x) + FX_HALF) >> FX_SHIFT) : (((x) - FX_HALF) >> FX_SHIFT)))

/* 1024-step full circle angle units */
#define RM_ANGLE_FULL 1024
#define RM_ANGLE_HALF 512
#define RM_ANGLE_QUARTER 256
#define RM_ANGLE_MASK 1023

static inline fx16_t fx_abs(fx16_t a) {
    if (a == FX_MIN) return FX_MAX;
    return (a < 0) ? -a : a;
}

static inline fx16_t fx_min(fx16_t a, fx16_t b) {
    return (a < b) ? a : b;
}

static inline fx16_t fx_max(fx16_t a, fx16_t b) {
    return (a > b) ? a : b;
}

static inline fx16_t fx_clamp(fx16_t v, fx16_t lo, fx16_t hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline fx16_t fx_sat64(int64_t v) {
    if (v > (int64_t)FX_MAX) return FX_MAX;
    if (v < (int64_t)FX_MIN) return FX_MIN;
    return (fx16_t)v;
}

fx16_t fx_mul(fx16_t a, fx16_t b);
fx16_t fx_div(fx16_t a, fx16_t b);
fx16_t fx_lerp(fx16_t a, fx16_t b, fx16_t t);
fx16_t fx_sqrt(fx16_t x);

fx16_t fx_sin(int32_t angle1024);
fx16_t fx_cos(int32_t angle1024);

/* Deterministic xorshift32 PRNG */
typedef struct {
    uint32_t state;
} RmRng;

void rm_rng_seed(RmRng *rng, uint32_t seed);
uint32_t rm_rng_next(RmRng *rng);
uint32_t rm_rng_permille(RmRng *rng);

#endif /* RM_CORE_FIXED_H */
