#pragma once
#include "client/looks.h"
#include "core/random.h"

namespace neo {

// Drafts are copies. Editing a draft never changes units in the paused game.
class QuickMenu {
 public:
  enum Result { Editing, Start, Back };
  QuickMenu(const Defs& defs, const Bestiary& book, uint32_t seed, const Catalog& catalog = {});
  void refresh(const Bestiary& book, const DataBlock* lab);
  Result frame(Renderer& r, Looks& looks, const InputState& in, float dt, int w, int h);
  Result key(Key k, bool coarse=false);
  const std::vector<UnitDef>& squad() const { return players_; }
  const std::vector<UnitDef>& foes() const { return enemies_; }
 private:
  Rng rng_;
  std::vector<UnitDef> lists_[4], players_, enemies_;
  UnitDef pick_;
  DataBlock labDesign_, baseLook_;
  std::vector<DataBlock> suits_, crossroads_, mantles_;
  std::vector<std::string> fabrics_, capes_, weaves_;
  Vec3 capeChain_[6]{};
  int lastCape_=-1;
  float lastScale_=0;
  bool gearPage_=false;
  Key collectionKey_=Key::O;
  const std::vector<DataBlock>& collection() const {
    return collectionKey_==Key::M ? mantles_ : collectionKey_==Key::J ? crossroads_ : suits_;
  }
  int suit_=0;
  bool rear_=false;
  int tab_=0, row_=0, kit_=0;
  float time_=0;
  std::string notice_;
  void choose(int tab, int row);
  UnitDef randomHero();
  void add(bool enemy);
  float nativeHeight(const UnitDef& unit) const;
  void resize(UnitDef& unit, int steps);
  void preview(Renderer& r, Looks& looks, int w, int h, float scale, float dt);
};
}
