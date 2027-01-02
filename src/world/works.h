// What the player's institution builds: works in the districts and its own headquarters, as voxel volumes.
// shape is a name from assets/data/institution.txt; for the headquarters it is "hq" and its wings, as in
// "hq lab hangar". To add one: write a function in works.cpp and give it a line in makeWork().
#pragma once
#include <string>
#include "core/random.h"
#include "voxel/volume.h"
namespace neo {
// Fills a lot of w by d voxels (at least 16). Looks good from every side. sunk: layers of foundation below the ground.
Volume makeWork(const std::string& shape, int w, int d, int sunk, uint32_t seed);
}
