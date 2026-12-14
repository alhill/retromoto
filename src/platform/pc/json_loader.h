#ifndef RM_PC_JSON_LOADER_H
#define RM_PC_JSON_LOADER_H

#include "../../core/types.h"
#include <stdbool.h>
#include <stdint.h>

bool rm_json_load_bikes(const char *path, RmBikeSpec *out_bikes, uint8_t *out_count);

bool rm_json_load_pilots(const char *path,
                         const RmBikeSpec *bikes,
                         uint8_t bike_count,
                         RmPilotSpec *out_pilots,
                         uint8_t *out_count);

bool rm_json_load_track(const char *path,
                        RmTrackDef *out_def,
                        RmTrackSection *out_sections,
                        uint16_t max_sections);

uint8_t rm_json_load_all_tracks(const char *dir_path,
                                RmTrackDef *out_defs,
                                RmTrackSection out_sections[][RM_MAX_SECTIONS],
                                uint8_t max_tracks);

#endif /* RM_PC_JSON_LOADER_H */
