#ifndef RM_CORE_PHYSICS_H
#define RM_CORE_PHYSICS_H

#include "types.h"
#include "hal.h"
#include "track.h"

typedef struct {
    bool throttle;
    bool brake;
    fx16_t steer; /* -FX_ONE .. +FX_ONE */
    bool gear_up_pressed;
    bool gear_down_pressed;
} RmRiderControl;

typedef enum {
    RM_COLL_OUTCOME_NONE = 0,
    RM_COLL_OUTCOME_FALL_A = 1,
    RM_COLL_OUTCOME_FALL_B = 2,
    RM_COLL_OUTCOME_FALL_BOTH = 3
} RmCollisionOutcome;

static inline fx16_t rm_effective_dt(const RmSession *session) {
    uint8_t pct = (session != NULL && session->game_speed_pct >= 50u && session->game_speed_pct <= 120u)
                      ? session->game_speed_pct
                      : 100u;
    return (fx16_t)(((int32_t)RM_DT_FX * (int32_t)pct + 50) / 100);
}

static inline fx16_t rm_weather_top_speed_mul(RmWeather w) {
    if (w == RM_WEATHER_RAIN) return FX_FROM_MILLI(930);
    return FX_ONE;
}

static inline fx16_t rm_weather_accel_mul(RmWeather w) {
    if (w == RM_WEATHER_RAIN) return FX_FROM_MILLI(850);
    if (w == RM_WEATHER_CLOUDY) return FX_FROM_MILLI(955);
    return FX_ONE;
}

static inline fx16_t rm_weather_brake_mul(RmWeather w) {
    if (w == RM_WEATHER_RAIN) return FX_FROM_MILLI(840);
    if (w == RM_WEATHER_CLOUDY) return FX_FROM_MILLI(955);
    return FX_ONE;
}

static inline fx16_t rm_weather_steer_mul(RmWeather w) {
    if (w == RM_WEATHER_RAIN) return FX_FROM_MILLI(880);
    return FX_ONE;
}

static inline fx16_t rm_weather_grip_mul(RmWeather w) {
    if (w == RM_WEATHER_RAIN) return FX_FROM_MILLI(740);
    if (w == RM_WEATHER_CLOUDY) return FX_FROM_MILLI(940);
    return FX_ONE;
}

fx16_t rm_kmh_to_mps(fx16_t kmh);
fx16_t rm_mps_to_kmh(fx16_t mps);

fx16_t rm_physics_compute_effective_grip(const RmTrack *track,
                                         const RmTrackSample *sample,
                                         const RmBikeSpec *bike,
                                         fx16_t lateral_x);

void rm_rider_trigger_fall(RmRiderState *rider, const RmBikeSpec *bike, fx16_t severity);

RmCollisionOutcome rm_collision_eval_table(fx16_t impact_power,
                                           fx16_t skill_a,
                                           fx16_t skill_b,
                                           uint32_t roll_0_999);

RmCollisionOutcome rm_collision_eval_directed(fx16_t impact_power,
                                              fx16_t skill_a,
                                              fx16_t skill_b,
                                              int32_t aggressor_bias,
                                              uint32_t roll_0_999);

void rm_physics_step_rider(RmSession *session,
                           uint8_t rider_idx,
                           const RmRiderControl *ctrl,
                           RmAudioState *audio_out);

void rm_physics_resolve_collisions(RmSession *session, RmAudioState *audio_out);

#endif /* RM_CORE_PHYSICS_H */
