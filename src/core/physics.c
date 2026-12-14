#include "physics.h"

#define RM_HEAVY_IMPACT_THRESHOLD FX_FROM_MILLI(420)

typedef struct {
    uint16_t p_both_permille;
    uint16_t p_a_permille;
    uint16_t p_b_permille;
} RmCrashTableRow;

/* Static probability table indexed by impact tier (0..2) */
static const RmCrashTableRow g_crash_table[3] = {
    {  90u, 220u, 220u }, /* Tier 0: medium-hard impact */
    { 210u, 280u, 280u }, /* Tier 1: hard impact */
    { 420u, 260u, 260u }  /* Tier 2: severe impact */
};

fx16_t rm_kmh_to_mps(fx16_t kmh) {
    /* 1 / 3.6 = 0.277778 -> 18204 in Q16.16 */
    return fx_mul(kmh, FX_FROM_MILLI(278));
}

fx16_t rm_mps_to_kmh(fx16_t mps) {
    return fx_mul(mps, FX_FROM_MILLI(3600));
}

fx16_t rm_physics_compute_effective_grip(const RmTrack *track,
                                         const RmTrackSample *sample,
                                         const RmBikeSpec *bike,
                                         fx16_t lateral_x) {
    RmWeather w = track->weather;
    if (w == RM_WEATHER_SUNNY && track->condition == RM_SURFACE_WET) {
        w = RM_WEATHER_RAIN;
    }
    fx16_t surface_factor = rm_weather_grip_mul(w);
    fx16_t base = fx_mul(track->base_grip, surface_factor);
    base = fx_mul(base, sample->grip_mod);
    base = fx_mul(base, bike->grip);

    /* Banking helps grip when banked into the corner, hurts if off-camber */
    fx16_t bank_abs = fx_abs(sample->banking);
    if (bank_abs > FX_FROM_MILLI(10)) {
        int32_t same_sign = ((sample->curve > 0 && sample->banking > 0) ||
                             (sample->curve < 0 && sample->banking < 0));
        if (same_sign) {
            base += fx_mul(bank_abs, FX_FROM_MILLI(380));
        } else {
            base -= fx_mul(bank_abs, FX_FROM_MILLI(220));
        }
    }

    /* Grass/off-road severe grip drop */
    if (fx_abs(lateral_x) > FX_FROM_MILLI(1050)) {
        base = fx_mul(base, FX_FROM_MILLI(380));
    }

    return fx_max(base, FX_FROM_MILLI(250));
}

void rm_rider_trigger_fall(RmRiderState *rider, const RmBikeSpec *bike, fx16_t severity) {
    (void)bike;
    if (rider->status == RM_RIDER_CRASH_SLIDE || rider->status == RM_RIDER_RETIRED) {
        return;
    }
    rider->status = RM_RIDER_CRASH_SLIDE;
    rider->state_timer_frames = 85u;
    rider->blink_frames = 120u;
    rider->excess_timer = 0;
    rider->excess_load = 0;
    rider->warn_limit_exclamation = false;
    rider->warn_smoke = false;
    rider->warn_sparks = true;
    rider->off_track_checked = false;

    fx16_t dmg = fx_clamp(severity, FX_FROM_INT(8), FX_FROM_INT(28));
    rider->endurance -= dmg;
    if (rider->endurance < 0) {
        rider->endurance = 0;
    }
}

RmCollisionOutcome rm_collision_eval_directed(fx16_t impact_power,
                                              fx16_t skill_a,
                                              fx16_t skill_b,
                                              int32_t aggressor_bias,
                                              uint32_t roll_0_999) {
    if (impact_power < RM_HEAVY_IMPACT_THRESHOLD) {
        return RM_COLL_OUTCOME_NONE;
    }

    int32_t tier = 0;
    if (impact_power >= FX_FROM_MILLI(850)) {
        tier = 2;
    } else if (impact_power >= FX_FROM_MILLI(620)) {
        tier = 1;
    }

    const RmCrashTableRow *row = &g_crash_table[tier];
    int32_t avg_skill = (int32_t)FX_ROUND_INT(fx_mul(skill_a + skill_b, FX_FROM_MILLI(500)) * 200);
    int32_t skill_diff = (int32_t)FX_ROUND_INT(fx_mul(skill_a - skill_b, FX_FROM_INT(180)));

    int32_t p_both = (int32_t)row->p_both_permille - (avg_skill / 2);
    int32_t p_a = (int32_t)row->p_a_permille - skill_diff;
    int32_t p_b = (int32_t)row->p_b_permille + skill_diff;

    if (p_both < 20) p_both = 20;
    if (p_a < 40) p_a = 40;
    if (p_b < 40) p_b = 40;

    if (aggressor_bias > 100) aggressor_bias = 100;
    if (aggressor_bias < -100) aggressor_bias = -100;

    if (aggressor_bias > 0) {
        p_both = p_both - (p_both * aggressor_bias * 65) / 10000;
        if (p_both < 5) p_both = 5;
        p_b = p_b - (p_b * aggressor_bias * 75) / 10000;
        if (p_b < 15) p_b = 15;
        p_a = p_a + (p_a * aggressor_bias * 40) / 10000;
    } else if (aggressor_bias < 0) {
        int32_t mag = -aggressor_bias;
        p_both = p_both - (p_both * mag * 65) / 10000;
        if (p_both < 5) p_both = 5;
        p_a = p_a - (p_a * mag * 75) / 10000;
        if (p_a < 15) p_a = 15;
        p_b = p_b + (p_b * mag * 40) / 10000;
    }

    int32_t total = p_both + p_a + p_b;
    if (total > 960) {
        int32_t excess = total - 960;
        p_both -= excess / 3;
        p_a -= excess / 3;
        p_b -= excess / 3;
    }

    uint32_t r = roll_0_999 % 1000u;
    if ((int32_t)r < p_both) {
        return RM_COLL_OUTCOME_FALL_BOTH;
    }
    if ((int32_t)r < p_both + p_a) {
        return RM_COLL_OUTCOME_FALL_A;
    }
    if ((int32_t)r < p_both + p_a + p_b) {
        return RM_COLL_OUTCOME_FALL_B;
    }
    return RM_COLL_OUTCOME_NONE;
}

RmCollisionOutcome rm_collision_eval_table(fx16_t impact_power,
                                           fx16_t skill_a,
                                           fx16_t skill_b,
                                           uint32_t roll_0_999) {
    return rm_collision_eval_directed(impact_power, skill_a, skill_b, 0, roll_0_999);
}

static void step_gearbox(RmRiderState *r,
                         const RmBikeSpec *bike,
                         RmWeather weather,
                         RmTransmissionMode mode,
                         const RmRiderControl *ctrl,
                         bool is_player,
                         RmAudioState *audio_out) {
    fx16_t top_mps = fx_mul(rm_kmh_to_mps(bike->top_speed_kmh), rm_weather_top_speed_mul(weather));
    if (r->gear < 1u) r->gear = 1u;
    if (r->gear > 6u) r->gear = 6u;

    fx16_t gear_max = fx_mul(top_mps, bike->gear_top_ratio[r->gear - 1u]);
    if (gear_max < FX_FROM_INT(5)) gear_max = FX_FROM_INT(5);

    fx16_t rpm = fx_div(r->speed_mps, gear_max);
    rpm = fx_clamp(rpm, FX_FROM_MILLI(150), FX_FROM_MILLI(1080));

    if (!is_player || mode == RM_TRANS_AUTO) {
        if (rpm >= FX_FROM_MILLI(950) && r->gear < 6u) {
            r->gear++;
            if (is_player && audio_out != NULL) {
                audio_out->trigger_gear_click = true;
            }
        } else if (rpm <= FX_FROM_MILLI(560) && r->gear > 1u) {
            r->gear--;
            if (is_player && audio_out != NULL) {
                audio_out->trigger_gear_click = true;
            }
        }
    } else {
        if (ctrl->gear_up_pressed && r->gear < 6u) {
            r->gear++;
            if (audio_out != NULL) {
                audio_out->trigger_gear_click = true;
            }
        } else if (ctrl->gear_down_pressed && r->gear > 1u) {
            r->gear--;
            if (audio_out != NULL) {
                audio_out->trigger_gear_click = true;
            }
        }
    }

    gear_max = fx_mul(top_mps, bike->gear_top_ratio[r->gear - 1u]);
    if (gear_max < FX_FROM_INT(5)) gear_max = FX_FROM_INT(5);
    r->rpm = fx_clamp(fx_div(r->speed_mps, gear_max), FX_FROM_MILLI(150), FX_FROM_MILLI(1080));
}

void rm_physics_step_rider(RmSession *session,
                           uint8_t rider_idx,
                           const RmRiderControl *ctrl,
                           RmAudioState *audio_out) {
    RmRiderState *r = &session->riders[rider_idx];
    const RmBikeSpec *bike = &session->bikes[r->bike_idx];
    const RmPilotSpec *pilot = &session->pilots[r->pilot_idx];
    const RmTrack *track = &session->track;
    const fx16_t dt = rm_effective_dt(session);

    if (session->is_practice) {
        r->endurance = bike->endurance_max;
    }

    if (r->blink_frames > 0u) r->blink_frames--;
    if (r->hit_flash_frames > 0u) r->hit_flash_frames--;

    if (r->status == RM_RIDER_RETIRED) {
        r->speed_mps = 0;
        r->warn_limit_exclamation = false;
        r->warn_smoke = (r->state_timer_frames > 0u);
        r->warn_sparks = false;
        if (r->state_timer_frames > 0u) {
            r->state_timer_frames--;
        }
        return;
    }

    /* Crash slide & recovery state machine (no steering while crashed, strong ground friction) */
    if (r->status == RM_RIDER_CRASH_SLIDE) {
        fx16_t slide_decel = FX_FROM_INT(85) + fx_mul(r->speed_mps, FX_FROM_MILLI(900));
        r->speed_mps = fx_max(0, r->speed_mps - fx_mul(slide_decel, dt));
        r->z = rm_track_wrap_z(track, r->z + fx_mul(r->speed_mps, dt));
        r->total_dist += fx_mul(r->speed_mps, dt);
        r->lateral_x += fx_mul(r->lateral_vel, dt);
        r->lateral_x = fx_clamp(r->lateral_x, -FX_FROM_MILLI(1750), FX_FROM_MILLI(1750));
        r->lateral_vel = fx_lerp(r->lateral_vel, 0, FX_FROM_MILLI(55));
        r->lean = 0;
        if (r->state_timer_frames > 0u) {
            r->state_timer_frames--;
        } else if (r->endurance <= 0) {
            r->status = RM_RIDER_RETIRED;
            r->state_timer_frames = 90u;
            r->blink_frames = 0u;
            r->speed_mps = 0;
            r->lateral_vel = 0;
            r->warn_sparks = false;
            r->warn_smoke = true;
        } else {
            r->status = RM_RIDER_RECOVERING;
            r->state_timer_frames = 35u;
            r->blink_frames = 165u;
            r->gear = 1u;
            r->speed_mps = FX_FROM_INT(12);
            r->lateral_vel = 0;
            r->warn_sparks = false;
        }
        return;
    }

    if (r->status == RM_RIDER_RECOVERING) {
        r->lean = 0;
        if (r->state_timer_frames > 0u) {
            r->state_timer_frames--;
            if (fx_abs(r->lateral_x) > FX_FROM_MILLI(750)) {
                fx16_t rec_target = (r->lateral_x > 0) ? FX_FROM_MILLI(500) : -FX_FROM_MILLI(500);
                r->lateral_x = fx_lerp(r->lateral_x, rec_target, FX_FROM_MILLI(120));
            }
        } else {
            r->status = RM_RIDER_RACING;
        }
    }

    RmTrackSample sample;
    rm_track_sample(track, r->z, &sample);

    /* Gearbox */
    step_gearbox(r, bike, track->weather, session->transmission, ctrl, r->is_player, audio_out);

    fx16_t top_mps = fx_mul(rm_kmh_to_mps(bike->top_speed_kmh), rm_weather_top_speed_mul(track->weather));
    bool is_boosted_challenger = (!r->is_player && session->career.active &&
                                  session->rivalry.challenge_active &&
                                  session->rivalry.player_is_defender &&
                                  r->pilot_idx == session->rivalry.rival_pilot_id &&
                                  session->rivalry_pace_boost > 0);
    if (is_boosted_challenger) {
        top_mps = fx_mul(top_mps, FX_ONE + fx_mul(session->rivalry_pace_boost, FX_FROM_MILLI(600)));
    }
    fx16_t gear_max = fx_mul(top_mps, bike->gear_top_ratio[r->gear - 1u]);

    /* Longitudinal acceleration & braking */
    fx16_t accel_mps2 = 0;
    if (ctrl->throttle && !ctrl->brake) {
        fx16_t base_acc = fx_mul(FX_FROM_MILLI(17500), bike->accel);
        base_acc = fx_mul(base_acc, rm_weather_accel_mul(track->weather));
        if (is_boosted_challenger) {
            base_acc = fx_mul(base_acc, FX_ONE + fx_mul(session->rivalry_pace_boost, FX_FROM_MILLI(800)));
        }
        /* Power curve: strong midrange, weaker if lugging or at rev limit */
        fx16_t torque = FX_ONE;
        if (r->rpm < FX_FROM_MILLI(420)) {
            torque = FX_FROM_MILLI(620);
        } else if (r->rpm > FX_FROM_MILLI(990)) {
            torque = FX_FROM_MILLI(150);
        }
        /* Top speed aero taper */
        fx16_t speed_ratio = fx_div(r->speed_mps, top_mps);
        fx16_t aero_factor = fx_max(FX_FROM_MILLI(180), FX_ONE - fx_mul(speed_ratio, FX_FROM_MILLI(650)));
        accel_mps2 = fx_mul(fx_mul(base_acc, torque), aero_factor);
    } else if (ctrl->brake) {
        fx16_t brake_acc = fx_mul(FX_FROM_INT(29), bike->braking);
        brake_acc = fx_mul(brake_acc, rm_weather_brake_mul(track->weather));
        accel_mps2 = -brake_acc;
    } else {
        /* Stronger 2-stroke / MotoGP engine braking when off throttle & brake */
        accel_mps2 = -FX_FROM_INT(10) - fx_mul(r->speed_mps, FX_FROM_MILLI(65));
    }

    /* Slope gravity effect */
    accel_mps2 -= fx_mul(sample.slope, FX_FROM_INT(24));

    /* Off-road grass/gravel drag (strong at high speed, still allows accelerating from 0) */
    if (fx_abs(r->lateral_x) > FX_FROM_MILLI(1050)) {
        accel_mps2 -= FX_FROM_INT(2) + fx_mul(r->speed_mps, FX_FROM_MILLI(580));
    }

    r->speed_mps = fx_clamp(r->speed_mps + fx_mul(accel_mps2, dt), 0, top_mps);
    if (r->is_player && session->transmission == RM_TRANS_MANUAL && r->speed_mps > gear_max) {
        /* Manual rev-limiter cap */
        r->speed_mps = fx_lerp(r->speed_mps, gear_max, FX_FROM_MILLI(250));
    }

    /* Steering & sluggish gyroscopic lean (Super Hang-On feel) */
    fx16_t steer_in = fx_clamp(ctrl->steer, -FX_ONE, FX_ONE);
    fx16_t speed_norm = fx_div(r->speed_mps, top_mps);
    fx16_t steer_weather = rm_weather_steer_mul(track->weather);
    /* Higher speed -> heavier gyroscopic resistance when leaning or flipping side-to-side */
    fx16_t lean_rate = fx_mul(fx_lerp(FX_FROM_MILLI(115), FX_FROM_MILLI(52), speed_norm), steer_weather);
    r->lean = fx_lerp(r->lean, steer_in, lean_rate);

    fx16_t steer_auth = fx_mul(FX_FROM_MILLI(1850), fx_clamp(speed_norm + FX_FROM_MILLI(220), FX_FROM_MILLI(240), FX_ONE));
    steer_auth = fx_mul(steer_auth, steer_weather);
    if (fx_abs(r->lateral_x) > FX_FROM_MILLI(1050)) {
        steer_auth = fx_mul(steer_auth, FX_FROM_MILLI(620));
    }

    /* Super-quadratic speed multiplier for centrifugal force (forces braking in tight corners) */
    fx16_t speed_sq = fx_mul(speed_norm, speed_norm);
    fx16_t speed_mult = fx_mul(speed_sq, FX_FROM_MILLI(850) + fx_mul(speed_norm, FX_FROM_MILLI(500)));

    fx16_t bank_push_mod = FX_ONE;
    if ((sample.curve > 0 && sample.banking > 0) || (sample.curve < 0 && sample.banking < 0)) {
        bank_push_mod = fx_max(FX_FROM_MILLI(500), FX_ONE - fx_mul(fx_abs(sample.banking), FX_FROM_MILLI(420)));
    }
    fx16_t centrifugal = fx_mul(fx_mul(sample.curve, speed_mult), fx_mul(FX_FROM_MILLI(2550), bank_push_mod));

    /* Steering moves bike across road; centrifugal pushes outward */
    fx16_t target_lat_vel = fx_mul(r->lean, steer_auth) - centrifugal;
    r->lateral_vel = fx_lerp(r->lateral_vel, target_lat_vel, FX_FROM_MILLI(190));
    r->lateral_x += fx_mul(r->lateral_vel, dt);
    r->lateral_x = fx_clamp(r->lateral_x, -FX_FROM_MILLI(1750), FX_FROM_MILLI(1750));

    /* Off-track excursion: 15% direct crash chance when clearly off-track at high speed & steep exit angle without turning/braking */
    fx16_t abs_lat = fx_abs(r->lateral_x);
    if (abs_lat > FX_FROM_MILLI(1280)) {
        if (!r->off_track_checked) {
            r->off_track_checked = true;
            fx16_t outward_vel = (r->lateral_x > 0) ? r->lateral_vel : -r->lateral_vel;
            fx16_t inward_lean = (r->lateral_x > 0) ? -r->lean : r->lean;
            if (r->status == RM_RIDER_RACING &&
                r->blink_frames == 0u &&
                speed_norm >= FX_FROM_MILLI(680) &&
                outward_vel >= FX_FROM_MILLI(950) &&
                !ctrl->brake &&
                inward_lean < FX_FROM_MILLI(350)) {
                if (rm_rng_permille(&session->rng) < 150u) {
                    rm_rider_trigger_fall(r, bike, FX_FROM_INT(18));
                    if (session->is_practice) {
                        r->endurance = bike->endurance_max;
                    }
                    if (r->is_player && audio_out != NULL) {
                        audio_out->trigger_crash_sfx = true;
                    }
                    return;
                }
            }
        }
    } else if (abs_lat <= FX_FROM_MILLI(1000)) {
        r->off_track_checked = false;
    }

    /* Advance track Z at configured MotoGP speed */
    fx16_t dz = fx_mul(r->speed_mps, dt);
    fx16_t prev_z = r->z;
    fx16_t new_z = prev_z + dz;
    if (new_z >= track->total_length_m) {
        new_z -= track->total_length_m;
        r->lap++;
        if (r->lap >= (int16_t)session->total_laps && r->finish_frames == 0u) {
            r->finish_frames = session->race_frames;
        }
    }
    r->z = new_z;
    r->total_dist += dz;

    /* Corner excess detection (GP500 style ! + tire smoke + squeal + fall risk) */
    fx16_t curve_abs = fx_abs(sample.curve);
    fx16_t effective_grip = rm_physics_compute_effective_grip(track, &sample, bike, r->lateral_x);

    r->warn_limit_exclamation = false;
    r->warn_smoke = false;
    r->warn_sparks = false;
    r->excess_load = 0;

    if ((ctrl->throttle || ctrl->brake) &&
        curve_abs > FX_FROM_MILLI(200) &&
        speed_norm > FX_FROM_MILLI(420) &&
        fx_abs(r->lean) > FX_FROM_MILLI(380)) {
        fx16_t lat_demand = fx_mul(curve_abs, fx_mul(speed_mult, FX_FROM_MILLI(1020)));
        fx16_t long_in = ctrl->brake ? FX_FROM_MILLI(720) : FX_FROM_MILLI(240);
        fx16_t long_demand = fx_mul(long_in, fx_abs(r->lean));
        fx16_t total_demand = lat_demand + long_demand;

        if (total_demand > effective_grip + FX_FROM_MILLI(80)) {
            fx16_t excess = total_demand - (effective_grip + FX_FROM_MILLI(80));
            r->excess_load = excess;
            r->warn_limit_exclamation = true;
            r->warn_smoke = true;
            if (fx_abs(r->lean) > FX_FROM_MILLI(780)) {
                r->warn_sparks = true;
            }
            r->excess_timer += fx_mul(dt, FX_ONE + fx_mul(excess, FX_FROM_MILLI(1400)));

            if (r->is_player && audio_out != NULL) {
                audio_out->squeal_level = fx_clamp(fx_mul(excess, FX_FROM_INT(3)), FX_FROM_MILLI(200), FX_ONE);
            }

            /* 0.70s grace period before fall roll begins */
            if (r->excess_timer > FX_FROM_MILLI(700)) {
                fx16_t over_time = r->excess_timer - FX_FROM_MILLI(700);
                fx16_t raw_chance = fx_mul(excess, FX_FROM_INT(55)) + fx_mul(over_time, FX_FROM_INT(22));
                fx16_t skill_mit = FX_ONE - fx_mul(pilot->skill, FX_FROM_MILLI(600));
                fx16_t grip_mit = fx_div(FX_ONE, fx_max(bike->grip, FX_FROM_MILLI(500)));
                fx16_t final_chance = fx_mul(fx_mul(raw_chance, skill_mit), grip_mit);
                int32_t permille = FX_ROUND_INT(final_chance);
                if (permille < 2) permille = 2;
                if (permille > 130) permille = 130;

                if ((int32_t)rm_rng_permille(&session->rng) < permille) {
                    rm_rider_trigger_fall(r, bike, FX_FROM_INT(16) + fx_mul(excess, FX_FROM_INT(20)));
                    if (session->is_practice) {
                        r->endurance = bike->endurance_max;
                    }
                    if (r->is_player && audio_out != NULL) {
                        audio_out->trigger_crash_sfx = true;
                    }
                }
            }
        } else {
            r->excess_timer = fx_max(0, r->excess_timer - fx_mul(dt, FX_FROM_INT(2)));
        }
    } else {
        r->excess_timer = fx_max(0, r->excess_timer - fx_mul(dt, FX_FROM_INT(3)));
    }
}

void rm_physics_resolve_collisions(RmSession *session, RmAudioState *audio_out) {
    const fx16_t collide_z = FX_FROM_MILLI(2000);
    const fx16_t collide_x = FX_FROM_MILLI(155);
    fx16_t half_len = fx_div(session->track.total_length_m, FX_FROM_INT(2));

    for (uint8_t i = 0; i < session->rider_count; ++i) {
        RmRiderState *a = &session->riders[i];
        if (a->status != RM_RIDER_RACING || a->blink_frames > 0u) continue;

        for (uint8_t j = (uint8_t)(i + 1u); j < session->rider_count; ++j) {
            RmRiderState *b = &session->riders[j];
            if (b->status != RM_RIDER_RACING || b->blink_frames > 0u) continue;

            fx16_t dz = a->z - b->z;
            if (dz > half_len) dz -= session->track.total_length_m;
            if (dz < -half_len) dz += session->track.total_length_m;
            if (fx_abs(dz) >= collide_z) continue;

            fx16_t dx = a->lateral_x - b->lateral_x;
            if (fx_abs(dx) >= collide_x) continue;

            fx16_t dv_long = fx_abs(a->speed_mps - b->speed_mps);
            fx16_t dv_lat = fx_abs(a->lateral_vel - b->lateral_vel);
            fx16_t impact_power = fx_div(dv_long, FX_FROM_INT(32)) + fx_div(dv_lat, FX_FROM_INT(4));

            /* Separate laterally */
            fx16_t push_dir = (dx >= 0) ? FX_ONE : -FX_ONE;
            fx16_t bounce = FX_FROM_MILLI(140) + fx_min(fx_mul(impact_power, FX_FROM_MILLI(120)), FX_FROM_MILLI(180));
            a->lateral_x = fx_clamp(a->lateral_x + fx_mul(push_dir, bounce), -FX_FROM_MILLI(1650), FX_FROM_MILLI(1650));
            b->lateral_x = fx_clamp(b->lateral_x - fx_mul(push_dir, bounce), -FX_FROM_MILLI(1650), FX_FROM_MILLI(1650));
            a->lateral_vel += fx_mul(push_dir, FX_FROM_MILLI(750));
            b->lateral_vel -= fx_mul(push_dir, FX_FROM_MILLI(750));

            a->hit_flash_frames = 10u;
            b->hit_flash_frames = 10u;
            a->warn_sparks = true;
            b->warn_sparks = true;

            /* Speed scrub */
            a->speed_mps = fx_mul(a->speed_mps, FX_FROM_MILLI(930));
            b->speed_mps = fx_mul(b->speed_mps, FX_FROM_MILLI(930));

            if (impact_power < RM_HEAVY_IMPACT_THRESHOLD) {
                a->endurance = fx_max(0, a->endurance - FX_FROM_MILLI(1500));
                b->endurance = fx_max(0, b->endurance - FX_FROM_MILLI(1500));
                if ((a->is_player || b->is_player) && audio_out != NULL) {
                    audio_out->trigger_bump_sfx = true;
                }
            } else {
                const RmPilotSpec *pa = &session->pilots[a->pilot_idx];
                const RmPilotSpec *pb = &session->pilots[b->pilot_idx];
                uint32_t roll = rm_rng_permille(&session->rng);

                int32_t bias = 0;
                if (dz > FX_FROM_MILLI(400) && b->speed_mps > a->speed_mps + FX_FROM_INT(2)) {
                    bias = -100; /* b rear-ended a */
                } else if (dz < -FX_FROM_MILLI(400) && a->speed_mps > b->speed_mps + FX_FROM_INT(2)) {
                    bias = 100; /* a rear-ended b */
                } else {
                    fx16_t a_into = (dx > 0) ? -a->lateral_vel : a->lateral_vel;
                    fx16_t b_into = (dx > 0) ? b->lateral_vel : -b->lateral_vel;
                    if (a_into > b_into + FX_FROM_MILLI(200)) {
                        bias = 50;
                    } else if (b_into > a_into + FX_FROM_MILLI(200)) {
                        bias = -50;
                    }
                }
                RmCollisionOutcome out = rm_collision_eval_directed(impact_power, pa->skill, pb->skill, bias, roll);

                fx16_t sev = FX_FROM_INT(12) + fx_mul(impact_power, FX_FROM_INT(12));
                if (out == RM_COLL_OUTCOME_FALL_A || out == RM_COLL_OUTCOME_FALL_BOTH) {
                    rm_rider_trigger_fall(a, &session->bikes[a->bike_idx], sev);
                } else {
                    a->endurance = fx_max(0, a->endurance - FX_FROM_INT(4));
                }
                if (out == RM_COLL_OUTCOME_FALL_B || out == RM_COLL_OUTCOME_FALL_BOTH) {
                    rm_rider_trigger_fall(b, &session->bikes[b->bike_idx], sev);
                } else {
                    b->endurance = fx_max(0, b->endurance - FX_FROM_INT(4));
                }

                if ((a->is_player || b->is_player) && audio_out != NULL) {
                    if (out != RM_COLL_OUTCOME_NONE) {
                        audio_out->trigger_crash_sfx = true;
                    } else {
                        audio_out->trigger_bump_sfx = true;
                    }
                }
            }
        }
    }
}
