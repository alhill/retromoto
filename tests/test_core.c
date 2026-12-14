#include "../src/core/fixed.h"
#include "../src/core/types.h"
#include "../src/core/track.h"
#include "../src/core/physics.h"
#include "../src/core/ai.h"
#include "../src/core/render.h"
#include "../src/core/menu_render.h"
#include "../src/core/game.h"
#include "../src/platform/pc/json_loader.h"
#include "../generated/static_data.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond, msg)                                                      \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "[FAIL] %s:%d: %s\n", __FILE__, __LINE__, (msg)); \
            g_failures++;                                                     \
        }                                                                     \
    } while (0)

static void test_fixed_math(void) {
    fx16_t a = FX_FROM_MILLI(2500); /* 2.5 */
    fx16_t b = FX_FROM_MILLI(4000); /* 4.0 */
    CHECK(fx_mul(a, b) == FX_FROM_INT(10), "2.5 * 4.0 == 10.0");
    CHECK(fx_div(FX_FROM_INT(15), FX_FROM_INT(4)) == FX_FROM_MILLI(3750), "15 / 4 == 3.75");
    CHECK(fx_abs(fx_sqrt(FX_FROM_INT(9)) - FX_FROM_INT(3)) <= 2, "sqrt(9) == 3");
    CHECK(fx_abs(fx_sqrt(FX_FROM_INT(2)) - FX_FROM_MILLI(1414)) <= 64, "sqrt(2) ~= 1.414");

    /* sin^2 + cos^2 ~= 1.0 across all 1024 angles */
    for (int32_t ang = 0; ang < RM_ANGLE_FULL; ang += 17) {
        fx16_t s = fx_sin(ang);
        fx16_t c = fx_cos(ang);
        fx16_t sum = fx_mul(s, s) + fx_mul(c, c);
        CHECK(fx_abs(sum - FX_ONE) <= 128, "sin^2 + cos^2 ~= 1.0");
    }
}

static void test_track_validation_and_json(void) {
    RmBikeSpec bikes[RM_MAX_BIKES];
    uint8_t bike_count = 0;
    CHECK(rm_json_load_bikes("data/bikes.json", bikes, &bike_count), "load bikes.json");
    CHECK(bike_count == RM_STATIC_BIKE_COUNT, "bike count matches static");

    RmPilotSpec pilots[RM_MAX_PILOTS];
    uint8_t pilot_count = 0;
    CHECK(rm_json_load_pilots("data/pilots.json", bikes, bike_count, pilots, &pilot_count), "load pilots.json");
    CHECK(pilot_count == RM_STATIC_PILOT_COUNT, "pilot count matches static");

    RmTrackSection secs[RM_MAX_SECTIONS];
    RmTrackDef def;
    CHECK(rm_json_load_track("data/tracks/test_square.json", &def, secs, RM_MAX_SECTIONS), "load test_square.json");

    RmTrack track;
    CHECK(rm_track_build(&track, &def), "build test_square track");
    CHECK(track.seg_count == 320u, "test_square has 320 4m segments");

    /* Verify procedural minimap geometry bounds & 2D spread */
    int32_t m_minx = 999, m_maxx = -999, m_miny = 999, m_maxy = -999;
    for (uint16_t i = 0; i < track.seg_count; ++i) {
        int32_t x = track.minimap_pts[i].x;
        int32_t y = track.minimap_pts[i].y;
        CHECK(x >= 0 && x < RM_MINIMAP_W && y >= 0 && y < RM_MINIMAP_H, "minimap point in bounds");
        if (x < m_minx) m_minx = x;
        if (x > m_maxx) m_maxx = x;
        if (y < m_miny) m_miny = y;
        if (y > m_maxy) m_maxy = y;
    }
    CHECK((m_maxx - m_minx) >= 20 && (m_maxy - m_miny) >= 20, "minimap has 2D shape");

    /* Sample uphill/crest/downhill section on East straight (after 200 + 120 = 320m) */
    RmTrackSample s_climb, s_crest;
    rm_track_sample(&track, FX_FROM_INT(350), &s_climb);
    rm_track_sample(&track, FX_FROM_INT(420), &s_crest);
    CHECK(s_climb.slope > 0, "East climb has positive slope");
    CHECK(s_crest.y_world > FX_FROM_INT(6), "Crest elevation is raised");

    /* Load and verify Jerez GP circuit (04_spain.json) */
    RmTrackSection jerez_secs[RM_MAX_SECTIONS];
    RmTrackDef jerez_def;
    CHECK(rm_json_load_track("data/tracks/04_spain.json", &jerez_def, jerez_secs, RM_MAX_SECTIONS), "load 04_spain.json");
    RmTrack jerez_track;
    CHECK(rm_track_build(&jerez_track, &jerez_def), "build jerez track");
    CHECK(jerez_track.seg_count > 400u && jerez_track.seg_count <= RM_MAX_ROAD_SEGS, "jerez fine seg count valid");
    int32_t j_minx = 999, j_maxx = -999, j_miny = 999, j_maxy = -999;
    for (uint16_t i = 0; i < jerez_track.seg_count; ++i) {
        int32_t x = jerez_track.minimap_pts[i].x;
        int32_t y = jerez_track.minimap_pts[i].y;
        if (x < j_minx) j_minx = x;
        if (x > j_maxx) j_maxx = x;
        if (y < j_miny) j_miny = y;
        if (y > j_maxy) j_maxy = y;
    }
    CHECK((j_maxx - j_minx) >= 25 && (j_maxy - j_miny) >= 25, "jerez minimap has full 2D silhouette");

    /* Invalid track: unclosed elevation loop */
    RmTrackSection bad_secs[2] = {
        { .length_m = FX_FROM_INT(100), .curve = 0, .slope = FX_FROM_MILLI(100), .grip_mod = FX_ONE, .banking = 0 },
        { .length_m = FX_FROM_INT(100), .curve = 0, .slope = 0, .grip_mod = FX_ONE, .banking = 0 }
    };
    RmTrackDef bad_def = {
        .id = "bad",
        .name = "Bad Track",
        .condition = RM_SURFACE_DRY,
        .base_grip = FX_ONE,
        .laps_default = 1,
        .section_count = 2,
        .sections = bad_secs
    };
    CHECK(!rm_track_validate_def(&bad_def), "reject unclosed elevation loop");
}

static void test_curve_excess_and_skill_mitigation(void) {
    /* Compare banking grip bonus */
    RmTrackSection bank_sec = {
        .length_m = FX_FROM_INT(200),
        .curve = FX_FROM_MILLI(900),
        .slope = 0,
        .grip_mod = FX_ONE,
        .banking = FX_FROM_MILLI(400)
    };
    RmTrackSection flat_sec = bank_sec;
    flat_sec.banking = 0;

    RmTrackDef def_bank = { .id = "b", .name = "Banked", .condition = RM_SURFACE_DRY, .base_grip = FX_ONE, .laps_default = 1, .section_count = 1, .sections = &bank_sec };
    RmTrackDef def_flat = { .id = "f", .name = "Flat", .condition = RM_SURFACE_DRY, .base_grip = FX_ONE, .laps_default = 1, .section_count = 1, .sections = &flat_sec };

    RmTrack t_bank, t_flat;
    CHECK(rm_track_build(&t_bank, &def_bank), "build banked test track");
    CHECK(rm_track_build(&t_flat, &def_flat), "build flat test track");

    RmTrackSample s_b, s_f;
    rm_track_sample(&t_bank, FX_FROM_INT(40), &s_b);
    rm_track_sample(&t_flat, FX_FROM_INT(40), &s_f);
    fx16_t grip_bank = rm_physics_compute_effective_grip(&t_bank, &s_b, &g_rm_static_bikes[0], 0);
    fx16_t grip_flat = rm_physics_compute_effective_grip(&t_flat, &s_f, &g_rm_static_bikes[0], 0);
    CHECK(grip_bank > grip_flat, "positive banking increases effective cornering grip");

    /* Verify a bike stopped off-track on grass can still accelerate forward */
    {
        RmSession so;
        RmSessionConfig cfg = { RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_MEGADRIVE_CLASSIC, RM_DIFF_NORMAL, 1, 0u, 888u, true, true, false, 100u };
        CHECK(rm_session_init(&so, &g_rm_static_tracks[0],
                              g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                              g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg), "init off-track start test");
        RmRiderState *ply = &so.riders[so.player_rider_idx];
        ply->lateral_x = FX_FROM_MILLI(1400);
        ply->speed_mps = 0;
        for (int f = 0; f < 120; ++f) {
            RmRiderControl ctrl = { true, false, 0, false, false };
            RmAudioState au;
            memset(&au, 0, sizeof(au));
            rm_physics_step_rider(&so, so.player_rider_idx, &ctrl, &au);
        }
        CHECK(ply->speed_mps > FX_FROM_INT(8), "off-track stopped bike accelerates forward");
    }

    /* Verify coasting (no throttle, no brake) in a sharp curve NEVER triggers danger or falls */
    {
        RmSession sc;
        RmSessionConfig cfg = { RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_MEGADRIVE_CLASSIC, RM_DIFF_NORMAL, 1, 0u, 777u, true, true, false, 100u };
        RmPilotSpec pilots[2] = { g_rm_static_pilots[0], g_rm_static_pilots[1] };
        pilots[0].skill = FX_FROM_MILLI(200);
        CHECK(rm_session_init(&sc, &def_flat, g_rm_static_bikes, RM_STATIC_BIKE_COUNT, pilots, 2, &cfg), "init coast test");
        RmRiderState *ply = &sc.riders[sc.player_rider_idx];
        ply->speed_mps = rm_kmh_to_mps(FX_FROM_INT(320));
        ply->gear = 6u;
        ply->lean = FX_FROM_MILLI(950);
        for (int f = 0; f < 80; ++f) {
            RmRiderControl ctrl = { false, false, FX_ONE, false, false };
            RmAudioState au;
            memset(&au, 0, sizeof(au));
            rm_physics_step_rider(&sc, sc.player_rider_idx, &ctrl, &au);
            CHECK(!ply->warn_limit_exclamation, "coasting never triggers ! warning");
            CHECK(!ply->warn_smoke, "coasting never triggers smoke");
            CHECK(au.squeal_level == 0, "coasting never triggers squeal");
            CHECK(ply->status == RM_RIDER_RACING, "coasting never causes fall");
        }
    }

    /* Run 120 trials of prolonged critical curve excess (hard braking while leaned) */
    RmTrackSection sharp_sec = bank_sec;
    sharp_sec.banking = 0;
    sharp_sec.curve = FX_FROM_MILLI(1350);
    RmTrackDef def_sharp = { .id = "s", .name = "Sharp", .condition = RM_SURFACE_DRY, .base_grip = FX_ONE, .laps_default = 1, .section_count = 1, .sections = &sharp_sec };

    int low_falls = 0, high_falls = 0;
    for (int trial = 0; trial < 120; ++trial) {
        for (int is_high = 0; is_high < 2; ++is_high) {
            RmSession s;
            RmSessionConfig cfg = { RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_MEGADRIVE_CLASSIC, RM_DIFF_NORMAL, 1, 0u, (uint32_t)(100 + trial), true, true, false, 100u };
            RmPilotSpec pilots[2] = { g_rm_static_pilots[0], g_rm_static_pilots[1] };
            pilots[0].skill = is_high ? FX_FROM_MILLI(950) : FX_FROM_MILLI(200);

            CHECK(rm_session_init(&s, &def_sharp, g_rm_static_bikes, RM_STATIC_BIKE_COUNT, pilots, 2, &cfg), "init excess trial");
            RmRiderState *ply = &s.riders[s.player_rider_idx];
            ply->speed_mps = rm_kmh_to_mps(FX_FROM_INT(335));
            ply->gear = 6u;
            ply->lean = FX_FROM_MILLI(950);

            bool saw_warn = false;
            bool saw_smoke = false;
            bool saw_squeal = false;
            for (int f = 0; f < 100; ++f) {
                RmRiderControl ctrl = { false, true, FX_ONE, false, false };
                RmAudioState au;
                memset(&au, 0, sizeof(au));
                rm_physics_step_rider(&s, s.player_rider_idx, &ctrl, &au);
                if (ply->warn_limit_exclamation) saw_warn = true;
                if (ply->warn_smoke) saw_smoke = true;
                if (au.squeal_level > 0) saw_squeal = true;
                if (ply->status == RM_RIDER_CRASH_SLIDE) {
                    if (is_high) high_falls++;
                    else low_falls++;
                    break;
                }
            }
            if (trial == 0 && !is_high) {
                CHECK(saw_warn, "curve excess triggers ! warning");
                CHECK(saw_smoke, "curve excess triggers rear tire smoke");
                CHECK(saw_squeal, "curve excess triggers tire squeal");
            }
        }
    }
    CHECK(low_falls > 0, "low skill rider falls under prolonged curve excess");
    CHECK(high_falls < low_falls, "high skill mitigates curve excess falls");
}

static void test_collision_table(void) {
    /* Light impact never causes a fall */
    for (uint32_t r = 0; r < 1000; r += 37) {
        RmCollisionOutcome out = rm_collision_eval_table(FX_FROM_MILLI(250), FX_FROM_MILLI(500), FX_FROM_MILLI(500), r);
        CHECK(out == RM_COLL_OUTCOME_NONE, "light impact never falls");
    }

    /* Heavy impact: higher skill pilot (A=0.95) falls less often than low skill (B=0.20) */
    int fall_a = 0, fall_b = 0;
    for (uint32_t r = 0; r < 1000; ++r) {
        RmCollisionOutcome out = rm_collision_eval_table(FX_FROM_MILLI(700), FX_FROM_MILLI(950), FX_FROM_MILLI(200), r);
        if (out == RM_COLL_OUTCOME_FALL_A || out == RM_COLL_OUTCOME_FALL_BOTH) fall_a++;
        if (out == RM_COLL_OUTCOME_FALL_B || out == RM_COLL_OUTCOME_FALL_BOTH) fall_b++;
    }
    CHECK(fall_b > fall_a, "low-skill pilot falls more often in heavy collision table");
}

static void test_600_frame_simulation(void) {
    static RmSession sess;
    static RmFramebuffer fb;
    RmSessionConfig cfg = {
        RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_PC_ANIMATED, RM_DIFF_NORMAL, 3, 0u, 0x42424242u, true, true, false, 100u
    };
    CHECK(rm_session_init(&sess, &g_rm_static_tracks[0],
                          g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                          g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg),
          "init 600-frame sim");

    RmInputState in;
    RmAudioState au;
    for (int f = 0; f < 600; ++f) {
        memset(&in, 0, sizeof(in));
        in.throttle = true;
        const RmRiderState *pcur = &sess.riders[sess.player_rider_idx];
        RmTrackSample smp;
        rm_track_sample(&sess.track, pcur->z + FX_FROM_INT(24), &smp);
        if (smp.curve > FX_FROM_MILLI(150)) in.steer_right = true;
        else if (smp.curve < -FX_FROM_MILLI(150)) in.steer_left = true;
        if (f == 120) {
            in.toggle_trans_pressed = true;
        }
        if (f == 150) {
            in.gear_up_pressed = true;
        }
        if (f == 200) {
            in.toggle_bg_pressed = true;
        }
        rm_session_step(&sess, &in, (f == 599) ? &fb : NULL, &au);
    }

    const RmRiderState *ply = &sess.riders[sess.player_rider_idx];
    CHECK(ply->total_dist > FX_FROM_INT(200), "player advances > 200m in 10s");
    CHECK(sess.transmission == RM_TRANS_MANUAL, "manual toggle works");
    CHECK(sess.bg_mode == RM_BG_MEGADRIVE_CLASSIC, "classic MD bg toggle works");

    for (int i = 0; i < RM_SCREEN_W * RM_SCREEN_H; ++i) {
        if (fb.pixels[i] >= RM_PALETTE_SIZE) {
            CHECK(false, "framebuffer pixel index out of 64-color palette");
            break;
        }
    }
}

static void test_close_rival_size_stability(void) {
    static RmSession sess;
    static RmFramebuffer fb;
    RmSessionConfig cfg = {
        RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_MEGADRIVE_CLASSIC, RM_DIFF_NORMAL, 3, 0u, 0x1234u, true, true, false, 100u
    };
    CHECK(rm_session_init(&sess, &g_rm_static_tracks[0],
                          g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                          g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg),
          "init close rival stability test");

    /* Hide all rivals except rider 1, placed 5.0m ahead on straight */
    for (uint8_t i = 0; i < sess.rider_count; ++i) {
        if (i != sess.player_rider_idx && i != 1u) {
            sess.riders[i].status = RM_RIDER_RETIRED;
        }
    }
    sess.phase = RM_RACE_ACTIVE;
    sess.riders[sess.player_rider_idx].lateral_x = 0;
    sess.riders[1u].lateral_x = FX_FROM_MILLI(450);

    int32_t first_h = -1;
    for (int step = 0; step < 32; ++step) {
        fx16_t pz = FX_FROM_MILLI(step * 500);
        sess.frame_count = (uint32_t)(step + 2);
        sess.riders[sess.player_rider_idx].z = pz;
        sess.riders[1u].z = pz + FX_FROM_INT(5);

        rm_render_init_palette(&fb, sess.track.condition);
        rm_render_frame(&sess, &fb);

        /* Measure rival sprite height via its livery palette pixels (32..47) */
        int32_t min_y = 999, max_y = -1;
        for (int32_t y = 24; y < 196; ++y) {
            for (int32_t x = 0; x < RM_SCREEN_W; ++x) {
                uint8_t p = fb.pixels[y * RM_SCREEN_W + x];
                if (p >= 32u && p <= 47u) {
                    if (y < min_y) min_y = y;
                    if (y > max_y) max_y = y;
                }
            }
        }
        int32_t h = (max_y >= min_y) ? (max_y - min_y + 1) : 0;
        CHECK(h > 10, "close rival is visible");
        if (first_h < 0) first_h = h;
        CHECK(h == first_h, "close rival height stays constant across segment boundaries");
    }
}

static void test_menu_navigation_and_22_tracks(void) {
    static RmSession sess;
    static RmFramebuffer fb;
    RmSessionConfig cfg = {
        RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_PC_ANIMATED, RM_DIFF_NORMAL, 3, 22u, 0x2026u, false, false, true, 100u
    };
    CHECK(rm_session_init_full(&sess, g_rm_static_tracks, RM_STATIC_TRACK_COUNT,
                               g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                               g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg),
          "init full 22-track MotoGP 26 session");
    CHECK(sess.screen == RM_SCREEN_MAIN_MENU, "starts on main menu");
    CHECK(sess.track_count >= 22u, "loaded >= 22 tracks");
    CHECK(sess.pilot_count == 22u, "loaded 22 MotoGP 2026 pilots");

    RmInputState in;
    RmAudioState au;
    memset(&in, 0, sizeof(in));

    /* Main Menu -> Quick Race -> Select Pilot */
    in.start_pressed = true;
    rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_SELECT_PILOT, "enters pilot selector");

    /* Cycle right to next pilot -> Select Track */
    memset(&in, 0, sizeof(in));
    in.menu_right_pressed = true;
    rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.selected_pilot_idx == 1u, "selected pilot #2 (Bezzecchi)");

    memset(&in, 0, sizeof(in));
    in.start_pressed = true;
    rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_SELECT_TRACK, "enters track selector");

    /* Cycle track -> Race */
    memset(&in, 0, sizeof(in));
    in.menu_right_pressed = true;
    rm_session_step(&sess, &in, &fb, &au);

    memset(&in, 0, sizeof(in));
    in.start_pressed = true;
    rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_RACE, "enters race");
    CHECK(sess.riders[sess.player_rider_idx].pilot_idx == 1u, "player rides chosen pilot");
    CHECK(sess.rider_count == 22u, "22-rider grid active");

    /* Force player finish -> transitions to RM_SCREEN_RESULTS */
    sess.phase = RM_RACE_ACTIVE;
    sess.riders[sess.player_rider_idx].lap = (int16_t)sess.total_laps;
    memset(&in, 0, sizeof(in));
    rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_RESULTS, "transitions to results screen on finish");

    /* Scroll down & exit to Main Menu */
    memset(&in, 0, sizeof(in));
    in.menu_down_pressed = true;
    rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.menu_cursor == 1u, "results screen scrolls down");

    memset(&in, 0, sizeof(in));
    in.start_pressed = true;
    rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_MAIN_MENU, "results screen returns to main menu");
}

static void test_dnf_last_place_and_breakdown_overlay(void) {
    static RmSession sess;
    static RmFramebuffer fb;
    RmSessionConfig cfg = {
        RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_MEGADRIVE_CLASSIC, RM_DIFF_NORMAL, 3, 8u, 0x9999u, true, true, false, 100u
    };
    CHECK(rm_session_init(&sess, &g_rm_static_tracks[0],
                          g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                          g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg),
          "init dnf test");

    /* Put player far ahead in total_dist, then trigger fatal crash */
    RmRiderState *ply = &sess.riders[sess.player_rider_idx];
    ply->total_dist = FX_FROM_INT(5000);
    ply->endurance = FX_FROM_INT(5);
    rm_rider_trigger_fall(ply, &sess.bikes[ply->bike_idx], FX_FROM_INT(20));
    CHECK(ply->status == RM_RIDER_CRASH_SLIDE && ply->endurance == 0, "fatal crash starts with crash slide animation");

    RmInputState in;
    RmAudioState au;
    memset(&in, 0, sizeof(in));

    /* Step through crash slide (~86 frames) -> transitions to RM_RIDER_RETIRED while staying in RM_RACE_ACTIVE */
    for (int f = 0; f < 90; ++f) {
        rm_session_step(&sess, &in, NULL, &au);
    }
    CHECK(ply->status == RM_RIDER_RETIRED, "player becomes retired after crash slide");
    CHECK(sess.phase == RM_RACE_ACTIVE && ply->state_timer_frames > 0u, "bike rests on ground before breakdown modal");

    /* Step through ground rest (~90 frames) -> freezes into RM_RACE_FINISHED with breakdown modal */
    for (int f = 0; f < 95; ++f) {
        rm_session_step(&sess, &in, (f == 94) ? &fb : NULL, &au);
    }

    /* Must stay on RM_SCREEN_RACE with RM_RACE_FINISHED so breakdown modal is visible */
    CHECK(sess.screen == RM_SCREEN_RACE, "breakdown pauses on race screen before results");
    CHECK(sess.phase == RM_RACE_FINISHED, "breakdown sets RM_RACE_FINISHED");
    CHECK(ply->race_pos == sess.rider_count, "retired player ranks last despite higher distance");

    /* Wait out finish_guard_frames and press ENTER -> transitions to RM_SCREEN_RESULTS */
    for (int f = 0; f < 30; ++f) {
        rm_session_step(&sess, &in, NULL, &au);
    }
    in.start_pressed = true;
    rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_RESULTS, "ENTER after breakdown transitions to results");
}

static void test_game_speed_percentage(void) {
    static RmSession s100, s50;
    RmSessionConfig cfg100 = { RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_MEGADRIVE_CLASSIC, RM_DIFF_NORMAL, 3, 4u, 0x1111u, true, true, false, 100u };
    RmSessionConfig cfg50  = { RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_MEGADRIVE_CLASSIC, RM_DIFF_NORMAL, 3, 4u, 0x1111u, true, true, false, 50u };
    CHECK(rm_session_init(&s100, &g_rm_static_tracks[0], g_rm_static_bikes, RM_STATIC_BIKE_COUNT, g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg100), "init 100%");
    CHECK(rm_session_init(&s50,  &g_rm_static_tracks[0], g_rm_static_bikes, RM_STATIC_BIKE_COUNT, g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg50),  "init 50%");

    RmInputState in;
    RmAudioState au;
    memset(&in, 0, sizeof(in));
    in.throttle = true;
    for (int f = 0; f < 180; ++f) {
        rm_session_step(&s100, &in, NULL, &au);
        rm_session_step(&s50,  &in, NULL, &au);
    }
    fx16_t d100 = s100.riders[s100.player_rider_idx].total_dist;
    fx16_t d50  = s50.riders[s50.player_rider_idx].total_dist;
    CHECK(d50 < d100, "50% game speed covers less distance than 100% in same frames");
}

static void test_circuit_flag_curbs_and_tones(void) {
    RmFramebuffer fb_es, fb_it, fb_id;
    RmTrack tr_es, tr_it, tr_id;
    RmTrackDef d_es = g_rm_static_tracks[0];
    RmTrackDef d_it = g_rm_static_tracks[0];
    RmTrackDef d_id = g_rm_static_tracks[0];
    rm_strncpy(d_es.country_code, "ES", 4);
    rm_strncpy(d_it.country_code, "IT", 4);
    rm_strncpy(d_id.country_code, "ID", 4);
    rm_strncpy(d_es.id, "spain_test", 24);
    rm_strncpy(d_it.id, "italy_test", 24);
    rm_strncpy(d_id.id, "indo_test", 24);
    rm_track_build(&tr_es, &d_es);
    rm_track_build(&tr_it, &d_it);
    rm_track_build(&tr_id, &d_id);

    uint8_t k_es = 0, k_it = 0, k_id = 0;
    rm_render_init_palette(&fb_es, RM_SURFACE_DRY);
    rm_render_apply_track_theme(&fb_es, &tr_es, &k_es);
    rm_render_init_palette(&fb_it, RM_SURFACE_DRY);
    rm_render_apply_track_theme(&fb_it, &tr_it, &k_it);
    rm_render_init_palette(&fb_id, RM_SURFACE_DRY);
    rm_render_apply_track_theme(&fb_id, &tr_id, &k_id);

    CHECK(k_es == 2u && fb_es.cram[13] == RM_MD_COLOR(7, 6, 0), "Spain uses red/yellow 2-color curbs");
    CHECK(k_it == 3u && fb_it.cram[12] == RM_MD_COLOR(1, 5, 1), "Italy uses green/white/red 3-color curbs");
    CHECK(k_id == 2u && fb_id.cram[13] == RM_MD_COLOR(7, 7, 6), "Indonesia keeps red/white 2-color curbs");
    CHECK(fb_es.cram[8] != fb_id.cram[8], "Grass tone differs between Spain and Indonesia");
}

static void test_championship_qualifying_and_points(void) {
    static RmSession sess;
    static RmFramebuffer fb;
    RmSessionConfig cfg = {
        RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_PC_ANIMATED, RM_DIFF_NORMAL, 3, 22u, 0x2026u, false, false, true, 100u
    };
    CHECK(rm_session_init_full(&sess, g_rm_static_tracks, RM_STATIC_TRACK_COUNT,
                               g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                               g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg),
          "init champ test");

    RmInputState in;
    RmAudioState au;
    /* Main menu -> down to CHAMPIONSHIP -> start -> Select Pilot -> start -> Circuit Info */
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_SELECT_PILOT, "champ enters pilot select");
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_CIRCUIT_INFO, "champ enters circuit info");
    CHECK(sess.champ.total_rounds == 22u, "champ has 22 rounds");

    /* Start Qualifying (row 2 after Career/Champ Status and Practice Laps) */
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_RACE && sess.is_qualifying, "enters qualifying session");
    CHECK(sess.rider_count == 1u, "qualifying is solo 1-rider");

    /* Force fast qualifying lap completion */
    sess.phase = RM_RACE_ACTIVE;
    sess.race_frames = 1200u; /* faster than AI -> Pole! */
    sess.riders[0].lap = 1;
    memset(&in, 0, sizeof(in)); rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_QUAL_RESULTS, "qualifying lap goes to grid results");
    CHECK(sess.champ.grid_pilot_order[0] == sess.selected_pilot_idx, "fast qual earns P1 pole");

    /* Start Race from Grid */
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_RACE && !sess.is_qualifying, "enters champ race");
    CHECK(sess.rider_count == 22u, "champ race has 22 riders");

    /* Force player P1 finish and one AI DNF */
    sess.phase = RM_RACE_ACTIVE;
    uint8_t dnf_rider = (sess.player_rider_idx == 0u) ? 1u : 0u;
    sess.riders[dnf_rider].status = RM_RIDER_RETIRED;
    uint8_t dnf_pilot = sess.riders[dnf_rider].pilot_idx;
    sess.riders[sess.player_rider_idx].total_dist = FX_FROM_INT(25000);
    sess.riders[sess.player_rider_idx].lap = (int16_t)sess.total_laps;
    memset(&in, 0, sizeof(in)); rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_RESULTS, "champ race goes to results");
    CHECK(sess.champ.points[sess.selected_pilot_idx] == 25u, "P1 awards 25 points");
    CHECK(sess.champ.points[dnf_pilot] == 0u, "DNF awards 0 points");
}

static void test_career_rivalry_firing_superrival_and_save(void) {
    static RmSession sess;
    static RmFramebuffer fb;
    RmSessionConfig cfg = {
        RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_PC_ANIMATED, RM_DIFF_NORMAL, 3, 22u, 0x3030u, false, false, true, 100u
    };
    CHECK(rm_session_init_full(&sess, g_rm_static_tracks, RM_STATIC_TRACK_COUNT,
                               g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                               g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg),
          "init career test");

    RmInputState in;
    RmAudioState au;
    /* Main menu -> down x2 to CAREER MODE -> start -> Career Setup */
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_CAREER_SETUP, "enters career setup");

    /* Confirm setup -> Circuit Info */
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_CIRCUIT_INFO && sess.career.active, "career started");
    CHECK(sess.pilot_count == 23u, "career adds fictional pilot #23");
    CHECK(sess.bike_count == 6u, "career adds fictional bike RM-GP Proto");

    /* Export/Import Save round-trip */
    RmSaveData sd;
    CHECK(rm_session_export_save(&sess, &sd), "export career save");
    sess.champ.round_index = 10u;
    CHECK(rm_session_import_save(&sess, &sd), "import career save");
    CHECK(sess.champ.round_index == 0u && sess.pilot_count == 23u, "save round-trip restores career state");

    /* Qualifying -> Rival Select -> Pick rival 0 (A), win 1; pick rival 1 (B), win 1; return to A -> confirm_pending -> win 2nd -> swap */
    for (int race = 0; race < 3; ++race) {
        memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Practice row */
        memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Qual row */
        memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Qual */
        sess.phase = RM_RACE_ACTIVE; sess.race_frames = 1200u; sess.riders[0].lap = 1;
        memset(&in, 0, sizeof(in)); rm_session_step(&sess, &in, &fb, &au); /* Qual Results */
        memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Rival Select */
        CHECK(sess.screen == RM_SCREEN_RIVAL_SELECT, "career shows rival select");
        if (race == 0) {
            CHECK(sess.rival_candidate_count == sess.pilot_count - 1u, "can challenge any other rider regardless of bike tier");
        }
        if (race == 1) {
            /* Pick candidate 1 (different rival B) */
            memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au);
            memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
        } else if (race == 2) {
            /* Return to candidate 0 (rival A): must prompt confirmation with preserved win */
            uint8_t cand0 = sess.rival_candidates[0];
            CHECK(sess.rivalry.pilot_wins[cand0] == 1u, "rival A win count preserved after switching to B");
            memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
            CHECK(sess.rivalry.confirm_pending && sess.screen == RM_SCREEN_RIVAL_SELECT, "returning to rival A opens confirmation prompt");
            memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Confirm YES */
        } else {
            memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Race */
        }
        CHECK(sess.screen == RM_SCREEN_RACE && sess.rivalry.challenge_active, "race starts with active rival");

        /* Render a race frame and verify minimap + HUD rival indicator produce valid palette pixels */
        sess.phase = RM_RACE_ACTIVE;
        memset(&in, 0, sizeof(in)); rm_session_step(&sess, &in, &fb, &au);
        for (int i = 0; i < RM_SCREEN_W * RM_SCREEN_H; ++i) {
            if (fb.pixels[i] >= RM_PALETTE_SIZE) {
                CHECK(false, "career race with rival HUD pixel out of bounds");
                break;
            }
        }

        sess.riders[sess.player_rider_idx].total_dist = FX_FROM_INT(25000);
        sess.riders[sess.player_rider_idx].lap = (int16_t)sess.total_laps;
        memset(&in, 0, sizeof(in)); rm_session_step(&sess, &in, &fb, &au); /* Results */
        memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Standings */
        memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Event or Next */
        if (race == 2) {
            CHECK(sess.screen == RM_SCREEN_CAREER_EVENT && sess.career.offer_pending, "2nd win vs rival A opens team offer choice");
            CHECK(rm_get_bike_tier(&sess.bikes[sess.pilots[sess.selected_pilot_idx].bike_index]) < 4u, "team does not swap until player accepts offer");
            CHECK(sess.rivalry.pilot_wins[sess.rival_candidates[0]] == 0u, "resolved rivalry resets pilot_wins");
            memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Accept offer */
            CHECK(rm_get_bike_tier(&sess.bikes[sess.pilots[sess.selected_pilot_idx].bike_index]) >= 4u, "accepting offer promotes player to top bike");
        }
    }

    /* Simulate 3 consecutive races with 0 points (DNF) -> fired to lower-tier team */
    for (int r = 0; r < 3; ++r) {
        memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
        sess.phase = RM_RACE_ACTIVE; sess.race_frames = 1200u; sess.riders[0].lap = 1;
        memset(&in, 0, sizeof(in)); rm_session_step(&sess, &in, &fb, &au);
        memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
        memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
        if (sess.screen == RM_SCREEN_RIVAL_SELECT && sess.rivalry.confirm_pending) {
            memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
        }

        sess.phase = RM_RACE_ACTIVE;
        sess.riders[sess.player_rider_idx].status = RM_RIDER_RETIRED;
        sess.riders[sess.player_rider_idx].state_timer_frames = 0u;
        memset(&in, 0, sizeof(in)); rm_session_step(&sess, &in, &fb, &au);
        for (int f = 0; f < 30; ++f) {
            memset(&in, 0, sizeof(in)); rm_session_step(&sess, &in, NULL, &au);
        }
        memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Results */
        memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Standings */
        memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Event or Next */
        if (sess.screen == RM_SCREEN_CAREER_EVENT) {
            if (r == 2) {
                CHECK(rm_get_bike_tier(&sess.bikes[sess.pilots[sess.selected_pilot_idx].bike_index]) < 4u, "fired to lower tier after 3 zero-point races");
            }
            memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
        }
    }
}

static void test_directed_collision_and_post_crash_invuln(void) {
    /* 1. Rear-end collision asymmetry: B rear-ends A (bias = -100) -> B falls much more often than A */
    int fall_a = 0, fall_b = 0;
    for (uint32_t r = 0; r < 1000; ++r) {
        RmCollisionOutcome out = rm_collision_eval_directed(FX_FROM_MILLI(750), FX_FROM_MILLI(800), FX_FROM_MILLI(800), -100, r);
        if (out == RM_COLL_OUTCOME_FALL_A || out == RM_COLL_OUTCOME_FALL_BOTH) fall_a++;
        if (out == RM_COLL_OUTCOME_FALL_B || out == RM_COLL_OUTCOME_FALL_BOTH) fall_b++;
    }
    CHECK(fall_b > fall_a * 2, "rear-ending aggressor falls much more often than victim");

    /* 2. Post-crash invulnerability: blink_frames >= 150 on recovery */
    static RmSession sess;
    RmSessionConfig cfg = {
        RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_MEGADRIVE_CLASSIC, RM_DIFF_NORMAL, 3, 4u, 0x5555u, true, true, false, 100u
    };
    CHECK(rm_session_init(&sess, &g_rm_static_tracks[0], g_rm_static_bikes, RM_STATIC_BIKE_COUNT, g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg), "init invuln test");
    RmRiderState *ply = &sess.riders[sess.player_rider_idx];
    rm_rider_trigger_fall(ply, &sess.bikes[ply->bike_idx], FX_FROM_INT(15));
    CHECK(ply->status == RM_RIDER_CRASH_SLIDE, "rider enters crash slide");

    RmRiderControl ctrl = { true, false, 0, false, false };
    RmAudioState au;
    for (int f = 0; f < 90; ++f) {
        memset(&au, 0, sizeof(au));
        rm_physics_step_rider(&sess, sess.player_rider_idx, &ctrl, &au);
        if (ply->status == RM_RIDER_RECOVERING) break;
    }
    CHECK(ply->status == RM_RIDER_RECOVERING, "rider transitions to recovering");
    CHECK(ply->blink_frames >= 150u, "post-crash blink_frames grants >2s invulnerability");
}

static void test_qualifying_balance_and_crest_grass(void) {
    /* 1. Qualifying times on Jerez (index 3 if >= 4 tracks) should be realistic for standing-start 1 lap */
    static RmSession sess;
    static RmFramebuffer fb;
    RmSessionConfig cfg = {
        RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_PC_ANIMATED, RM_DIFF_NORMAL, 3, 22u, 0x2026u, false, false, true, 100u
    };
    CHECK(rm_session_init_full(&sess, g_rm_static_tracks, RM_STATIC_TRACK_COUNT,
                               g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                               g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg),
          "init qual balance test");

    RmInputState in;
    RmAudioState au;
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Practice row */
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Qual row */
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Start Qualifying */
    CHECK(sess.is_qualifying, "qualifying started");

    uint32_t min_ai = 0xFFFFFFFFu, max_ai = 0u;
    bool any_tie = false;
    for (uint8_t p = 0u; p < sess.champ.grid_count; ++p) {
        if (p == sess.selected_pilot_idx) continue;
        if (sess.champ.qual_ai_frames[p] < min_ai) min_ai = sess.champ.qual_ai_frames[p];
        if (sess.champ.qual_ai_frames[p] > max_ai) max_ai = sess.champ.qual_ai_frames[p];
        for (uint8_t q = (uint8_t)(p + 1u); q < sess.champ.grid_count; ++q) {
            if (q == sess.selected_pilot_idx) continue;
            if (sess.champ.qual_ai_ms[p] == sess.champ.qual_ai_ms[q]) any_tie = true;
        }
    }
    /* Standing-start lap on ~1.8km scaled circuit should be > 25s (1500 frames) and < 90s (5400 frames) */
    CHECK(min_ai > 1500u && max_ai < 5400u, "standing-start AI qualifying times are realistic");
    CHECK(!any_tie, "all AI qualifying millisecond times are unique");

    /* 2. Hill-crest background fill: fill fb with out-of-palette sentinel 255, render on crest/downhill, ensure no sentinel remains in y=24..195 */
    memset(fb.pixels, 255, sizeof(fb.pixels));
    sess.phase = RM_RACE_ACTIVE;
    sess.riders[0].z = FX_FROM_INT(400);
    rm_render_init_palette(&fb, sess.track.condition);
    rm_render_frame(&sess, &fb);
    bool stale_found = false;
    for (int32_t y = 24; y < 196; ++y) {
        for (int32_t x = 0; x < RM_SCREEN_W; ++x) {
            if (fb.pixels[y * RM_SCREEN_W + x] == 255u) {
                stale_found = true;
                break;
            }
        }
        if (stale_found) break;
    }
    CHECK(!stale_found, "no stale/unfilled pixels remain below horizon on hill crests");
}

static void test_controls_submenu_navigation(void) {
    static RmSession sess;
    static RmFramebuffer fb;
    RmSessionConfig cfg = {
        RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_PC_ANIMATED, RM_DIFF_NORMAL, 3, 22u, 0x2026u, false, false, true, 100u
    };
    CHECK(rm_session_init_full(&sess, g_rm_static_tracks, RM_STATIC_TRACK_COUNT,
                               g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                               g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg),
          "init controls test");

    RmInputState in;
    RmAudioState au;
    /* Main menu -> up to OPTIONS -> ENTER -> up x3 to CONTROLS -> ENTER */
    memset(&in, 0, sizeof(in)); in.menu_up_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_OPTIONS, "enters options");
    memset(&in, 0, sizeof(in)); in.menu_up_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.menu_up_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.menu_up_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_CONTROLS, "enters controls submenu");
    CHECK(sess.controls_ui.tab == 0u, "starts on keyboard tab");

    /* Switch tab to GAMEPAD */
    memset(&in, 0, sizeof(in)); in.menu_right_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.controls_ui.tab == 1u, "switches to gamepad tab");

    /* Enter waiting_bind on action 0 */
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.controls_ui.waiting_bind, "enters waiting_bind");
    sess.controls_ui.waiting_bind = false;

    /* Move to RESET DEFAULTS (cursor 8) and trigger reset_req */
    sess.controls_ui.cursor = 8u;
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.controls_ui.reset_req, "reset_req triggered");

    for (int i = 0; i < RM_SCREEN_W * RM_SCREEN_H; ++i) {
        if (fb.pixels[i] >= RM_PALETTE_SIZE) {
            CHECK(false, "controls screen pixel out of bounds");
            break;
        }
    }

    /* ESC returns to OPTIONS */
    memset(&in, 0, sizeof(in)); in.menu_back_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_OPTIONS, "ESC returns to options");
}

static void test_sound_submenu_and_volumes(void) {
    static RmSession sess;
    static RmFramebuffer fb;
    RmSessionConfig cfg = {
        RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_PC_ANIMATED, RM_DIFF_NORMAL, 3, 22u, 0x2026u, false, false, true, 100u
    };
    CHECK(rm_session_init_full(&sess, g_rm_static_tracks, RM_STATIC_TRACK_COUNT,
                               g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                               g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg),
          "init sound test");

    RmInputState in;
    RmAudioState au;
    /* Main menu -> up to OPTIONS -> ENTER -> up x2 to SOUND -> ENTER */
    memset(&in, 0, sizeof(in)); in.menu_up_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.menu_up_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.menu_up_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_SOUND, "enters sound submenu");
    CHECK(sess.sound.master_vol == 100u && sess.sound.fx_vol == 100u && sess.sound.music_vol == 80u, "default volumes set");

    /* Decrease MASTER by 5 -> 95 */
    memset(&in, 0, sizeof(in)); in.menu_left_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.sound.master_vol == 95u && sess.sound.dirty, "master volume decreases and sets dirty");
    CHECK(au.master_vol == 95u && au.trigger_gear_click, "audio_out receives updated master_vol and click");

    /* Move to FX -> decrease by 5 -> 95 */
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.menu_left_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.sound.fx_vol == 95u && au.fx_vol == 95u, "fx volume updates");

    /* Move to MUSIC -> increase by 5 -> 85 */
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.menu_right_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.sound.music_vol == 85u && au.music_vol == 85u, "music volume updates");

    for (int i = 0; i < RM_SCREEN_W * RM_SCREEN_H; ++i) {
        if (fb.pixels[i] >= RM_PALETTE_SIZE) {
            CHECK(false, "sound screen pixel out of bounds");
            break;
        }
    }

    /* ESC returns to OPTIONS */
    memset(&in, 0, sizeof(in)); in.menu_back_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_OPTIONS, "ESC returns to options");
}

static void test_close_rival_lateral_stability(void) {
    static RmSession sess;
    static RmFramebuffer fb;
    /* Uniform curve track AND straight track check: zero lateral sawtooth across 4m segment boundaries when player is offset */
    RmTrackSection sec_curve = {
        .length_m = FX_FROM_INT(400),
        .curve = FX_FROM_MILLI(650),
        .slope = 0,
        .grip_mod = FX_ONE,
        .banking = 0
    };
    RmTrackDef def_curve = {
        .id = "c_lat", .name = "CurveLat", .condition = RM_SURFACE_DRY,
        .base_grip = FX_ONE, .laps_default = 1, .section_count = 1, .sections = &sec_curve
    };
    RmSessionConfig cfg = {
        RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_MEGADRIVE_CLASSIC, RM_DIFF_NORMAL, 1, 4u, 0x1234u, true, true, false, 100u
    };
    CHECK(rm_session_init(&sess, &def_curve, g_rm_static_bikes, RM_STATIC_BIKE_COUNT, g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg),
          "init close rival lateral stability test");

    for (uint8_t i = 0; i < sess.rider_count; ++i) {
        if (i != sess.player_rider_idx && i != 1u) {
            sess.riders[i].status = RM_RIDER_RETIRED;
        }
    }
    sess.phase = RM_RACE_ACTIVE;
    sess.riders[sess.player_rider_idx].lateral_x = -FX_FROM_MILLI(650);
    sess.riders[1u].lateral_x = FX_FROM_MILLI(200);

    int32_t min_cx = 9999, max_cx = -9999;
    for (int step = 0; step < 32; ++step) {
        fx16_t pz = FX_FROM_MILLI(step * 500);
        sess.frame_count = (uint32_t)(step + 2);
        sess.riders[sess.player_rider_idx].z = pz;
        sess.riders[1u].z = pz + FX_FROM_INT(3); /* 3.0m ahead: crosses k0=0/1 & rel_z=1.5m clamp */

        rm_render_init_palette(&fb, sess.track.condition);
        rm_render_frame(&sess, &fb);

        int32_t min_x = 999, max_x = -1;
        for (int32_t y = 24; y < 196; ++y) {
            for (int32_t x = 0; x < RM_SCREEN_W; ++x) {
                uint8_t p = fb.pixels[y * RM_SCREEN_W + x];
                if (p >= 32u && p <= 43u) {
                    if (x < min_x) min_x = x;
                    if (x > max_x) max_x = x;
                }
            }
        }
        CHECK(max_x >= min_x, "close rival visible while player is laterally offset");
        int32_t cx = (min_x + max_x) / 2;
        if (cx < min_cx) min_cx = cx;
        if (cx > max_cx) max_cx = cx;
    }
    CHECK((max_cx - min_cx) <= 1, "close rival horizontal screen position has zero segment-boundary jitter");
}

static void test_career_challenges_boost_and_npc_endurance(void) {
    static RmSession sess;
    static RmFramebuffer fb;
    RmSessionConfig cfg = {
        RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_PC_ANIMATED, RM_DIFF_NORMAL, 3, 22u, 0x7777u, false, false, true, 100u
    };
    CHECK(rm_session_init_full(&sess, g_rm_static_tracks, RM_STATIC_TRACK_COUNT,
                               g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                               g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg),
          "init career challenge/endurance test");

    /* 1. NPC starts with ~45% endurance and retires after 2 typical falls; player survives 2 falls */
    rm_session_reset_race(&sess, true, true);
    RmRiderState *ply = &sess.riders[sess.player_rider_idx];
    RmRiderState *npc = &sess.riders[0];
    if (npc->is_player) npc = &sess.riders[1];
    fx16_t ply_max = sess.bikes[ply->bike_idx].endurance_max;
    fx16_t npc_max = sess.bikes[npc->bike_idx].endurance_max;
    CHECK(ply->endurance == ply_max, "player starts with 100% endurance");
    CHECK(npc->endurance < (npc_max >> 1) && npc->endurance > 0, "NPC starts with ~45% endurance (<50%)");

    for (int fall = 0; fall < 2; ++fall) {
        rm_rider_trigger_fall(npc, &sess.bikes[npc->bike_idx], FX_FROM_INT(24));
        npc->status = RM_RIDER_CRASH_SLIDE;
        npc->state_timer_frames = 0u;
        RmRiderControl c = {0};
        rm_physics_step_rider(&sess, (uint8_t)(npc - sess.riders), &c, NULL);

        rm_rider_trigger_fall(ply, &sess.bikes[ply->bike_idx], FX_FROM_INT(24));
        ply->status = RM_RIDER_CRASH_SLIDE;
        ply->state_timer_frames = 0u;
        rm_physics_step_rider(&sess, sess.player_rider_idx, &c, NULL);
    }
    CHECK(npc->status == RM_RIDER_RETIRED, "NPC retires (DNF) after 2 falls");
    CHECK(ply->status != RM_RIDER_RETIRED, "player survives 2 falls");

    /* 2. Career mode: Tier-4 bike gets ~33% seat challenges (not 100%), ~10% pride challenges, and weaker challengers get higher boost */
    RmInputState in;
    RmAudioState au;
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.career.active, "career active for challenge frequency test");

    /* Promote player to Tier 4 bike (index 0 = Aprilia RS-GP26) */
    sess.pilots[sess.selected_pilot_idx].bike_index = 0u;
    sess.champ.round_index = 1u;

    int seat_cnt = 0;
    int pride_cnt = 0;
    int free_cnt = 0;
    for (int trial = 0; trial < 100; ++trial) {
        sess.screen = RM_SCREEN_QUAL_RESULTS;
        sess.rivalry.challenge_active = false;
        memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
        if (sess.screen == RM_SCREEN_RIVAL_SELECT && sess.rivalry.confirm_pending) {
            memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
        }
        CHECK(sess.screen == RM_SCREEN_RIVAL_SELECT, "enters rival select");
        if (sess.rivalry.challenge_active && sess.rivalry.player_is_defender) {
            if (sess.rivalry_is_pride) {
                pride_cnt++;
            } else {
                seat_cnt++;
            }
            CHECK(sess.rivalry_pace_boost >= FX_FROM_MILLI(35) && sess.rivalry_pace_boost <= FX_FROM_MILLI(100),
                  "challenger receives valid pace boost");
        } else {
            free_cnt++;
            CHECK(sess.rival_candidate_count == sess.pilot_count - 1u, "unrestricted rival pick on tier-4 when not challenged");
        }
    }
    CHECK(seat_cnt >= 15 && seat_cnt <= 55, "tier-4 seat challenge rate is around 33% (not 100%)");
    CHECK(free_cnt >= 35, "player is free to challenge others in most rounds");
    CHECK(pride_cnt >= 1 && pride_cnt <= 25, "pride challenge occurs at low probability");

    /* 3. Pride challenge loss x2 does NOT swap player's bike/team */
    uint8_t orig_bike = sess.pilots[sess.selected_pilot_idx].bike_index;
    uint8_t pride_riv = 1u;
    if (pride_riv == sess.selected_pilot_idx) pride_riv = 2u;
    sess.rivalry.rival_pilot_id = pride_riv;
    sess.rivalry.challenge_active = true;
    sess.rivalry.player_is_defender = true;
    sess.rivalry_is_pride = true;
    sess.rivalry.pilot_wins[pride_riv] = 0u;
    sess.rivalry.pilot_losses[pride_riv] = 0u;

    for (int l = 0; l < 2; ++l) {
        sess.rivalry.challenge_active = true;
        sess.rivalry.player_is_defender = true;
        sess.rivalry_is_pride = true;
        sess.screen = RM_SCREEN_RIVAL_SELECT;
        memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
        if (sess.screen == RM_SCREEN_RIVAL_SELECT && sess.rivalry.confirm_pending) {
            memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
        }
        sess.phase = RM_RACE_ACTIVE;
        sess.riders[sess.player_rider_idx].status = RM_RIDER_RETIRED;
        sess.riders[sess.player_rider_idx].state_timer_frames = 0u;
        for (uint8_t i = 0u; i < sess.rider_count; ++i) {
            if (sess.riders[i].pilot_idx == pride_riv) {
                sess.riders[i].total_dist = FX_FROM_INT(25000);
                sess.riders[i].lap = (int16_t)sess.total_laps;
            }
        }
        memset(&in, 0, sizeof(in)); rm_session_step(&sess, &in, &fb, &au);
        for (int f = 0; f < 30; ++f) {
            memset(&in, 0, sizeof(in)); rm_session_step(&sess, &in, NULL, &au);
        }
        memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Results */
        CHECK(sess.screen == RM_SCREEN_RESULTS, "pride duel race finishes");
        memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Standings */
        memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Event or Next */
        if (sess.screen == RM_SCREEN_CAREER_EVENT) {
            memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
        }
    }
    CHECK(sess.pilots[sess.selected_pilot_idx].bike_index == orig_bike, "losing pride duel 2x does NOT swap player bike");
}

static void test_lap_flash_flags_status_and_ai_braking(void) {
    /* 1. Pilot country_code presence */
    bool saw_au = false, saw_tr = false, saw_za = false, saw_jp = false;
    for (uint8_t i = 0u; i < RM_STATIC_PILOT_COUNT; ++i) {
        const char *cc = g_rm_static_pilots[i].country_code;
        CHECK(cc[0] >= 'A' && cc[0] <= 'Z' && cc[1] >= 'A' && cc[1] <= 'Z', "pilot has 2-letter country_code");
        if (cc[0] == 'A' && cc[1] == 'U') saw_au = true;
        if (cc[0] == 'T' && cc[1] == 'R') saw_tr = true;
        if (cc[0] == 'Z' && cc[1] == 'A') saw_za = true;
        if (cc[0] == 'J' && cc[1] == 'P') saw_jp = true;
    }
    CHECK(saw_au && saw_tr && saw_za && saw_jp, "pilots include AU/TR/ZA/JP nationalities");

    /* 2. Lap flash + delta calculation */
    static RmSession sess;
    static RmFramebuffer fb;
    RmSessionConfig cfg = {
        RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_MEGADRIVE_CLASSIC, RM_DIFF_NORMAL, 3, 4u, 0x5555u, true, true, false, 100u
    };
    CHECK(rm_session_init_full(&sess, g_rm_static_tracks, RM_STATIC_TRACK_COUNT,
                               g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                               g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg), "init lap flash test");
    sess.phase = RM_RACE_ACTIVE;
    RmRiderState *ply = &sess.riders[sess.player_rider_idx];
    ply->z = sess.track.total_length_m - FX_FROM_MILLI(500);
    ply->speed_mps = FX_FROM_INT(60);
    sess.race_frames = 3599u; /* ~60.0s lap 1 */
    sess.lap_start_frames = 0u;

    RmInputState in;
    RmAudioState au;
    memset(&in, 0, sizeof(in));
    in.throttle = true;
    rm_session_step(&sess, &in, &fb, &au);
    CHECK(ply->lap == 1, "player completed lap 1");
    CHECK(sess.lap_flash_frames == 180u, "lap flash set to 3s (180 frames)");
    CHECK(sess.best_lap_ms == sess.last_lap_ms && sess.best_lap_ms > 0u, "best_lap_ms recorded");

    /* Lap 2 faster (50s -> negative delta) */
    ply->z = sess.track.total_length_m - FX_FROM_MILLI(500);
    ply->speed_mps = FX_FROM_INT(60);
    sess.race_frames = sess.lap_start_frames + 2999u;
    rm_session_step(&sess, &in, &fb, &au);
    CHECK(ply->lap == 2, "player completed lap 2");
    CHECK(sess.last_lap_has_delta, "lap 2 has delta vs best lap");
    CHECK(sess.last_lap_delta_ms < 0, "faster lap 2 produces negative green delta");

    /* 3. Career/Championship status screen navigation & any-button exit */
    RmSessionConfig cfg_menu = {
        RM_MODE_CHAMPIONSHIP, RM_TRANS_AUTO, RM_BG_PC_ANIMATED, RM_DIFF_NORMAL, 3, 6u, 0x7777u, false, false, true, 100u
    };
    CHECK(rm_session_init_full(&sess, g_rm_static_tracks, RM_STATIC_TRACK_COUNT,
                               g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                               g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg_menu), "init status screen test");
    sess.screen = RM_SCREEN_CIRCUIT_INFO;
    sess.champ.active = true;
    sess.champ.total_rounds = 22u;
    sess.menu_cursor = 0u;

    memset(&in, 0, sizeof(in)); in.start_pressed = true;
    rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_CAREER_STATUS, "cursor 0 enters career/championship status screen");
    for (int i = 0; i < RM_SCREEN_W * RM_SCREEN_H; ++i) {
        if (fb.pixels[i] >= RM_PALETTE_SIZE) {
            CHECK(false, "status screen pixel out of 64-color palette");
            break;
        }
    }

    memset(&in, 0, sizeof(in)); in.menu_up_pressed = true;
    rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_CIRCUIT_INFO, "any button exits status screen");

    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true;
    rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.menu_cursor == 1u, "circuit info moves to practice laps option");
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true;
    rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.menu_cursor == 2u, "circuit info moves to start qualifying option");

    /* 4. AI kinematic braking: does not brake 95m before a medium corner at 55 m/s */
    RmTrackSection ai_secs[3] = {
        { .length_m = FX_FROM_INT(120), .curve = 0, .slope = 0, .grip_mod = FX_ONE, .banking = 0 },
        { .length_m = FX_FROM_INT(120), .curve = FX_FROM_MILLI(450), .slope = 0, .grip_mod = FX_ONE, .banking = 0 },
        { .length_m = FX_FROM_INT(120), .curve = -FX_FROM_MILLI(450), .slope = 0, .grip_mod = FX_ONE, .banking = 0 }
    };
    RmTrackDef ai_def = {
        .id = "ai_brk", .name = "AI Brake", .condition = RM_SURFACE_DRY,
        .base_grip = FX_ONE, .laps_default = 1, .section_count = 3, .sections = ai_secs
    };
    RmSessionConfig cfg_ai = {
        RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_MEGADRIVE_CLASSIC, RM_DIFF_NORMAL, 1, 2u, 0x9999u, true, true, false, 100u
    };
    CHECK(rm_session_init(&sess, &ai_def, g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                          g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg_ai), "init AI braking test");
    sess.riders[0].z = FX_FROM_INT(25); /* 95m before medium corner */
    sess.riders[0].speed_mps = FX_FROM_INT(55);
    sess.riders[0].lateral_x = 0;
    RmRiderControl ctrl;
    rm_ai_compute_control(&sess, 0u, &ctrl);
    CHECK(!ctrl.brake, "AI does not brake prematurely 95m before medium corner");
}

static void test_weather_system(void) {
    static RmSession sess;
    static RmFramebuffer fb;
    RmSessionConfig cfg = {
        RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_PC_ANIMATED, RM_DIFF_NORMAL, 3, 22u, 0x13579BDFu, false, false, true, 100u
    };
    CHECK(rm_session_init_full(&sess, g_rm_static_tracks, RM_STATIC_TRACK_COUNT,
                               g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                               g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg),
          "init weather test");

    /* 1. Championship round weather distribution (~42.5% Sunny, ~42.5% Cloudy, ~15% Rain) + persistence */
    RmInputState in;
    RmAudioState au;
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_CIRCUIT_INFO, "enters circuit info for weather test");

    int counts[3] = {0, 0, 0};
    for (int r = 0; r < 600; ++r) {
        sess.champ.round_index = 0u;
        sess.screen = RM_SCREEN_STANDINGS;
        memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, NULL, &au);
        CHECK(sess.screen == RM_SCREEN_CIRCUIT_INFO, "advances to circuit info");
        CHECK((uint8_t)sess.weather == sess.champ.round_weather && (uint8_t)sess.weather <= 2u,
              "round_weather matches session.weather");
        counts[(uint8_t)sess.weather]++;
    }
    CHECK(counts[RM_WEATHER_SUNNY] > 200 && counts[RM_WEATHER_SUNNY] < 310, "sunny ~42.5% over 600 rounds");
    CHECK(counts[RM_WEATHER_CLOUDY] > 200 && counts[RM_WEATHER_CLOUDY] < 310, "cloudy ~42.5% over 600 rounds");
    CHECK(counts[RM_WEATHER_RAIN] > 55 && counts[RM_WEATHER_RAIN] < 130, "rain ~15% over 600 rounds");

    /* Weather persists from CIRCUIT_INFO -> Qualifying -> Race and across Save/Load */
    sess.champ.round_weather = (uint8_t)RM_WEATHER_RAIN;
    sess.weather = RM_WEATHER_RAIN;
    sess.track.weather = RM_WEATHER_RAIN;
    sess.track.condition = RM_SURFACE_WET;
    RmSaveData sd;
    CHECK(rm_session_export_save(&sess, &sd), "export save with rain");
    sess.weather = RM_WEATHER_SUNNY;
    CHECK(rm_session_import_save(&sess, &sd), "import save restores rain");
    CHECK(sess.weather == RM_WEATHER_RAIN && sess.track.weather == RM_WEATHER_RAIN,
          "save/load preserves round_weather");

    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Practice row */
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Qual row */
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Qual */
    CHECK(sess.is_qualifying && sess.weather == RM_WEATHER_RAIN && sess.track.weather == RM_WEATHER_RAIN,
          "qualifying keeps round weather");
    sess.phase = RM_RACE_ACTIVE; sess.race_frames = 1200u; sess.riders[0].lap = 1;
    memset(&in, 0, sizeof(in)); rm_session_step(&sess, &in, &fb, &au); /* Qual Results */
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Race */
    CHECK(sess.screen == RM_SCREEN_RACE && !sess.is_qualifying && sess.weather == RM_WEATHER_RAIN,
          "champ race keeps round weather");

    /* 2. Quick Race weather selector */
    CHECK(rm_session_init_full(&sess, g_rm_static_tracks, RM_STATIC_TRACK_COUNT,
                               g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                               g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg),
          "re-init for quick race weather selector");
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Select Pilot */
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au); /* Select Track */
    CHECK(sess.screen == RM_SCREEN_SELECT_TRACK && sess.menu_cursor == 0u, "select track starts on circuit row");
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.menu_cursor == 1u, "moves to weather row");
    memset(&in, 0, sizeof(in)); in.menu_right_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.quick_weather == RM_WEATHER_CLOUDY, "cycles SUNNY -> CLOUDY");
    memset(&in, 0, sizeof(in)); in.menu_right_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.quick_weather == RM_WEATHER_RAIN, "cycles CLOUDY -> RAIN");
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_RACE && sess.weather == RM_WEATHER_RAIN && sess.track.weather == RM_WEATHER_RAIN,
          "quick race launches with selected RAIN weather");

    /* 3. Physics hierarchy across SUNNY, CLOUDY, RAIN */
    RmTrackSection straight_sec = {
        .length_m = FX_FROM_INT(400), .curve = 0, .slope = 0, .grip_mod = FX_ONE, .banking = 0
    };
    RmTrackDef def_str = {
        .id = "w_str", .name = "WeatherStraight", .condition = RM_SURFACE_DRY,
        .base_grip = FX_ONE, .laps_default = 1, .section_count = 1, .sections = &straight_sec
    };
    RmSessionConfig cfg_phys = {
        RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_PC_ANIMATED, RM_DIFF_NORMAL, 1, 2u, 0x1234u, true, true, false, 100u
    };
    fx16_t accel_dist[3], brake_spd[3], top_spd[3], lat_pos[3], eff_grip[3];
    for (int wi = 0; wi < 3; ++wi) {
        RmSession sp;
        CHECK(rm_session_init(&sp, &def_str, g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                              g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg_phys), "init phys weather");
        sp.weather = (RmWeather)wi;
        sp.track.weather = (RmWeather)wi;
        sp.track.condition = (wi == RM_WEATHER_RAIN) ? RM_SURFACE_WET : RM_SURFACE_DRY;
        RmRiderState *p = &sp.riders[sp.player_rider_idx];
        p->lateral_x = 0;

        /* Acceleration from rest (90 frames) */
        for (int f = 0; f < 90; ++f) {
            RmRiderControl c = { true, false, 0, false, false };
            rm_physics_step_rider(&sp, sp.player_rider_idx, &c, NULL);
        }
        accel_dist[wi] = p->total_dist;

        /* Top speed (1000 frames from 320 km/h) */
        p->speed_mps = rm_kmh_to_mps(FX_FROM_INT(320));
        p->gear = 6u;
        for (int f = 0; f < 600; ++f) {
            RmRiderControl c = { true, false, 0, false, false };
            rm_physics_step_rider(&sp, sp.player_rider_idx, &c, NULL);
        }
        top_spd[wi] = p->speed_mps;

        /* Braking from 70 m/s for 45 frames */
        p->speed_mps = FX_FROM_INT(70);
        for (int f = 0; f < 45; ++f) {
            RmRiderControl c = { false, true, 0, false, false };
            rm_physics_step_rider(&sp, sp.player_rider_idx, &c, NULL);
        }
        brake_spd[wi] = p->speed_mps;

        /* Lateral steering response from 50 m/s (coasting, no accel difference) for 30 frames */
        p->speed_mps = FX_FROM_INT(50);
        p->lateral_x = 0;
        p->lateral_vel = 0;
        p->lean = 0;
        for (int f = 0; f < 30; ++f) {
            RmRiderControl c = { false, false, FX_ONE, false, false };
            rm_physics_step_rider(&sp, sp.player_rider_idx, &c, NULL);
        }
        lat_pos[wi] = p->lateral_x;

        RmTrackSample smp;
        rm_track_sample(&sp.track, 0, &smp);
        eff_grip[wi] = rm_physics_compute_effective_grip(&sp.track, &smp, &sp.bikes[p->bike_idx], 0);
    }
    CHECK(accel_dist[RM_WEATHER_SUNNY] > accel_dist[RM_WEATHER_CLOUDY] &&
          accel_dist[RM_WEATHER_CLOUDY] > accel_dist[RM_WEATHER_RAIN],
          "accel distance: SUNNY > CLOUDY > RAIN");
    CHECK(brake_spd[RM_WEATHER_SUNNY] < brake_spd[RM_WEATHER_CLOUDY] &&
          brake_spd[RM_WEATHER_CLOUDY] < brake_spd[RM_WEATHER_RAIN],
          "braking scrub: SUNNY slows most, CLOUDY slightly less, RAIN least");
    CHECK(top_spd[RM_WEATHER_SUNNY] == top_spd[RM_WEATHER_CLOUDY] &&
          top_spd[RM_WEATHER_SUNNY] > top_spd[RM_WEATHER_RAIN],
          "top speed: SUNNY == CLOUDY > RAIN");
    CHECK(lat_pos[RM_WEATHER_SUNNY] == lat_pos[RM_WEATHER_CLOUDY] &&
          lat_pos[RM_WEATHER_SUNNY] > lat_pos[RM_WEATHER_RAIN],
          "steering response: SUNNY == CLOUDY > RAIN");
    CHECK(eff_grip[RM_WEATHER_SUNNY] > eff_grip[RM_WEATHER_CLOUDY] &&
          eff_grip[RM_WEATHER_CLOUDY] > eff_grip[RM_WEATHER_RAIN],
          "effective grip: SUNNY > CLOUDY > RAIN");

    /* 4. Render validation across all 3 weather states (sky colors distinct & pixels < 64) */
    uint16_t sky_cram[3];
    for (int wi = 0; wi < 3; ++wi) {
        sess.screen = RM_SCREEN_RACE;
        sess.phase = RM_RACE_ACTIVE;
        sess.weather = (RmWeather)wi;
        sess.track.weather = (RmWeather)wi;
        sess.track.condition = (wi == RM_WEATHER_RAIN) ? RM_SURFACE_WET : RM_SURFACE_DRY;
        sess.riders[sess.player_rider_idx].speed_mps = FX_FROM_INT(65);
        sess.riders[sess.player_rider_idx].warn_smoke = true;
        sess.rain_tick = 17u;
        rm_render_init_palette_weather(&fb, sess.weather);
        rm_render_frame(&sess, &fb);
        sky_cram[wi] = fb.cram[0];
        for (int i = 0; i < RM_SCREEN_W * RM_SCREEN_H; ++i) {
            if (fb.pixels[i] >= RM_PALETTE_SIZE) {
                CHECK(false, "weather race framebuffer pixel out of 64-color palette");
                break;
            }
        }
    }
    CHECK(sky_cram[0] != sky_cram[1] && sky_cram[1] != sky_cram[2] && sky_cram[0] != sky_cram[2],
          "SUNNY, CLOUDY, and RAIN have distinct sky CRAM colors");
}

static void test_new_features(void) {
    RmSession sess;
    RmFramebuffer fb;
    RmSessionConfig cfg = {
        .mode = RM_MODE_SINGLE_RACE,
        .transmission = RM_TRANS_AUTO,
        .bg_mode = RM_BG_PC_ANIMATED,
        .difficulty = RM_DIFF_NORMAL,
        .game_speed_pct = 100u,
        .laps = 2u,
        .rng_seed = 0x12345678u
    };

    /* 1. Career mode unique rider number reassignment (#10 -> Marini gets #13) */
    CHECK(rm_session_init_full(&sess, g_rm_static_tracks, RM_STATIC_TRACK_COUNT,
                               g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                               g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg),
          "init session for new features test");

    /* Find Marini (#10) index in base roster */
    int32_t marini_idx = -1;
    for (uint8_t i = 0u; i < sess.pilot_count; ++i) {
        if (sess.pilots[i].number == 10u) {
            marini_idx = (int32_t)i;
            break;
        }
    }
    CHECK(marini_idx >= 0, "base roster contains #10");

    /* Enter Career Setup, set number = 10, confirm */
    sess.screen = RM_SCREEN_MAIN_MENU;
    sess.menu_cursor = 2u; /* CAREER MODE */
    sess.has_career_save = false;
    RmInputState in;
    memset(&in, 0, sizeof(in));
    in.start_pressed = true;
    rm_session_step(&sess, &in, NULL, NULL);
    CHECK(sess.screen == RM_SCREEN_CAREER_SETUP, "entered career setup");

    /* Hold UP on name letter (setup_cursor = 0, 'P') -> rapid repeat */
    sess.setup_cursor = 0u;
    sess.setup_name[0] = 'A';
    for (int f = 0; f < 40; ++f) {
        memset(&in, 0, sizeof(in));
        in.menu_up_pressed = (f == 0);
        in.menu_up_held = true;
        rm_session_step(&sess, &in, NULL, NULL);
    }
    CHECK(sess.setup_name[0] == 'H', "holding UP rapidly advances name letters (A -> H in 40f)");

    /* Hold DOWN on number (setup_cursor = 12) -> rapid repeat */
    sess.setup_cursor = 12u;
    sess.setup_number = 50u;
    for (int f = 0; f < 40; ++f) {
        memset(&in, 0, sizeof(in));
        in.menu_down_pressed = (f == 0);
        in.menu_down_held = true;
        rm_session_step(&sess, &in, NULL, NULL);
    }
    CHECK(sess.setup_number == 43u, "holding DOWN rapidly decrements pilot number (50 -> 43 in 40f)");

    sess.setup_number = 10u;
    sess.setup_cursor = 13u; /* START */
    memset(&in, 0, sizeof(in));
    in.start_pressed = true;
    rm_session_step(&sess, &in, NULL, NULL);
    CHECK(sess.career.active && sess.career.player_number == 10u, "career started with player #10");
    CHECK(sess.pilots[marini_idx].number == 13u, "Marini #10 reassigned to #13 (skipping #11 and #12)");

    /* Verify zero duplicate numbers across all pilots */
    bool dup_found = false;
    for (uint8_t i = 0u; i < sess.pilot_count; ++i) {
        for (uint8_t j = (uint8_t)(i + 1u); j < sess.pilot_count; ++j) {
            if (sess.pilots[i].number == sess.pilots[j].number) {
                dup_found = true;
            }
        }
    }
    CHECK(!dup_found, "no duplicate pilot numbers in career grid");

    /* Returning to Quick Race restores base numbers */
    sess.screen = RM_SCREEN_MAIN_MENU;
    sess.menu_cursor = 0u;
    rm_session_step(&sess, &in, NULL, NULL);
    CHECK(sess.pilots[marini_idx].number == 10u, "base pilot number #10 restored on Quick Race");

    /* 2. Countdown 4-light sequence (240f) & grid engine revving */
    sess.screen = RM_SCREEN_RACE;
    rm_session_reset_race(&sess, true, false);
    CHECK(sess.phase == RM_RACE_COUNTDOWN && sess.countdown_frames == 240u,
          "countdown starts at 240 frames");

    uint32_t beep1_frames[4] = {0};
    uint32_t beep1_count = 0u;
    uint32_t beep2_count = 0u;
    fx16_t rpm_after_throttle = 0;
    fx16_t rpm_after_release = 0;
    bool throttle_audio_during_cd = false;

    for (uint32_t f = 0u; f < 240u; ++f) {
        memset(&in, 0, sizeof(in));
        in.throttle = (f < 45u); /* rev for first 45 frames, then release */
        RmAudioState au;
        memset(&au, 0, sizeof(au));
        rm_session_step(&sess, &in, NULL, &au);

        if (f == 44u) {
            rpm_after_throttle = sess.riders[sess.player_rider_idx].rpm;
            throttle_audio_during_cd = au.engine_throttle;
        }
        if (f == 100u) {
            rpm_after_release = sess.riders[sess.player_rider_idx].rpm;
        }
        if (au.countdown_beep == 1u && beep1_count < 4u) {
            beep1_frames[beep1_count++] = f;
        }
        if (au.countdown_beep == 2u) {
            beep2_count++;
        }
    }
    CHECK(rpm_after_throttle > FX_FROM_MILLI(800), "holding throttle revs engine on grid");
    CHECK(throttle_audio_during_cd, "engine_throttle active during countdown");
    CHECK(rpm_after_release < rpm_after_throttle && rpm_after_release == FX_FROM_MILLI(180),
          "releasing throttle drops RPM back to idle");
    CHECK(beep1_count == 3u && beep1_frames[0] == 60u && beep1_frames[1] == 120u && beep1_frames[2] == 180u,
          "3 red-light beeps fire at frames 60, 120, 180 (first 60f silent)");
    CHECK(beep2_count == 1u && sess.phase == RM_RACE_ACTIVE && sess.start_light_go_frames == 60u,
          "GO beep fires at end of countdown and sets 60f green light window");

    /* Render validation for larger main menu & start lights */
    sess.screen = RM_SCREEN_MAIN_MENU;
    rm_menu_render(&sess, &fb);
    for (int i = 0; i < RM_SCREEN_W * RM_SCREEN_H; ++i) {
        if (fb.pixels[i] >= RM_PALETTE_SIZE) {
            CHECK(false, "main menu framebuffer pixel out of 64-color palette");
            break;
        }
    }
    sess.screen = RM_SCREEN_RACE;
    sess.phase = RM_RACE_COUNTDOWN;
    sess.countdown_frames = 100u;
    rm_render_init_palette_weather(&fb, sess.weather);
    rm_render_frame(&sess, &fb);
    for (int i = 0; i < RM_SCREEN_W * RM_SCREEN_H; ++i) {
        if (fb.pixels[i] >= RM_PALETTE_SIZE) {
            CHECK(false, "countdown start-lights pixel out of 64-color palette");
            break;
        }
    }

    /* 3. High-speed off-track direct crash probability (~15%) + ballistic slide + margin */
    uint32_t high_speed_crashes = 0u;
    bool ballistic_ok = false;
    for (int trial = 0; trial < 300; ++trial) {
        rm_session_reset_race(&sess, true, true);
        RmRiderState *ply = &sess.riders[sess.player_rider_idx];
        ply->lateral_x = FX_FROM_MILLI(1275);
        ply->lateral_vel = FX_FROM_INT(2);
        ply->speed_mps = FX_FROM_INT(80);
        ply->lean = 0;
        ply->off_track_checked = false;
        RmRiderControl ctrl;
        memset(&ctrl, 0, sizeof(ctrl));
        ctrl.throttle = true;
        ctrl.steer = 0;
        rm_physics_step_rider(&sess, sess.player_rider_idx, &ctrl, NULL);
        if (ply->status == RM_RIDER_CRASH_SLIDE) {
            high_speed_crashes++;
            if (!ballistic_ok) {
                fx16_t lat_at_fall = ply->lateral_x;
                fx16_t vel_at_fall = ply->lateral_vel;
                for (int sf = 0; sf < 10; ++sf) {
                    rm_physics_step_rider(&sess, sess.player_rider_idx, &ctrl, NULL);
                }
                ballistic_ok = (ply->lateral_x > lat_at_fall) && (ply->lateral_vel < vel_at_fall);
            }
        }
    }
    CHECK(high_speed_crashes >= 25u && high_speed_crashes <= 70u,
          "high-speed steep off-track crash rate is ~15%");
    CHECK(ballistic_ok, "crash slide continues ballistically outward without bouncing back");

    /* Margin check: just past kerb (1.05..1.25) never triggers direct crash */
    uint32_t margin_crashes = 0u;
    for (int trial = 0; trial < 50; ++trial) {
        rm_session_reset_race(&sess, true, true);
        RmRiderState *ply = &sess.riders[sess.player_rider_idx];
        ply->lateral_x = FX_FROM_MILLI(1100);
        ply->lateral_vel = FX_FROM_INT(2);
        ply->speed_mps = FX_FROM_INT(80);
        ply->off_track_checked = false;
        RmRiderControl ctrl;
        memset(&ctrl, 0, sizeof(ctrl));
        ctrl.throttle = true;
        rm_physics_step_rider(&sess, sess.player_rider_idx, &ctrl, NULL);
        if (ply->status == RM_RIDER_CRASH_SLIDE) margin_crashes++;
    }
    CHECK(margin_crashes == 0u, "margin just past kerb (1.10..1.25) does not trigger direct crash");

    /* Stricter conditions: braking, leaning inward, shallow exit angle, or low speed -> 0 crashes */
    uint32_t strict_crashes = 0u;
    for (int mode = 0; mode < 4; ++mode) {
        for (int trial = 0; trial < 30; ++trial) {
            rm_session_reset_race(&sess, true, true);
            RmRiderState *ply = &sess.riders[sess.player_rider_idx];
            ply->lateral_x = FX_FROM_MILLI(1275);
            ply->lateral_vel = (mode == 2) ? FX_FROM_MILLI(400) : FX_FROM_INT(2);
            ply->speed_mps = (mode == 3) ? FX_FROM_INT(15) : FX_FROM_INT(80);
            ply->lean = (mode == 1) ? -FX_FROM_MILLI(600) : 0;
            ply->off_track_checked = false;
            RmRiderControl ctrl;
            memset(&ctrl, 0, sizeof(ctrl));
            ctrl.brake = (mode == 0);
            ctrl.steer = (mode == 1) ? -FX_ONE : 0;
            rm_physics_step_rider(&sess, sess.player_rider_idx, &ctrl, NULL);
            if (ply->status == RM_RIDER_CRASH_SLIDE) strict_crashes++;
        }
    }
    CHECK(strict_crashes == 0u, "braking, inward lean, shallow angle, or low speed never triggers direct crash");

    /* Staying off-track does not re-roll every frame */
    rm_session_reset_race(&sess, true, true);
    RmRiderState *ply = &sess.riders[sess.player_rider_idx];
    ply->lateral_x = FX_FROM_MILLI(1350);
    ply->speed_mps = FX_FROM_INT(80);
    ply->off_track_checked = true;
    uint32_t repeat_crashes = 0u;
    for (int f = 0; f < 60; ++f) {
        RmRiderControl ctrl;
        memset(&ctrl, 0, sizeof(ctrl));
        ctrl.throttle = true;
        rm_physics_step_rider(&sess, sess.player_rider_idx, &ctrl, NULL);
        if (ply->status == RM_RIDER_CRASH_SLIDE) repeat_crashes++;
    }
    CHECK(repeat_crashes == 0u, "off-track check does not re-roll while staying off-track");
}

static void test_practice_laps_and_qual_hud(void) {
    static RmSession sess;
    static RmFramebuffer fb;
    RmSessionConfig cfg = {
        RM_MODE_SINGLE_RACE, RM_TRANS_AUTO, RM_BG_PC_ANIMATED, RM_DIFF_NORMAL, 3, 22u, 0x4242u, false, false, true, 100u
    };
    CHECK(rm_session_init_full(&sess, g_rm_static_tracks, RM_STATIC_TRACK_COUNT,
                               g_rm_static_bikes, RM_STATIC_BIKE_COUNT,
                               g_rm_static_pilots, RM_STATIC_PILOT_COUNT, &cfg),
          "init practice test");

    RmInputState in;
    RmAudioState au;
    /* Main menu -> Career Mode -> Confirm Career Setup -> Career Round (RM_SCREEN_CIRCUIT_INFO) */
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_CIRCUIT_INFO && sess.career.active, "enters career round screen");
    CHECK(!sess.practice_pick_open && sess.practice_laps == 3u, "practice picker closed with default 3 laps");

    /* Move to Practice Laps (row 1) and open picker */
    memset(&in, 0, sizeof(in)); in.menu_down_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.menu_cursor == 1u, "cursor moves to Practice Laps");
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.practice_pick_open, "practice picker opens on Start");

    /* Cycle down 3 -> 2 -> 1 -> wrap to 10 -> wrap to 1 -> 2 */
    memset(&in, 0, sizeof(in)); in.menu_left_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.practice_laps == 2u, "left decrements practice_laps to 2");
    memset(&in, 0, sizeof(in)); in.menu_left_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.practice_laps == 1u, "left decrements practice_laps to 1");
    memset(&in, 0, sizeof(in)); in.menu_left_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.practice_laps == 10u, "left wraps 1 -> 10");
    memset(&in, 0, sizeof(in)); in.menu_right_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.practice_laps == 1u, "right wraps 10 -> 1");

    /* ESC closes picker and stays on RM_SCREEN_CIRCUIT_INFO */
    memset(&in, 0, sizeof(in)); in.menu_back_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_CIRCUIT_INFO && !sess.practice_pick_open && sess.menu_cursor == 1u,
          "back closes practice picker on circuit info");

    /* Re-open, set 10 laps, start practice and check 10-lap HUD rendering */
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    memset(&in, 0, sizeof(in)); in.menu_left_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.practice_laps == 10u, "set 10 practice laps");
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_RACE && sess.is_practice && !sess.is_qualifying, "practice started");
    CHECK(sess.rider_count == 1u && sess.total_laps == 10u, "practice is solo with 10 laps");
    CHECK((uint8_t)sess.weather == sess.champ.round_weather, "practice keeps round weather");

    sess.phase = RM_RACE_ACTIVE;
    sess.riders[0].lap = 9; /* 10/10 HUD check */
    memset(&in, 0, sizeof(in)); rm_session_step(&sess, &in, &fb, &au);
    for (int i = 0; i < RM_SCREEN_W * RM_SCREEN_H; ++i) {
        if (fb.pixels[i] >= RM_PALETTE_SIZE) {
            CHECK(false, "10-lap practice HUD pixel out of palette");
            break;
        }
    }

    /* Fall / severe excess in practice never damages bike endurance */
    RmRiderState *ply = &sess.riders[0];
    const RmBikeSpec *pbk = &sess.bikes[ply->bike_idx];
    ply->endurance = FX_FROM_INT(5);
    rm_rider_trigger_fall(ply, pbk, FX_FROM_INT(25));
    RmRiderControl pctrl;
    memset(&pctrl, 0, sizeof(pctrl));
    rm_physics_step_rider(&sess, 0u, &pctrl, NULL);
    CHECK(ply->endurance == pbk->endurance_max, "practice keeps bike endurance at 100%");
    ply->status = RM_RIDER_RACING;
    ply->blink_frames = 0u;

    /* Complete practice -> RM_RACE_FINISHED -> Enter returns to CIRCUIT_INFO on START QUALIFYING */
    ply->lap = (int16_t)sess.total_laps;
    memset(&in, 0, sizeof(in)); rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.phase == RM_RACE_FINISHED && sess.screen == RM_SCREEN_RACE, "practice finishes in-race");
    for (int i = 0; i < RM_SCREEN_W * RM_SCREEN_H; ++i) {
        if (fb.pixels[i] >= RM_PALETTE_SIZE) {
            CHECK(false, "practice finish overlay pixel out of palette");
            break;
        }
    }
    sess.finish_guard_frames = 0u;
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_CIRCUIT_INFO && !sess.is_practice && sess.menu_cursor == 2u,
          "exiting practice returns to circuit info on Start Qualifying");
    CHECK(sess.champ.round_index == 0u && sess.career.zero_pts_streak == 0u,
          "practice does not advance round or affect career streak");

    /* Start Qualifying from cursor 2 and verify HUD palette */
    memset(&in, 0, sizeof(in)); in.start_pressed = true; rm_session_step(&sess, &in, &fb, &au);
    CHECK(sess.screen == RM_SCREEN_RACE && sess.is_qualifying && !sess.is_practice, "qualifying starts from row 2");
    for (int i = 0; i < RM_SCREEN_W * RM_SCREEN_H; ++i) {
        if (fb.pixels[i] >= RM_PALETTE_SIZE) {
            CHECK(false, "qualifying HUD pixel out of palette");
            break;
        }
    }
}

int main(void) {
    test_fixed_math();
    test_track_validation_and_json();
    test_curve_excess_and_skill_mitigation();
    test_collision_table();
    test_600_frame_simulation();
    test_close_rival_size_stability();
    test_close_rival_lateral_stability();
    test_menu_navigation_and_22_tracks();
    test_dnf_last_place_and_breakdown_overlay();
    test_game_speed_percentage();
    test_circuit_flag_curbs_and_tones();
    test_championship_qualifying_and_points();
    test_career_rivalry_firing_superrival_and_save();
    test_career_challenges_boost_and_npc_endurance();
    test_directed_collision_and_post_crash_invuln();
    test_qualifying_balance_and_crest_grass();
    test_controls_submenu_navigation();
    test_sound_submenu_and_volumes();
    test_lap_flash_flags_status_and_ai_braking();
    test_weather_system();
    test_new_features();
    test_practice_laps_and_qual_hud();

    if (g_failures == 0) {
        printf("[PASS] All RetroMoto core unit tests passed.\n");
        return 0;
    }
    fprintf(stderr, "[FAIL] %d test(s) failed.\n", g_failures);
    return 1;
}
