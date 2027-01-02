// What peoples other than humans build, as voxel volumes. Which people builds which is up to
// assets/data/habitats.txt; this only knows the shapes, by name. To add one: write a function in
// dwellings.cpp and give it a line in kShapes.
#pragma once
#include <string>
#include "core/random.h"
#include "voxel/volume.h"
namespace neo {
// The way in faces -z. sunk: layers of foundation below the ground, for uneven land. Empty for a name it does not know.
Volume makeDwelling(const std::string& shape, Rng& r, int sunk = 0);
std::string dwellingName(const std::string& shape);   // as the player reads it
bool isDwelling(const std::string& shape);
}
