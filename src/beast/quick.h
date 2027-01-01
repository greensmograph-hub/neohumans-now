// Quick choices: a whole creature as a short list of traits, each with a few options to step through.
// Every trait reads its option from the recipe and writes it back, so nothing extra is saved and the
// sliders and the quick choices always agree. Add a trait by adding one entry in quick.cpp.
#pragma once
#include <functional>
#include "beast/beast.h"

namespace neo {

enum class BeastGroup : uint8_t { Body, Limbs, Head, Parts, Skin, Fighting, Count };
const std::vector<std::string>& groupNames();

struct QuickTrait {
  BeastGroup group;
  std::string name;
  std::vector<std::string> options;
  std::function<int(const Beast&)> now;        // -1 when the recipe matches none of the options, -2 when it has nothing to choose for
  std::function<void(Beast&, int)> set;
};
// The stock is where whole coats of paint come from.
std::vector<QuickTrait> quickTraits(const std::vector<Beast>& stock);
void stepTrait(const QuickTrait& t, Beast& b, int by);

// New dice for one group of choices. Everything outside the group stays exactly as it was.
Beast reroll(const Beast& b, BeastGroup group, uint32_t seed, const std::vector<Beast>& stock);

}  // namespace neo
