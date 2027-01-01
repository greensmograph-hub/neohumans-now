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
// Out of the list only. Its skin stays loaded, since a battle may still be drawing it.
void Bestiary::drop(const std::string& id) { beasts_.erase(std::remove_if(beasts_.begin(), beasts_.end(), [&](auto& b) { return b.id == id; }), beasts_.end()); }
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
  s.glow = l.glow; s.silhouette = l.silhouette; s.flash = l.flash; s.scale = d.scale; s.blink = m.blink(); s.outline = int(l.outline);
  r.skin(s);
}

void drawBeastFace(Renderer& r, const Beast& b, float x, float y, float s) {
  const float k = s / 16;
  const SkinPaint& p = b.paint;
  const BeastHead& h = b.head;
  auto box = [&](float a, float c, float w, float t, Color col) { r.rect(x + a * k, y + c * k, w * k, t * k, col); };
  const Color dark = mix(p.base, rgb(0x080808), .45f), pale = mix(p.base, rgb(0xffffff), .12f);
  box(0, 0, 16, 16, mix(p.mark, rgb(0x182024), .7f));
  box(3, 11, 10, 5, dark);
  const bool tall = h.ears == Ears::Long;
  if (h.ears != Ears::None) for (float e : {3.f, 10.5f}) { box(e, tall ? 0.f : 2.f, 2.5f, tall ? 6.f : 4.f, p.base); box(e + .7f, tall ? 1.f : 3.f, 1.1f, 2, p.belly); }
  for (auto& q : b.parts) if (q.kind == PartKind::Horns || q.kind == PartKind::Antlers) for (float e : {2.f, 12.5f}) { box(e, 0, 1.5f, 5, p.horn); if (q.kind == PartKind::Antlers) box(e - 1, 1, 3.5f, 1, p.horn); }
  box(4, 4, 8, 7, pale);
  const float eye = h.eyeSide > .7f ? 4.2f : 5.2f;
  if (h.eyes > 2) for (int i = 0; i < h.eyes; i++) box(4.6f + float(i % 4) * 1.8f, 5 + float(i / 4) * 1.6f, 1.1f, 1.1f, p.eye);
  else if (h.eyes) { box(eye, 6, 1.8f, 1.5f, p.eye); box(16 - eye - 1.8f, 6, 1.8f, 1.5f, p.eye); box(eye + .7f, 6, .6f, 1.5f, rgb(0x080808)); box(16 - eye - 1.3f, 6, .6f, 1.5f, rgb(0x080808)); }
  switch (h.mouth) {
    case Mouth::Beak: box(6.5f, 8, 3, 3, p.horn); box(7.2f, 11, 1.6f, 1.6f, p.horn); break;
    case Mouth::Mandibles: box(5, 10, 1.4f, 4, p.horn); box(9.6f, 10, 1.4f, 4, p.horn); break;
    case Mouth::Trunk: box(6.8f, 8, 2.4f, 7, dark); box(4.6f, 10, 1, 4, p.horn); box(10.4f, 10, 1, 4, p.horn); break;
    case Mouth::None: break;
    default:
      box(5, 8.5f, 6, 4, mix(p.belly, p.base, .4f)); box(5.4f, 10.6f, 5.2f, 1.2f, rgb(0x4a1414));
      if (h.teeth > .1f) for (float t : {5.7f, 7.f, 8.4f, 9.7f}) box(t, 10.6f, .6f, .8f, rgb(0xf0ead8));
      box(7, 8.5f, 2, 1, dark);
  }
}

}  // namespace neo
