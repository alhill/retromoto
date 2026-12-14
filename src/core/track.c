#include "track.h"

bool rm_track_validate_def(const RmTrackDef *def) {
    if (def == NULL || def->sections == NULL) {
        return false;
    }
    if (def->section_count == 0u || def->section_count > RM_MAX_SECTIONS) {
        return false;
    }
    if (def->base_grip < FX_FROM_MILLI(300) || def->base_grip > FX_FROM_MILLI(1500)) {
        return false;
    }
    if (def->laps_default == 0u || def->laps_default > 20u) {
        return false;
    }

    int32_t total_fine = 0;
    fx16_t net_elev = 0;
    for (uint16_t i = 0; i < def->section_count; ++i) {
        const RmTrackSection *s = &def->sections[i];
        if (s->length_m < RM_SEG_LENGTH_M || s->length_m > FX_FROM_INT(2000)) {
            return false;
        }
        if (fx_abs(s->curve) > FX_FROM_INT(2)) {
            return false;
        }
        if (fx_abs(s->slope) > FX_FROM_MILLI(300)) {
            return false;
        }
        if (s->grip_mod < FX_FROM_MILLI(300) || s->grip_mod > FX_FROM_MILLI(1500)) {
            return false;
        }
        if (fx_abs(s->banking) > FX_FROM_MILLI(800)) {
            return false;
        }

        int32_t segs = FX_ROUND_INT(fx_div(s->length_m, RM_SEG_LENGTH_M));
        if (segs < 1) {
            segs = 1;
        }
        total_fine += segs;
        net_elev += fx_mul(s->length_m, s->slope);
    }

    if (total_fine <= 0 || total_fine > RM_MAX_ROAD_SEGS) {
        return false;
    }
    /* Loop elevation must close within 0.25m */
    if (fx_abs(net_elev) > FX_FROM_MILLI(250)) {
        return false;
    }
    return true;
}

bool rm_track_build(RmTrack *out_track, const RmTrackDef *def) {
    if (out_track == NULL || !rm_track_validate_def(def)) {
        return false;
    }

    rm_memset(out_track, 0, sizeof(*out_track));
    rm_strncpy(out_track->id, def->id, sizeof(out_track->id));
    rm_strncpy(out_track->name, def->name, sizeof(out_track->name));
    rm_strncpy(out_track->gp_name, def->gp_name, sizeof(out_track->gp_name));
    rm_strncpy(out_track->country_code, def->country_code, sizeof(out_track->country_code));
    rm_strncpy(out_track->lap_record, def->lap_record, sizeof(out_track->lap_record));
    out_track->real_length_m = def->real_length_m;
    out_track->condition = def->condition;
    out_track->weather = (def->condition == RM_SURFACE_WET) ? RM_WEATHER_RAIN : RM_WEATHER_SUNNY;
    out_track->base_grip = def->base_grip;
    out_track->laps_default = def->laps_default;
    out_track->section_count = def->section_count;
    out_track->seg_length_m = RM_SEG_LENGTH_M;

    uint16_t seg_idx = 0;
    fx16_t y_accum = 0;

    for (uint16_t i = 0; i < def->section_count; ++i) {
        const RmTrackSection *src = &def->sections[i];
        out_track->sections[i] = *src;

        int32_t count = FX_ROUND_INT(fx_div(src->length_m, RM_SEG_LENGTH_M));
        if (count < 1) {
            count = 1;
        }
        fx16_t dy = fx_mul(RM_SEG_LENGTH_M, src->slope);

        for (int32_t k = 0; k < count && seg_idx < RM_MAX_ROAD_SEGS; ++k) {
            RmRoadSeg *dst = &out_track->segs[seg_idx];
            dst->curve = src->curve;
            dst->slope = src->slope;
            dst->y_world = y_accum;
            dst->grip_mod = src->grip_mod;
            dst->banking = src->banking;
            dst->prop_flags = RM_PROP_NONE;

            if (seg_idx == 0u) {
                dst->prop_flags |= RM_PROP_START_GANTRY;
            } else if ((seg_idx % 25u) == 0u) {
                dst->prop_flags |= RM_PROP_DISTANCE_POST;
            }
            if (fx_abs(src->curve) > FX_FROM_MILLI(200) && (k % 3) == 1) {
                dst->prop_flags |= (src->curve > 0) ? RM_PROP_CHEVRON_RIGHT : RM_PROP_CHEVRON_LEFT;
            }

            y_accum += dy;
            seg_idx++;
        }
    }

    out_track->seg_count = seg_idx;
    out_track->total_length_m = fx_mul(FX_FROM_INT((int32_t)seg_idx), RM_SEG_LENGTH_M);

    /* Procedurally integrate 2D minimap geometry from segment curve & length (2-pass, 0 temp RAM) */
    fx16_t cx = 0;
    fx16_t cy = 0;
    fx16_t init_heading = FX_FROM_INT(((int32_t)def->map_start_heading_deg * 1024) / 360);
    fx16_t heading = init_heading; /* 1024 units = 360 deg in Q16.16 */
    fx16_t min_x = 0, max_x = 0, min_y = 0, max_y = 0;

    /* 30 segs * curve 0.75 * 11.378 = 256.0 (exact 90-degree turn) */
    const fx16_t curve_to_ang = FX_FROM_MILLI(11378);

    for (uint16_t i = 0; i < seg_idx; ++i) {
        if (cx < min_x) min_x = cx;
        if (cx > max_x) max_x = cx;
        if (cy < min_y) min_y = cy;
        if (cy > max_y) max_y = cy;

        heading += fx_mul(out_track->segs[i].curve, curve_to_ang);
        int32_t ang = FX_ROUND_INT(heading);
        cx += fx_mul(fx_sin(ang), RM_SEG_LENGTH_M);
        cy -= fx_mul(fx_cos(ang), RM_SEG_LENGTH_M);
    }

    fx16_t span_x = max_x - min_x;
    fx16_t span_y = max_y - min_y;
    if (span_x < FX_ONE) span_x = FX_ONE;
    if (span_y < FX_ONE) span_y = FX_ONE;

    const int32_t pad = 4;
    const fx16_t avail_w = FX_FROM_INT(RM_MINIMAP_W - pad * 2);
    const fx16_t avail_h = FX_FROM_INT(RM_MINIMAP_H - pad * 2);
    fx16_t scale_x = fx_div(avail_w, span_x);
    fx16_t scale_y = fx_div(avail_h, span_y);
    fx16_t scale = fx_min(scale_x, scale_y);

    int32_t draw_w = FX_ROUND_INT(fx_mul(span_x, scale));
    int32_t draw_h = FX_ROUND_INT(fx_mul(span_y, scale));
    int32_t off_x = (RM_MINIMAP_W - draw_w) / 2;
    int32_t off_y = (RM_MINIMAP_H - draw_h) / 2;

    cx = 0;
    cy = 0;
    heading = init_heading;
    for (uint16_t i = 0; i < seg_idx; ++i) {
        int32_t px = off_x + FX_ROUND_INT(fx_mul(cx - min_x, scale));
        int32_t py = off_y + FX_ROUND_INT(fx_mul(cy - min_y, scale));
        if (px < 1) px = 1;
        if (px > RM_MINIMAP_W - 2) px = RM_MINIMAP_W - 2;
        if (py < 1) py = 1;
        if (py > RM_MINIMAP_H - 2) py = RM_MINIMAP_H - 2;
        out_track->minimap_pts[i].x = (int8_t)px;
        out_track->minimap_pts[i].y = (int8_t)py;

        heading += fx_mul(out_track->segs[i].curve, curve_to_ang);
        int32_t ang = FX_ROUND_INT(heading);
        cx += fx_mul(fx_sin(ang), RM_SEG_LENGTH_M);
        cy -= fx_mul(fx_cos(ang), RM_SEG_LENGTH_M);
    }

    return true;
}

fx16_t rm_track_wrap_z(const RmTrack *track, fx16_t z) {
    fx16_t len = track->total_length_m;
    if (len <= 0) {
        return 0;
    }
    while (z < 0) {
        z += len;
    }
    while (z >= len) {
        z -= len;
    }
    return z;
}

void rm_track_sample(const RmTrack *track, fx16_t z, RmTrackSample *out) {
    if (track == NULL || out == NULL || track->seg_count == 0u) {
        return;
    }
    fx16_t wz = rm_track_wrap_z(track, z);
    fx16_t seg_pos = (track->seg_length_m == RM_SEG_LENGTH_M)
                         ? (wz >> 2)
                         : fx_div(wz, track->seg_length_m);
    int32_t i0 = FX_TO_INT(seg_pos);
    if (i0 < 0) i0 = 0;
    if (i0 >= (int32_t)track->seg_count) i0 = (int32_t)track->seg_count - 1;
    uint16_t idx0 = (uint16_t)i0;
    uint16_t idx1 = (uint16_t)((idx0 + 1u) % track->seg_count);
    fx16_t t = seg_pos - FX_FROM_INT(i0);

    const RmRoadSeg *s0 = &track->segs[idx0];
    const RmRoadSeg *s1 = &track->segs[idx1];

    out->seg_index = idx0;
    out->seg_t = t;
    out->curve = fx_lerp(s0->curve, s1->curve, t);
    out->slope = fx_lerp(s0->slope, s1->slope, t);
    /* Handle wrap-around elevation cleanly */
    fx16_t y1 = (idx1 == 0u) ? (s0->y_world + fx_mul(track->seg_length_m, s0->slope)) : s1->y_world;
    out->y_world = fx_lerp(s0->y_world, y1, t);
    out->grip_mod = fx_lerp(s0->grip_mod, s1->grip_mod, t);
    out->banking = fx_lerp(s0->banking, s1->banking, t);
}
