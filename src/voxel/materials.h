// Every voxel is one byte: an index into this table. 0 is air.
#pragma once
#include <cstdint>
#include "core/math.h"

namespace neo {

enum class Pattern : uint8_t { Plain, Brick, Planks, Tiles, Shingles, Concrete, Glass, Metal, Foliage, Glow, Canopy, Chitin, Plates, Coral };

struct Material {
  const char* name;
  Color color;
  Pattern pattern;
  float strength;  // blast force needed to remove it
  uint8_t charred; // what it turns into when scorched but not removed
};

namespace mat {
enum : uint8_t {
  Air = 0,
  Concrete, ConcreteDark, Asphalt, BrickRed, BrickBrown, BrickTan, StuccoCream, StuccoWhite, StuccoYellow, StuccoBlue, StuccoPink,
  SidingWhite, SidingGreen, SidingGrey, WoodDark, WoodLight, RoofTile, Shingle, ShingleRed, RoofGravel, Trim, Glass, GlassLit, Door, Metal, MetalDark,
  Floor, Plaster, Steel, Awning, AwningBlue, Gold, Leaf, LeafDark, LeafPalm, Trunk, TrunkPalm,
  Char, Rubble, RubbleBrick,
  Stone, StoneDark, Sandstone, SandstoneRed, SandstonePale, SnowCap, Moss, LeafGold, CactusGreen, BirchBark, DeadWood, Canvas,
  // Model-only materials. TintA and TintB take the colour given when the model is drawn.
  TintA, TintB, Tire, Chrome, LampGlow, RedGlow, Skin, Black, White, Yellow, Red, CyanGlow, CanopyGlass,
  // What the other peoples build with and grow: assets/data/habitats.txt.
  BoneWhite, Thatch, Bark, LeafJungle, LeafLime, Hide,
  Chitin, ChitinDark, Resin, HiveGlow,
  PlateDark, PlateLight, PlateRust, HotGlow,
  CoralRed, CoralViolet, CoralGold, Nacre, Kelp, SeaGlass,
  BrickBlack, SlateRoof, GraveStone, GhostGlow, StainedGlass, LeafBlack,
  Count
};
}

const Material& material(uint8_t id);
float voxelKg(uint8_t id);   // what one 25 cm block weighs, allowing for hollow walls

}  // namespace neo
