#include "menu_render.h"
#include "game.h"
#include "render.h"
#include "track.h"
#include "../../generated/version.h"

/* Palette slots used in menu screens (re-using CRAM safely < 64) */
enum {
    MC_BG = 48,
    MC_BORDER = 49,
    MC_WHITE = 50,
    MC_GOLD = 51,
    MC_CYAN = 52,
    MC_GREEN = 53,
    MC_YELLOW = 54,
    MC_RED = 55,
    MC_DARK = 56,

    /* Side-view MotoGP bike custom colors */
    MC_BIKE_PRIM = 17,
    MC_BIKE_SEC1 = 18,
    MC_BIKE_SEC2 = 19,
    MC_BIKE_SEC3 = 20,
    MC_BIKE_BLK  = 21,
    MC_BIKE_GREY = 22,
    MC_BIKE_SILV = 23,

    /* Flag colors */
    MC_FLG_BLUE = 4,
    MC_FLG_ORG  = 27
};

static void draw_box(RmFramebuffer *fb, int32_t x, int32_t y, int32_t w, int32_t h,
                     uint8_t bg, uint8_t border) {
    rm_fb_fill_rect(fb, x, y, w, h, bg);
    rm_fb_fill_rect(fb, x, y, w, 1, border);
    rm_fb_fill_rect(fb, x, y + h - 1, w, 1, border);
    rm_fb_fill_rect(fb, x, y, 1, h, border);
    rm_fb_fill_rect(fb, x + w - 1, y, 1, h, border);
}

static void fmt_num2(char *out, uint8_t n) {
    out[0] = (n >= 10u) ? (char)('0' + (n / 10u) % 10u) : ' ';
    out[1] = (char)('0' + (n % 10u));
    out[2] = '\0';
}

static void fmt_time_ms_val(char *buf, uint32_t total_ms) {
    uint32_t ms = total_ms % 1000u;
    uint32_t secs = (total_ms / 1000u) % 60u;
    uint32_t mins = (total_ms / 60000u) % 100u;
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

static void fmt_time_ms(char *buf, uint32_t frames) {
    uint32_t total_ms = (frames * 1000u + 30u) / 60u;
    fmt_time_ms_val(buf, total_ms);
}

static void fmt_slash(char *out, uint8_t cur, uint8_t tot) {
    out[0] = (char)('0' + (cur / 10u) % 10u);
    out[1] = (char)('0' + (cur % 10u));
    out[2] = '/';
    out[3] = (char)('0' + (tot / 10u) % 10u);
    out[4] = (char)('0' + (tot % 10u));
    out[5] = '\0';
}

static void draw_stat_bar(RmFramebuffer *fb, int32_t x, int32_t y, const char *label,
                          fx16_t val, fx16_t min_v, fx16_t max_v, uint8_t bar_col) {
    rm_fb_draw_text(fb, x, y, label, MC_WHITE);
    int32_t bx = x + 36;
    int32_t bw = 72;
    rm_fb_fill_rect(fb, bx, y, bw, 7, MC_DARK);
    fx16_t norm = fx_div(val - min_v, max_v - min_v);
    norm = fx_clamp(norm, FX_FROM_MILLI(200), FX_ONE);
    int32_t fill_w = FX_ROUND_INT(fx_mul(norm, FX_FROM_INT(bw - 2)));
    rm_fb_fill_rect(fb, bx + 1, y + 1, fill_w, 5, bar_col);
}

static void fill_circle(RmFramebuffer *fb, int32_t cx, int32_t cy, int32_t r, uint8_t col) {
    for (int32_t dy = -r; dy <= r; ++dy) {
        for (int32_t dx = -r; dx <= r; ++dx) {
            if (dx * dx + dy * dy <= r * r) {
                rm_fb_fill_rect(fb, cx + dx, cy + dy, 1, 1, col);
            }
        }
    }
}

static void draw_side_motogp(RmFramebuffer *fb, int32_t ox, int32_t oy,
                             const RmPilotSpec *p) {
    /* Load pilot's 4 custom CRAM colors */
    fb->cram[MC_BIKE_PRIM] = p->color_primary;
    fb->cram[MC_BIKE_SEC1] = p->color_sec1;
    fb->cram[MC_BIKE_SEC2] = p->color_sec2;
    fb->cram[MC_BIKE_SEC3] = p->color_sec3;
    fb->cram[MC_BIKE_BLK]  = RM_MD_COLOR(0, 0, 0);
    fb->cram[MC_BIKE_GREY] = RM_MD_COLOR(2, 2, 2);
    fb->cram[MC_BIKE_SILV] = RM_MD_COLOR(5, 5, 5);

    /* Paddock floor shadow & rear paddock stand */
    rm_fb_fill_rect(fb, ox + 8, oy + 52, 98, 3, MC_BIKE_GREY);
    rm_fb_fill_rect(fb, ox + 12, oy + 40, 2, 12, MC_RED);
    rm_fb_fill_rect(fb, ox + 10, oy + 51, 8, 2, MC_RED);

    /* Rear & Front 17-inch slick wheels with brake rotors & rim stripes */
    int32_t wcx[2] = { ox + 22, ox + 93 };
    int32_t wcy = oy + 40;
    int32_t wr[2]  = { 13, 12 };
    for (int i = 0; i < 2; ++i) {
        int32_t cx = wcx[i];
        int32_t r = wr[i];
        fill_circle(fb, cx, wcy, r, MC_BIKE_BLK);
        rm_fb_fill_rect(fb, cx - r + 3, wcy - r + 1, (r - 3) * 2, 1, MC_BIKE_GREY);
        fill_circle(fb, cx, wcy, r - 4, MC_BIKE_SEC1);
        fill_circle(fb, cx, wcy, r - 5, MC_BIKE_BLK);
        fill_circle(fb, cx, wcy, (i == 1) ? 5 : 4, MC_BIKE_SILV);
        fill_circle(fb, cx, wcy, 2, MC_BIKE_BLK);
        rm_fb_fill_rect(fb, cx - (r - 5), wcy, (r - 5) * 2, 1, MC_BIKE_GREY);
        rm_fb_fill_rect(fb, cx, wcy - (r - 5), 1, (r - 5) * 2, MC_BIKE_GREY);
    }

    /* Rear hugger & front carbon mudguard */
    rm_fb_fill_rect(fb, ox + 22, oy + 26, 12, 3, MC_BIKE_BLK);
    rm_fb_fill_rect(fb, ox + 83, oy + 26, 14, 4, MC_BIKE_BLK);
    rm_fb_fill_rect(fb, ox + 85, oy + 27, 10, 2, MC_BIKE_PRIM);

    /* Underbelly titanium exhaust & upswept MotoGP muffler */
    rm_fb_fill_rect(fb, ox + 36, oy + 38, 26, 4, MC_BIKE_SILV);
    rm_fb_draw_line_2px(fb, ox + 26, oy + 32, ox + 40, oy + 39, MC_BIKE_SILV);
    rm_fb_fill_rect(fb, ox + 24, oy + 30, 5, 3, MC_BIKE_BLK);

    /* Sculpted aluminum swingarm & engine block */
    rm_fb_fill_rect(fb, ox + 22, oy + 37, 29, 5, MC_BIKE_BLK);
    rm_fb_fill_rect(fb, ox + 23, oy + 38, 27, 3, MC_BIKE_SILV);
    rm_fb_fill_rect(fb, ox + 47, oy + 26, 22, 13, MC_BIKE_BLK);
    rm_fb_fill_rect(fb, ox + 48, oy + 27, 20, 11, MC_BIKE_GREY);
    fill_circle(fb, ox + 55, oy + 34, 4, MC_BIKE_SILV);
    fill_circle(fb, ox + 55, oy + 34, 2, MC_BIKE_GREY);

    /* Twin-spar chassis & inverted USD front forks */
    rm_fb_draw_line_2px(fb, ox + 45, oy + 24, ox + 73, oy + 16, MC_BIKE_SILV);
    rm_fb_draw_line_2px(fb, ox + 74, oy + 12, ox + 93, oy + 40, MC_GOLD);
    rm_fb_draw_line_2px(fb, ox + 83, oy + 26, ox + 93, oy + 40, MC_BIKE_SILV);
    rm_fb_fill_rect(fb, ox + 70, oy + 11, 8, 3, MC_BIKE_BLK);

    /* --- Bodywork Silhouette (1px black outline, then primary livery) --- */
    rm_fb_fill_rect(fb, ox + 7, oy + 13, 10, 3, MC_BIKE_BLK);
    rm_fb_fill_rect(fb, ox + 11, oy + 15, 22, 8, MC_BIKE_BLK);
    rm_fb_fill_rect(fb, ox + 24, oy + 18, 16, 6, MC_BIKE_BLK);
    rm_fb_fill_rect(fb, ox + 45, oy + 13, 25, 11, MC_BIKE_BLK);
    rm_fb_fill_rect(fb, ox + 48, oy + 11, 18, 4, MC_BIKE_BLK);
    rm_fb_fill_rect(fb, ox + 66, oy + 13, 24, 14, MC_BIKE_BLK);
    rm_fb_fill_rect(fb, ox + 86, oy + 16, 12, 8, MC_BIKE_BLK);
    rm_fb_fill_rect(fb, ox + 96, oy + 18, 4, 5, MC_BIKE_BLK);
    rm_fb_fill_rect(fb, ox + 52, oy + 23, 36, 14, MC_BIKE_BLK);
    rm_fb_fill_rect(fb, ox + 48, oy + 32, 32, 8, MC_BIKE_BLK);

    /* Primary livery fill inside outline */
    rm_fb_fill_rect(fb, ox + 8, oy + 14, 8, 2, MC_BIKE_PRIM);
    rm_fb_fill_rect(fb, ox + 12, oy + 16, 20, 6, MC_BIKE_PRIM);
    rm_fb_fill_rect(fb, ox + 25, oy + 19, 14, 4, MC_BIKE_PRIM);
    rm_fb_fill_rect(fb, ox + 46, oy + 14, 23, 9, MC_BIKE_PRIM);
    rm_fb_fill_rect(fb, ox + 49, oy + 12, 16, 3, MC_BIKE_PRIM);
    rm_fb_fill_rect(fb, ox + 67, oy + 14, 22, 12, MC_BIKE_PRIM);
    rm_fb_fill_rect(fb, ox + 87, oy + 17, 10, 6, MC_BIKE_PRIM);
    rm_fb_fill_rect(fb, ox + 96, oy + 19, 3, 3, MC_BIKE_PRIM);
    rm_fb_fill_rect(fb, ox + 53, oy + 24, 34, 12, MC_BIKE_PRIM);
    rm_fb_fill_rect(fb, ox + 49, oy + 33, 30, 6, MC_BIKE_PRIM);

    /* Dark engine/side gill cutout */
    rm_fb_fill_rect(fb, ox + 58, oy + 25, 10, 7, MC_BIKE_GREY);

    /* Rider seat pad & tank pad */
    rm_fb_fill_rect(fb, ox + 30, oy + 20, 17, 4, MC_BIKE_BLK);
    rm_fb_fill_rect(fb, ox + 31, oy + 21, 15, 2, MC_BIKE_GREY);

    /* Bubble windscreen */
    rm_fb_draw_line_2px(fb, ox + 71, oy + 12, ox + 83, oy + 14, MC_CYAN);
    rm_fb_fill_rect(fb, ox + 74, oy + 11, 7, 2, MC_WHITE);

    /* Livery pattern variations (5 styles) */
    uint8_t pat = (uint8_t)(p->livery_pattern % 5u);
    if (pat == 0u) {
        rm_fb_fill_rect(fb, ox + 50, oy + 17, 38, 3, MC_BIKE_SEC1);
        rm_fb_fill_rect(fb, ox + 52, oy + 34, 24, 4, MC_BIKE_SEC2);
        rm_fb_fill_rect(fb, ox + 13, oy + 17, 15, 2, MC_BIKE_SEC1);
    } else if (pat == 1u) {
        rm_fb_draw_line_2px(fb, ox + 56, oy + 34, ox + 85, oy + 17, MC_BIKE_SEC1);
        rm_fb_draw_line_2px(fb, ox + 62, oy + 36, ox + 88, oy + 21, MC_BIKE_SEC2);
        rm_fb_fill_rect(fb, ox + 13, oy + 16, 12, 3, MC_BIKE_SEC1);
    } else if (pat == 2u) {
        rm_fb_fill_rect(fb, ox + 50, oy + 29, 34, 9, MC_BIKE_SEC1);
        rm_fb_fill_rect(fb, ox + 49, oy + 13, 18, 3, MC_BIKE_SEC2);
        rm_fb_fill_rect(fb, ox + 13, oy + 19, 14, 3, MC_BIKE_SEC2);
    } else if (pat == 3u) {
        rm_fb_fill_rect(fb, ox + 48, oy + 16, 40, 2, MC_BIKE_SEC1);
        rm_fb_fill_rect(fb, ox + 54, oy + 21, 35, 2, MC_BIKE_SEC2);
        rm_fb_fill_rect(fb, ox + 58, oy + 31, 22, 3, MC_BIKE_SEC3);
    } else {
        for (int k = 0; k < 5; ++k) {
            rm_fb_fill_rect(fb, ox + 63 + k * 5, oy + 19 + (k & 1) * 4, 4, 4, MC_BIKE_SEC1);
        }
        rm_fb_fill_rect(fb, ox + 50, oy + 33, 26, 5, MC_BIKE_SEC2);
        rm_fb_fill_rect(fb, ox + 13, oy + 16, 15, 3, MC_BIKE_SEC3);
    }

    /* Front aero winglets & nose number plate */
    rm_fb_fill_rect(fb, ox + 79, oy + 20, 12, 3, MC_BIKE_BLK);
    rm_fb_fill_rect(fb, ox + 80, oy + 21, 10, 1, MC_BIKE_SEC2);
    rm_fb_fill_rect(fb, ox + 87, oy + 17, 7, 4, MC_BIKE_SEC3);
}

static bool cc_eq(const char *a, const char *b) {
    return a[0] == b[0] && a[1] == b[1];
}

static void draw_flag_18x12(RmFramebuffer *fb, int32_t x, int32_t y, const char *cc) {
    fb->cram[MC_FLG_BLUE] = RM_MD_COLOR(0, 2, 6);
    fb->cram[MC_FLG_ORG]  = RM_MD_COLOR(7, 3, 0);

    draw_box(fb, x - 1, y - 1, 20, 14, MC_DARK, MC_BORDER);

    if (cc_eq(cc, "ES")) {
        rm_fb_fill_rect(fb, x, y, 18, 3, MC_RED);
        rm_fb_fill_rect(fb, x, y + 3, 18, 6, MC_YELLOW);
        rm_fb_fill_rect(fb, x, y + 9, 18, 3, MC_RED);
    } else if (cc_eq(cc, "IT")) {
        rm_fb_fill_rect(fb, x, y, 6, 12, MC_GREEN);
        rm_fb_fill_rect(fb, x + 6, y, 6, 12, MC_WHITE);
        rm_fb_fill_rect(fb, x + 12, y, 6, 12, MC_RED);
    } else if (cc_eq(cc, "FR")) {
        rm_fb_fill_rect(fb, x, y, 6, 12, MC_FLG_BLUE);
        rm_fb_fill_rect(fb, x + 6, y, 6, 12, MC_WHITE);
        rm_fb_fill_rect(fb, x + 12, y, 6, 12, MC_RED);
    } else if (cc_eq(cc, "DE")) {
        rm_fb_fill_rect(fb, x, y, 18, 4, MC_DARK);
        rm_fb_fill_rect(fb, x, y + 4, 18, 4, MC_RED);
        rm_fb_fill_rect(fb, x, y + 8, 18, 4, MC_YELLOW);
    } else if (cc_eq(cc, "NL")) {
        rm_fb_fill_rect(fb, x, y, 18, 4, MC_RED);
        rm_fb_fill_rect(fb, x, y + 4, 18, 4, MC_WHITE);
        rm_fb_fill_rect(fb, x, y + 8, 18, 4, MC_FLG_BLUE);
    } else if (cc_eq(cc, "HU")) {
        rm_fb_fill_rect(fb, x, y, 18, 4, MC_RED);
        rm_fb_fill_rect(fb, x, y + 4, 18, 4, MC_WHITE);
        rm_fb_fill_rect(fb, x, y + 8, 18, 4, MC_GREEN);
    } else if (cc_eq(cc, "AT")) {
        rm_fb_fill_rect(fb, x, y, 18, 4, MC_RED);
        rm_fb_fill_rect(fb, x, y + 4, 18, 4, MC_WHITE);
        rm_fb_fill_rect(fb, x, y + 8, 18, 4, MC_RED);
    } else if (cc_eq(cc, "TH")) {
        rm_fb_fill_rect(fb, x, y, 18, 2, MC_RED);
        rm_fb_fill_rect(fb, x, y + 2, 18, 2, MC_WHITE);
        rm_fb_fill_rect(fb, x, y + 4, 18, 4, MC_FLG_BLUE);
        rm_fb_fill_rect(fb, x, y + 8, 18, 2, MC_WHITE);
        rm_fb_fill_rect(fb, x, y + 10, 18, 2, MC_RED);
    } else if (cc_eq(cc, "ID")) {
        rm_fb_fill_rect(fb, x, y, 18, 6, MC_RED);
        rm_fb_fill_rect(fb, x, y + 6, 18, 6, MC_WHITE);
    } else if (cc_eq(cc, "JP")) {
        rm_fb_fill_rect(fb, x, y, 18, 12, MC_WHITE);
        rm_fb_fill_rect(fb, x + 6, y + 3, 6, 6, MC_RED);
    } else if (cc_eq(cc, "BR")) {
        rm_fb_fill_rect(fb, x, y, 18, 12, MC_GREEN);
        rm_fb_fill_rect(fb, x + 4, y + 3, 10, 6, MC_YELLOW);
        rm_fb_fill_rect(fb, x + 7, y + 4, 4, 4, MC_FLG_BLUE);
    } else if (cc_eq(cc, "PT")) {
        rm_fb_fill_rect(fb, x, y, 7, 12, MC_GREEN);
        rm_fb_fill_rect(fb, x + 7, y, 11, 12, MC_RED);
        rm_fb_fill_rect(fb, x + 5, y + 4, 4, 4, MC_YELLOW);
    } else if (cc_eq(cc, "CZ")) {
        rm_fb_fill_rect(fb, x, y, 18, 6, MC_WHITE);
        rm_fb_fill_rect(fb, x, y + 6, 18, 6, MC_RED);
        rm_fb_fill_rect(fb, x, y + 2, 6, 8, MC_FLG_BLUE);
    } else if (cc_eq(cc, "SM")) {
        rm_fb_fill_rect(fb, x, y, 18, 6, MC_WHITE);
        rm_fb_fill_rect(fb, x, y + 6, 18, 6, MC_CYAN);
    } else if (cc_eq(cc, "MY")) {
        for (int r = 0; r < 6; ++r) {
            rm_fb_fill_rect(fb, x, y + r * 2, 18, 2, (r & 1) ? MC_WHITE : MC_RED);
        }
        rm_fb_fill_rect(fb, x, y, 8, 6, MC_FLG_BLUE);
        rm_fb_fill_rect(fb, x + 2, y + 2, 4, 2, MC_YELLOW);
    } else if (cc_eq(cc, "QA")) {
        rm_fb_fill_rect(fb, x, y, 6, 12, MC_WHITE);
        rm_fb_fill_rect(fb, x + 6, y, 12, 12, MC_RED);
    } else if (cc_eq(cc, "US")) {
        for (int r = 0; r < 6; ++r) {
            rm_fb_fill_rect(fb, x, y + r * 2, 18, 2, (r & 1) ? MC_WHITE : MC_RED);
        }
        rm_fb_fill_rect(fb, x, y, 8, 6, MC_FLG_BLUE);
    } else if (cc_eq(cc, "TR")) {
        rm_fb_fill_rect(fb, x, y, 18, 12, MC_RED);
        fill_circle(fb, x + 7, y + 6, 4, MC_WHITE);
        fill_circle(fb, x + 9, y + 6, 3, MC_RED);
        rm_fb_fill_rect(fb, x + 12, y + 5, 2, 2, MC_WHITE);
    } else if (cc_eq(cc, "ZA")) {
        rm_fb_fill_rect(fb, x, y, 18, 4, MC_RED);
        rm_fb_fill_rect(fb, x, y + 8, 18, 4, MC_FLG_BLUE);
        rm_fb_fill_rect(fb, x + 6, y + 3, 12, 1, MC_WHITE);
        rm_fb_fill_rect(fb, x + 6, y + 8, 12, 1, MC_WHITE);
        rm_fb_fill_rect(fb, x, y + 4, 18, 4, MC_GREEN);
        for (int32_t i = 0; i < 6; ++i) {
            rm_fb_fill_rect(fb, x, y + i, i + 3, 1, MC_GREEN);
            rm_fb_fill_rect(fb, x, y + 11 - i, i + 3, 1, MC_GREEN);
            rm_fb_fill_rect(fb, x, y + i, i + 1, 1, MC_YELLOW);
            rm_fb_fill_rect(fb, x, y + 11 - i, i + 1, 1, MC_YELLOW);
            if (i > 0) {
                rm_fb_fill_rect(fb, x, y + i, i, 1, MC_DARK);
                rm_fb_fill_rect(fb, x, y + 11 - i, i, 1, MC_DARK);
            }
        }
    } else if (cc_eq(cc, "AU")) {
        rm_fb_fill_rect(fb, x, y, 18, 12, MC_FLG_BLUE);
        /* Mini Union Jack canton (9x6) */
        for (int32_t i = 0; i < 6; ++i) {
            int32_t ix = (i * 8) / 5;
            rm_fb_fill_rect(fb, x + ix, y + i, 1, 1, MC_WHITE);
            rm_fb_fill_rect(fb, x + 8 - ix, y + i, 1, 1, MC_WHITE);
        }
        rm_fb_fill_rect(fb, x + 3, y, 3, 6, MC_WHITE);
        rm_fb_fill_rect(fb, x, y + 2, 9, 2, MC_WHITE);
        rm_fb_fill_rect(fb, x + 4, y, 1, 6, MC_RED);
        rm_fb_fill_rect(fb, x, y + 2, 9, 1, MC_RED);
        /* Commonwealth Star + Southern Cross */
        rm_fb_fill_rect(fb, x + 3, y + 8, 2, 2, MC_WHITE);
        rm_fb_fill_rect(fb, x + 13, y + 2, 1, 1, MC_WHITE);
        rm_fb_fill_rect(fb, x + 11, y + 5, 1, 1, MC_WHITE);
        rm_fb_fill_rect(fb, x + 15, y + 4, 1, 1, MC_WHITE);
        rm_fb_fill_rect(fb, x + 13, y + 9, 1, 1, MC_WHITE);
        rm_fb_fill_rect(fb, x + 15, y + 7, 1, 1, MC_WHITE);
    } else { /* GB Union Jack */
        rm_fb_fill_rect(fb, x, y, 18, 12, MC_FLG_BLUE);
        for (int32_t i = 0; i < 12; ++i) {
            int32_t ix = (i * 17) / 11;
            int32_t lx0 = (ix > 0) ? (ix - 1) : 0;
            int32_t lx1 = (ix < 17) ? (ix + 1) : 17;
            rm_fb_fill_rect(fb, x + lx0, y + i, lx1 - lx0 + 1, 1, MC_WHITE);
            int32_t rx = 17 - ix;
            int32_t rx0 = (rx > 0) ? (rx - 1) : 0;
            int32_t rx1 = (rx < 17) ? (rx + 1) : 17;
            rm_fb_fill_rect(fb, x + rx0, y + i, rx1 - rx0 + 1, 1, MC_WHITE);
            rm_fb_fill_rect(fb, x + ix, y + i, 1, 1, MC_RED);
            rm_fb_fill_rect(fb, x + rx, y + i, 1, 1, MC_RED);
        }
        rm_fb_fill_rect(fb, x + 7, y, 4, 12, MC_WHITE);
        rm_fb_fill_rect(fb, x, y + 4, 18, 4, MC_WHITE);
        rm_fb_fill_rect(fb, x + 8, y, 2, 12, MC_RED);
        rm_fb_fill_rect(fb, x, y + 5, 18, 2, MC_RED);
    }
}

static const char *weather_label(RmWeather w) {
    if (w == RM_WEATHER_RAIN) return "RAIN";
    if (w == RM_WEATHER_CLOUDY) return "CLOUDY";
    return "SUNNY";
}

static uint8_t weather_color(RmWeather w) {
    if (w == RM_WEATHER_RAIN) return MC_CYAN;
    if (w == RM_WEATHER_CLOUDY) return MC_WHITE;
    return MC_YELLOW;
}

static void draw_weather_icon(RmFramebuffer *fb, int32_t x, int32_t y, RmWeather w) {
    if (w == RM_WEATHER_SUNNY) {
        fill_circle(fb, x + 5, y + 5, 3, MC_YELLOW);
        rm_fb_fill_rect(fb, x + 5, y, 1, 2, MC_GOLD);
        rm_fb_fill_rect(fb, x + 5, y + 9, 1, 2, MC_GOLD);
        rm_fb_fill_rect(fb, x, y + 5, 2, 1, MC_GOLD);
        rm_fb_fill_rect(fb, x + 9, y + 5, 2, 1, MC_GOLD);
    } else if (w == RM_WEATHER_CLOUDY) {
        fill_circle(fb, x + 4, y + 5, 3, MC_WHITE);
        fill_circle(fb, x + 7, y + 4, 3, MC_WHITE);
        rm_fb_fill_rect(fb, x + 2, y + 5, 9, 3, MC_BORDER);
    } else {
        fill_circle(fb, x + 4, y + 3, 3, MC_BORDER);
        fill_circle(fb, x + 7, y + 3, 2, MC_BORDER);
        rm_fb_fill_rect(fb, x + 2, y + 4, 8, 2, MC_BORDER);
        rm_fb_fill_rect(fb, x + 3, y + 7, 1, 2, MC_CYAN);
        rm_fb_fill_rect(fb, x + 6, y + 8, 1, 2, MC_CYAN);
        rm_fb_fill_rect(fb, x + 9, y + 7, 1, 2, MC_CYAN);
    }
}

static void sort_champ_standings(const RmSession *session, uint8_t *order) {
    for (uint8_t i = 0u; i < session->pilot_count; ++i) order[i] = i;
    for (uint8_t i = 1u; i < session->pilot_count; ++i) {
        uint8_t kp = order[i];
        int32_t j = (int32_t)i - 1;
        while (j >= 0) {
            uint8_t jp = order[j];
            if (session->champ.points[jp] < session->champ.points[kp] ||
                (session->champ.points[jp] == session->champ.points[kp] &&
                 session->champ.wins[jp] < session->champ.wins[kp])) {
                order[j + 1] = order[j];
                j--;
            } else {
                break;
            }
        }
        order[j + 1] = kp;
    }
}

void rm_menu_render(const RmSession *session, RmFramebuffer *fb) {
    rm_render_init_palette(fb, RM_SURFACE_DRY);
    rm_fb_fill_rect(fb, 0, 0, RM_SCREEN_W, RM_SCREEN_H, MC_BG);

    /* Subtle 16-bit checkerboard backdrop strips */
    for (int32_t y = 0; y < RM_SCREEN_H; y += 8) {
        if ((y & 8) != 0) {
            rm_fb_fill_rect(fb, 0, y, RM_SCREEN_W, 1, MC_DARK);
        }
    }

    if (session->screen == RM_SCREEN_MAIN_MENU) {
        draw_box(fb, 20, 14, 280, 54, MC_DARK, MC_GOLD);
        rm_fb_draw_text_scaled(fb, 56, 29, "RETROMOTO", MC_RED, 4);
        rm_fb_draw_text_scaled(fb, 54, 27, "RETROMOTO", MC_GOLD, 4);

        draw_box(fb, 64, 78, 192, 102, MC_DARK, MC_BORDER);
        const char *m_items[4] = { "QUICK RACE", "CHAMPIONSHIP", "CAREER MODE", "OPTIONS" };
        for (uint8_t i = 0u; i < 4u; ++i) {
            bool sel = (session->menu_cursor == i);
            int32_t yy = 90 + (int32_t)i * 22;
            rm_fb_draw_text(fb, 86, yy, sel ? ">" : " ", MC_GOLD);
            rm_fb_draw_text(fb, 98, yy, m_items[i], sel ? MC_YELLOW : MC_WHITE);
        }

        const char *ver = RM_VERSION_STR;
        int32_t ver_len = 0;
        while (ver[ver_len] != '\0') {
            ++ver_len;
        }
        int32_t ver_x = RM_SCREEN_W - ver_len * 6 - 6;
        if (ver_x < 6) ver_x = 6;
        rm_fb_draw_text(fb, ver_x, RM_SCREEN_H - 13, ver, MC_BORDER);
    } else if (session->screen == RM_SCREEN_MODE_CONFIRM) {
        draw_box(fb, 34, 24, 252, 28, MC_DARK, MC_GOLD);
        rm_fb_draw_text(fb, 68, 34,
                        (session->confirm_mode == 2u) ? "CAREER SAVE FOUND" : "CHAMPIONSHIP SAVE FOUND",
                        MC_GOLD);

        draw_box(fb, 64, 72, 192, 96, MC_DARK, MC_BORDER);
        const char *c_items[3] = { "CONTINUE SAVED", "NEW GAME", "BACK" };
        for (uint8_t i = 0u; i < 3u; ++i) {
            bool sel = (session->menu_cursor == i);
            int32_t yy = 88 + (int32_t)i * 24;
            rm_fb_draw_text(fb, 82, yy, sel ? ">" : " ", MC_GOLD);
            rm_fb_draw_text(fb, 94, yy, c_items[i], sel ? MC_YELLOW : MC_WHITE);
        }
    } else if (session->screen == RM_SCREEN_CAREER_SETUP) {
        draw_box(fb, 20, 14, 280, 26, MC_DARK, MC_GOLD);
        rm_fb_draw_text(fb, 68, 23, "CAREER MODE - NEW RIDER", MC_GOLD);

        draw_box(fb, 20, 48, 280, 128, MC_DARK, MC_BORDER);
        rm_fb_draw_text(fb, 34, 60, "NAME:", MC_CYAN);
        for (uint8_t i = 0u; i < 12u; ++i) {
            int32_t cx = 82 + (int32_t)i * 14;
            bool cur = (session->setup_cursor == i);
            draw_box(fb, cx - 2, 56, 12, 15, cur ? MC_BORDER : MC_DARK, cur ? MC_YELLOW : MC_BORDER);
            char ch_s[2] = { session->setup_name[i] ? session->setup_name[i] : ' ', '\0' };
            rm_fb_draw_text(fb, cx + 1, 60, ch_s, cur ? MC_YELLOW : MC_WHITE);
        }

        rm_fb_draw_text(fb, 34, 96, "NUMBER:", MC_CYAN);
        bool num_cur = (session->setup_cursor == 12u);
        draw_box(fb, 94, 91, 32, 17, num_cur ? MC_BORDER : MC_DARK, num_cur ? MC_YELLOW : MC_BORDER);
        char nbuf[4];
        fmt_num2(nbuf, session->setup_number);
        rm_fb_draw_text(fb, 102, 96, nbuf, num_cur ? MC_YELLOW : MC_WHITE);

        rm_fb_draw_text(fb, 34, 122, "TEAM: RETROMOTO (PROTO)", MC_GREEN);

        bool go_cur = (session->setup_cursor == 13u);
        draw_box(fb, 86, 142, 148, 22, go_cur ? MC_GOLD : MC_DARK, go_cur ? MC_YELLOW : MC_BORDER);
        rm_fb_draw_text(fb, 108, 149, "START CAREER!", go_cur ? MC_DARK : MC_WHITE);
    } else if (session->screen == RM_SCREEN_OPTIONS) {
        draw_box(fb, 24, 12, 272, 24, MC_DARK, MC_GOLD);
        rm_fb_draw_text(fb, 130, 20, "OPTIONS", MC_GOLD);

        draw_box(fb, 24, 42, 272, 148, MC_DARK, MC_BORDER);
        const char *bg_v = (session->bg_mode == RM_BG_MEGADRIVE_CLASSIC) ? "< MD CLASSIC >" : "< PC ANIMATED >";
        const char *tr_v = (session->transmission == RM_TRANS_MANUAL) ? "< MANUAL >" : "< AUTO >";
        char lap_v[12] = "< 03 >";
        lap_v[2] = (char)('0' + (session->total_laps / 10u) % 10u);
        lap_v[3] = (char)('0' + (session->total_laps % 10u));
        char rid_v[14] = "< 08 >";
        if (session->race_rider_count >= session->pilot_count) {
            rid_v[2] = (char)('0' + (session->race_rider_count / 10u) % 10u);
            rid_v[3] = (char)('0' + (session->race_rider_count % 10u));
            rid_v[4] = ' '; rid_v[5] = 'A'; rid_v[6] = 'L'; rid_v[7] = 'L';
            rid_v[8] = ' '; rid_v[9] = '>'; rid_v[10] = '\0';
        } else {
            rid_v[2] = (char)('0' + (session->race_rider_count / 10u) % 10u);
            rid_v[3] = (char)('0' + (session->race_rider_count % 10u));
        }
        const char *df_v = "< NORMAL >";
        if (session->difficulty == RM_DIFF_EASY) df_v = "< EASY >";
        else if (session->difficulty == RM_DIFF_PRO) df_v = "< PRO >";
        else if (session->difficulty == RM_DIFF_LEGEND) df_v = "< LEGEND >";

        uint8_t sp = (session->game_speed_pct >= 50u && session->game_speed_pct <= 120u)
                         ? session->game_speed_pct
                         : 100u;
        char spd_v[14] = "< 100% >";
        if (sp >= 100u) {
            spd_v[2] = '1';
            spd_v[3] = (char)('0' + ((sp / 10u) % 10u));
            spd_v[4] = (char)('0' + (sp % 10u));
            spd_v[5] = '%'; spd_v[6] = ' '; spd_v[7] = '>'; spd_v[8] = '\0';
        } else {
            spd_v[2] = (char)('0' + (sp / 10u) % 10u);
            spd_v[3] = (char)('0' + (sp % 10u));
            spd_v[4] = '%'; spd_v[5] = ' '; spd_v[6] = '>'; spd_v[7] = '\0';
        }

        const char *labels[9] = { "BACKGROUND", "GEARBOX", "LAPS", "RIDERS", "DIFFICULTY", "SPEED", "CONTROLS", "SOUND", "BACK" };
        const char *vals[9] = { bg_v, tr_v, lap_v, rid_v, df_v, spd_v, "> CONFIG", "> CONFIG", "" };

        for (uint8_t i = 0u; i < 9u; ++i) {
            bool sel = (session->menu_cursor == i);
            int32_t yy = 46 + (int32_t)i * 15;
            rm_fb_draw_text(fb, 38, yy, sel ? ">" : " ", MC_GOLD);
            rm_fb_draw_text(fb, 48, yy, labels[i], sel ? MC_YELLOW : MC_WHITE);
            if (vals[i][0] != '\0') {
                rm_fb_draw_text(fb, 166, yy, vals[i], sel ? MC_CYAN : MC_BORDER);
            }
        }
    } else if (session->screen == RM_SCREEN_SOUND) {
        draw_box(fb, 24, 12, 272, 24, MC_DARK, MC_GOLD);
        rm_fb_draw_text(fb, 112, 20, "SOUND OPTIONS", MC_GOLD);

        draw_box(fb, 24, 46, 272, 136, MC_DARK, MC_BORDER);
        const char *slabels[3] = { "MASTER", "FX", "MUSIC" };
        uint8_t svals[3] = {
            session->sound.master_vol,
            session->sound.fx_vol,
            session->sound.music_vol
        };
        for (uint8_t i = 0u; i < 3u; ++i) {
            bool sel = (session->sound.cursor == i);
            int32_t yy = 62 + (int32_t)i * 28;
            rm_fb_draw_text(fb, 36, yy, sel ? ">" : " ", MC_GOLD);
            rm_fb_draw_text(fb, 48, yy, slabels[i], sel ? MC_YELLOW : MC_WHITE);

            int32_t bx = 114;
            int32_t bw = 110;
            rm_fb_fill_rect(fb, bx, yy - 1, bw, 9, MC_BG);
            int32_t fw = ((int32_t)svals[i] * (bw - 2)) / 100;
            uint8_t bcol = (i == 2u) ? MC_CYAN : ((svals[i] > 0u) ? MC_GREEN : MC_RED);
            if (fw > 0) rm_fb_fill_rect(fb, bx + 1, yy, fw, 7, bcol);

            char pbuf[8];
            uint8_t v = svals[i];
            if (v >= 100u) {
                pbuf[0] = '1'; pbuf[1] = '0'; pbuf[2] = '0'; pbuf[3] = '%'; pbuf[4] = '\0';
            } else if (v >= 10u) {
                pbuf[0] = ' '; pbuf[1] = (char)('0' + (v / 10u) % 10u); pbuf[2] = (char)('0' + (v % 10u)); pbuf[3] = '%'; pbuf[4] = '\0';
            } else {
                pbuf[0] = ' '; pbuf[1] = ' '; pbuf[2] = (char)('0' + v); pbuf[3] = '%'; pbuf[4] = '\0';
            }
            rm_fb_draw_text(fb, 234, yy, pbuf, sel ? MC_CYAN : MC_WHITE);
        }
        bool sel_bck = (session->sound.cursor == 3u);
        rm_fb_draw_text(fb, 36, 152, sel_bck ? ">" : " ", MC_GOLD);
        rm_fb_draw_text(fb, 48, 152, "BACK", sel_bck ? MC_YELLOW : MC_WHITE);
    } else if (session->screen == RM_SCREEN_CONTROLS) {
        draw_box(fb, 12, 8, 296, 22, MC_DARK, MC_GOLD);
        rm_fb_draw_text(fb, 20, 15, "CONTROLS", MC_GOLD);
        bool is_pad = (session->controls_ui.tab == 1u);
        rm_fb_draw_text(fb, 94, 15, is_pad ? " KEYBOARD " : "[KEYBOARD]", is_pad ? MC_BORDER : MC_CYAN);
        rm_fb_draw_text(fb, 166, 15, is_pad ? "[GAMEPAD]" : " GAMEPAD ", is_pad ? MC_CYAN : MC_BORDER);
        rm_fb_draw_text(fb, 250, 15,
                        session->controls_ui.gamepad_connected ? "PAD:OK" : "PAD:NO",
                        session->controls_ui.gamepad_connected ? MC_GREEN : MC_RED);

        draw_box(fb, 12, 34, 296, 156, MC_DARK, MC_BORDER);
        static const char *const act_names[RM_CTRL_ACT_COUNT] = {
            "THROTTLE", "BRAKE", "STEER LEFT", "STEER RIGHT",
            "GEAR UP", "GEAR DOWN", "PAUSE", "RESTART"
        };
        for (uint8_t i = 0u; i < RM_CTRL_ACT_COUNT; ++i) {
            bool sel = (session->controls_ui.cursor == i);
            int32_t yy = 41 + (int32_t)i * 14;
            rm_fb_draw_text(fb, 22, yy, sel ? ">" : " ", MC_GOLD);
            rm_fb_draw_text(fb, 34, yy, act_names[i], sel ? MC_YELLOW : MC_WHITE);
            if (sel && session->controls_ui.waiting_bind) {
                rm_fb_draw_text(fb, 174, yy, is_pad ? "PRESS PAD..." : "PRESS KEY...", MC_RED);
            } else {
                const char *val = is_pad ? session->controls_ui.pad_labels[i] : session->controls_ui.key_labels[i];
                rm_fb_draw_text(fb, 174, yy, val, sel ? MC_CYAN : MC_GREEN);
            }
        }
        bool sel_rst = (session->controls_ui.cursor == 8u);
        bool sel_bck = (session->controls_ui.cursor == 9u);
        rm_fb_draw_text(fb, 22, 157, sel_rst ? ">" : " ", MC_GOLD);
        rm_fb_draw_text(fb, 34, 157, "RESET DEFAULTS", sel_rst ? MC_YELLOW : MC_WHITE);
        rm_fb_draw_text(fb, 22, 172, sel_bck ? ">" : " ", MC_GOLD);
        rm_fb_draw_text(fb, 34, 172, "BACK", sel_bck ? MC_YELLOW : MC_WHITE);
    } else if (session->screen == RM_SCREEN_SELECT_PILOT) {
        const RmPilotSpec *p = &session->pilots[session->selected_pilot_idx];
        const RmBikeSpec *b = &session->bikes[p->bike_index];

        draw_box(fb, 12, 10, 296, 22, MC_DARK, MC_GOLD);
        rm_fb_draw_text(fb, 20, 17, "SELECT RIDER & BIKE", MC_GOLD);
        char cnt[8];
        fmt_slash(cnt, (uint8_t)(session->selected_pilot_idx + 1u), session->pilot_count);
        rm_fb_draw_text(fb, 266, 17, cnt, MC_CYAN);

        /* Colored #number badge */
        fb->cram[MC_BIKE_PRIM] = p->color_primary;
        draw_box(fb, 14, 40, 34, 24, MC_BIKE_PRIM, MC_WHITE);
        char nbuf[4];
        fmt_num2(nbuf, p->number);
        rm_fb_draw_text(fb, 24, 48, nbuf, MC_WHITE);

        rm_fb_draw_text(fb, 56, 42, p->name, MC_YELLOW);
        rm_fb_draw_text(fb, 56, 54, p->team_name, MC_CYAN);
        rm_fb_draw_text(fb, 180, 54, b->name, MC_WHITE);
        draw_flag_18x12(fb, 285, 42, p->country_code);

        /* Side-view bike showcase */
        draw_box(fb, 14, 72, 136, 98, MC_DARK, MC_BORDER);
        draw_side_motogp(fb, 24, 92, p);

        /* Unitless relative stat bars (longer = better) */
        draw_box(fb, 158, 72, 148, 98, MC_DARK, MC_BORDER);
        draw_stat_bar(fb, 166, 82,  "PILOT", p->skill,         FX_FROM_MILLI(450), FX_FROM_INT(1),    MC_GOLD);
        draw_stat_bar(fb, 166, 96,  "SPEED", b->top_speed_kmh, FX_FROM_INT(315),   FX_FROM_INT(360),  MC_CYAN);
        draw_stat_bar(fb, 166, 110, "ACCEL", b->accel,         FX_FROM_MILLI(750), FX_FROM_MILLI(1080), MC_GREEN);
        draw_stat_bar(fb, 166, 124, "BRAKE", b->braking,       FX_FROM_MILLI(800), FX_FROM_MILLI(1080), MC_YELLOW);
        draw_stat_bar(fb, 166, 138, "GRIP ", b->grip,          FX_FROM_MILLI(750), FX_FROM_MILLI(1100), MC_RED);
        draw_stat_bar(fb, 166, 152, "ENDUR", b->endurance_max, FX_FROM_INT(84),    FX_FROM_INT(106),  MC_WHITE);
    } else if (session->screen == RM_SCREEN_SELECT_TRACK) {
        const RmTrack *tr = &session->track;

        draw_box(fb, 12, 10, 296, 22, MC_DARK, MC_GOLD);
        rm_fb_draw_text(fb, 20, 17, "SELECT GRAND PRIX", MC_GOLD);
        char cnt[8];
        fmt_slash(cnt, (uint8_t)(session->selected_track_idx + 1u), session->track_count);
        rm_fb_draw_text(fb, 266, 17, cnt, MC_CYAN);

        /* Left panel: GP Info + Flag + Record */
        draw_box(fb, 14, 40, 170, 136, MC_DARK, MC_BORDER);
        draw_flag_18x12(fb, 24, 50, tr->country_code);
        rm_fb_draw_text(fb, 50, 52, tr->gp_name, MC_GOLD);
        char cname[27];
        rm_strncpy(cname, tr->name, sizeof(cname));
        rm_fb_draw_text(fb, 22, 72, cname, MC_WHITE);

        char len_str[16] = "LEN 4.42 KM";
        uint16_t lm = tr->real_length_m ? tr->real_length_m : (uint16_t)FX_TO_INT(tr->total_length_m);
        len_str[4] = (char)('0' + (lm / 1000u) % 10u);
        len_str[6] = (char)('0' + (lm / 100u) % 10u);
        len_str[7] = (char)('0' + (lm / 10u) % 10u);
        rm_fb_draw_text(fb, 22, 96, len_str, MC_CYAN);

        char rec_str[20] = "REC ";
        rm_format_lap_time_ms(session->track_records_ms[session->selected_track_idx], &rec_str[4], 12u);
        rm_fb_draw_text(fb, 22, 114, rec_str, MC_YELLOW);

        bool sel0 = (session->menu_cursor == 0u);
        bool sel1 = (session->menu_cursor == 1u);
        rm_fb_draw_text(fb, 20, 134, sel0 ? ">" : " ", MC_GOLD);
        rm_fb_draw_text(fb, 28, 134, "CIRCUIT", sel0 ? MC_YELLOW : MC_WHITE);
        rm_fb_draw_text(fb, 96, 134, "< L/R >", sel0 ? MC_CYAN : MC_BORDER);

        char wval[14] = "< ";
        rm_strncpy(&wval[2], weather_label(session->quick_weather), 7u);
        size_t wl = rm_strlen(wval);
        wval[wl++] = ' ';
        wval[wl++] = '>';
        wval[wl] = '\0';
        rm_fb_draw_text(fb, 20, 152, sel1 ? ">" : " ", MC_GOLD);
        rm_fb_draw_text(fb, 28, 152, "WEATHER", sel1 ? MC_YELLOW : MC_WHITE);
        rm_fb_draw_text(fb, 78, 152, wval, sel1 ? MC_CYAN : weather_color(session->quick_weather));
        draw_weather_icon(fb, 162, 150, session->quick_weather);

        /* Right panel: Large 2x-scaled live circuit schematic from minimap_pts */
        draw_box(fb, 192, 40, 114, 136, MC_DARK, MC_BORDER);
        int32_t sx = 200;
        int32_t sy = 64;
        for (uint16_t i = 0; i < tr->seg_count; ++i) {
            uint16_t next = (uint16_t)((i + 1u) % tr->seg_count);
            rm_fb_draw_line_2px(fb,
                                sx + tr->minimap_pts[i].x * 2,
                                sy + tr->minimap_pts[i].y * 2,
                                sx + tr->minimap_pts[next].x * 2,
                                sy + tr->minimap_pts[next].y * 2,
                                MC_WHITE);
        }
        rm_fb_fill_rect(fb,
                        sx + tr->minimap_pts[0].x * 2 - 2,
                        sy + tr->minimap_pts[0].y * 2 - 2,
                        5, 5, MC_CYAN);
    } else if (session->screen == RM_SCREEN_RESULTS) {
        draw_box(fb, 10, 8, 300, 22, MC_DARK, MC_GOLD);
        rm_fb_draw_text(fb, 18, 15, "RACE RESULTS", MC_GOLD);
        rm_fb_draw_text(fb, 118, 15, session->track.gp_name, MC_CYAN);

        draw_box(fb, 10, 34, 300, 154, MC_DARK, MC_BORDER);
        rm_fb_draw_text(fb, 18, 40, "POS  # RIDER", MC_CYAN);
        rm_fb_draw_text(fb, 240, 40, "TIME/GAP", MC_CYAN);
        rm_fb_fill_rect(fb, 12, 50, 296, 1, MC_BORDER);

        /* Find winner finish_frames (pos == 1) */
        uint32_t win_frames = session->race_frames;
        for (uint8_t i = 0u; i < session->rider_count; ++i) {
            if (session->riders[i].race_pos == 1u && session->riders[i].finish_frames > 0u) {
                win_frames = session->riders[i].finish_frames;
                break;
            }
        }

        uint8_t scroll = session->menu_cursor;
        uint8_t vis = 0u;
        for (uint8_t pos = (uint8_t)(1u + scroll); pos <= session->rider_count && vis < 10u; ++pos, ++vis) {
            const RmRiderState *r = NULL;
            for (uint8_t i = 0u; i < session->rider_count; ++i) {
                if (session->riders[i].race_pos == pos) {
                    r = &session->riders[i];
                    break;
                }
            }
            if (r == NULL) continue;
            const RmPilotSpec *p = &session->pilots[r->pilot_idx];
            int32_t yy = 54 + (int32_t)vis * 13;
            uint8_t row_col = r->is_player ? MC_GREEN : ((pos <= 3u) ? MC_GOLD : MC_WHITE);

            char pbuf[4];
            fmt_num2(pbuf, pos);
            rm_fb_draw_text(fb, 20, yy, pbuf, row_col);

            char nbuf[4];
            fmt_num2(nbuf, p->number);
            rm_fb_draw_text(fb, 46, yy, nbuf, MC_CYAN);

            char rname[16];
            rm_strncpy(rname, p->name, sizeof(rname));
            rm_fb_draw_text(fb, 66, yy, rname, row_col);

            char tbuf[14];
            if (r->status == RM_RIDER_RETIRED) {
                rm_strncpy(tbuf, "DNF", sizeof(tbuf));
                rm_fb_draw_text(fb, 240, yy, tbuf, MC_RED);
            } else if (pos == 1u) {
                fmt_time_ms(tbuf, win_frames);
                rm_fb_draw_text(fb, 240, yy, tbuf, r->is_player ? MC_GREEN : MC_GOLD);
            } else {
                uint32_t df = (r->finish_frames >= win_frames) ? (r->finish_frames - win_frames) : 0u;
                uint32_t gap_h = (df * 100u) / 60u;
                if (gap_h > 9999u) gap_h = 9999u;
                uint32_t gs = gap_h / 100u;
                uint32_t gc = gap_h % 100u;
                tbuf[0] = '+';
                tbuf[1] = (gs >= 10u) ? (char)('0' + (gs / 10u) % 10u) : ' ';
                tbuf[2] = (char)('0' + (gs % 10u));
                tbuf[3] = '.';
                tbuf[4] = (char)('0' + (gc / 10u));
                tbuf[5] = (char)('0' + (gc % 10u));
                tbuf[6] = 'S';
                tbuf[7] = '\0';
                rm_fb_draw_text(fb, 240, yy, tbuf, row_col);
            }
        }
    } else if (session->screen == RM_SCREEN_CIRCUIT_INFO) {
        const RmTrack *tr = &session->track;
        draw_box(fb, 12, 8, 296, 22, MC_DARK, MC_GOLD);
        rm_fb_draw_text(fb, 20, 15,
                        session->career.active ? "CAREER ROUND" : "CHAMPIONSHIP ROUND",
                        MC_GOLD);
        char rcnt[8];
        fmt_slash(rcnt, (uint8_t)(session->champ.round_index + 1u), session->champ.total_rounds);
        rm_fb_draw_text(fb, 266, 15, rcnt, MC_CYAN);

        draw_box(fb, 12, 36, 174, 114, MC_DARK, MC_BORDER);
        draw_flag_18x12(fb, 20, 44, tr->country_code);
        rm_fb_draw_text(fb, 46, 46, tr->gp_name, MC_GOLD);
        char cname[27];
        rm_strncpy(cname, tr->name, sizeof(cname));
        rm_fb_draw_text(fb, 20, 66, cname, MC_WHITE);

        char len_str[16] = "LEN 4.42 KM";
        uint16_t lm = tr->real_length_m ? tr->real_length_m : (uint16_t)FX_TO_INT(tr->total_length_m);
        len_str[4] = (char)('0' + (lm / 1000u) % 10u);
        len_str[6] = (char)('0' + (lm / 100u) % 10u);
        len_str[7] = (char)('0' + (lm / 10u) % 10u);
        rm_fb_draw_text(fb, 20, 84, len_str, MC_CYAN);

        char rec_str[20] = "REC ";
        rm_format_lap_time_ms(session->track_records_ms[session->selected_track_idx], &rec_str[4], 12u);
        rm_fb_draw_text(fb, 20, 100, rec_str, MC_YELLOW);

        draw_weather_icon(fb, 20, 118, session->weather);
        char wstr[20] = "WEATHER: ";
        rm_strncpy(&wstr[9], weather_label(session->weather), 8u);
        rm_fb_draw_text(fb, 36, 120, wstr, weather_color(session->weather));

        /* Right panel: large 2x circuit schematic */
        draw_box(fb, 192, 36, 116, 114, MC_DARK, MC_BORDER);
        int32_t sx = 202;
        int32_t sy = 50;
        for (uint16_t i = 0; i < tr->seg_count; ++i) {
            uint16_t next = (uint16_t)((i + 1u) % tr->seg_count);
            rm_fb_draw_line_2px(fb,
                                sx + tr->minimap_pts[i].x * 2,
                                sy + tr->minimap_pts[i].y * 2,
                                sx + tr->minimap_pts[next].x * 2,
                                sy + tr->minimap_pts[next].y * 2,
                                MC_WHITE);
        }
        rm_fb_fill_rect(fb,
                        sx + tr->minimap_pts[0].x * 2 - 2,
                        sy + tr->minimap_pts[0].y * 2 - 2,
                        5, 5, MC_CYAN);

        draw_box(fb, 12, 153, 296, 65, MC_DARK, session->practice_pick_open ? MC_GOLD : MC_BORDER);
        if (session->practice_pick_open) {
            uint8_t plaps = (session->practice_laps >= 1u && session->practice_laps <= 10u) ? session->practice_laps : 3u;
            char lap_sel_str[12];
            if (plaps == 1u) {
                rm_strncpy(lap_sel_str, "<  1 LAP  >", sizeof(lap_sel_str));
            } else if (plaps == 10u) {
                rm_strncpy(lap_sel_str, "< 10 LAPS >", sizeof(lap_sel_str));
            } else {
                rm_strncpy(lap_sel_str, "<  X LAPS >", sizeof(lap_sel_str));
                lap_sel_str[3] = (char)('0' + plaps);
            }
            rm_fb_draw_text(fb, 28, 166, "PRACTICE LAPS:", MC_GOLD);
            rm_fb_draw_text(fb, 124, 166, lap_sel_str, MC_CYAN);
            rm_fb_draw_text(fb, 28, 188, "> START PRACTICE", MC_YELLOW);
        } else {
            bool c0 = (session->menu_cursor == 0u);
            bool c1 = (session->menu_cursor == 1u);
            bool c2 = (session->menu_cursor == 2u);
            bool c3 = (session->menu_cursor == 3u);
            const char *st_lbl = session->career.active ? "CAREER STATUS" : "CHAMPIONSHIP STATUS";
            char st_line[28] = "  ";
            rm_strncpy(&st_line[2], st_lbl, 25u);
            if (c0) st_line[0] = '>';
            rm_fb_draw_text(fb, 28, 159, st_line, c0 ? MC_YELLOW : MC_WHITE);
            rm_fb_draw_text(fb, 28, 174, c1 ? "> PRACTICE LAPS" : "  PRACTICE LAPS", c1 ? MC_YELLOW : MC_WHITE);
            rm_fb_draw_text(fb, 28, 189, c2 ? "> START QUALIFYING" : "  START QUALIFYING", c2 ? MC_YELLOW : MC_WHITE);
            rm_fb_draw_text(fb, 28, 204, c3 ? "> SAVE & EXIT TO MENU" : "  SAVE & EXIT TO MENU", c3 ? MC_YELLOW : MC_WHITE);
        }
    } else if (session->screen == RM_SCREEN_CAREER_STATUS) {
        const RmPilotSpec *pp = &session->pilots[session->selected_pilot_idx];
        const RmBikeSpec *pb = &session->bikes[pp->bike_index];
        uint8_t order[RM_MAX_PILOTS];
        sort_champ_standings(session, order);

        uint8_t ply_rank = 0u;
        for (uint8_t i = 0u; i < session->pilot_count; ++i) {
            if (order[i] == session->selected_pilot_idx) {
                ply_rank = i;
                break;
            }
        }

        draw_box(fb, 10, 8, 300, 22, MC_DARK, MC_GOLD);
        rm_fb_draw_text(fb, 18, 15,
                        session->career.active ? "CAREER STATUS" : "CHAMPIONSHIP STATUS",
                        MC_GOLD);
        {
            char rcnt[16] = "ROUND ";
            uint8_t k = 6u;
            uint8_t cur_r = (uint8_t)(session->champ.round_index + 1u);
            uint8_t tot_r = session->champ.total_rounds;
            if (cur_r >= 10u) rcnt[k++] = (char)('0' + (cur_r / 10u) % 10u);
            rcnt[k++] = (char)('0' + (cur_r % 10u));
            rcnt[k++] = '/';
            if (tot_r >= 10u) rcnt[k++] = (char)('0' + (tot_r / 10u) % 10u);
            rcnt[k++] = (char)('0' + (tot_r % 10u));
            rcnt[k] = '\0';
            rm_fb_draw_text(fb, 302 - (int32_t)k * 6, 15, rcnt, MC_CYAN);
        }

        /* Top-left: Big Number (left) + Pilot, Team, Bike (right) + Side-view bike */
        draw_box(fb, 10, 34, 152, 104, MC_DARK, MC_BORDER);
        fb->cram[MC_BIKE_PRIM] = pp->color_primary;
        fb->cram[MC_BIKE_SEC1] = pp->color_sec1;
        {
            char num_str[4];
            uint8_t nk = 0u;
            if (pp->number >= 10u) num_str[nk++] = (char)('0' + (pp->number / 10u) % 10u);
            num_str[nk++] = (char)('0' + (pp->number % 10u));
            num_str[nk] = '\0';
            int32_t nx = (pp->number >= 10u) ? 16 : 25;
            int32_t ny = 44;
            rm_fb_draw_text_scaled(fb, nx + 2, ny + 2, num_str, MC_BIKE_SEC1, 3);
            rm_fb_draw_text_scaled(fb, nx, ny, num_str, MC_BIKE_PRIM, 3);
        }
        {
            const char *card_strs[3] = { pp->name, pp->team_name, pb->name };
            const uint8_t card_cols[3] = { MC_YELLOW, MC_GREEN, MC_WHITE };
            const int32_t card_ys[3] = { 40, 52, 64 };
            for (int32_t ci = 0; ci < 3; ++ci) {
                char tmp[17];
                rm_strncpy(tmp, card_strs[ci], sizeof(tmp));
                int32_t cols = 0;
                for (int32_t k = 0; tmp[k] != '\0'; ++k) {
                    if (((uint8_t)tmp[k] & 0xC0u) != 0x80u) {
                        cols++;
                    }
                }
                int32_t tx = 156 - cols * 6;
                if (tx < 56) tx = 56;
                rm_fb_draw_text(fb, tx, card_ys[ci], tmp, card_cols[ci]);
            }
        }
        draw_side_motogp(fb, 28, 76, pp);

        /* Top-right: Championship Standings Window around player */
        draw_box(fb, 166, 34, 144, 104, MC_DARK, MC_BORDER);
        rm_fb_draw_text(fb, 172, 40, "STANDINGS", MC_CYAN);
        rm_fb_fill_rect(fb, 168, 50, 140, 1, MC_BORDER);

        uint8_t win_start = 0u;
        if (session->pilot_count > 5u) {
            if (ply_rank >= 2u) {
                win_start = (uint8_t)(ply_rank - 2u);
            }
            if ((uint8_t)(win_start + 5u) > session->pilot_count) {
                win_start = (uint8_t)(session->pilot_count - 5u);
            }
        }
        uint8_t vis_rows = 0u;
        for (uint8_t pos = win_start; pos < session->pilot_count && vis_rows < 5u; ++pos, ++vis_rows) {
            uint8_t pidx = order[pos];
            const RmPilotSpec *rp = &session->pilots[pidx];
            bool is_ply = (pidx == session->selected_pilot_idx);
            int32_t yy = 56 + (int32_t)vis_rows * 15;
            uint8_t rcol = is_ply ? MC_GREEN : ((pos < 3u) ? MC_GOLD : MC_WHITE);

            char pbuf[4];
            fmt_num2(pbuf, (uint8_t)(pos + 1u));
            rm_fb_draw_text(fb, 172, yy, pbuf, rcol);

            char rname[12];
            rm_strncpy(rname, rp->name, sizeof(rname));
            rm_fb_draw_text(fb, 190, yy, rname, rcol);

            uint16_t pts = session->champ.points[pidx];
            char pt_str[4];
            pt_str[0] = (pts >= 100u) ? (char)('0' + (pts / 100u) % 10u) : ' ';
            pt_str[1] = (pts >= 10u) ? (char)('0' + (pts / 10u) % 10u) : ' ';
            pt_str[2] = (char)('0' + (pts % 10u));
            pt_str[3] = '\0';
            rm_fb_draw_text(fb, 286, yy, pt_str, rcol);
        }

        /* Bottom panel: Rivalries (Career) or Season Summary (Championship) */
        draw_box(fb, 10, 142, 300, 72, MC_DARK, MC_BORDER);
        if (session->career.active) {
            rm_fb_draw_text(fb, 18, 148, "ACTIVE RIVALRIES", MC_GOLD);
            if (session->career.championships_won > 0u) {
                char tstr[12] = "TITLES: 0";
                tstr[8] = (char)('0' + (session->career.championships_won % 10u));
                rm_fb_draw_text(fb, 240, 148, tstr, MC_CYAN);
            }
            rm_fb_fill_rect(fb, 12, 158, 296, 1, MC_BORDER);

            uint8_t r_shown = 0u;
            if (session->rivalry.challenge_active && session->rivalry.rival_pilot_id < session->pilot_count) {
                uint8_t rid = session->rivalry.rival_pilot_id;
                const RmPilotSpec *rp = &session->pilots[rid];
                int32_t yy = 164;
                rm_fb_draw_text(fb, 18, yy, session->career.super_rival_active ? "SUPER:" : "DUEL :", MC_CYAN);
                char rname[14];
                rm_strncpy(rname, rp->name, sizeof(rname));
                rm_fb_draw_text(fb, 60, yy, rname, MC_YELLOW);
                char tname[14];
                rm_strncpy(tname, rp->team_name, sizeof(tname));
                rm_fb_draw_text(fb, 150, yy, tname, MC_WHITE);
                char wl[6] = "W0-L0";
                wl[1] = (char)('0' + (session->rivalry.wins % 10u));
                wl[4] = (char)('0' + (session->rivalry.losses % 10u));
                rm_fb_draw_text(fb, 266, yy, wl, (session->rivalry.wins >= session->rivalry.losses) ? MC_GREEN : MC_RED);
                r_shown++;
            }
            for (uint8_t p = 0u; p < session->pilot_count && r_shown < 3u; ++p) {
                if (p == session->selected_pilot_idx) continue;
                if (session->rivalry.challenge_active && p == session->rivalry.rival_pilot_id) continue;
                uint8_t pw = session->rivalry.pilot_wins[p];
                uint8_t pl = session->rivalry.pilot_losses[p];
                if (pw == 0u && pl == 0u) continue;
                int32_t yy = 164 + (int32_t)r_shown * 15;
                const RmPilotSpec *rp = &session->pilots[p];
                rm_fb_draw_text(fb, 18, yy, "RIVAL:", MC_BORDER);
                char rname[14];
                rm_strncpy(rname, rp->name, sizeof(rname));
                rm_fb_draw_text(fb, 60, yy, rname, MC_WHITE);
                char tname[14];
                rm_strncpy(tname, rp->team_name, sizeof(tname));
                rm_fb_draw_text(fb, 150, yy, tname, MC_BORDER);
                char wl[6] = "W0-L0";
                wl[1] = (char)('0' + (pw % 10u));
                wl[4] = (char)('0' + (pl % 10u));
                rm_fb_draw_text(fb, 266, yy, wl, (pw >= pl) ? MC_GREEN : MC_RED);
                r_shown++;
            }
            if (r_shown == 0u) {
                rm_fb_draw_text(fb, 18, 174, "NO ACTIVE RIVALRIES", MC_BORDER);
            }
        } else {
            rm_fb_draw_text(fb, 18, 148, "SEASON SUMMARY", MC_GOLD);
            rm_fb_fill_rect(fb, 12, 158, 296, 1, MC_BORDER);
            uint16_t my_pts = session->champ.points[session->selected_pilot_idx];
            uint8_t my_wins = session->champ.wins[session->selected_pilot_idx];
            uint16_t lead_pts = session->champ.points[order[0]];
            uint16_t gap_pts = (lead_pts > my_pts) ? (uint16_t)(lead_pts - my_pts) : 0u;

            char s1[24] = "POINTS: 000   WINS: 00";
            s1[8]  = (my_pts >= 100u) ? (char)('0' + (my_pts / 100u) % 10u) : ' ';
            s1[9]  = (my_pts >= 10u) ? (char)('0' + (my_pts / 10u) % 10u) : ' ';
            s1[10] = (char)('0' + (my_pts % 10u));
            s1[20] = (my_wins >= 10u) ? (char)('0' + (my_wins / 10u) % 10u) : ' ';
            s1[21] = (char)('0' + (my_wins % 10u));
            rm_fb_draw_text(fb, 18, 168, s1, MC_WHITE);

            if (ply_rank == 0u) {
                rm_fb_draw_text(fb, 18, 186, "CHAMPIONSHIP LEADER!", MC_GREEN);
            } else {
                char s2[24] = "GAP TO LEADER: -000 PTS";
                s2[16] = (gap_pts >= 100u) ? (char)('0' + (gap_pts / 100u) % 10u) : ' ';
                s2[17] = (gap_pts >= 10u) ? (char)('0' + (gap_pts / 10u) % 10u) : ' ';
                s2[18] = (char)('0' + (gap_pts % 10u));
                rm_fb_draw_text(fb, 18, 186, s2, MC_YELLOW);
            }
        }
    } else if (session->screen == RM_SCREEN_QUAL_RESULTS) {
        draw_box(fb, 10, 8, 300, 22, MC_DARK, MC_GOLD);
        rm_fb_draw_text(fb, 18, 15, "STARTING GRID", MC_GOLD);
        rm_fb_draw_text(fb, 128, 15, session->track.gp_name, MC_CYAN);

        draw_box(fb, 10, 34, 300, 154, MC_DARK, MC_BORDER);
        rm_fb_draw_text(fb, 18, 40, "GRD  # RIDER", MC_CYAN);
        rm_fb_draw_text(fb, 236, 40, "LAP TIME", MC_CYAN);
        rm_fb_fill_rect(fb, 12, 50, 296, 1, MC_BORDER);

        uint8_t scroll = session->menu_cursor;
        uint8_t vis = 0u;
        for (uint8_t pos = scroll; pos < session->champ.grid_count && vis < 10u; ++pos, ++vis) {
            uint8_t pidx = session->champ.grid_pilot_order[pos];
            const RmPilotSpec *p = &session->pilots[pidx];
            bool is_ply = (pidx == session->selected_pilot_idx);
            int32_t yy = 54 + (int32_t)vis * 13;
            uint8_t row_col = is_ply ? MC_GREEN : ((pos < 3u) ? MC_GOLD : MC_WHITE);

            char pbuf[4];
            fmt_num2(pbuf, (uint8_t)(pos + 1u));
            rm_fb_draw_text(fb, 20, yy, pbuf, row_col);

            char nbuf[4];
            fmt_num2(nbuf, p->number);
            rm_fb_draw_text(fb, 46, yy, nbuf, MC_CYAN);

            char rname[16];
            rm_strncpy(rname, p->name, sizeof(rname));
            rm_fb_draw_text(fb, 66, yy, rname, row_col);

            uint32_t qt = session->champ.qual_times_ms[pos];
            if (qt == 0xFFFFFFFFu) {
                rm_fb_draw_text(fb, 236, yy, "DNF", MC_RED);
            } else {
                char tbuf[12];
                fmt_time_ms_val(tbuf, qt);
                rm_fb_draw_text(fb, 236, yy, tbuf, row_col);
            }
        }
    } else if (session->screen == RM_SCREEN_RIVAL_SELECT) {
        draw_box(fb, 12, 10, 296, 22, MC_DARK, MC_GOLD);
        rm_fb_draw_text(fb, 24, 17, "RIVALRY CHALLENGE", MC_GOLD);

        if (session->rivalry.confirm_pending) {
            const RmPilotSpec *riv = &session->pilots[session->rivalry.confirm_pilot_id];
            uint8_t pw = session->rivalry.pilot_wins[session->rivalry.confirm_pilot_id];
            uint8_t pl = session->rivalry.pilot_losses[session->rivalry.confirm_pilot_id];
            draw_box(fb, 20, 42, 280, 134, MC_DARK, MC_GOLD);
            rm_fb_draw_text(fb, 34, 54, "PREVIOUS RIVALRY FOUND!", MC_CYAN);
            rm_fb_draw_text(fb, 34, 72, riv->name, MC_YELLOW);
            rm_fb_draw_text(fb, 34, 86, riv->team_name, MC_WHITE);
            char hstr[28] = "YOU WON 0 - LOST 0 VS HIM";
            hstr[8] = (char)('0' + (pw % 10u));
            hstr[17] = (char)('0' + (pl % 10u));
            rm_fb_draw_text(fb, 34, 104, hstr, (pw >= pl) ? MC_GREEN : MC_RED);
            rm_fb_draw_text(fb, 34, 124, "CONTINUE THIS RIVALRY?", MC_WHITE);

            bool c0 = (session->rivalry.confirm_cursor == 0u);
            bool c1 = (session->rivalry.confirm_cursor == 1u);
            rm_fb_draw_text(fb, 46, 144, c0 ? "> YES, CHALLENGE" : "  YES, CHALLENGE", c0 ? MC_YELLOW : MC_WHITE);
            rm_fb_draw_text(fb, 46, 158, c1 ? "> BACK TO LIST" : "  BACK TO LIST", c1 ? MC_YELLOW : MC_WHITE);
        } else if (session->rivalry.challenge_active) {
            const RmPilotSpec *riv = &session->pilots[session->rivalry.rival_pilot_id];
            draw_box(fb, 20, 44, 280, 128, MC_DARK, MC_BORDER);
            if (session->rivalry.player_is_defender) {
                if (session->rivalry_is_pride) {
                    rm_fb_draw_text(fb, 34, 58, "PRIDE CHALLENGE!", MC_GOLD);
                    rm_fb_draw_text(fb, 34, 76, riv->name, MC_YELLOW);
                    rm_fb_draw_text(fb, 34, 92, riv->team_name, MC_CYAN);
                    rm_fb_draw_text(fb, 34, 114, "BEAT HIM 2X FOR PRIDE (NO SWAP)", MC_WHITE);
                } else {
                    rm_fb_draw_text(fb, 34, 58, "INCOMING CHALLENGE!", MC_RED);
                    rm_fb_draw_text(fb, 34, 76, riv->name, MC_YELLOW);
                    rm_fb_draw_text(fb, 34, 92, riv->team_name, MC_CYAN);
                    rm_fb_draw_text(fb, 34, 114, "BEAT HIM 2X TO DEFEND YOUR SEAT", MC_WHITE);
                }
            } else {
                rm_fb_draw_text(fb, 34, 58, "ACTIVE CHALLENGE VS:", MC_CYAN);
                rm_fb_draw_text(fb, 34, 76, riv->name, MC_YELLOW);
                rm_fb_draw_text(fb, 34, 92, riv->team_name, MC_GREEN);
                rm_fb_draw_text(fb, 34, 114, "BEAT HIM 2X TO TAKE HIS BIKE", MC_WHITE);
            }
            char sc[20] = "SCORE: W 0 - L 0";
            sc[9] = (char)('0' + session->rivalry.wins);
            sc[15] = (char)('0' + session->rivalry.losses);
            rm_fb_draw_text(fb, 34, 138, sc, MC_GOLD);
        } else if (session->rival_candidate_count > 0u) {
            draw_box(fb, 12, 38, 296, 148, MC_DARK, MC_BORDER);
            rm_fb_draw_text(fb, 20, 44, "CHALLENGE A RIVAL (2 WINS = SWAP)", MC_CYAN);
            uint8_t total_opts = (uint8_t)(session->rival_candidate_count + 1u);
            uint8_t start = (session->menu_cursor >= 9u) ? (uint8_t)(session->menu_cursor - 8u) : 0u;
            uint8_t vis = 0u;
            for (uint8_t i = start; i < total_opts && vis < 9u; ++i, ++vis) {
                int32_t yy = 60 + (int32_t)vis * 13;
                bool sel = (session->menu_cursor == i);
                rm_fb_draw_text(fb, 18, yy, sel ? ">" : " ", MC_GOLD);
                if (i < session->rival_candidate_count) {
                    uint8_t cid = session->rival_candidates[i];
                    const RmPilotSpec *rp = &session->pilots[cid];
                    rm_fb_draw_text(fb, 28, yy, rp->name, sel ? MC_YELLOW : MC_WHITE);
                    rm_fb_draw_text(fb, 152, yy, rp->team_name, sel ? MC_CYAN : MC_BORDER);
                    uint8_t pw = session->rivalry.pilot_wins[cid];
                    uint8_t pl = session->rivalry.pilot_losses[cid];
                    if (pw > 0u || pl > 0u) {
                        char wl[6];
                        wl[0] = (char)('0' + (pw % 10u));
                        wl[1] = '-';
                        wl[2] = (char)('0' + (pl % 10u));
                        wl[3] = '\0';
                        rm_fb_draw_text(fb, 282, yy, wl, (pw >= pl) ? MC_GREEN : MC_RED);
                    }
                } else {
                    rm_fb_draw_text(fb, 28, yy, "NONE (SKIP CHALLENGE)", sel ? MC_YELLOW : MC_WHITE);
                }
            }
        } else {
            draw_box(fb, 20, 60, 280, 90, MC_DARK, MC_BORDER);
            rm_fb_draw_text(fb, 54, 96, "NO CHALLENGES THIS ROUND", MC_WHITE);
        }
    } else if (session->screen == RM_SCREEN_STANDINGS) {
        draw_box(fb, 10, 8, 300, 22, MC_DARK, MC_GOLD);
        rm_fb_draw_text(fb, 18, 15, "CHAMPIONSHIP STANDINGS", MC_GOLD);
        char rcnt[8];
        fmt_slash(rcnt, (uint8_t)(session->champ.round_index + 1u), session->champ.total_rounds);
        rm_fb_draw_text(fb, 266, 15, rcnt, MC_CYAN);

        /* Sort pilot indices by points desc, wins desc */
        uint8_t order[RM_MAX_PILOTS];
        sort_champ_standings(session, order);

        draw_box(fb, 10, 34, 300, 154, MC_DARK, MC_BORDER);
        rm_fb_draw_text(fb, 18, 40, "POS  # RIDER", MC_CYAN);
        rm_fb_draw_text(fb, 226, 40, "PTS (+RN)", MC_CYAN);
        rm_fb_fill_rect(fb, 12, 50, 296, 1, MC_BORDER);

        uint8_t scroll = session->menu_cursor;
        uint8_t vis = 0u;
        for (uint8_t pos = scroll; pos < session->pilot_count && vis < 10u; ++pos, ++vis) {
            uint8_t pidx = order[pos];
            const RmPilotSpec *p = &session->pilots[pidx];
            bool is_ply = (pidx == session->selected_pilot_idx);
            int32_t yy = 54 + (int32_t)vis * 13;
            uint8_t row_col = is_ply ? MC_GREEN : ((pos < 3u) ? MC_GOLD : MC_WHITE);

            char pbuf[4];
            fmt_num2(pbuf, (uint8_t)(pos + 1u));
            rm_fb_draw_text(fb, 20, yy, pbuf, row_col);

            char nbuf[4];
            fmt_num2(nbuf, p->number);
            rm_fb_draw_text(fb, 46, yy, nbuf, MC_CYAN);

            char rname[16];
            rm_strncpy(rname, p->name, sizeof(rname));
            rm_fb_draw_text(fb, 66, yy, rname, row_col);

            uint16_t pts = session->champ.points[pidx];
            uint8_t lpts = session->champ.last_race_pts[pidx];
            char pt_str[12];
            pt_str[0] = (pts >= 100u) ? (char)('0' + (pts / 100u) % 10u) : ' ';
            pt_str[1] = (pts >= 10u) ? (char)('0' + (pts / 10u) % 10u) : ' ';
            pt_str[2] = (char)('0' + (pts % 10u));
            pt_str[3] = ' ';
            pt_str[4] = '(';
            pt_str[5] = '+';
            pt_str[6] = (lpts >= 10u) ? (char)('0' + (lpts / 10u) % 10u) : ' ';
            pt_str[7] = (char)('0' + (lpts % 10u));
            pt_str[8] = ')';
            pt_str[9] = '\0';
            rm_fb_draw_text(fb, 228, yy, pt_str, row_col);
        }
    } else if (session->screen == RM_SCREEN_CAREER_EVENT) {
        if (session->career.offer_pending) {
            const RmPilotSpec *riv = &session->pilots[session->career.offer_pilot_id];
            const RmBikeSpec *rb = &session->bikes[riv->bike_index];
            draw_box(fb, 18, 34, 284, 146, MC_DARK, MC_GOLD);
            rm_fb_draw_text(fb, 84, 44, "CHALLENGE WON!", MC_GOLD);
            rm_fb_draw_text(fb, 32, 64, "TEAM OFFER FROM:", MC_WHITE);
            rm_fb_draw_text(fb, 32, 78, riv->team_name, MC_CYAN);
            rm_fb_draw_text(fb, 32, 92, rb->name, MC_GREEN);

            bool c0 = (session->career.offer_cursor == 0u);
            bool c1 = (session->career.offer_cursor == 1u);
            rm_fb_draw_text(fb, 32, 122, c0 ? "> ACCEPT (JOIN NEW TEAM)" : "  ACCEPT (JOIN NEW TEAM)", c0 ? MC_YELLOW : MC_WHITE);
            rm_fb_draw_text(fb, 32, 140, c1 ? "> DECLINE (STAY IN TEAM)" : "  DECLINE (STAY IN TEAM)", c1 ? MC_YELLOW : MC_WHITE);
        } else {
            draw_box(fb, 20, 44, 280, 120, MC_DARK, (session->career.event_kind == 4u || session->career.event_kind == 2u) ? MC_RED : MC_GOLD);
            rm_fb_draw_text(fb, 94, 56, "CAREER UPDATE", MC_GOLD);
            rm_fb_draw_text(fb, 34, 82, session->career.event_lines[0], MC_YELLOW);
            rm_fb_draw_text(fb, 34, 100, session->career.event_lines[1], MC_WHITE);
            rm_fb_draw_text(fb, 34, 118, session->career.event_lines[2], MC_CYAN);
        }
    } else if (session->screen == RM_SCREEN_CHAMP_END) {
        draw_box(fb, 18, 28, 284, 152, MC_DARK, MC_GOLD);
        if (session->career.active && session->champ_end_is_victory) {
            rm_fb_draw_text(fb, 54, 52, "CAREER MODE VICTORY!", MC_GOLD);
            rm_fb_draw_text(fb, 58, 78, "2X WORLD CHAMPION!", MC_YELLOW);
            rm_fb_draw_text(fb, 46, 104, session->career.player_name, MC_CYAN);
            rm_fb_draw_text(fb, 46, 124, "LEGEND OF RETROMOTO!", MC_GREEN);
        } else if (session->career.active && session->career.super_rival_active && session->career.championships_won == 1u) {
            rm_fb_draw_text(fb, 52, 48, "1ST CHAMPIONSHIP WON!", MC_GOLD);
            rm_fb_draw_text(fb, 34, 76, "NEW CHALLENGER APPEARS:", MC_RED);
            rm_fb_draw_text(fb, 34, 96, "G. CEARA #1 (CEARA WORKS)", MC_YELLOW);
            rm_fb_draw_text(fb, 34, 118, "DEFEND YOUR CROWN IN SEASON 2!", MC_WHITE);
        } else if (session->champ_end_is_victory) {
            rm_fb_draw_text(fb, 76, 56, "WORLD CHAMPION!", MC_GOLD);
            rm_fb_draw_text(fb, 66, 86, session->pilots[session->selected_pilot_idx].name, MC_YELLOW);
            rm_fb_draw_text(fb, 66, 108, session->pilots[session->selected_pilot_idx].team_name, MC_CYAN);
        } else {
            rm_fb_draw_text(fb, 76, 56, "SEASON COMPLETE", MC_GOLD);
            rm_fb_draw_text(fb, 54, 86, "BETTER LUCK NEXT SEASON!", MC_WHITE);
        }
    }
}
