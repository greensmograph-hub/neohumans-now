#include "client/looks.h"
#include "client/street_props.h"

namespace neo {
using namespace mat;

bool Looks::load(Renderer& r, const std::string& assets, std::string& error) {
  if (!catalog_.load(assets + "/data/creator.txt", error) || !shapes_.load(assets + "/bodies/human.morph", error)) return false;
  parts_.reference(shapes_.build({}, Detail::Close));
  buildProps(r);
  buildMecha(r);
  buildKaiju(r);
  buildSea(r);
  buildMachines(r);
  return true;
}

BodyShape Looks::shapeOf(const std::string& body, const DataBlock& look) const {
  const DataBlock* preset = catalog_.body(body);
  DataBlock all = preset ? *preset : DataBlock{};
  for (auto& kv : look.values) if (kv.first.rfind("shape.", 0) == 0) setValue(all, kv.first.substr(6), kv.second);
  return shapes_.read(all);
}

Rig& Looks::human(Renderer& r, const std::string& body, const DataBlock& look, bool fine) {
  const BodyShape shape = shapeOf(body, look);
  Garment g;
  g.length = clamp01(look.num("skirt_length", 0));
  g.flare = std::clamp(look.num("skirt_flare", .1f), 0.f, 1.f);
  g.shod = look.num("boot_start", .62f) < .97f;
  const DataBlock* preset = catalog_.body(body);
  const bool crowd = preset && preset->str("detail") == "crowd" && !look.flag("hero");
  // Everyone with the same body shares one mesh.
  std::string key = (fine ? "close" : crowd ? "crowd" : "") + std::to_string(int(g.length * 100)) + "," + std::to_string(int(g.flare * 100)) + (g.shod ? ",shod\n" : "\n");
  shapes_.write(shape, key);
  Rig& rig = rigs_[fine ? "#close" : key];
  if (rig.made == key) return rig;
  const BodyMesh m = shapes_.build(shape, fine ? Detail::Close : crowd ? Detail::Crowd : Detail::Battle, g);
  if (rig.body < 0) rig.body = r.addBody(m); else r.updateBody(rig.body, m);
  rig.baseHeight = m.height;
  std::copy(m.joints, m.joints + kBones, rig.joints);
  std::copy(m.align, m.align + kBones, rig.align);
  rig.fit = parts_.fit(m);
  rig.made = key;
  return rig;
}

Look Looks::make(Renderer& r, const std::string& body, const DataBlock& k, bool fine) {
  Look l;
  const Catalog& cat = catalog_;
  auto g = rigs_.find(body);
  l.rig = g == rigs_.end() || body[0] == '#' ? &human(r, body, k, fine) : &g->second;
  Costume& c = l.costume;
  c.skin = k.color("skin", c.skin); c.hair = k.color("hair", c.hair); c.torso = k.color("torso", c.torso); c.legs = k.color("legs", c.legs);
  c.gloves = k.color("gloves", c.gloves); c.boots = k.color("boots", c.boots); c.accent = k.color("accent", c.accent); c.mask = k.color("mask", c.mask);
  c.maskStyle = cat.style("mask", k, "mask_style"); c.pattern = cat.style("pattern", k, "pattern");
  c.sleeves = k.num("sleeves", 1); c.gloveStart = k.num("glove_start", .6f); c.bootStart = k.num("boot_start", .62f); c.trunks = k.flag("trunks");

  CostumeDetail d;
  d.second = k.color("second", c.legs); d.eyes = k.color("eyes", d.eyes); d.emblem = k.color("emblem_color", c.accent); d.paint = k.color("paint", d.paint); d.skirt = k.color("skirt", d.second);
  d.cut = cat.style("cut", k, "cut"); d.belt = cat.style("belt", k, "belt", 1); d.backing = cat.style("backing", k, "backing");
  d.brow = cat.style("brow", k, "brow", 1); d.beard = cat.style("beard", k, "beard"); d.marks = cat.style("marks", k, "marks");
  d.legPattern = cat.style("pattern", k, "leg_pattern"); d.armPattern = cat.style("pattern", k, "arm_pattern", c.pattern == 1 ? 1 : 0);
  d.gloves = cat.style("glove_style", k, "glove_style"); d.boots = cat.style("boot_style", k, "boot_style"); d.skirtStyle = cat.style("skirt_style", k, "skirt_style");
  static const char* regions[] = {"finish_torso", "finish_legs", "finish_gloves", "finish_boots", "finish_mask", "finish_skirt"};
  for (int i = 0; i < 6; i++) d.finish[i] = cat.style("finish", k, regions[i], i == 4 && c.maskStyle == 3 ? 1 : 0);
  d.lipstick = k.flag("lipstick"); d.glowEyes = k.flag("glow_eyes"); d.glowEmblem = k.flag("glow_emblem"); d.glowTrim = k.flag("glow_trim");
  d.legCover = clamp01(k.num("leg_cover", 1)); d.skirtLength = clamp01(k.num("skirt_length", 0)); d.emblemSize = std::clamp(k.num("emblem_size", .042f), .015f, .08f);
  d.realEyes = fine;
  const std::string hair = k.str("hair_style"), emblem = k.str("emblem");
  d.bald = hair == "bald";
  if (!emblemFromText(emblem, d.picture)) {
    const int n = emblem.empty() || emblem[0] < '0' || emblem[0] > '9' ? 0 : std::atoi(emblem.c_str());
    for (size_t i = 0; i < cat.emblems.size(); i++) if (cat.emblems[i].name == emblem || int(i) + 1 == n) { d.picture = cat.emblems[i].picture; break; }
  }
  d.pack(c.extra);

  const bool person = l.rig->body >= 0;
  l.partA = person ? c.hair : c.torso;
  l.partB = c.accent;
  l.cape = k.find("cape_style") ? cat.style("cape_style", k, "cape_style") : k.find("cape") ? LongCape : NoCape;
  l.capeWeave = cat.style("cape_weave", k, "cape_weave");
  l.capeColor = k.color("cape", l.cape >= Pennant ? c.torso : rgb(0xa02020));
  l.capeLining = k.color("cape_lining", mix(l.capeColor, rgb(0), .35f));
  if (!person) return l;
  const Fit& f = l.rig->fit;
  const int m = c.maskStyle;
  const bool covered = m == 2 || m == 3 || m == 6 || m == 7 || m == 10 || m == 11;
  // Hats and helmets sit right on the scalp, so only the painted hair stays under them.
  const std::string hat = k.str("headgear");
  const bool hatted = hat == "balaclava" || hat == "biker helmet" || hat == "welding mask" || hat == "watch cap" ||
                      hat == "cap" || hat == "wide hat" || hat == "top hat" || hat == "hood" || hat == "winged helm" || hat == "half helm" || hat == "bubble helm";
  if ((!covered && !hatted) || k.flag("hair_out") || hair == "fire") parts_.add(r, "hair_style", hair, fine, f, hair == "fire" ? k.color("hair", rgb(0xff7020)) : c.hair, c.accent, l.extras);
  parts_.add(r, "headgear", k.str("headgear"), fine, f, k.color("headgear_color", c.mask), c.accent, l.extras);
  parts_.add(r, "ears", k.str("ears"), fine, f, k.color("ears_color", covered ? c.mask : k.str("ears") == "elf" ? c.skin : c.hair), c.accent, l.extras);
  parts_.add(r, "shoulders_part", k.str("shoulders_part"), fine, f, k.color("shoulders_color", d.second), c.accent, l.extras);
  parts_.add(r, "wrist_part", k.str("wrist_part"), fine, f, k.color("wrist_color", c.gloves), c.accent, l.extras);
  parts_.add(r, "waist_part", k.str("waist_part"), fine, f, k.color("waist_color", c.legs), c.accent, l.extras);
  parts_.add(r, "shin_part", k.str("shin_part"), fine, f, k.color("shin_color", c.boots), c.accent, l.extras);
  parts_.add(r, "back_part", k.str("back_part"), fine, f, k.color("back_color", d.second), c.accent, l.extras);
  parts_.add(r, "weapon", k.str("weapon"), fine, f, k.color("weapon_color", d.second), c.accent, l.extras);
  parts_.add(r, "offhand", k.str("offhand"), fine, f, k.color("offhand_color", c.torso), c.accent, l.extras);
  l.tail = parts_.tail(r, k.str("tail_part"), fine);
  l.tailA = k.color("tail_color", c.hair); l.tailB = c.accent;
  return l;
}

const Look& Looks::forUnit(Renderer& r, const UnitDef& d) {
  if (auto i = looks_.find(d.id); i != looks_.end()) return i->second;
  return looks_[d.id] = make(r, d.body, d.look, false);
}
Look Looks::closeUp(Renderer& r, const std::string& body, const DataBlock& look) { return make(r, body, look, true); }
Look Looks::preview(Renderer& r, const std::string& body, const DataBlock& look) { return make(r, body, look, false); }

// Ragged foliage is full of holes nobody can see into, and every one of them costs triangles.
// Plugs those that are closed in on four sides or more, over and over, which takes a pine from 12,500 triangles to 4,200.
static void plug(Volume& v, uint8_t leaf) {
  for (int round = 0; round < 6; round++) {
    std::vector<size_t> fill;
    for (int y = 1; y < v.ny - 1; y++) for (int z = 1; z < v.nz - 1; z++) for (int x = 1; x < v.nx - 1; x++) {
      if (v.get(x, y, z)) continue;
      const int shut = !!v.get(x + 1, y, z) + !!v.get(x - 1, y, z) + !!v.get(x, y + 1, z) + !!v.get(x, y - 1, z) + !!v.get(x, y, z + 1) + !!v.get(x, y, z - 1);
      if (shut >= 4) fill.push_back(v.idx(x, y, z));
    }
    if (fill.empty()) return;
    for (size_t i : fill) v.v[i] = leaf;
  }
}

// Patches of the second tint, which the client makes a darker shade of the first.
static void mottle(Volume& v, uint32_t seed) {
  for (int y = 0; y < v.ny; y++) for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++)
    if (v.get(x, y, z) == TintA && valueNoise(float(x) * .3f + float(y) * .2f, float(z) * .3f + float(y) * .25f, seed) > .6f) v.set(x, y, z, TintB);
}

void Looks::buildProps(Renderer& r) {
  const float s = .125f;
  for (int i=int(PropType::FreightCrate); i<int(PropType::Count); ++i) {
    const bool city=i<int(PropType::JungleTree);
    Volume v=city ? streetProp(PropType(i)) : habitatProp(PropType(i));
    if (i==int(PropType::JungleTree)) plug(v,LeafDark);
    if (i==int(PropType::Yew)) plug(v,LeafBlack);
    if (i==int(PropType::CoralTree)) plug(v,CoralRed);
    props_[i]=r.addModel(v,propVoxel(PropType(i)),{v.nx*.5f,0,v.nz*.5f});
  }
  auto wheels = [](Volume& v, int z0, int z1) { for (int z : {z0, z1}) for (int x : {0, v.nx - 2}) { v.box(x, 0, z, x + 1, 4, z + 4, Tire); for (int c : {z, z + 4}) for (int y : {0, 4}) v.box(x, y, c, x + 1, y, c, Air); v.set(x ? x + 1 : x, 2, z + 2, Chrome); } };
  {
    Volume v(15, 12, 36);
    v.box(0, 2, 0, 14, 6, 35, TintA); v.box(0, 2, 0, 14, 2, 35, Black); v.box(1, 7, 10, 13, 10, 27, Glass); v.box(1, 11, 12, 13, 11, 25, TintA);
    for (int z : {10, 18, 27}) for (int x : {1, 13}) v.box(x, 7, z, x, 10, z, TintA);
    v.box(0, 6, 0, 14, 6, 1, Air); v.box(0, 4, 35, 2, 5, 35, White); v.box(12, 4, 35, 14, 5, 35, White); v.box(0, 4, 0, 2, 5, 0, Red); v.box(12, 4, 0, 14, 5, 0, Red);
    v.box(3, 3, 35, 11, 3, 35, Chrome); wheels(v, 4, 27);
    props_[int(PropType::Sedan)] = r.addModel(v, s, {7.5f, 0, 18});
  }
  {
    Volume v(16, 17, 38);
    v.box(0, 2, 0, 15, 15, 31, TintA); v.box(0, 2, 30, 15, 8, 37, TintA); v.box(1, 9, 31, 14, 14, 33, Glass); v.box(0, 2, 0, 15, 2, 37, Black);
    for (int x : {0, 15}) { v.box(x, 9, 24, x, 13, 29, Glass); v.box(x, 9, 4, x, 13, 20, TintB); }
    v.box(0, 5, 37, 2, 6, 37, White); v.box(13, 5, 37, 15, 6, 37, White); v.box(0, 5, 0, 1, 7, 0, Red); v.box(14, 5, 0, 15, 7, 0, Red); v.box(1, 16, 1, 14, 16, 29, TintA); wheels(v, 5, 28);
    props_[int(PropType::Van)] = r.addModel(v, s, {8, 0, 19});
  }
  {
    Volume v(16, 14, 40);
    v.box(0, 3, 0, 15, 7, 39, TintA); v.box(1, 5, 1, 14, 8, 16, Air); v.box(1, 4, 1, 14, 4, 16, MetalDark); v.box(1, 8, 18, 14, 12, 29, Glass); v.box(1, 13, 19, 14, 13, 28, TintA); v.box(1, 8, 17, 14, 12, 17, TintA);
    v.box(0, 5, 39, 2, 6, 39, White); v.box(13, 5, 39, 15, 6, 39, White); v.box(0, 5, 0, 1, 6, 0, Red); v.box(14, 5, 0, 15, 6, 0, Red); v.box(0, 2, 0, 15, 2, 39, Black); wheels(v, 5, 30);
    props_[int(PropType::Pickup)] = r.addModel(v, s, {8, 0, 20});
  }
  {
    Volume v(26, 34, 26);
    v.box(12, 0, 12, 13, 17, 13, Trunk);
    v.ellipsoid({13, 22, 13}, {10, 8.5f, 10}, Leaf, 1, .75f); v.ellipsoid({8, 18, 15}, {6, 5, 6}, LeafDark, 2, .8f); v.ellipsoid({18, 19, 9}, {6, 5.5f, 6}, LeafDark, 3, .8f); v.ellipsoid({13, 28, 13}, {6, 4.5f, 6}, Leaf, 4, .7f);
    plug(v, LeafDark);
    props_[int(PropType::Tree)] = r.addModel(v, .2f, {13, 0, 13});
  }
  {
    Volume v(21, 46, 21);
    v.box(10, 0, 10, 10, 20, 10, Trunk);
    for (int y = 7; y < 45; y++) { const int k = (y - 7) % 9; const float rad = (45 - float(y)) * .22f + 1.6f - float(k) * .18f; for (int z = 0; z < 21; z++) for (int x = 0; x < 21; x++) { const float d = length(Vec2{float(x) - 10, float(z) - 10}); if (d < rad && hash2f(x + y * 3, z + y * 7, 5) > .18f + .3f * (d / rad)) v.set(x, y, z, hash2f(x, z + y, 9) < .7f ? LeafDark : Leaf); } }
    plug(v, LeafDark);
    props_[int(PropType::Pine)] = r.addModel(v, .2f, {10.5f, 0, 10.5f});
  }
  {
    Volume v(31, 48, 31);
    for (int y = 0; y < 42; y++) { const int o = y * y / 900; v.set(15 + o, y, 15, TrunkPalm); v.set(16 + o, y, 15, TrunkPalm); if (y < 6) v.set(15 + o, y, 16, TrunkPalm); }
    for (int f = 0; f < 11; f++) { const float a = float(f) * kTau / 11 + .2f; for (float t = 0; t < 13; t += .5f) { const float drop = t * t * .062f; const int x = int(16.5f + std::cos(a) * t), y = int(43 - drop + std::sin(t * .25f) * 2), z = int(15.5f + std::sin(a) * t); v.set(x, y, z, LeafPalm); if (t > 2 && t < 11) { v.set(x + (std::fabs(std::sin(a)) > .6f), y, z + (std::fabs(std::cos(a)) > .6f), LeafPalm); v.set(x, y - 1, z, hash2f(f, int(t * 2), 3) < .5f ? Leaf : LeafPalm); } } }
    props_[int(PropType::Palm)] = r.addModel(v, .17f, {15.5f, 0, 15.5f});
  }
  {
    Volume v(11, 8, 11);
    v.ellipsoid({5.5f, 3, 5.5f}, {5, 4.4f, 5}, Leaf, 1, .7f); v.ellipsoid({4, 2, 4}, {3, 3, 3}, LeafDark, 4, .6f);
    plug(v, LeafDark);
    props_[int(PropType::Bush)] = r.addModel(v, .125f, {5.5f, 0, 5.5f});
  }
  {
    Volume v(7, 50, 14);
    v.box(3, 0, 3, 3, 47, 3, MetalDark); v.box(2, 0, 2, 4, 2, 4, MetalDark); v.box(3, 47, 3, 3, 47, 12, MetalDark); v.box(2, 46, 10, 4, 46, 13, MetalDark); v.box(3, 45, 11, 3, 45, 12, LampGlow);
    props_[int(PropType::Lamp)] = r.addModel(v, .12f, {3.5f, 0, 3.5f});
  }
  {
    Volume v(5, 7, 5);
    v.box(1, 0, 1, 3, 5, 3, TintA); v.box(0, 3, 2, 4, 4, 2, TintA); v.box(2, 3, 0, 2, 4, 4, TintA); v.box(1, 5, 1, 3, 5, 3, White); v.set(2, 6, 2, TintA);
    props_[int(PropType::Hydrant)] = r.addModel(v, .125f, {2.5f, 0, 2.5f});
  }
  {
    Volume v(15, 8, 6);
    v.box(0, 3, 1, 14, 3, 5, WoodLight); v.box(0, 5, 0, 14, 5, 0, WoodLight); v.box(0, 7, 0, 14, 7, 0, WoodLight); for (int x : {1, 13}) { v.box(x, 0, 1, x, 2, 1, MetalDark); v.box(x, 0, 5, x, 2, 5, MetalDark); v.box(x, 3, 0, x, 7, 0, MetalDark); }
    props_[int(PropType::Bench)] = r.addModel(v, .115f, {7.5f, 0, 3});
  }
  {
    Volume v(18, 12, 11);
    v.box(0, 1, 0, 17, 9, 10, TintA); v.box(1, 9, 1, 16, 9, 9, Black); v.box(0, 10, 0, 8, 10, 10, MetalDark); v.box(0, 5, 0, 17, 5, 0, MetalDark); v.box(1, 0, 1, 2, 0, 2, Tire); v.box(15, 0, 8, 16, 0, 9, Tire);
    props_[int(PropType::Dumpster)] = r.addModel(v, .125f, {9, 0, 5.5f});
  }
  {
    Volume v(5, 10, 5);
    v.box(0, 2, 0, 4, 8, 4, TintA); v.box(1, 9, 0, 3, 9, 4, TintA); v.box(0, 0, 0, 0, 1, 0, MetalDark); v.box(4, 0, 0, 4, 1, 0, MetalDark); v.box(0, 0, 4, 0, 1, 4, MetalDark); v.box(4, 0, 4, 4, 1, 4, MetalDark); v.box(1, 7, 4, 3, 7, 4, Black);
    props_[int(PropType::Mailbox)] = r.addModel(v, .125f, {2.5f, 0, 2.5f});
  }
  {
    Volume v(6, 8, 6);
    v.box(0, 0, 0, 5, 7, 5, TintA); for (int x : {0, 5}) for (int z : {0, 5}) v.box(x, 0, z, x, 7, z, Air); v.box(1, 2, 0, 4, 2, 5, MetalDark); v.box(1, 5, 0, 4, 5, 5, MetalDark); v.box(0, 3, 2, 5, 4, 3, Yellow);
    props_[int(PropType::Barrel)] = r.addModel(v, .125f, {3, 0, 3});
  }
  {
    Volume v(7, 9, 7);
    v.ellipsoid({3.5f, 3.5f, 3.5f}, {3.4f, 9, 3.4f}, TintA); v.box(0, 7, 0, 6, 7, 6, MetalDark); v.box(1, 8, 1, 5, 8, 5, Steel);
    for (int y : {2, 5}) for (int x = 0; x < 7; x++) for (int z = 0; z < 7; z++) if (v.get(x, y, z)) v.set(x, y, z, MetalDark);
    props_[int(PropType::TrashCan)] = r.addModel(v, .11f, {3.5f, 0, 3.5f});
  }
  {
    Volume v(16, 11, 14);
    v.ellipsoid({8, 3, 7}, {7.5f, 7, 6.5f}, TintA, 11, .5f);
    mottle(v, 21);
    props_[int(PropType::Rock)] = r.addModel(v, .16f, {8, 0, 7});
  }
  // What grows and lies about in the wild.
  {
    Volume v(22, 16, 19);
    v.ellipsoid({10, 5, 9}, {9.5f, 9, 8}, TintA, 12, .35f); v.ellipsoid({14, 4, 11}, {7, 7, 7}, TintA, 13, .4f);
    for (int y = 0; y < 16; y++) for (int z = 0; z < 19; z++) for (int x = 0; x < 22; x++) if (x + y > 27 || z + y > 26 || y - x > 9) v.set(x, y, z, Air);   // broken faces
    mottle(v, 22);
    props_[int(PropType::Boulder)] = r.addModel(v, .2f, {11, 1, 9.5f});
  }
  {
    Volume v(20, 40, 20);
    for (int y = 0; y < 34; y++) v.box(9, y, 9, 10, y, 10, hash2f(y, 1, 6) < .22f ? Char : BirchBark);
    v.ellipsoid({10, 29, 10}, {7, 10, 7}, LeafGold, 1, .8f); v.ellipsoid({6, 23, 12}, {5, 5, 5}, LeafGold, 2, .9f); v.ellipsoid({14, 25, 8}, {5, 6, 5}, LeafPalm, 3, .9f);
    plug(v, LeafGold);
    props_[int(PropType::Birch)] = r.addModel(v, .21f, {10, 0, 10});
  }
  {
    Volume v(21, 46, 21);
    v.box(10, 0, 10, 10, 20, 10, Trunk);
    for (int y = 6; y < 45; y++) {
      const int k = (y - 6) % 9;
      const float rad = (45 - float(y)) * .21f + 1.6f - float(k) * .2f;
      for (int z = 0; z < 21; z++) for (int x = 0; x < 21; x++) { const float d = length(Vec2{float(x) - 10, float(z) - 10}); if (d < rad && hash2f(x + y * 3, z + y * 7, 5) > .18f + .3f * (d / rad)) v.set(x, y, z, LeafDark); }
    }
    for (int z = 0; z < 21; z++) for (int x = 0; x < 21; x++) for (int y = 1; y < 46; y++)   // snow on every bough
      if (v.get(x, y, z) == LeafDark && !v.get(x, y + 1, z) && hash2f(x + y, z, 8) < .8f) v.set(x, y, z, SnowCap);
    plug(v, LeafDark);
    props_[int(PropType::SnowPine)] = r.addModel(v, .2f, {10.5f, 0, 10.5f});
  }
  {
    Volume v(24, 36, 24);
    for (int y = 0; y < 34; y++) { const int o = int(std::sin(float(y) * .16f) * 1.5f); v.box(11 + o, y, 11, 12 + o - (y > 20), y, 12 - (y > 24), DeadWood); }
    for (int i = 0; i < 9; i++) { const float a = float(i) * 2.4f, y0 = 10 + float(i) * 2.4f; for (float t = 0; t < 10 - float(i) * .6f; t += .4f) v.set(int(11.5f + std::sin(a) * t), int(y0 + t * .8f), int(11.5f + std::cos(a) * t), DeadWood); }
    props_[int(PropType::DeadTree)] = r.addModel(v, .17f, {12, 0, 12});
  }
  {
    Volume v(18, 32, 6);
    v.box(7, 0, 1, 10, 30, 4, CactusGreen); v.box(8, 31, 2, 9, 31, 3, CactusGreen);
    v.box(2, 12, 2, 7, 14, 3, CactusGreen); v.box(1, 12, 1, 3, 23, 4, CactusGreen); v.box(10, 16, 2, 15, 18, 3, CactusGreen); v.box(14, 16, 1, 16, 27, 4, CactusGreen);
    for (int y = 0; y < 31; y++) for (int z : {1, 4}) for (int x : {2, 8, 15}) if (v.get(x, y, z)) v.set(x, y, z, LeafDark);   // ribs
    for (int x : {2, 8, 15}) for (int y = 31; y > 0; y--) if (v.get(x, y, 2)) { v.set(x, y, 2, hash2f(x, y, 1) < .7f ? Red : White); break; }
    props_[int(PropType::Cactus)] = r.addModel(v, .125f, {9, 0, 3});
  }
  {
    Volume v(6, 6, 30);
    v.box(0, 1, 0, 5, 4, 29, Trunk); v.box(1, 0, 0, 4, 5, 29, Trunk); v.box(1, 1, 0, 4, 4, 0, WoodLight); v.box(1, 1, 29, 4, 4, 29, WoodLight);
    for (int z = 1; z < 29; z++) for (int x = 1; x < 5; x++) if (hash2f(x / 2, z / 3, 4) < .4f) v.set(x, 5, z, Moss);
    props_[int(PropType::Log)] = r.addModel(v, .155f, {3, 0, 15});
  }
  {
    Volume v(12, 12, 12);
    for (int i = 0; i < 26; i++) { const int x = int(hash2f(i, 1, 2) * 12), z = int(hash2f(i, 2, 2) * 12), h = 5 + int(hash2f(i, 3, 2) * 7); v.box(x, 0, z, x, h - 1, z, i % 3 ? LeafPalm : Leaf); if (i % 4 == 0) v.box(x, h - 2, z, x, h - 1, z, Trunk); }
    props_[int(PropType::Reeds)] = r.addModel(v, .12f, {6, 0, 6});
  }
  {
    Volume v(11, 6, 11);
    for (int i = 0; i < 22; i++) { const float a = float(i) * 2.4f, l = 2 + hash2f(i, 5, 3) * 3; for (float t = 0; t < l; t += .5f) v.set(int(5.5f + std::sin(a) * t), int(t * .9f + hash2f(i, 6, 3)), int(5.5f + std::cos(a) * t), i % 3 ? DeadWood : LeafPalm); }
    props_[int(PropType::Scrub)] = r.addModel(v, .125f, {5.5f, 0, 5.5f});
  }
}

// A 7 m walker. Plates in the first tint, trim in the second.
void Looks::buildMecha(Renderer& r) {
  Rig& g = rigs_["mecha"];
  g.baseHeight = 7;
  Vec3* j = g.joints;
  j[Pelvis] = {0, 3.1f, 0}; j[Spine] = {0, 3.5f, 0}; j[Chest] = {0, 4.0f, 0}; j[Head] = {0, 6.1f, .3f};
  for (int s = 0; s < 2; s++) {
    const float x = s ? -1.f : 1.f;
    const int a = s ? ArmR : ArmL, l = s ? ThighR : ThighL;
    j[a] = {x * 1.9f, 5.7f, 0}; j[a + 1] = {x * 2.1f, 4.1f, 0}; j[a + 2] = {x * 2.1f, 2.4f, 0};
    j[l] = {x * .85f, 3.0f, 0}; j[l + 1] = {x * .95f, 1.75f, 0}; j[l + 2] = {x * .95f, .45f, 0};
  }
  const float s = .125f;
  auto part = [&](Bone b, const Volume& v, Vec3 origin) { g.parts.push_back({b, r.addModel(v, s, origin)}); };
  { Volume v(14, 8, 10); v.box(0, 2, 0, 13, 6, 9, MetalDark); v.box(4, 0, 1, 9, 7, 9, Steel); v.box(0, 3, 9, 13, 4, 9, TintB); part(Pelvis, v, {7, 4, 5}); }
  {
    Volume v(28, 22, 20);
    v.box(4, 0, 4, 23, 3, 15, MetalDark); v.box(2, 4, 2, 25, 17, 17, TintA); v.box(0, 10, 4, 27, 18, 15, TintA); v.box(6, 18, 3, 21, 20, 14, Steel);
    v.box(8, 8, 18, 19, 15, 18, MetalDark); v.box(10, 9, 18, 17, 14, 19, LampGlow); for (int x = 10; x <= 17; x += 3) v.box(x, 9, 19, x, 14, 19, MetalDark);
    for (int x : {3, 24}) { v.box(x, 5, 17, x, 16, 17, TintB); v.box(x - 1, 12, 0, x + 1, 21, 1, MetalDark); v.set(x, 21, 0, RedGlow); }
    for (int x = 5; x < 23; x += 4) v.set(x, 6, 17, Chrome);
    v.box(7, 5, 0, 20, 13, 2, MetalDark);
    part(Chest, v, {14, 1, 10});
  }
  { Volume v(10, 9, 10); v.box(1, 0, 1, 8, 6, 8, TintA); v.box(1, 3, 8, 8, 4, 9, RedGlow); v.box(0, 7, 0, 9, 7, 9, MetalDark); v.box(4, 8, 2, 5, 8, 6, TintB); v.box(2, 1, 9, 7, 1, 9, Chrome); part(Head, v, {5, 0, 5}); }
  for (int side = 0; side < 2; side++) {
    const Bone a = side ? ArmR : ArmL, l = side ? ThighR : ThighL;
    { Volume v(11, 18, 12); v.box(1, 8, 1, 9, 17, 10, TintA); v.box(0, 14, 0, 10, 16, 11, TintB); v.box(3, 0, 3, 7, 9, 8, Steel); part(a, v, {5.5f, 13, 6}); }
    { Volume v(11, 17, 11); v.box(1, 1, 1, 9, 13, 9, TintA); v.box(0, 3, 0, 10, 4, 10, MetalDark); v.box(3, 12, 3, 7, 16, 7, Steel); v.box(0, 8, 0, 10, 8, 10, TintB); part(Bone(a + 1), v, {5.5f, 15, 5.5f}); }
    { Volume v(12, 12, 12); v.box(2, 8, 2, 9, 11, 9, MetalDark); for (int f : {1, 5, 9}) { v.box(f, 2, 8, f + 1, 9, 10, Steel); v.box(f, 0, 7, f + 1, 2, 9, TintB); } v.box(4, 1, 1, 6, 9, 3, Steel); part(Bone(a + 2), v, {6, 10, 6}); }
    { Volume v(10, 14, 12); v.box(1, 1, 1, 8, 12, 10, TintA); v.box(2, 0, 3, 7, 13, 8, Steel); v.box(0, 6, 2, 9, 7, 9, MetalDark); part(l, v, {5, 11, 6}); }
    { Volume v(12, 15, 13); v.box(1, 1, 2, 10, 11, 11, TintA); v.box(3, 9, 4, 8, 14, 9, Steel); v.box(2, 7, 11, 9, 12, 12, TintB); v.box(0, 2, 1, 11, 3, 12, MetalDark); part(Bone(l + 1), v, {6, 12, 6.5f}); }
    { Volume v(14, 5, 20); v.box(0, 0, 0, 13, 2, 19, MetalDark); v.box(2, 2, 2, 11, 4, 12, TintA); for (int x : {0, 5, 10}) v.box(x, 0, 17, x + 3, 1, 19, TintB); part(Bone(l + 2), v, {7, 3.6f, 8}); }
  }
}

// A 24 m sea beast, sculpted from ellipsoids. First tint hide, second belly, glowing spines.
void Looks::buildKaiju(Renderer& r) {
  Rig& g = rigs_["kaiju"];
  g.baseHeight = 24;
  Vec3* j = g.joints;
  j[Pelvis] = {0, 9.0f, -1}; j[Spine] = {0, 11, -.6f}; j[Chest] = {0, 14, 0}; j[Head] = {0, 19, 1.8f};
  for (int s = 0; s < 2; s++) {
    const float x = s ? -1.f : 1.f;
    const int a = s ? ArmR : ArmL, l = s ? ThighR : ThighL;
    j[a] = {x * 4.1f, 17, 1}; j[a + 1] = {x * 5.0f, 13.2f, 1}; j[a + 2] = {x * 5.0f, 9.8f, 1};
    j[l] = {x * 2.6f, 9, -1}; j[l + 1] = {x * 3.1f, 5, -1}; j[l + 2] = {x * 3.1f, 1.5f, -1};
  }
  const float s = .25f;
  auto part = [&](Bone b, const Volume& v, Vec3 origin) { g.parts.push_back({b, r.addModel(v, s, origin)}); };
  auto hide = [](Volume& v, uint32_t seed) {  // mottle, and darken the back
    for (int y = 0; y < v.ny; y++) for (int z = 0; z < v.nz; z++) for (int x = 0; x < v.nx; x++) if (v.get(x, y, z) == TintA && valueNoise(float(x) * .3f + float(y) * .17f, float(z) * .3f + float(y) * .21f, seed) > .72f) v.set(x, y, z, LeafDark);
  };
  auto spine = [](Volume& v, int x, int y, int z, int h) { for (int i = 0; i < h; i++) v.box(x - (h - i) / 5, y + i, z - (h - i) / 3, x + (h - i) / 5, y + i, z + (h - i) / 4, i > h / 2 ? CyanGlow : TintB); };
  { Volume v(36, 26, 36); v.ellipsoid({18, 13, 17}, {15, 12, 14}, TintA, 1, .12f); v.ellipsoid({18, 12, 24}, {11, 11, 9}, TintB, 2, .1f); hide(v, 1); part(Pelvis, v, {18, 12, 18}); }
  { Volume v(36, 30, 42); v.ellipsoid({18, 12, 22}, {14, 13, 13}, TintA, 3, .12f); v.ellipsoid({18, 12, 29}, {10, 13, 8}, TintB, 4, .1f); for (int y = 2; y < 24; y += 3) v.box(10, y, 34, 26, y, 41, Air); hide(v, 2); spine(v, 18, 12, 8, 14); part(Spine, v, {18, 6, 22}); }
  {
    Volume v(46, 40, 46);
    v.ellipsoid({23, 14, 24}, {18, 13, 14}, TintA, 5, .12f); v.ellipsoid({23, 12, 32}, {12, 11, 8}, TintB, 6, .1f);
    v.ellipsoid({23, 24, 27}, {9, 11, 10}, TintA, 7, .1f);
    hide(v, 3);
    spine(v, 23, 14, 9, 18); spine(v, 17, 18, 11, 11); spine(v, 29, 18, 11, 11);
    part(Chest, v, {23, 4, 24});
  }
  {
    Volume v(26, 26, 36);
    v.ellipsoid({13, 13, 12}, {9, 9, 10}, TintA, 8, .1f);       // skull
    v.ellipsoid({13, 12, 22}, {7, 5, 11}, TintA, 9, .1f);       // snout
    v.ellipsoid({13, 6, 20}, {6, 3, 11}, TintB, 10, .1f);       // jaw
    v.box(7, 8, 20, 19, 9, 33, Black);
    for (int z = 21; z < 32; z += 2) for (int x : {8, 18}) { v.set(x, 9, z, White); v.set(x, 8, z + 1, White); }
    for (int x : {6, 7, 18, 19}) v.box(x, 15, 16, x, 16, 19, CyanGlow);
    hide(v, 4);
    spine(v, 13, 18, 8, 8); spine(v, 7, 17, 8, 6); spine(v, 19, 17, 8, 6);
    part(Head, v, {13, 5, 9});
  }
  for (int side = 0; side < 2; side++) {
    const Bone a = side ? ArmR : ArmL, l = side ? ThighR : ThighL;
    { Volume v(16, 24, 16); v.ellipsoid({8, 12, 8}, {6.5f, 12, 6.5f}, TintA, 11, .12f); hide(v, 5); part(a, v, {8, 19, 8}); }
    { Volume v(15, 20, 15); v.ellipsoid({7.5f, 10, 7.5f}, {5.5f, 10, 5.5f}, TintA, 12, .12f); hide(v, 6); part(Bone(a + 1), v, {7.5f, 17, 7.5f}); }
    { Volume v(14, 16, 16); v.ellipsoid({7, 10, 7}, {6, 6, 6}, TintA, 13, .1f); for (int x : {2, 6, 10}) { v.box(x, 2, 9, x + 1, 9, 12, TintA); v.box(x, 0, 11, x + 1, 2, 14, White); } part(Bone(a + 2), v, {7, 13, 7}); }
    { Volume v(22, 26, 24); v.ellipsoid({11, 13, 12}, {9.5f, 13, 10.5f}, TintA, 14, .12f); hide(v, 7); part(l, v, {11, 20, 12}); }
    { Volume v(18, 22, 18); v.ellipsoid({9, 11, 9}, {7, 11, 7.5f}, TintA, 15, .12f); hide(v, 8); part(Bone(l + 1), v, {9, 18, 9}); }
    { Volume v(20, 10, 26); v.ellipsoid({10, 3, 11}, {9, 6, 12}, TintA, 16, .1f); for (int x : {2, 8, 14}) v.box(x, 0, 21, x + 3, 2, 25, White); part(Bone(l + 2), v, {10, 6, 10}); }
  }
  for (int i = 0; i < 6; i++) {
    const float rad = 11 - float(i) * 1.7f;
    const int n = int(rad * 2) + 4;
    Volume v(n, n + 12, 20);
    v.ellipsoid({float(n) / 2, float(n) / 2, 10}, {rad, rad, 10}, TintA, uint32_t(20 + i), .1f);
    hide(v, uint32_t(30 + i));
    spine(v, n / 2, n / 2 + int(rad) - 2, 10, std::max(3, 11 - i * 2));
    g.tail.pieces.push_back(r.addModel(v, s, {float(n) / 2, float(n) / 2, 15}));
  }
  g.tail.step = 3.3f; g.tail.root = {0, -.6f, -2.2f}; g.tail.droop = .35f;
}

}  // namespace neo
