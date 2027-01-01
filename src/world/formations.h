// Shapes for the wild: rock that can be shot to pieces, and what people build out there.
// Each returns a voxel volume. Its lowest `kSunk` layers go below the ground, so a slope never
// leaves a gap underneath. To add one: write a function here and place it in wilds.cpp.
#pragma once
#include "core/random.h"
#include "voxel/volume.h"
namespace neo {
constexpr int kSunk = 6;   // layers, 1.5 m
enum class RockKind { Granite, Red };   // grey with moss or snow on top, or desert strata
// Sizes are in metres. cap: what lies on upward faces, or 0 for bare rock.
Volume makePillar(Rng& r, RockKind k, float radius, float height, uint8_t cap);   // top-heavy hoodoos in Red, tapering stacks in Granite
Volume makeArch(Rng& r, RockKind k, float span, float height, uint8_t cap);
Volume makeCrag(Rng& r, RockKind k, float radius, float height, uint8_t cap);     // a lump of bedrock with a broken outline
Volume makeCabin(Rng& r);        // door faces -z
Volume makeWatchtower(Rng& r);
Volume makeTent(Rng& r);
}
