#include "render.h"
#include "game.h"
#include "track.h"
#include "sprites.h"
#include "physics.h"
#include "../../generated/static_sprites.h"

#define RM_DRAW_SEGS 110

/* Palette indices */
enum {
    PAL_SKY_TOP = 0,
    PAL_SKY_MID = 1,
    PAL_SKY_LOW = 2,
    PAL_CLOUD = 3,
    PAL_MTN_FAR = 4,
    PAL_MTN_NEAR = 5,
    PAL_CITY_DARK = 6,
    PAL_CITY_LIT = 7,
    PAL_GRASS_A = 8,
    PAL_GRASS_B = 9,
    PAL_ROAD_A = 10,
    PAL_ROAD_B = 11,
    PAL_KERB_RED = 12,
    PAL_KERB_WHT = 13,
    PAL_KERB_A = 12,
    PAL_KERB_B = 13,
    PAL_LINE_WHT = 14,
    PAL_POST_YLW = 15,

    /* 16..23: Player bike (16 is unused because sprite index 0 is transparent) */
    PAL_PLY_BASE = 16,
    PAL_SKY_2 = 16,

    /* 24..31: VFX (smoke, sparks, warning) + extra sky stops */
    PAL_SMOKE_L = 24,
    PAL_SMOKE_D = 25,
    PAL_SPARK_Y = 26,
    PAL_SPARK_O = 27,
    PAL_WARN_RED = 28,
    PAL_WARN_YLW = 29,
    PAL_SKY_4 = 30,
    PAL_SKY_5 = 31,

    /* 32..43: Rival liveries (4 liveries x 3 colors at 32 + liv*3) */
    PAL_RIV_BASE = 32,
    PAL_SKY_6 = 44,
    PAL_CLOUD_MID = 45,
    PAL_MTN_DEEP = 46,
    PAL_MTN_MID_L = 47,

    /* 48..63: HUD */
    PAL_HUD_BG = 48,
    PAL_HUD_BORDER = 49,
    PAL_HUD_WHITE = 50,
    PAL_HUD_GOLD = 51,
    PAL_HUD_CYAN = 52,
    PAL_HUD_GREEN = 53,
    PAL_HUD_YELLOW = 54,
    PAL_HUD_RED = 55,
    PAL_HUD_DARK = 56,
    PAL_GRAVEL_A = 57,
    PAL_GRAVEL_B = 58,
    PAL_STAND_ROOF = 59,
    PAL_STAND_WALL = 60,
    PAL_KERB_C = 61,
    PAL_CLOUD_SHADE = 62,
    PAL_GRAVEL_L = 63
};

/* Compact 5x7 uppercase + digits + symbols bitmap font */
typedef struct {
    char ch;
    uint8_t rows[7]; /* 5 LSB bits per row, bit 4 = leftmost */
} RmGlyph5x7;

static const RmGlyph5x7 g_font5x7[] = {
    {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}},
    {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
    {'2', {0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F}},
    {'3', {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E}},
    {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}},
    {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
    {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}},
    {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
    {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}},
    {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
    {'A', {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
    {'B', {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}},
    {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}},
    {'D', {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}},
    {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}},
    {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
    {'G', {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}},
    {'H', {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
    {'I', {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}},
    {'J', {0x07, 0x02, 0x02, 0x02, 0x12, 0x12, 0x0C}},
    {'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}},
    {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
    {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}},
    {'N', {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}},
    {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
    {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
    {'Q', {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}},
    {'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}},
    {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}},
    {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
    {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
    {'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}},
    {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}},
    {'X', {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}},
    {'Y', {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}},
    {'Z', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}},
    {' ', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}},
    {'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}},
    {'+', {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}},
    {'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}},
    {':', {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}},
    {'/', {0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10}},
    {'!', {0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04}},
    {'<', {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02}},
    {'>', {0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08}},
    {'^', {0x04, 0x0A, 0x11, 0x00, 0x00, 0x00, 0x00}},
    {'%', {0x19, 0x19, 0x02, 0x04, 0x08, 0x13, 0x13}},
    {'[', {0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E}},
    {']', {0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E}},
    {'&', {0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D}},
    {'~', {0x0E, 0x00, 0x19, 0x1D, 0x17, 0x13, 0x11}} /* Ñ / ñ */
};

static void put_px(RmFramebuffer *fb, int32_t x, int32_t y, uint8_t col) {
    if (x >= 0 && x < RM_SCREEN_W && y >= 0 && y < RM_SCREEN_H) {
        fb->pixels[y * RM_SCREEN_W + x] = col;
    }
}

static void fill_rect(RmFramebuffer *fb, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t col) {
    if (w <= 0 || h <= 0) return;
    int32_t x0 = (x < 0) ? 0 : x;
    int32_t y0 = (y < 0) ? 0 : y;
    int32_t x1 = (x + w > RM_SCREEN_W) ? RM_SCREEN_W : (x + w);
    int32_t y1 = (y + h > RM_SCREEN_H) ? RM_SCREEN_H : (y + h);
    for (int32_t yy = y0; yy < y1; ++yy) {
        uint8_t *row = &fb->pixels[yy * RM_SCREEN_W];
        for (int32_t xx = x0; xx < x1; ++xx) {
            row[xx] = col;
        }
    }
}

static void draw_hline_span(RmFramebuffer *fb, int32_t y, int32_t x0, int32_t x1, uint8_t col) {
    if (y < 0 || y >= RM_SCREEN_H) return;
    if (x0 > x1) {
        int32_t t = x0;
        x0 = x1;
        x1 = t;
    }
    if (x1 < 0 || x0 >= RM_SCREEN_W) return;
    if (x0 < 0) x0 = 0;
    if (x1 >= RM_SCREEN_W) x1 = RM_SCREEN_W - 1;
    uint8_t *row = &fb->pixels[y * RM_SCREEN_W];
    for (int32_t x = x0; x <= x1; ++x) {
        row[x] = col;
    }
}

static void draw_hline_dither(RmFramebuffer *fb, int32_t y, int32_t x0, int32_t x1, uint8_t col_a, uint8_t col_b) {
    if (y < 0 || y >= RM_SCREEN_H) return;
    if (x0 > x1) {
        int32_t t = x0;
        x0 = x1;
        x1 = t;
    }
    if (x1 < 0 || x0 >= RM_SCREEN_W) return;
    if (x0 < 0) x0 = 0;
    if (x1 >= RM_SCREEN_W) x1 = RM_SCREEN_W - 1;
    uint8_t *row = &fb->pixels[y * RM_SCREEN_W];
    for (int32_t x = x0; x <= x1; ++x) {
        row[x] = (((x + y) & 1) == 0) ? col_a : col_b;
    }
}

static void draw_grass_span(RmFramebuffer *fb, int32_t y, int32_t x0, int32_t x1,
                            uint16_t sidx, uint8_t band) {
    (void)sidx;
    draw_hline_span(fb, y, x0, x1, band ? PAL_GRASS_A : PAL_GRASS_B);
}

static void draw_gravel_span(RmFramebuffer *fb, int32_t y, int32_t x0, int32_t x1,
                             uint16_t sidx, uint8_t band) {
    if (y < 0 || y >= RM_SCREEN_H || x1 < 0 || x0 >= RM_SCREEN_W || x0 > x1) return;
    if (x0 < 0) x0 = 0;
    if (x1 >= RM_SCREEN_W) x1 = RM_SCREEN_W - 1;
    uint8_t base = band ? PAL_GRAVEL_A : PAL_GRAVEL_B;
    uint8_t alt = band ? PAL_GRAVEL_B : PAL_GRAVEL_A;
    uint8_t *row = &fb->pixels[y * RM_SCREEN_W];
    for (int32_t x = x0; x <= x1; ++x) {
        int32_t h = (x * 13 + (int32_t)(sidx >> 1) * 19 + y * 7) & 15;
        uint8_t col = base;
        if (h == 0) col = PAL_GRAVEL_L;
        else if (h == 1 || h == 2) col = alt;
        row[x] = col;
    }
}

static const uint8_t *find_glyph(char ch) {
    if (ch >= 'a' && ch <= 'z') {
        ch = (char)(ch - 'a' + 'A');
    }
    size_t count = sizeof(g_font5x7) / sizeof(g_font5x7[0]);
    for (size_t i = 0; i < count; ++i) {
        if (g_font5x7[i].ch == ch) {
            return g_font5x7[i].rows;
        }
    }
    return g_font5x7[36].rows; /* space */
}

void rm_fb_fill_rect(RmFramebuffer *fb, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t col) {
    fill_rect(fb, x, y, w, h, col);
}

static void draw_text(RmFramebuffer *fb, int32_t x, int32_t y, const char *str, uint8_t col) {
    int32_t cx = x;
    for (int32_t i = 0; str[i] != '\0'; ++i) {
        uint8_t b = (uint8_t)str[i];
        char ch = (char)b;
        if (b == 0xC3u && str[i + 1] != '\0') {
            uint8_t b2 = (uint8_t)str[i + 1];
            i++;
            if (b2 == 0x91u || b2 == 0xB1u) ch = '~';      /* Ñ / ñ */
            else if (b2 == 0x81u || b2 == 0xA1u) ch = 'A'; /* Á / á */
            else if (b2 == 0x89u || b2 == 0xA9u) ch = 'E'; /* É / é */
            else if (b2 == 0x8Du || b2 == 0xADu) ch = 'I'; /* Í / í */
            else if (b2 == 0x93u || b2 == 0xB3u) ch = 'O'; /* Ó / ó */
            else if (b2 == 0x9Au || b2 == 0xBAu) ch = 'U'; /* Ú / ú */
            else ch = ' ';
        }
        const uint8_t *rows = find_glyph(ch);
        for (int32_t r = 0; r < 7; ++r) {
            uint8_t bits = rows[r];
            for (int32_t c = 0; c < 5; ++c) {
                if ((bits & (1u << (4 - c))) != 0u) {
                    put_px(fb, cx + c, y + r, col);
                }
            }
        }
        cx += 6;
    }
}

void rm_fb_draw_text(RmFramebuffer *fb, int32_t x, int32_t y, const char *str, uint8_t col) {
    draw_text(fb, x, y, str, col);
}

static void draw_text_2x(RmFramebuffer *fb, int32_t x, int32_t y, const char *str, uint8_t col) {
    rm_fb_draw_text_scaled(fb, x, y, str, col, 2);
}

void rm_fb_draw_text_scaled(RmFramebuffer *fb, int32_t x, int32_t y, const char *str, uint8_t col, int32_t scale) {
    if (scale < 1) return;
    int32_t cx = x;
    for (int32_t i = 0; str[i] != '\0'; ++i) {
        const uint8_t *rows = find_glyph(str[i]);
        for (int32_t r = 0; r < 7; ++r) {
            uint8_t bits = rows[r];
            for (int32_t c = 0; c < 5; ++c) {
                if ((bits & (1u << (4 - c))) != 0u) {
                    fill_rect(fb, cx + c * scale, y + r * scale, scale, scale, col);
                }
            }
        }
        cx += 6 * scale;
    }
}

static void format_uint(char *buf, int32_t val, int32_t min_digits) {
    char tmp[16];
    int32_t n = 0;
    if (val < 0) val = 0;
    do {
        tmp[n++] = (char)('0' + (val % 10));
        val /= 10;
    } while (val > 0 && n < 15);
    while (n < min_digits && n < 15) {
        tmp[n++] = '0';
    }
    for (int32_t i = 0; i < n; ++i) {
        buf[i] = tmp[n - 1 - i];
    }
    buf[n] = '\0';
}

static void format_time_ms_val(char *buf, uint32_t total_ms) {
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

static void format_time_ms(char *buf, uint32_t frames) {
    uint32_t total_ms = (frames * 1000u + 30u) / 60u;
    format_time_ms_val(buf, total_ms);
}

static void format_delta_ms(char *buf, int32_t delta_ms) {
    char sign = '+';
    uint32_t abs_ms;
    if (delta_ms < 0) {
        sign = '-';
        abs_ms = (uint32_t)(-delta_ms);
    } else {
        abs_ms = (uint32_t)delta_ms;
    }
    if (abs_ms > 99999u) abs_ms = 99999u;
    uint32_t secs = abs_ms / 1000u;
    uint32_t ms = abs_ms % 1000u;
    buf[0] = sign;
    if (secs < 10u) {
        buf[1] = (char)('0' + secs);
        buf[2] = '.';
        buf[3] = (char)('0' + (ms / 100u));
        buf[4] = (char)('0' + ((ms / 10u) % 10u));
        buf[5] = (char)('0' + (ms % 10u));
        buf[6] = '\0';
    } else {
        uint32_t cs = ms / 10u;
        buf[1] = (char)('0' + ((secs / 10u) % 10u));
        buf[2] = (char)('0' + (secs % 10u));
        buf[3] = '.';
        buf[4] = (char)('0' + (cs / 10u));
        buf[5] = (char)('0' + (cs % 10u));
        buf[6] = '\0';
    }
}

static void format_gap_tenths(char *buf, int32_t tenths, char sign_char) {
    if (tenths < 0) tenths = -tenths;
    if (tenths > 9999) tenths = 9999;
    int32_t secs = tenths / 100;
    int32_t frac = tenths % 100;
    buf[0] = sign_char;
    buf[1] = (char)('0' + (secs / 10) % 10);
    buf[2] = (char)('0' + (secs % 10));
    buf[3] = '.';
    buf[4] = (char)('0' + (frac / 10));
    buf[5] = (char)('0' + (frac % 10));
    buf[6] = 'S';
    buf[7] = '\0';
}

void rm_render_init_palette_weather(RmFramebuffer *fb, RmWeather weather) {
    rm_memset(fb->cram, 0, sizeof(fb->cram));

    if (weather == RM_WEATHER_RAIN) {
        fb->cram[PAL_SKY_TOP] = RM_MD_COLOR(1, 1, 2);
        fb->cram[PAL_SKY_MID] = RM_MD_COLOR(2, 2, 2);
        fb->cram[PAL_SKY_2]   = RM_MD_COLOR(2, 2, 3);
        fb->cram[PAL_SKY_LOW] = RM_MD_COLOR(3, 3, 3);
        fb->cram[PAL_SKY_4]   = RM_MD_COLOR(3, 3, 4);
        fb->cram[PAL_SKY_5]   = RM_MD_COLOR(4, 4, 4);
        fb->cram[PAL_SKY_6]   = RM_MD_COLOR(4, 4, 5);
        fb->cram[PAL_CLOUD]   = RM_MD_COLOR(5, 5, 5);
        fb->cram[PAL_CLOUD_MID] = RM_MD_COLOR(4, 4, 5);
        fb->cram[PAL_CLOUD_SHADE] = RM_MD_COLOR(3, 3, 4);
    } else if (weather == RM_WEATHER_CLOUDY) {
        fb->cram[PAL_SKY_TOP] = RM_MD_COLOR(4, 4, 5);
        fb->cram[PAL_SKY_MID] = RM_MD_COLOR(4, 5, 5);
        fb->cram[PAL_SKY_2]   = RM_MD_COLOR(5, 5, 5);
        fb->cram[PAL_SKY_LOW] = RM_MD_COLOR(5, 5, 6);
        fb->cram[PAL_SKY_4]   = RM_MD_COLOR(6, 6, 6);
        fb->cram[PAL_SKY_5]   = RM_MD_COLOR(6, 6, 7);
        fb->cram[PAL_SKY_6]   = RM_MD_COLOR(7, 7, 7);
        fb->cram[PAL_CLOUD]   = RM_MD_COLOR(7, 7, 7);
        fb->cram[PAL_CLOUD_MID] = RM_MD_COLOR(6, 6, 6);
        fb->cram[PAL_CLOUD_SHADE] = RM_MD_COLOR(4, 4, 5);
    } else {
        fb->cram[PAL_SKY_TOP] = RM_MD_COLOR(0, 1, 5);
        fb->cram[PAL_SKY_MID] = RM_MD_COLOR(0, 2, 6);
        fb->cram[PAL_SKY_2]   = RM_MD_COLOR(1, 3, 7);
        fb->cram[PAL_SKY_LOW] = RM_MD_COLOR(2, 5, 7);
        fb->cram[PAL_SKY_4]   = RM_MD_COLOR(4, 6, 7);
        fb->cram[PAL_SKY_5]   = RM_MD_COLOR(5, 7, 7);
        fb->cram[PAL_SKY_6]   = RM_MD_COLOR(7, 7, 6);
        fb->cram[PAL_CLOUD]   = RM_MD_COLOR(7, 7, 7);
        fb->cram[PAL_CLOUD_MID] = RM_MD_COLOR(6, 6, 7);
        fb->cram[PAL_CLOUD_SHADE] = RM_MD_COLOR(5, 6, 7);
    }

    if (weather == RM_WEATHER_RAIN) {
        fb->cram[PAL_MTN_DEEP] = RM_MD_COLOR(1, 2, 2);
        fb->cram[PAL_MTN_FAR] = RM_MD_COLOR(2, 3, 3);
        fb->cram[PAL_MTN_MID_L] = RM_MD_COLOR(2, 3, 2);
        fb->cram[PAL_MTN_NEAR] = RM_MD_COLOR(1, 2, 3);
    } else {
        fb->cram[PAL_MTN_DEEP] = RM_MD_COLOR(2, 2, 4);
        fb->cram[PAL_MTN_FAR] = RM_MD_COLOR(3, 4, 5);
        fb->cram[PAL_MTN_MID_L] = RM_MD_COLOR(2, 4, 3);
        fb->cram[PAL_MTN_NEAR] = RM_MD_COLOR(2, 3, 4);
    }
    fb->cram[PAL_CITY_DARK] = RM_MD_COLOR(1, 1, 2);
    fb->cram[PAL_CITY_LIT] = RM_MD_COLOR(7, 5, 1);

    fb->cram[PAL_GRASS_A] = RM_MD_COLOR(1, 4, 1);
    fb->cram[PAL_GRASS_B] = RM_MD_COLOR(1, 3, 1);
    if (weather == RM_WEATHER_RAIN) {
        fb->cram[PAL_ROAD_A] = RM_MD_COLOR(2, 2, 3);
        fb->cram[PAL_ROAD_B] = RM_MD_COLOR(2, 2, 2);
    } else {
        fb->cram[PAL_ROAD_A] = RM_MD_COLOR(3, 3, 3);
        fb->cram[PAL_ROAD_B] = RM_MD_COLOR(2, 2, 3);
    }
    fb->cram[PAL_KERB_RED] = RM_MD_COLOR(6, 1, 1);
    fb->cram[PAL_KERB_WHT] = RM_MD_COLOR(7, 7, 6);
    fb->cram[PAL_LINE_WHT] = RM_MD_COLOR(6, 6, 6);
    fb->cram[PAL_POST_YLW] = RM_MD_COLOR(7, 6, 0);

    /* Player bike bank (16..23) */
    fb->cram[PAL_PLY_BASE + 1] = RM_MD_COLOR(0, 0, 0);
    fb->cram[PAL_PLY_BASE + 2] = RM_MD_COLOR(2, 2, 2);
    fb->cram[PAL_PLY_BASE + 3] = RM_MD_COLOR(5, 5, 5);
    fb->cram[PAL_PLY_BASE + 4] = RM_MD_COLOR(7, 1, 1);
    fb->cram[PAL_PLY_BASE + 5] = RM_MD_COLOR(5, 0, 0);
    fb->cram[PAL_PLY_BASE + 6] = RM_MD_COLOR(1, 1, 1);
    fb->cram[PAL_PLY_BASE + 7] = RM_MD_COLOR(7, 6, 0);

    /* VFX */
    if (weather == RM_WEATHER_RAIN) {
        fb->cram[PAL_SMOKE_L] = RM_MD_COLOR(6, 7, 7);
        fb->cram[PAL_SMOKE_D] = RM_MD_COLOR(4, 5, 6);
    } else {
        fb->cram[PAL_SMOKE_L] = RM_MD_COLOR(7, 7, 7);
        fb->cram[PAL_SMOKE_D] = RM_MD_COLOR(5, 5, 5);
    }
    fb->cram[PAL_SPARK_Y] = RM_MD_COLOR(7, 7, 1);
    fb->cram[PAL_SPARK_O] = RM_MD_COLOR(7, 3, 0);
    fb->cram[PAL_WARN_RED] = RM_MD_COLOR(7, 0, 0);
    fb->cram[PAL_WARN_YLW] = RM_MD_COLOR(7, 7, 0);

    /* Rival liveries (4 x 3 colors) */
    /* 0: Blue/Gold */
    fb->cram[PAL_RIV_BASE + 0] = RM_MD_COLOR(0, 3, 7);
    fb->cram[PAL_RIV_BASE + 1] = RM_MD_COLOR(0, 2, 5);
    fb->cram[PAL_RIV_BASE + 2] = RM_MD_COLOR(7, 6, 0);
    /* 1: Green/White */
    fb->cram[PAL_RIV_BASE + 3] = RM_MD_COLOR(0, 6, 2);
    fb->cram[PAL_RIV_BASE + 4] = RM_MD_COLOR(0, 4, 1);
    fb->cram[PAL_RIV_BASE + 5] = RM_MD_COLOR(7, 7, 2);
    /* 2: Yellow/Black */
    fb->cram[PAL_RIV_BASE + 6] = RM_MD_COLOR(7, 6, 0);
    fb->cram[PAL_RIV_BASE + 7] = RM_MD_COLOR(5, 4, 0);
    fb->cram[PAL_RIV_BASE + 8] = RM_MD_COLOR(7, 1, 1);
    /* 3: Purple/Cyan */
    fb->cram[PAL_RIV_BASE + 9] = RM_MD_COLOR(5, 1, 7);
    fb->cram[PAL_RIV_BASE + 10] = RM_MD_COLOR(3, 0, 5);
    fb->cram[PAL_RIV_BASE + 11] = RM_MD_COLOR(0, 7, 7);

    /* HUD */
    fb->cram[PAL_HUD_BG] = RM_MD_COLOR(0, 0, 1);
    fb->cram[PAL_HUD_BORDER] = RM_MD_COLOR(4, 4, 5);
    fb->cram[PAL_HUD_WHITE] = RM_MD_COLOR(7, 7, 7);
    fb->cram[PAL_HUD_GOLD] = RM_MD_COLOR(7, 6, 1);
    fb->cram[PAL_HUD_CYAN] = RM_MD_COLOR(1, 7, 7);
    fb->cram[PAL_HUD_GREEN] = RM_MD_COLOR(1, 7, 2);
    fb->cram[PAL_HUD_YELLOW] = RM_MD_COLOR(7, 7, 1);
    fb->cram[PAL_HUD_RED] = RM_MD_COLOR(7, 1, 1);
    fb->cram[PAL_HUD_DARK] = RM_MD_COLOR(2, 2, 2);
    fb->cram[PAL_GRAVEL_A] = RM_MD_COLOR(6, 5, 3);
    fb->cram[PAL_GRAVEL_B] = RM_MD_COLOR(5, 4, 3);
    fb->cram[PAL_STAND_ROOF] = RM_MD_COLOR(6, 6, 7);
    fb->cram[PAL_STAND_WALL] = RM_MD_COLOR(3, 3, 4);
    fb->cram[PAL_KERB_C] = RM_MD_COLOR(7, 7, 6);
    fb->cram[PAL_GRAVEL_L] = RM_MD_COLOR(6, 6, 4);
}

void rm_render_init_palette(RmFramebuffer *fb, RmSurfaceCondition cond) {
    rm_render_init_palette_weather(fb, (cond == RM_SURFACE_WET) ? RM_WEATHER_RAIN : RM_WEATHER_SUNNY);
}

static bool cc_match(const char *a, const char *b) {
    return a[0] == b[0] && a[1] == b[1];
}

void rm_render_apply_track_theme(RmFramebuffer *fb, const RmTrack *track, uint8_t *out_kerb_count) {
    uint8_t kerb_cnt = 2u;
    if (track == NULL || fb == NULL) {
        if (out_kerb_count) *out_kerb_count = kerb_cnt;
        return;
    }

    const char *cc = track->country_code;
    if (cc_match(cc, "ES")) {
        fb->cram[PAL_KERB_A] = RM_MD_COLOR(6, 1, 1);
        fb->cram[PAL_KERB_B] = RM_MD_COLOR(7, 6, 0);
        kerb_cnt = 2u;
    } else if (cc_match(cc, "IT")) {
        fb->cram[PAL_KERB_A] = RM_MD_COLOR(1, 5, 1);
        fb->cram[PAL_KERB_B] = RM_MD_COLOR(7, 7, 6);
        fb->cram[PAL_KERB_C] = RM_MD_COLOR(6, 1, 1);
        kerb_cnt = 3u;
    } else if (cc_match(cc, "FR")) {
        fb->cram[PAL_KERB_A] = RM_MD_COLOR(1, 2, 6);
        fb->cram[PAL_KERB_B] = RM_MD_COLOR(7, 7, 6);
        fb->cram[PAL_KERB_C] = RM_MD_COLOR(6, 1, 1);
        kerb_cnt = 3u;
    } else if (cc_match(cc, "DE")) {
        fb->cram[PAL_KERB_A] = RM_MD_COLOR(1, 1, 1);
        fb->cram[PAL_KERB_B] = RM_MD_COLOR(6, 1, 1);
        fb->cram[PAL_KERB_C] = RM_MD_COLOR(7, 6, 0);
        kerb_cnt = 3u;
    } else if (cc_match(cc, "BR")) {
        fb->cram[PAL_KERB_A] = RM_MD_COLOR(1, 5, 1);
        fb->cram[PAL_KERB_B] = RM_MD_COLOR(7, 6, 0);
        fb->cram[PAL_KERB_C] = RM_MD_COLOR(1, 2, 6);
        kerb_cnt = 3u;
    } else if (cc_match(cc, "TH") || cc_match(cc, "US") || cc_match(cc, "NL") || cc_match(cc, "GB")) {
        fb->cram[PAL_KERB_A] = RM_MD_COLOR(6, 1, 1);
        fb->cram[PAL_KERB_B] = RM_MD_COLOR(7, 7, 6);
        fb->cram[PAL_KERB_C] = RM_MD_COLOR(1, 2, 6);
        kerb_cnt = 3u;
    } else if (cc_match(cc, "HU")) {
        fb->cram[PAL_KERB_A] = RM_MD_COLOR(6, 1, 1);
        fb->cram[PAL_KERB_B] = RM_MD_COLOR(7, 7, 6);
        fb->cram[PAL_KERB_C] = RM_MD_COLOR(1, 5, 1);
        kerb_cnt = 3u;
    } else if (cc_match(cc, "CZ")) {
        fb->cram[PAL_KERB_A] = RM_MD_COLOR(7, 7, 6);
        fb->cram[PAL_KERB_B] = RM_MD_COLOR(6, 1, 1);
        fb->cram[PAL_KERB_C] = RM_MD_COLOR(1, 2, 6);
        kerb_cnt = 3u;
    } else if (cc_match(cc, "PT")) {
        fb->cram[PAL_KERB_A] = RM_MD_COLOR(1, 5, 1);
        fb->cram[PAL_KERB_B] = RM_MD_COLOR(6, 1, 1);
        fb->cram[PAL_KERB_C] = RM_MD_COLOR(7, 6, 0);
        kerb_cnt = 3u;
    } else if (cc_match(cc, "MY")) {
        fb->cram[PAL_KERB_A] = RM_MD_COLOR(6, 1, 1);
        fb->cram[PAL_KERB_B] = RM_MD_COLOR(7, 7, 6);
        fb->cram[PAL_KERB_C] = RM_MD_COLOR(7, 6, 0);
        kerb_cnt = 3u;
    } else if (cc_match(cc, "SM")) {
        fb->cram[PAL_KERB_A] = RM_MD_COLOR(7, 7, 6);
        fb->cram[PAL_KERB_B] = RM_MD_COLOR(2, 5, 7);
        kerb_cnt = 2u;
    } else if (cc_match(cc, "AU")) {
        fb->cram[PAL_KERB_A] = RM_MD_COLOR(1, 5, 1);
        fb->cram[PAL_KERB_B] = RM_MD_COLOR(7, 6, 0);
        kerb_cnt = 2u;
    } else if (cc_match(cc, "QA")) {
        fb->cram[PAL_KERB_A] = RM_MD_COLOR(5, 1, 2);
        fb->cram[PAL_KERB_B] = RM_MD_COLOR(7, 7, 6);
        kerb_cnt = 2u;
    } else {
        /* AT, JP, ID and default */
        fb->cram[PAL_KERB_A] = RM_MD_COLOR(6, 1, 1);
        fb->cram[PAL_KERB_B] = RM_MD_COLOR(7, 7, 6);
        kerb_cnt = 2u;
    }

    /* Deterministic environment tone preset from track->id */
    uint32_t h = 0u;
    for (size_t i = 0; track->id[i] != '\0'; ++i) {
        h = h * 31u + (uint8_t)track->id[i];
    }
    uint8_t preset = (uint8_t)(h % 6u);
    if (cc_match(cc, "QA")) preset = 3u;
    else if (cc_match(cc, "ES") || cc_match(cc, "PT") || cc_match(cc, "IT")) preset = (uint8_t)((h % 2u == 0u) ? 0u : 5u);
    else if (cc_match(cc, "NL") || cc_match(cc, "GB") || cc_match(cc, "DE")) preset = 1u;
    else if (cc_match(cc, "TH") || cc_match(cc, "MY") || cc_match(cc, "ID") || cc_match(cc, "BR")) preset = 2u;

    if (preset == 0u) {
        /* Mediterranean: warm olive grass + golden gravel */
        fb->cram[PAL_GRASS_A] = RM_MD_COLOR(2, 4, 1);
        fb->cram[PAL_GRASS_B] = RM_MD_COLOR(1, 3, 1);
        fb->cram[PAL_GRAVEL_A] = RM_MD_COLOR(6, 5, 3);
        fb->cram[PAL_GRAVEL_B] = RM_MD_COLOR(5, 4, 2);
        fb->cram[PAL_GRAVEL_L] = RM_MD_COLOR(7, 6, 4);
    } else if (preset == 1u) {
        /* Northern Europe: lush emerald grass + cool gray gravel */
        fb->cram[PAL_GRASS_A] = RM_MD_COLOR(0, 4, 2);
        fb->cram[PAL_GRASS_B] = RM_MD_COLOR(0, 3, 1);
        fb->cram[PAL_GRAVEL_A] = RM_MD_COLOR(5, 5, 5);
        fb->cram[PAL_GRAVEL_B] = RM_MD_COLOR(4, 4, 4);
        fb->cram[PAL_GRAVEL_L] = RM_MD_COLOR(6, 6, 6);
        if (track->weather == RM_WEATHER_SUNNY) {
            fb->cram[PAL_SKY_TOP] = RM_MD_COLOR(1, 2, 5);
            fb->cram[PAL_SKY_MID] = RM_MD_COLOR(1, 3, 6);
            fb->cram[PAL_SKY_LOW] = RM_MD_COLOR(3, 5, 7);
        }
    } else if (preset == 2u) {
        /* Tropical: bright vibrant green + pale sand gravel */
        fb->cram[PAL_GRASS_A] = RM_MD_COLOR(1, 5, 1);
        fb->cram[PAL_GRASS_B] = RM_MD_COLOR(1, 4, 1);
        fb->cram[PAL_GRAVEL_A] = RM_MD_COLOR(7, 6, 4);
        fb->cram[PAL_GRAVEL_B] = RM_MD_COLOR(6, 5, 3);
        fb->cram[PAL_GRAVEL_L] = RM_MD_COLOR(7, 7, 5);
        if (track->weather == RM_WEATHER_SUNNY) {
            fb->cram[PAL_SKY_TOP] = RM_MD_COLOR(0, 2, 6);
            fb->cram[PAL_SKY_MID] = RM_MD_COLOR(1, 4, 7);
            fb->cram[PAL_SKY_LOW] = RM_MD_COLOR(3, 6, 7);
        }
    } else if (preset == 3u) {
        /* Arid / Desert dusk (Qatar / Aragon): ochre turf + light sand + deep cobalt sky */
        fb->cram[PAL_GRASS_A] = RM_MD_COLOR(3, 3, 1);
        fb->cram[PAL_GRASS_B] = RM_MD_COLOR(2, 2, 1);
        fb->cram[PAL_GRAVEL_A] = RM_MD_COLOR(7, 6, 3);
        fb->cram[PAL_GRAVEL_B] = RM_MD_COLOR(6, 5, 2);
        fb->cram[PAL_GRAVEL_L] = RM_MD_COLOR(7, 7, 4);
        if (track->weather == RM_WEATHER_SUNNY) {
            fb->cram[PAL_SKY_TOP] = RM_MD_COLOR(0, 0, 3);
            fb->cram[PAL_SKY_MID] = RM_MD_COLOR(1, 1, 5);
            fb->cram[PAL_SKY_2]   = RM_MD_COLOR(2, 2, 6);
            fb->cram[PAL_SKY_LOW] = RM_MD_COLOR(4, 3, 6);
            fb->cram[PAL_SKY_4]   = RM_MD_COLOR(5, 4, 5);
            fb->cram[PAL_SKY_5]   = RM_MD_COLOR(6, 5, 5);
        }
    } else if (preset == 4u) {
        /* Crisp Pacific (Japan / Australia): deep teal-green + slate gravel */
        fb->cram[PAL_GRASS_A] = RM_MD_COLOR(1, 4, 2);
        fb->cram[PAL_GRASS_B] = RM_MD_COLOR(0, 3, 1);
        fb->cram[PAL_GRAVEL_A] = RM_MD_COLOR(4, 4, 5);
        fb->cram[PAL_GRAVEL_B] = RM_MD_COLOR(3, 3, 4);
        fb->cram[PAL_GRAVEL_L] = RM_MD_COLOR(6, 6, 6);
        if (track->weather == RM_WEATHER_SUNNY) {
            fb->cram[PAL_SKY_TOP] = RM_MD_COLOR(0, 1, 4);
            fb->cram[PAL_SKY_MID] = RM_MD_COLOR(0, 3, 6);
            fb->cram[PAL_SKY_LOW] = RM_MD_COLOR(2, 5, 7);
        }
    } else {
        /* Sunlit Alpine / Iberian: rich green + warm stone gravel */
        fb->cram[PAL_GRASS_A] = RM_MD_COLOR(1, 5, 2);
        fb->cram[PAL_GRASS_B] = RM_MD_COLOR(1, 3, 1);
        fb->cram[PAL_GRAVEL_A] = RM_MD_COLOR(6, 5, 4);
        fb->cram[PAL_GRAVEL_B] = RM_MD_COLOR(5, 4, 3);
        fb->cram[PAL_GRAVEL_L] = RM_MD_COLOR(7, 6, 5);
    }

    if (track->weather == RM_WEATHER_RAIN) {
        fb->cram[PAL_ROAD_A] = RM_MD_COLOR(2, 2, 3);
        fb->cram[PAL_ROAD_B] = RM_MD_COLOR(2, 2, 2);
    }

    if (out_kerb_count) *out_kerb_count = kerb_cnt;
}

static uint32_t cram_dist2(uint16_t a, uint16_t b) {
    int32_t dr = (int32_t)((a >> 1) & 7u) - (int32_t)((b >> 1) & 7u);
    int32_t dg = (int32_t)((a >> 5) & 7u) - (int32_t)((b >> 5) & 7u);
    int32_t db = (int32_t)((a >> 9) & 7u) - (int32_t)((b >> 9) & 7u);
    return (uint32_t)(dr * dr + dg * dg + db * db);
}

static void draw_sprite_clipped(RmFramebuffer *fb,
                                const RmSpriteFrame *spr,
                                int32_t screen_x,
                                int32_t screen_y,
                                int32_t clip_bottom_y,
                                bool flip_x,
                                bool is_rival,
                                uint8_t livery_id) {
    int32_t left = screen_x - (int32_t)spr->pivot_x;
    int32_t top = screen_y - (int32_t)spr->pivot_y;
    uint8_t liv = livery_id & 3u;

    for (int32_t sy = 0; sy < (int32_t)spr->height; ++sy) {
        int32_t dy = top + sy;
        if (dy < 24 || dy >= clip_bottom_y || dy >= 196) continue;
        for (int32_t sx = 0; sx < (int32_t)spr->width; ++sx) {
            int32_t src_x = flip_x ? ((int32_t)spr->width - 1 - sx) : sx;
            uint8_t idx = spr->pixels[sy * (int32_t)spr->width + src_x];
            if (idx == 0u) continue;

            uint8_t col;
            if (!is_rival || idx <= 3u) {
                col = (uint8_t)(PAL_PLY_BASE + idx);
            } else {
                uint8_t slot = (idx == 4u) ? 0u : ((idx == 5u) ? 1u : 2u);
                col = (uint8_t)(PAL_RIV_BASE + liv * 3u + slot);
            }
            put_px(fb, left + sx, dy, col);
        }
    }
}

static void draw_parallax_strip(RmFramebuffer *fb,
                                const RmParallaxLayer *layer,
                                int32_t top_y,
                                int32_t scroll_x) {
    if (layer == NULL || layer->width == 0u || layer->height == 0u) return;
    int32_t lw = (int32_t)layer->width;
    int32_t lh = (int32_t)layer->height;
    int32_t off = scroll_x % lw;
    if (off < 0) off += lw;

    for (int32_t sy = 0; sy < lh; ++sy) {
        int32_t dy = top_y + sy;
        if (dy < 24 || dy >= 196) continue;
        const uint8_t *src_row = &layer->pixels[sy * lw];
        uint8_t *dst_row = &fb->pixels[dy * RM_SCREEN_W];
        for (int32_t x = 0; x < RM_SCREEN_W; ++x) {
            int32_t sx = (x + off) % lw;
            uint8_t col = src_row[sx];
            if (col != 255u) {
                dst_row[x] = col;
            }
        }
    }
}

static void draw_scaled_prop(RmFramebuffer *fb,
                             const RmParallaxLayer *prop,
                             int32_t cx,
                             int32_t y_base,
                             int32_t dst_w,
                             int32_t dst_h,
                             int32_t clip_bottom_y) {
    if (prop == NULL || prop->width == 0u || prop->height == 0u) return;
    if (dst_w <= 0 || dst_h <= 0) return;

    int32_t left = cx - (dst_w / 2);
    int32_t top = y_base - dst_h;
    int32_t sw = (int32_t)prop->width;
    int32_t sh = (int32_t)prop->height;

    for (int32_t dy_off = 0; dy_off < dst_h; ++dy_off) {
        int32_t dy = top + dy_off;
        if (dy < 24 || dy >= clip_bottom_y || dy >= 196) continue;
        int32_t sy = (dy_off * sh) / dst_h;
        const uint8_t *src_row = &prop->pixels[sy * sw];
        uint8_t *dst_row = &fb->pixels[dy * RM_SCREEN_W];
        for (int32_t dx_off = 0; dx_off < dst_w; ++dx_off) {
            int32_t dx = left + dx_off;
            if (dx < 0 || dx >= RM_SCREEN_W) continue;
            int32_t sx = (dx_off * sw) / dst_w;
            uint8_t col = src_row[sx];
            if (col != 255u) {
                dst_row[dx] = col;
            }
        }
    }
}

static void draw_background(const RmSession *session, RmFramebuffer *fb, int32_t horizon_y) {
    if (horizon_y < 32) horizon_y = 32;
    if (horizon_y > 148) horizon_y = 148;

    /* Rich 7-band 16-bit Mega Drive sky gradient with Bayer dither transitions */
    static const uint8_t sky_bands[7] = {
        PAL_SKY_TOP, PAL_SKY_MID, PAL_SKY_2, PAL_SKY_LOW, PAL_SKY_4, PAL_SKY_5, PAL_SKY_6
    };
    int32_t sky_h = horizon_y - 24;
    if (sky_h < 7) sky_h = 7;
    for (int32_t y = 24; y < horizon_y; ++y) {
        int32_t rel = y - 24;
        int32_t b_scaled = (rel * 7 * 16) / sky_h;
        int32_t b = b_scaled >> 4;
        int32_t frac = b_scaled & 15;
        if (b >= 6) {
            b = 6;
            frac = 0;
        }
        uint8_t c0 = sky_bands[b];
        uint8_t c1 = (b < 6) ? sky_bands[b + 1] : c0;
        uint8_t *row = &fb->pixels[y * RM_SCREEN_W];
        if (frac >= 11 && b < 6) {
            /* 50% checkerboard dither */
            for (int32_t x = 0; x < RM_SCREEN_W; ++x) {
                row[x] = (((x + y) & 1) == 0) ? c1 : c0;
            }
        } else if (frac >= 7 && b < 6) {
            /* 25% Bayer dither */
            for (int32_t x = 0; x < RM_SCREEN_W; ++x) {
                row[x] = (((x & 1) == 0) && ((y & 1) == 0)) ? c1 : c0;
            }
        } else {
            for (int32_t x = 0; x < RM_SCREEN_W; ++x) {
                row[x] = c0;
            }
        }
    }

    /* Fill ground below horizon so hill-crest occlusion never leaves stale pixels */
    fill_rect(fb, 0, horizon_y, RM_SCREEN_W, 196 - horizon_y, PAL_GRASS_B);

    int32_t scroll = FX_TO_INT(session->bg_scroll_x);

    /* Parallax Layer 1: Clouds (PC Animated mode) */
    if (session->bg_mode == RM_BG_PC_ANIMATED) {
        int32_t drift = (int32_t)(session->frame_count / 3u);
        draw_parallax_strip(fb, &g_static_bg_clouds, 28, (scroll / 4) + drift);
    }

    /* Parallax Layer 2: Horizon / distant mountains */
    draw_parallax_strip(fb, &g_static_bg_horizon, horizon_y - (int32_t)g_static_bg_horizon.height, scroll / 3);

    /* Parallax Layer 3: Grandstands & trackside scenery */
    draw_parallax_strip(fb, &g_static_bg_grandstands, horizon_y - (int32_t)g_static_bg_grandstands.height, scroll);
}

void rm_fb_draw_line_2px(RmFramebuffer *fb, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t col) {
    int32_t dx = (x1 >= x0) ? (x1 - x0) : (x0 - x1);
    int32_t dy = (y1 >= y0) ? (y1 - y0) : (y0 - y1);
    int32_t sx = (x0 < x1) ? 1 : -1;
    int32_t sy = (y0 < y1) ? 1 : -1;
    int32_t err = dx - dy;

    for (;;) {
        put_px(fb, x0, y0, col);
        put_px(fb, x0 + 1, y0, col);
        put_px(fb, x0, y0 + 1, col);
        if (x0 == x1 && y0 == y1) break;
        int32_t e2 = err * 2;
        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

static void draw_line_2px(RmFramebuffer *fb, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t col) {
    rm_fb_draw_line_2px(fb, x0, y0, x1, y1, col);
}

static void draw_minimap(const RmSession *session, RmFramebuffer *fb) {
    const RmTrack *track = &session->track;
    if (track->seg_count == 0u) return;

    /* Top-right sky region: does not obscure road, rivals, or HUD bars */
    const int32_t box_x = RM_SCREEN_W - RM_MINIMAP_W - 6;
    const int32_t box_y = 27;
    const int32_t box_w = RM_MINIMAP_W + 2;
    const int32_t box_h = RM_MINIMAP_H + 2;

    fill_rect(fb, box_x, box_y, box_w, box_h, PAL_HUD_BG);
    fill_rect(fb, box_x, box_y, box_w, 1, PAL_HUD_BORDER);
    fill_rect(fb, box_x, box_y + box_h - 1, box_w, 1, PAL_HUD_BORDER);
    fill_rect(fb, box_x, box_y, 1, box_h, PAL_HUD_BORDER);
    fill_rect(fb, box_x + box_w - 1, box_y, 1, box_h, PAL_HUD_BORDER);

    int32_t ox = box_x + 1;
    int32_t oy = box_y + 1;

    /* Draw procedural track outline */
    for (uint16_t i = 0; i < track->seg_count; ++i) {
        uint16_t next = (uint16_t)((i + 1u) % track->seg_count);
        draw_line_2px(fb,
                      ox + track->minimap_pts[i].x,
                      oy + track->minimap_pts[i].y,
                      ox + track->minimap_pts[next].x,
                      oy + track->minimap_pts[next].y,
                      PAL_HUD_WHITE);
    }

    /* Start/finish line marker */
    fill_rect(fb,
              ox + track->minimap_pts[0].x - 1,
              oy + track->minimap_pts[0].y - 1,
              3, 3, PAL_HUD_CYAN);

    /* Rival dots */
    for (uint8_t i = 0; i < session->rider_count; ++i) {
        if (i == session->player_rider_idx) continue;
        const RmRiderState *riv = &session->riders[i];
        if (riv->status == RM_RIDER_RETIRED) continue;

        RmTrackSample smp;
        rm_track_sample(track, riv->z, &smp);
        uint16_t i0 = smp.seg_index;
        uint16_t i1 = (uint16_t)((i0 + 1u) % track->seg_count);
        int32_t rx = ox + FX_ROUND_INT(fx_lerp(FX_FROM_INT(track->minimap_pts[i0].x),
                                               FX_FROM_INT(track->minimap_pts[i1].x), smp.seg_t));
        int32_t ry = oy + FX_ROUND_INT(fx_lerp(FX_FROM_INT(track->minimap_pts[i0].y),
                                               FX_FROM_INT(track->minimap_pts[i1].y), smp.seg_t));
        fill_rect(fb, rx - 1, ry - 1, 2, 2, PAL_HUD_YELLOW);
    }

    /* Career Mode active rival marker on minimap (pulsing green/cyan) */
    if (session->career.active && session->rivalry.challenge_active &&
        !session->is_qualifying && !session->is_practice) {
        for (uint8_t i = 0; i < session->rider_count; ++i) {
            const RmRiderState *riv = &session->riders[i];
            if (riv->pilot_idx == session->rivalry.rival_pilot_id && riv->status != RM_RIDER_RETIRED) {
                RmTrackSample rsmp;
                rm_track_sample(track, riv->z, &rsmp);
                uint16_t r0 = rsmp.seg_index;
                uint16_t r1 = (uint16_t)((r0 + 1u) % track->seg_count);
                int32_t rvx = ox + FX_ROUND_INT(fx_lerp(FX_FROM_INT(track->minimap_pts[r0].x),
                                                        FX_FROM_INT(track->minimap_pts[r1].x), rsmp.seg_t));
                int32_t rvy = oy + FX_ROUND_INT(fx_lerp(FX_FROM_INT(track->minimap_pts[r0].y),
                                                        FX_FROM_INT(track->minimap_pts[r1].y), rsmp.seg_t));
                uint8_t rcol = ((session->frame_count / 6u) % 2u == 0u) ? PAL_HUD_GREEN : PAL_HUD_CYAN;
                fill_rect(fb, rvx - 2, rvy - 2, 5, 5, PAL_HUD_BG);
                fill_rect(fb, rvx - 1, rvy - 1, 3, 3, rcol);
                break;
            }
        }
    }

    /* Player live marker (high-contrast pulsing dot) */
    const RmRiderState *ply = &session->riders[session->player_rider_idx];
    RmTrackSample psmp;
    rm_track_sample(track, ply->z, &psmp);
    uint16_t p0 = psmp.seg_index;
    uint16_t p1 = (uint16_t)((p0 + 1u) % track->seg_count);
    int32_t px = ox + FX_ROUND_INT(fx_lerp(FX_FROM_INT(track->minimap_pts[p0].x),
                                           FX_FROM_INT(track->minimap_pts[p1].x), psmp.seg_t));
    int32_t py = oy + FX_ROUND_INT(fx_lerp(FX_FROM_INT(track->minimap_pts[p0].y),
                                           FX_FROM_INT(track->minimap_pts[p1].y), psmp.seg_t));
    uint8_t pcol = ((session->frame_count / 6u) % 2u == 0u) ? PAL_HUD_RED : PAL_HUD_GOLD;
    fill_rect(fb, px - 2, py - 2, 5, 5, PAL_HUD_BG);
    fill_rect(fb, px - 1, py - 1, 3, 3, pcol);
}

static void format_pilot_gap_line(char *out, const RmPilotSpec *p, int32_t tenths, char sign) {
    /* Format: "93 MARQUEZ +00.42S" (fits cleanly between x=54 and x=162) */
    int32_t k = 0;
    if (p->number >= 10u) {
        out[k++] = (char)('0' + (p->number / 10u) % 10u);
        out[k++] = (char)('0' + (p->number % 10u));
    } else {
        out[k++] = ' ';
        out[k++] = (char)('0' + p->number);
    }
    out[k++] = ' ';

    /* Extract surname (after last space in p->name) */
    int32_t last_sp = -1;
    for (int32_t i = 0; p->name[i] != '\0'; ++i) {
        if (p->name[i] == ' ') last_sp = i;
    }
    const char *sur = (last_sp >= 0) ? &p->name[last_sp + 1] : p->name;
    int32_t si = 0;
    for (int32_t cols = 0; cols < 7; ++cols) {
        if (sur[si] != '\0') {
            if ((uint8_t)sur[si] == 0xC3u && sur[si + 1] != '\0') {
                out[k++] = sur[si++];
                out[k++] = sur[si++];
            } else {
                out[k++] = sur[si++];
            }
        } else {
            out[k++] = ' ';
        }
    }
    out[k++] = ' ';
    char gbuf[12];
    format_gap_tenths(gbuf, tenths, sign);
    for (int32_t i = 0; gbuf[i] != '\0' && k < 28; ++i) {
        out[k++] = gbuf[i];
    }
    out[k] = '\0';
}

static void draw_start_lights(const RmSession *session, RmFramebuffer *fb) {
    uint8_t lit_reds = 0u;
    bool lit_green = false;
    if (session->phase == RM_RACE_COUNTDOWN) {
        if (session->countdown_frames <= 60u) lit_reds = 3u;
        else if (session->countdown_frames <= 120u) lit_reds = 2u;
        else if (session->countdown_frames <= 180u) lit_reds = 1u;
    } else if (session->phase == RM_RACE_ACTIVE && session->start_light_go_frames > 0u) {
        lit_green = true;
    }

    const int32_t bx = 94;
    const int32_t by = 44;
    const int32_t bw = 132;
    const int32_t bh = 34;
    const uint8_t col_blk = (uint8_t)(PAL_PLY_BASE + 1);

    /* Outer black frame, 1px grey bevel, dark grey body, recessed black inner panel */
    fill_rect(fb, bx, by, bw, bh, col_blk);
    fill_rect(fb, bx + 1, by + 1, bw - 2, bh - 2, PAL_HUD_BORDER);
    fill_rect(fb, bx + 2, by + 2, bw - 4, bh - 4, PAL_HUD_DARK);
    fill_rect(fb, bx + 4, by + 4, bw - 8, bh - 8, col_blk);

    /* Pod dividers */
    for (int32_t d = 1; d <= 3; ++d) {
        fill_rect(fb, bx + 4 + d * 31 - 1, by + 4, 2, bh - 8, PAL_HUD_DARK);
    }

    for (uint8_t i = 0u; i < 4u; ++i) {
        int32_t cx = 113 + (int32_t)i * 31;
        int32_t cy = 61;
        const int32_t r = 10;

        /* Top visor hood */
        fill_rect(fb, cx - 9, cy - 11, 18, 2, PAL_HUD_DARK);
        fill_rect(fb, cx - 10, cy - 10, 20, 1, PAL_HUD_BORDER);

        bool is_green = (i == 3u);
        bool is_lit = is_green ? lit_green : (i < lit_reds);

        for (int32_t dy = -r; dy <= r; ++dy) {
            for (int32_t dx = -r; dx <= r; ++dx) {
                int32_t d2 = dx * dx + dy * dy;
                if (d2 > r * r) continue;

                uint8_t col = col_blk;
                if (d2 >= (r - 1) * (r - 1)) {
                    /* Recessed black rim */
                    col = col_blk;
                } else if (is_lit) {
                    if (is_green) {
                        col = (d2 <= 28) ? PAL_HUD_GREEN : PAL_HUD_GREEN;
                    } else {
                        col = (d2 <= 28) ? PAL_HUD_RED : PAL_WARN_RED;
                    }
                    /* Specular reflection top-left */
                    if (dx >= -5 && dx <= -2 && dy >= -5 && dy <= -2) {
                        col = (dx + dy <= -7) ? PAL_HUD_WHITE : (is_green ? PAL_HUD_YELLOW : PAL_SPARK_O);
                    }
                } else {
                    /* Unlit Fresnel lens: dark maroon (red) or dark green + subtle glass glint */
                    bool checker = (((dx + dy) & 1) == 0);
                    if (d2 >= (r - 3) * (r - 3)) {
                        col = col_blk;
                    } else if (is_green) {
                        col = checker ? PAL_HUD_DARK : col_blk;
                    } else {
                        col = checker ? PAL_WARN_RED : col_blk;
                    }
                    if (dx >= -4 && dx <= -2 && dy >= -4 && dy <= -2 && (dx + dy <= -5)) {
                        col = PAL_HUD_DARK;
                    }
                }
                put_px(fb, cx + dx, cy + dy, col);
            }
        }
    }
}

static void draw_hud(const RmSession *session, RmFramebuffer *fb) {
    const RmRiderState *ply = &session->riders[session->player_rider_idx];
    const RmBikeSpec *bike = &session->bikes[ply->bike_idx];

    /* Top Super Monaco GP telemetry bar (y=0..23) */
    fill_rect(fb, 0, 0, RM_SCREEN_W, 24, PAL_HUD_BG);
    fill_rect(fb, 0, 23, RM_SCREEN_W, 1, PAL_HUD_BORDER);

    if (session->is_qualifying) {
        draw_text(fb, 4, 9, "QUALIFYING", PAL_HUD_GOLD);

        char rec_str[20] = "REC ";
        rm_format_lap_time_ms(session->track_records_ms[session->selected_track_idx], &rec_str[4], 12u);
        draw_text(fb, 92, 9, rec_str, PAL_HUD_YELLOW);

        char tbuf[12];
        format_time_ms(tbuf, session->race_frames);
        draw_text(fb, 234, 9, "TIME", PAL_HUD_CYAN);
        draw_text(fb, 264, 9, tbuf, PAL_HUD_GOLD);
    } else {
        if (session->is_practice) {
            draw_text(fb, 4, 4, "PRACTICE", PAL_HUD_GOLD);
            draw_text(fb, 4, 13, "FREE RUN", PAL_HUD_CYAN);

            char bstr[20] = "BEST ";
            if (session->best_lap_ms > 0u) {
                format_time_ms_val(&bstr[5], session->best_lap_ms);
            } else {
                rm_strncpy(&bstr[5], "--:--.---", 10u);
            }
            draw_text(fb, 66, 4, bstr, PAL_HUD_GOLD);

            char rec_str[20] = "REC  ";
            rm_format_lap_time_ms(session->track_records_ms[session->selected_track_idx], &rec_str[5], 12u);
            draw_text(fb, 66, 13, rec_str, PAL_HUD_YELLOW);
        } else {
            char pnum[4];
            int32_t pn = 0;
            if (ply->race_pos >= 10u) {
                pnum[pn++] = (char)('0' + (ply->race_pos / 10u) % 10u);
            }
            pnum[pn++] = (char)('0' + (ply->race_pos % 10u));
            pnum[pn] = '\0';

            char ptot[5];
            int32_t pt = 0;
            ptot[pt++] = '/';
            if (session->rider_count >= 10u) {
                ptot[pt++] = (char)('0' + (session->rider_count / 10u) % 10u);
            }
            ptot[pt++] = (char)('0' + (session->rider_count % 10u));
            ptot[pt] = '\0';

            uint8_t pcol = (ply->race_pos == 1u) ? PAL_HUD_GOLD : PAL_HUD_WHITE;
            draw_text_2x(fb, 4, 4, pnum, pcol);
            int32_t tot_x = (ply->race_pos >= 10u) ? 27 : 16;
            draw_text(fb, tot_x, 11, ptot, pcol);

            /* Find rider ahead and behind by race_pos */
            const RmRiderState *ahead = NULL;
            const RmRiderState *behind = NULL;
            for (uint8_t i = 0; i < session->rider_count; ++i) {
                const RmRiderState *r = &session->riders[i];
                if (r->race_pos + 1u == ply->race_pos) ahead = r;
                if (r->race_pos == ply->race_pos + 1u) behind = r;
            }

            if (ahead != NULL) {
                fx16_t dist_gap = ahead->total_dist - ply->total_dist;
                int32_t tenths = FX_ROUND_INT(fx_div(dist_gap, FX_FROM_INT(58)) * 100);
                char line[32];
                format_pilot_gap_line(line, &session->pilots[ahead->pilot_idx], tenths, '+');
                draw_text(fb, 52, 4, line, PAL_HUD_CYAN);
            } else {
                draw_text(fb, 52, 4, "LEADER", PAL_HUD_GOLD);
            }

            if (behind != NULL) {
                fx16_t dist_gap = ply->total_dist - behind->total_dist;
                int32_t tenths = FX_ROUND_INT(fx_div(dist_gap, FX_FROM_INT(58)) * 100);
                char line[32];
                format_pilot_gap_line(line, &session->pilots[behind->pilot_idx], tenths, '-');
                draw_text(fb, 52, 13, line, PAL_HUD_YELLOW);
            } else {
                draw_text(fb, 52, 13, "---", PAL_HUD_BORDER);
            }
        }

        /* Position-style 2x Lap Counter (lowered 1px for clear separation) */
        int32_t disp_lap = (ply->lap + 1 > (int16_t)session->total_laps) ? (int32_t)session->total_laps : (ply->lap + 1);
        if (disp_lap < 1) disp_lap = 1;
        char lnum[4];
        int32_t ln = 0;
        if (disp_lap >= 10) lnum[ln++] = (char)('0' + (disp_lap / 10) % 10);
        lnum[ln++] = (char)('0' + (disp_lap % 10));
        lnum[ln] = '\0';
        draw_text_2x(fb, 170, 6, lnum, PAL_HUD_WHITE);

        int32_t ltot_x = (disp_lap >= 10) ? 193 : 182;
        draw_text(fb, ltot_x, 4, "LAP", PAL_HUD_CYAN);

        char ltot[5];
        int32_t lt = 0;
        ltot[lt++] = '/';
        if (session->total_laps >= 10u) ltot[lt++] = (char)('0' + (session->total_laps / 10u) % 10u);
        ltot[lt++] = (char)('0' + (session->total_laps % 10u));
        ltot[lt] = '\0';
        draw_text(fb, ltot_x, 13, ltot, PAL_HUD_WHITE);

        /* Rival position indicator placed after lap counter */
        if (!session->is_practice && session->career.active && session->rivalry.challenge_active) {
            const RmRiderState *riv_r = NULL;
            for (uint8_t i = 0u; i < session->rider_count; ++i) {
                if (session->riders[i].pilot_idx == session->rivalry.rival_pilot_id) {
                    riv_r = &session->riders[i];
                    break;
                }
            }
            if (riv_r != NULL) {
                draw_text(fb, 221, 4, "RIV", PAL_HUD_GOLD);
                if (riv_r->status == RM_RIDER_RETIRED) {
                    draw_text(fb, 221, 13, "DNF", PAL_HUD_GREEN);
                } else {
                    char rpos[6];
                    rpos[0] = 'P';
                    rpos[1] = (riv_r->race_pos >= 10u) ? (char)('0' + (riv_r->race_pos / 10u) % 10u) : ' ';
                    rpos[2] = (char)('0' + (riv_r->race_pos % 10u));
                    rpos[3] = '\0';
                    uint8_t rcol = (ply->race_pos < riv_r->race_pos) ? PAL_HUD_GREEN : PAL_HUD_RED;
                    draw_text(fb, 221, 13, rpos, rcol);
                }
            }
        }

        if (session->lap_flash_frames > 0u && session->last_lap_has_delta) {
            char dbuf[10];
            format_delta_ms(dbuf, session->last_lap_delta_ms);
            uint8_t dcol = (session->last_lap_delta_ms <= 0) ? PAL_HUD_GREEN : PAL_HUD_RED;
            draw_text(fb, 256, 4, "GAP", PAL_HUD_WHITE);
            draw_text(fb, 280, 4, dbuf, dcol);
        } else {
            char tbuf[12];
            format_time_ms(tbuf, session->race_frames);
            draw_text(fb, 264, 4, tbuf, PAL_HUD_GOLD);
        }

        if (session->lap_flash_frames > 0u) {
            char lbuf[12];
            format_time_ms_val(lbuf, session->last_lap_ms);
            draw_text(fb, 244, 13, "LAP", PAL_HUD_WHITE);
            draw_text(fb, 264, 13, lbuf, PAL_HUD_WHITE);
        } else {
            uint32_t cur_lap_frames = (session->race_frames >= session->lap_start_frames)
                                          ? (session->race_frames - session->lap_start_frames)
                                          : 0u;
            char lbuf[12];
            format_time_ms(lbuf, cur_lap_frames);
            draw_text(fb, 244, 13, "LAP", PAL_HUD_CYAN);
            draw_text(fb, 264, 13, lbuf, PAL_HUD_CYAN);
        }
    }

    /* Bottom Cockpit Strip (y=196..223) */
    fill_rect(fb, 0, 196, RM_SCREEN_W, 28, PAL_HUD_BG);
    fill_rect(fb, 0, 196, RM_SCREEN_W, 1, PAL_HUD_BORDER);

    /* Rear/Lateral Proximity Overtake Indicator (chunky arrow emerging from bottom HUD) */
    const RmRiderState *closest_rear = NULL;
    fx16_t best_rear_dist = FX_FROM_INT(-999);
    for (uint8_t i = 0; i < session->rider_count; ++i) {
        if (i == session->player_rider_idx) continue;
        const RmRiderState *r = &session->riders[i];
        if (r->status == RM_RIDER_RETIRED) continue;
        fx16_t dgap = r->total_dist - ply->total_dist;
        if (dgap > FX_FROM_INT(-22) && dgap < FX_FROM_INT(2)) {
            if (dgap > best_rear_dist) {
                best_rear_dist = dgap;
                closest_rear = r;
            }
        }
    }
    if (closest_rear != NULL) {
        bool flash_red = (best_rear_dist > FX_FROM_INT(-7));
        bool solid_red = (best_rear_dist > FX_FROM_INT(-14));
        bool visible = !flash_red || ((session->frame_count / 4u) % 2u == 0u);
        if (visible) {
            uint8_t acol = (flash_red || solid_red) ? PAL_WARN_RED : PAL_HUD_YELLOW;
            fx16_t dx = closest_rear->lateral_x - ply->lateral_x;
            int32_t ind_x = 160 + FX_ROUND_INT(fx_mul(dx, FX_FROM_INT(95)));
            if (ind_x < 18) ind_x = 18;
            if (ind_x > RM_SCREEN_W - 18) ind_x = RM_SCREEN_W - 18;

            draw_hline_span(fb, 182, ind_x - 1, ind_x + 1, PAL_HUD_BG);
            for (int32_t dy = 0; dy <= 8; ++dy) {
                int32_t y = 183 + dy;
                draw_hline_span(fb, y, ind_x - dy - 1, ind_x + dy + 1, PAL_HUD_BG);
                draw_hline_span(fb, y, ind_x - dy, ind_x + dy, acol);
            }
            for (int32_t y = 192; y <= 196; ++y) {
                draw_hline_span(fb, y, ind_x - 5, ind_x + 5, PAL_HUD_BG);
                draw_hline_span(fb, y, ind_x - 4, ind_x + 4, acol);
            }
        }
    }

    int32_t kmh = FX_ROUND_INT(rm_mps_to_kmh(ply->speed_mps));
    char sp_buf[12];
    format_uint(sp_buf, kmh, 3);
    draw_text_2x(fb, 6, 203, sp_buf, PAL_HUD_WHITE);
    draw_text(fb, 42, 210, "KMH", PAL_HUD_CYAN);

    /* Tall RPM bar */
    fill_rect(fb, 64, 203, 98, 14, PAL_HUD_BORDER);
    fill_rect(fb, 65, 204, 96, 12, PAL_HUD_DARK);
    int32_t rpm_w = FX_ROUND_INT(fx_mul(ply->rpm, FX_FROM_INT(94)));
    if (rpm_w < 0) rpm_w = 0;
    if (rpm_w > 94) rpm_w = 94;
    uint8_t rpm_col = (ply->rpm > FX_FROM_MILLI(920)) ? PAL_HUD_RED :
                      ((ply->rpm > FX_FROM_MILLI(750)) ? PAL_HUD_YELLOW : PAL_HUD_GREEN);
    fill_rect(fb, 66, 205, rpm_w, 10, rpm_col);

    /* Gear Indicator (framed 2x-scaled gear digit 1..6) */
    fill_rect(fb, 168, 199, 46, 22, PAL_HUD_BORDER);
    fill_rect(fb, 169, 200, 44, 20, PAL_HUD_DARK);
    draw_text(fb, 173, 206, "GEAR", PAL_HUD_CYAN);
    {
        char gstr[2] = { (char)('0' + ((ply->gear >= 1u && ply->gear <= 6u) ? ply->gear : 1u)), '\0' };
        draw_text_2x(fb, 200, 203, gstr, PAL_HUD_GOLD);
    }

    /* Bike Integrity gauge: "BIKE" + % + framed 6-segment LED bar */
    fx16_t end_ratio = fx_div(ply->endurance, bike->endurance_max);
    int32_t end_pct = FX_ROUND_INT(fx_mul(end_ratio, FX_FROM_INT(100)));
    if (end_pct < 0) end_pct = 0;
    if (end_pct > 100) end_pct = 100;
    uint8_t end_col = (end_pct < 30) ? PAL_HUD_RED :
                      ((end_pct < 60) ? PAL_HUD_YELLOW : PAL_HUD_GREEN);

    draw_text(fb, 220, 200, "BIKE", PAL_HUD_CYAN);
    char b_pct[6];
    if (end_pct >= 100) {
        b_pct[0] = '1'; b_pct[1] = '0'; b_pct[2] = '0'; b_pct[3] = '%'; b_pct[4] = '\0';
    } else if (end_pct >= 10) {
        b_pct[0] = ' '; b_pct[1] = (char)('0' + (end_pct / 10)); b_pct[2] = (char)('0' + (end_pct % 10)); b_pct[3] = '%'; b_pct[4] = '\0';
    } else {
        b_pct[0] = ' '; b_pct[1] = ' '; b_pct[2] = (char)('0' + end_pct); b_pct[3] = '%'; b_pct[4] = '\0';
    }
    draw_text(fb, 253, 200, b_pct, end_col);

    fill_rect(fb, 220, 209, 56, 11, PAL_HUD_BORDER);
    fill_rect(fb, 221, 210, 54, 9, PAL_HUD_BG);
    int32_t lit_segs = (end_pct == 0) ? 0 : (end_pct * 6 + 99) / 100;
    if (lit_segs > 6) lit_segs = 6;
    for (int32_t s = 0; s < 6; ++s) {
        int32_t sx = 222 + s * 9;
        uint8_t scol = (s < lit_segs) ? end_col : PAL_HUD_DARK;
        fill_rect(fb, sx, 211, 7, 7, scol);
    }

    /* Compact Grip / Traction Dashboard Lamp (~half width) */
    bool over_limit = ply->warn_limit_exclamation;
    bool alt_flash = ((session->frame_count / 3u) % 2u == 0u);
    uint8_t g_border = over_limit ? (alt_flash ? PAL_WARN_RED : PAL_WARN_YLW) : PAL_HUD_BORDER;
    uint8_t g_fill   = over_limit ? (alt_flash ? PAL_WARN_RED : PAL_SPARK_O) : PAL_HUD_DARK;
    fill_rect(fb, 282, 199, 34, 22, g_border);
    fill_rect(fb, 283, 200, 32, 20, g_fill);

    draw_text(fb, 287, 201, "GRIP", over_limit ? PAL_HUD_WHITE : PAL_HUD_CYAN);
    if (over_limit) {
        draw_text(fb, 287, 211, "SLIP", alt_flash ? PAL_WARN_YLW : PAL_HUD_WHITE);
    } else {
        draw_text(fb, 293, 211, "OK", PAL_HUD_GREEN);
    }

    /* Phase overlays */
    if (session->phase == RM_RACE_PRE_GRID) {
        fill_rect(fb, 38, 58, 224, 68, PAL_HUD_BG);
        fill_rect(fb, 38, 58, 224, 1, PAL_HUD_GOLD);
        fill_rect(fb, 38, 125, 224, 1, PAL_HUD_GOLD);
        draw_text(fb, 54, 65, session->track.name, PAL_HUD_GOLD);
        draw_text(fb, 46, 79, "ARROWS/WASD:DRIVE  T:AUTO/MAN", PAL_HUD_WHITE);
        draw_text(fb, 46, 90, "Z/X:SHIFT  B:BG  C:NEXT TRACK", PAL_HUD_CYAN);
        draw_text(fb, 76, 108, "PRESS ENTER OR SPACE", PAL_HUD_YELLOW);
    } else if (session->phase == RM_RACE_COUNTDOWN ||
               (session->phase == RM_RACE_ACTIVE && session->start_light_go_frames > 0u)) {
        draw_start_lights(session, fb);
    } else if (session->phase == RM_RACE_PAUSED) {
        fill_rect(fb, 116, 92, 88, 22, PAL_HUD_BG);
        draw_text(fb, 142, 99, "PAUSED", PAL_HUD_YELLOW);
    } else if (session->phase == RM_RACE_FINISHED) {
        if (session->is_practice) {
            fill_rect(fb, 60, 68, 200, 48, PAL_HUD_BG);
            fill_rect(fb, 60, 68, 200, 1, PAL_HUD_CYAN);
            fill_rect(fb, 60, 115, 200, 1, PAL_HUD_CYAN);
            draw_text(fb, 106, 76, "PRACTICE COMPLETE!", PAL_HUD_GOLD);
            char bstr[18] = "BEST ";
            if (session->best_lap_ms > 0u) {
                format_time_ms_val(&bstr[5], session->best_lap_ms);
            } else {
                rm_strncpy(&bstr[5], "--:--.---", 10u);
            }
            draw_text(fb, 118, 90, bstr, PAL_HUD_WHITE);
            draw_text(fb, 85, 103, "ENTER: CONTINUE  R: RETRY", PAL_HUD_CYAN);
        } else if (ply->status == RM_RIDER_RETIRED) {
            fill_rect(fb, 54, 64, 212, 56, PAL_HUD_BG);
            fill_rect(fb, 54, 64, 212, 1, PAL_HUD_RED);
            fill_rect(fb, 54, 119, 212, 1, PAL_HUD_RED);
            draw_text(fb, 106, 72, "BIKE BROKEN DOWN!", PAL_HUD_RED);
            draw_text(fb, 121, 86, "RETIRED - DNF", PAL_HUD_YELLOW);
            draw_text(fb, 86, 102,
                      session->is_qualifying ? "PRESS ENTER FOR GRID" : "PRESS ENTER FOR RESULTS",
                      PAL_HUD_CYAN);
        } else {
            fill_rect(fb, 68, 68, 184, 48, PAL_HUD_BG);
            draw_text(fb, 108, 76, "FINISH FLAG!", PAL_HUD_GOLD);
            char fpos[16] = "RESULT POS 1";
            fpos[11] = (char)('0' + ply->race_pos);
            draw_text(fb, 120, 90, fpos, PAL_HUD_WHITE);
            draw_text(fb, 86, 103, "PRESS R OR ENTER TO RETRY", PAL_HUD_CYAN);
        }
    }

    /* Live toggles & new lap record toast */
    if (session->lap_rec_toast_frames > 0u) {
        char tbuf[12];
        rm_format_lap_time_ms(session->lap_rec_toast_ms, tbuf, (uint16_t)sizeof(tbuf));
        char msg[28] = "NEW RECORD! ";
        rm_strncpy(&msg[12], tbuf, 12);
        fill_rect(fb, 84, 28, 152, 13, PAL_HUD_BG);
        draw_text(fb, 94, 31, msg, PAL_HUD_GOLD);
    } else if (session->bg_toast_frames > 0u) {
        fill_rect(fb, 88, 28, 144, 13, PAL_HUD_BG);
        draw_text(fb, 94, 31, (session->bg_mode == RM_BG_MEGADRIVE_CLASSIC) ? "BG: CLASSIC MD" : "BG: PC ANIMATED", PAL_HUD_CYAN);
    } else if (session->trans_toast_frames > 0u) {
        fill_rect(fb, 88, 28, 144, 13, PAL_HUD_BG);
        draw_text(fb, 94, 31, (session->transmission == RM_TRANS_MANUAL) ? "TRANS: MANUAL" : "TRANS: AUTO", PAL_HUD_GOLD);
    }

    draw_minimap(session, fb);
}

void rm_render_frame(const RmSession *session, RmFramebuffer *fb) {
    const RmTrack *track = &session->track;
    const RmRiderState *ply = &session->riders[session->player_rider_idx];
    const RmPilotSpec *ply_pilot = &session->pilots[ply->pilot_idx];

    uint8_t kerb_cnt = 2u;
    rm_render_apply_track_theme(fb, track, &kerb_cnt);

    /* Apply selected rider's team colors to player bike CRAM slots */
    if (ply_pilot->color_primary != 0u || ply_pilot->color_sec1 != 0u || ply_pilot->color_sec2 != 0u) {
        fb->cram[PAL_PLY_BASE + 4] = ply_pilot->color_primary;
        fb->cram[PAL_PLY_BASE + 5] = ply_pilot->color_sec1;
        fb->cram[PAL_PLY_BASE + 6] = ply_pilot->color_sec2;
        fb->cram[PAL_PLY_BASE + 7] = ply_pilot->color_sec3;
    }

    RmTrackSample cam_sample;
    rm_track_sample(track, ply->z, &cam_sample);

    /* Horizon pitch responds to road slope */
    int32_t horizon_y = 92 + FX_ROUND_INT(fx_mul(cam_sample.slope, FX_FROM_INT(140)));
    if (horizon_y < 32) horizon_y = 32;
    if (horizon_y > 148) horizon_y = 148;
    draw_background(session, fb, horizon_y);

    /* Project 110 segments front-to-back with hill-crest occlusion */
    int32_t seg_screen_x[RM_DRAW_SEGS + 1];
    int32_t seg_screen_y[RM_DRAW_SEGS + 1];
    int32_t seg_screen_w[RM_DRAW_SEGS + 1];
    int32_t seg_clip_y[RM_DRAW_SEGS + 1];

    fx16_t cam_y = cam_sample.y_world + FX_FROM_MILLI(1500);
    fx16_t road_half_w = FX_FROM_MILLI(2250);
    fx16_t cam_x = fx_mul(ply->lateral_x, road_half_w);

    fx16_t cur_x_curve = 0;
    fx16_t dx_curve = -fx_mul(fx_mul(cam_sample.curve, FX_FROM_MILLI(220)), cam_sample.seg_t);
    int32_t max_y = 196;

    uint16_t base_idx = cam_sample.seg_index;
    fx16_t z_offset = -fx_mul(cam_sample.seg_t, track->seg_length_m);

    for (int32_t n = 0; n <= RM_DRAW_SEGS; ++n) {
        uint16_t sidx = (uint16_t)((base_idx + (uint16_t)n) % track->seg_count);
        const RmRoadSeg *seg = &track->segs[sidx];

        fx16_t rel_z = z_offset + fx_mul(FX_FROM_INT(n), track->seg_length_m);
        if (rel_z < FX_FROM_MILLI(1500)) rel_z = FX_FROM_MILLI(1500);

        /* Perspective scale ~ 140 / rel_z (at y=196 -> rel_z~2.0m -> road half-width ~122px) */
        fx16_t inv_z = fx_div(FX_FROM_INT(140), rel_z);

        fx16_t world_x = cur_x_curve - cam_x;
        fx16_t world_y = seg->y_world - cam_y;

        seg_screen_x[n] = 160 + FX_ROUND_INT(fx_mul(world_x, inv_z));
        seg_screen_y[n] = horizon_y - FX_ROUND_INT(fx_mul(world_y, inv_z));
        seg_screen_w[n] = FX_ROUND_INT(fx_mul(road_half_w, inv_z));
        seg_clip_y[n] = max_y;

        if (n > 0) {
            int32_t y0 = seg_screen_y[n - 1];
            int32_t y1 = seg_screen_y[n];
            if (n == 1 && y0 < 196) y0 = 196;
            int32_t top = (y1 < 24) ? 24 : y1;
            int32_t bot = (y0 > max_y) ? max_y : y0;

            if (top < bot) {
                uint8_t band = (uint8_t)((sidx / 2u) & 1u);
                uint8_t road_c = band ? PAL_ROAD_A : PAL_ROAD_B;
                uint8_t kerb_c;
                if (kerb_cnt == 3u) {
                    uint8_t k3 = (uint8_t)((sidx / 2u) % 3u);
                    kerb_c = (k3 == 0u) ? PAL_KERB_A : ((k3 == 1u) ? PAL_KERB_B : PAL_KERB_C);
                } else {
                    kerb_c = band ? PAL_KERB_A : PAL_KERB_B;
                }
                bool is_corner_seg = (fx_abs(seg->curve) > FX_FROM_MILLI(250));
                int32_t span_y = y0 - y1;
                if (span_y < 1) span_y = 1;

                bool is_band_edge = ((sidx & 1u) == 0u);
                int32_t dither_rows = (span_y >= 6) ? 2 : ((span_y >= 3) ? 1 : 0);

                for (int32_t y = top; y < bot; ++y) {
                    int32_t t_num = y0 - y;
                    int32_t cx = seg_screen_x[n - 1] + ((seg_screen_x[n] - seg_screen_x[n - 1]) * t_num) / span_y;
                    int32_t rw = seg_screen_w[n - 1] + ((seg_screen_w[n] - seg_screen_w[n - 1]) * t_num) / span_y;
                    int32_t kw = (rw * 2) / 11 + 2;
                    bool do_dither = is_band_edge && (dither_rows > 0) && (y >= bot - dither_rows);

                    if (do_dither) {
                        draw_hline_dither(fb, y, 0, RM_SCREEN_W - 1, PAL_GRASS_A, PAL_GRASS_B);
                    } else {
                        draw_grass_span(fb, y, 0, RM_SCREEN_W - 1, sidx, band);
                    }

                    if (is_corner_seg) {
                        int32_t grass_verge = rw / 4 + 3;
                        int32_t gravel_w = rw + 24;
                        if (seg->curve > 0) {
                            /* Right turn -> outside is on the LEFT beyond a grass verge */
                            int32_t g_right = cx - rw - kw - grass_verge;
                            draw_gravel_span(fb, y, g_right - gravel_w, g_right, sidx, band);
                        } else {
                            /* Left turn -> outside is on the RIGHT beyond a grass verge */
                            int32_t g_left = cx + rw + kw + grass_verge;
                            draw_gravel_span(fb, y, g_left, g_left + gravel_w, sidx, band);
                        }
                    }

                    draw_hline_span(fb, y, cx - rw - kw, cx + rw + kw, kerb_c);
                    if (do_dither) {
                        draw_hline_dither(fb, y, cx - rw, cx + rw, PAL_ROAD_A, PAL_ROAD_B);
                    } else {
                        draw_hline_span(fb, y, cx - rw, cx + rw, road_c);
                    }
                    if (track->weather == RM_WEATHER_RAIN && sidx > 2u && rw > 10) {
                        uint32_t pg = (uint32_t)(sidx >> 1);
                        uint32_t ph = (pg * 2654435761u) >> 16;
                        if ((ph & 7u) < 3u) {
                            int32_t lat_pct = (int32_t)((ph >> 3) % 121u) - 60;
                            int32_t pcx = cx + (rw * lat_pct) / 100;
                            int32_t pw = (rw * (16 + (int32_t)((ph >> 10) & 15u))) / 100;
                            if (span_y >= 3 && (y == top || y == bot - 1)) {
                                pw = (pw * 2) / 3;
                            }
                            if (pw >= 3) {
                                int32_t px0 = pcx - pw;
                                int32_t px1 = pcx + pw;
                                int32_t r_min = cx - rw + 3;
                                int32_t r_max = cx + rw - 3;
                                if (px0 < r_min) px0 = r_min;
                                if (px1 > r_max) px1 = r_max;
                                if (px0 < 0) px0 = 0;
                                if (px1 >= RM_SCREEN_W) px1 = RM_SCREEN_W - 1;
                                if (px0 + 2 <= px1) {
                                    uint8_t *prow = &fb->pixels[y * RM_SCREEN_W];
                                    for (int32_t x = px0; x <= px1; ++x) {
                                        if (x < px0 + 2 || x > px1 - 2) {
                                            if (((x + y) & 1) == 0) prow[x] = PAL_CITY_DARK;
                                        } else if (pw >= 8 && ((x + y * 3) & 15) == 0) {
                                            prow[x] = PAL_SKY_4;
                                        } else {
                                            prow[x] = PAL_CITY_DARK;
                                        }
                                    }
                                }
                            }
                        }
                    }
                    if (sidx <= 1u) {
                        /* Start/finish checker strip */
                        if (((cx + y) & 4) != 0) {
                            draw_hline_span(fb, y, cx - rw, cx + rw, PAL_LINE_WHT);
                        }
                    } else if (rw > 6) {
                        /* Clean white circuit edge lines separating asphalt and kerbs */
                        int32_t ew = (rw > 40) ? 1 : 0;
                        draw_hline_span(fb, y, cx - rw, cx - rw + ew, PAL_LINE_WHT);
                        draw_hline_span(fb, y, cx + rw - ew, cx + rw, PAL_LINE_WHT);
                    }
                }
                if (y1 < max_y) {
                    max_y = (y1 < 24) ? 24 : y1;
                }
            }
            seg_clip_y[n] = max_y;
        }

        dx_curve += fx_mul(seg->curve, FX_FROM_MILLI(220));
        cur_x_curve += dx_curve;
    }

    /* Render roadside props & rival bikes back-to-front */
    for (int32_t n = RM_DRAW_SEGS; n >= 1; --n) {
        uint16_t sidx = (uint16_t)((base_idx + (uint16_t)n) % track->seg_count);
        const RmRoadSeg *seg = &track->segs[sidx];
        int32_t y_base = seg_screen_y[n];
        int32_t clip_y = seg_clip_y[n - 1];
        if (y_base < 24 || y_base > clip_y) continue;

        int32_t w = seg_screen_w[n];
        if (seg->prop_flags & RM_PROP_START_GANTRY) {
            int32_t gw = (w * 2) + 8;
            int32_t gh = (w / 2) + 12;
            draw_scaled_prop(fb, &g_static_prop_start_gantry,
                             seg_screen_x[n], y_base, gw, gh, clip_y);
        } else if (seg->prop_flags & RM_PROP_DISTANCE_POST) {
            int32_t px = seg_screen_x[n] - w - (w / 5) - 3;
            int32_t pw = (w / 14) + 3;
            int32_t ph = (w / 6) + 4;
            draw_scaled_prop(fb, &g_static_prop_distance_post,
                             px, y_base, pw, ph, clip_y);
        }
    }

    /* Rivals rendered back-to-front with spatial hysteresis (instant snap on fast approach/recede) */
    static uint8_t s_rival_lod[RM_MAX_RIDERS];
    static bool s_rival_lod_init[RM_MAX_RIDERS];
    if (session->frame_count <= 1u) {
        rm_memset(s_rival_lod_init, 0, sizeof(s_rival_lod_init));
    }

    /* Rivals sorted back-to-front by exact dz (immune to cam_sample.seg_t sawtooth) */
    uint8_t riv_order[RM_MAX_RIDERS];
    fx16_t riv_dz[RM_MAX_RIDERS];
    uint8_t riv_cnt = 0u;
    fx16_t max_draw_z = fx_mul(FX_FROM_INT(RM_DRAW_SEGS), track->seg_length_m);

    for (uint8_t r_idx = 0; r_idx < session->rider_count; ++r_idx) {
        if (r_idx == session->player_rider_idx) continue;
        const RmRiderState *riv = &session->riders[r_idx];
        if (riv->status == RM_RIDER_RETIRED) continue;

        fx16_t dz = riv->z - ply->z;
        if (dz < 0) dz += track->total_length_m;
        if (dz < FX_FROM_MILLI(1200) || dz >= max_draw_z) continue;

        riv_order[riv_cnt] = r_idx;
        riv_dz[riv_cnt] = dz;
        riv_cnt++;
    }

    for (uint8_t i = 1u; i < riv_cnt; ++i) {
        uint8_t key_idx = riv_order[i];
        fx16_t key_dz = riv_dz[i];
        int32_t j = (int32_t)i - 1;
        while (j >= 0 && riv_dz[j] < key_dz) {
            riv_order[j + 1] = riv_order[j];
            riv_dz[j + 1] = riv_dz[j];
            j--;
        }
        riv_order[j + 1] = key_idx;
        riv_dz[j + 1] = key_dz;
    }

    /* Allocate up to 4 dynamic team palettes for closest visible rivals */
    uint8_t riv_bank[RM_MAX_RIDERS];
    uint16_t bank_c0[4];
    uint16_t bank_c1[4];
    uint16_t bank_c2[4];
    uint8_t bank_cnt = 0u;
    for (int32_t vi = (int32_t)riv_cnt - 1; vi >= 0; --vi) {
        const RmRiderState *riv = &session->riders[riv_order[vi]];
        const RmPilotSpec *rp = &session->pilots[riv->pilot_idx];
        uint16_t c0 = rp->color_primary;
        uint16_t c1 = rp->color_sec1;
        uint16_t c2 = rp->color_sec2;

        uint8_t chosen = 255u;
        for (uint8_t b = 0u; b < bank_cnt; ++b) {
            if (bank_c0[b] == c0 && bank_c1[b] == c1 && bank_c2[b] == c2) {
                chosen = b;
                break;
            }
        }
        if (chosen == 255u) {
            if (bank_cnt < 4u) {
                chosen = bank_cnt++;
                bank_c0[chosen] = c0;
                bank_c1[chosen] = c1;
                bank_c2[chosen] = c2;
                fb->cram[PAL_RIV_BASE + chosen * 3u + 0u] = c0;
                fb->cram[PAL_RIV_BASE + chosen * 3u + 1u] = c1;
                fb->cram[PAL_RIV_BASE + chosen * 3u + 2u] = c2;
            } else {
                uint32_t best_d = 0xFFFFFFFFu;
                chosen = 0u;
                for (uint8_t b = 0u; b < 4u; ++b) {
                    uint32_t d = cram_dist2(bank_c0[b], c0) * 3u + cram_dist2(bank_c1[b], c1);
                    if (d < best_d) {
                        best_d = d;
                        chosen = b;
                    }
                }
            }
        }
        riv_bank[vi] = chosen;
    }

    for (uint8_t i = 0u; i < riv_cnt; ++i) {
        uint8_t r_idx = riv_order[i];
        fx16_t dz = riv_dz[i];
        const RmRiderState *riv = &session->riders[r_idx];
        if (riv->blink_frames > 0u && ((riv->blink_frames / 3u) % 2u != 0u)) continue;

        /* Exact monotonic perspective width from dz (no seg_t wrap oscillation) */
        fx16_t inv_dz = fx_div(FX_FROM_INT(140), dz);
        int32_t rw_exact = FX_ROUND_INT(fx_mul(road_half_w, inv_dz));
        if (rw_exact < 3) continue;

        /* Align road segment index with cam_sample.seg_t for hill-crest clip_y */
        fx16_t u_fx = fx_div(dz, track->seg_length_m);
        fx16_t f_idx = u_fx + cam_sample.seg_t;
        int32_t k0 = FX_TO_INT(f_idx);
        if (k0 < 0 || k0 >= RM_DRAW_SEGS) continue;

        int32_t clip_y = (k0 >= 1) ? seg_clip_y[k0] : 196;
        RmTrackSample riv_smp;
        rm_track_sample(track, riv->z, &riv_smp);
        int32_t sy = horizon_y - FX_ROUND_INT(fx_mul(riv_smp.y_world - cam_y, inv_dz));
        if (sy < 24 || sy > clip_y) continue;

        /* Integrate world curve X directly from ply->z over dz (eliminates 1/z & rel_z=1.5m clamping sawtooth) */
        int32_t m_steps = FX_TO_INT(u_fx);
        fx16_t rem = u_fx - FX_FROM_INT(m_steps);
        if (m_steps < 0) m_steps = 0;
        if (m_steps > RM_DRAW_SEGS) m_steps = RM_DRAW_SEGS;

        fx16_t riv_curve_x = 0;
        fx16_t riv_dx_c = 0;
        for (int32_t k = 0; k < m_steps; ++k) {
            uint16_t s0 = (uint16_t)((base_idx + (uint16_t)k) % track->seg_count);
            uint16_t s1 = (uint16_t)((s0 + 1u) % track->seg_count);
            fx16_t c_interp = fx_lerp(track->segs[s0].curve, track->segs[s1].curve, cam_sample.seg_t);
            riv_dx_c += fx_mul(c_interp, FX_FROM_MILLI(220));
            riv_curve_x += riv_dx_c;
        }
        {
            uint16_t s0 = (uint16_t)((base_idx + (uint16_t)m_steps) % track->seg_count);
            uint16_t s1 = (uint16_t)((s0 + 1u) % track->seg_count);
            fx16_t c_last = fx_mul(fx_lerp(track->segs[s0].curve, track->segs[s1].curve, cam_sample.seg_t),
                                   FX_FROM_MILLI(220));
            fx16_t tri_rem = fx_mul(rem, FX_HALF + fx_mul(rem, FX_HALF));
            riv_curve_x += fx_mul(riv_dx_c, rem) + fx_mul(c_last, tri_rem);
        }

        /* Match 10 discrete pre-scaled rival LODs with spatial +-1px hysteresis */
        int32_t desired_w = (rw_exact * 36) / 100;
        static const int32_t thresh[9] = { 8, 11, 14, 18, 23, 29, 35, 42, 49 };
        uint8_t target_lod = 0u;
        for (uint8_t t = 0u; t < 9u; ++t) {
            if (desired_w >= thresh[t]) target_lod = (uint8_t)(t + 1u);
        }

        if (!s_rival_lod_init[r_idx]) {
            s_rival_lod[r_idx] = target_lod;
            s_rival_lod_init[r_idx] = true;
        } else {
            uint8_t cur = s_rival_lod[r_idx];
            if (target_lod >= cur + 2u || (cur >= 2u && target_lod <= cur - 2u)) {
                s_rival_lod[r_idx] = target_lod;
            } else if (target_lod == cur + 1u && desired_w >= thresh[cur] + 1) {
                s_rival_lod[r_idx] = target_lod;
            } else if (cur >= 1u && target_lod == cur - 1u && desired_w <= thresh[cur - 1u] - 1) {
                s_rival_lod[r_idx] = target_lod;
            }
        }

        const RmSpriteFrame *spr = rm_sprites_get_rival_lod(s_rival_lod[r_idx]);
        fx16_t riv_world_x = riv_curve_x - cam_x + fx_mul(riv->lateral_x, road_half_w);
        int32_t sx = 160 + FX_ROUND_INT(fx_mul(riv_world_x, inv_dz));
        draw_sprite_clipped(fb, spr, sx, sy, clip_y, false, true, riv_bank[i]);

        if (track->weather == RM_WEATHER_RAIN &&
            riv->status == RM_RIDER_RACING &&
            riv->speed_mps > FX_FROM_INT(18) &&
            s_rival_lod[r_idx] >= 3u) {
            int32_t sw = (int32_t)spr->width;
            int32_t spread = sw / 5 + 2;
            uint32_t rt = session->rain_tick + (uint32_t)r_idx * 5u;
            int32_t j0 = (int32_t)(rt % 3u);
            int32_t j1 = (int32_t)((rt >> 1) % 3u);
            int32_t sy_base = sy - 2;
            if (sy_base >= 24 && sy_base < clip_y && sy_base < 196) {
                put_px(fb, sx - spread - j0, sy_base - j1, PAL_SMOKE_D);
                put_px(fb, sx + spread + j1, sy_base - j0, PAL_SMOKE_D);
                put_px(fb, sx - spread + 1, sy_base - 2 - j0, PAL_SMOKE_L);
                put_px(fb, sx + spread - 1, sy_base - 2 - j1, PAL_SMOKE_L);
                if (riv->warn_smoke && sy_base - 4 >= 24) {
                    fill_rect(fb, sx - spread - 2, sy_base - 3, 2, 2, PAL_SMOKE_L);
                    fill_rect(fb, sx + spread + 1, sy_base - 3, 2, 2, PAL_SMOKE_L);
                }
            }
        }
    }

    /* Player Bike */
    if (!(ply->blink_frames > 0u && ((ply->blink_frames / 3u) % 2u != 0u))) {
        RmPlayerSpriteId pid = RM_SPR_PLAYER_STRAIGHT_0;
        bool flip = false;

        if (ply->status == RM_RIDER_RETIRED) {
            pid = RM_SPR_PLAYER_CRASH_2;
        } else if (ply->status == RM_RIDER_CRASH_SLIDE) {
            uint32_t cphase = (session->frame_count / 6u) % 3u;
            pid = (RmPlayerSpriteId)(RM_SPR_PLAYER_CRASH_0 + cphase);
        } else if (ply->hit_flash_frames > 0u) {
            pid = RM_SPR_PLAYER_BUMP;
        } else {
            fx16_t al = fx_abs(ply->lean);
            flip = (ply->lean < 0);
            bool roll_phase = ((session->frame_count / 3u) % 2u == 0u && ply->speed_mps > FX_FROM_INT(5));
            if (al > FX_FROM_MILLI(720)) pid = roll_phase ? RM_SPR_PLAYER_LEAN_3_B : RM_SPR_PLAYER_LEAN_3;
            else if (al > FX_FROM_MILLI(400)) pid = roll_phase ? RM_SPR_PLAYER_LEAN_2_B : RM_SPR_PLAYER_LEAN_2;
            else if (al > FX_FROM_MILLI(140)) pid = roll_phase ? RM_SPR_PLAYER_LEAN_1_B : RM_SPR_PLAYER_LEAN_1;
            else pid = roll_phase ? RM_SPR_PLAYER_STRAIGHT_1 : RM_SPR_PLAYER_STRAIGHT_0;
        }

        const RmSpriteFrame *pspr = rm_sprites_get_player(pid);
        int32_t ply_x = 160;
        int32_t ply_y = 192;
        draw_sprite_clipped(fb, pspr, ply_x, ply_y, 196, flip, false, 0u);

        /* Rear wheel smoke / water spray & sparks */
        if (track->weather == RM_WEATHER_RAIN) {
            if (ply->status == RM_RIDER_RACING && ply->speed_mps > FX_FROM_INT(15)) {
                int32_t lean_off = -FX_ROUND_INT(fx_mul(ply->lean, FX_FROM_INT(4)));
                int32_t spd_boost = (ply->speed_mps > FX_FROM_INT(55)) ? 2 : 0;
                uint32_t rt = session->rain_tick;
                int32_t p0 = (int32_t)(rt % 4u);
                int32_t p1 = (int32_t)((rt + 2u) % 4u);
                int32_t base_x = ply_x + lean_off;
                int32_t base_y = ply_y - 3;
                fill_rect(fb, base_x - 8 - p0, base_y - p1, 3, 2, PAL_SMOKE_D);
                fill_rect(fb, base_x + 5 + p1, base_y - p0, 3, 2, PAL_SMOKE_D);
                put_px(fb, base_x - 10 - p1 - spd_boost, base_y - 3 - p0, PAL_SMOKE_L);
                put_px(fb, base_x + 9 + p0 + spd_boost, base_y - 3 - p1, PAL_SMOKE_L);
                put_px(fb, base_x - 6 - p0, base_y - 5 - spd_boost, PAL_SMOKE_L);
                put_px(fb, base_x + 6 + p1, base_y - 5 - spd_boost, PAL_SMOKE_L);
            }
            if (ply->warn_smoke) {
                int32_t puff = (int32_t)(session->rain_tick % 6u);
                fill_rect(fb, ply_x - 13 - puff, ply_y - 8 - (puff / 2), 8, 5, PAL_SMOKE_L);
                fill_rect(fb, ply_x + 5 + puff, ply_y - 7 - (puff / 2), 7, 4, PAL_SMOKE_D);
                put_px(fb, ply_x - 16 - puff, ply_y - 10, PAL_SMOKE_L);
                put_px(fb, ply_x + 15 + puff, ply_y - 9, PAL_SMOKE_L);
            }
        } else {
            if (ply->warn_smoke) {
                int32_t puff = (int32_t)(session->frame_count % 6u);
                fill_rect(fb, ply_x - 12 - puff, ply_y - 7 - (puff / 2), 8, 5, PAL_SMOKE_L);
                fill_rect(fb, ply_x + 4 + puff, ply_y - 6 - (puff / 2), 7, 4, PAL_SMOKE_D);
            }
        }
        if (ply->warn_sparks) {
            int32_t sp_x = ply_x + (flip ? -16 : 14);
            put_px(fb, sp_x, ply_y - 4, PAL_SPARK_Y);
            put_px(fb, sp_x + 3, ply_y - 8, PAL_SPARK_O);
            put_px(fb, sp_x - 3, ply_y - 6, PAL_SPARK_Y);
        }
    }

    if (track->weather == RM_WEATHER_RAIN) {
        const uint32_t period = 172u;
        uint32_t t = (uint32_t)session->rain_tick;
        for (uint32_t i = 0u; i < 28u; ++i) {
            uint32_t spd = 4u + (i & 1u);
            uint32_t phase = t * spd + i * 29u;
            uint32_t cycle = phase / period;
            int32_t y_head = 24 + (int32_t)(phase % period);
            int32_t x_base = (int32_t)((i * 73u + cycle * 53u + 17u) % (uint32_t)RM_SCREEN_W);
            int32_t x = (x_base - ((y_head - 24) >> 2) + RM_SCREEN_W) % RM_SCREEN_W;
            if (y_head >= 24 && y_head < 196) put_px(fb, x, y_head, PAL_SMOKE_D);
            if (y_head - 1 >= 24 && y_head - 1 < 196) put_px(fb, x, y_head - 1, PAL_SMOKE_D);
            int32_t xt = (x + 1 < RM_SCREEN_W) ? (x + 1) : 0;
            if (y_head - 2 >= 24 && y_head - 2 < 196) put_px(fb, xt, y_head - 2, PAL_CLOUD_SHADE);
            if (y_head - 3 >= 24 && y_head - 3 < 196) put_px(fb, xt, y_head - 3, PAL_CLOUD_SHADE);
        }
    }

    draw_hud(session, fb);
}
