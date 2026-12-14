#include <stddef.h>
#include "sprites.h"
#include "../../generated/static_sprites.h"

static const RmSpriteFrame *s_player_overrides[RM_SPR_PLAYER_COUNT];
static const RmSpriteFrame *s_rival_overrides[RM_RIVAL_LOD_COUNT];

void rm_sprites_init(void) {
    /* Sprites are pre-compiled from assets/ into generated/static_sprites.c */
}

const RmSpriteFrame *rm_sprites_get_player(RmPlayerSpriteId id) {
    if ((int32_t)id < 0 || (int32_t)id >= RM_SPR_PLAYER_COUNT) {
        id = RM_SPR_PLAYER_STRAIGHT_0;
    }
    if (s_player_overrides[id] != NULL) {
        return s_player_overrides[id];
    }
    return &g_static_player_sprites[id];
}

const RmSpriteFrame *rm_sprites_get_rival_lod(uint8_t lod) {
    if (lod >= RM_RIVAL_LOD_COUNT) {
        lod = RM_RIVAL_LOD_COUNT - 1u;
    }
    if (s_rival_overrides[lod] != NULL) {
        return s_rival_overrides[lod];
    }
    return &g_static_rival_sprites[lod];
}

void rm_sprites_override_player_frame(RmPlayerSpriteId id, const RmSpriteFrame *frame) {
    if ((int32_t)id >= 0 && (int32_t)id < RM_SPR_PLAYER_COUNT) {
        s_player_overrides[id] = frame;
    }
}

void rm_sprites_override_rival_lod(uint8_t lod, const RmSpriteFrame *frame) {
    if (lod < RM_RIVAL_LOD_COUNT) {
        s_rival_overrides[lod] = frame;
    }
}
