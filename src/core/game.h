#ifndef RM_CORE_GAME_H
#define RM_CORE_GAME_H

#include "types.h"
#include "hal.h"

typedef struct {
    RmGameMode mode;
    RmTransmissionMode transmission;
    RmBgMode bg_mode;
    RmDifficulty difficulty;
    uint8_t laps;
    uint8_t race_rider_count;
    uint32_t rng_seed;
    bool skip_pre_grid;
    bool skip_countdown;
    bool start_in_menu;
    uint8_t game_speed_pct;
} RmSessionConfig;

bool rm_session_init(RmSession *session,
                     const RmTrackDef *track_def,
                     const RmBikeSpec *bikes,
                     uint8_t bike_count,
                     const RmPilotSpec *pilots,
                     uint8_t pilot_count,
                     const RmSessionConfig *cfg);

bool rm_session_init_full(RmSession *session,
                          const RmTrackDef *track_defs,
                          uint8_t track_count,
                          const RmBikeSpec *bikes,
                          uint8_t bike_count,
                          const RmPilotSpec *pilots,
                          uint8_t pilot_count,
                          const RmSessionConfig *cfg);

void rm_session_reset_race(RmSession *session, bool skip_pre_grid, bool skip_countdown);

void rm_session_step(RmSession *session,
                     const RmInputState *input,
                     RmFramebuffer *fb,
                     RmAudioState *audio_out);

uint8_t rm_get_bike_tier(const RmBikeSpec *bike);
void rm_format_lap_time_ms(uint32_t total_ms, char *out_buf, uint16_t buf_size);
bool rm_session_export_save(const RmSession *session, RmSaveData *out_save);
bool rm_session_import_save(RmSession *session, const RmSaveData *save);
bool rm_session_export_records(const RmSession *session, RmRecordsSaveData *out_records);
bool rm_session_import_records(RmSession *session, const RmRecordsSaveData *records);

#endif /* RM_CORE_GAME_H */
