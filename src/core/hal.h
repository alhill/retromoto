#ifndef RM_CORE_HAL_H
#define RM_CORE_HAL_H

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
#endif
#include "types.h"

/* Input snapshot produced by the platform HAL once per 60 Hz frame */
typedef struct {
    bool throttle;
    bool brake;
    bool steer_left;
    bool steer_right;
    bool gear_up_pressed;
    bool gear_down_pressed;
    bool toggle_trans_pressed;
    bool toggle_bg_pressed;
    bool start_pressed;
    bool pause_pressed;
    bool restart_pressed;

    /* Menu edge navigation */
    bool menu_up_pressed;
    bool menu_down_pressed;
    bool menu_up_held;
    bool menu_down_held;
    bool menu_left_pressed;
    bool menu_right_pressed;
    bool menu_back_pressed;
} RmInputState;

/* Indexed 320x224 framebuffer + 64-color Mega Drive 9-bit CRAM */
typedef struct {
    uint8_t pixels[RM_SCREEN_W * RM_SCREEN_H];
    uint16_t cram[RM_PALETTE_SIZE];
} RmFramebuffer;

/* Pure C audio cue state synthesized by the platform HAL */
typedef struct {
    fx16_t engine_rpm;      /* 0.0 .. 1.08 */
    bool engine_throttle;
    bool engine_active;
    fx16_t squeal_level;    /* 0.0 .. 1.0 when exceeding corner grip */
    bool trigger_gear_click;
    bool trigger_bump_sfx;
    bool trigger_crash_sfx;
    uint8_t countdown_beep; /* 0 = none, 1 = amber beep, 2 = green go */
    uint8_t master_vol;     /* 0..100 */
    uint8_t fx_vol;         /* 0..100 */
    uint8_t music_vol;      /* 0..100 */
} RmAudioState;

#endif /* RM_CORE_HAL_H */
