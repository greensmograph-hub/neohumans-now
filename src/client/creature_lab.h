#pragma once
#include "client/figure.h"
#include "core/random.h"

namespace neo {
class CreatureLab {
 public:
  CreatureLab(Looks& looks, uint32_t seed, int index);
  bool frame(Renderer& r, const InputState& in, float dt, int w, int h);
  const DataBlock& design() const { return traits; }
 private:
  Looks& looks;
  const Bestiary& book;
  DataBlock traits;
  std::vector<DataBlock> history;
  Rng rng;
  int preset=0, page=0, row=0, slot=1;
  float angle=.48f, zoom=1, clock=0;
  bool walking=false;
  std::string status;
  void choose(int i);
  void edit(int step);
  void remember();
  void restore();
  void file(bool save);
  void stage(Renderer& r,int w,int h,float scale);
};
}
