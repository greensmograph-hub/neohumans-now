#pragma once
#include "world/world.h"

namespace neo {
// City set pieces use a common 12.5 cm grid, centered at ground level.
Volume streetProp(PropType type);
// Those of the other peoples, from JungleTree on, in blocks of propVoxel() metres.
Volume habitatProp(PropType type);
float propVoxel(PropType type);
}
