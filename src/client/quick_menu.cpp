#include "client/quick_menu.h"
#include "client/figure.h"
#include <functional>

namespace neo {

QuickMenu::QuickMenu(const Defs& defs, const Bestiary& book, uint32_t seed) : rng_(seed) {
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

QuickMenu::Result QuickMenu::key(Key k) {
  switch (k) {
    case Key::F2: case Key::Escape: return Back;
    case Key::Enter:
      if (!players_.empty()) return Start;
      notice_="Add a playable unit first";
      break;
    case Key::Tab: choose((tab_+1)%(lists_[3].empty()?3:4),0); break;
    case Key::Up: case Key::Down: choose(tab_,std::max(row_,k==Key::Up?0:-1)+(k==Key::Up?-1:1)); break;
    case Key::K:
      if (tab_>=2) { kit_=(kit_+1)%int(lists_[0].size()); choose(tab_,row_); }
      break;
    case Key::R: pick_=randomHero(); tab_=0; row_=-1; notice_.clear(); break;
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

void QuickMenu::preview(Renderer& r, Looks& looks, int w, int h, float scale) {
  Look look=looks.closeUp(r,pick_.body,pick_.look);
  auto& rig=*look.rig;
  Unit u;
  u.scale=scaleFor(1.8f);
  float size=1.8f/rig.baseHeight;
  Mat4 bones[kBones];
  poseToMatrices(targetPose(u,time_),rig.joints,rig.body>=0?rig.align:nullptr,
                 makeTransform({0,100,0},{},{size,size,size}),bones);
  Camera cam;
  cam.pitch=.14f;
  cam.yaw=.42f+.38f*std::sin(time_*.62f);
  cam.focus={0,100.54f,0};
  cam.pixelsPerMetre=scale*158/std::max(1.f,std::round(h/360.f));
  r.begin(cam,w,h,time_);
  r.light({cam.focus+cam.right*1.4f+cam.back,3,{.5f,.6f,.8f}});
  drawFigure(r,look,bones,{},time_,0);
  r.end();
}

QuickMenu::Result QuickMenu::frame(Renderer& r, Looks& looks, const InputState& in, float dt, int w, int h) {
  for (auto& e : in.events) if (e.type==InputEvent::KeyDown) {
    auto result=key(e.key);
    if(result!=Editing) return result;
  }
  time_+=std::min(dt,.08f);
  float s=std::min(w/1280.f,h/720.f), ox=(w-1280*s)/2, oy=(h-720*s)/2;
  preview(r,looks,w,h,s);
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
  auto bind=[&](Key k){ return [&,k]{ result=key(k); }; };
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
  button(28,592,356,46,"R   Roll a hero",line,yellow,bind(Key::R));
  button(28,651,356,44,"Esc   Back",panel,white,bind(Key::Escape));
  auto centre=[&](float y,float size,std::string label,Color c) {
    text(640-Renderer::textWidth(label,size)*.5f,y,size,label,c);
  };
  centre(22,2.6f,pick_.name,white);
  centre(62,1.8f,pick_.role+"   /   "+std::to_string(int(pick_.health))+" HP",dim);
  if(tab_>=2) button(450,475,380,35,"K   Kit: "+lists_[0][kit_].name,line,yellow,bind(Key::K));
  else centre(486,1.8f,"Basic attack   "+pick_.basic,dim);
  for (int i=0;i<int(pick_.powers.size());i++)
    text(495,521+i*20.f,1.8f,std::string(1,"QWER"[i])+"   "+pick_.powers[i],white);
  centre(609,1.6f,notice_.empty()?"Pick a side for this unit":notice_,notice_.empty()?dim:yellow);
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
      button(896,top,360,34,"",line,white,[this,i,enemy]{
        auto& entries=enemy?enemies_:players_;
        entries.erase(entries.begin()+i);
        notice_.clear();
      });
      text(908,top+10,1.7f,std::to_string(i+1),color);
      text(930,top+10,1.7f,list[i].name,white);
      text(1220-Renderer::textWidth(list[i].role,1.4f),top+12,1.4f,list[i].role,dim);
      text(1234,top+10,1.7f,"x",color);
    }
  };
  team(false); team(true);
  text(896,610,1.5f,"Click a row to remove it",dim);
  button(896,651,360,44,enemies_.empty()?"Enter   Practice":"Enter   Start battle",players_.empty()?panel:yellow,ink,bind(Key::Enter));
  r.flushUi();
  if (click) click();
  return result;
}
} // namespace neo
