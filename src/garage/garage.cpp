#include "garage/garage.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include "client/figure.h"

namespace neo {
namespace fs = std::filesystem;
namespace {
const char* const kPageNames[] = {"Designs", "Build", "Arms", "Paint"};
const char* const kIcons[] = {"car", "bike", "tank", "skim", "rotor", "jet", "bot"};
const Color kKind[] = {rgb(0x60b8e8), rgb(0xe8b848), rgb(0xe87058), rgb(0x60e0d0), rgb(0xb898f0), rgb(0x88a8f8), rgb(0x90d860)};
const char* const kSlots[] = {"Truck", "Tank", "Gunship"};
const char* const kSlotKeys[] = {"truck", "tank", "gunship"};
constexpr float kStageY = 400;
constexpr float kLeft = 190, kRight = 164, kTop = 20, kBottom = 36;

bool safeId(const std::string& s) { return !s.empty() && s.size() <= 48 && s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos; }
// Through a second file, so that a crash or a full disk never leaves half a design.
bool writeWhole(const fs::path& p, const std::string& text) {
  std::error_code e;
  fs::create_directories(p.parent_path(), e);
  fs::path part = p;
  part += ".part";
  { std::ofstream f(part, std::ios::binary); f << text; f.flush(); if (!f) return false; }
  fs::rename(part, p, e);
  return !e;
}
bool readSmall(const fs::path& p, std::string& out) {
  std::error_code e;
  if (fs::file_size(p, e) > 64 * 1024 || e) return false;
  std::ifstream f(p, std::ios::binary);
  out.assign(std::istreambuf_iterator<char>(f), {});
  return bool(f) || f.eof();
}
std::string idFrom(const std::string& name) {
  std::string base;
  for (char c : name) { c = char(std::tolower(static_cast<unsigned char>(c))); if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) base += c; else if (!base.empty() && base.back() != '_') base += '_'; }
  while (!base.empty() && base.back() == '_') base.pop_back();
  return "my_" + (base.empty() ? std::string("machine") : base.substr(0, 40));   // the prefix also keeps clear of names Windows reserves
}
bool fitsSlot(const Machine& m, int slot) {
  return slot == 0 ? m.chassis == Chassis::Wheels || m.chassis == Chassis::Skimmer : slot == 1 ? m.chassis == Chassis::Tracks : m.chassis == Chassis::Copter || m.chassis == Chassis::Jet;
}
}  // namespace

Garage::Garage(Renderer& r, Client& client, const fs::path& folder) : r_(r), client_(client), ui_(r), folder_(folder) {
  std::error_code e;
  std::vector<fs::path> files;
  for (fs::directory_iterator i(folder, e), end; !e && i != end; i.increment(e)) if (i->path().extension() == ".machine") files.push_back(i->path());
  std::sort(files.begin(), files.end());
  for (auto& f : files) {
    const auto wide = f.stem().u8string();
    const std::string stem(wide.begin(), wide.end());
    std::string text;
    std::vector<std::string> errors;
    if (!safeId(stem) || !readSmall(f, text)) { say("A design file could not be read.", true); continue; }
    auto list = readMachines(parseData(text, stem, errors), errors);
    if (list.size() != 1 || !errors.empty()) { say(errors.empty() ? stem + ": not one design" : errors[0], true); continue; }
    list[0].id = stem;          // the file's name decides, so a copied file is a new design
    client.enlistMachine(list[0]);
    own_.insert(stem);
  }
  std::string text;
  std::vector<std::string> errors;
  if (readSmall(folder / "army.txt", text)) for (auto& b : parseData(text, "army", errors)) for (int i = 0; i < 3; i++) if (own_.count(b.str(kSlotKeys[i])) || client.machineNature(b.str(kSlotKeys[i]))) client.issued[i] = b.str(kSlotKeys[i]);
  dice_ = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
  if (!client.machineDesigns().empty()) edit(client.machineDesigns()[0]); else edit(randomMachine(1));
}

void Garage::edit(const Machine& m) {
  machine_ = m;
  tidy(machine_);
  now_ = saved_ = writeMachine(machine_);
  past_.clear();
  erase_.clear();
  rebuild();
}
bool Garage::show(const std::string& id) {
  for (const Machine& m : client_.machineDesigns()) if (m.id == id) { edit(Machine(m)); return true; }
  return false;
}
void Garage::open(const std::string& page) {
  for (int i = 0; i < kPages; i++) {
    std::string a = kPageNames[i], b = page;
    for (auto* s : {&a, &b}) for (char& c : *s) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (a == b) page_ = Page(i);
  }
}
void Garage::rebuild() {
  const std::string text = writeMachine(machine_);
  if (text == built_) return;
  built_ = text;
  model_ = buildMachine(machine_);
  nature_ = natureOf(machine_, model_);
  client_.looks().setRig(r_, "garage:stage", model_);
  client_.looks().forget("garage:stage");
  def_ = {};
  def_.id = def_.body = "garage:stage";
  def_.height = model_.height;
  def_.rigid = machine_.chassis != Chassis::Walker;
  auto col = [](Color c) { char b[8]; std::snprintf(b, sizeof b, "#%02x%02x%02x", c.r, c.g, c.b); return std::string(b); };
  def_.look.values = {{"torso", col(machine_.paint)}, {"accent", col(machine_.trim)}};
}

// ---- undo, saving, going to battle ----
void Garage::replace(const Machine& m) { machine_ = m; tidy(machine_); }
void Garage::save() {
  tidy(machine_);
  if (machine_.name.empty()) { say("Give it a name first.", true); return; }
  if (!own_.count(machine_.id)) {
    const std::string base = idFrom(machine_.name);
    std::string id = base;
    std::error_code e;
    for (int n = 2; client_.machineNature(id) || fs::exists(folder_ / (id + ".machine"), e); n++) id = base + "_" + std::to_string(n);
    machine_.id = id;
  }
  if (!writeWhole(folder_ / (machine_.id + ".machine"), writeMachine(machine_))) { say("Could not write to " + folder_.string(), true); return; }
  own_.insert(machine_.id);
  client_.enlistMachine(machine_);
  now_ = saved_ = writeMachine(machine_);
  say(machine_.name + " is saved.");
}
void Garage::remove(const std::string& id) {
  std::error_code e;
  if (!own_.count(id) || !fs::remove(folder_ / (id + ".machine"), e) || e) { say("That file could not be deleted.", true); return; }
  own_.erase(id);
  client_.dropMachineDesign(id);
  writeIssued();
  say("Deleted.");
  if (machine_.id == id) { machine_.id.clear(); saved_.clear(); }
}
void Garage::fight(bool as) {
  Machine m = machine_;
  if (now_ != saved_ || !client_.machineNature(m.id)) m.id = "draft";   // tried out without being saved
  unit = client_.enlistMachine(m);
  playAs = as;
  wantBattle = true;
}
void Garage::writeIssued() {
  std::string out = "[army issued]\n";
  for (int i = 0; i < 3; i++) if (!client_.issued[i].empty()) out += std::string(kSlotKeys[i]) + " = " + client_.issued[i] + "\n";
  writeWhole(folder_ / "army.txt", out);
}
void Garage::issue(int slot) {
  if (now_ != saved_) { save(); if (now_ != saved_) return; }
  std::string& held = client_.issued[slot];
  const bool off = held == machine_.id;
  held = off ? std::string() : machine_.id;
  writeIssued();
  std::string what = kSlots[slot];
  what[0] = char(std::tolower(static_cast<unsigned char>(what[0])));
  say(off ? "Your army's " + what + "s look as they did." : "Your army's " + what + "s are " + machine_.name + " now.");
}

// ---- pages ----
void Garage::heading(Rows& rows, const std::string& s, const std::string& icon, Color c) {
  rows.push_back({17, [this, s, icon, c](Rect r) {
    ui_.rect({r.x, r.y + 3, 3, 11}, c);
    ui_.icon(icon, r.x + 11, r.y + 9, c);
    ui_.text(r.x + 20, r.y + 5, s, c);
  }});
}
void Garage::choice(Rows& rows, const std::string& label, int& v, const std::vector<std::string>& names) {
  rows.push_back({14, [this, label, &v, &names](Rect r) {
    const int n = int(names.size()), hit = ui_.chooser(r, label, names[size_t(std::clamp(v, 0, n - 1))]);
    if (hit) v = (v + (hit < 0 ? n - 1 : 1)) % n;
  }});
}

void Garage::designsPage(Rows& rows) {
  // Narrow the list, or roll a new one, by its picture.
  rows.push_back({20, [this](Rect r) {
    const float w = r.w / float(int(Chassis::Count));
    for (int i = 0; i < int(Chassis::Count); i++) {
      const Rect b{r.x + float(i) * w, r.y + 1, w - 2, 17};
      if (ui_.hover(b)) ui_.tip(chassisNames()[size_t(i)]);
      if (ui_.button(b, "", filter_ == i)) filter_ = filter_ == i ? -1 : i;
      ui_.icon(kIcons[i], b.x + b.w * .5f, b.y + b.h * .5f, kKind[i]);
    }
  }});
  rows.push_back({17, [this](Rect r) {
    if (ui_.button({r.x, r.y + 1, r.w, 14}, filter_ < 0 ? "New random design" : "New random " + chassisNames()[size_t(filter_)], true)) {
      Machine m = randomMachine(++dice_, filter_);
      replace(m);
      saved_.clear();
      page_ = Build;
    }
  }});
  rows.push_back({16, [this](Rect r) { ui_.field({r.x, r.y + 1, r.w, 13}, "name", machine_.name, 28, "Name"); }});
  for (bool mine : {true, false}) for (const Machine& m : client_.machineDesigns()) {
    if ((own_.count(m.id) > 0) != mine || m.id == "draft" || (filter_ >= 0 && int(m.chassis) != filter_)) continue;
    const std::string id = m.id, name = m.name, text = m.text;
    const int kind = int(m.chassis);
    const Color paint = m.paint, trim = m.trim;
    const bool robot = m.robot;
    rows.push_back({17, [this, id, name, text, kind, paint, trim, robot, mine](Rect r) {
      const Rect b{r.x, r.y + 1, r.w - (mine ? 15.f : 0.f), 15};
      if (ui_.hover(b) && !text.empty()) ui_.tip(text);
      if (ui_.button(b, "", machine_.id == id)) { show(id); return; }
      ui_.icon(kIcons[kind], b.x + 9, b.y + 8, kKind[kind]);
      ui_.textIn({b.x + 19, b.y + 3, b.w - 44, 10}, name, mine ? ink::Gold : ink::Text);
      if (robot) ui_.icon("chip", b.x + b.w - 20, b.y + 8, rgb(0x90d860));
      ui_.rect({b.x + b.w - 11, b.y + 3, 4, 9}, paint); ui_.rect({b.x + b.w - 7, b.y + 3, 3, 9}, trim);
      if (mine) {
        const Rect x{r.x + r.w - 13, r.y + 1, 13, 15};
        if (ui_.hover(x)) ui_.tip(erase_ == id ? "Press again to delete it for good." : "Delete");
        if (ui_.button(x, erase_ == id ? "!" : "x")) { if (erase_ == id) remove(id); else erase_ = id; }
      }
    }});
  }
}

void Garage::buildPage(Rows& rows) {
  const Chassis c = machine_.chassis;
  heading(rows, "Frame", kIcons[int(c)], kKind[int(c)]);
  rows.push_back({14, [this](Rect r) {
    const int n = int(Chassis::Count), now = int(machine_.chassis), hit = ui_.chooser(r, "Frame", chassisNames()[size_t(now)]);
    if (!hit) return;
    Machine m = machine_;
    m.chassis = Chassis((now + (hit < 0 ? n - 1 : 1)) % n);
    float lo, hi, a, b;
    sizeRange(machine_.chassis, lo, hi); sizeRange(m.chassis, a, b);
    m.size = lerp(a, b, clamp01((m.size - lo) / (hi - lo)));
    replace(m);
  }});
  choice(rows, "Body", machine_.body, bodyNames(c));
  float lo, hi;
  sizeRange(c, lo, hi);
  rows.push_back({13, [this, lo, hi](Rect r) { ui_.slider(r, machine_.chassis == Chassis::Walker ? "Height" : "Length", machine_.size, lo, hi, (lo + hi) * .4f); }});
  rows.push_back({13, [this](Rect r) { ui_.slider(r, "Width", machine_.wide, .7f, 1.5f, 1); }});
  rows.push_back({13, [this](Rect r) { ui_.slider(r, "Build", machine_.tall, .7f, 1.5f, 1); }});
  if (c == Chassis::Wheels) rows.push_back({14, [this](Rect r) { machine_.axles += ui_.stepper(r, "Axles", std::to_string(machine_.axles), machine_.axles > 2, machine_.axles < 4); }});
  rows.push_back({14, [this](Rect r) { machine_.armor += ui_.stepper(r, "Armor", std::to_string(machine_.armor), machine_.armor > 0, machine_.armor < 3); }});
  heading(rows, "Who runs it", machine_.robot ? "chip" : "person", machine_.robot ? rgb(0x90d860) : rgb(0xe8b848));
  rows.push_back({17, [this](Rect r) {
    const float w = (r.w - 4) / 2;
    const Rect a{r.x, r.y + 1, w, 14}, b{r.x + w + 4, r.y + 1, w, 14};
    if (ui_.hover(a)) ui_.tip("It has seats. Somebody has to get in, and it can be taken from them.");
    if (ui_.hover(b)) ui_.tip("A robot or drone. It thinks for itself, and gas and mind games do nothing to it.");
    if (ui_.button(a, "Piloted", !machine_.robot)) machine_.robot = false;
    if (ui_.button(b, "Robot", machine_.robot)) machine_.robot = true;
  }});
  heading(rows, "Extras", "wrench", rgb(0x60b8e8));
  for (size_t i = 0; i < extraNames().size(); i += 2) rows.push_back({16, [this, i](Rect r) {
    const float w = (r.w - 4) / 2;
    for (size_t k = i; k < i + 2 && k < extraNames().size(); k++) {
      const unsigned bit = 1u << k;
      if (ui_.button({r.x + float(k - i) * (w + 4), r.y + 1, w, 13}, extraNames()[k], (machine_.extras & bit) != 0)) machine_.extras ^= bit;
    }
  }});
}

void Garage::armsPage(Rows& rows) {
  const Chassis c = machine_.chassis;
  heading(rows, "Main weapon", "bolt", rgb(0xe87058));
  const auto& guns = gunNames(c);
  for (size_t i = 0; i < guns.size(); i += 2) rows.push_back({16, [this, i, &guns](Rect r) {
    const float w = (r.w - 4) / 2;
    for (size_t k = i; k < i + 2 && k < guns.size(); k++)
      if (ui_.button({r.x + float(k - i) * (w + 4), r.y + 1, w, 13}, guns[k], machine_.gun == int(k))) machine_.gun = int(k);
  }});
  heading(rows, "Second weapon", "star", rgb(0xe8b848));
  choice(rows, "Mount", machine_.mount, mountNames());
  heading(rows, "Gadget", "gear", rgb(0x60e0d0));
  choice(rows, "Gadget", machine_.gadget, gadgetNames());
  if (c == Chassis::Walker) {
    heading(rows, "Body", "bot", rgb(0x90d860));
    choice(rows, "Head", machine_.head, headNames());
    choice(rows, "Hands", machine_.arms, armNames());
  }
}

void Garage::paintPage(Rows& rows) {
  static const uint32_t cans[] = {0x2a4a7a, 0x3c78c8, 0x40c0d8, 0x2a7078, 0x1c5a38, 0x4a5a34, 0x90d840, 0xe8d040, 0xd89820, 0xc8581c, 0xa02c24, 0xd83838, 0xe878a0, 0x8a3890, 0x5a3878, 0x8a4a28,
                                  0x17161a, 0x2c2c32, 0x50545a, 0x7a7e84, 0xb0b4bc, 0xd8d4c8, 0xf4f2ea, 0xc8a860};
  auto swatches = [&](const char* label, Color* c) {
    heading(rows, label, "drop", *c);
    for (int row = 0; row < 3; row++) rows.push_back({17, [this, row, c](Rect r) {
      const float w = r.w / 8;
      for (int i = 0; i < 8; i++) { const Color s = rgb(cans[row * 8 + i]); if (ui_.swatch({r.x + float(i) * w, r.y + 1, w - 3, 14}, s, s.r == c->r && s.g == c->g && s.b == c->b)) *c = s; }
    }});
  };
  swatches("Paint", &machine_.paint);
  swatches("Trim", &machine_.trim);
  heading(rows, "Lights", "eye", rgb(0xe8b848));
  choice(rows, "Glow", machine_.glow, glowNames());
}

void Garage::sidePanel(Rect r) {
  const MachineNature& n = nature_;
  float y = r.y;
  const int kind = int(machine_.chassis);
  ui_.icon(kIcons[kind], r.x + 6, y + 5, kKind[kind], 1.5f);
  ui_.textIn({r.x + 16, y, r.w - 16, 10}, machine_.name.empty() ? "Nameless" : machine_.name, ink::Gold); y += 15;
  auto row = [&](const char* icon, Color c, const char* label, const std::string& v, float share) {
    ui_.icon(icon, r.x + 5, y + 5, c);
    ui_.textIn({r.x + 13, y, 40, 10}, label, ink::Dim);
    ui_.rect({r.x + 54, y + 2, r.w - 92, 6}, ink::Field);
    ui_.rect({r.x + 54, y + 2, (r.w - 92) * clamp01(share), 6}, c);
    ui_.textIn({r.x + r.w - 36, y, 36, 10}, v, ink::Text, 1);
    y += 12;
  };
  auto log01 = [](float v, float lo, float hi) { return std::log(std::max(v, lo) / lo) / std::log(hi / lo); };
  char kg[24];
  if (n.kg < 1000) std::snprintf(kg, sizeof kg, "%dkg", int(n.kg)); else std::snprintf(kg, sizeof kg, "%.1ft", double(n.kg / 1000));
  const bool air = n.flies && machine_.chassis != Chassis::Skimmer;
  row("cross", rgb(0x78d878), "Health", std::to_string(n.hp), log01(float(n.hp), 20, 3000));
  row("shield", rgb(0x60b8e8), "Armor", std::to_string(n.armor), float(n.armor) / 24);
  row(air ? "rotor" : "bolt", rgb(0xe8b848), "Speed", std::to_string(int(n.flies ? n.flySpeed : n.speed)), (n.flies ? n.flySpeed : n.speed) / 38);
  row("fist", rgb(0xe87058), "Weight", kg, log01(n.kg, 100, 200000));
  row("person", rgb(0xd8d4c8), "Seats", n.seats ? std::to_string(n.seats) : "robot", float(n.seats) / 6);
  y += 4;
  auto arm = [&](const char* icon, Color c, const std::string& s) { ui_.icon(icon, r.x + 5, y + 5, c); ui_.textIn({r.x + 14, y, r.w - 14, 10}, s); y += 12; };
  if (machine_.gun || machine_.chassis == Chassis::Walker) arm("bolt", rgb(0xe87058), machine_.gun ? gunNames(machine_.chassis)[size_t(machine_.gun)] : armNames()[size_t(machine_.arms)]);
  else arm("car", ink::Dim, "Runs things over");
  if (machine_.mount) arm("star", rgb(0xe8b848), mountNames()[size_t(machine_.mount)]);
  if (machine_.gadget) arm("gear", rgb(0x60e0d0), gadgetNames()[size_t(machine_.gadget)]);
  // Which of the campaign army's machines looks like this one.
  y = r.y + r.h - 30;
  ui_.icon("flag", r.x + 5, y + 5, rgb(0x90d860));
  ui_.textIn({r.x + 14, y, r.w - 14, 10}, "Your army's", rgb(0x90d860)); y += 13;
  const float w = (r.w - 4) / 3;
  for (int i = 0; i < 3; i++) {
    const Rect b{r.x + float(i) * (w + 2), y, w, 14};
    const bool can = fitsSlot(machine_, i);
    if (ui_.hover(b)) ui_.tip(can ? std::string("Your campaign squads' ") + kSlots[i] + " takes this shape and paint. It fights as before." : i == 0 ? "Wheels or a skimmer." : i == 1 ? "Tracks." : "A copter or a jet.");
    if (ui_.button(b, kSlots[i], !machine_.id.empty() && client_.issued[i] == machine_.id, can)) issue(i);
  }
}

// ---- the stage ----
void Garage::drawStage(float dt, int fbW, int fbH) {
  const Look& look = client_.looks().forUnit(r_, def_);
  Unit u;
  u.id = 1;
  u.def = &def_;
  u.height = model_.height;
  u.scale = scaleFor(u.height);
  u.yaw = u.prevYaw = yaw_;
  u.turret = u.prevTurret = yaw_;
  u.pos = u.prevPos = {0, kStageY, 0};

  const float long_ = std::max(model_.length, model_.beam), H = model_.height;
  const float span = std::max({H * 1.6f, long_ * 1.2f, 2.f});
  const float s = ui_.scale(), px = std::max(1.f, std::round(float(fbH) / 360));
  const float freeH = (ui_.height() - kTop - kBottom) * s / px, freeW = (ui_.width() - kLeft - kRight) * s / px;
  cam_.yaw = 0; cam_.pitch = .32f;
  cam_.pixelsPerMetre = std::min(freeH, freeW) / span * zoom_;
  const float aside = (kRight - kLeft) * .5f * s / px / cam_.pixelsPerMetre, down = (kBottom - kTop) * .5f * s / px / cam_.pixelsPerMetre;
  cam_.focus = Vec3{aside, kStageY + H * .48f - down, 0};
  r_.setFlash({});
  r_.begin(cam_, fbW, fbH, time_);

  Mat4 bones[kBones];
  poseToMatrices(targetPose(u, time_), look.rig->joints, nullptr, rootTransform(u, 1, look.rig->baseHeight), bones);
  drawFigure(r_, look, bones, {}, time_, 1);
  (void)dt;

  // Floor tiles a metre wide, so that the floor tells the size.
  const float half = std::max(cam_.halfW * 1.3f, span), tile = half > 60 ? 10.f : 1.f;
  const int n = std::min(int(half / tile) + 2, 24);
  std::vector<Vertex3> v;
  const Color a = mix(machine_.paint, rgb(0x3a444c), .88f), b = mix(machine_.paint, rgb(0x2c353c), .9f);
  for (int z = -n; z < n; z++) for (int x = -n; x < n; x++) {
    const Color c = (x + z) & 1 ? a : b;
    const Vec3 p{float(x) * tile, kStageY, float(z) * tile};
    for (Vec3 o : {Vec3{0, 0, 0}, Vec3{tile, 0, 0}, Vec3{tile, 0, tile}, Vec3{0, 0, 0}, Vec3{tile, 0, tile}, Vec3{0, 0, tile}}) v.push_back({p + o, c});
  }
  const Vec3 back{0, kStageY + H * .5f, -float(n) * tile * .95f};
  const float far = std::max(cam_.halfW, cam_.halfH) * 3 + H;
  for (int i = 0; i < 24; i++) {
    const float t0 = (float(i) + time_ * .08f) * kTau / 24, t1 = t0 + kTau / 24;
    v.push_back({back, mix(machine_.trim, rgb(0x46524e), .75f)});
    const Color c = mix(i & 1 ? machine_.paint : machine_.trim, rgb(0x1c2226), .82f);
    for (float t : {t0, t1}) v.push_back({back + Vec3{std::cos(t), std::sin(t), 0} * far, c});
  }
  r_.solid(v.data(), int(v.size()));

  // A person beside it, to tell the size.
  if (company_) if (const UnitDef* who = client_.unitDefs().find("civilian_m")) {
    const Look& l = client_.looks().forUnit(r_, *who);
    Unit c;
    c.id = 2; c.def = who; c.height = who->height; c.scale = scaleFor(c.height);
    const float beside = std::min(long_ * .45f + 1, freeW * .5f / cam_.pixelsPerMetre - .5f);
    c.pos = c.prevPos = {-beside, kStageY, long_ * .2f}; c.yaw = c.prevYaw = .5f;
    Mat4 cb[kBones];
    poseToMatrices(targetPose(c, time_), l.rig->joints, l.rig->align, rootTransform(c, 1, l.rig->baseHeight), cb);
    drawFigure(r_, l, cb, {}, time_, 2);
  }
  r_.end();
}

void Garage::bottomBar(Rect r) {
  ui_.rect(r, ink::Back);
  const Rect line{r.x + 6, r.y + 20, r.w - 200, 12};
  if (messageAge_ < 4) ui_.textIn(line, message_, messageBad_ ? ink::Bad : ink::Good);
  else ui_.textIn(line, now_ != saved_ ? "Not saved yet." : "Drag to turn it, wheel to zoom.", ink::Dim);
  float x = r.x + 6;
  auto press = [&](const char* name, float w, bool on, bool enabled, const char* tip) { const Rect b{x, r.y + 4, w, 13}; x += w + 3; if (ui_.hover(b)) ui_.tip(tip); return ui_.button(b, name, on, enabled); };
  auto undo = [&] {
    if (past_.empty()) return;
    std::vector<std::string> errors;
    auto list = readMachines(parseData(past_.back(), "undo", errors), errors);
    past_.pop_back();
    if (!list.empty()) { machine_ = list[0]; now_ = writeMachine(machine_); }
  };
  if (press("Undo", 32, false, !past_.empty(), "Ctrl+Z")) undo();
  if (press("Mutate", 44, false, true, "A relative of this one.")) replace(mutateMachine(machine_, ++dice_));
  if (press("Random", 44, false, true, "A whole new one.")) { replace(randomMachine(++dice_)); saved_.clear(); }
  if (press("Save", 36, now_ != saved_, true, "Ctrl+S. One that came with the game is saved as a copy.")) save();
  if (press("To scale", 56, company_, true, "A person beside it.")) company_ = !company_;
  for (auto& e : ui_.keys) if (e.ctrl && e.key == Key::Z) undo();
  const Rect play{r.x + r.w - 88, r.y + 4, 82, 27}, foe{r.x + r.w - 190, r.y + 4, 98, 13}, many{foe.x, r.y + 18, 98, 13};
  if (ui_.hover(play)) ui_.tip(machine_.robot ? "Into the city, with it fighting at your side." : "Into the city, with your first hero at the wheel.");
  if (ui_.button(play, machine_.robot ? "TAKE IT" : "DRIVE IT", true)) fight(true);
  if (ui_.hover(foe)) ui_.tip("Lets it loose on your heroes.");
  if (ui_.button(foe, "FIGHT IT")) fight(false);
  howMany += ui_.stepper(many, "Count", std::to_string(howMany), howMany > 1, howMany < 12);
}

// ---- the frame ----
void Garage::frame(float dt, int fbW, int fbH) {
  dt = std::min(dt, .1f);
  time_ += dt; messageAge_ += dt;
  ui_.begin(fbW, fbH, dt);
  tidy(machine_);
  rebuild();
  drawStage(dt, fbW, fbH);
  for (auto& e : ui_.keys) {
    if (e.key == client_.controls.key[int(Action::Options)]) wantOptions = true;
    else if (e.ctrl && e.key == Key::S) save();
    else if (e.key == Key::Tab) page_ = Page((int(page_) + (e.shift ? kPages - 1 : 1)) % kPages);
    else if (e.key == Key::Escape) wantHome = true;
  }
  const float W = ui_.width(), H = ui_.height();
  ui_.rect({0, 0, W, 17}, ink::Back);
  if (ui_.button({4, 2, 34, 13}, "Play")) wantHome = true;
  float x = 42;
  for (int i = 0; i < kPages; i++) {
    const float w = float(std::string(kPageNames[i]).size()) * 6 + 12;
    if (ui_.button({x, 2, w, 13}, kPageNames[i], page_ == i)) page_ = Page(i);
    x += w + 2;
  }
  if (ui_.button({W - 52, 2, 48, 13}, "Options")) wantOptions = true;
  if (ui_.button({W - 93, 2, 38, 13}, "Saves")) wantSaves = true;

  const Rect left{4, kTop, kLeft - 4, H - kTop - kBottom - 2}, right{W - kRight, kTop, kRight - 4, H - kTop - kBottom - 2};
  ui_.panel(left);
  Rows rows;
  switch (page_) {
    case Build: buildPage(rows); break;
    case Arms: armsPage(rows); break;
    case Paint: paintPage(rows); break;
    default: designsPage(rows); break;
  }
  ui_.column({left.x + 6, left.y + 5, left.w - 10, left.h - 10}, scroll_[page_], rows);
  ui_.panel(right);
  sidePanel(right.inset(6));
  bottomBar({0, H - kBottom, W, kBottom});

  Vec2 moved;
  float wheel;
  bool pressed;
  ui_.dragArea({left.x + left.w, kTop, right.x - left.x - left.w, left.h}, moved, wheel, pressed);
  yaw_ = wrapAngle(yaw_ + moved.x * .02f);
  if (wheel != 0) zoom_ = std::clamp(zoom_ * std::pow(1.12f, std::clamp(wheel, -4.f, 4.f)), .4f, 3.f);

  // One step of Undo for each change, once the mouse has let go.
  tidy(machine_);
  if (!ui_.held() && !ui_.typing()) if (const std::string t = writeMachine(machine_); t != now_) {
    past_.push_back(now_);
    if (past_.size() > 100) past_.pop_front();
    now_ = t;
  }
  ui_.end();
  r_.flushUi();
}

}  // namespace neo
