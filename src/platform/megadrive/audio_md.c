#ifdef RM_SGDK_BUILD
#include <genesis.h>
#define RM_HAS_SGDK_TYPES 1
#endif

#include "audio_md.h"

#ifdef RM_SGDK_BUILD

static u8 s_sfx_timer = 0u;
static u8 s_noise_timer = 0u;

void md_audio_init(void) {
    PSG_reset();
    s_sfx_timer = 0u;
    s_noise_timer = 0u;
}

void md_audio_step(const RmAudioState *audio) {
    if (audio == NULL || audio->master_vol == 0u) {
        PSG_setEnvelope(0u, PSG_ENVELOPE_MIN);
        PSG_setEnvelope(1u, PSG_ENVELOPE_MIN);
        PSG_setEnvelope(3u, PSG_ENVELOPE_MIN);
        return;
    }

    /* Channel 0: Engine tone */
    if (audio->engine_active && audio->fx_vol > 0u) {
        s32 rpm_q8 = audio->engine_rpm >> 8; /* 0..276 */
        if (rpm_q8 < 0) rpm_q8 = 0;
        if (rpm_q8 > 280) rpm_q8 = 280;
        u16 freq = (u16)(55 + ((rpm_q8 * 165) >> 8));
        u8 env = audio->engine_throttle ? 6u : 10u;
        PSG_setFrequency(0u, freq);
        PSG_setEnvelope(0u, env);
    } else {
        PSG_setEnvelope(0u, PSG_ENVELOPE_MIN);
    }

    /* Channel 1: Countdown beeps & gear click */
    if (audio->countdown_beep == 2u) {
        PSG_setFrequency(1u, 880u);
        PSG_setEnvelope(1u, 2u);
        s_sfx_timer = 14u;
    } else if (audio->countdown_beep == 1u) {
        PSG_setFrequency(1u, 440u);
        PSG_setEnvelope(1u, 3u);
        s_sfx_timer = 10u;
    } else if (audio->trigger_gear_click) {
        PSG_setFrequency(1u, 620u);
        PSG_setEnvelope(1u, 5u);
        s_sfx_timer = 3u;
    } else if (s_sfx_timer > 0u) {
        s_sfx_timer--;
        if (s_sfx_timer == 0u) {
            PSG_setEnvelope(1u, PSG_ENVELOPE_MIN);
        }
    }

    /* Channel 3 (noise): Crash / bump / tire squeal */
    if (audio->trigger_crash_sfx) {
        PSG_setNoise(PSG_NOISE_TYPE_WHITE, PSG_NOISE_FREQ_CLOCK8);
        PSG_setEnvelope(3u, 1u);
        s_noise_timer = 18u;
    } else if (audio->trigger_bump_sfx) {
        PSG_setNoise(PSG_NOISE_TYPE_WHITE, PSG_NOISE_FREQ_CLOCK4);
        PSG_setEnvelope(3u, 4u);
        s_noise_timer = 6u;
    } else if (s_noise_timer > 0u) {
        s_noise_timer--;
        if (s_noise_timer == 0u) {
            PSG_setEnvelope(3u, PSG_ENVELOPE_MIN);
        }
    } else if (audio->squeal_level > FX_FROM_MILLI(200)) {
        PSG_setNoise(PSG_NOISE_TYPE_WHITE, PSG_NOISE_FREQ_CLOCK2);
        PSG_setEnvelope(3u, 8u);
    } else {
        PSG_setEnvelope(3u, PSG_ENVELOPE_MIN);
    }
}

#endif /* RM_SGDK_BUILD */
