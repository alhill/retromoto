#include "json_loader.h"
#include "../../core/track.h"
#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *p;
} JsonCursor;

static fx16_t double_to_fx16(double v) {
    double scaled = v * 65536.0;
    if (scaled >= 2147483647.0) return FX_MAX;
    if (scaled <= -2147483648.0) return FX_MIN;
    return (fx16_t)llround(scaled);
}

static char *read_entire_file(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    long sz = ftell(fp);
    if (sz <= 0 || sz > 1048576L) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) {
        fclose(fp);
        return NULL;
    }
    size_t nread = fread(buf, 1u, (size_t)sz, fp);
    fclose(fp);
    buf[nread] = '\0';
    return buf;
}

static void skip_ws(JsonCursor *c) {
    while (*c->p != '\0' && isspace((unsigned char)*c->p)) {
        c->p++;
    }
}

static bool expect_char(JsonCursor *c, char ch) {
    skip_ws(c);
    if (*c->p != ch) return false;
    c->p++;
    return true;
}

static bool parse_string(JsonCursor *c, char *out, size_t max_len) {
    skip_ws(c);
    if (*c->p != '"') return false;
    c->p++;
    size_t i = 0;
    while (*c->p != '\0' && *c->p != '"') {
        char ch = *c->p++;
        if (ch == '\\' && *c->p != '\0') {
            char esc = *c->p++;
            if (esc == 'n') ch = '\n';
            else if (esc == 't') ch = '\t';
            else ch = esc;
        }
        if (i + 1 < max_len) {
            out[i++] = ch;
        }
    }
    if (*c->p != '"') return false;
    c->p++;
    if (max_len > 0) out[i] = '\0';
    return true;
}

static bool parse_number(JsonCursor *c, double *out_val) {
    skip_ws(c);
    char *endptr = NULL;
    double val = strtod(c->p, &endptr);
    if (endptr == c->p) return false;
    c->p = endptr;
    *out_val = val;
    return true;
}

static bool parse_bool(JsonCursor *c, bool *out_val) {
    skip_ws(c);
    if (strncmp(c->p, "true", 4) == 0) {
        c->p += 4;
        *out_val = true;
        return true;
    }
    if (strncmp(c->p, "false", 5) == 0) {
        c->p += 5;
        *out_val = false;
        return true;
    }
    return false;
}

static bool skip_value(JsonCursor *c);

static bool skip_array(JsonCursor *c) {
    if (!expect_char(c, '[')) return false;
    skip_ws(c);
    if (*c->p == ']') {
        c->p++;
        return true;
    }
    for (;;) {
        if (!skip_value(c)) return false;
        skip_ws(c);
        if (*c->p == ',') {
            c->p++;
            continue;
        }
        if (*c->p == ']') {
            c->p++;
            return true;
        }
        return false;
    }
}

static bool skip_object(JsonCursor *c) {
    if (!expect_char(c, '{')) return false;
    skip_ws(c);
    if (*c->p == '}') {
        c->p++;
        return true;
    }
    char key[64];
    for (;;) {
        if (!parse_string(c, key, sizeof(key))) return false;
        if (!expect_char(c, ':')) return false;
        if (!skip_value(c)) return false;
        skip_ws(c);
        if (*c->p == ',') {
            c->p++;
            continue;
        }
        if (*c->p == '}') {
            c->p++;
            return true;
        }
        return false;
    }
}

static bool skip_value(JsonCursor *c) {
    skip_ws(c);
    char ch = *c->p;
    if (ch == '"') {
        char dummy[128];
        return parse_string(c, dummy, sizeof(dummy));
    }
    if (ch == '{') return skip_object(c);
    if (ch == '[') return skip_array(c);
    if (ch == 't' || ch == 'f') {
        bool b;
        return parse_bool(c, &b);
    }
    if (strncmp(c->p, "null", 4) == 0) {
        c->p += 4;
        return true;
    }
    double d;
    return parse_number(c, &d);
}

static bool parse_name_field(JsonCursor *c,
                             char *dst,
                             size_t dst_sz,
                             bool *has_free,
                             bool is_free) {
    char tmp[64];
    if (!parse_string(c, tmp, sizeof(tmp))) return false;
#ifdef RM_OFFICIAL_NAMES
    (void)has_free;
    if (!is_free) rm_strncpy(dst, tmp, dst_sz);
#else
    if (is_free) {
        rm_strncpy(dst, tmp, dst_sz);
        *has_free = true;
    } else if (!*has_free) {
        rm_strncpy(dst, tmp, dst_sz);
    }
#endif
    return true;
}

static bool parse_bike_obj(JsonCursor *c, RmBikeSpec *out) {
    memset(out, 0, sizeof(*out));
    if (!expect_char(c, '{')) return false;
    skip_ws(c);
    if (*c->p == '}') {
        c->p++;
        return false;
    }

    char key[64];
    bool has_name_free = false;
    for (;;) {
        if (!parse_string(c, key, sizeof(key))) return false;
        if (!expect_char(c, ':')) return false;

        if (strcmp(key, "id") == 0) {
            if (!parse_string(c, out->id, sizeof(out->id))) return false;
        } else if (strcmp(key, "name") == 0) {
            if (!parse_name_field(c, out->name, sizeof(out->name), &has_name_free, false)) return false;
        } else if (strcmp(key, "name_free") == 0) {
            if (!parse_name_field(c, out->name, sizeof(out->name), &has_name_free, true)) return false;
        } else if (strcmp(key, "top_speed_kmh") == 0) {
            double v;
            if (!parse_number(c, &v)) return false;
            out->top_speed_kmh = double_to_fx16(v);
        } else if (strcmp(key, "accel") == 0) {
            double v;
            if (!parse_number(c, &v)) return false;
            out->accel = double_to_fx16(v);
        } else if (strcmp(key, "braking") == 0) {
            double v;
            if (!parse_number(c, &v)) return false;
            out->braking = double_to_fx16(v);
        } else if (strcmp(key, "grip") == 0) {
            double v;
            if (!parse_number(c, &v)) return false;
            out->grip = double_to_fx16(v);
        } else if (strcmp(key, "endurance") == 0) {
            double v;
            if (!parse_number(c, &v)) return false;
            out->endurance_max = double_to_fx16(v);
        } else if (strcmp(key, "gear_ratios") == 0) {
            if (!expect_char(c, '[')) return false;
            for (int g = 0; g < 6; ++g) {
                double v;
                if (!parse_number(c, &v)) return false;
                out->gear_top_ratio[g] = double_to_fx16(v);
                skip_ws(c);
                if (g < 5 && !expect_char(c, ',')) return false;
            }
            if (!expect_char(c, ']')) return false;
        } else {
            if (!skip_value(c)) return false;
        }

        skip_ws(c);
        if (*c->p == ',') {
            c->p++;
            continue;
        }
        if (*c->p == '}') {
            c->p++;
            return out->id[0] != '\0' && out->top_speed_kmh > 0;
        }
        return false;
    }
}

bool rm_json_load_bikes(const char *path, RmBikeSpec *out_bikes, uint8_t *out_count) {
    char *text = read_entire_file(path);
    if (!text) return false;
    JsonCursor c = {text};
    *out_count = 0;

    bool ok = expect_char(&c, '{');
    char key[64];
    while (ok) {
        skip_ws(&c);
        if (*c.p == '}') {
            c.p++;
            break;
        }
        if (!parse_string(&c, key, sizeof(key)) || !expect_char(&c, ':')) {
            ok = false;
            break;
        }
        if (strcmp(key, "bikes") == 0) {
            if (!expect_char(&c, '[')) {
                ok = false;
                break;
            }
            while (*c.p != '\0') {
                skip_ws(&c);
                if (*c.p == ']') {
                    c.p++;
                    break;
                }
                if (*out_count >= RM_MAX_BIKES || !parse_bike_obj(&c, &out_bikes[*out_count])) {
                    ok = false;
                    break;
                }
                (*out_count)++;
                skip_ws(&c);
                if (*c.p == ',') c.p++;
            }
        } else {
            if (!skip_value(&c)) {
                ok = false;
                break;
            }
        }
        skip_ws(&c);
        if (*c.p == ',') c.p++;
    }

    free(text);
    return ok && (*out_count > 0u);
}

static uint16_t hex_to_md_cram(const char *hex) {
    if (!hex) return RM_MD_COLOR(7, 1, 1);
    if (hex[0] == '#') hex++;
    if (strlen(hex) < 6) return RM_MD_COLOR(7, 1, 1);
    unsigned int r8 = 0, g8 = 0, b8 = 0;
    if (sscanf(hex, "%2x%2x%2x", &r8, &g8, &b8) != 3) {
        return RM_MD_COLOR(7, 1, 1);
    }
    uint16_t r3 = (uint16_t)((r8 * 7u + 127u) / 255u);
    uint16_t g3 = (uint16_t)((g8 * 7u + 127u) / 255u);
    uint16_t b3 = (uint16_t)((b8 * 7u + 127u) / 255u);
    return RM_MD_COLOR(r3, g3, b3);
}

static bool parse_pilot_colors(JsonCursor *c, RmPilotSpec *out) {
    if (!expect_char(c, '{')) return false;
    char key[32];
    char val[16];
    for (;;) {
        skip_ws(c);
        if (*c->p == '}') {
            c->p++;
            return true;
        }
        if (!parse_string(c, key, sizeof(key)) || !expect_char(c, ':')) return false;
        if (!parse_string(c, val, sizeof(val))) return false;
        if (strcmp(key, "primary") == 0) out->color_primary = hex_to_md_cram(val);
        else if (strcmp(key, "sec1") == 0) out->color_sec1 = hex_to_md_cram(val);
        else if (strcmp(key, "sec2") == 0) out->color_sec2 = hex_to_md_cram(val);
        else if (strcmp(key, "sec3") == 0) out->color_sec3 = hex_to_md_cram(val);
        skip_ws(c);
        if (*c->p == ',') c->p++;
    }
}

static bool parse_pilot_obj(JsonCursor *c, const RmBikeSpec *bikes, uint8_t bike_count, RmPilotSpec *out) {
    memset(out, 0, sizeof(*out));
    rm_strncpy(out->country_code, "ES", sizeof(out->country_code));
    out->color_primary = RM_MD_COLOR(6, 1, 1);
    out->color_sec1 = RM_MD_COLOR(7, 7, 7);
    out->color_sec2 = RM_MD_COLOR(1, 1, 1);
    out->color_sec3 = RM_MD_COLOR(7, 6, 0);
    if (!expect_char(c, '{')) return false;
    char key[64];
    char bike_id[24] = {0};
    bool has_name_free = false;
    bool has_tag_free = false;
    bool has_team_free = false;

    for (;;) {
        skip_ws(c);
        if (*c->p == '}') {
            c->p++;
            break;
        }
        if (!parse_string(c, key, sizeof(key)) || !expect_char(c, ':')) return false;

        if (strcmp(key, "id") == 0) {
            if (!parse_string(c, out->id, sizeof(out->id))) return false;
        } else if (strcmp(key, "name") == 0) {
            if (!parse_name_field(c, out->name, sizeof(out->name), &has_name_free, false)) return false;
        } else if (strcmp(key, "name_free") == 0) {
            if (!parse_name_field(c, out->name, sizeof(out->name), &has_name_free, true)) return false;
        } else if (strcmp(key, "tag") == 0) {
            if (!parse_name_field(c, out->tag, sizeof(out->tag), &has_tag_free, false)) return false;
        } else if (strcmp(key, "tag_free") == 0) {
            if (!parse_name_field(c, out->tag, sizeof(out->tag), &has_tag_free, true)) return false;
        } else if (strcmp(key, "team") == 0) {
            if (!parse_name_field(c, out->team_name, sizeof(out->team_name), &has_team_free, false)) return false;
        } else if (strcmp(key, "team_free") == 0) {
            if (!parse_name_field(c, out->team_name, sizeof(out->team_name), &has_team_free, true)) return false;
        } else if (strcmp(key, "country_code") == 0) {
            if (!parse_string(c, out->country_code, sizeof(out->country_code))) return false;
        } else if (strcmp(key, "bike_id") == 0) {
            if (!parse_string(c, bike_id, sizeof(bike_id))) return false;
        } else if (strcmp(key, "skill") == 0) {
            double v;
            if (!parse_number(c, &v)) return false;
            out->skill = double_to_fx16(v);
        } else if (strcmp(key, "aggression") == 0) {
            double v;
            if (!parse_number(c, &v)) return false;
            out->aggression = double_to_fx16(v);
        } else if (strcmp(key, "livery_id") == 0) {
            double v;
            if (!parse_number(c, &v)) return false;
            out->livery_id = (uint8_t)llround(v);
        } else if (strcmp(key, "number") == 0) {
            double v;
            if (!parse_number(c, &v)) return false;
            out->number = (uint8_t)llround(v);
        } else if (strcmp(key, "champ_pos") == 0) {
            double v;
            if (!parse_number(c, &v)) return false;
            out->champ_pos = (uint8_t)llround(v);
        } else if (strcmp(key, "livery_pattern") == 0) {
            double v;
            if (!parse_number(c, &v)) return false;
            out->livery_pattern = (uint8_t)llround(v);
        } else if (strcmp(key, "colors") == 0) {
            if (!parse_pilot_colors(c, out)) return false;
        } else if (strcmp(key, "is_player") == 0) {
            if (!parse_bool(c, &out->is_player)) return false;
        } else {
            if (!skip_value(c)) return false;
        }

        skip_ws(c);
        if (*c->p == ',') c->p++;
    }

    for (uint8_t i = 0; i < bike_count; ++i) {
        if (strcmp(bikes[i].id, bike_id) == 0) {
            out->bike_index = i;
            return out->id[0] != '\0';
        }
    }
    return false;
}

bool rm_json_load_pilots(const char *path,
                         const RmBikeSpec *bikes,
                         uint8_t bike_count,
                         RmPilotSpec *out_pilots,
                         uint8_t *out_count) {
    char *text = read_entire_file(path);
    if (!text) return false;
    JsonCursor c = {text};
    *out_count = 0;

    bool ok = expect_char(&c, '{');
    char key[64];
    while (ok) {
        skip_ws(&c);
        if (*c.p == '}') {
            c.p++;
            break;
        }
        if (!parse_string(&c, key, sizeof(key)) || !expect_char(&c, ':')) {
            ok = false;
            break;
        }
        if (strcmp(key, "pilots") == 0) {
            if (!expect_char(&c, '[')) {
                ok = false;
                break;
            }
            while (*c.p != '\0') {
                skip_ws(&c);
                if (*c.p == ']') {
                    c.p++;
                    break;
                }
                if (*out_count >= RM_MAX_PILOTS ||
                    !parse_pilot_obj(&c, bikes, bike_count, &out_pilots[*out_count])) {
                    ok = false;
                    break;
                }
                (*out_count)++;
                skip_ws(&c);
                if (*c.p == ',') c.p++;
            }
        } else {
            if (!skip_value(&c)) {
                ok = false;
                break;
            }
        }
        skip_ws(&c);
        if (*c.p == ',') c.p++;
    }

    free(text);
    return ok && (*out_count >= 2u);
}

static bool parse_section_obj(JsonCursor *c, RmTrackSection *out) {
    memset(out, 0, sizeof(*out));
    out->grip_mod = FX_ONE;
    if (!expect_char(c, '{')) return false;
    char key[64];
    for (;;) {
        skip_ws(c);
        if (*c->p == '}') {
            c->p++;
            return out->length_m > 0;
        }
        if (!parse_string(c, key, sizeof(key)) || !expect_char(c, ':')) return false;
        if (strcmp(key, "length") == 0) {
            double v;
            if (!parse_number(c, &v)) return false;
            out->length_m = double_to_fx16(v);
        } else if (strcmp(key, "curve") == 0) {
            double v;
            if (!parse_number(c, &v)) return false;
            out->curve = double_to_fx16(v);
        } else if (strcmp(key, "slope") == 0) {
            double v;
            if (!parse_number(c, &v)) return false;
            out->slope = double_to_fx16(v);
        } else if (strcmp(key, "grip_mod") == 0) {
            double v;
            if (!parse_number(c, &v)) return false;
            out->grip_mod = double_to_fx16(v);
        } else if (strcmp(key, "banking") == 0) {
            double v;
            if (!parse_number(c, &v)) return false;
            out->banking = double_to_fx16(v);
        } else {
            if (!skip_value(c)) return false;
        }
        skip_ws(c);
        if (*c->p == ',') c->p++;
    }
}

bool rm_json_load_track(const char *path,
                        RmTrackDef *out_def,
                        RmTrackSection *out_sections,
                        uint16_t max_sections) {
    char *text = read_entire_file(path);
    if (!text) return false;
    memset(out_def, 0, sizeof(*out_def));
    out_def->base_grip = FX_ONE;
    out_def->laps_default = 3u;
    out_def->sections = out_sections;

    JsonCursor c = {text};
    bool ok = expect_char(&c, '{');
    char key[64];
    bool has_name_free = false;
    while (ok) {
        skip_ws(&c);
        if (*c.p == '}') {
            c.p++;
            break;
        }
        if (!parse_string(&c, key, sizeof(key)) || !expect_char(&c, ':')) {
            ok = false;
            break;
        }
        if (strcmp(key, "id") == 0) {
            if (!parse_string(&c, out_def->id, sizeof(out_def->id))) ok = false;
        } else if (strcmp(key, "name") == 0) {
            if (!parse_name_field(&c, out_def->name, sizeof(out_def->name), &has_name_free, false)) ok = false;
        } else if (strcmp(key, "name_free") == 0) {
            if (!parse_name_field(&c, out_def->name, sizeof(out_def->name), &has_name_free, true)) ok = false;
        } else if (strcmp(key, "gp_name") == 0) {
            if (!parse_string(&c, out_def->gp_name, sizeof(out_def->gp_name))) ok = false;
        } else if (strcmp(key, "country_code") == 0) {
            if (!parse_string(&c, out_def->country_code, sizeof(out_def->country_code))) ok = false;
        } else if (strcmp(key, "lap_record") == 0) {
            if (!parse_string(&c, out_def->lap_record, sizeof(out_def->lap_record))) ok = false;
        } else if (strcmp(key, "real_length_m") == 0) {
            double v;
            if (!parse_number(&c, &v)) ok = false;
            out_def->real_length_m = (uint16_t)llround(v);
        } else if (strcmp(key, "surface") == 0) {
            char surf[16];
            if (!parse_string(&c, surf, sizeof(surf))) ok = false;
            out_def->condition = (strcmp(surf, "wet") == 0) ? RM_SURFACE_WET : RM_SURFACE_DRY;
        } else if (strcmp(key, "base_grip") == 0) {
            double v;
            if (!parse_number(&c, &v)) ok = false;
            out_def->base_grip = double_to_fx16(v);
        } else if (strcmp(key, "laps_default") == 0) {
            double v;
            if (!parse_number(&c, &v)) ok = false;
            out_def->laps_default = (uint8_t)llround(v);
        } else if (strcmp(key, "map_start_heading_deg") == 0) {
            double v;
            if (!parse_number(&c, &v)) ok = false;
            out_def->map_start_heading_deg = (int16_t)llround(v);
        } else if (strcmp(key, "segments") == 0) {
            if (!expect_char(&c, '[')) {
                ok = false;
                break;
            }
            while (*c.p != '\0') {
                skip_ws(&c);
                if (*c.p == ']') {
                    c.p++;
                    break;
                }
                if (out_def->section_count >= max_sections ||
                    !parse_section_obj(&c, &out_sections[out_def->section_count])) {
                    ok = false;
                    break;
                }
                out_def->section_count++;
                skip_ws(&c);
                if (*c.p == ',') c.p++;
            }
        } else {
            if (!skip_value(&c)) ok = false;
        }
        skip_ws(&c);
        if (*c.p == ',') c.p++;
    }

    free(text);
    if (out_def->gp_name[0] == '\0') {
        rm_strncpy(out_def->gp_name, out_def->name, sizeof(out_def->gp_name));
    }
    if (out_def->country_code[0] == '\0') {
        rm_strncpy(out_def->country_code, "ES", sizeof(out_def->country_code));
    }
    if (out_def->lap_record[0] == '\0') {
        rm_strncpy(out_def->lap_record, "1:35.000", sizeof(out_def->lap_record));
    }
    return ok && rm_track_validate_def(out_def);
}

static int cmp_str_ptr(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

uint8_t rm_json_load_all_tracks(const char *dir_path,
                                RmTrackDef *out_defs,
                                RmTrackSection out_sections[][RM_MAX_SECTIONS],
                                uint8_t max_tracks) {
    DIR *dir = opendir(dir_path);
    if (!dir) return 0u;

    char *names[RM_MAX_TRACKS];
    uint8_t name_count = 0u;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL && name_count < max_tracks) {
        size_t len = strlen(ent->d_name);
        if (len > 5u && strcmp(ent->d_name + len - 5u, ".json") == 0) {
            names[name_count] = (char *)malloc(len + 1u);
            if (names[name_count]) {
                memcpy(names[name_count], ent->d_name, len + 1u);
                name_count++;
            }
        }
    }
    closedir(dir);

    qsort(names, name_count, sizeof(char *), cmp_str_ptr);

    uint8_t loaded = 0u;
    char full_path[512];
    for (uint8_t i = 0u; i < name_count; ++i) {
        snprintf(full_path, sizeof(full_path), "%s/%s", dir_path, names[i]);
        if (rm_json_load_track(full_path, &out_defs[loaded], out_sections[loaded], RM_MAX_SECTIONS)) {
            loaded++;
        }
        free(names[i]);
    }
    return loaded;
}
