#ifdef RM_SGDK_BUILD
#include <genesis.h>
#define RM_HAS_SGDK_TYPES 1
#include "vdp_render_md.h"
#include "audio_md.h"
#else
#include "sgdk_stub.h"
#endif

#include "../../core/game.h"
#include "../../../generated/static_data.h"

/* Statically allocated in Mega Drive 68000 Work RAM (zero malloc) */
static RmSession g_md_session;

static void md_read_input(uint16_t prev, uint16_t cur, bool in_race, RmInputState *out) {
    rm_memset(out, 0, sizeof(*out));
    uint16_t edge = (uint16_t)(cur & (uint16_t)(~prev));

    if (in_race) {
        /* Race controls */
        out->throttle = (cur & BUTTON_B) != 0u;
        out->brake = (cur & BUTTON_A) != 0u;
        out->steer_left = (cur & BUTTON_LEFT) != 0u;
        out->steer_right = (cur & BUTTON_RIGHT) != 0u;
        out->gear_up_pressed = (edge & BUTTON_UP) != 0u;
        out->gear_down_pressed = (edge & BUTTON_DOWN) != 0u;
        out->toggle_trans_pressed = (edge & BUTTON_C) != 0u;
        out->start_pressed = (edge & BUTTON_START) != 0u;
        out->pause_pressed = (edge & BUTTON_START) != 0u;
        out->menu_back_pressed = (edge & BUTTON_A) != 0u;
    } else {
        /* Menu navigation controls */
        out->menu_up_pressed = (edge & BUTTON_UP) != 0u;
        out->menu_down_pressed = (edge & BUTTON_DOWN) != 0u;
        out->menu_up_held = (cur & BUTTON_UP) != 0u;
        out->menu_down_held = (cur & BUTTON_DOWN) != 0u;
        out->menu_left_pressed = (edge & BUTTON_LEFT) != 0u;
        out->menu_right_pressed = (edge & BUTTON_RIGHT) != 0u;
        out->start_pressed = (edge & (BUTTON_START | BUTTON_B | BUTTON_C)) != 0u;
        out->menu_back_pressed = (edge & BUTTON_A) != 0u;
    }
}

#ifdef RM_SGDK_BUILD

int main(bool hardReset) {
    (void)hardReset;

    JOY_init();
    md_vdp_init();
    md_audio_init();

    RmSessionConfig cfg;
    rm_memset(&cfg, 0, sizeof(cfg));
    cfg.mode = RM_MODE_SINGLE_RACE;
    cfg.transmission = RM_TRANS_AUTO;
    cfg.bg_mode = RM_BG_MEGADRIVE_CLASSIC;
    cfg.difficulty = RM_DIFF_NORMAL;
    cfg.laps = g_rm_static_tracks[0].laps_default;
    cfg.race_rider_count = 6u;
    cfg.rng_seed = 0x19900500u;
    cfg.start_in_menu = true;

    if (!rm_session_init_full(&g_md_session,
                              g_rm_static_tracks,
                              RM_STATIC_TRACK_COUNT,
                              g_rm_static_bikes,
                              RM_STATIC_BIKE_COUNT,
                              g_rm_static_pilots,
                              RM_STATIC_PILOT_COUNT,
                              &cfg)) {
        VDP_drawText("INIT ERROR", 15u, 14u);
        while (TRUE) {
            SYS_doVBlankProcess();
        }
    }

    uint16_t prev_joy = 0u;
    while (TRUE) {
        uint16_t joy = JOY_readJoypad(JOY_1);
        RmInputState input;
        md_read_input(prev_joy, joy, (g_md_session.screen == RM_SCREEN_RACE), &input);
        prev_joy = joy;

        RmAudioState audio;
        rm_session_step(&g_md_session, &input, NULL, &audio);
        md_vdp_render(&g_md_session);
        md_audio_step(&audio);
        SYS_doVBlankProcess();
    }

    return 0;
}

#else

/* Host freestanding portability check entry point (Phase 1) */
int rm_megadrive_entry(void) {
    VDP_setScreenWidth320();

    RmSessionConfig cfg;
    rm_memset(&cfg, 0, sizeof(cfg));
    cfg.mode = RM_MODE_SINGLE_RACE;
    cfg.transmission = RM_TRANS_AUTO;
    cfg.bg_mode = RM_BG_MEGADRIVE_CLASSIC;
    cfg.laps = g_rm_static_tracks[0].laps_default;
    cfg.rng_seed = 0x19900500u;

    if (!rm_session_init(&g_md_session,
                         &g_rm_static_tracks[0],
                         g_rm_static_bikes,
                         RM_STATIC_BIKE_COUNT,
                         g_rm_static_pilots,
                         RM_STATIC_PILOT_COUNT,
                         &cfg)) {
        return 1;
    }

    uint16_t prev_joy = 0u;
    for (int frame = 0; frame < 1; ++frame) {
        uint16_t joy = JOY_readJoypad(JOY_1);
        RmInputState input;
        md_read_input(prev_joy, joy, (g_md_session.screen == RM_SCREEN_RACE), &input);
        prev_joy = joy;

        RmAudioState audio;
        rm_session_step(&g_md_session, &input, NULL, &audio);
        SYS_doVBlankProcess();
    }

    return 0;
}

#endif
