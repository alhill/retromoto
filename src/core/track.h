#ifndef RM_CORE_TRACK_H
#define RM_CORE_TRACK_H

#include "types.h"

typedef struct {
    uint16_t seg_index;
    fx16_t seg_t;
    fx16_t curve;
    fx16_t slope;
    fx16_t y_world;
    fx16_t grip_mod;
    fx16_t banking;
} RmTrackSample;

bool rm_track_validate_def(const RmTrackDef *def);
bool rm_track_build(RmTrack *out_track, const RmTrackDef *def);
fx16_t rm_track_wrap_z(const RmTrack *track, fx16_t z);
void rm_track_sample(const RmTrack *track, fx16_t z, RmTrackSample *out);

#endif /* RM_CORE_TRACK_H */
