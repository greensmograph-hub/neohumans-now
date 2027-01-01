// A smooth mesh bent by any number of bones, as plain data: src/beast makes them, src/gfx draws them.
#pragma once
#include <vector>
#include "core/math.h"

namespace neo {

constexpr int kMaxSkinBones = 120;

// What a vertex is made of. The skin shader (gfx/skin_shaders.h) paints each one differently.
enum class SkinPart : uint8_t { Hide, Horn, Eye, Mouth, Membrane, Hair, Shell, Glow, Pad };

struct SkinVertex {  // 24 bytes
  Vec3 pos;                            // at rest
  int8_t nx = 0, ny = 127, nz = 0, nw = 0;
  uint8_t bone0 = 0, bone1 = 0, weight0 = 255;
  uint8_t shade = 255;                 // darker in creases and mouths
  uint8_t part = 0;                    // a SkinPart
  uint8_t along = 0, back = 128;       // 0..255 from root to tip, and from belly to back
  uint8_t seed = 0;                    // small differences between horns, plates and hairs
};
struct SkinMesh {
  std::vector<SkinVertex> vertices;
  std::vector<uint16_t> indices;
};

// How it is painted.
struct SkinPaint {
  Color base = rgb(0x6f6a5c), belly = rgb(0xa79d86), mark = rgb(0x37342e), horn = rgb(0xd8ccb0), eye = rgb(0xe8b030), glow = rgb(0x60e0ff);
  int pattern = 0;      // 0 plain, 1 stripes, 2 spots, 3 patches, 4 bands, 5 saddle, 6 speckle
  int surface = 0;      // 0 hide, 1 fur, 2 scales, 3 feathers, 4 chitin, 5 slime, 6 stone, 7 metal, 8 bark
  float patternSize = 1, patternStrength = .8f;
  float glowing = 0;    // 0..1: cracks and markings that shine
  float gloss = .15f;
};

}  // namespace neo
