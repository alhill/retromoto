#ifdef RM_SGDK_BUILD
#include <genesis.h>
#define RM_HAS_SGDK_TYPES 1
#endif

#include "vdp_render_md.h"

#ifdef RM_SGDK_BUILD

#include "../../../generated/md_assets.h"
#include "../../../generated/version.h"
#include "../../core/game.h"
#include "../../core/track.h"
#include "../../core/sprites.h"

#define VDP_TILE_ROAD_BASE   TILE_USER_INDEX
#define VDP_TILE_BG_BASE     (VDP_TILE_ROAD_BASE + MD_ROAD_TILE_COUNT)
#define VDP_TILE_PLAYER_BASE (VDP_TILE_BG_BASE + MD_BG_TILE_COUNT)
#define VDP_TILE_RIVAL_BASE  (VDP_TILE_PLAYER_BASE + MD_PLAYER_TILES_PER_FRAME)

/* Static RAM buffers (~1 KB total) */
static s16 s_hscroll_a[112];
static s16 s_hscroll_b[112];
static s16 s_hscroll_zero[224];
static u8 s_prev_row_parity[14];
static u16 s_pal_buf[64];

static s16 s_cached_player_spr = -1;
static u8 s_last_screen = 255u;
static u8 s_last_cursor = 255u;
static u8 s_last_sel_pilot = 255u;
static u8 s_last_sel_track = 255u;
static u8 s_last_weather = 255u;
static u8 s_last_hud_phase = 255u;
static u8 s_last_prac_state = 255u;

static void md_copy_padded(char *dst, const char *src, u8 max_len) {
    for (u8 i = 0u; i < max_len && src[i] != '\0'; ++i) {
        dst[i] = src[i];
    }
}

/* Precomputed distance (meters) for road scanlines dy = 0 (horizon) .. 111 (bottom) */
static const u16 s_dy_dist_m[112] = {
    128u, 112u, 96u, 84u, 74u, 66u, 60u, 54u, 50u, 46u, 42u, 39u, 37u, 34u, 32u, 30u,
    28u, 27u, 25u, 24u, 23u, 22u, 21u, 20u, 19u, 18u, 17u, 16u, 16u, 15u, 15u, 14u,
    14u, 13u, 13u, 12u, 12u, 11u, 11u, 11u, 10u, 10u, 10u, 10u, 9u,  9u,  9u,  9u,
    8u,  8u,  8u,  8u,  8u,  7u,  7u,  7u,  7u,  7u,  7u,  7u,  6u,  6u,  6u,  6u,
    6u,  6u,  6u,  6u,  5u,  5u,  5u,  5u,  5u,  5u,  5u,  5u,  5u,  5u,  5u,  4u,
    4u,  4u,  4u,  4u,  4u,  4u,  4u,  4u,  4u,  4u,  4u,  4u,  4u,  3u,  3u,  3u,
    3u,  3u,  3u,  3u,  3u,  3u,  3u,  3u,  3u,  3u,  3u,  3u,  2u,  2u,  2u,  2u
};

static void md_uint_to_str(u32 val, char *buf, u8 min_digits) {
    char tmp[12];
    u8 len = 0u;
    if (val == 0u) {
        tmp[len++] = '0';
    } else {
        while (val > 0u && len < 11u) {
            tmp[len++] = (char)('0' + (val % 10u));
            val /= 10u;
        }
    }
    while (len < min_digits && len < 11u) {
        tmp[len++] = '0';
    }
    for (u8 i = 0u; i < len; ++i) {
        buf[i] = tmp[len - 1u - i];
    }
    buf[len] = '\0';
}

static void md_format_time_ms_val(char *buf, u32 total_ms) {
    u32 ms = total_ms % 1000u;
    u32 secs = (total_ms / 1000u) % 60u;
    u32 mins = (total_ms / 60000u) % 100u;
    buf[0] = (char)('0' + (mins / 10u));
    buf[1] = (char)('0' + (mins % 10u));
    buf[2] = ':';
    buf[3] = (char)('0' + (secs / 10u));
    buf[4] = (char)('0' + (secs % 10u));
    buf[5] = '.';
    buf[6] = (char)('0' + (ms / 100u));
    buf[7] = (char)('0' + ((ms / 10u) % 10u));
    buf[8] = (char)('0' + (ms % 10u));
    buf[9] = '\0';
}

static void md_format_delta_ms(char *buf, s32 delta_ms) {
    char sign = '+';
    u32 abs_ms;
    if (delta_ms < 0) {
        sign = '-';
        abs_ms = (u32)(-delta_ms);
    } else {
        abs_ms = (u32)delta_ms;
    }
    if (abs_ms > 99999u) abs_ms = 99999u;
    u32 secs = abs_ms / 1000u;
    u32 ms = abs_ms % 1000u;
    buf[0] = sign;
    if (secs < 10u) {
        buf[1] = (char)('0' + secs);
        buf[2] = '.';
        buf[3] = (char)('0' + (ms / 100u));
        buf[4] = (char)('0' + ((ms / 10u) % 10u));
        buf[5] = (char)('0' + (ms % 10u));
        buf[6] = '\0';
    } else {
        u32 cs = ms / 10u;
        buf[1] = (char)('0' + ((secs / 10u) % 10u));
        buf[2] = (char)('0' + (secs % 10u));
        buf[3] = '.';
        buf[4] = (char)('0' + (cs / 10u));
        buf[5] = (char)('0' + (cs % 10u));
        buf[6] = '\0';
    }
}

static void md_build_palettes(const RmSession *session) {
    RmWeather w = session->weather;

    /* PAL0: Sky, clouds, mountains (0..7) + Road/grass/kerbs (8..15) */
    if (w == RM_WEATHER_RAIN) {
        s_pal_buf[0]  = RM_MD_COLOR(1, 1, 2);
        s_pal_buf[1]  = RM_MD_COLOR(2, 2, 2);
        s_pal_buf[2]  = RM_MD_COLOR(3, 3, 3);
        s_pal_buf[3]  = RM_MD_COLOR(5, 5, 5);
        s_pal_buf[4]  = RM_MD_COLOR(4, 4, 5);
        s_pal_buf[5]  = RM_MD_COLOR(2, 2, 3);
        s_pal_buf[6]  = RM_MD_COLOR(1, 2, 2);
        s_pal_buf[7]  = RM_MD_COLOR(1, 1, 2);
        s_pal_buf[8]  = RM_MD_COLOR(1, 3, 1);
        s_pal_buf[9]  = RM_MD_COLOR(0, 2, 1);
        s_pal_buf[10] = RM_MD_COLOR(2, 2, 3);
        s_pal_buf[11] = RM_MD_COLOR(1, 1, 2);
    } else if (w == RM_WEATHER_CLOUDY) {
        s_pal_buf[0]  = RM_MD_COLOR(4, 4, 5);
        s_pal_buf[1]  = RM_MD_COLOR(5, 5, 5);
        s_pal_buf[2]  = RM_MD_COLOR(6, 6, 6);
        s_pal_buf[3]  = RM_MD_COLOR(7, 7, 7);
        s_pal_buf[4]  = RM_MD_COLOR(6, 6, 6);
        s_pal_buf[5]  = RM_MD_COLOR(3, 4, 5);
        s_pal_buf[6]  = RM_MD_COLOR(2, 3, 4);
        s_pal_buf[7]  = RM_MD_COLOR(1, 1, 2);
        s_pal_buf[8]  = RM_MD_COLOR(1, 4, 1);
        s_pal_buf[9]  = RM_MD_COLOR(1, 3, 1);
        s_pal_buf[10] = RM_MD_COLOR(3, 3, 3);
        s_pal_buf[11] = RM_MD_COLOR(2, 2, 3);
    } else {
        s_pal_buf[0]  = RM_MD_COLOR(0, 1, 5);
        s_pal_buf[1]  = RM_MD_COLOR(0, 2, 6);
        s_pal_buf[2]  = RM_MD_COLOR(2, 5, 7);
        s_pal_buf[3]  = RM_MD_COLOR(7, 7, 7);
        s_pal_buf[4]  = RM_MD_COLOR(5, 6, 7);
        s_pal_buf[5]  = RM_MD_COLOR(3, 4, 5);
        s_pal_buf[6]  = RM_MD_COLOR(2, 3, 4);
        s_pal_buf[7]  = RM_MD_COLOR(1, 1, 2);
        s_pal_buf[8]  = RM_MD_COLOR(1, 4, 1);
        s_pal_buf[9]  = RM_MD_COLOR(1, 3, 1);
        s_pal_buf[10] = RM_MD_COLOR(3, 3, 3);
        s_pal_buf[11] = RM_MD_COLOR(2, 2, 3);
    }
    s_pal_buf[12] = RM_MD_COLOR(6, 1, 1);
    s_pal_buf[13] = RM_MD_COLOR(7, 7, 6);
    s_pal_buf[14] = RM_MD_COLOR(6, 6, 6);
    s_pal_buf[15] = RM_MD_COLOR(7, 6, 0);

    /* PAL1: Player bike + rider (indices 1..3 fixed black/greys, 4..7 team colors) */
    const RmPilotSpec *ply_pilot = &session->pilots[session->selected_pilot_idx];
    s_pal_buf[16] = 0x0000u;
    s_pal_buf[17] = RM_MD_COLOR(0, 0, 0);
    s_pal_buf[18] = RM_MD_COLOR(2, 2, 2);
    s_pal_buf[19] = RM_MD_COLOR(5, 5, 5);
    s_pal_buf[20] = ply_pilot->color_primary;
    s_pal_buf[21] = ply_pilot->color_sec1;
    s_pal_buf[22] = ply_pilot->color_sec2;
    s_pal_buf[23] = ply_pilot->color_sec3;
    for (u8 i = 24u; i < 32u; ++i) s_pal_buf[i] = RM_MD_COLOR(7, 7, 7);

    /* PAL2: Rival bike + rider (indices 1..3 fixed black/greys, 4..7 livery colors) */
    s_pal_buf[32] = 0x0000u;
    s_pal_buf[33] = RM_MD_COLOR(0, 0, 0);
    s_pal_buf[34] = RM_MD_COLOR(2, 2, 2);
    s_pal_buf[35] = RM_MD_COLOR(5, 5, 5);
    s_pal_buf[36] = RM_MD_COLOR(0, 3, 7);
    s_pal_buf[37] = RM_MD_COLOR(0, 1, 4);
    s_pal_buf[38] = RM_MD_COLOR(7, 6, 0);
    s_pal_buf[39] = RM_MD_COLOR(7, 6, 0);
    for (u8 i = 40u; i < 48u; ++i) s_pal_buf[i] = RM_MD_COLOR(7, 7, 7);

    /* PAL3: HUD & Menu text */
    s_pal_buf[48] = RM_MD_COLOR(0, 0, 1);
    s_pal_buf[49] = RM_MD_COLOR(4, 4, 5);
    s_pal_buf[50] = RM_MD_COLOR(7, 7, 7);
    s_pal_buf[51] = RM_MD_COLOR(7, 6, 1);
    s_pal_buf[52] = RM_MD_COLOR(1, 7, 7);
    s_pal_buf[53] = RM_MD_COLOR(1, 7, 2);
    s_pal_buf[54] = RM_MD_COLOR(7, 7, 1);
    s_pal_buf[55] = RM_MD_COLOR(7, 1, 1);
    for (u8 i = 56u; i < 64u; ++i) s_pal_buf[i] = RM_MD_COLOR(7, 7, 7);

    PAL_setColors(0u, s_pal_buf, 64u, CPU);
}

static void md_load_bg_plane(void) {
    for (u16 r = 0u; r < 14u; ++r) {
        for (u16 c = 0u; c < 64u; ++c) {
            u16 mc = c & 31u;
            u16 t = 0u;
            if (r >= 3u && r < (3u + MD_CLOUDS_ROWS)) {
                t = g_md_clouds_map[(r - 3u) * MD_BG_MAP_COLS + mc];
            } else if (r >= 8u && r < (8u + MD_HORIZON_ROWS)) {
                t = g_md_horizon_map[(r - 8u) * MD_BG_MAP_COLS + mc];
            }
            VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL0, FALSE, FALSE, FALSE, VDP_TILE_BG_BASE + t), c, r);
        }
    }
}

void md_vdp_init(void) {
    VDP_setScreenWidth320();
    VDP_setPlaneSize(64u, 32u, TRUE);
    VDP_setScrollingMode(HSCROLL_PLANE, VSCROLL_PLANE);
    VDP_setWindowVPos(FALSE, 0u);

    VDP_loadTileData(g_md_road_tiles, VDP_TILE_ROAD_BASE, MD_ROAD_TILE_COUNT, CPU);
    VDP_loadTileData(g_md_bg_tiles, VDP_TILE_BG_BASE, MD_BG_TILE_COUNT, CPU);
    VDP_loadTileData(g_md_rival_tiles, VDP_TILE_RIVAL_BASE, MD_RIVAL_TOTAL_TILES, CPU);

    rm_memset(s_hscroll_zero, 0, sizeof(s_hscroll_zero));
    VDP_setTextPlane(BG_A);
    VDP_setTextPalette(PAL3);
    VDP_clearPlane(BG_A, TRUE);
    VDP_clearPlane(BG_B, TRUE);
    VDP_clearPlane(WINDOW, TRUE);

    s_cached_player_spr = -1;
}

static void md_draw_race_hud(const RmSession *session) {
    const RmRiderState *ply = &session->riders[session->player_rider_idx];
    char line[42];
    char num[12];
    u8 slot = (u8)(session->frame_count & 3u);
    bool phase_changed = (s_last_hud_phase != (u8)session->phase);
    s_last_hud_phase = (u8)session->phase;

    if (slot == 0u) {
        /* Row 0: POS/MODE  LAP x/x  TOT MM:SS.mmm */
        rm_memset(line, ' ', 40u);
        line[40] = '\0';
        if (session->is_qualifying) {
            rm_memcpy(&line[1], "QUALIFY ", 8u);
        } else if (session->is_practice) {
            rm_memcpy(&line[1], "PRACTICE", 8u);
        } else {
            rm_memcpy(&line[1], "POS ", 4u);
            md_uint_to_str(ply->race_pos, num, 2u);
            line[5] = num[0];
            line[6] = num[1];
            line[7] = '/';
            md_uint_to_str(session->race_rider_count, num, 2u);
            line[8] = num[0];
            line[9] = num[1];
        }

        if (!session->is_qualifying) {
            rm_memcpy(&line[12], "LAP ", 4u);
            u8 cur_lap = (u8)((ply->lap < 0) ? 1 : (ply->lap + 1));
            if (cur_lap > session->total_laps) cur_lap = session->total_laps;
            u8 pos_c = 16u;
            if (cur_lap >= 10u) {
                line[pos_c++] = (char)('0' + (cur_lap / 10u) % 10u);
            }
            line[pos_c++] = (char)('0' + (cur_lap % 10u));
            line[pos_c++] = '/';
            if (session->total_laps >= 10u) {
                line[pos_c++] = (char)('0' + (session->total_laps / 10u) % 10u);
            }
            line[pos_c++] = (char)('0' + (session->total_laps % 10u));
        }

        u32 tot_ms = (session->race_frames * 1000u + 30u) / 60u;
        rm_memcpy(&line[25], "TOT ", 4u);
        md_format_time_ms_val(&line[29], tot_ms);
        line[38] = ' ';
        VDP_drawTextBG(WINDOW, line, 0u, 0u);
    } else if (slot == 1u) {
        /* Row 1: SPD xxxKMH Gx [######] LAP/DELTA+TIME */
        rm_memset(line, ' ', 40u);
        line[40] = '\0';
        s32 kmh = (ply->speed_mps > 0) ? (((ply->speed_mps >> 8) * 921) >> 16) : 0;
        rm_memcpy(&line[1], "SPD ", 4u);
        md_uint_to_str((u32)kmh, num, 3u);
        line[5] = num[0];
        line[6] = num[1];
        line[7] = num[2];
        rm_memcpy(&line[8], "KMH", 3u);

        line[12] = 'G';
        line[13] = (char)('0' + ply->gear);

        s32 rpm_bars = (ply->rpm * 6) >> 16;
        if (rpm_bars < 0) rpm_bars = 0;
        if (rpm_bars > 6) rpm_bars = 6;
        line[15] = '[';
        for (s32 b = 0; b < 6; ++b) {
            line[16 + b] = (b < rpm_bars) ? '#' : '.';
        }
        line[22] = ']';

        if (!session->is_qualifying && session->lap_flash_frames > 0u) {
            if (session->last_lap_has_delta) {
                char dbuf[8];
                md_format_delta_ms(dbuf, session->last_lap_delta_ms);
                rm_memcpy(&line[24], dbuf, 6u);
            }
            if (((session->lap_flash_frames / 10u) % 2u) == 0u) {
                md_format_time_ms_val(&line[31], session->last_lap_ms);
                line[40] = '\0';
            }
        } else {
            u32 lap_f = (session->race_frames >= session->lap_start_frames)
                            ? (session->race_frames - session->lap_start_frames)
                            : 0u;
            u32 lap_ms = (lap_f * 1000u + 30u) / 60u;
            rm_memcpy(&line[25], "LAP ", 4u);
            md_format_time_ms_val(&line[29], lap_ms);
            line[38] = ' ';
        }
        VDP_drawTextBG(WINDOW, line, 0u, 1u);
    }

    if (slot == 2u || phase_changed) {
        /* Row 2: Phase banner */
        rm_memset(line, ' ', 40u);
        line[40] = '\0';
        if (session->phase == RM_RACE_PRE_GRID) {
            rm_memcpy(&line[10], "PRESS START TO RACE", 19u);
        } else if (session->phase == RM_RACE_COUNTDOWN) {
            if (session->countdown_frames > 180u) rm_memcpy(&line[13], "[o][o][o] [o]", 13u);
            else if (session->countdown_frames > 120u) rm_memcpy(&line[13], "[R][o][o] [o]", 13u);
            else if (session->countdown_frames > 60u) rm_memcpy(&line[13], "[R][R][o] [o]", 13u);
            else rm_memcpy(&line[13], "[R][R][R] [o]", 13u);
        } else if (session->phase == RM_RACE_ACTIVE && session->start_light_go_frames > 0u) {
            rm_memcpy(&line[11], "[o][o][o] [G] GO!", 17u);
        } else if (session->phase == RM_RACE_PAUSED) {
            rm_memcpy(&line[10], "PAUSED  (A: MENU)", 17u);
        } else if (session->phase == RM_RACE_FINISHED) {
            if (session->is_practice) {
                rm_memcpy(&line[4], "PRACTICE COMPLETE - PRESS START", 31u);
            }
        } else if (ply->warn_limit_exclamation) {
            rm_memcpy(&line[13], "! GRIP LIMIT !", 14u);
        } else if (session->lap_rec_toast_frames > 0u) {
            char rbuf[12];
            rm_format_lap_time_ms(session->lap_rec_toast_ms, rbuf, (u16)sizeof(rbuf));
            rm_memcpy(&line[9], "NEW RECORD! ", 12u);
            u8 rlen = (u8)rm_strlen(rbuf);
            if (rlen > 10u) rlen = 10u;
            rm_memcpy(&line[21], rbuf, rlen);
        }
        VDP_drawTextBG(WINDOW, line, 0u, 2u);
    }
}

static RmPlayerSpriteId md_pick_player_sprite(const RmRiderState *ply, u32 frame_count) {
    if (ply->status == RM_RIDER_CRASH_SLIDE) {
        return (RmPlayerSpriteId)(RM_SPR_PLAYER_CRASH_0 + (frame_count >> 2) % 3u);
    }
    if (ply->hit_flash_frames > 0u) {
        return RM_SPR_PLAYER_BUMP;
    }
    s32 abs_lean = (ply->lean < 0) ? -ply->lean : ply->lean;
    u8 alt = (u8)((frame_count >> 2) & 1u);
    if (abs_lean < FX_FROM_MILLI(180)) {
        return alt ? RM_SPR_PLAYER_STRAIGHT_1 : RM_SPR_PLAYER_STRAIGHT_0;
    } else if (abs_lean < FX_FROM_MILLI(450)) {
        return alt ? RM_SPR_PLAYER_LEAN_1_B : RM_SPR_PLAYER_LEAN_1;
    } else if (abs_lean < FX_FROM_MILLI(750)) {
        return alt ? RM_SPR_PLAYER_LEAN_2_B : RM_SPR_PLAYER_LEAN_2;
    } else {
        return alt ? RM_SPR_PLAYER_LEAN_3_B : RM_SPR_PLAYER_LEAN_3;
    }
}

static void md_vdp_render_race(const RmSession *session) {
    const RmRiderState *ply = &session->riders[session->player_rider_idx];
    const RmTrack *track = &session->track;

    if (s_last_screen != RM_SCREEN_RACE) {
        VDP_setWindowVPos(FALSE, 3u);
        VDP_setTextPlane(WINDOW);
        VDP_setTextPalette(PAL3);
        VDP_clearPlane(BG_A, TRUE);
        VDP_clearPlane(BG_B, TRUE);
        VDP_clearPlane(WINDOW, TRUE);
        VDP_setScrollingMode(HSCROLL_LINE, VSCROLL_PLANE);
        VDP_setVerticalScroll(BG_A, 0);
        VDP_setVerticalScroll(BG_B, 0);
        VDP_setHorizontalScrollLine(BG_A, 0u, s_hscroll_zero, 224u, CPU);
        VDP_setHorizontalScrollLine(BG_B, 0u, s_hscroll_zero, 224u, CPU);
        md_load_bg_plane();
        for (u8 r = 0u; r < 14u; ++r) {
            s_prev_row_parity[r] = 255u;
        }
        s_last_screen = RM_SCREEN_RACE;
        s_last_hud_phase = 255u;
    }
    if (s_last_weather != (u8)session->weather || s_last_sel_pilot != session->selected_pilot_idx) {
        md_build_palettes(session);
        s_last_weather = (u8)session->weather;
        s_last_sel_pilot = session->selected_pilot_idx;
    }

    /* 1. Parallax HScroll on Plane B (lines 0..111) */
    s16 bg_px = (s16)(session->bg_scroll_x >> 16);
    s16 bg_far = (s16)(-(bg_px >> 2));
    s16 bg_near = (s16)(-(bg_px >> 1));
    for (u16 y = 0u; y < 56u; ++y) {
        s_hscroll_b[y] = bg_far;
    }
    for (u16 y = 56u; y < 112u; ++y) {
        s_hscroll_b[y] = bg_near;
    }
    VDP_setHorizontalScrollLine(BG_B, 0u, s_hscroll_b, 112u, DMA_QUEUE);

    /* 2. Bottom-up pseudo-3D road projection (dy = 111 down to 0, zero divisions/muls) */
    u16 seg_count = track->seg_count;
    u32 ply_z_m = (u32)(ply->z >> 16);
    u16 ply_seg = (u16)((ply_z_m >> 2) % seg_count);
    s32 player_lat_px = (s32)((ply->lateral_x * 135) >> 16);

    s32 ddx = 0;
    s32 dx = 0;
    s32 lat_acc = player_lat_px << 16;
    s32 lat_step = player_lat_px * 591;
    s16 row_center[112];

    for (s16 dy = 111; dy >= 0; --dy) {
        u16 dist_m = s_dy_dist_m[dy];
        u16 seg_off = (u16)(dist_m >> 2);
        u16 sidx = (u16)(ply_seg + seg_off);
        while (sidx >= seg_count) sidx -= seg_count;

        s32 curve = track->segs[sidx].curve;
        ddx += (curve >> 10);
        dx += ddx;

        s32 cx = 160 - (lat_acc >> 16) + (dx >> 12);
        lat_acc -= lat_step;
        if (cx < 32) cx = 32;
        if (cx > 288) cx = 288;

        row_center[dy] = (s16)cx;
        s_hscroll_a[dy] = (s16)(cx - 256);
    }

    VDP_setHorizontalScrollLine(BG_A, 112u, s_hscroll_a, 112u, DMA_QUEUE);

    /* Update only BG_A rows (14..27) whose stripe parity changed, directly from ROM via DMA_QUEUE */
    for (u16 r = 0u; r < 14u; ++r) {
        u16 dist_m = s_dy_dist_m[r * 8u + 4u];
        u32 world_seg = (ply_z_m + dist_m) >> 2;
        u8 parity = (u8)((world_seg >> 1) & 1u);
        if (parity != s_prev_row_parity[r]) {
            const u16 *row_ptr = parity ? &g_md_road_map_b[r * MD_ROAD_MAP_COLS]
                                        : &g_md_road_map_a[r * MD_ROAD_MAP_COLS];
            VDP_setTileMapDataRow(BG_A, row_ptr, (u16)(14u + r), 0u, MD_ROAD_MAP_COLS, DMA_QUEUE);
            s_prev_row_parity[r] = parity;
        }
    }

    /* 3. Player bike hardware sprites (4 x 32x32 = 64x64) */
    u16 spr_idx = 0u;
    bool blink_hide = (ply->blink_frames > 0u) && ((ply->blink_frames & 2u) != 0u);
    if (!blink_hide) {
        RmPlayerSpriteId spr_id = md_pick_player_sprite(ply, session->frame_count);
        if ((s16)spr_id != s_cached_player_spr) {
            VDP_loadTileData(&g_md_player_tiles[(u32)spr_id * MD_PLAYER_TILES_PER_FRAME * 8u],
                             VDP_TILE_PLAYER_BASE, MD_PLAYER_TILES_PER_FRAME, DMA_QUEUE);
            s_cached_player_spr = (s16)spr_id;
        }
        bool hflip = (ply->lean > 0);
        s16 px0 = 128;
        s16 py0 = 156;
        const u16 blk_tl = VDP_TILE_PLAYER_BASE + (hflip ? 32u : 0u);
        const u16 blk_bl = VDP_TILE_PLAYER_BASE + (hflip ? 48u : 16u);
        const u16 blk_tr = VDP_TILE_PLAYER_BASE + (hflip ? 0u : 32u);
        const u16 blk_br = VDP_TILE_PLAYER_BASE + (hflip ? 16u : 48u);

        VDP_setSpriteFull(spr_idx, px0,      py0,      SPRITE_SIZE(4u, 4u), TILE_ATTR_FULL(PAL1, TRUE, FALSE, hflip, blk_tl), (u8)(spr_idx + 1u)); spr_idx++;
        VDP_setSpriteFull(spr_idx, px0,      py0 + 32, SPRITE_SIZE(4u, 4u), TILE_ATTR_FULL(PAL1, TRUE, FALSE, hflip, blk_bl), (u8)(spr_idx + 1u)); spr_idx++;
        VDP_setSpriteFull(spr_idx, px0 + 32, py0,      SPRITE_SIZE(4u, 4u), TILE_ATTR_FULL(PAL1, TRUE, FALSE, hflip, blk_tr), (u8)(spr_idx + 1u)); spr_idx++;
        VDP_setSpriteFull(spr_idx, px0 + 32, py0 + 32, SPRITE_SIZE(4u, 4u), TILE_ATTR_FULL(PAL1, TRUE, FALSE, hflip, blk_br), (u8)(spr_idx + 1u)); spr_idx++;
    }

    /* 4. Up to 8 nearest visible rivals ahead */
    u8 vis_idx[8];
    s32 vis_dz[8];
    u8 vis_cnt = 0u;
    s32 total_m = (s32)(track->total_length_m >> 16);
    for (u8 i = 0u; i < session->race_rider_count; ++i) {
        if (i == session->player_rider_idx) continue;
        const RmRiderState *rv = &session->riders[i];
        if (rv->status == RM_RIDER_RETIRED) continue;
        s32 dz = (s32)(rv->z >> 16) - (s32)ply_z_m;
        if (dz < 0) dz += total_m;
        if (dz < 2 || dz > 128) continue;

        if (vis_cnt < 8u) {
            vis_idx[vis_cnt] = i;
            vis_dz[vis_cnt] = dz;
            vis_cnt++;
        } else {
            u8 far_k = 0u;
            for (u8 k = 1u; k < 8u; ++k) {
                if (vis_dz[k] > vis_dz[far_k]) far_k = k;
            }
            if (dz < vis_dz[far_k]) {
                vis_idx[far_k] = i;
                vis_dz[far_k] = dz;
            }
        }
    }

    for (u8 a = 1u; a < vis_cnt; ++a) {
        u8 ki = vis_idx[a];
        s32 kd = vis_dz[a];
        int b = (int)a - 1;
        while (b >= 0 && vis_dz[b] > kd) {
            vis_idx[b + 1] = vis_idx[b];
            vis_dz[b + 1] = vis_dz[b];
            b--;
        }
        vis_idx[b + 1] = ki;
        vis_dz[b + 1] = kd;
    }

    for (u8 v = 0u; v < vis_cnt && spr_idx < 72u; ++v) {
        const RmRiderState *rv = &session->riders[vis_idx[v]];
        s32 dz = vis_dz[v];
        s32 dy = (448 / dz) - 4;
        if (dy < 0) dy = 0;
        if (dy > 111) dy = 111;

        s32 half_w = 12 + ((dy * 136 * 295) >> 15);
        s32 rv_lat_px = (s32)((rv->lateral_x * half_w) >> 16);
        s32 sx = (s32)row_center[dy] + rv_lat_px;
        s32 sy = 112 + dy;

        u8 lod = (u8)((dy * (MD_RIVAL_LOD_COUNT - 1)) / 111);
        if (lod >= MD_RIVAL_LOD_COUNT) lod = MD_RIVAL_LOD_COUNT - 1u;
        const MdRivalLodMeta *m = &g_md_rival_lods[lod];

        s16 x0 = (s16)(sx - (s32)(m->tw * 4u));
        s16 y0 = (s16)(sy - (s32)(m->th * 8u));
        if (x0 < -64 || x0 >= 320 || y0 < 24 || y0 >= 224) continue;

        u16 toff = VDP_TILE_RIVAL_BASE + m->tile_offset;
        bool flip = (rv->lean > 0);
        for (u8 bx = 0u; bx < m->tw; bx += 4u) {
            u8 rem_w = (u8)(m->tw - bx);
            u8 bw = (rem_w > 4u) ? 4u : rem_w;
            for (u8 by = 0u; by < m->th; by += 4u) {
                u8 rem_h = (u8)(m->th - by);
                u8 bh = (rem_h > 4u) ? 4u : rem_h;
                s16 sx_blk = x0 + (s16)(bx * 8u);
                s16 sy_blk = y0 + (s16)(by * 8u);
                VDP_setSpriteFull(spr_idx, sx_blk, sy_blk, SPRITE_SIZE(bw, bh),
                                  TILE_ATTR_FULL(PAL2, TRUE, FALSE, flip, toff),
                                  (u8)(spr_idx + 1u));
                spr_idx++;
                toff += (u16)(bw * bh);
            }
        }
    }

    if (spr_idx > 0u) {
        VDP_setSpriteLink((u16)(spr_idx - 1u), 0u);
        VDP_updateSprites(spr_idx, DMA_QUEUE);
    } else {
        VDP_resetSprites();
        VDP_updateSprites(1u, DMA_QUEUE);
    }

    md_draw_race_hud(session);
}

static void md_draw_menu_line(u16 y, const char *txt, bool selected) {
    char buf[39];
    rm_memset(buf, ' ', 38u);
    buf[38] = '\0';
    buf[0] = selected ? '>' : ' ';
    u8 i = 0u;
    while (txt[i] != '\0' && i < 35u) {
        buf[2u + i] = txt[i];
        i++;
    }
    VDP_drawTextBG(BG_A, buf, 1u, y);
}

static const char *md_weather_str(RmWeather w) {
    if (w == RM_WEATHER_RAIN) return "RAIN  ";
    if (w == RM_WEATHER_CLOUDY) return "CLOUDY";
    return "SUNNY ";
}

static void md_vdp_render_menu(const RmSession *session) {
    u8 prac_state = (u8)((session->practice_laps << 1) | (session->practice_pick_open ? 1u : 0u));
    bool dirty = (s_last_screen != (u8)session->screen) ||
                 (s_last_cursor != session->menu_cursor) ||
                 (s_last_sel_pilot != session->selected_pilot_idx) ||
                 (s_last_sel_track != session->selected_track_idx) ||
                 (s_last_weather != (u8)session->weather) ||
                 (s_last_prac_state != prac_state);

    if (!dirty && (session->frame_count & 15u) != 0u) {
        return;
    }

    if (s_last_screen != (u8)session->screen) {
        VDP_setWindowVPos(FALSE, 0u);
        VDP_setScrollingMode(HSCROLL_PLANE, VSCROLL_PLANE);
        VDP_setHorizontalScroll(BG_A, 0);
        VDP_setHorizontalScroll(BG_B, 0);
        VDP_setVerticalScroll(BG_A, 0);
        VDP_setVerticalScroll(BG_B, 0);
        VDP_clearPlane(BG_A, TRUE);
        VDP_clearPlane(BG_B, TRUE);
        VDP_clearPlane(WINDOW, TRUE);
        VDP_resetSprites();
        VDP_updateSprites(1u, CPU);
        md_build_palettes(session);
        VDP_setTextPlane(BG_A);
        VDP_setTextPalette(PAL3);
    }

    s_last_screen = (u8)session->screen;
    s_last_cursor = session->menu_cursor;
    s_last_sel_pilot = session->selected_pilot_idx;
    s_last_sel_track = session->selected_track_idx;
    s_last_weather = (u8)session->weather;
    s_last_prac_state = prac_state;

    if (session->screen == RM_SCREEN_MAIN_MENU) {
        VDP_drawTextBG(BG_A, "+------------------------+", 7u, 1u);
        VDP_drawTextBG(BG_A, "|   R E T R O M O T O    |", 7u, 2u);
        VDP_drawTextBG(BG_A, "+------------------------+", 7u, 3u);
        static const char *const items[4] = {
            "SINGLE RACE",
            "CHAMPIONSHIP",
            "CAREER MODE",
            "OPTIONS"
        };
        for (u8 i = 0u; i < 4u; ++i) {
            md_draw_menu_line((u16)(7u + i * 2u), items[i], session->menu_cursor == i);
        }

        const char *ver = RM_VERSION_STR;
        u16 ver_len = 0u;
        while (ver[ver_len] != '\0') {
            ++ver_len;
        }
        u16 ver_col = (ver_len < 39u) ? (u16)(39u - ver_len) : 1u;
        VDP_drawTextBG(BG_A, ver, ver_col, 26u);
    } else {
        VDP_drawTextBG(BG_A, "==== RETROMOTO (MEGA DRIVE) ====", 3u, 2u);
        if (session->screen == RM_SCREEN_SELECT_PILOT) {
        const RmPilotSpec *p = &session->pilots[session->selected_pilot_idx];
        char buf[39];
        VDP_drawTextBG(BG_A, "SELECT PILOT", 14u, 5u);

        rm_memset(buf, ' ', 38u);
        buf[38] = '\0';
        buf[2] = '<';
        md_copy_padded(&buf[5], p->name, 22u);
        buf[28] = '[';
        buf[29] = p->country_code[0] ? p->country_code[0] : ' ';
        buf[30] = p->country_code[1] ? p->country_code[1] : ' ';
        buf[31] = ']';
        buf[34] = '>';
        VDP_drawTextBG(BG_A, buf, 1u, 10u);

        rm_memset(buf, ' ', 38u);
        buf[38] = '\0';
        rm_memcpy(&buf[2], "TEAM: ", 6u);
        md_copy_padded(&buf[8], p->team_name, 24u);
        VDP_drawTextBG(BG_A, buf, 1u, 13u);

        rm_memset(buf, ' ', 38u);
        buf[38] = '\0';
        rm_memcpy(&buf[2], "BIKE: ", 6u);
        md_copy_padded(&buf[8], session->bikes[p->bike_index].name, 24u);
        VDP_drawTextBG(BG_A, buf, 1u, 15u);
    } else if (session->screen == RM_SCREEN_SELECT_TRACK) {
        const RmTrackDef *t = &session->track_defs[session->selected_track_idx];
        char buf[39];
        char n[8];
        VDP_drawTextBG(BG_A, "SELECT CIRCUIT", 13u, 5u);

        rm_memset(buf, ' ', 38u);
        buf[38] = '\0';
        buf[0] = (session->menu_cursor == 0u) ? '>' : ' ';
        buf[2] = '<';
        md_copy_padded(&buf[5], t->name, 28u);
        buf[34] = '>';
        VDP_drawTextBG(BG_A, buf, 1u, 10u);

        rm_memset(buf, ' ', 38u);
        buf[38] = '\0';
        rm_memcpy(&buf[2], "GP: ", 4u);
        md_copy_padded(&buf[6], t->gp_name, 28u);
        VDP_drawTextBG(BG_A, buf, 1u, 13u);

        rm_memset(buf, ' ', 38u);
        buf[38] = '\0';
        rm_memcpy(&buf[2], "LAPS: ", 6u);
        md_uint_to_str(session->total_laps, n, 2u);
        buf[8] = n[0];
        buf[9] = n[1];
        rm_memcpy(&buf[14], "REC: ", 5u);
        {
            char rbuf[12];
            rm_format_lap_time_ms(session->track_records_ms[session->selected_track_idx], rbuf, (u16)sizeof(rbuf));
            md_copy_padded(&buf[19], rbuf, 11u);
        }
        VDP_drawTextBG(BG_A, buf, 1u, 15u);

        rm_memset(buf, ' ', 38u);
        buf[38] = '\0';
        buf[0] = (session->menu_cursor == 1u) ? '>' : ' ';
        rm_memcpy(&buf[2], "WEATHER: < ", 11u);
        rm_memcpy(&buf[13], md_weather_str(session->quick_weather), 6u);
        buf[20] = '>';
        VDP_drawTextBG(BG_A, buf, 1u, 17u);
    } else if (session->screen == RM_SCREEN_CIRCUIT_INFO) {
        const RmTrackDef *t = &session->track_defs[session->selected_track_idx];
        char buf[39];
        VDP_drawTextBG(BG_A, session->career.active ? "CAREER ROUND" : "CHAMPIONSHIP ROUND", 10u, 5u);
        rm_memset(buf, ' ', 38u);
        buf[38] = '\0';
        md_copy_padded(&buf[2], t->gp_name, 28u);
        VDP_drawTextBG(BG_A, buf, 1u, 8u);

        rm_memset(buf, ' ', 38u);
        buf[38] = '\0';
        rm_memcpy(&buf[2], "WEATHER: ", 9u);
        rm_memcpy(&buf[11], md_weather_str(session->weather), 6u);
        VDP_drawTextBG(BG_A, buf, 1u, 10u);

        if (session->practice_pick_open) {
            u8 plaps = (session->practice_laps >= 1u && session->practice_laps <= 10u) ? session->practice_laps : 3u;
            rm_memset(buf, ' ', 38u);
            buf[38] = '\0';
            rm_memcpy(&buf[2], "PRACTICE LAPS: ", 15u);
            if (plaps == 1u) {
                rm_memcpy(&buf[17], "<  1 LAP  >", 11u);
            } else if (plaps == 10u) {
                rm_memcpy(&buf[17], "< 10 LAPS >", 11u);
            } else {
                rm_memcpy(&buf[17], "<  X LAPS >", 11u);
                buf[20] = (char)('0' + plaps);
            }
            VDP_drawTextBG(BG_A, buf, 1u, 14u);
            md_draw_menu_line(16u, "START PRACTICE", true);
            md_draw_menu_line(18u, "", false);
            md_draw_menu_line(20u, "", false);
        } else {
            md_draw_menu_line(14u, session->career.active ? "CAREER STATUS" : "CHAMPIONSHIP STATUS", session->menu_cursor == 0u);
            md_draw_menu_line(16u, "PRACTICE LAPS", session->menu_cursor == 1u);
            md_draw_menu_line(18u, "START QUALIFYING", session->menu_cursor == 2u);
            md_draw_menu_line(20u, "SAVE & EXIT TO MENU", session->menu_cursor == 3u);
        }
    } else if (session->screen == RM_SCREEN_CAREER_STATUS) {
        const RmPilotSpec *pp = &session->pilots[session->selected_pilot_idx];
        const RmBikeSpec *pb = &session->bikes[pp->bike_index];
        char buf[39];
        VDP_drawTextBG(BG_A, session->career.active ? "CAREER STATUS" : "CHAMPIONSHIP STATUS", 10u, 5u);

        rm_memset(buf, ' ', 38u);
        buf[38] = '\0';
        md_copy_padded(&buf[2], pp->name, 22u);
        VDP_drawTextBG(BG_A, buf, 1u, 8u);

        rm_memset(buf, ' ', 38u);
        buf[38] = '\0';
        rm_memcpy(&buf[2], "TEAM: ", 6u);
        md_copy_padded(&buf[8], pp->team_name, 24u);
        VDP_drawTextBG(BG_A, buf, 1u, 10u);

        rm_memset(buf, ' ', 38u);
        buf[38] = '\0';
        rm_memcpy(&buf[2], "BIKE: ", 6u);
        md_copy_padded(&buf[8], pb->name, 24u);
        VDP_drawTextBG(BG_A, buf, 1u, 12u);

        rm_memset(buf, ' ', 38u);
        buf[38] = '\0';
        rm_memcpy(&buf[2], "PTS: ", 5u);
        md_uint_to_str(session->champ.points[session->selected_pilot_idx], &buf[7], 3u);
        VDP_drawTextBG(BG_A, buf, 1u, 15u);

        if (session->career.active && session->rivalry.challenge_active) {
            rm_memset(buf, ' ', 38u);
            buf[38] = '\0';
            rm_memcpy(&buf[2], "RIVAL: ", 7u);
            md_copy_padded(&buf[9], session->pilots[session->rivalry.rival_pilot_id].name, 20u);
            VDP_drawTextBG(BG_A, buf, 1u, 17u);
        }
    } else if (session->screen == RM_SCREEN_OPTIONS) {
        static const char *const opts[9] = {
            "DIFFICULTY",
            "LAPS",
            "TRANSMISSION",
            "BACKGROUND",
            "GAME SPEED",
            "RIDER COUNT",
            "CONTROLS",
            "SOUND",
            "BACK"
        };
        VDP_drawTextBG(BG_A, "OPTIONS", 16u, 5u);
        for (u8 i = 0u; i < 9u; ++i) {
            md_draw_menu_line((u16)(7u + i * 2u), opts[i], session->menu_cursor == i);
        }
    } else if (session->screen == RM_SCREEN_RESULTS || session->screen == RM_SCREEN_QUAL_RESULTS) {
        VDP_drawTextBG(BG_A, "RACE RESULTS", 14u, 5u);
        for (u8 pos = 1u; pos <= 8u && pos <= session->race_rider_count; ++pos) {
            for (u8 i = 0u; i < session->race_rider_count; ++i) {
                if (session->riders[i].race_pos == pos) {
                    char line[36];
                    char n[8];
                    md_uint_to_str(pos, n, 2u);
                    rm_memset(line, ' ', 35u);
                    line[35] = '\0';
                    line[0] = session->riders[i].is_player ? '>' : ' ';
                    line[1] = n[0];
                    line[2] = n[1];
                    line[3] = '.';
                    md_copy_padded(&line[5], session->pilots[session->riders[i].pilot_idx].name, 20u);
                    VDP_drawTextBG(BG_A, line, 3u, (u16)(7u + pos * 2u));
                    break;
                }
            }
        }
    }
    }
}

void md_vdp_render(const RmSession *session) {
    if (session->screen == RM_SCREEN_RACE) {
        md_vdp_render_race(session);
    } else {
        md_vdp_render_menu(session);
    }
}

#endif /* RM_SGDK_BUILD */
