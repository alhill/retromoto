#include "ai.h"

void rm_ai_compute_control(const RmSession *session,
                           uint8_t rider_idx,
                           RmRiderControl *out_ctrl) {
    rm_memset(out_ctrl, 0, sizeof(*out_ctrl));

    const RmRiderState *ai = &session->riders[rider_idx];
    const RmPilotSpec *pilot = &session->pilots[ai->pilot_idx];
    const RmBikeSpec *bike = &session->bikes[ai->bike_idx];
    const RmTrack *track = &session->track;
    const RmRiderState *player = &session->riders[session->player_rider_idx];

    if (ai->status == RM_RIDER_CRASH_SLIDE || ai->status == RM_RIDER_RETIRED) {
        return;
    }

    static const int32_t sample_dists[5] = { 0, 20, 44, 72, 104 };
    RmTrackSample s_now, s_near;
    rm_track_sample(track, ai->z, &s_now);
    rm_track_sample(track, ai->z + FX_FROM_INT(20), &s_near);

    fx16_t top_mps = fx_mul(rm_kmh_to_mps(bike->top_speed_kmh), rm_weather_top_speed_mul(track->weather));

    /* Base pace scaled by pilot skill (0.86 .. 0.99) and difficulty */
    fx16_t pace = FX_FROM_MILLI(860) + fx_mul(pilot->skill, FX_FROM_MILLI(130));
    static const fx16_t diff_mult[4] = {
        FX_FROM_MILLI(860),  /* EASY */
        FX_FROM_MILLI(950),  /* NORMAL */
        FX_FROM_MILLI(1020), /* PRO */
        FX_FROM_MILLI(1090)  /* LEGEND */
    };
    pace = fx_mul(pace, diff_mult[session->difficulty & 3u]);
    bool boosted_riv = (session->career.active && session->rivalry.challenge_active &&
                        session->rivalry.player_is_defender &&
                        ai->pilot_idx == session->rivalry.rival_pilot_id &&
                        session->rivalry_pace_boost > 0);
    if (boosted_riv) {
        pace += session->rivalry_pace_boost;
    }

    /* Subtle discrete rubber-band hook (+/- 3%) */
    fx16_t gap_to_player = ai->total_dist - player->total_dist;
    if (gap_to_player > FX_FROM_INT(90)) {
        pace -= session->rubber_band_strength;
    } else if (gap_to_player < -FX_FROM_INT(90)) {
        pace += session->rubber_band_strength;
    }

    fx16_t target_mps = fx_mul(top_mps, pace);
    fx16_t a_brake = fx_mul(FX_FROM_INT(25) + fx_mul(pilot->skill, FX_FROM_INT(5)), bike->braking);
    a_brake = fx_mul(a_brake, rm_weather_brake_mul(track->weather));
    fx16_t two_a_brake = a_brake << 1;
    fx16_t apex_factor = (track->weather == RM_WEATHER_RAIN) ? FX_FROM_MILLI(500) : FX_FROM_MILLI(560);

    for (int k = 0; k < 5; ++k) {
        RmTrackSample sk;
        if (k == 0) {
            sk = s_now;
        } else if (k == 1) {
            sk = s_near;
        } else {
            rm_track_sample(track, ai->z + FX_FROM_INT(sample_dists[k]), &sk);
        }

        fx16_t c_abs = fx_abs(sk.curve);
        if (c_abs > FX_FROM_MILLI(180)) {
            fx16_t eff_grip_k = rm_physics_compute_effective_grip(track, &sk, bike, ai->lateral_x);
            if (boosted_riv) {
                eff_grip_k = fx_mul(eff_grip_k, FX_ONE + fx_mul(session->rivalry_pace_boost, FX_FROM_MILLI(1500)));
            }
            fx16_t ratio = fx_div(fx_mul(eff_grip_k, apex_factor), c_abs);
            fx16_t safe_norm = fx_clamp(fx_sqrt(ratio), FX_FROM_MILLI(380), pace);
            fx16_t v_apex = fx_mul(top_mps, safe_norm);
            fx16_t v_allow = v_apex;
            if (sample_dists[k] > 0) {
                fx16_t v_sq = fx_mul(v_apex, v_apex) + fx_mul(two_a_brake, FX_FROM_INT(sample_dists[k]));
                v_allow = fx_sqrt(v_sq);
            }
            if (v_allow < target_mps) {
                target_mps = v_allow;
            }
        }
    }

    /* Desired racing line: hug inside of turn, otherwise spread cleanly */
    fx16_t target_x = 0;
    if (fx_abs(s_near.curve) > FX_FROM_MILLI(200)) {
        target_x = (s_near.curve > 0) ? FX_FROM_MILLI(480) : -FX_FROM_MILLI(480);
    } else {
        /* Slight lane preference per rider index */
        int32_t lane = ((int32_t)rider_idx % 3) - 1;
        target_x = FX_FROM_MILLI(lane * 260);
    }

    /* Non-ramming overtake & smooth proximity avoidance (no boundary chatter) */
    bool boxed_in = false;
    fx16_t track_len = track->total_length_m;
    for (uint8_t i = 0; i < session->rider_count; ++i) {
        if (i == rider_idx) continue;
        const RmRiderState *other = &session->riders[i];
        if (other->status == RM_RIDER_RETIRED) continue;

        fx16_t dz = other->z - ai->z;
        if (dz < 0) dz += track_len;
        if (dz <= 0 || dz > FX_FROM_INT(26)) continue;

        fx16_t dx = ai->lateral_x - other->lateral_x;
        fx16_t abs_dx = fx_abs(dx);
        if (abs_dx < FX_FROM_MILLI(420)) {
            if (ai->speed_mps > other->speed_mps - FX_FROM_INT(2)) {
                /* Pick consistent passing side: stay on current side if clearly offset, else open side */
                fx16_t side;
                if (abs_dx > FX_FROM_MILLI(80)) {
                    side = (dx >= 0) ? FX_ONE : -FX_ONE;
                } else {
                    side = (other->lateral_x >= 0) ? -FX_ONE : FX_ONE;
                }
                /* Smoothly blend repulsion based on proximity so target_x never snaps at boundary */
                fx16_t prox = fx_div(FX_FROM_MILLI(420) - abs_dx, FX_FROM_MILLI(420));
                fx16_t desired_pass = fx_clamp(other->lateral_x + fx_mul(side, FX_FROM_MILLI(460)),
                                               -FX_FROM_MILLI(820), FX_FROM_MILLI(820));
                target_x = fx_lerp(target_x, desired_pass, prox);
            }
            if (dz < FX_FROM_INT(8) && abs_dx < FX_FROM_MILLI(220)) {
                boxed_in = true;
                if (other->speed_mps < target_mps) {
                    target_mps = fx_max(FX_FROM_INT(10), other->speed_mps - FX_FROM_INT(2));
                }
            }
        }
    }

    /* Throttle / coast / brake decision + corner grip tap-modulation */
    if (ai->speed_mps > target_mps + FX_FROM_INT(3)) {
        out_ctrl->throttle = false;
        out_ctrl->brake = true;
    } else if (ai->speed_mps > target_mps + FX_FROM_MILLI(500)) {
        out_ctrl->throttle = false;
        out_ctrl->brake = false;
    } else {
        out_ctrl->throttle = !boxed_in;
        out_ctrl->brake = false;
    }

    if (fx_abs(s_now.curve) > FX_FROM_MILLI(200) &&
        fx_abs(ai->lean) > FX_FROM_MILLI(380) &&
        ai->excess_timer > FX_FROM_MILLI(360)) {
        out_ctrl->throttle = false;
        out_ctrl->brake = false;
    }

    /* Critically damped PD steering toward target_x + counter-centrifugal anticipation */
    fx16_t err_x = target_x - ai->lateral_x;
    fx16_t damp = fx_mul(ai->lateral_vel, FX_FROM_MILLI(850)) + fx_mul(ai->lean, FX_FROM_MILLI(420));
    fx16_t curve_comp = fx_mul(s_now.curve, FX_FROM_MILLI(560));
    out_ctrl->steer = fx_clamp(fx_mul(err_x, FX_FROM_MILLI(1100)) - damp + curve_comp, -FX_ONE, FX_ONE);
}
