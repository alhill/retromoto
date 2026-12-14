#ifndef RM_PC_AUDIO_H
#define RM_PC_AUDIO_H

#include "../../core/hal.h"
#include "sdl2_abi.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    SDL_AudioDeviceID dev;
    bool enabled;
    uint32_t sample_rate;
    uint32_t engine_phase;
    uint32_t squeal_phase;
    uint32_t beep_phase;
    uint32_t lfsr;
    uint16_t beep_frames;
    uint8_t beep_kind;
    uint16_t crash_frames;
    uint16_t bump_frames;
    uint16_t gear_frames;
} RmPcAudio;

bool rm_pc_audio_init(RmPcAudio *au, RmSdlApi *sdl);
void rm_pc_audio_push_frame(RmPcAudio *au, RmSdlApi *sdl, const RmAudioState *state);
void rm_pc_audio_shutdown(RmPcAudio *au, RmSdlApi *sdl);

bool rm_pc_audio_load_settings(RmSoundSettings *s);
bool rm_pc_audio_save_settings(const RmSoundSettings *s);

#endif /* RM_PC_AUDIO_H */
