#include "client/beasts.h"

namespace neo {

void Bestiary::load(const std::vector<DataBlock>& data, std::vector<std::string>& errors) {
  for (auto& b : readBeasts(data, errors, beasts_)) put(b);
}
void Bestiary::put(const Beast& b) {
  bool known = false;
  for (auto& k : beasts_) if (k.id == b.id) { k = b; known = true; }
  if (!known) beasts_.push_back(b);
  if (auto i = kinds_.find(b.id); i != kinds_.end()) { i->second->recipe = b; i->second->shape = {}; }   // rebuilt when next asked for
}
const Beast* Bestiary::find(const std::string& id) const {
  for (auto& b : beasts_) if (b.id == id) return &b;
  return nullptr;
}
const BeastKind* Bestiary::kind(Renderer& r, const std::string& id) {
  auto& k = kinds_[id];
  if (!k) {
    const Beast* b = find(id);
    if (!b) return nullptr;
    k = std::make_unique<BeastKind>();
    k->recipe = *b;
  }
  if (k->shape.skeleton.bones.empty()) buildKind(r, *k);
  return k.get();
}

void buildKind(Renderer& r, BeastKind& k) {
  k.shape = buildShape(k.recipe);
  const int bones = int(k.shape.skeleton.bones.size());
  if (k.skin < 0) k.skin = r.addSkin(k.shape.mesh, bones, k.shape.skeleton.height);
  else r.updateSkin(k.skin, k.shape.mesh, bones, k.shape.skeleton.height);
}

void drawBeast(Renderer& r, const BeastKind& k, BeastMotion& m, const BeastDoing& d, const BeastLight& l) {
  m.step(k.recipe, k.shape.skeleton, d);
  SkinInstance s;
  s.skin = k.skin; s.bones = m.bones().data(); s.paint = &k.recipe.paint;
  s.glow = l.glow; s.silhouette = l.silhouette; s.flash = l.flash; s.scale = d.scale; s.blink = m.blink();
  r.skin(s);
}

}  // namespace neo
