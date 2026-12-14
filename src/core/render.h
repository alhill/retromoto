#ifndef RM_CORE_RENDER_H
#define RM_CORE_RENDER_H

#include "types.h"
#include "hal.h"

void rm_render_init_palette(RmFramebuffer *fb, RmSurfaceCondition cond);
void rm_render_init_palette_weather(RmFramebuffer *fb, RmWeather weather);
void rm_render_apply_track_theme(RmFramebuffer *fb, const RmTrack *track, uint8_t *out_kerb_count);
void rm_render_frame(const RmSession *session, RmFramebuffer *fb);

/* Shared primitive helpers for menu_render.c */
void rm_fb_fill_rect(RmFramebuffer *fb, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t col);
void rm_fb_draw_text(RmFramebuffer *fb, int32_t x, int32_t y, const char *str, uint8_t col);
void rm_fb_draw_text_scaled(RmFramebuffer *fb, int32_t x, int32_t y, const char *str, uint8_t col, int32_t scale);
void rm_fb_draw_line_2px(RmFramebuffer *fb, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t col);

#endif /* RM_CORE_RENDER_H */
