#include "check.h"
#include "client/looks.h"
#include "core/random.h"

using namespace neo;

static Bestiary collection() {
  Bestiary b;
  std::string error;
  CHECK(b.load(NEO_SOURCE_DIR "/assets/data/creatures.txt",error));
  return b;
}

TEST(creature_presets_round_trip_and_override) {
  auto b=collection();
  CHECK(b.presets.size()>=9);
  for (auto& p : b.presets) {
    DataBlock input;
    setValue(input,"creature",p.id);
    auto d=b.resolve(input);
    for(auto& [k,v] : p.values) CHECK(d.str(k)==v);
    setValue(d,"arms","6");
    setValue(d,"heads","0");
    std::string text="[creature custom]\n";
    for (auto& [k,v] : d.values) text+=k+" = "+v+"\n";
    std::vector<std::string> errors;
    auto parsed=parseData(text,"save",errors);
    CHECK(errors.empty() && parsed.size()==1);
    CHECK(b.resolve(parsed.at(0)).values==d.values);
    setValue(input,"eyes","9999999999999999999");
    CHECK(b.resolve(input).integer("eyes")==2);
  }
}

TEST(creature_anatomy_and_motion) {
  auto book=collection();
  Rng rng(182);
  Rig rig;
  for (int i=0;i<160;i++) {
    DataBlock input;
    if (i<int(book.presets.size())) setValue(input,"creature",book.presets[i].id);
    else for (auto& page : book.pages) for (auto& [key,values] : page.values) {
      auto opts=page.list(key);
      setValue(input,key,opts[rng.range(0,int(opts.size())-1)]);
    }
    auto d=book.resolve(input);
    float high=0;
    for(bool fine : {true,false}) {
      growCreature(rig,d,fine);
      CHECK(rig.baseHeight>1 && rig.baseHeight<6);
      CHECK(rig.joints[FootL].x==-rig.joints[FootR].x);
      CHECK(rig.joints[ThighL].y>rig.joints[ShinL].y);
      CHECK(rig.joints[ShinL].y>rig.joints[FootL].y);
      Unit unit;
      unit.scale=scaleFor(1.8f);
      unit.vel.z=4;
      unit.stridePhase=i*.15f;
      Mat4 bones[kBones];
      poseToMatrices(targetPose(unit,i*.1f),rig.joints,nullptr,translation({}),bones);
      size_t count=0;
      int hands=0,heads=0;
      for(auto& surface : rig.creature.surfaces) {
        if(surface.bone==HandL || surface.bone==HandR) ++hands;
        if(surface.bone==Head) ++heads;
        CHECK(surface.vertices.size()%3==0);
        count+=surface.vertices.size();
        for(auto& v : surface.vertices) {
          Vec3 p=transform(bones[surface.bone],v.pos);
          CHECK(std::isfinite(length(p)) && length(p)<8);
        }
      }
      CHECK(heads==d.integer("heads"));
      CHECK(hands==(d.integer("arms")?2:0));
      CHECK(count>100 && count<120000);
      if(fine) high=float(count);
      else CHECK(float(count)<high);
    }
  }
}
