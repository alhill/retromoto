#ifndef RM_CORE_SPRITES_H
#define RM_CORE_SPRITES_H

#ifndef RM_HAS_SGDK_TYPES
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

typedef enum {
    RM_SPR_PLAYER_STRAIGHT_0 = 0,
    RM_SPR_PLAYER_STRAIGHT_1 = 1,
    RM_SPR_PLAYER_LEAN_1 = 2,
    RM_SPR_PLAYER_LEAN_1_B = 3,
    RM_SPR_PLAYER_LEAN_2 = 4,
    RM_SPR_PLAYER_LEAN_2_B = 5,
    RM_SPR_PLAYER_LEAN_3 = 6,
    RM_SPR_PLAYER_LEAN_3_B = 7,
    RM_SPR_PLAYER_BUMP = 8,
    RM_SPR_PLAYER_CRASH_0 = 9,
    RM_SPR_PLAYER_CRASH_1 = 10,
    RM_SPR_PLAYER_CRASH_2 = 11,
    RM_SPR_PLAYER_COUNT = 12
} RmPlayerSpriteId;

#define RM_RIVAL_LOD_COUNT 10

typedef struct {
    uint8_t width;
    uint8_t height;
    uint8_t pivot_x;
    uint8_t pivot_y;
    const uint8_t *pixels; /* 0 = transparent, 1..15 = palette offset */
} RmSpriteFrame;

void rm_sprites_init(void);

const RmSpriteFrame *rm_sprites_get_player(RmPlayerSpriteId id);
const RmSpriteFrame *rm_sprites_get_rival_lod(uint8_t lod);

void rm_sprites_override_player_frame(RmPlayerSpriteId id, const RmSpriteFrame *frame);
void rm_sprites_override_rival_lod(uint8_t lod, const RmSpriteFrame *frame);

#endif /* RM_CORE_SPRITES_H */
