#include "client/creature.h"
#include "client/looks.h"

namespace neo {

bool Bestiary::load(const std::string& path, std::string& error) {
  pages.clear();
  presets.clear();
  std::vector<std::string> errors;
  for (auto& b : loadData(path, errors)) {
    if (b.type == "page") {
      if (b.values.empty()) errors.push_back(b.where + ": empty page");
      for (auto& [key, list] : b.values)
        if (b.list(key).empty()) errors.push_back(b.where + ": missing choices for " + key);
      pages.push_back(b);
    } else if (b.type == "creature") presets.push_back(b);
    else errors.push_back(b.where + ": unknown block " + b.type);
  }
  if (pages.empty() || presets.empty()) errors.push_back(path + ": missing pages or presets");
  for (auto& p : presets) {
    DataBlock input;
    setValue(input, "creature", p.id);
    const auto traits = resolve(input);
    for (auto& [k, v] : p.values)
      if (!traits.find(k) || traits.str(k) != v) errors.push_back(p.where + ": invalid " + k + " = " + v);
  }
  if (errors.empty()) return true;
  error = errors.front();
  return false;
}

DataBlock Bestiary::resolve(const DataBlock& input) const {
  const DataBlock* base = nullptr;
  for (auto& p : presets) if (p.id == input.str("creature")) base = &p;
  DataBlock result;
  setValue(result, "creature", base ? base->id : "custom");
  for (auto& page : pages) for (auto& [key, list] : page.values) {
    auto choices = page.list(key);
    if (choices.empty()) continue;
    auto v = input.str(key, base ? base->str(key, choices.front()) : choices.front());
    if (std::find(choices.begin(), choices.end(), v) == choices.end()) v = choices.front();
    setValue(result, key, v);
  }
  return result;
}

namespace {
// Sculpt in rest coordinates. A surface follows a bone and optionally has its own hinge.
struct Sculpt {
  Rig& rig;
  int sides;
  void bind(Bone b, Vec3 pivot = {}, float flap = 0, float sway = 0) {
    rig.creature.surfaces.push_back({b, pivot, flap, sway, {}});
  }
  void tri(Vec3 a, Vec3 b, Vec3 c, Color col) {
    auto& v = rig.creature.surfaces.back().vertices;
    v.push_back({a,col}); v.push_back({b,col}); v.push_back({c,col});
  }
  // Sweep two circular sections along an arbitrary axis. Zero radius gives a pointed end.
  void stem(Vec3 a, Vec3 b, float ra, float rb, Color col) {
    Vec3 dir = normalize(b-a);
    Vec3 x = normalize(cross(dir, std::fabs(dir.y) > .9f ? Vec3{0,0,1} : Vec3{0,1,0}));
    Vec3 y = cross(dir,x), prev = x;
    for (int i=1; i<=sides; ++i) {
      float f = 2*kPi*i/sides;
      Vec3 p = x*std::cos(f) + y*std::sin(f);
      if (ra) tri(a+prev*ra, a+p*ra, b+p*rb, col);
      if (rb) tri(b+p*rb, b+prev*rb, a+prev*ra, col);
      prev = p;
    }
  }
  void oval(Vec3 c, Vec3 r, Color col) {
    int rings = sides/2;
    auto point = [&](int i, int j) {
      float f = kPi*(float(i)/rings-.5f), t = 2*kPi*j/sides;
      return c + r*Vec3{std::cos(f)*std::cos(t), std::sin(f), std::cos(f)*std::sin(t)};
    };
    for (int i=0; i<rings; ++i) {
      Vec3 a=point(i,0), b=point(i+1,0);
      for (int j=1; j<=sides; ++j) {
        Vec3 d=point(i,j), e=point(i+1,j);
        if (i) tri(a,d,b,col);
        if (i+1<rings) tri(b,d,e,col);
        a=d; b=e;
      }
    }
  }
};

struct Anatomy {
  Sculpt s;
  const DataBlock& dna;
  Color hide, belly, trim, iris, dark = rgb(0x151221);
  void face(Vec3 centre, float size) {
    auto at = [&](float x, float y, float z) { return centre + Vec3{x,y,z}*size; };
    auto horn = [&](Vec3 a, Vec3 b, float r) { s.stem(a,b,r*size,0,trim); };
    auto jaw = dna.str("jaw"), crown = dna.str("crown");
    float z = .7f + dna.num("snout")*.009f;
    s.oval(centre, Vec3{1,.94f,1}*size, hide);
    if (jaw=="muzzle" || jaw=="fang") {
      s.oval(at(0,-.33f,z*.61f),Vec3{.66f,.43f,z*.48f}*size,belly);
      s.oval(at(0,-.4f,z*.76f),Vec3{.62f,.12f,z*.38f}*size,dark);
      s.oval(at(0,-.12f,z*.66f),Vec3{.64f,.28f,z*.47f}*size,hide);
      s.oval(at(0,-.05f,z*1.06f),Vec3{.32f,.18f,.16f}*size,dark);
    } else if (jaw=="beak") {
      horn(at(0,-.12f,.66f), at(0,-.46f,z+.5f),.51f);
      s.stem(at(0,-.46f,.64f),at(0,-.42f,z+.22f),.27f*size,0,belly);
    } else if (jaw=="maw") {
      s.oval(at(0,-.26f,.85f),Vec3{.72f,.68f,.28f}*size,dark);
      for (int i=0;i<14;i++) {
        float f=2*kPi*i/14;
        horn(at(.64f*std::cos(f),-.26f+.60f*std::sin(f),.98f),
             at(.34f*std::cos(f),-.26f+.31f*std::sin(f),1.22f),.12f);
      }
    } else if (jaw=="trunk") {
      s.stem(at(0,0,.7f),at(0,-1,z),.42f*size,.26f*size,belly);
      s.stem(at(0,-1,z),at(0,-1.55f,z+.6f),.26f*size,.18f*size,belly);
      s.oval(at(0,-1.55f,z+.6f),Vec3{.18f,.18f,.18f}*size,dark);
    }
    auto gaze = dna.str("gaze");
    int eyes = dna.integer("eyes");
    for (int i=0;i<eyes;i++) {
      float x = eyes==1 ? 0 : (i%2?1.f:-1.f)*(.44f+.10f*(i/2));
      float y = .22f+.22f*(i/2), depth=std::sqrt(std::max(.01f,1-x*x-y*y));
      Vec3 radius=Vec3{.28f,.20f,.16f}*size*(eyes==1?1.55f:eyes>2?.72f:1.f);
      s.oval(at(x,y,depth),radius*1.25f,dark);
      s.oval(at(x,y,depth+.09f),radius,iris);
      if (gaze=="compound") {
        for (int j=-1;j<=1;j++)
          s.oval(at(x+.11f*j,y+.038f,depth+.24f),radius*.18f,belly);
      } else if (gaze!="luminous") {
        s.oval(at(x,y,depth+.12f),radius*Vec3{.25f,.91f,1},dark);
        if (gaze=="hunter" && eyes==2) {
          Vec3 ridge=at(x*1.62f,y+.26f,depth-.025f);
          s.stem(ridge,at(x*.15f,y-.025f,depth+.34f),.18f*size,.066f*size,hide);
          s.stem(ridge,at(x*2.66f,y+.59f,depth-.42f),.18f*size,0,hide);
        }
      }
    }
    if (crown=="crest") for (int i=0;i<5;i++)
      horn(at(0,.72f,.52f-i*.24f),at(0,1.65f-i*.13f,-.35f-i*.28f),.27f);
    for (float x : {-1.f,1.f}) {
      if (jaw=="fang") horn(at(x*.42f,-.24f,z*.94f),at(x*.39f,-.98f,z),.125f);
      if (jaw=="trunk") horn(at(x*.48f,-.45f,.65f),at(x*.86f,.14f,z+.68f),.22f);
      if (jaw=="mandibles") {
        s.stem(at(x*.71f,-.24f,.43f),at(x*.8f,-.64f,z),size*.28f,size*.16f,trim);
        horn(at(x*.8f,-.64f,z),at(x*.08f,-.4f,z+.26f),.17f);
      }
      if (crown=="ears") {
        s.stem(at(x*.61f,.54f,0),at(x*1.04f,1.6f,-.16f),size*.42f,0,hide);
        s.tri(at(x*.4f,.61f,.36f),at(x*.99f,.61f,.24f),at(x,1.46f,-.06f),belly);
      } else if (crown=="horns" || crown=="antlers") {
        Vec3 bend=at(x*1.34f,1.15f,-.4f);
        s.stem(at(x*.55f,.49f,0),bend,size*.3f,size*.16f,trim);
        horn(bend,at(x*1.14f,2.1f,-.32f),.17f);
        if (crown=="antlers") for (int i=0;i<3;i++)
          horn(lerp(bend,centre,i*.17f),at(x*(2-i*.55f),1.75f-i*.08f,.1f),.12f);
      } else if (crown=="antennae") {
        auto tip=at(x*1.15f,2,1);
        s.stem(at(x*.38f,.7f,.3f),tip,.075f*size,.04f*size,hide);
        s.oval(tip,Vec3{.13f,.13f,.13f}*size,iris);
      } else if (crown=="fins") for(int i=0;i<4;i++)
        horn(at(x*.8f,.42f-i*.25f,0),at(x*1.68f,1-i*.53f,-.56f),.24f);
    }
  }

  void limb(Vec3 a, Vec3 b, float r) {
    s.stem(a,b,r,r*.72f,hide);
    s.oval(a,{r,r,r},hide);
    s.oval(b,Vec3{r,r,r}*.74f,hide);
  }

  void hand(Vec3 p, float x) {
    auto style=dna.str("hands");
    s.oval(p,{.09f,.11f,.09f},hide);
    if (style=="clubs") s.oval(p,{.16f,.19f,.15f},trim);
    else if (style=="scythes") {
      Vec3 edge=p+Vec3{x*.09f,-.15f,.18f};
      s.stem(p,edge,.082f,.055f,trim);
      s.stem(edge,p+Vec3{0,.21f,.46f},.062f,0,trim);
    } else if (style=="pincers") {
      for (float d : {-1.f,1.f}) {
        auto knuckle=p+Vec3{d*.105f,-.085f,.14f};
        s.stem(p,knuckle,.10f,.075f,hide);
        s.stem(knuckle,p+Vec3{d*.03f,-.10f,.34f},.08f,0,trim);
      }
    } else for (int i=-1;i<=1;i++) {
      Vec3 tip=p+Vec3{i*.052f,-.067f,.03f};
      if (style=="tendrils") {
        auto bend=tip+Vec3{i*.067f,-.21f,.14f};
        s.stem(tip,bend,.038f,.026f,belly);
        s.stem(bend,bend+Vec3{x*.04f,.12f,.25f},.027f,0,trim);
      } else s.stem(tip,tip+Vec3{i*.025f,-.115f,.12f},.035f,0,trim);
    }
  }

  void build() {
    auto& j=s.rig.joints;
    auto pct=[&](const char* key) { return std::clamp(dna.num(key,100)*.01f,0.f,3.f); };
    float w=.29f*pct("bulk"), depth=.15f+.28f*w, hock=pct("hock"), leg=.82f*pct("stride");
    float lean=pct("hunch"), arm=.36f*pct("reach"), neck=.23f*pct("neck");
    int heads=dna.integer("heads"), pairs=dna.integer("arms")/2;
    float skull=.215f*pct("skull")*(heads>1?.75f:1);
    Vec3 hip=j[Pelvis]={0,leg+.11f,0};
    Vec3 chest=j[Chest]=hip+Vec3{0,.52f-.14f*lean,.48f*lean};
    j[Spine]=lerp(hip,chest,.46f);
    Vec3 head=j[Head]=chest+Vec3{0,.14f+neck*(1-.64f*lean),.08f+lean*(neck+.17f)};
    s.bind(Pelvis);
    s.oval(hip,{w*.85f,.215f,depth},hide);
    s.bind(Spine);
    s.oval(j[Spine],{w*.80f,.36f,depth*.92f},hide);
    s.oval(j[Spine]+Vec3{0,0,depth*.43f},{w*.64f,.30f,depth*.61f},belly);
    s.bind(Chest);
    s.oval(chest,{w*1.12f,.33f,depth},hide);
    s.oval(chest+Vec3{0,0,depth*.41f},{w*.87f,.27f,depth*.68f},belly);
    if (!heads) face(chest+Vec3{0,0,depth*.65f},std::min(skull,w));
    for (int i=0;i<heads;i++) {
      float side=i-(heads-1)*.5f;
      Vec3 p=head+Vec3{side*skull*2.42f,-std::fabs(side)*.085f,0};
      s.bind(Chest);
      limb(chest,p,skull*.69f);
      s.bind(Head,head,0,side*.15f);
      face(p,skull);
    }

    auto back=dna.str("back");
    s.bind(Chest);
    if (back=="shell") s.oval(chest+Vec3{0,-.12f,-depth*.65f},{w*1.24f,.52f,.29f},trim);
    for (int i=0;i<6;i++) {
      Vec3 p=chest+Vec3{0,.24f-i*.092f,-depth*.65f-i*.036f*lean};
      if (back=="plates") s.oval(p,{w*.94f,.095f,.185f},i%2?hide:trim);
      if (back=="sail") {
        auto tip=p+Vec3{0,.26f,-.32f-.21f*std::sin(i*.62f)};
        s.stem(p,tip,.035f,0,trim);
        s.tri(p,tip,p+Vec3{0,-.15f,-.38f},belly);
      }
      if (back=="spines") for(float x : {-1.f,1.f})
        s.stem(p+Vec3{x*w*.36f,0,0},p+Vec3{x*w*.69f,.21f,-.33f},.082f,0,trim);
    }

    for (float x : {-1.f,1.f}) {
      int a=x>0?ArmL:ArmR, t=x>0?ThighL:ThighR;
      Vec3 thigh=j[t]=hip+Vec3{x*(.065f+w*.39f),0,0};
      Vec3 knee=j[t+1]=thigh+Vec3{0,-leg*.46f,leg*.25f*hock};
      Vec3 foot=j[t+2]={thigh.x,.11f,0};
      Vec3 heel=lerp(knee,foot,.65f)+Vec3{0,0,-leg*.30f*hock};
      s.bind(Bone(t));
      limb(thigh,knee,.09f+w*.21f);
      s.bind(Bone(t+1));
      limb(knee,heel,.098f);
      limb(heel,foot,.072f);
      s.bind(Bone(t+2));
      auto feet=dna.str("feet");
      s.oval(foot+Vec3{0,-.017f,.05f},{.111f,.093f,.16f},feet=="hooves"?dark:hide);
      if (feet=="paws" || feet=="talons") for(int i=-1;i<=1;i++) {
        auto toe=foot+Vec3{i*.066f,-.05f,.16f};
        s.oval(toe,{.047f,.057f,.083f},belly);
        s.stem(toe,toe+Vec3{i*.038f,-.046f,feet=="talons"?.2f:.114f},.037f,0,trim);
      }

      Vec3 shoulder=j[a]=chest+Vec3{x*(w+.062f),.056f,0};
      if (pairs) {
        s.bind(Chest);
        limb(chest,shoulder,.083f+w*.11f);
      }
      Vec3 elbow=j[a+1]=shoulder+Vec3{0,-arm,0};
      Vec3 wrist=j[a+2]=elbow+Vec3{0,-arm,.055f};
      for (int i=0;i<pairs;i++) {
        // Primary arms track combat poses. Secondary pairs fan out from the ribs.
        Vec3 p=shoulder+Vec3{-x*i*.038f,-i*.135f,-i*.036f};
        Vec3 q=elbow+Vec3{x*i*.16f,-i*.08f,-i*.18f};
        Vec3 end=wrist+Vec3{x*i*.26f,i*.052f,-i*.13f};
        if (i) s.bind(Chest,p,0,x*i*.15f);
        else s.bind(Bone(a));
        limb(p,q,(.068f+w*.15f)/(1+i*.25f));
        if (!i) s.bind(Bone(a+1));
        limb(q,end,i?.07f:.103f);
        if (!i) s.bind(Bone(a+2));
        hand(end,x);
      }

      Vec3 root=chest+Vec3{x*w*.51f,.08f,-depth*.63f};
      if (back=="wings") {
        s.bind(Chest,root,x);
        Vec3 hub=root+Vec3{x*.67f,.58f,-.18f}, prev=root;
        limb(root,hub,.068f);
        for (int i=0;i<5;i++) {
          float f=i*.25f;
          Vec3 tip=root+Vec3{x*(.39f+1.06f*f),-.54f+1.23f*f*f,-.46f};
          s.tri(hub,prev,tip,i%2?belly:hide);
          s.stem(hub,tip,.038f,0,trim);
          prev=tip;
        }
      } else if (back=="tendrils") for (int i=0;i<4;i++) {
        s.bind(Chest,root,0,x*(.27f+i*.06f));
        auto bend=root+Vec3{x*(.48f+i*.13f),.67f-i*.28f,-.44f};
        limb(root,bend,.072f);
        s.stem(bend,bend+Vec3{x*.23f,.34f-i*.18f,.37f},.052f,0,trim);
      }
    }
    int tails=dna.integer("tails");
    for(int i=0;i<tails;i++) {
      Vec3 p=hip+Vec3{0,0,-depth*.44f}, root=p;
      s.bind(Pelvis,root,0,.38f);
      for(int n=0;n<8;n++) {
        auto q=p+Vec3{(i-(tails-1)*.5f)*.086f,(n-4)*.024f,-.17f}*pct("length");
        s.stem(p,q,.133f-.013f*n,.121f-.013f*n,n%3?hide:belly);
        p=q;
      }
      auto tip=dna.str("tip");
      if (tip=="mace") s.oval(p,{.16f,.16f,.16f},trim);
      else if (tip=="fan") for(int k=-2;k<=2;k++) s.stem(p,p+Vec3{k*.13f,.14f,-.3f},.094f,0,trim);
      else s.stem(p,p+Vec3{0,tip=="barb"?.30f:.065f,-.16f},tip=="barb"?.11f:.032f,0,trim);
    }
    float height=0;
    for (auto& part : s.rig.creature.surfaces)
      for (auto& v : part.vertices) height=std::max(height,v.pos.y);
    s.rig.baseHeight=height;
  }
};
} // namespace

void growCreature(Rig& rig, const DataBlock& d, bool fine) {
  rig = Rig{};
  Anatomy a{{rig,fine?10:6},d,d.color("hide",{}),d.color("belly",{}),d.color("trim",{}),d.color("iris",{})};
  a.build();
}

void Creature::draw(Renderer& r, const Mat4 bones[], float time, float beat, float swing, float flash) const {
  std::vector<Vertex3> posed;
  for (auto& part : surfaces) {
    Mat4 m=bones[part.bone];
    if (part.flap || part.sway) {
      float angle=part.flap*(-.24f+(.08f+beat*.65f)*std::sin(time*(2+beat*6)))
                  +part.sway*(std::sin(time*1.8f+part.sway*5)+swing);
      m=m*makeTransform(part.pivot,rotY(angle))*translation(-part.pivot);
    }
    posed.clear();
    for (auto& v : part.vertices)
      posed.push_back({transform(m,v.pos),flash>0?mix(v.color,rgb(0xffffff),clamp01(flash)):v.color});
    if (!posed.empty()) r.solid(posed.data(),int(posed.size()));
  }
}
} // namespace neo
