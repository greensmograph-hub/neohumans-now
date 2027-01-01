#include "client/quick_menu.h"
#include "client/figure.h"
#include <functional>
#include <cstdio>

namespace neo {
namespace {
struct CostumeSlot { const char* label; const char* key; int packCount=8; };
constexpr CostumeSlot slots[] = {
  {"Head","headgear",18}, {"Shoulders","shoulders_part",17}, {"Wrists","wrist_part"},
  {"Waist","waist_part"}, {"Shins","shin_part"}, {"Back","back_part",14},
  {"Hand","weapon",20}, {"Offhand","offhand",20}, {"Fabric","pattern",10}
};
std::string metres(float height) {
  char buf[24];
  std::snprintf(buf,sizeof buf,"%.2f m",double(height));
  return buf;
}
}

QuickMenu::QuickMenu(const Defs& defs, const Bestiary& book, uint32_t seed, const Catalog& catalog) : rng_(seed) {
  capes_=catalog.names("cape_style");
  weaves_=catalog.names("cape_weave");
  for (auto& outfit : catalog.outfits)
    if (outfit.str("collection")=="skyline") suits_.push_back(outfit);
    else if (outfit.str("collection")=="mantles") mantles_.push_back(outfit);
    else if (outfit.str("collection")=="crossroads") {
      crossroads_.push_back(outfit);
      fabrics_.push_back(outfit.str("pattern"));
    }
  for (auto& [id,d] : defs.units) {
    if (d.civilian || id.starts_with("#")) continue;
    lists_[d.hero ? 0 : 1].push_back(d);
  }
  for (auto& p : book.presets) {
    UnitDef d;
    d.name=p.id;
    setValue(d.look,"creature",p.id);
    d.look=book.resolve(d.look);
    lists_[2].push_back(d);
  }
  choose(0,0);
  players_.push_back(pick_);
  enemies_.push_back(defs.units.at("thug"));
  enemies_.push_back(defs.units.at("gunner"));
}

void QuickMenu::refresh(const Bestiary& book, const DataBlock* lab) {
  auto& saved=lists_[3];
  saved.clear();
  auto append=[&](std::string name,const DataBlock& design) {
    UnitDef d;
    d.name=name;
    d.look=book.resolve(design);
    saved.push_back(d);
  };
  if (lab) labDesign_=*lab;
  if (labDesign_.find("creature")) append("Lab design",labDesign_);
  for (int slot=1;slot<=9;slot++) {
    std::vector<std::string> errors;
    auto data=loadData("creature-"+std::to_string(slot)+".txt",errors);
    if (errors.empty() && data.size()==1 && data[0].type=="creature" && data[0].find("creature"))
      append("Slot "+std::to_string(slot),data[0]);
  }
  if (lab || tab_==3) choose(saved.empty()?2:3,0);
}

void QuickMenu::choose(int tab,int row) {
  auto& options=lists_[tab];
  if (options.empty()) { notice_="Save a creature in the lab first"; return; }
  notice_.clear();
  tab_=tab;
  row_=(row+int(options.size()))%int(options.size());
  auto& selected=options[row_];
  if (tab<2) pick_=selected;
  else {
    pick_=lists_[0][kit_];
    pick_.look=selected.look;
    pick_.name=selected.name;
  }
  suit_=0;
  baseLook_=pick_.look;
}

UnitDef QuickMenu::randomHero() {
  auto& heroes=lists_[0];
  auto roll=[&]() -> const UnitDef& { return heroes[rng_.range(0,int(heroes.size())-1)]; };
  auto d=roll();
  d.name=d.name.substr(0,d.name.find(' '))+" "+std::to_string(rng_.range(10,99));
  // Keep the basic attack and mobility together, remix compatible ability slots.
  for (size_t i=0;i<d.powers.size();i++) {
    auto& other=roll();
    if (i<other.powers.size()) d.powers[i]=other.powers[i];
  }
  for (auto key : {"torso","legs","mask","accent","boots","gloves","cape"}) {
    if (d.look.find(key)) setValue(d.look,key,colorText(rgb((rng_.next() & 0xbfbfbf)|0x303030)));
  }
  if (!mantles_.empty() && rng_.chance(.2f)) {
    mergeValues(d.look,mantles_[rng_.range(0,int(mantles_.size())-1)]);
    return d;
  }
  if (!crossroads_.empty() && rng_.chance(.35f)) {
    mergeValues(d.look,crossroads_[rng_.range(0,int(crossroads_.size())-1)]);
    return d;
  }
  for (auto slot : slots) if (rng_.chance(.58f) && std::string(slot.key)!="pattern") {
    const auto& names=Parts::names(slot.key);
    setValue(d.look,slot.key,names[rng_.range(1,slot.packCount)]);
  }
  return d;
}

void QuickMenu::add(bool enemy) {
  auto& team=enemy?enemies_:players_;
  if (team.size()>=(enemy?8u:4u)) {
    notice_=enemy?"Opposition full. Remove a row.":"Squad full. Remove a row.";
    return;
  }
  team.push_back(pick_);
  notice_.clear();
}

// Picks retain their source id until deployment, including remixed heroes and kits.
float QuickMenu::nativeHeight(const UnitDef& unit) const {
  for (int i : {0,1}) for (auto& d : lists_[i]) if (d.id==unit.id) return d.height;
  return unit.height;
}

void QuickMenu::resize(UnitDef& unit, int steps) {
  // Integer centimetres preserve roster heights such as 1.82 m across repeated edits.
  int cm=int(std::round(unit.height*100));
  unit.height=steps ? std::clamp(cm+10*steps,50,2400)/100.f : nativeHeight(unit);
  notice_.clear();
}

QuickMenu::Result QuickMenu::key(Key k, bool coarse) {
  if (tab_==0 && k>=Key::Num1 && k<=Key::Num9) {
    auto slot=slots[int(k)-int(Key::Num1)];
    if (k==Key::Num9) {
      if (fabrics_.empty()) return Editing;
      auto it=std::find(fabrics_.begin(),fabrics_.end(),pick_.look.str("pattern"));
      int n=int(fabrics_.size());
      int i=it==fabrics_.end()?(coarse?0:-1):int(it-fabrics_.begin());
      for(auto key : {"pattern","arm_pattern","leg_pattern"})
        setValue(pick_.look,key,fabrics_[(i+n+(coarse?-1:1))%n]);
      return Editing;
    }
    const auto& names=Parts::names(slot.key);
    auto current=pick_.look.str(slot.key,"none");
    int i=int(std::find(names.begin(),names.end(),current)-names.begin());
    int n=int(names.size());
    setValue(pick_.look,slot.key,names[(i+n+(coarse?-1:1))%n]);
  }
  switch (k) {
    case Key::F2: case Key::Escape: return Back;
    case Key::Enter:
      if (!players_.empty()) return Start;
      notice_="Add a playable unit first";
      break;
    case Key::Tab: choose((tab_+1)%(lists_[3].empty()?3:4),0); break;
    case Key::Up: case Key::Down: choose(tab_,std::max(row_,k==Key::Up?0:-1)+(k==Key::Up?-1:1)); break;
    case Key::G:
      if (tab_==0 && !crossroads_.empty()) {
        int n=int(crossroads_.size())+1,i=0;
        for (int j=0;j<n-1;j++) if (pick_.look.str("emblem")==crossroads_[j].str("emblem")) i=j+1;
        i=(i+n+(coarse?-1:1))%n;
        setValue(pick_.look,"emblem",i?crossroads_[i-1].str("emblem"):"none");
        setValue(pick_.look,"backing",i?"disc":"none");
        setValue(pick_.look,"emblem_size","0.066");
      }
      break;
    case Key::L: case Key::P:
      if (tab_==0) {
        const bool cut=k==Key::L;
        const auto& names=cut?capes_:weaves_;
        if (names.empty()) break;
        auto key=cut?"cape_style":"cape_weave";
        auto current=pick_.look.str(key,cut && pick_.look.find("cape")?"long":names.front());
        int n=int(names.size());
        int i=int(std::find(names.begin(),names.end(),current)-names.begin())%n;
        setValue(pick_.look,key,names[(i+n+(coarse?-1:1))%n]);
      }
      break;
    case Key::B: rear_=!rear_; break;
    case Key::T: gearPage_=!gearPage_; break;
    case Key::O: case Key::J: case Key::M:
      if (tab_==0) {
        if (collectionKey_!=k) suit_=0;
        collectionKey_=k;
        int count=int(collection().size())+1;
        suit_=(suit_+count+(coarse?-1:1))%count;
        pick_.look=baseLook_;
        if (suit_) mergeValues(pick_.look,collection()[suit_-1]);
      }
      break;
    case Key::Minus: resize(pick_,coarse?-10:-1); break;
    case Key::Equals: resize(pick_,coarse?10:1); break;
    case Key::Num0: resize(pick_,0); break;
    case Key::K:
      if (tab_>=2) {
        float height=pick_.height;
        bool customized=height!=nativeHeight(pick_);
        kit_=(kit_+1)%int(lists_[0].size());
        choose(tab_,row_);
        if (customized) pick_.height=height;
      }
      break;
    case Key::R: pick_=randomHero(); baseLook_=pick_.look; suit_=0; tab_=0; row_=-1; notice_.clear(); break;
    case Key::A: add(false); break;
    case Key::E: add(true); break;
    case Key::C: players_.clear(); notice_.clear(); break;
    case Key::X: enemies_.clear(); notice_.clear(); break;
    case Key::S:
      players_.clear();
      for (int i=0;i<4;i++) players_.push_back(randomHero());
      notice_.clear();
      break;
    case Key::F:
      enemies_.clear();
      for(int i=0;i<4;i++) enemies_.push_back(lists_[1][rng_.range(0,int(lists_[1].size())-1)]);
      notice_.clear();
      break;
    default: break;
  }
  return Editing;
}

void QuickMenu::preview(Renderer& r, Looks& looks, int w, int h, float scale, float dt) {
  Look look=looks.closeUp(r,pick_.body,pick_.look);
  auto& rig=*look.rig;
  Unit u;
  u.height=pick_.height;
  u.scale=scaleFor(u.height,pick_.density);
  // Fit giants to the same stage, leaving the 1.8 m reference bar at true relative scale.
  float size=1.8f*std::min(1.f,u.height/1.8f)/rig.baseHeight;
  Mat4 bones[kBones];
  poseToMatrices(targetPose(u,time_),rig.joints,rig.body>=0?rig.align:nullptr,
                 makeTransform({0,100,0},{},{size,size,size}),bones);
  Camera cam;
  cam.pitch=.14f;
  cam.yaw=(rear_?kPi:0.f)+.42f+.38f*std::sin(time_*.62f);
  cam.focus={0,100.54f,0};
  cam.pixelsPerMetre=scale*158/std::max(1.f,std::round(h/360.f));
  r.begin(cam,w,h,time_);
  r.light({cam.focus+cam.right*1.4f+cam.back,3,{.5f,.6f,.8f}});
  drawFigure(r,look,bones,{},time_,0);
  const float capeScale=std::min(1.f,u.height/1.8f);
  if (look.cape) {
    CapeMotion motion{};
    motion.behind={0,0,-1};
    motion.feet={0,100,0};
    motion.time=time_;
    motion.dt=dt;
    motion.scale=capeScale;
    motion.fresh=lastCape_!=look.cape || lastScale_!=capeScale;
    drawCape(r,look,bones,capeChain_,motion);
  }
  lastCape_=look.cape;
  lastScale_=capeScale;
  r.end();
}

QuickMenu::Result QuickMenu::frame(Renderer& r, Looks& looks, const InputState& in, float dt, int w, int h) {
  for (auto& e : in.events) if (e.type==InputEvent::KeyDown) {
    auto result=key(e.key,e.shift);
    if(result!=Editing) return result;
  }
  time_+=std::min(dt,.08f);
  float s=std::min(w/1280.f,h/720.f), ox=(w-1280*s)/2, oy=(h-720*s)/2;
  preview(r,looks,w,h,s,dt);
  auto ink=rgb(0x0d1420), panel=rgb(0x192638), line=rgb(0x25374c), white=rgb(0xf1f4f7);
  auto dim=rgb(0x9bb1c6), mint=rgb(0x77f1cd), coral=rgb(0xff947c), yellow=rgb(0xffd275);
  auto box=[&](float x,float y,float dx,float dy,Color c) { r.rect(ox+x*s,oy+y*s,dx*s,dy*s,c); };
  auto text=[&](float x,float y,float size,std::string label,Color col) { r.text(ox+x*s,oy+y*s,size*s,label,col); };
  std::function<void()> click;
  auto button=[&](float x,float y,float dx,float dy,std::string label,Color bg,Color fg,std::function<void()> action) {
    auto inside=[&](float a,float b) { a=(a-ox)/s; b=(b-oy)/s; return a>=x&&a<x+dx&&b>=y&&b<y+dy; };
    if (inside(in.mouseX,in.mouseY)) bg=mix(bg,white,.13f);
    box(x,y,dx,dy,bg);
    float size=std::min(2.f,(dx-16)/std::max(1.f,float(label.size())*6));
    text(x+(dx-Renderer::textWidth(label,size))*.5f,y+(dy-7*size)*.5f,size,label,fg);
    for (auto& e : in.events)
      if(e.type==InputEvent::MouseDown && e.button==MouseButton::Left && inside(e.x,e.y)) click=action;
  };
  Result result=Editing;
  auto bind=[&](Key k){ return [&,k]{ result=key(k,in.down[int(Key::Shift)]); }; };
  auto heightControl=[&](float x,float y,float width,UnitDef& unit,Color color) {
    const int step=in.down[int(Key::Shift)]?10:1;
    float mx=(in.mouseX-ox)/s, my=(in.mouseY-oy)/s;
    if (mx>=x && mx<x+width && my>=y && my<y+34) {
      for (auto& event : in.events) if (event.type==InputEvent::Wheel && event.y!=0)
        resize(unit,(event.shift?10:1)*(event.y>0?1:-1));
    }
    button(x,y,30,34,"-",line,white,[&,step]{resize(unit,-step);});
    button(x+31,y,width-62,34,metres(unit.height),panel,color,[&]{resize(unit,0);});
    button(x+width-30,y,30,34,"+",line,white,[&,step]{resize(unit,step);});
  };
  box(-ox/s,-oy/s,410+ox/s,h/s,ink);
  box(870,-oy/s,410+ox/s,h/s,ink);
  box(410,-oy/s,460,98+oy/s,ink);
  box(410,468,460,252+oy/s,ink);
  text(28,25,3,"QUICK BATTLE",mint);
  text(28,65,1.5f,"ROSTER    /    TAB + ARROWS",dim);
  const char* tabs[]={"Heroes","Foes","Beasts","Saved"};
  for(int i=0;i<4;i++)
    button(28+i*90.f,98,86,38,tabs[i],tab_==i?mint:line,tab_==i?ink:white,[this,i]{choose(i,0);});
  for(int i=0;i<int(lists_[tab_].size());i++) {
    auto& d=lists_[tab_][i];
    float y=150+i*43.f;
    button(28,y,356,39,"",i==row_?line:panel,white,[this,i]{choose(tab_,i);});
    if (i==row_) box(28,y,4,39,mint);
    text(42,y+12,2,d.name,i==row_?mint:white);
    text(42+std::max(0.f,328-Renderer::textWidth(d.role,1.5f)),y+14,1.5f,d.role,dim);
  }
  if (tab_==0) {
    button(28,328,104,34,"O Skyline",line,collectionKey_==Key::O?yellow:white,bind(Key::O));
    button(136,328,140,34,"J Crossroads",line,collectionKey_==Key::J?yellow:white,bind(Key::J));
    button(280,328,104,34,"M Mantles",line,collectionKey_==Key::M?yellow:white,bind(Key::M));
    button(28,367,232,33,gearPage_?"T  Armor":"T  Gear + fabric",line,mint,bind(Key::T));
    button(265,367,119,33,rear_?"B Front":"B Rear",line,mint,bind(Key::B));
    if (gearPage_) {
      button(28,514,356,30,"G   Badge: "+pick_.look.str("emblem","none"),panel,mint,bind(Key::G));
      button(28,548,176,30,"L Cut: "+pick_.look.str("cape_style",pick_.look.find("cape")?"long":"none"),panel,mint,bind(Key::L));
      button(208,548,176,30,"P Weave: "+pick_.look.str("cape_weave","plain"),panel,mint,bind(Key::P));
    }
    for (int i=gearPage_?6:0;i<(gearPage_?9:6);i++) {
      auto slot=slots[i];
      float y=406+(i%6)*30.f;
      button(28,y,356,28,"",panel,white,bind(Key(int(Key::Num1)+i)));
      text(42,y+10,1.7f,std::to_string(i+1)+"  "+slot.label,dim);
      auto name=pick_.look.str(slot.key,"none");
      if (i==8 && !name.empty() && name[0]>='0' && name[0]<='9') name="base";
      text(351-Renderer::textWidth(name,1.7f),y+10,1.7f,name,name=="none"?dim:mint);
      text(363,y+10,1.7f,">",mint);
    }
  }
  button(28,592,356,46,"R   Roll a hero",line,yellow,bind(Key::R));
  button(28,651,356,44,"Esc   Back",panel,white,bind(Key::Escape));
  auto centre=[&](float y,float size,std::string label,Color c) {
    text(640-Renderer::textWidth(label,size)*.5f,y,size,label,c);
  };
  centre(15,2.4f,pick_.name,white);
  if (tab_==0 && suit_) centre(41,1.7f,collection()[suit_-1].id,yellow);
  centre(62,1.8f,pick_.role+"   /   "+std::to_string(int(pick_.health))+" HP",dim);
  float ref=281.f*std::min(1.f,1.8f/pick_.height);
  box(433,444-ref,2,ref,dim);
  box(433,444-ref,10,2,dim);
  box(433,444,10,2,dim);
  text(433,424-ref,1.5f,"1.8 m",white);
  if(tab_>=2) button(450,475,380,35,"K   Kit: "+lists_[0][kit_].name,line,yellow,bind(Key::K));
  else centre(486,1.8f,"Basic attack   "+pick_.basic,dim);
  for (int i=0;i<int(pick_.powers.size());i++)
    text(495,521+i*20.f,1.8f,std::string(1,"QWER"[i])+"   "+pick_.powers[i],white);
  text(450,597,1.8f,"HEIGHT",dim);
  heightControl(548,586,184,pick_,yellow);
  button(744,586,86,34,"Reset",line,white,bind(Key::Num0));
  centre(629,1.4f,notice_.empty()?"Click or scroll 0.1 m   /   Shift for 1 m":notice_,notice_.empty()?dim:yellow);
  button(428,651,205,44,"A  + Squad",mint,ink,bind(Key::A));
  button(647,651,205,44,"E  + Enemy",coral,ink,bind(Key::E));
  auto team=[&](bool enemy) {
    float y=enemy?246.f:23.f;
    auto& list=enemy?enemies_:players_;
    Color color=enemy?coral:mint;
    text(896,y+5,2,(enemy?"ENEMY  ":"SQUAD  ")+std::to_string(list.size())+(enemy?"/8":"/4"),color);
    button(1038,y-5,112,36,enemy?"F  Roll":"S  Roll",line,white,bind(enemy?Key::F:Key::S));
    button(1158,y-5,98,36,enemy?"X Clear":"C Clear",panel,dim,bind(enemy?Key::X:Key::C));
    for (int i=0;i<(enemy?8:4);i++) {
      float top=y+44+i*39.f;
      if (i>=int(list.size())) {
        box(896,top,360,34,panel);
        text(909,top+10,1.7f,"-",dim);
        continue;
      }
      box(896,top,184,34,panel);
      heightControl(1082,top,142,list[i],color);
      button(1226,top,30,34,"x",panel,dim,[this,i,enemy]{
        auto& entries=enemy?enemies_:players_;
        entries.erase(entries.begin()+i);
        notice_.clear();
      });
      text(904,top+10,1.7f,std::to_string(i+1),color);
      text(924,top+4,std::min(1.6f,150.f/Renderer::textWidth(list[i].name,1)),list[i].name,white);
      text(924,top+20,1.25f,list[i].role,dim);
    }
  };
  team(false); team(true);
  text(896,610,1.5f,"Click height to reset   /   x removes",dim);
  button(896,651,360,44,enemies_.empty()?"Enter   Practice":"Enter   Start battle",players_.empty()?panel:yellow,ink,bind(Key::Enter));
  r.flushUi();
  if (click) click();
  return result;
}
} // namespace neo
