#ifndef RM_PC_CONTROLS_H
#define RM_PC_CONTROLS_H

#include "../../core/types.h"
#include "sdl2_abi.h"
#include <stdbool.h>
#include <stdint.h>

#define RM_CONTROLS_MAGIC 0x524D4354u
#define RM_CONTROLS_VERSION 1u

/* Action indices matching RmControlsUiState */
enum {
    RM_ACT_THROTTLE = 0,
    RM_ACT_BRAKE = 1,
    RM_ACT_STEER_LEFT = 2,
    RM_ACT_STEER_RIGHT = 3,
    RM_ACT_GEAR_UP = 4,
    RM_ACT_GEAR_DOWN = 5,
    RM_ACT_PAUSE = 6,
    RM_ACT_RESTART = 7
};

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    int32_t key_scancodes[RM_CTRL_ACT_COUNT];
    int16_t pad_codes[RM_CTRL_ACT_COUNT];
} RmPcControls;

void rm_pc_controls_defaults(RmPcControls *ctrl);
bool rm_pc_controls_load(RmPcControls *ctrl);
bool rm_pc_controls_save(const RmPcControls *ctrl);
void rm_pc_controls_sync_ui(RmSdlApi *sdl, const RmPcControls *ctrl, SDL_GameController *gc, RmSession *session);

bool rm_pc_controls_eval_pad(RmSdlApi *sdl, SDL_GameController *gc, int16_t code);

void rm_pc_controls_capture_bind(RmSdlApi *sdl,
                                 const uint8_t *ks,
                                 const uint8_t *prev_ks,
                                 SDL_GameController *gc,
                                 const bool *prev_pad_inputs,
                                 RmPcControls *ctrl,
                                 RmSession *session);

void rm_pc_controls_snapshot_pad(RmSdlApi *sdl, SDL_GameController *gc, bool *out_pad_inputs);

#endif /* RM_PC_CONTROLS_H */
