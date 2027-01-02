// Who lives in a place, and what it does to the look of it. A Habitat is one block of assets/data/habitats.txt:
// the ground, plants, street furniture, buildings and light of one people. The human city is the absence of one.
//
// It shows in two strengths. A people's own home is theirs from the ground up, with their own buildings. A place
// they merely hold keeps the buildings it had, by number and by block, and everything else changes round them.
#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "core/datafile.h"
#include "core/math.h"

namespace neo {

enum class Ground : uint8_t;
enum class PropType : uint8_t;

struct Habitat {
  template <class T> using Mix = std::vector<std::pair<T, float>>;   // things, and how likely each is
  std::string id, name, people, title, text;      // title: how a battle there is announced
  Vec3 sun, sky, bounce, water{1, 1, 1};           // the light; gfx/renderer.h has the usual one
  std::vector<std::pair<Ground, Ground>> ground;   // what each kind of natural ground turns into
  Ground floor{}, patch{}, creep{}, path{};        // at home: the ground and patches in it; over streets they hold; ways at home
  float spread = .4f;                              // share of the streets that the creep has covered
  uint8_t coat = 0; float coated = .4f;            // a voxel material on the walls and roofs of places they hold
  float wander = 3, width = 6;                     // how far their ways stray from a straight line, and how wide they are
  float pools = 0, growth = .3f;                   // share of blocks at home that are ponds; how thickly things grow
  bool orderly = false;                            // their buildings line up
  std::map<PropType, Mix<PropType>> swap;          // what stands in the place of a human thing; Count for nothing
  Mix<PropType> grow;
  PropType lamp{};
  std::vector<std::string> great, homes;           // buildings, from world/dwellings.h
};
using Habitats = std::map<std::string, Habitat>;

bool readHabitat(const DataBlock& b, Habitats& out, std::vector<std::string>& errors);   // false: not a block of this kind
Habitats loadHabitats(const std::string& file, std::vector<std::string>& errors);

}  // namespace neo
