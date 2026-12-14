#include "game.h"
#include "track.h"
#include "physics.h"
#include "ai.h"
#include "sprites.h"
#ifndef RM_NO_SOFT_RENDER
#include "render.h"
#include "menu_render.h"
#endif

#define RM_COUNTDOWN_TOTAL_FRAMES 240u

static RmWeather roll_champ_weather(RmRng *rng) {
    uint32_t r = rm_rng_permille(rng);
    if (r < 425u) return RM_WEATHER_SUNNY;
    if (r < 850u) return RM_WEATHER_CLOUDY;
    return RM_WEATHER_RAIN;
}

static void sync_session_weather(RmSession *session, RmWeather w) {
    if ((uint8_t)w > (uint8_t)RM_WEATHER_RAIN) w = RM_WEATHER_SUNNY;
    session->weather = w;
    session->track.weather = w;
    session->track.condition = (w == RM_WEATHER_RAIN) ? RM_SURFACE_WET : RM_SURFACE_DRY;
}

static void update_standings(RmSession *session) {
    for (uint8_t i = 0; i < session->rider_count; ++i) {
        uint8_t rank = 1u;
        const RmRiderState *a = &session->riders[i];
        bool a_ret = (a->status == RM_RIDER_RETIRED);
        for (uint8_t j = 0; j < session->rider_count; ++j) {
            if (i == j) continue;
            const RmRiderState *b = &session->riders[j];
            bool b_ret = (b->status == RM_RIDER_RETIRED);
            if (a_ret && !b_ret) {
                rank++;
            } else if (!a_ret && b_ret) {
                continue;
            } else if (b->total_dist > a->total_dist) {
                rank++;
            } else if (b->total_dist == a->total_dist && j < i) {
                rank++;
            }
        }
        session->riders[i].race_pos = rank;
    }
}

uint8_t rm_get_bike_tier(const RmBikeSpec *bike) {
    if (bike == NULL) return 0u;
    if (bike->top_speed_kmh >= FX_FROM_INT(352)) return 4u;
    if (bike->top_speed_kmh >= FX_FROM_INT(350)) return 3u;
    if (bike->top_speed_kmh >= FX_FROM_INT(346)) return 2u;
    if (bike->top_speed_kmh >= FX_FROM_INT(342)) return 1u;
    return 0u;
}

bool rm_session_init_full(RmSession *session,
                          const RmTrackDef *track_defs,
                          uint8_t track_count,
                          const RmBikeSpec *bikes,
                          uint8_t bike_count,
                          const RmPilotSpec *pilots,
                          uint8_t pilot_count,
                          const RmSessionConfig *cfg) {
    if (session == NULL || track_defs == NULL || track_count == 0u ||
        bikes == NULL || pilots == NULL || cfg == NULL) {
        return false;
    }
    if (bike_count == 0u || bike_count > RM_MAX_BIKES ||
        pilot_count < 2u || pilot_count > RM_MAX_PILOTS ||
        track_count > RM_MAX_TRACKS) {
        return false;
    }

    rm_memset(session, 0, sizeof(*session));
    rm_sprites_init();

    session->track_count = track_count;
    for (uint8_t t = 0u; t < track_count; ++t) {
        session->track_defs[t] = track_defs[t];
#ifndef RM_STATIC_TRACK_ROM
        uint16_t sc = track_defs[t].section_count;
        if (sc > RM_MAX_SECTIONS) sc = RM_MAX_SECTIONS;
        for (uint16_t s = 0u; s < sc; ++s) {
            session->track_sections_pool[t][s] = track_defs[t].sections[s];
        }
        session->track_defs[t].sections = session->track_sections_pool[t];
#else
        session->track_defs[t].sections = track_defs[t].sections;
#endif
    }

    /* Default to Jerez (round 04 -> index 3 if >= 4 tracks, else 0) */
    session->selected_track_idx = (track_count >= 4u) ? 3u : 0u;
    if (!rm_track_build(&session->track, &session->track_defs[session->selected_track_idx])) {
        return false;
    }
    session->quick_weather = (session->track.condition == RM_SURFACE_WET) ? RM_WEATHER_RAIN : RM_WEATHER_SUNNY;
    sync_session_weather(session, session->quick_weather);

    session->mode = cfg->mode;
    session->transmission = cfg->transmission;
    session->bg_mode = cfg->bg_mode;
    session->difficulty = cfg->difficulty;
    session->game_speed_pct = (cfg->game_speed_pct >= 50u && cfg->game_speed_pct <= 120u)
                                  ? cfg->game_speed_pct
                                  : 100u;
    session->total_laps = (cfg->laps > 0u) ? cfg->laps : session->track.laps_default;
    session->rubber_band_strength = FX_FROM_MILLI(30);
    rm_rng_seed(&session->rng, cfg->rng_seed);

    session->base_bike_count = bike_count;
    session->bike_count = bike_count;
    for (uint8_t i = 0; i < bike_count; ++i) {
        session->bikes[i] = bikes[i];
    }

    session->base_pilot_count = pilot_count;
    session->pilot_count = pilot_count;
    session->selected_pilot_idx = 0u;
    for (uint8_t i = 0; i < pilot_count; ++i) {
        session->pilots[i] = pilots[i];
        session->base_pilot_numbers[i] = pilots[i].number;
        if (pilots[i].is_player) {
            session->selected_pilot_idx = i;
        }
    }

    rm_strncpy(session->setup_name, "PLAYER", sizeof(session->setup_name));
    session->setup_number = 99u;

    static const char *const def_keys[RM_CTRL_ACT_COUNT] = {
        "UP", "DOWN", "LEFT", "RIGHT", "Z", "X", "P", "R"
    };
    static const char *const def_pads[RM_CTRL_ACT_COUNT] = {
        "RT", "LT", "LX-", "LX+", "RB", "LB", "START", "BACK"
    };
    for (uint8_t k = 0u; k < RM_CTRL_ACT_COUNT; ++k) {
        rm_strncpy(session->controls_ui.key_labels[k], def_keys[k], 12);
        rm_strncpy(session->controls_ui.pad_labels[k], def_pads[k], 12);
    }

    session->sound.master_vol = 100u;
    session->sound.fx_vol = 100u;
    session->sound.music_vol = 80u;

    if (cfg->race_rider_count >= 4u && cfg->race_rider_count <= pilot_count) {
        session->race_rider_count = cfg->race_rider_count;
    } else if (cfg->race_rider_count > pilot_count) {
        session->race_rider_count = pilot_count;
    } else {
        session->race_rider_count = (pilot_count < 8u) ? pilot_count : 8u;
    }
    if (session->race_rider_count > RM_MAX_RIDERS) {
        session->race_rider_count = RM_MAX_RIDERS;
    }

    session->practice_laps = 3u;
    session->is_practice = false;
    session->practice_pick_open = false;

    session->screen = cfg->start_in_menu ? RM_SCREEN_MAIN_MENU : RM_SCREEN_RACE;
    rm_session_reset_race(session, cfg->skip_pre_grid, cfg->skip_countdown);
    return true;
}

bool rm_session_init(RmSession *session,
                     const RmTrackDef *track_def,
                     const RmBikeSpec *bikes,
                     uint8_t bike_count,
                     const RmPilotSpec *pilots,
                     uint8_t pilot_count,
                     const RmSessionConfig *cfg) {
    return rm_session_init_full(session, track_def, 1u, bikes, bike_count, pilots, pilot_count, cfg);
}

void rm_session_reset_race(RmSession *session, bool skip_pre_grid, bool skip_countdown) {
    session->is_practice = false;
    uint8_t count = session->race_rider_count;
    if (count == 0u) count = (session->pilot_count < 8u) ? session->pilot_count : 8u;
    if (session->pilot_count >= 4u && count < 4u) count = 4u;
    if (count > session->pilot_count) count = session->pilot_count;
    if (count > RM_MAX_RIDERS) count = RM_MAX_RIDERS;
    session->rider_count = count;

    /* Pick player = selected_pilot_idx, plus rivals spread across the roster */
    uint8_t chosen[RM_MAX_RIDERS];
    uint8_t c_idx = 0u;
    chosen[c_idx++] = session->selected_pilot_idx;

    uint8_t step = (session->pilot_count > count && count > 1u)
                       ? (uint8_t)((session->pilot_count - 1u) / (count - 1u))
                       : 1u;
    if (step == 0u) step = 1u;

    for (uint8_t p = 0u; p < session->pilot_count && c_idx < count; p = (uint8_t)(p + step)) {
        if (p == session->selected_pilot_idx) continue;
        chosen[c_idx++] = p;
    }
    for (uint8_t p = 0u; p < session->pilot_count && c_idx < count; ++p) {
        bool dup = false;
        for (uint8_t k = 0u; k < c_idx; ++k) {
            if (chosen[k] == p) { dup = true; break; }
        }
        if (!dup) chosen[c_idx++] = p;
    }

    /* Place player at back of grid (slot count-1) for exciting overtakes */
    session->player_rider_idx = (uint8_t)(count - 1u);

    for (uint8_t slot = 0u; slot < count; ++slot) {
        /* Grid order: best rivals at front (slot 0..count-2), player at slot count-1 */
        uint8_t p_idx = (slot == session->player_rider_idx) ? chosen[0] : chosen[slot + 1u];
        RmRiderState *r = &session->riders[slot];
        rm_memset(r, 0, sizeof(*r));
        r->pilot_idx = p_idx;
        r->bike_idx = session->pilots[p_idx].bike_index;
        if (r->bike_idx >= session->bike_count) r->bike_idx = 0u;
        r->is_player = (slot == session->player_rider_idx);
        r->status = RM_RIDER_RACING;
        r->gear = 1u;
        r->rpm = FX_FROM_MILLI(180);
        r->endurance = r->is_player
            ? session->bikes[r->bike_idx].endurance_max
            : fx_mul(session->bikes[r->bike_idx].endurance_max, FX_FROM_MILLI(450));

        /* Grid stagger: 6m spacing */
        fx16_t start_offset = FX_FROM_INT((int32_t)(count - 1u - slot) * 6 + 12);
        r->z = start_offset;
        r->total_dist = start_offset;
        r->lateral_x = ((slot & 1u) == 0u) ? -FX_FROM_MILLI(320) : FX_FROM_MILLI(320);
    }

    session->frame_count = 0u;
    session->race_frames = 0u;
    session->rain_tick = 0u;
    session->lap_start_frames = 0u;
    session->bg_scroll_x = 0;
    session->bg_toast_frames = 0u;
    session->trans_toast_frames = 0u;
    session->lap_rec_toast_frames = 0u;
    session->lap_rec_toast_ms = 0u;
    session->best_lap_ms = 0u;
    session->last_lap_ms = 0u;
    session->last_lap_delta_ms = 0;
    session->lap_flash_frames = 0u;
    session->last_lap_has_delta = false;

    session->start_light_go_frames = 0u;
    if (skip_pre_grid && skip_countdown) {
        session->phase = RM_RACE_ACTIVE;
        session->countdown_frames = 0u;
    } else if (skip_pre_grid) {
        session->phase = RM_RACE_COUNTDOWN;
        session->countdown_frames = RM_COUNTDOWN_TOTAL_FRAMES;
    } else {
        session->phase = RM_RACE_PRE_GRID;
        session->countdown_frames = RM_COUNTDOWN_TOTAL_FRAMES;
    }

    update_standings(session);
}

static void restore_base_roster(RmSession *session) {
    if (session->base_bike_count > 0u && session->base_bike_count <= RM_MAX_BIKES) {
        session->bike_count = session->base_bike_count;
    }
    if (session->base_pilot_count > 0u && session->base_pilot_count <= RM_MAX_PILOTS) {
        session->pilot_count = session->base_pilot_count;
        for (uint8_t i = 0u; i < session->base_pilot_count; ++i) {
            session->pilots[i].number = session->base_pilot_numbers[i];
        }
    }
    if (session->selected_pilot_idx >= session->pilot_count) {
        session->selected_pilot_idx = 0u;
    }
}

static uint8_t find_next_free_number(const RmSession *session, uint8_t start_num) {
    for (uint8_t offset = 1u; offset <= 98u; ++offset) {
        uint8_t cand = (uint8_t)(((start_num - 1u + offset) % 99u) + 1u);
        bool used = false;
        for (uint8_t j = 0u; j < session->pilot_count; ++j) {
            if (session->pilots[j].number == cand) {
                used = true;
                break;
            }
        }
        if (!used) {
            return cand;
        }
    }
    return start_num;
}

static void start_championship(RmSession *session, bool is_career) {
    restore_base_roster(session);
    rm_memset(&session->champ, 0, sizeof(session->champ));
    rm_memset(&session->rivalry, 0, sizeof(session->rivalry));
    rm_memset(&session->career, 0, sizeof(session->career));

    session->champ.active = true;
    session->champ.round_index = 0u;
    session->champ.total_rounds = (session->track_count >= 22u) ? 22u : session->track_count;
    session->champ_end_is_victory = false;
    session->rivalry_is_pride = false;
    session->rivalry_pace_boost = 0;

    if (is_career) {
        session->mode = RM_MODE_STORY;
        if (session->bike_count < RM_MAX_BIKES) {
            uint8_t bidx = session->bike_count++;
            RmBikeSpec *proto = &session->bikes[bidx];
            rm_memset(proto, 0, sizeof(*proto));
            rm_strncpy(proto->id, "rm_gp_proto", sizeof(proto->id));
            rm_strncpy(proto->name, "RM Proto", sizeof(proto->name));
            proto->top_speed_kmh = FX_FROM_INT(347);
            proto->accel = FX_FROM_MILLI(980);
            proto->braking = FX_FROM_MILLI(990);
            proto->grip = FX_FROM_MILLI(940);
            proto->endurance_max = FX_FROM_INT(97);
            proto->gear_top_ratio[0] = FX_FROM_MILLI(340);
            proto->gear_top_ratio[1] = FX_FROM_MILLI(500);
            proto->gear_top_ratio[2] = FX_FROM_MILLI(650);
            proto->gear_top_ratio[3] = FX_FROM_MILLI(790);
            proto->gear_top_ratio[4] = FX_FROM_MILLI(910);
            proto->gear_top_ratio[5] = FX_ONE;
        }
        if (session->pilot_count < RM_MAX_PILOTS) {
            uint8_t pidx = session->pilot_count++;
            RmPilotSpec *pp = &session->pilots[pidx];
            rm_memset(pp, 0, sizeof(*pp));
            rm_strncpy(pp->id, "career_player", sizeof(pp->id));
            rm_strncpy(pp->name, session->setup_name[0] ? session->setup_name : "PLAYER", sizeof(pp->name));
            for (int k = 0; k < 3; ++k) {
                char ch = pp->name[k];
                if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
                pp->tag[k] = (ch >= 'A' && ch <= 'Z') ? ch : 'P';
            }
            pp->tag[3] = '\0';
            rm_strncpy(pp->team_name, "RetroMoto", sizeof(pp->team_name));
            rm_strncpy(pp->country_code, "ES", sizeof(pp->country_code));
            pp->skill = FX_FROM_MILLI(890);
            pp->aggression = FX_FROM_MILLI(750);
            pp->bike_index = (uint8_t)(session->bike_count - 1u);
            pp->livery_id = 3u;
            pp->livery_pattern = 2u;
            pp->number = (session->setup_number >= 1u && session->setup_number <= 99u) ? session->setup_number : 99u;
            pp->champ_pos = pidx + 1u;
            pp->color_primary = RM_MD_COLOR(0, 5, 5);
            pp->color_sec1 = RM_MD_COLOR(7, 7, 7);
            pp->color_sec2 = RM_MD_COLOR(7, 6, 0);
            pp->color_sec3 = RM_MD_COLOR(1, 1, 2);
            pp->is_player = true;

            /* Guarantee unique rider numbers across the grid */
            for (uint8_t i = 0u; i < pidx; ++i) {
                if (session->pilots[i].number == pp->number) {
                    session->pilots[i].number = find_next_free_number(session, pp->number);
                }
            }

            session->selected_pilot_idx = pidx;
            session->career.active = true;
            rm_strncpy(session->career.player_name, pp->name, sizeof(session->career.player_name));
            session->career.player_number = pp->number;
            session->career.player_pilot_idx = pidx;
        }
    } else {
        session->mode = RM_MODE_CHAMPIONSHIP;
        session->career.active = false;
    }

    session->champ.grid_count = session->pilot_count;
    if (session->champ.grid_count > RM_MAX_RIDERS) {
        session->champ.grid_count = RM_MAX_RIDERS;
    }

    session->selected_track_idx = 0u;
    RmWeather w = roll_champ_weather(&session->rng);
    session->champ.round_weather = (uint8_t)w;
    rm_track_build(&session->track, &session->track_defs[0]);
    sync_session_weather(session, w);
    session->screen = RM_SCREEN_CIRCUIT_INFO;
    session->menu_cursor = 0u;
    session->is_practice = false;
    session->practice_pick_open = false;
    if (session->practice_laps < 1u || session->practice_laps > 10u) {
        session->practice_laps = 3u;
    }
}

static uint32_t estimate_ai_qual_ms(RmSession *session, uint8_t pilot_idx) {
    const RmPilotSpec *pilot = &session->pilots[pilot_idx];
    uint8_t b_idx = (pilot->bike_index < session->bike_count) ? pilot->bike_index : 0u;
    const RmBikeSpec *bike = &session->bikes[b_idx];
    const RmTrack *tr = &session->track;

    fx16_t top_mps = fx_mul(rm_kmh_to_mps(bike->top_speed_kmh), rm_weather_top_speed_mul(tr->weather));
    fx16_t pace = FX_FROM_MILLI(860) + fx_mul(pilot->skill, FX_FROM_MILLI(130));
    static const fx16_t diff_mult[4] = {
        FX_FROM_MILLI(860), FX_FROM_MILLI(950), FX_FROM_MILLI(1020), FX_FROM_MILLI(1090)
    };
    pace = fx_mul(pace, diff_mult[session->difficulty & 3u]);

    /* Deterministic +/-2.0% variance per pilot */
    uint32_t roll = rm_rng_next(&session->rng) % 41u; /* 0..40 */
    fx16_t var_mod = FX_FROM_MILLI(980 + (int32_t)roll);
    pace = fx_mul(pace, var_mod);

    fx16_t cur_mps = FX_FROM_INT(4);
    fx16_t total_sec = 0;
    fx16_t skill_grip = FX_FROM_MILLI(920) + fx_mul(pilot->skill, FX_FROM_MILLI(120));
    fx16_t eff_grip = fx_mul(fx_mul(tr->base_grip, bike->grip), skill_grip);
    eff_grip = fx_mul(eff_grip, rm_weather_grip_mul(tr->weather));
    fx16_t base_acc = fx_mul(fx_mul(FX_FROM_MILLI(17500), bike->accel), rm_weather_accel_mul(tr->weather));
    fx16_t brake_acc = fx_mul(fx_mul(FX_FROM_INT(29), bike->braking), rm_weather_brake_mul(tr->weather));
    fx16_t corner_factor = (tr->weather == RM_WEATHER_RAIN) ? FX_FROM_MILLI(430) : FX_FROM_MILLI(480);

    for (uint16_t s = 0u; s < tr->seg_count; ++s) {
        fx16_t c0 = fx_abs(tr->segs[s].curve);
        fx16_t c1 = fx_abs(tr->segs[(s + 4u) % tr->seg_count].curve);
        fx16_t c2 = fx_abs(tr->segs[(s + 9u) % tr->seg_count].curve);
        fx16_t max_curve = fx_max(c0, fx_max(c1, c2));

        fx16_t target_mps = fx_mul(top_mps, pace);
        if (max_curve > FX_FROM_MILLI(180)) {
            fx16_t ratio = fx_div(fx_mul(eff_grip, corner_factor), max_curve);
            fx16_t safe = fx_clamp(fx_sqrt(ratio), FX_FROM_MILLI(340), pace);
            fx16_t corner_mps = fx_mul(top_mps, safe);
            if (corner_mps < target_mps) target_mps = corner_mps;
        }

        fx16_t dt_seg = fx_div(tr->seg_length_m, fx_max(cur_mps, FX_FROM_INT(8)));
        if (cur_mps < target_mps) {
            fx16_t spd_ratio = fx_div(cur_mps, top_mps);
            fx16_t aero_factor = fx_max(FX_FROM_MILLI(180), FX_ONE - fx_mul(spd_ratio, FX_FROM_MILLI(650)));
            cur_mps = fx_min(target_mps, cur_mps + fx_mul(fx_mul(base_acc, aero_factor), dt_seg));
        } else if (cur_mps > target_mps) {
            cur_mps = fx_max(target_mps, cur_mps - fx_mul(brake_acc, dt_seg));
        }
        total_sec += dt_seg;
    }

    uint32_t ms = (uint32_t)(((int64_t)total_sec * 1000 + 32768) >> 16);
    ms = (ms * 92u) / 100u; /* Qualifying push pace */
    uint8_t pct = (session->game_speed_pct >= 50u && session->game_speed_pct <= 120u)
                      ? session->game_speed_pct
                      : 100u;
    ms = (ms * 100u + (pct / 2u)) / pct;
    ms += (rm_rng_next(&session->rng) % 250u);
    if (ms < 5000u) ms = 5000u;
    return ms;
}

static void start_qualifying(RmSession *session) {
    session->selected_track_idx = session->champ.round_index;
    rm_track_build(&session->track, &session->track_defs[session->selected_track_idx]);
    sync_session_weather(session, (RmWeather)session->champ.round_weather);

    uint8_t count = session->champ.grid_count;
    if (count == 0u || count > session->pilot_count) count = session->pilot_count;
    session->champ.grid_count = count;

    for (uint8_t p = 0u; p < count; ++p) {
        if (p == session->selected_pilot_idx) {
            session->champ.qual_ai_ms[p] = 0u;
            session->champ.qual_ai_frames[p] = 0u;
        } else {
            uint32_t ms = estimate_ai_qual_ms(session, p);
            /* Ensure every AI rider has a unique millisecond time */
            for (;;) {
                bool dup = false;
                for (uint8_t q = 0u; q < p; ++q) {
                    if (q != session->selected_pilot_idx && session->champ.qual_ai_ms[q] == ms) {
                        dup = true;
                        break;
                    }
                }
                if (!dup) break;
                ms += 1u + (rm_rng_next(&session->rng) % 19u);
            }
            session->champ.qual_ai_ms[p] = ms;
            session->champ.qual_ai_frames[p] = (ms * 60u + 500u) / 1000u;
        }
    }

    session->is_qualifying = true;
    session->is_practice = false;
    session->practice_pick_open = false;
    session->rider_count = 1u;
    session->player_rider_idx = 0u;
    session->total_laps = 1u;

    RmRiderState *r = &session->riders[0];
    rm_memset(r, 0, sizeof(*r));
    r->pilot_idx = session->selected_pilot_idx;
    r->bike_idx = session->pilots[r->pilot_idx].bike_index;
    if (r->bike_idx >= session->bike_count) r->bike_idx = 0u;
    r->is_player = true;
    r->status = RM_RIDER_RACING;
    r->gear = 1u;
    r->rpm = FX_FROM_MILLI(180);
    r->endurance = session->bikes[r->bike_idx].endurance_max;
    r->z = 0;
    r->total_dist = 0;
    r->lateral_x = 0;
    r->race_pos = 1u;

    session->frame_count = 0u;
    session->race_frames = 0u;
    session->rain_tick = 0u;
    session->lap_start_frames = 0u;
    session->finish_guard_frames = 0u;
    session->lap_rec_toast_frames = 0u;
    session->lap_rec_toast_ms = 0u;
    session->best_lap_ms = 0u;
    session->last_lap_ms = 0u;
    session->last_lap_delta_ms = 0;
    session->lap_flash_frames = 0u;
    session->last_lap_has_delta = false;
    session->bg_scroll_x = 0;
    session->phase = RM_RACE_COUNTDOWN;
    session->countdown_frames = RM_COUNTDOWN_TOTAL_FRAMES;
    session->start_light_go_frames = 0u;
    session->screen = RM_SCREEN_RACE;
}

static void start_practice(RmSession *session) {
    session->selected_track_idx = session->champ.round_index;
    rm_track_build(&session->track, &session->track_defs[session->selected_track_idx]);
    sync_session_weather(session, (RmWeather)session->champ.round_weather);

    session->is_qualifying = false;
    session->is_practice = true;
    session->practice_pick_open = false;
    session->rider_count = 1u;
    session->player_rider_idx = 0u;
    if (session->practice_laps < 1u || session->practice_laps > 10u) {
        session->practice_laps = 3u;
    }
    session->total_laps = session->practice_laps;

    RmRiderState *r = &session->riders[0];
    rm_memset(r, 0, sizeof(*r));
    r->pilot_idx = session->selected_pilot_idx;
    r->bike_idx = session->pilots[r->pilot_idx].bike_index;
    if (r->bike_idx >= session->bike_count) r->bike_idx = 0u;
    r->is_player = true;
    r->status = RM_RIDER_RACING;
    r->gear = 1u;
    r->rpm = FX_FROM_MILLI(180);
    r->endurance = session->bikes[r->bike_idx].endurance_max;
    r->z = 0;
    r->total_dist = 0;
    r->lateral_x = 0;
    r->race_pos = 1u;

    session->frame_count = 0u;
    session->race_frames = 0u;
    session->rain_tick = 0u;
    session->lap_start_frames = 0u;
    session->finish_guard_frames = 0u;
    session->lap_rec_toast_frames = 0u;
    session->lap_rec_toast_ms = 0u;
    session->best_lap_ms = 0u;
    session->last_lap_ms = 0u;
    session->last_lap_delta_ms = 0;
    session->lap_flash_frames = 0u;
    session->last_lap_has_delta = false;
    session->bg_scroll_x = 0;
    session->phase = RM_RACE_COUNTDOWN;
    session->countdown_frames = RM_COUNTDOWN_TOTAL_FRAMES;
    session->start_light_go_frames = 0u;
    session->screen = RM_SCREEN_RACE;
}

static void finish_qualifying(RmSession *session, bool dnf) {
    uint8_t count = session->champ.grid_count;
    if (count > RM_MAX_RIDERS) count = RM_MAX_RIDERS;
    uint32_t ply_frames = dnf ? 0xFFFFFFFFu : session->race_frames;
    uint32_t ply_ms = dnf ? 0xFFFFFFFFu : (session->race_frames * 1000u + 30u) / 60u;

    for (uint8_t i = 0u; i < count; ++i) {
        session->champ.grid_pilot_order[i] = i;
        session->champ.qual_times_frames[i] = (i == session->selected_pilot_idx)
                                                  ? ply_frames
                                                  : session->champ.qual_ai_frames[i];
        session->champ.qual_times_ms[i] = (i == session->selected_pilot_idx)
                                              ? ply_ms
                                              : session->champ.qual_ai_ms[i];
    }

    for (uint8_t i = 1u; i < count; ++i) {
        uint8_t kp = session->champ.grid_pilot_order[i];
        uint32_t kf = session->champ.qual_times_frames[i];
        uint32_t km = session->champ.qual_times_ms[i];
        int32_t j = (int32_t)i - 1;
        while (j >= 0 && session->champ.qual_times_ms[j] > km) {
            session->champ.grid_pilot_order[j + 1] = session->champ.grid_pilot_order[j];
            session->champ.qual_times_frames[j + 1] = session->champ.qual_times_frames[j];
            session->champ.qual_times_ms[j + 1] = session->champ.qual_times_ms[j];
            j--;
        }
        session->champ.grid_pilot_order[j + 1] = kp;
        session->champ.qual_times_frames[j + 1] = kf;
        session->champ.qual_times_ms[j + 1] = km;
    }

    session->is_qualifying = false;
    session->menu_cursor = 0u;
    session->screen = RM_SCREEN_QUAL_RESULTS;
}

static fx16_t compute_rider_quality(const RmPilotSpec *p, const RmBikeSpec *b) {
    fx16_t norm_skill = fx_clamp(fx_div(p->skill - FX_FROM_MILLI(700), FX_FROM_MILLI(270)), 0, FX_ONE);
    fx16_t norm_speed = fx_clamp(fx_div(b->top_speed_kmh - FX_FROM_INT(339), FX_FROM_INT(17)), 0, FX_ONE);
    fx16_t norm_grip = fx_clamp(fx_div(b->grip - FX_FROM_MILLI(910), FX_FROM_MILLI(170)), 0, FX_ONE);
    fx16_t bike_q = (norm_speed + norm_grip) >> 1;
    return (norm_skill + bike_q) >> 1;
}

static fx16_t compute_challenger_boost(const RmPilotSpec *p, const RmBikeSpec *b) {
    fx16_t q = compute_rider_quality(p, b);
    fx16_t boost = FX_FROM_MILLI(35);
    if (q < FX_FROM_MILLI(650)) {
        boost += fx_mul(FX_FROM_MILLI(650) - q, FX_FROM_MILLI(100));
    }
    return fx_clamp(boost, FX_FROM_MILLI(35), FX_FROM_MILLI(100));
}

static void prepare_rival_screen(RmSession *session) {
    uint8_t ply_idx = session->selected_pilot_idx;
    uint8_t ply_bike = session->pilots[ply_idx].bike_index;
    uint8_t ply_tier = rm_get_bike_tier(&session->bikes[ply_bike]);

    session->rival_candidate_count = 0u;
    session->menu_cursor = 0u;
    session->rivalry.confirm_pending = false;
    session->rivalry.confirm_cursor = 0u;
    session->rivalry.challenge_active = false;
    session->rivalry.player_is_defender = false;
    session->rivalry_is_pride = false;
    session->rivalry_pace_boost = 0;

    if (session->career.super_rival_active) {
        uint8_t sr_idx = session->career.super_rival_pilot_idx;
        session->rivalry.rival_pilot_id = sr_idx;
        session->rivalry.wins = session->rivalry.pilot_wins[sr_idx];
        session->rivalry.losses = session->rivalry.pilot_losses[sr_idx];
        session->rivalry.challenge_active = true;
        session->rivalry.player_is_defender = true;
    } else if (ply_tier >= 3u && rm_rng_permille(&session->rng) < 330u) {
        /* Desirable bike: 33% chance an AI on a lower-tier bike challenges for your seat */
        uint8_t pool[RM_MAX_PILOTS];
        uint8_t pool_cnt = 0u;
        uint8_t best_riv = 0u;
        bool has_best = false;
        fx16_t best_skill = -1;
        for (uint8_t p = 0u; p < session->pilot_count; ++p) {
            if (p == ply_idx) continue;
            uint8_t pt = rm_get_bike_tier(&session->bikes[session->pilots[p].bike_index]);
            if (pt < ply_tier) {
                if (!has_best || session->pilots[p].skill > best_skill) {
                    best_skill = session->pilots[p].skill;
                    best_riv = p;
                    has_best = true;
                }
                if (session->pilots[p].skill >= FX_FROM_MILLI(780)) {
                    pool[pool_cnt++] = p;
                }
            }
        }
        if (pool_cnt > 0u || has_best) {
            uint8_t chosen = (pool_cnt > 0u) ? pool[rm_rng_next(&session->rng) % pool_cnt] : best_riv;
            session->rivalry.rival_pilot_id = chosen;
            session->rivalry.wins = session->rivalry.pilot_wins[chosen];
            session->rivalry.losses = session->rivalry.pilot_losses[chosen];
            session->rivalry.challenge_active = true;
            session->rivalry.player_is_defender = true;
            session->rivalry_is_pride = false;
            session->rivalry_pace_boost = compute_challenger_boost(&session->pilots[chosen],
                                                                   &session->bikes[session->pilots[chosen].bike_index]);
        }
    } else if (session->champ.round_index >= 1u && rm_rng_permille(&session->rng) < 100u) {
        /* Low chance (10%): strong rider or better-bike rider challenges for pride (no swap on loss) */
        uint8_t pool[RM_MAX_PILOTS];
        uint8_t pool_cnt = 0u;
        for (uint8_t p = 0u; p < session->pilot_count; ++p) {
            if (p == ply_idx) continue;
            uint8_t pt = rm_get_bike_tier(&session->bikes[session->pilots[p].bike_index]);
            if (session->pilots[p].skill >= FX_FROM_MILLI(850) || pt > ply_tier) {
                pool[pool_cnt++] = p;
            }
        }
        if (pool_cnt > 0u) {
            uint8_t chosen = pool[rm_rng_next(&session->rng) % pool_cnt];
            session->rivalry.rival_pilot_id = chosen;
            session->rivalry.wins = session->rivalry.pilot_wins[chosen];
            session->rivalry.losses = session->rivalry.pilot_losses[chosen];
            session->rivalry.challenge_active = true;
            session->rivalry.player_is_defender = true;
            session->rivalry_is_pride = true;
            session->rivalry_pace_boost = compute_challenger_boost(&session->pilots[chosen],
                                                                   &session->bikes[session->pilots[chosen].bike_index]);
        }
    }

    if (!session->rivalry.challenge_active) {
        /* Free selection among all other riders */
        for (uint8_t p = 0u; p < session->pilot_count; ++p) {
            if (p == ply_idx) continue;
            session->rival_candidates[session->rival_candidate_count++] = p;
        }
    }
    session->screen = RM_SCREEN_RIVAL_SELECT;
}

static void start_champ_race(RmSession *session) {
    sync_session_weather(session, (RmWeather)session->champ.round_weather);
    session->is_qualifying = false;
    session->is_practice = false;
    session->practice_pick_open = false;
    uint8_t count = session->champ.grid_count;
    if (count > RM_MAX_RIDERS) count = RM_MAX_RIDERS;
    session->rider_count = count;
    session->total_laps = session->track.laps_default;
    if (session->total_laps == 0u) session->total_laps = 3u;

    session->player_rider_idx = (uint8_t)(count - 1u);
    for (uint8_t slot = 0u; slot < count; ++slot) {
        uint8_t p_idx = session->champ.grid_pilot_order[slot];
        RmRiderState *r = &session->riders[slot];
        rm_memset(r, 0, sizeof(*r));
        r->pilot_idx = p_idx;
        r->bike_idx = session->pilots[p_idx].bike_index;
        if (r->bike_idx >= session->bike_count) r->bike_idx = 0u;
        r->is_player = (p_idx == session->selected_pilot_idx);
        if (r->is_player) session->player_rider_idx = slot;
        r->status = RM_RIDER_RACING;
        r->gear = 1u;
        r->rpm = FX_FROM_MILLI(180);
        r->endurance = r->is_player
            ? session->bikes[r->bike_idx].endurance_max
            : fx_mul(session->bikes[r->bike_idx].endurance_max, FX_FROM_MILLI(450));

        fx16_t start_offset = FX_FROM_INT((int32_t)(count - 1u - slot) * 6 + 12);
        r->z = start_offset;
        r->total_dist = start_offset;
        r->lateral_x = ((slot & 1u) == 0u) ? -FX_FROM_MILLI(320) : FX_FROM_MILLI(320);
    }

    session->frame_count = 0u;
    session->race_frames = 0u;
    session->rain_tick = 0u;
    session->lap_start_frames = 0u;
    session->finish_guard_frames = 0u;
    session->lap_rec_toast_frames = 0u;
    session->lap_rec_toast_ms = 0u;
    session->best_lap_ms = 0u;
    session->last_lap_ms = 0u;
    session->last_lap_delta_ms = 0;
    session->lap_flash_frames = 0u;
    session->last_lap_has_delta = false;
    session->bg_scroll_x = 0;
    session->phase = RM_RACE_COUNTDOWN;
    session->countdown_frames = RM_COUNTDOWN_TOTAL_FRAMES;
    session->start_light_go_frames = 0u;
    session->screen = RM_SCREEN_RACE;
    update_standings(session);
}

static void swap_pilot_teams(RmSession *session, uint8_t a_idx, uint8_t b_idx) {
    RmPilotSpec *a = &session->pilots[a_idx];
    RmPilotSpec *b = &session->pilots[b_idx];

    uint8_t tmp_bike = a->bike_index;
    a->bike_index = b->bike_index;
    b->bike_index = tmp_bike;

    char tmp_team[24];
    rm_strncpy(tmp_team, a->team_name, sizeof(tmp_team));
    rm_strncpy(a->team_name, b->team_name, sizeof(a->team_name));
    rm_strncpy(b->team_name, tmp_team, sizeof(b->team_name));

    uint8_t tmp_lid = a->livery_id;
    a->livery_id = b->livery_id;
    b->livery_id = tmp_lid;

    uint8_t tmp_lpat = a->livery_pattern;
    a->livery_pattern = b->livery_pattern;
    b->livery_pattern = tmp_lpat;

    uint16_t tmp_c = a->color_primary; a->color_primary = b->color_primary; b->color_primary = tmp_c;
    tmp_c = a->color_sec1; a->color_sec1 = b->color_sec1; b->color_sec1 = tmp_c;
    tmp_c = a->color_sec2; a->color_sec2 = b->color_sec2; b->color_sec2 = tmp_c;
    tmp_c = a->color_sec3; a->color_sec3 = b->color_sec3; b->color_sec3 = tmp_c;
}

static void set_career_event(RmSession *session, uint8_t kind, const char *l0, const char *l1, const char *l2) {
    session->career.event_kind = kind;
    rm_strncpy(session->career.event_lines[0], l0 ? l0 : "", 36);
    rm_strncpy(session->career.event_lines[1], l1 ? l1 : "", 36);
    rm_strncpy(session->career.event_lines[2], l2 ? l2 : "", 36);
}

static void finalize_champ_race(RmSession *session) {
    static const uint8_t motogp_pts[15] = { 25u, 20u, 16u, 13u, 11u, 10u, 9u, 8u, 7u, 6u, 5u, 4u, 3u, 2u, 1u };
    rm_memset(session->champ.last_race_pts, 0, sizeof(session->champ.last_race_pts));

    for (uint8_t i = 0u; i < session->rider_count; ++i) {
        const RmRiderState *r = &session->riders[i];
        if (r->status == RM_RIDER_RETIRED) continue;
        if (r->race_pos >= 1u && r->race_pos <= 15u) {
            uint8_t pts = motogp_pts[r->race_pos - 1u];
            session->champ.points[r->pilot_idx] += pts;
            session->champ.last_race_pts[r->pilot_idx] = pts;
        }
        if (r->race_pos == 1u) {
            session->champ.wins[r->pilot_idx]++;
        }
    }

    if (!session->career.active) return;

    session->career.event_kind = 0u;
    uint8_t ply_idx = session->selected_pilot_idx;
    const RmRiderState *ply_r = &session->riders[session->player_rider_idx];
    uint8_t ply_pts = session->champ.last_race_pts[ply_idx];

    /* 1. Rivalry evaluation */
    if (session->rivalry.challenge_active) {
        uint8_t riv_idx = session->rivalry.rival_pilot_id;
        const RmRiderState *riv_r = NULL;
        for (uint8_t i = 0u; i < session->rider_count; ++i) {
            if (session->riders[i].pilot_idx == riv_idx) {
                riv_r = &session->riders[i];
                break;
            }
        }
        if (riv_r != NULL) {
            bool ply_dnf = (ply_r->status == RM_RIDER_RETIRED);
            bool riv_dnf = (riv_r->status == RM_RIDER_RETIRED);
            bool ply_ahead = (!ply_dnf && (riv_dnf || ply_r->race_pos < riv_r->race_pos));

            if (ply_ahead) {
                session->rivalry.pilot_wins[riv_idx]++;
                session->rivalry.wins = session->rivalry.pilot_wins[riv_idx];
                if (session->rivalry.wins >= 2u) {
                    if (!session->rivalry.player_is_defender) {
                        session->career.offer_pending = true;
                        session->career.offer_pilot_id = riv_idx;
                        session->career.offer_cursor = 0u;
                        set_career_event(session, 1u, "CHALLENGE WON!", "TEAM OFFER FROM:", session->pilots[riv_idx].team_name);
                    } else if (session->rivalry_is_pride) {
                        set_career_event(session, 3u, "PRIDE DUEL WON!", "YOU DEFEATED:", session->pilots[riv_idx].name);
                    } else {
                        set_career_event(session, 3u, "SEAT DEFENDED!", "DEFEATED CHALLENGER:", session->pilots[riv_idx].name);
                    }
                    session->rivalry.pilot_wins[riv_idx] = 0u;
                    session->rivalry.pilot_losses[riv_idx] = 0u;
                }
            } else {
                session->rivalry.pilot_losses[riv_idx]++;
                session->rivalry.losses = session->rivalry.pilot_losses[riv_idx];
                if (session->rivalry.losses >= 2u) {
                    if (session->rivalry.player_is_defender) {
                        if (session->career.super_rival_active && riv_idx == session->career.super_rival_pilot_idx) {
                            /* Demote player to bottom-tier team */
                            uint8_t demote_idx = ply_idx;
                            uint8_t lowest_tier = 255u;
                            for (uint8_t p = 0u; p < session->pilot_count; ++p) {
                                if (p == ply_idx || p == riv_idx) continue;
                                uint8_t pt = rm_get_bike_tier(&session->bikes[session->pilots[p].bike_index]);
                                if (pt < lowest_tier) {
                                    lowest_tier = pt;
                                    demote_idx = p;
                                }
                            }
                            if (demote_idx != ply_idx) {
                                swap_pilot_teams(session, ply_idx, demote_idx);
                            }
                            session->career.super_rival_active = false;
                            set_career_event(session, 2u, "BEATEN BY G. CEARA!", "DEMOTED TO:", session->pilots[ply_idx].team_name);
                        } else if (session->rivalry_is_pride) {
                            set_career_event(session, 2u, "PRIDE DUEL LOST!", "BEATEN BY:", session->pilots[riv_idx].name);
                        } else {
                            swap_pilot_teams(session, ply_idx, riv_idx);
                            set_career_event(session, 2u, "SEAT LOST!", "MOVED TO:", session->pilots[ply_idx].team_name);
                        }
                    } else {
                        set_career_event(session, 2u, "CHALLENGE LOST!", "REMAINING WITH:", session->pilots[ply_idx].team_name);
                    }
                    session->rivalry.pilot_wins[riv_idx] = 0u;
                    session->rivalry.pilot_losses[riv_idx] = 0u;
                }
            }
        }
        if (!session->career.super_rival_active) {
            session->rivalry.challenge_active = false;
            session->rivalry_is_pride = false;
            session->rivalry_pace_boost = 0;
        }
    }

    /* 2. Firing rule: 3 consecutive races outside points */
    if (ply_pts == 0u) {
        session->career.zero_pts_streak++;
    } else {
        session->career.zero_pts_streak = 0u;
    }

    if (session->career.zero_pts_streak >= 3u) {
        session->career.zero_pts_streak = 0u;
        uint8_t ply_tier = rm_get_bike_tier(&session->bikes[session->pilots[ply_idx].bike_index]);
        uint8_t target_idx = ply_idx;
        for (uint8_t p = 0u; p < session->pilot_count; ++p) {
            if (p == ply_idx) continue;
            uint8_t pt = rm_get_bike_tier(&session->bikes[session->pilots[p].bike_index]);
            if (pt < ply_tier) {
                target_idx = p;
                break;
            }
        }
        if (target_idx != ply_idx) {
            char old_team[24];
            rm_strncpy(old_team, session->pilots[ply_idx].team_name, sizeof(old_team));
            swap_pilot_teams(session, ply_idx, target_idx);
            session->rivalry.challenge_active = false;
            session->rivalry_is_pride = false;
            session->rivalry_pace_boost = 0;
            set_career_event(session, 4u, "FIRED FOR POOR RESULTS!", old_team, session->pilots[ply_idx].team_name);
        } else if (session->career.event_kind == 0u) {
            set_career_event(session, 4u, "TEAM WARNING!", "3 RACES WITHOUT POINTS", "SCORE POINTS SOON!");
        }
    }
}

static uint8_t get_champ_leader(const RmSession *session) {
    uint8_t best = 0u;
    for (uint8_t p = 1u; p < session->pilot_count; ++p) {
        if (session->champ.points[p] > session->champ.points[best] ||
            (session->champ.points[p] == session->champ.points[best] &&
             session->champ.wins[p] > session->champ.wins[best])) {
            best = p;
        }
    }
    return best;
}

static void advance_champ_round(RmSession *session) {
    session->champ.round_index++;
    if (session->champ.round_index >= session->champ.total_rounds) {
        uint8_t leader = get_champ_leader(session);
        if (session->career.active && leader == session->selected_pilot_idx) {
            session->career.championships_won++;
            if (session->career.championships_won == 1u) {
                /* Spawn Super-Rival G. Ceara */
                uint8_t sr_idx = session->career.super_rival_pilot_idx;
                if (!session->career.super_rival_active && session->pilot_count < RM_MAX_PILOTS) {
                    sr_idx = session->pilot_count++;
                    session->career.super_rival_pilot_idx = sr_idx;
                }
                if (sr_idx < RM_MAX_PILOTS) {
                    RmPilotSpec *sr = &session->pilots[sr_idx];
                    rm_memset(sr, 0, sizeof(*sr));
                    rm_strncpy(sr->id, "g_ceara", sizeof(sr->id));
                    rm_strncpy(sr->name, "G. Ceara", sizeof(sr->name));
                    rm_strncpy(sr->tag, "CEA", sizeof(sr->tag));
                    rm_strncpy(sr->team_name, "Ceara Works", sizeof(sr->team_name));
                    rm_strncpy(sr->country_code, "BR", sizeof(sr->country_code));
                    sr->skill = FX_FROM_MILLI(1080);
                    sr->aggression = FX_FROM_MILLI(920);
                    sr->bike_index = 1u; /* Top Ducati spec */
                    if (sr->bike_index >= session->bike_count) sr->bike_index = 0u;
                    sr->livery_id = 2u;
                    sr->livery_pattern = 4u;
                    sr->number = 1u;
                    sr->color_primary = RM_MD_COLOR(1, 1, 1);
                    sr->color_sec1 = RM_MD_COLOR(7, 6, 0);
                    sr->color_sec2 = RM_MD_COLOR(7, 1, 1);
                    sr->color_sec3 = RM_MD_COLOR(7, 7, 7);
                    session->career.super_rival_active = true;
                    session->rivalry.rival_pilot_id = sr_idx;
                    session->rivalry.wins = 0u;
                    session->rivalry.losses = 0u;
                    session->rivalry.challenge_active = true;
                    session->rivalry.player_is_defender = true;
                }
                session->champ.grid_count = session->pilot_count;
                if (session->champ.grid_count > RM_MAX_RIDERS) session->champ.grid_count = RM_MAX_RIDERS;
                session->champ_end_is_victory = false;
            } else {
                session->champ_end_is_victory = true;
            }
        } else {
            session->champ_end_is_victory = (!session->career.active && leader == session->selected_pilot_idx);
        }
        session->screen = RM_SCREEN_CHAMP_END;
        session->menu_cursor = 0u;
    } else {
        session->selected_track_idx = session->champ.round_index;
        RmWeather w = roll_champ_weather(&session->rng);
        session->champ.round_weather = (uint8_t)w;
        rm_track_build(&session->track, &session->track_defs[session->selected_track_idx]);
        sync_session_weather(session, w);
        session->screen = RM_SCREEN_CIRCUIT_INFO;
        session->menu_cursor = 0u;
        session->is_practice = false;
        session->practice_pick_open = false;
        if (session->practice_laps < 1u || session->practice_laps > 10u) {
            session->practice_laps = 3u;
        }
    }
}

bool rm_session_export_save(const RmSession *session, RmSaveData *out_save) {
    if (session == NULL || out_save == NULL || !session->champ.active) return false;
    rm_memset(out_save, 0, sizeof(*out_save));
    out_save->magic = RM_SAVE_MAGIC;
    out_save->version = RM_SAVE_VERSION;
    out_save->mode = (uint8_t)session->mode;
    out_save->game_speed_pct = session->game_speed_pct;
    out_save->difficulty = (uint8_t)session->difficulty;
    out_save->transmission = (uint8_t)session->transmission;
    out_save->total_laps = session->total_laps;
    out_save->selected_pilot_idx = session->selected_pilot_idx;
    out_save->pilot_count = session->pilot_count;
    out_save->bike_count = session->bike_count;
    for (uint8_t i = 0u; i < session->pilot_count; ++i) out_save->pilots[i] = session->pilots[i];
    for (uint8_t i = 0u; i < session->bike_count; ++i) out_save->bikes[i] = session->bikes[i];
    out_save->champ = session->champ;
    out_save->career = session->career;
    out_save->rivalry = session->rivalry;
    return true;
}

bool rm_session_import_save(RmSession *session, const RmSaveData *save) {
    if (session == NULL || save == NULL) return false;
    if (save->magic != RM_SAVE_MAGIC || save->version != RM_SAVE_VERSION) return false;
    if (save->pilot_count < 2u || save->pilot_count > RM_MAX_PILOTS ||
        save->bike_count == 0u || save->bike_count > RM_MAX_BIKES) return false;

    session->mode = (RmGameMode)save->mode;
    session->game_speed_pct = (save->game_speed_pct >= 50u && save->game_speed_pct <= 120u)
                                  ? save->game_speed_pct
                                  : 100u;
    session->difficulty = (RmDifficulty)(save->difficulty & 3u);
    session->transmission = (RmTransmissionMode)(save->transmission & 1u);
    session->total_laps = (save->total_laps >= 1u && save->total_laps <= 10u) ? save->total_laps : 3u;
    session->pilot_count = save->pilot_count;
    session->bike_count = save->bike_count;
    session->selected_pilot_idx = (save->selected_pilot_idx < save->pilot_count) ? save->selected_pilot_idx : 0u;
    for (uint8_t i = 0u; i < save->pilot_count; ++i) session->pilots[i] = save->pilots[i];
    for (uint8_t i = 0u; i < save->bike_count; ++i) session->bikes[i] = save->bikes[i];
    session->champ = save->champ;
    session->career = save->career;
    session->rivalry = save->rivalry;

    if (session->champ.round_index >= session->track_count) {
        session->champ.round_index = 0u;
    }
    session->selected_track_idx = session->champ.round_index;
    rm_track_build(&session->track, &session->track_defs[session->selected_track_idx]);
    sync_session_weather(session, (RmWeather)(session->champ.round_weather % 3u));
    session->screen = RM_SCREEN_CIRCUIT_INFO;
    session->menu_cursor = 0u;
    session->is_practice = false;
    session->practice_pick_open = false;
    if (session->practice_laps < 1u || session->practice_laps > 10u) {
        session->practice_laps = 3u;
    }
    return true;
}

void rm_format_lap_time_ms(uint32_t total_ms, char *out_buf, uint16_t buf_size) {
    if (!out_buf || buf_size == 0u) return;
    if (total_ms == 0u) {
        rm_strncpy(out_buf, "-", buf_size);
        return;
    }
    uint32_t ms = total_ms % 1000u;
    uint32_t secs = (total_ms / 1000u) % 60u;
    uint32_t mins = (total_ms / 60000u) % 100u;
    char tmp[12];
    uint8_t pos = 0u;
    if (mins >= 10u) {
        tmp[pos++] = (char)('0' + (mins / 10u));
    }
    tmp[pos++] = (char)('0' + (mins % 10u));
    tmp[pos++] = ':';
    tmp[pos++] = (char)('0' + (secs / 10u));
    tmp[pos++] = (char)('0' + (secs % 10u));
    tmp[pos++] = '.';
    tmp[pos++] = (char)('0' + (ms / 100u));
    tmp[pos++] = (char)('0' + ((ms / 10u) % 10u));
    tmp[pos++] = (char)('0' + (ms % 10u));
    tmp[pos] = '\0';
    rm_strncpy(out_buf, tmp, buf_size);
}

bool rm_session_export_records(const RmSession *session, RmRecordsSaveData *out_records) {
    if (session == NULL || out_records == NULL) return false;
    rm_memset(out_records, 0, sizeof(*out_records));
    out_records->magic = RM_RECORDS_MAGIC;
    out_records->version = RM_RECORDS_VERSION;
    uint16_t cnt = (session->track_count <= RM_MAX_TRACKS) ? session->track_count : RM_MAX_TRACKS;
    out_records->count = cnt;
    for (uint16_t i = 0u; i < cnt; ++i) {
        rm_strncpy(out_records->entries[i].id, session->track_defs[i].id, sizeof(out_records->entries[i].id));
        out_records->entries[i].best_lap_ms = session->track_records_ms[i];
    }
    return true;
}

bool rm_session_import_records(RmSession *session, const RmRecordsSaveData *records) {
    if (session == NULL || records == NULL) return false;
    if (records->magic != RM_RECORDS_MAGIC || records->version != RM_RECORDS_VERSION) return false;
    uint16_t cnt = (records->count <= RM_MAX_TRACKS) ? records->count : RM_MAX_TRACKS;
    for (uint16_t i = 0u; i < cnt; ++i) {
        uint32_t ms = records->entries[i].best_lap_ms;
        if (ms == 0u || records->entries[i].id[0] == '\0') continue;
        for (uint8_t t = 0u; t < session->track_count; ++t) {
            if (rm_streq(session->track_defs[t].id, records->entries[i].id)) {
                if (session->track_records_ms[t] == 0u || ms < session->track_records_ms[t]) {
                    session->track_records_ms[t] = ms;
                }
                break;
            }
        }
    }
    return true;
}

static char cycle_arcade_char(char cur, int32_t dir) {
    static const char charset[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -.";
    const int32_t len = 39;
    int32_t idx = 0;
    for (int32_t i = 0; i < len; ++i) {
        if (charset[i] == cur) { idx = i; break; }
    }
    idx = (idx + dir + len) % len;
    return charset[idx];
}

static void step_menus(RmSession *session, const RmInputState *input, RmAudioState *audio_out) {
    if (session->screen == RM_SCREEN_MAIN_MENU) {
        if (input->menu_up_pressed) {
            session->menu_cursor = (session->menu_cursor == 0u) ? 3u : (uint8_t)(session->menu_cursor - 1u);
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->menu_down_pressed) {
            session->menu_cursor = (uint8_t)((session->menu_cursor + 1u) % 4u);
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->start_pressed) {
            if (audio_out) audio_out->trigger_gear_click = true;
            if (session->menu_cursor == 0u) {
                restore_base_roster(session);
                session->mode = RM_MODE_SINGLE_RACE;
                session->champ.active = false;
                session->career.active = false;
                session->screen = RM_SCREEN_SELECT_PILOT;
            } else if (session->menu_cursor == 1u) {
                if (session->has_champ_save) {
                    session->confirm_mode = 1u;
                    session->screen = RM_SCREEN_MODE_CONFIRM;
                    session->menu_cursor = 0u;
                } else {
                    restore_base_roster(session);
                    session->mode = RM_MODE_CHAMPIONSHIP;
                    session->champ.active = false;
                    session->career.active = false;
                    session->screen = RM_SCREEN_SELECT_PILOT;
                }
            } else if (session->menu_cursor == 2u) {
                if (session->has_career_save) {
                    session->confirm_mode = 2u;
                    session->screen = RM_SCREEN_MODE_CONFIRM;
                    session->menu_cursor = 0u;
                } else {
                    session->setup_cursor = 0u;
                    session->setup_hold_frames = 0u;
                    session->screen = RM_SCREEN_CAREER_SETUP;
                }
            } else {
                session->screen = RM_SCREEN_OPTIONS;
                session->menu_cursor = 0u;
            }
        }
    } else if (session->screen == RM_SCREEN_MODE_CONFIRM) {
        if (input->menu_up_pressed) {
            session->menu_cursor = (session->menu_cursor == 0u) ? 2u : (uint8_t)(session->menu_cursor - 1u);
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->menu_down_pressed) {
            session->menu_cursor = (uint8_t)((session->menu_cursor + 1u) % 3u);
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->start_pressed) {
            if (audio_out) audio_out->trigger_gear_click = true;
            if (session->menu_cursor == 0u) {
                session->load_req = session->confirm_mode;
            } else if (session->menu_cursor == 1u) {
                if (session->confirm_mode == 1u) {
                    restore_base_roster(session);
                    session->mode = RM_MODE_CHAMPIONSHIP;
                    session->screen = RM_SCREEN_SELECT_PILOT;
                } else {
                    session->setup_cursor = 0u;
                    session->setup_hold_frames = 0u;
                    session->screen = RM_SCREEN_CAREER_SETUP;
                }
            } else {
                session->screen = RM_SCREEN_MAIN_MENU;
                session->menu_cursor = session->confirm_mode;
            }
        } else if (input->menu_back_pressed) {
            session->screen = RM_SCREEN_MAIN_MENU;
            session->menu_cursor = session->confirm_mode;
            if (audio_out) audio_out->trigger_gear_click = true;
        }
    } else if (session->screen == RM_SCREEN_CAREER_SETUP) {
        if (input->menu_left_pressed) {
            session->setup_cursor = (session->setup_cursor == 0u) ? 13u : (uint8_t)(session->setup_cursor - 1u);
            session->setup_hold_frames = 0u;
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->menu_right_pressed) {
            session->setup_cursor = (uint8_t)((session->setup_cursor + 1u) % 14u);
            session->setup_hold_frames = 0u;
            if (audio_out) audio_out->trigger_gear_click = true;
        }

        int32_t dir = 0;
        if (input->menu_up_pressed) {
            dir = 1;
            session->setup_hold_frames = 0u;
        } else if (input->menu_down_pressed) {
            dir = -1;
            session->setup_hold_frames = 0u;
        } else if (input->menu_up_held != input->menu_down_held) {
            if (session->setup_hold_frames < 255u) {
                session->setup_hold_frames++;
            }
            if (session->setup_hold_frames >= 16u && ((session->setup_hold_frames - 16u) % 4u) == 0u) {
                dir = input->menu_up_held ? 1 : -1;
            }
        } else {
            session->setup_hold_frames = 0u;
        }

        if (dir != 0) {
            if (audio_out) audio_out->trigger_gear_click = true;
            if (session->setup_cursor < 12u) {
                /* Ensure name is padded with spaces up to cursor */
                bool ended = false;
                for (uint8_t k = 0u; k < 12u; ++k) {
                    if (session->setup_name[k] == '\0') ended = true;
                    if (ended) session->setup_name[k] = ' ';
                }
                session->setup_name[12] = '\0';
                session->setup_name[session->setup_cursor] =
                    cycle_arcade_char(session->setup_name[session->setup_cursor], dir);
            } else if (session->setup_cursor == 12u) {
                int32_t nn = (int32_t)session->setup_number + dir;
                if (nn < 1) nn = 99;
                if (nn > 99) nn = 1;
                session->setup_number = (uint8_t)nn;
            }
        }
        if (input->start_pressed) {
            if (audio_out) audio_out->trigger_gear_click = true;
            if (session->setup_cursor < 13u) {
                session->setup_cursor = 13u;
            } else {
                /* Trim trailing spaces */
                for (int32_t k = 11; k >= 0; --k) {
                    if (session->setup_name[k] == ' ') session->setup_name[k] = '\0';
                    else break;
                }
                if (session->setup_name[0] == '\0') {
                    rm_strncpy(session->setup_name, "PLAYER", sizeof(session->setup_name));
                }
                start_championship(session, true);
            }
        } else if (input->menu_back_pressed) {
            session->screen = RM_SCREEN_MAIN_MENU;
            session->menu_cursor = 2u;
            if (audio_out) audio_out->trigger_gear_click = true;
        }
    } else if (session->screen == RM_SCREEN_OPTIONS) {
        if (input->menu_up_pressed) {
            session->menu_cursor = (session->menu_cursor == 0u) ? 8u : (uint8_t)(session->menu_cursor - 1u);
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->menu_down_pressed) {
            session->menu_cursor = (uint8_t)((session->menu_cursor + 1u) % 9u);
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        int32_t delta = 0;
        if (input->menu_left_pressed) delta = -1;
        else if (input->menu_right_pressed || (input->start_pressed && session->menu_cursor < 6u)) delta = 1;

        if (delta != 0) {
            if (audio_out) audio_out->trigger_gear_click = true;
            if (session->menu_cursor == 0u) {
                session->bg_mode = (session->bg_mode == RM_BG_PC_ANIMATED)
                                       ? RM_BG_MEGADRIVE_CLASSIC
                                       : RM_BG_PC_ANIMATED;
            } else if (session->menu_cursor == 1u) {
                session->transmission = (session->transmission == RM_TRANS_AUTO)
                                            ? RM_TRANS_MANUAL
                                            : RM_TRANS_AUTO;
            } else if (session->menu_cursor == 2u) {
                int32_t nl = (int32_t)session->total_laps + delta;
                if (nl < 1) nl = 10;
                if (nl > 10) nl = 1;
                session->total_laps = (uint8_t)nl;
            } else if (session->menu_cursor == 3u) {
                int32_t min_r = (session->pilot_count >= 4u) ? 4 : (int32_t)session->pilot_count;
                int32_t max_r = (int32_t)session->pilot_count;
                if (max_r > RM_MAX_RIDERS) max_r = RM_MAX_RIDERS;
                int32_t nr = (int32_t)session->race_rider_count + delta;
                if (nr < min_r) nr = max_r;
                if (nr > max_r) nr = min_r;
                session->race_rider_count = (uint8_t)nr;
            } else if (session->menu_cursor == 4u) {
                int32_t nd = ((int32_t)session->difficulty + delta + 4) % 4;
                session->difficulty = (RmDifficulty)nd;
            } else if (session->menu_cursor == 5u) {
                int32_t sp = (int32_t)session->game_speed_pct + delta * 5;
                if (sp < 50) sp = 120;
                if (sp > 120) sp = 50;
                session->game_speed_pct = (uint8_t)sp;
            }
        }
        if (input->start_pressed && session->menu_cursor == 6u) {
            session->screen = RM_SCREEN_CONTROLS;
            session->controls_ui.cursor = 0u;
            session->controls_ui.waiting_bind = false;
            if (audio_out) audio_out->trigger_gear_click = true;
        } else if (input->start_pressed && session->menu_cursor == 7u) {
            session->screen = RM_SCREEN_SOUND;
            session->sound.cursor = 0u;
            if (audio_out) audio_out->trigger_gear_click = true;
        } else if (input->menu_back_pressed || (input->start_pressed && session->menu_cursor == 8u)) {
            session->screen = RM_SCREEN_MAIN_MENU;
            session->menu_cursor = 3u;
            if (audio_out) audio_out->trigger_gear_click = true;
        }
    } else if (session->screen == RM_SCREEN_SOUND) {
        if (input->menu_up_pressed) {
            session->sound.cursor = (session->sound.cursor == 0u) ? 3u : (uint8_t)(session->sound.cursor - 1u);
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->menu_down_pressed) {
            session->sound.cursor = (uint8_t)((session->sound.cursor + 1u) % 4u);
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        int32_t vdelta = 0;
        if (input->menu_left_pressed) vdelta = -5;
        else if (input->menu_right_pressed || (input->start_pressed && session->sound.cursor < 3u)) vdelta = 5;
        if (vdelta != 0) {
            uint8_t *target = (session->sound.cursor == 0u) ? &session->sound.master_vol
                              : ((session->sound.cursor == 1u) ? &session->sound.fx_vol : &session->sound.music_vol);
            int32_t nv = (int32_t)(*target) + vdelta;
            if (nv < 0) nv = 0;
            if (nv > 100) nv = 100;
            *target = (uint8_t)nv;
            session->sound.dirty = true;
            if (audio_out) {
                audio_out->master_vol = session->sound.master_vol;
                audio_out->fx_vol = session->sound.fx_vol;
                audio_out->music_vol = session->sound.music_vol;
                audio_out->trigger_gear_click = true;
            }
        }
        if (input->menu_back_pressed || (input->start_pressed && session->sound.cursor == 3u)) {
            session->screen = RM_SCREEN_OPTIONS;
            session->menu_cursor = 7u;
            if (audio_out) audio_out->trigger_gear_click = true;
        }
    } else if (session->screen == RM_SCREEN_CONTROLS) {
        if (!session->controls_ui.waiting_bind) {
            if (input->menu_left_pressed || input->menu_right_pressed) {
                session->controls_ui.tab ^= 1u;
                if (audio_out) audio_out->trigger_gear_click = true;
            }
            if (input->menu_up_pressed) {
                session->controls_ui.cursor = (session->controls_ui.cursor == 0u) ? 9u : (uint8_t)(session->controls_ui.cursor - 1u);
                if (audio_out) audio_out->trigger_gear_click = true;
            }
            if (input->menu_down_pressed) {
                session->controls_ui.cursor = (uint8_t)((session->controls_ui.cursor + 1u) % 10u);
                if (audio_out) audio_out->trigger_gear_click = true;
            }
            if (input->start_pressed) {
                if (audio_out) audio_out->trigger_gear_click = true;
                if (session->controls_ui.cursor < RM_CTRL_ACT_COUNT) {
                    session->controls_ui.waiting_bind = true;
                } else if (session->controls_ui.cursor == 8u) {
                    session->controls_ui.reset_req = true;
                } else {
                    session->screen = RM_SCREEN_OPTIONS;
                    session->menu_cursor = 6u;
                }
            } else if (input->menu_back_pressed) {
                session->screen = RM_SCREEN_OPTIONS;
                session->menu_cursor = 6u;
                if (audio_out) audio_out->trigger_gear_click = true;
            }
        }
    } else if (session->screen == RM_SCREEN_SELECT_PILOT) {
        if (input->menu_left_pressed) {
            session->selected_pilot_idx = (session->selected_pilot_idx == 0u)
                                              ? (uint8_t)(session->pilot_count - 1u)
                                              : (uint8_t)(session->selected_pilot_idx - 1u);
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->menu_right_pressed) {
            session->selected_pilot_idx = (uint8_t)((session->selected_pilot_idx + 1u) % session->pilot_count);
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->start_pressed) {
            if (session->mode == RM_MODE_CHAMPIONSHIP) {
                start_championship(session, false);
            } else {
                session->screen = RM_SCREEN_SELECT_TRACK;
                session->menu_cursor = 0u;
                rm_track_build(&session->track, &session->track_defs[session->selected_track_idx]);
                sync_session_weather(session, session->quick_weather);
            }
            if (audio_out) audio_out->trigger_gear_click = true;
        } else if (input->menu_back_pressed) {
            session->screen = RM_SCREEN_MAIN_MENU;
            session->menu_cursor = (session->mode == RM_MODE_CHAMPIONSHIP) ? 1u : 0u;
            if (audio_out) audio_out->trigger_gear_click = true;
        }
    } else if (session->screen == RM_SCREEN_SELECT_TRACK) {
        if (input->menu_up_pressed || input->menu_down_pressed) {
            session->menu_cursor ^= 1u;
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->menu_left_pressed) {
            if (session->menu_cursor == 0u) {
                session->selected_track_idx = (session->selected_track_idx == 0u)
                                                  ? (uint8_t)(session->track_count - 1u)
                                                  : (uint8_t)(session->selected_track_idx - 1u);
                rm_track_build(&session->track, &session->track_defs[session->selected_track_idx]);
                sync_session_weather(session, session->quick_weather);
            } else {
                session->quick_weather = (RmWeather)(((uint8_t)session->quick_weather + 2u) % 3u);
                sync_session_weather(session, session->quick_weather);
            }
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->menu_right_pressed) {
            if (session->menu_cursor == 0u) {
                session->selected_track_idx = (uint8_t)((session->selected_track_idx + 1u) % session->track_count);
                rm_track_build(&session->track, &session->track_defs[session->selected_track_idx]);
                sync_session_weather(session, session->quick_weather);
            } else {
                session->quick_weather = (RmWeather)(((uint8_t)session->quick_weather + 1u) % 3u);
                sync_session_weather(session, session->quick_weather);
            }
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->start_pressed) {
            sync_session_weather(session, session->quick_weather);
            session->screen = RM_SCREEN_RACE;
            rm_session_reset_race(session, true, false);
            if (audio_out) audio_out->trigger_gear_click = true;
        } else if (input->menu_back_pressed) {
            session->screen = RM_SCREEN_SELECT_PILOT;
            if (audio_out) audio_out->trigger_gear_click = true;
        }
    } else if (session->screen == RM_SCREEN_CIRCUIT_INFO) {
        if (session->practice_laps < 1u || session->practice_laps > 10u) {
            session->practice_laps = 3u;
        }
        if (session->practice_pick_open) {
            if (input->menu_left_pressed || input->menu_down_pressed) {
                session->practice_laps = (session->practice_laps <= 1u) ? 10u : (uint8_t)(session->practice_laps - 1u);
                if (audio_out) audio_out->trigger_gear_click = true;
            }
            if (input->menu_right_pressed || input->menu_up_pressed) {
                session->practice_laps = (session->practice_laps >= 10u) ? 1u : (uint8_t)(session->practice_laps + 1u);
                if (audio_out) audio_out->trigger_gear_click = true;
            }
            if (input->start_pressed) {
                if (audio_out) audio_out->trigger_gear_click = true;
                start_practice(session);
            } else if (input->menu_back_pressed) {
                session->practice_pick_open = false;
                session->menu_cursor = 1u;
                if (audio_out) audio_out->trigger_gear_click = true;
            }
        } else {
            if (input->menu_up_pressed) {
                session->menu_cursor = (session->menu_cursor == 0u) ? 3u : (uint8_t)(session->menu_cursor - 1u);
                if (audio_out) audio_out->trigger_gear_click = true;
            }
            if (input->menu_down_pressed) {
                session->menu_cursor = (uint8_t)((session->menu_cursor + 1u) % 4u);
                if (audio_out) audio_out->trigger_gear_click = true;
            }
            if (session->menu_cursor == 1u && (input->menu_left_pressed || input->menu_right_pressed)) {
                session->practice_pick_open = true;
                if (input->menu_left_pressed) {
                    session->practice_laps = (session->practice_laps <= 1u) ? 10u : (uint8_t)(session->practice_laps - 1u);
                } else {
                    session->practice_laps = (session->practice_laps >= 10u) ? 1u : (uint8_t)(session->practice_laps + 1u);
                }
                if (audio_out) audio_out->trigger_gear_click = true;
            } else if (input->start_pressed) {
                if (audio_out) audio_out->trigger_gear_click = true;
                if (session->menu_cursor == 0u) {
                    session->screen = RM_SCREEN_CAREER_STATUS;
                } else if (session->menu_cursor == 1u) {
                    session->practice_pick_open = true;
                } else if (session->menu_cursor == 2u) {
                    start_qualifying(session);
                } else {
                    session->save_req = session->career.active ? 2u : 1u;
                    session->screen = RM_SCREEN_MAIN_MENU;
                    session->menu_cursor = 0u;
                }
            } else if (input->menu_back_pressed) {
                session->save_req = session->career.active ? 2u : 1u;
                session->screen = RM_SCREEN_MAIN_MENU;
                session->menu_cursor = 0u;
                if (audio_out) audio_out->trigger_gear_click = true;
            }
        }
    } else if (session->screen == RM_SCREEN_CAREER_STATUS) {
        if (input->start_pressed || input->menu_back_pressed ||
            input->menu_up_pressed || input->menu_down_pressed ||
            input->menu_left_pressed || input->menu_right_pressed ||
            input->gear_up_pressed || input->gear_down_pressed ||
            input->pause_pressed || input->toggle_trans_pressed ||
            input->toggle_bg_pressed || input->restart_pressed) {
            session->screen = RM_SCREEN_CIRCUIT_INFO;
            session->menu_cursor = 0u;
            session->practice_pick_open = false;
            session->is_practice = false;
            if (audio_out) audio_out->trigger_gear_click = true;
        }
    } else if (session->screen == RM_SCREEN_QUAL_RESULTS) {
        uint8_t max_scroll = (session->champ.grid_count > 10u) ? (uint8_t)(session->champ.grid_count - 10u) : 0u;
        if (input->menu_up_pressed && session->menu_cursor > 0u) {
            session->menu_cursor--;
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->menu_down_pressed && session->menu_cursor < max_scroll) {
            session->menu_cursor++;
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->start_pressed) {
            if (audio_out) audio_out->trigger_gear_click = true;
            if (session->career.active) {
                prepare_rival_screen(session);
            } else {
                start_champ_race(session);
            }
        }
    } else if (session->screen == RM_SCREEN_RIVAL_SELECT) {
        if (session->rivalry.confirm_pending) {
            if (input->menu_up_pressed || input->menu_down_pressed ||
                input->menu_left_pressed || input->menu_right_pressed) {
                session->rivalry.confirm_cursor ^= 1u;
                if (audio_out) audio_out->trigger_gear_click = true;
            }
            if (input->start_pressed) {
                if (audio_out) audio_out->trigger_gear_click = true;
                if (session->rivalry.confirm_cursor == 0u) {
                    uint8_t cid = session->rivalry.confirm_pilot_id;
                    session->rivalry.rival_pilot_id = cid;
                    session->rivalry.wins = session->rivalry.pilot_wins[cid];
                    session->rivalry.losses = session->rivalry.pilot_losses[cid];
                    session->rivalry.challenge_active = true;
                    session->rivalry.player_is_defender = false;
                    session->rivalry_is_pride = false;
                    session->rivalry_pace_boost = 0;
                    session->rivalry.confirm_pending = false;
                    start_champ_race(session);
                } else {
                    session->rivalry.confirm_pending = false;
                }
            } else if (input->menu_back_pressed) {
                session->rivalry.confirm_pending = false;
                if (audio_out) audio_out->trigger_gear_click = true;
            }
        } else {
            bool can_pick = (!session->rivalry.challenge_active && session->rival_candidate_count > 0u);
            if (can_pick) {
                uint8_t total_opts = (uint8_t)(session->rival_candidate_count + 1u); /* +1 for NONE */
                if (input->menu_up_pressed) {
                    session->menu_cursor = (session->menu_cursor == 0u) ? (uint8_t)(total_opts - 1u) : (uint8_t)(session->menu_cursor - 1u);
                    if (audio_out) audio_out->trigger_gear_click = true;
                }
                if (input->menu_down_pressed) {
                    session->menu_cursor = (uint8_t)((session->menu_cursor + 1u) % total_opts);
                    if (audio_out) audio_out->trigger_gear_click = true;
                }
            }
            if (input->start_pressed) {
                if (audio_out) audio_out->trigger_gear_click = true;
                if (can_pick && session->menu_cursor < session->rival_candidate_count) {
                    uint8_t chosen = session->rival_candidates[session->menu_cursor];
                    if (session->rivalry.pilot_wins[chosen] > 0u || session->rivalry.pilot_losses[chosen] > 0u) {
                        session->rivalry.confirm_pending = true;
                        session->rivalry.confirm_pilot_id = chosen;
                        session->rivalry.confirm_cursor = 0u;
                    } else {
                        session->rivalry.rival_pilot_id = chosen;
                        session->rivalry.wins = 0u;
                        session->rivalry.losses = 0u;
                        session->rivalry.challenge_active = true;
                        session->rivalry.player_is_defender = false;
                        session->rivalry_is_pride = false;
                        session->rivalry_pace_boost = 0;
                        start_champ_race(session);
                    }
                } else {
                    if (!can_pick) {
                        /* Defender challenge already active */
                    } else {
                        session->rivalry.challenge_active = false;
                        session->rivalry_is_pride = false;
                        session->rivalry_pace_boost = 0;
                    }
                    start_champ_race(session);
                }
            }
        }
    } else if (session->screen == RM_SCREEN_RESULTS) {
        uint8_t max_scroll = (session->rider_count > 10u) ? (uint8_t)(session->rider_count - 10u) : 0u;
        if (input->menu_up_pressed && session->menu_cursor > 0u) {
            session->menu_cursor--;
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->menu_down_pressed && session->menu_cursor < max_scroll) {
            session->menu_cursor++;
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->start_pressed || input->menu_back_pressed) {
            if (audio_out) audio_out->trigger_gear_click = true;
            if (session->champ.active) {
                session->screen = RM_SCREEN_STANDINGS;
                session->menu_cursor = 0u;
            } else {
                session->screen = RM_SCREEN_MAIN_MENU;
                session->menu_cursor = 0u;
            }
        }
    } else if (session->screen == RM_SCREEN_STANDINGS) {
        uint8_t max_scroll = (session->pilot_count > 10u) ? (uint8_t)(session->pilot_count - 10u) : 0u;
        if (input->menu_up_pressed && session->menu_cursor > 0u) {
            session->menu_cursor--;
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->menu_down_pressed && session->menu_cursor < max_scroll) {
            session->menu_cursor++;
            if (audio_out) audio_out->trigger_gear_click = true;
        }
        if (input->start_pressed) {
            if (audio_out) audio_out->trigger_gear_click = true;
            if (session->career.active && session->career.event_kind != 0u) {
                session->screen = RM_SCREEN_CAREER_EVENT;
                session->menu_cursor = 0u;
            } else {
                advance_champ_round(session);
            }
        } else if (input->menu_back_pressed) {
            /* Save & Exit after advancing round so resume starts at next round */
            advance_champ_round(session);
            if (session->screen == RM_SCREEN_CIRCUIT_INFO) {
                session->save_req = session->career.active ? 2u : 1u;
                session->screen = RM_SCREEN_MAIN_MENU;
                session->menu_cursor = 0u;
            }
            if (audio_out) audio_out->trigger_gear_click = true;
        }
    } else if (session->screen == RM_SCREEN_CAREER_EVENT) {
        if (session->career.offer_pending) {
            if (input->menu_up_pressed || input->menu_down_pressed ||
                input->menu_left_pressed || input->menu_right_pressed) {
                session->career.offer_cursor ^= 1u;
                if (audio_out) audio_out->trigger_gear_click = true;
            }
            if (input->start_pressed) {
                if (audio_out) audio_out->trigger_gear_click = true;
                if (session->career.offer_cursor == 0u) {
                    swap_pilot_teams(session, session->selected_pilot_idx, session->career.offer_pilot_id);
                }
                session->career.offer_pending = false;
                session->career.event_kind = 0u;
                advance_champ_round(session);
            } else if (input->menu_back_pressed) {
                if (audio_out) audio_out->trigger_gear_click = true;
                session->career.offer_pending = false;
                session->career.event_kind = 0u;
                advance_champ_round(session);
            }
        } else if (input->start_pressed || input->menu_back_pressed) {
            if (audio_out) audio_out->trigger_gear_click = true;
            session->career.event_kind = 0u;
            advance_champ_round(session);
        }
    } else if (session->screen == RM_SCREEN_CHAMP_END) {
        if (input->start_pressed || input->menu_back_pressed) {
            if (audio_out) audio_out->trigger_gear_click = true;
            if (session->career.active && !session->champ_end_is_victory) {
                /* Start next season (Season 2 with G. Ceara or retry season) */
                session->champ.round_index = 0u;
                rm_memset(session->champ.points, 0, sizeof(session->champ.points));
                rm_memset(session->champ.wins, 0, sizeof(session->champ.wins));
                rm_memset(session->champ.last_race_pts, 0, sizeof(session->champ.last_race_pts));
                session->selected_track_idx = 0u;
                RmWeather w = roll_champ_weather(&session->rng);
                session->champ.round_weather = (uint8_t)w;
                rm_track_build(&session->track, &session->track_defs[0]);
                sync_session_weather(session, w);
                session->screen = RM_SCREEN_CIRCUIT_INFO;
                session->menu_cursor = 0u;
                session->is_practice = false;
                session->practice_pick_open = false;
                if (session->practice_laps < 1u || session->practice_laps > 10u) {
                    session->practice_laps = 3u;
                }
            } else {
                session->save_req = session->career.active ? 4u : 3u;
                session->champ.active = false;
                session->career.active = false;
                session->screen = RM_SCREEN_MAIN_MENU;
                session->menu_cursor = 0u;
            }
        }
    }
}

void rm_session_step(RmSession *session,
                     const RmInputState *input,
                     RmFramebuffer *fb,
                     RmAudioState *audio_out) {
    if (audio_out != NULL) {
        rm_memset(audio_out, 0, sizeof(*audio_out));
        audio_out->master_vol = session->sound.master_vol;
        audio_out->fx_vol = session->sound.fx_vol;
        audio_out->music_vol = session->sound.music_vol;
    }

    session->frame_count++;

    if (session->screen != RM_SCREEN_RACE) {
        step_menus(session, input, audio_out);
#ifndef RM_NO_SOFT_RENDER
        if (fb != NULL) {
            rm_menu_render(session, fb);
        }
#else
        (void)fb;
#endif
        return;
    }

    if (session->bg_toast_frames > 0u) session->bg_toast_frames--;
    if (session->trans_toast_frames > 0u) session->trans_toast_frames--;
    if (session->lap_rec_toast_frames > 0u) session->lap_rec_toast_frames--;
    if (session->phase != RM_RACE_PAUSED) session->rain_tick++;

    if (input->toggle_bg_pressed) {
        session->bg_mode = (session->bg_mode == RM_BG_PC_ANIMATED)
                               ? RM_BG_MEGADRIVE_CLASSIC
                               : RM_BG_PC_ANIMATED;
        session->bg_toast_frames = 90u;
    }
    if (input->toggle_trans_pressed) {
        session->transmission = (session->transmission == RM_TRANS_AUTO)
                                    ? RM_TRANS_MANUAL
                                    : RM_TRANS_AUTO;
        session->trans_toast_frames = 90u;
    }
    if (input->restart_pressed) {
        if (session->is_practice) {
            start_practice(session);
        } else if (session->is_qualifying) {
            start_qualifying(session);
        } else {
            rm_session_reset_race(session, true, false);
        }
    }

    switch (session->phase) {
        case RM_RACE_PRE_GRID:
            if (input->start_pressed) {
                session->phase = RM_RACE_COUNTDOWN;
                session->countdown_frames = RM_COUNTDOWN_TOTAL_FRAMES;
                session->start_light_go_frames = 0u;
            }
            break;

        case RM_RACE_COUNTDOWN: {
            RmRiderState *ply = &session->riders[session->player_rider_idx];
            if (input->throttle) {
                ply->rpm += FX_FROM_MILLI(26);
                if (ply->rpm >= FX_FROM_MILLI(1010)) {
                    ply->rpm = ((session->frame_count & 2u) != 0u)
                                   ? FX_FROM_MILLI(1030)
                                   : FX_FROM_MILLI(965);
                }
            } else {
                ply->rpm -= FX_FROM_MILLI(20);
                if (ply->rpm < FX_FROM_MILLI(180)) {
                    ply->rpm = FX_FROM_MILLI(180);
                }
            }

            if (session->countdown_frames > 0u) {
                if ((session->countdown_frames == 180u ||
                     session->countdown_frames == 120u ||
                     session->countdown_frames == 60u) && audio_out != NULL) {
                    audio_out->countdown_beep = 1u;
                }
                session->countdown_frames--;
                if (session->countdown_frames == 0u) {
                    session->phase = RM_RACE_ACTIVE;
                    session->start_light_go_frames = 60u;
                    if (audio_out != NULL) {
                        audio_out->countdown_beep = 2u;
                    }
                }
            }
            break;
        }

        case RM_RACE_PAUSED:
            if (input->pause_pressed) {
                session->phase = RM_RACE_ACTIVE;
            } else if (input->menu_back_pressed) {
                if (session->champ.active) {
                    bool was_practice = session->is_practice;
                    session->is_qualifying = false;
                    session->is_practice = false;
                    session->practice_pick_open = false;
                    session->screen = RM_SCREEN_CIRCUIT_INFO;
                    session->menu_cursor = was_practice ? 1u : 0u;
                } else {
                    session->screen = RM_SCREEN_MAIN_MENU;
                    session->menu_cursor = 0u;
                }
            }
            break;

        case RM_RACE_FINISHED:
            if (session->finish_guard_frames > 0u) {
                session->finish_guard_frames--;
            } else if (input->start_pressed || input->menu_back_pressed) {
                if (session->is_practice) {
                    session->is_practice = false;
                    session->practice_pick_open = false;
                    session->screen = RM_SCREEN_CIRCUIT_INFO;
                    session->menu_cursor = 2u; /* Ready on START QUALIFYING */
                } else if (session->is_qualifying) {
                    finish_qualifying(session, true);
                } else {
                    session->screen = RM_SCREEN_RESULTS;
                    session->menu_cursor = 0u;
                }
            }
            break;

        case RM_RACE_ACTIVE: {
            if (input->pause_pressed) {
                session->phase = RM_RACE_PAUSED;
                break;
            }
            session->race_frames++;
            if (session->start_light_go_frames > 0u) session->start_light_go_frames--;
            if (session->lap_flash_frames > 0u) session->lap_flash_frames--;
            int16_t ply_prev_lap = session->riders[session->player_rider_idx].lap;

#ifdef RM_SGDK_BUILD
            static RmRiderControl s_md_ai_cache[RM_MAX_RIDERS];
#endif
            for (uint8_t i = 0; i < session->rider_count; ++i) {
                RmRiderControl ctrl;
                if (i == session->player_rider_idx) {
                    ctrl.throttle = input->throttle;
                    ctrl.brake = input->brake;
                    ctrl.steer = 0;
                    if (input->steer_left && !input->steer_right) ctrl.steer = -FX_ONE;
                    else if (input->steer_right && !input->steer_left) ctrl.steer = FX_ONE;
                    ctrl.gear_up_pressed = input->gear_up_pressed;
                    ctrl.gear_down_pressed = input->gear_down_pressed;
                } else {
#ifdef RM_SGDK_BUILD
                    if (session->race_frames <= 2u || ((i & 1u) == (uint8_t)(session->race_frames & 1u))) {
                        rm_ai_compute_control(session, i, &s_md_ai_cache[i]);
                    }
                    ctrl = s_md_ai_cache[i];
#else
                    rm_ai_compute_control(session, i, &ctrl);
#endif
                }
                rm_physics_step_rider(session, i, &ctrl, audio_out);
            }

            rm_physics_resolve_collisions(session, audio_out);
            update_standings(session);

            /* Update parallax scroll from player speed & road curvature */
            const RmRiderState *ply = &session->riders[session->player_rider_idx];
            if (ply->lap > ply_prev_lap && ply_prev_lap >= 0) {
                uint32_t lap_frames = session->race_frames - session->lap_start_frames;
                session->lap_start_frames = session->race_frames;
                if (lap_frames > 0u && session->selected_track_idx < session->track_count) {
                    if (lap_frames > 3600000u) lap_frames = 3600000u;
                    uint32_t lap_ms = (lap_frames * 1000u + 30u) / 60u;
                    uint32_t cur_rec = session->track_records_ms[session->selected_track_idx];
                    uint32_t ref_ms = session->best_lap_ms;
                    if (ref_ms == 0u) ref_ms = cur_rec;
                    if (ref_ms > 0u) {
                        session->last_lap_delta_ms = (int32_t)lap_ms - (int32_t)ref_ms;
                        session->last_lap_has_delta = true;
                    } else {
                        session->last_lap_delta_ms = 0;
                        session->last_lap_has_delta = false;
                    }
                    session->last_lap_ms = lap_ms;
                    session->lap_flash_frames = 180u;
                    if (session->best_lap_ms == 0u || lap_ms < session->best_lap_ms) {
                        session->best_lap_ms = lap_ms;
                    }
                    if (cur_rec == 0u || lap_ms < cur_rec) {
                        session->track_records_ms[session->selected_track_idx] = lap_ms;
                        session->records_dirty = true;
                        session->lap_rec_toast_ms = lap_ms;
                        session->lap_rec_toast_frames = 150u;
                    }
                }
            }
            RmTrackSample s_ply;
            rm_track_sample(&session->track, ply->z, &s_ply);
            fx16_t raw_scroll = fx_mul(fx_mul(ply->speed_mps, s_ply.curve), FX_FROM_MILLI(65));
            uint8_t sp_pct = (session->game_speed_pct >= 50u && session->game_speed_pct <= 120u)
                                 ? session->game_speed_pct
                                 : 100u;
            session->bg_scroll_x += (sp_pct == 100u)
                                        ? raw_scroll
                                        : fx_mul(raw_scroll, FX_FROM_MILLI((int32_t)sp_pct * 10));

            if (ply->status == RM_RIDER_RETIRED && ply->state_timer_frames == 0u) {
                if (!session->is_qualifying) {
                    fx16_t race_dist_m = fx_mul(FX_FROM_INT((int32_t)session->total_laps),
                                                session->track.total_length_m);
                    for (uint8_t i = 0u; i < session->rider_count; ++i) {
                        RmRiderState *r = &session->riders[i];
                        if (r->status != RM_RIDER_RETIRED) {
                            if (r->lap >= (int16_t)session->total_laps) {
                                if (r->finish_frames == 0u) r->finish_frames = session->race_frames;
                            } else {
                                fx16_t rem = race_dist_m - r->total_dist;
                                if (rem < 0) rem = 0;
                                fx16_t est_speed = FX_FROM_INT(58);
                                fx16_t rem_sec = fx_div(rem, est_speed);
                                int32_t rem_frames = (int32_t)(((int64_t)rem_sec * 60 + 32768) >> 16);
                                if (rem_frames < 1) rem_frames = 1;
                                r->finish_frames = session->race_frames + (uint32_t)rem_frames;
                            }
                        }
                    }
                    update_standings(session);
                    if (session->champ.active) {
                        finalize_champ_race(session);
                    }
                }
                session->phase = RM_RACE_FINISHED;
                session->finish_guard_frames = 25u;
            } else if (ply->lap >= (int16_t)session->total_laps) {
                if (session->is_practice) {
                    session->phase = RM_RACE_FINISHED;
                    session->finish_guard_frames = 25u;
                    break;
                } else if (session->is_qualifying) {
                    finish_qualifying(session, false);
                    session->phase = RM_RACE_FINISHED;
                } else {
                    fx16_t race_dist_m = fx_mul(FX_FROM_INT((int32_t)session->total_laps),
                                                session->track.total_length_m);
                    for (uint8_t i = 0u; i < session->rider_count; ++i) {
                        RmRiderState *r = &session->riders[i];
                        if (r->status != RM_RIDER_RETIRED) {
                            if (r->lap >= (int16_t)session->total_laps) {
                                if (r->finish_frames == 0u) r->finish_frames = session->race_frames;
                            } else {
                                fx16_t rem = race_dist_m - r->total_dist;
                                if (rem < 0) rem = 0;
                                fx16_t est_speed = FX_FROM_INT(58);
                                fx16_t rem_sec = fx_div(rem, est_speed);
                                int32_t rem_frames = (int32_t)(((int64_t)rem_sec * 60 + 32768) >> 16);
                                if (rem_frames < 1) rem_frames = 1;
                                r->finish_frames = session->race_frames + (uint32_t)rem_frames;
                            }
                        }
                    }
                    update_standings(session);
                    if (session->champ.active) {
                        finalize_champ_race(session);
                    }
                    session->phase = RM_RACE_FINISHED;
                    session->screen = RM_SCREEN_RESULTS;
                    session->menu_cursor = 0u;
                }
#ifndef RM_NO_SOFT_RENDER
                if (fb != NULL) {
                    rm_menu_render(session, fb);
                }
#endif
                return;
            }
            break;
        }
    }

    if (audio_out != NULL) {
        const RmRiderState *ply = &session->riders[session->player_rider_idx];
        audio_out->engine_rpm = ply->rpm;
        audio_out->engine_throttle = input->throttle && (session->phase == RM_RACE_ACTIVE || session->phase == RM_RACE_COUNTDOWN);
        audio_out->engine_active = (session->phase == RM_RACE_ACTIVE || session->phase == RM_RACE_COUNTDOWN) &&
                                   (ply->status != RM_RIDER_RETIRED);
    }

#ifndef RM_NO_SOFT_RENDER
    if (fb != NULL) {
        rm_render_init_palette_weather(fb, session->weather);
        rm_render_frame(session, fb);
    }
#endif
}
