#ifndef RM_MD_SGDK_STUB_H
#define RM_MD_SGDK_STUB_H

/*
 * Documented SGDK HAL Stub for Phase 1 Portability Verification.
 * In Phase 4 (Mega Drive ROM build), replace this header with <genesis.h>
 * from SGDK and implement the VDP/PSG/YM2612 hardware blitters.
 */

#include <stdint.h>

#define JOY_1 0x0000u
#define BUTTON_UP    0x0001u
#define BUTTON_DOWN  0x0002u
#define BUTTON_LEFT  0x0004u
#define BUTTON_RIGHT 0x0008u
#define BUTTON_A     0x0040u
#define BUTTON_B     0x0010u
#define BUTTON_C     0x0020u
#define BUTTON_START 0x0080u

static inline uint16_t JOY_readJoypad(uint16_t joy) {
    (void)joy;
    return 0u;
}

static inline void VDP_setScreenWidth320(void) {}
static inline void VDP_setPaletteColors(uint16_t index, const uint16_t *values, uint16_t count) {
    (void)index;
    (void)values;
    (void)count;
}
static inline void SYS_doVBlankProcess(void) {}

#endif /* RM_MD_SGDK_STUB_H */
