#ifndef SPRITE_H
#define SPRITE_H

#include "global.h"

typedef struct {
    u8 index;
    u8 duration;
    union {
        u8 raw;
        struct {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__ /* be_bitfields.py: GBA bit layout */
            struct __attribute__((scalar_storage_order("little-endian"))) {
            u8 unk : 6;
            u8 hFlip : 1;
            u8 vFlip : 1;
            };
#else
            u8 unk : 6;
            u8 hFlip : 1;
            u8 vFlip : 1;
#endif
        } PACKED b;
    } PACKED spriteSettings;
    union {
        u8 raw;
        struct {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__ /* be_bitfields.py: GBA bit layout */
            struct __attribute__((scalar_storage_order("little-endian"))) {
            u8 extraFrameIndex : 6;
            u8 unk : 1;
            u8 endOfAnimation : 1;
            };
#else
            u8 extraFrameIndex : 6;
            u8 unk : 1;
            u8 endOfAnimation : 1;
#endif
        } PACKED b;
    } PACKED frameSettings;
} PACKED Frame;

typedef struct {
    u8 numGfxTiles;
    u16 gfxTileIndex;
} FrameGfxData;

/* Read in place from the ROM as well as from compiled tables: GBA byte
 * order either way (GBA_LE_STRUCT). */
typedef struct GBA_LE_STRUCT {
    u16 palette;
    u8 animIndex;
    u8 unk;
} SpriteLoadData;

#endif // SPRITE_H
