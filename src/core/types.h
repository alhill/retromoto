#ifndef RM_CORE_TYPES_H
#define RM_CORE_TYPES_H

#ifndef RM_HAS_SGDK_TYPES
#include <stddef.h>
#include <stdint.h>
#ifdef RM_SGDK_BUILD
#ifndef RM_SGDK_BOOL_DEFINED
#define RM_SGDK_BOOL_DEFINED 1
typedef unsigned char bool;
#define true 1
#define false 0
#endif
#else
#include <stdbool.h>
#endif
#endif
#include "fixed.h"

#define RM_SCREEN_W 320
#define RM_SCREEN_H 224
#define RM_PALETTE_SIZE 64

#define RM_MAX_BIKES 8
#define RM_MAX_PILOTS 24
#define RM_MAX_RIDERS 24
#define RM_MAX_SECTIONS 32
#define RM_MAX_ROAD_SEGS 512
#define RM_MAX_TRACKS 24
#define RM_MINIMAP_W 48
#define RM_MINIMAP_H 44

#define RM_SEG_LENGTH_M FX_FROM_INT(4)
#define RM_DT_FX 1092 /* 65536 / 60 (~1/60s) */

/* Authentic Sega Mega Drive 9-bit CRAM word: 0x0BGR (3 bits per channel) */
#define RM_MD_COLOR(r3, g3, b3) \
    ((uint16_t)(((((uint16_t)(b3)) & 7u) << 9) | ((((uint16_t)(g3)) & 7u) << 5) | ((((uint16_t)(r3)) & 7u) << 1)))

static inline uint32_t rm_md_color_to_argb8888(uint16_t cram) {
    uint32_t r3 = (uint32_t)((cram >> 1) & 7u);
    uint32_t g3 = (uint32_t)((cram >> 5) & 7u);
    uint32_t b3 = (uint32_t)((cram >> 9) & 7u);
    uint32_t r8 = (r3 * 255u) / 7u;
    uint32_t g8 = (g3 * 255u) / 7u;
    uint32_t b8 = (b3 * 255u) / 7u;
    return 0xFF000000u | (r8 << 16) | (g8 << 8) | b8;
}

/* Freestanding memory/string helpers (zero libc dependency in core/) */
static inline void rm_memset(void *dst, uint8_t val, size_t len) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < len; ++i) {
        p[i] = val;
    }
}

static inline void rm_memcpy(void *dst, const void *src, size_t len) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < len; ++i) {
        d[i] = s[i];
    }
}

static inline void rm_strncpy(char *dst, const char *src, size_t max_len) {
    if (max_len == 0) return;
    size_t i = 0;
    for (; i + 1 < max_len && src[i] != '\0'; ++i) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

static inline size_t rm_strlen(const char *s) {
    size_t n = 0;
    if (!s) return 0;
    while (s[n] != '\0') n++;
    return n;
}

static inline bool rm_streq(const char *a, const char *b) {
    if (!a || !b) return false;
    size_t i = 0;
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) return false;
        i++;
    }
    return a[i] == b[i];
}

typedef enum {
    RM_MODE_SINGLE_RACE = 0,
    RM_MODE_CHAMPIONSHIP = 1,
    RM_MODE_STORY = 2,
    RM_MODE_RETRO_RIVAL = 3
} RmGameMode;

typedef enum {
    RM_SCREEN_MAIN_MENU = 0,
    RM_SCREEN_OPTIONS = 1,
    RM_SCREEN_SELECT_PILOT = 2,
    RM_SCREEN_SELECT_TRACK = 3,
    RM_SCREEN_RACE = 4,
    RM_SCREEN_RESULTS = 5,
    RM_SCREEN_MODE_CONFIRM = 6,
    RM_SCREEN_CAREER_SETUP = 7,
    RM_SCREEN_CIRCUIT_INFO = 8,
    RM_SCREEN_QUAL_RESULTS = 9,
    RM_SCREEN_RIVAL_SELECT = 10,
    RM_SCREEN_STANDINGS = 11,
    RM_SCREEN_CAREER_EVENT = 12,
    RM_SCREEN_CHAMP_END = 13,
    RM_SCREEN_CONTROLS = 14,
    RM_SCREEN_SOUND = 15,
    RM_SCREEN_CAREER_STATUS = 16
} RmScreenState;

typedef enum {
    RM_DIFF_EASY = 0,
    RM_DIFF_NORMAL = 1,
    RM_DIFF_PRO = 2,
    RM_DIFF_LEGEND = 3
} RmDifficulty;

typedef enum {
    RM_TRANS_AUTO = 0,
    RM_TRANS_MANUAL = 1
} RmTransmissionMode;

typedef enum {
    RM_BG_PC_ANIMATED = 0,
    RM_BG_MEGADRIVE_CLASSIC = 1
} RmBgMode;

typedef enum {
    RM_SURFACE_DRY = 0,
    RM_SURFACE_WET = 1
} RmSurfaceCondition;

typedef enum {
    RM_WEATHER_SUNNY = 0,
    RM_WEATHER_CLOUDY = 1,
    RM_WEATHER_RAIN = 2
} RmWeather;

typedef enum {
    RM_RACE_PRE_GRID = 0,
    RM_RACE_COUNTDOWN = 1,
    RM_RACE_ACTIVE = 2,
    RM_RACE_PAUSED = 3,
    RM_RACE_FINISHED = 4
} RmRacePhase;

typedef enum {
    RM_RIDER_RACING = 0,
    RM_RIDER_CRASH_SLIDE = 1,
    RM_RIDER_RECOVERING = 2,
    RM_RIDER_RETIRED = 3
} RmRiderStatus;

typedef enum {
    RM_PROP_NONE = 0,
    RM_PROP_START_GANTRY = 1 << 0,
    RM_PROP_CHEVRON_RIGHT = 1 << 1,
    RM_PROP_CHEVRON_LEFT = 1 << 2,
    RM_PROP_DISTANCE_POST = 1 << 3
} RmRoadPropFlags;

typedef struct {
    char id[24];
    char name[24];
    fx16_t top_speed_kmh;
    fx16_t accel;
    fx16_t braking;
    fx16_t grip;
    fx16_t endurance_max;
    fx16_t gear_top_ratio[6];
} RmBikeSpec;

typedef struct {
    char id[24];
    char name[24];
    char tag[4];
    char team_name[24];
    char country_code[4];
    fx16_t skill;
    fx16_t aggression;
    uint8_t bike_index;
    uint8_t livery_id;
    uint8_t number;
    uint8_t champ_pos;
    uint16_t color_primary;
    uint16_t color_sec1;
    uint16_t color_sec2;
    uint16_t color_sec3;
    uint8_t livery_pattern;
    bool is_player;
} RmPilotSpec;

typedef struct {
    fx16_t length_m;
    fx16_t curve;
    fx16_t slope;
    fx16_t grip_mod;
    fx16_t banking;
} RmTrackSection;

typedef struct {
    char id[24];
    char name[32];
    char gp_name[28];
    char country_code[4];
    char lap_record[12];
    uint16_t real_length_m;
    RmSurfaceCondition condition;
    fx16_t base_grip;
    uint8_t laps_default;
    int16_t map_start_heading_deg;
    uint16_t section_count;
    const RmTrackSection *sections;
} RmTrackDef;

typedef struct {
    fx16_t curve;
    fx16_t slope;
    fx16_t y_world;
    fx16_t grip_mod;
    fx16_t banking;
    uint8_t prop_flags;
} RmRoadSeg;

typedef struct {
    int8_t x;
    int8_t y;
} RmMinimapPt;

typedef struct {
    char id[24];
    char name[32];
    char gp_name[28];
    char country_code[4];
    char lap_record[12];
    uint16_t real_length_m;
    RmSurfaceCondition condition;
    RmWeather weather;
    fx16_t base_grip;
    uint8_t laps_default;
    uint16_t section_count;
    RmTrackSection sections[RM_MAX_SECTIONS];
    uint16_t seg_count;
    fx16_t seg_length_m;
    fx16_t total_length_m;
    RmRoadSeg segs[RM_MAX_ROAD_SEGS];
    RmMinimapPt minimap_pts[RM_MAX_ROAD_SEGS];
} RmTrack;

typedef struct {
    uint8_t pilot_idx;
    uint8_t bike_idx;
    bool is_player;
    RmRiderStatus status;

    fx16_t z;
    fx16_t total_dist;
    int16_t lap;

    fx16_t lateral_x;
    fx16_t lateral_vel;
    fx16_t speed_mps;
    fx16_t rpm;
    uint8_t gear;
    fx16_t lean;

    fx16_t endurance;
    fx16_t excess_load;
    fx16_t excess_timer;

    bool warn_limit_exclamation;
    bool warn_smoke;
    bool warn_sparks;
    bool off_track_checked;

    uint16_t state_timer_frames;
    uint16_t blink_frames;
    uint16_t hit_flash_frames;
    uint8_t race_pos;
    uint32_t finish_frames;
} RmRiderState;

typedef struct {
    uint8_t rival_pilot_id;
    uint8_t wins;
    uint8_t losses;
    bool challenge_active;
    bool player_is_defender;
    uint8_t pilot_wins[RM_MAX_PILOTS];
    uint8_t pilot_losses[RM_MAX_PILOTS];
    bool confirm_pending;
    uint8_t confirm_pilot_id;
    uint8_t confirm_cursor;
} RmRivalryState;

typedef struct {
    bool active;
    char player_name[13];
    uint8_t player_number;
    uint8_t player_pilot_idx;
    uint8_t zero_pts_streak;
    uint8_t championships_won;
    bool super_rival_active;
    uint8_t super_rival_pilot_idx;
    char event_lines[3][36];
    uint8_t event_kind;
    bool offer_pending;
    uint8_t offer_pilot_id;
    uint8_t offer_cursor;
} RmCareerState;

typedef struct {
    bool active;
    uint8_t round_index;
    uint8_t total_rounds;
    uint8_t round_weather;
    uint16_t points[RM_MAX_PILOTS];
    uint8_t last_race_pts[RM_MAX_PILOTS];
    uint8_t wins[RM_MAX_PILOTS];
    uint8_t grid_pilot_order[RM_MAX_RIDERS];
    uint32_t qual_times_frames[RM_MAX_RIDERS];
    uint32_t qual_times_ms[RM_MAX_RIDERS];
    uint8_t grid_count;
    uint32_t qual_ai_frames[RM_MAX_PILOTS];
    uint32_t qual_ai_ms[RM_MAX_PILOTS];
} RmChampionshipState;

#define RM_SAVE_MAGIC 0x524D5356u
#define RM_SAVE_VERSION 6u

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint8_t mode;
    uint8_t game_speed_pct;
    uint8_t difficulty;
    uint8_t transmission;
    uint8_t total_laps;
    uint8_t selected_pilot_idx;
    uint8_t pilot_count;
    uint8_t bike_count;
    RmPilotSpec pilots[RM_MAX_PILOTS];
    RmBikeSpec bikes[RM_MAX_BIKES];
    RmChampionshipState champ;
    RmCareerState career;
    RmRivalryState rivalry;
} RmSaveData;

#define RM_RECORDS_MAGIC 0x524D5243u
#define RM_RECORDS_VERSION 1u

typedef struct {
    char id[24];
    uint32_t best_lap_ms;
} RmTrackRecordEntry;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t count;
    RmTrackRecordEntry entries[RM_MAX_TRACKS];
} RmRecordsSaveData;

#define RM_CTRL_ACT_COUNT 8

typedef struct {
    uint8_t tab;            /* 0 = KEYBOARD, 1 = GAMEPAD */
    uint8_t cursor;         /* 0..7 = actions, 8 = RESET, 9 = BACK */
    bool waiting_bind;
    bool gamepad_connected;
    bool reset_req;
    char key_labels[RM_CTRL_ACT_COUNT][12];
    char pad_labels[RM_CTRL_ACT_COUNT][12];
} RmControlsUiState;

typedef struct {
    uint8_t master_vol; /* 0..100, step 5 */
    uint8_t fx_vol;     /* 0..100, step 5 */
    uint8_t music_vol;  /* 0..100, step 5 */
    uint8_t cursor;     /* 0=MASTER, 1=FX, 2=MUSIC, 3=BACK */
    bool dirty;
} RmSoundSettings;

typedef struct {
    RmGameMode mode;
    RmScreenState screen;
    RmRacePhase phase;
    RmTransmissionMode transmission;
    RmBgMode bg_mode;
    RmDifficulty difficulty;
    uint8_t game_speed_pct;
    RmWeather weather;
    RmWeather quick_weather;
    uint16_t rain_tick;

    uint8_t menu_cursor;
    uint8_t selected_pilot_idx;
    uint8_t selected_track_idx;
    uint8_t track_count;
    RmTrackDef track_defs[RM_MAX_TRACKS];
#ifndef RM_STATIC_TRACK_ROM
    RmTrackSection track_sections_pool[RM_MAX_TRACKS][RM_MAX_SECTIONS];
#endif

    RmTrack track;
    uint8_t base_bike_count;
    uint8_t bike_count;
    RmBikeSpec bikes[RM_MAX_BIKES];
    uint8_t base_pilot_count;
    uint8_t base_pilot_numbers[RM_MAX_PILOTS];
    uint8_t pilot_count;
    RmPilotSpec pilots[RM_MAX_PILOTS];

    uint8_t rider_count;
    uint8_t race_rider_count;
    uint8_t player_rider_idx;
    RmRiderState riders[RM_MAX_RIDERS];
    uint8_t total_laps;

    uint32_t frame_count;
    uint32_t race_frames;
    uint16_t countdown_frames;
    uint16_t start_light_go_frames;
    uint16_t finish_guard_frames;
    uint16_t bg_toast_frames;
    uint16_t trans_toast_frames;
    uint16_t lap_rec_toast_frames;
    uint32_t lap_rec_toast_ms;
    uint32_t lap_start_frames;
    uint32_t best_lap_ms;
    uint32_t last_lap_ms;
    int32_t  last_lap_delta_ms;
    uint16_t lap_flash_frames;
    bool     last_lap_has_delta;
    bool is_qualifying;
    bool is_practice;
    bool practice_pick_open;
    uint8_t practice_laps;
    bool records_dirty;
    uint32_t track_records_ms[RM_MAX_TRACKS];

    fx16_t bg_scroll_x;
    fx16_t rubber_band_strength;
    RmRng rng;

    uint8_t confirm_mode;
    uint8_t setup_cursor;
    char setup_name[13];
    uint8_t setup_number;
    uint8_t setup_hold_frames;
    uint8_t rival_candidates[RM_MAX_PILOTS];
    uint8_t rival_candidate_count;
    bool champ_end_is_victory;
    bool rivalry_is_pride;
    fx16_t rivalry_pace_boost;

    bool has_champ_save;
    bool has_career_save;
    uint8_t save_req;
    uint8_t load_req;

    RmChampionshipState champ;
    RmRivalryState rivalry;
    RmCareerState career;
    RmControlsUiState controls_ui;
    RmSoundSettings sound;
} RmSession;

#endif /* RM_CORE_TYPES_H */
