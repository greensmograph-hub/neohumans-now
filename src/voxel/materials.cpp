#include "voxel/materials.h"

namespace neo {
using P = Pattern;
static const Material kTable[mat::Count] = {
    {"air", rgb(0), P::Plain, 0, 0},
    {"concrete", rgb(0xa9a59b), P::Concrete, 60, mat::Char},
    {"concrete_dark", rgb(0x7d7b76), P::Concrete, 60, mat::Char},
    {"asphalt", rgb(0x4d4e52), P::Concrete, 50, mat::Char},
    {"brick_red", rgb(0x8d4a38), P::Brick, 42, mat::Char},
    {"brick_brown", rgb(0x6f4936), P::Brick, 42, mat::Char},
    {"brick_tan", rgb(0xb08d62), P::Brick, 42, mat::Char},
    {"stucco_cream", rgb(0xd8c9a0), P::Concrete, 30, mat::Char},
    {"stucco_white", rgb(0xd9d6cb), P::Concrete, 30, mat::Char},
    {"stucco_yellow", rgb(0xd0ab63), P::Concrete, 30, mat::Char},
    {"stucco_blue", rgb(0x8aa3b0), P::Concrete, 30, mat::Char},
    {"stucco_pink", rgb(0xc4937f), P::Concrete, 30, mat::Char},
    {"siding_white", rgb(0xd6d4cc), P::Planks, 20, mat::Char},
    {"siding_green", rgb(0x7f947c), P::Planks, 20, mat::Char},
    {"siding_grey", rgb(0x8b9097), P::Planks, 20, mat::Char},
    {"wood_dark", rgb(0x5b3d28), P::Planks, 18, mat::Char},
    {"wood_light", rgb(0x9a6b40), P::Planks, 18, mat::Char},
    {"roof_tile", rgb(0xa55a3c), P::Tiles, 22, mat::Char},
    {"shingle", rgb(0x4c4b4d), P::Shingles, 20, mat::Char},
    {"shingle_red", rgb(0x6a4238), P::Shingles, 20, mat::Char},
    {"roof_gravel", rgb(0x8f8a80), P::Concrete, 35, mat::Char},
    {"trim", rgb(0xe4dfd0), P::Plain, 25, mat::Char},
    {"glass", rgb(0x4f6f86), P::Glass, 4, mat::Char},
    {"glass_lit", rgb(0xd8b56a), P::Glass, 4, mat::Char},
    {"door", rgb(0x6b3a22), P::Planks, 15, mat::Char},
    {"metal", rgb(0x9aa3a8), P::Metal, 70, mat::Char},
    {"metal_dark", rgb(0x3c4247), P::Metal, 70, mat::Char},
    {"floor", rgb(0x8a6f52), P::Planks, 30, mat::Char},
    {"plaster", rgb(0xc2b8a4), P::Plain, 16, mat::Char},
    {"steel", rgb(0x6b5a4c), P::Metal, 110, mat::Char},
    {"awning", rgb(0xa8392f), P::Plain, 6, mat::Char},
    {"awning_blue", rgb(0x2f5f8f), P::Plain, 6, mat::Char},
    {"gold", rgb(0xe0b040), P::Metal, 80, mat::Gold},
    {"leaf", rgb(0x55803a), P::Foliage, 3, mat::Char},
    {"leaf_dark", rgb(0x3b6234), P::Foliage, 3, mat::Char},
    {"leaf_palm", rgb(0x6b8f3c), P::Foliage, 3, mat::Char},
    {"trunk", rgb(0x57402c), P::Planks, 25, mat::Char},
    {"trunk_palm", rgb(0x85705a), P::Planks, 25, mat::Char},
    {"char", rgb(0x2b2724), P::Concrete, 14, mat::Char},
    {"rubble", rgb(0x8b867c), P::Concrete, 25, mat::Char},
    {"rubble_brick", rgb(0x80523f), P::Concrete, 25, mat::Char},
    {"stone", rgb(0x8b8880), P::Concrete, 62, mat::Char},
    {"stone_dark", rgb(0x67655f), P::Concrete, 62, mat::Char},
    {"sandstone", rgb(0xc98a52), P::Concrete, 44, mat::Char},
    {"sandstone_red", rgb(0xa9573a), P::Concrete, 44, mat::Char},
    {"sandstone_pale", rgb(0xdcb483), P::Concrete, 44, mat::Char},
    {"snow_cap", rgb(0xe9eef4), P::Plain, 5, mat::Char},
    {"moss", rgb(0x5f8038), P::Foliage, 20, mat::Char},
    {"leaf_gold", rgb(0xd39a2c), P::Foliage, 3, mat::Char},
    {"cactus", rgb(0x4f8a4a), P::Plain, 10, mat::Char},
    {"birch_bark", rgb(0xd8d4c8), P::Plain, 25, mat::Char},
    {"dead_wood", rgb(0x8d7c68), P::Planks, 15, mat::Char},
    {"canvas", rgb(0x8c7a4e), P::Plain, 6, mat::Char},
    {"tint_a", rgb(0xffffff), P::Plain, 20, mat::Char},
    {"tint_b", rgb(0xffffff), P::Plain, 20, mat::Char},
    {"tire", rgb(0x1d1d1f), P::Plain, 20, mat::Char},
    {"chrome", rgb(0xb9c0c4), P::Metal, 20, mat::Char},
    {"lamp_glow", rgb(0xffe2a0), P::Glow, 5, mat::Char},
    {"red_glow", rgb(0xff4030), P::Glow, 5, mat::Char},
    {"skin", rgb(0xc89070), P::Plain, 5, mat::Char},
    {"black", rgb(0x17181b), P::Plain, 20, mat::Char},
    {"white", rgb(0xe8e6e0), P::Plain, 20, mat::Char},
    {"yellow", rgb(0xe6b422), P::Plain, 20, mat::Char},
    {"red", rgb(0xb8281f), P::Plain, 20, mat::Char},
    {"cyan_glow", rgb(0x60e0ff), P::Glow, 20, mat::Char},
    {"canopy_glass", rgb(0x29475d), P::Canopy, 4, mat::Char},
    {"bone", rgb(0xd8ccae), P::Plain, 30, mat::Char},
    {"thatch", rgb(0xa5854a), P::Shingles, 12, mat::Char},
    {"bark", rgb(0x54402c), P::Planks, 42, mat::Char},
    {"leaf_jungle", rgb(0x2f7434), P::Foliage, 3, mat::Char},
    {"leaf_lime", rgb(0x86a834), P::Foliage, 3, mat::Char},
    {"hide", rgb(0xa8552e), P::Plain, 8, mat::Char},
    {"chitin", rgb(0x6d4a78), P::Chitin, 36, mat::Char},
    {"chitin_dark", rgb(0x3a2b48), P::Chitin, 40, mat::Char},
    {"resin", rgb(0xb4662c), P::Chitin, 22, mat::Char},
    {"hive_glow", rgb(0xc4f03c), P::Glow, 6, mat::Char},
    {"plate_dark", rgb(0x343a42), P::Plates, 80, mat::Char},
    {"plate_light", rgb(0x8c969c), P::Plates, 80, mat::Char},
    {"plate_rust", rgb(0x96552f), P::Plates, 62, mat::Char},
    {"hot_glow", rgb(0xff7a26), P::Glow, 20, mat::Char},
    {"coral_red", rgb(0xdd5c4c), P::Coral, 26, mat::Char},
    {"coral_violet", rgb(0x9a58b4), P::Coral, 26, mat::Char},
    {"coral_gold", rgb(0xe6a63e), P::Coral, 26, mat::Char},
    {"nacre", rgb(0xe2d8d6), P::Metal, 46, mat::Char},
    {"kelp", rgb(0x57702a), P::Foliage, 3, mat::Char},
    {"sea_glass", rgb(0x3f9c9c), P::Glass, 6, mat::Char},
    {"brick_black", rgb(0x4a4750), P::Brick, 44, mat::Char},
    {"slate_roof", rgb(0x343c4e), P::Shingles, 22, mat::Char},
    {"gravestone", rgb(0x777b80), P::Concrete, 50, mat::Char},
    {"ghost_glow", rgb(0x7cf0cc), P::Glow, 6, mat::Char},
    {"stained_glass", rgb(0xc8486a), P::Glass, 4, mat::Char},
    {"leaf_black", rgb(0x3c4636), P::Foliage, 3, mat::Char},
};
const Material& material(uint8_t id) { return kTable[id < mat::Count ? id : 0]; }
float voxelKg(uint8_t id) {
  if (!id) return 0;
  switch (material(id).pattern) {
    case P::Brick: case P::Tiles: return 15;
    case P::Concrete: return 18;
    case P::Planks: case P::Shingles: return 5;
    case P::Metal: return 28;
    case P::Foliage: return 1;
    case P::Glass: case P::Canopy: case P::Glow: return 5;
    case P::Plates: return 28;
    case P::Chitin: case P::Coral: return 12;
    case P::Plain: return 8;
  }
  return 8;
}
}  // namespace neo
