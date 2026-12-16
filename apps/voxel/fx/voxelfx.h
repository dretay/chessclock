#pragma once
#include <stdint.h>
enum {
    OAK_LOG,
    OAK_PLANKS,
    STONE,
    STONE_BRICKS,
    COPPER_INGOT,
    BLOCK_OF_COPPER,
    BIRCH_LOG,
    BIRCH_PLANKS,
    SPRUCE_LOG,
    SPRUCE_PLANKS,
    BRICK,
    BRICKS,
    SAND,
    SANDSTONE,
    RED_SAND,
    RED_SANDSTONE,
    SNOWBALL,
    SNOW_BLOCK,
    PRISMARINE_SHARD,
    PRISMARINE_CRYSTALS,
    PRISMARINE,
    SEA_LANTERN,
    NETHER_QUARTZ,
    BLOCK_OF_QUARTZ,
    IRON_INGOT,
    BLOCK_OF_IRON,
    GOLD_INGOT,
    BLOCK_OF_GOLD,
    LAPIS_LAZULI,
    BLOCK_OF_LAPIS,
    ANDESITE,
    POLISHED_ANDESITE,
    GRASS,
    NMATERIALS
};
enum { T_GRASS, T_DESERT, T_SNOW, T_WATER, T_CREEK };
typedef struct {
    int x, y, z, m;
} Block;
int voxel_bench(uint32_t *dst, const uint8_t *art, int bytes);
void voxel_model(uint32_t *dst, int terrain, const Block *blocks, int total, int count, int moving);
void voxel_icon(uint32_t *dst, int x, int y, int size, int material);
/* During assembly, voxel_model caches the last block separately. The
   returned rectangle bounds its entire descent and the light spill. */
void voxel_place(uint32_t *pixels, const uint32_t *base, int lift, int rect[4]);
