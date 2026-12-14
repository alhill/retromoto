#include "audio_pc.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#define RM_AUDIO_CFG_MAGIC 0x524D4155u
#define RM_AUDIO_CFG_VERSION 1u

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint8_t master_vol;
    uint8_t fx_vol;
    uint8_t music_vol;
    uint8_t reserved[3];
} RmPcAudioCfg;

#define RM_AUDIO_RATE 44100u
#define RM_AUDIO_FRAME_SAMPLES 735u /* 44100 / 60 */

bool rm_pc_audio_init(RmPcAudio *au, RmSdlApi *sdl) {
    memset(au, 0, sizeof(*au));
    au->sample_rate = RM_AUDIO_RATE;
    au->lfsr = 0xACE1u;

    SDL_AudioSpec desired;
    memset(&desired, 0, sizeof(desired));
    desired.freq = (int)RM_AUDIO_RATE;
    desired.format = AUDIO_S16LSB;
    desired.channels = 1;
    desired.samples = 1024;

    SDL_AudioSpec obtained;
    memset(&obtained, 0, sizeof(obtained));
    au->dev = RM_SDL_CALL(sdl, OpenAudioDevice, NULL, 0, &desired, &obtained, 0);
    if (au->dev == 0u) {
        return false;
    }
    RM_SDL_CALL(sdl, PauseAudioDevice, au->dev, 0);
    au->enabled = true;
    return true;
}

void rm_pc_audio_push_frame(RmPcAudio *au, RmSdlApi *sdl, const RmAudioState *state) {
    if (!au->enabled || au->dev == 0u) return;

    /* Keep queued latency <= 3 frames (~50ms) */
    uint32_t max_bytes = RM_AUDIO_FRAME_SAMPLES * sizeof(int16_t) * 3u;
    if (RM_SDL_CALL(sdl, GetQueuedAudioSize, au->dev) > max_bytes) {
        RM_SDL_CALL(sdl, ClearQueuedAudio, au->dev);
    }

    if (state->countdown_beep != 0u) {
        au->beep_kind = state->countdown_beep;
        au->beep_frames = (state->countdown_beep == 2u) ? 18u : 10u;
    }
    if (state->trigger_crash_sfx) au->crash_frames = 24u;
    if (state->trigger_bump_sfx) au->bump_frames = 6u;
    if (state->trigger_gear_click) au->gear_frames = 1u;

    int16_t buf[RM_AUDIO_FRAME_SAMPLES];
    uint32_t rpm_q8 = (uint32_t)(state->engine_rpm >> 8); /* ~38..276 */
    uint32_t eng_freq = 65u + (rpm_q8 * 175u) / 256u;
    uint32_t eng_step = (eng_freq << 16) / au->sample_rate * 65536u;
    uint32_t sq_step = (1450u << 16) / au->sample_rate * 65536u;
    uint32_t bp_freq = (au->beep_kind == 2u) ? 880u : 440u;
    uint32_t bp_step = (bp_freq << 16) / au->sample_rate * 65536u;

    int32_t sq_gain = (int32_t)(state->squeal_level >> 10); /* 0..64 */

    for (uint32_t i = 0; i < RM_AUDIO_FRAME_SAMPLES; ++i) {
        int32_t mix = 0;

        /* 2-stroke engine pulse/saw */
        if (state->engine_active) {
            au->engine_phase += eng_step;
            uint32_t p = au->engine_phase >> 24; /* 0..255 */
            int32_t saw = (int32_t)p - 128;
            int32_t sq = (p < 96u) ? 110 : -110;
            int32_t eng = (saw + sq) * (state->engine_throttle ? 18 : 10);
            mix += eng;
        }

        /* Tire squeal + rubber hiss on curve excess */
        if (sq_gain > 0) {
            au->squeal_phase += sq_step;
            int32_t sqw = ((au->squeal_phase >> 31) != 0u) ? 1 : -1;
            au->lfsr ^= au->lfsr << 7;
            au->lfsr ^= au->lfsr >> 9;
            int32_t hiss = ((int32_t)(au->lfsr & 0x3Fu) - 32) / 3;
            mix += (sqw * 16 + hiss * 2) * (sq_gain + 4);
        }

        /* Countdown / SFX */
        if (au->beep_frames > 0u) {
            au->beep_phase += bp_step;
            mix += ((au->beep_phase >> 31) != 0u) ? 2600 : -2600;
        }
        if (au->gear_frames > 0u && i < 320u) {
            /* Short low mechanical gearbox clunk (no high-pitched beep) */
            au->lfsr ^= au->lfsr << 7;
            au->lfsr ^= au->lfsr >> 9;
            int32_t thump = ((i / 140u) & 1u) ? 550 : -550;
            int32_t click = ((int32_t)(au->lfsr & 0x1Fu) - 16) * 28;
            mix += thump + click;
        }
        if (au->bump_frames > 0u) {
            au->lfsr ^= au->lfsr << 7;
            au->lfsr ^= au->lfsr >> 9;
            mix += ((int32_t)(au->lfsr & 0xFFu) - 128) * 20;
        }
        if (au->crash_frames > 0u) {
            au->lfsr ^= au->lfsr << 7;
            au->lfsr ^= au->lfsr >> 9;
            mix += ((int32_t)(au->lfsr & 0xFFu) - 128) * 32;
        }

        int32_t master = (state->master_vol <= 100u) ? (int32_t)state->master_vol : 100;
        int32_t fx_v = (state->fx_vol <= 100u) ? (int32_t)state->fx_vol : 100;
        int32_t mus_v = (state->music_vol <= 100u) ? (int32_t)state->music_vol : 80;
        int32_t music_mix = 0; /* Ready for future BGM track */
        int32_t out_mix = (mix * master * fx_v) / 10000 + (music_mix * master * mus_v) / 10000;

        if (out_mix > 32767) out_mix = 32767;
        if (out_mix < -32768) out_mix = -32768;
        buf[i] = (int16_t)out_mix;
    }

    if (au->beep_frames > 0u) au->beep_frames--;
    if (au->crash_frames > 0u) au->crash_frames--;
    if (au->bump_frames > 0u) au->bump_frames--;
    if (au->gear_frames > 0u) au->gear_frames--;

    RM_SDL_CALL(sdl, QueueAudio, au->dev, buf, (uint32_t)sizeof(buf));
}

void rm_pc_audio_shutdown(RmPcAudio *au, RmSdlApi *sdl) {
    if (au->enabled && au->dev != 0u) {
        RM_SDL_CALL(sdl, CloseAudioDevice, au->dev);
        au->dev = 0u;
        au->enabled = false;
    }
}

bool rm_pc_audio_load_settings(RmSoundSettings *s) {
    if (!s) return false;
    FILE *fp = fopen("saves/audio.cfg", "rb");
    if (!fp) return false;
    RmPcAudioCfg cfg;
    size_t n = fread(&cfg, sizeof(cfg), 1u, fp);
    fclose(fp);
    if (n != 1u || cfg.magic != RM_AUDIO_CFG_MAGIC || cfg.version != RM_AUDIO_CFG_VERSION) {
        return false;
    }
    s->master_vol = (cfg.master_vol <= 100u) ? cfg.master_vol : 100u;
    s->fx_vol = (cfg.fx_vol <= 100u) ? cfg.fx_vol : 100u;
    s->music_vol = (cfg.music_vol <= 100u) ? cfg.music_vol : 80u;
    s->dirty = false;
    return true;
}

bool rm_pc_audio_save_settings(const RmSoundSettings *s) {
    if (!s) return false;
    mkdir("saves", 0755);
    FILE *fp = fopen("saves/audio.cfg", "wb");
    if (!fp) return false;
    RmPcAudioCfg cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.magic = RM_AUDIO_CFG_MAGIC;
    cfg.version = RM_AUDIO_CFG_VERSION;
    cfg.master_vol = s->master_vol;
    cfg.fx_vol = s->fx_vol;
    cfg.music_vol = s->music_vol;
    size_t n = fwrite(&cfg, sizeof(cfg), 1u, fp);
    fclose(fp);
    return n == 1u;
}
