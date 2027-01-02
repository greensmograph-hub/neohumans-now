// The finer detail of a costume, packed into Costume::extra for the body shader (kBodyFS in
// shaders.h, which unpacks it with the same numbers). Styles are positions in the lists in
// assets/data/creator.txt.
#pragma once
#include <array>
#include "gfx/renderer.h"

namespace neo {

using Bitmap16 = std::array<uint16_t, 16>;   // rows from the top, lowest bit on the left

enum Finish { Cloth, Satin, Gloss, MetalFinish, Glowing };

struct CostumeDetail {
  Color second = rgb(0xffffff), eyes = rgb(0x4a6a8a), emblem = rgb(0xffffff), paint = rgb(0xb02030), skirt = rgb(0x303038);
  int cut = 0, belt = 1, backing = 0, brow = 1, beard = 0, marks = 0;
  int legPattern = 0, armPattern = 0, gloves = 0, boots = 0, skirtStyle = 0;
  int finish[6] = {};               // torso, legs, gloves, boots, mask, skirt
  bool lipstick = false, glowEyes = false, glowEmblem = false, glowTrim = false, bald = false;
  bool realEyes = false;            // the close-up body, whose eyes are geometry
  float legCover = 1;               // share of the leg covered before skin shows; 0 for a leotard
  float skirtLength = 0;
  float emblemSize = .042f;         // half its width, as a share of the body's height
  Bitmap16 picture{};

  void pack(Vec4 e[8]) const {
    auto put = [](Color c, int w) { const Vec3 v = toVec3(c); return Vec4{v.x, v.y, v.z, float(w)}; };
    int f = 0;
    for (int i = 0; i < 6; i++) f |= (finish[i] & 7) << (i * 3);
    e[0] = put(second, (cut & 15) | (belt & 15) << 4 | (backing & 15) << 8 | (brow & 7) << 12 | (beard & 7) << 15 | (marks & 15) << 20);
    e[1] = put(eyes, (legPattern & 31) | (armPattern & 31) << 5 | (gloves & 15) << 10 | (boots & 15) << 14 | (skirtStyle & 15) << 18 | int(lipstick) << 23);
    e[2] = put(emblem, f | int(glowEyes) << 18 | int(glowEmblem) << 19 | int(glowTrim) << 20 | int(bald) << 21 | int(realEyes) << 23);
    e[3] = put(paint, 0); e[3].w = legCover;
    e[4] = put(skirt, 0); e[4].w = skirtLength;
    float* word = &e[5].x;          // the picture, 24 bits to a float, which holds them exactly
    for (int w = 0; w < 11; w++) { uint32_t bits = 0; for (int b = 0; b < 24; b++) { const int i = w * 24 + b; if (i < 256 && (picture[size_t(i / 16)] >> (i % 16) & 1)) bits |= 1u << b; } word[w] = float(bits); }
    word[11] = emblemSize;
  }
};

}  // namespace neo
