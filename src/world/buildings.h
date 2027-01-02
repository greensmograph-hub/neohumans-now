// Building shapes. Each function returns a voxel volume whose front door faces -z.
// To add a kind of building: write a function here and use it in city.cpp.
#pragma once
#include "core/random.h"
#include "voxel/volume.h"
namespace neo {
Volume makeHouse(Rng& r, int w, int d);
Volume makeShop(Rng& r, int w, int d);
Volume makeApartment(Rng& r, int w, int d);
Volume makeOffice(Rng& r, int w, int d);
Volume makeBank(Rng& r, int w, int d);
Volume makeWarehouse(Rng& r, int w, int d);
}
