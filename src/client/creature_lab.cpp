#include "client/creature_lab.h"
#include <fstream>

namespace neo {
namespace {
int cycle(int n, size_t size) { return (n%int(size)+int(size))%int(size); }
}

CreatureLab::CreatureLab(Looks& l, uint32_t seed, int index)
    : looks(l), book(l.bestiary()), rng(seed) { choose(index); }

void CreatureLab::remember() {
  status.clear();
  if (history.size()>=64) history.erase(history.begin());
  history.push_back(traits);
}
void CreatureLab::restore() {
  if (history.empty()) return;
  traits=history.back();
  history.pop_back();
  for (int i=0;i<int(book.presets.size());i++)
    if (book.presets[i].id==traits.str("creature")) preset=i;
  status="Undone";
}
void CreatureLab::choose(int i) {
  preset=cycle(i,book.presets.size());
  DataBlock d;
  setValue(d,"creature",book.presets[preset].id);
  traits=book.resolve(d);
}
void CreatureLab::edit(int step) {
  remember();
  auto& panel=book.pages[page];
  auto& key=panel.values[row].first;
  auto options=panel.list(key);
  int i=int(std::find(options.begin(),options.end(),traits.str(key))-options.begin());
  setValue(traits,key,options[cycle(i+step,options.size())]);
}
void CreatureLab::file(bool save) {
  std::string path="creature-"+std::to_string(slot)+".txt";
  if (save) {
    std::ofstream out(path);
    out<<"[creature custom]\n";
    for (auto& [k,v] : traits.values) out<<k<<" = "<<v<<"\n";
    out.close();
    status=out?"Saved "+path:"Save failed";
  } else {
    std::vector<std::string> errors;
    auto blocks=loadData(path,errors);
    if (!errors.empty() || blocks.size()!=1 || blocks.front().type!="creature" || !blocks.front().find("creature")) {
      status="Empty or invalid slot";
      return;
    }
    remember();
    traits=book.resolve(blocks.front());
    for(int i=0;i<int(book.presets.size());i++) if(book.presets[i].id==traits.str("creature")) preset=i;
    status="Loaded "+path;
  }
}

void CreatureLab::stage(Renderer& r,int w,int h,float scale) {
  auto look=looks.closeUp(r,"",traits);
  auto& rig=*look.rig;
  Unit u;
  u.scale=scaleFor(1.8f);
  if (walking) { u.stridePhase=clock*1.95f; u.vel.z=3; }
  float size=1.8f/rig.baseHeight;
  Mat4 bones[kBones];
  poseToMatrices(targetPose(u,clock),rig.joints,nullptr,makeTransform({0,10,0},{},{size,size,size}),bones);
  Camera cam;
  cam.pitch=.19f;
  cam.yaw=angle;
  float pixel=std::max(1.f,std::round(h/360.f));
  cam.pixelsPerMetre=zoom*std::min(h*.39f,(w-348*scale)*.26f)/pixel;
  cam.focus=Vec3{0,10.90f,0}-Vec3{std::cos(angle),0,-std::sin(angle)}*(174*scale/(pixel*cam.pixelsPerMetre));
  r.begin(cam,w,h,clock);
  // A dark cyclorama and a two-tone turntable, above the game's water plane.
  Vec3 centre{0,10,0};
  auto triangle=[&](Vec3 a,Vec3 b,Vec3 c,Color color) {
    Vertex3 t[]={{a,color},{b,color},{c,color}};
    r.solid(t,3);
  };
  auto quad=[&](Vec3 c,Vec3 a,Vec3 b,Color color) {
    triangle(c-a-b,c+a-b,c+a+b,color);
    triangle(c-a-b,c+a+b,c-a+b,color);
  };
  quad(cam.focus-cam.back*5,cam.right*16,cam.up*12,rgb(0x203043));
  for(int i=0;i<80;i++) {
    Vec3 a=yawDir(i*kPi/40), b=yawDir((i+1)*kPi/40);
    triangle(centre,centre+a,centre+b,rgb(0x35465a));
    triangle(centre+a,centre+b,centre+b*1.015f,rgb(0x6ff5d2));
    triangle(centre+a,centre+a*1.015f,centre+b*1.015f,rgb(0x6ff5d2));
    auto low=centre-Vec3{0,.065f,0};
    triangle(centre+a,centre+b,low+a,rgb(0x182237));
    triangle(low+a,centre+b,low+b,rgb(0x182237));
  }
  FigureLight light;
  light.wingBeat=walking?.6f:0;
  r.light({cam.focus+cam.right*1.45f+cam.back*1.1f,3.1f,{.35f,.45f,.60f}});
  drawFigure(r,look,bones,light,clock,0);
  r.end();
}

bool CreatureLab::frame(Renderer& r,const InputState& in,float dt,int w,int h) {
  float scale=std::min(h/720.f,w/990.f);
  float width=w/scale, bottom=h/scale;
  clock+=std::min(dt,.08f);
  angle+=dt*1.8f*(int(in.down[int(Key::D)])-int(in.down[int(Key::A)]));
  for (auto& e : in.events) {
    if (e.type==InputEvent::Wheel) zoom=std::clamp(zoom+.08f*e.y,.55f,2.f);
    Key key=e.type==InputEvent::KeyDown?e.key:Key::None;
    if(e.type==InputEvent::MouseDown) {
      float x=e.x/scale, y=e.y/scale;
      if (x<348) {
        if (y>=68 && y<120) key=x<174?Key::LBracket:Key::RBracket;
        if (y>=132 && y<170) { page=std::min(int(book.pages.size())-1,int(x/348*book.pages.size())); row=0; }
        if (y>=184 && y<184+42*book.pages[page].values.size()) {
          row=int((y-184)/42);
          key=x<174 || e.button==MouseButton::Right?Key::Left:Key::Right;
        }
        if (y>=580 && y<623) key=x<174?Key::R:Key::Z;
        if (y>=634 && y<675) key=x<120?Key::Num0:x<226?Key::S:Key::L;
      } else if (y>bottom-64) key=x>width-250?Key::Enter:Key::Space;
    }
    if (key>=Key::Num1 && key<=Key::Num9) { slot=int(key)-int(Key::Num0); status.clear(); }
    switch(key) {
      case Key::Enter: return true;
      case Key::Space: walking=!walking; break;
      case Key::LBracket: case Key::RBracket: remember(); choose(preset+(key==Key::LBracket?-1:1)); break;
      case Key::Tab: page=cycle(page+1,book.pages.size()); row=0; break;
      case Key::Up: case Key::Down: row=cycle(row+(key==Key::Up?-1:1),book.pages[page].values.size()); break;
      case Key::Left: case Key::Right: edit(key==Key::Left?-1:1); break;
      case Key::R:
        remember();
        for (auto& [k,v] : book.pages[page].values) {
          auto options=book.pages[page].list(k);
          setValue(traits,k,options[rng.range(0,int(options.size())-1)]);
        }
        break;
      case Key::Z: restore(); break;
      case Key::Num0: slot=slot%9+1; status.clear(); break;
      case Key::S: case Key::L: file(key==Key::S); break;
      default: break;
    }
  }
  stage(r,w,h,scale);
  auto ink=rgb(0x101824), white=rgb(0xf2f5ea), mint=rgb(0x79f5d7), grey=rgb(0x9bacc3), panel=rgb(0x202d40);
  auto box=[&](float x,float y,float dx,float dy,Color c){ r.rect(x*scale,y*scale,dx*scale,dy*scale,c); };
  auto text=[&](float x,float y,float size,const std::string& str,Color c){ r.text(x*scale,y*scale,size*scale,str,c); };
  box(0,0,348,bottom,ink);
  text(22,23,3,"CREATURE LAB",mint);
  text(268,29,1.5f,std::to_string(preset+1)+" / "+std::to_string(book.presets.size()),grey);
  box(16,68,316,52,panel);
  text(30,85,2.5f,"<",mint);
  text(61,85,2.5f,traits.str("creature"),white);
  text(302,85,2.5f,">",mint);
  for (int i=0;i<int(book.pages.size());i++) {
    float dx=348.f/book.pages.size();
    text(24+dx*i,144,2,book.pages[i].id,i==page?mint:grey);
    if (i==page) box(16+dx*i,166,dx-32,3,mint);
  }
  int n=0;
  for (auto& [key,list] : book.pages[page].values) {
    float y=184+42.f*n;
    bool active=n++==row;
    if(active) box(16,y,316,39,panel);
    text(28,y+12,2,key,active?mint:grey);
    auto val=traits.str(key);
    if (val[0]=='#') box(145,y+10,23,19,traits.color(key,white));
    text(305.f-float(val.size())*12,y+12,2,val,white);
    text(312,y+12,2,">",mint);
  }
  box(16,580,152,43,mint); box(180,580,152,43,panel);
  text(29,594,2,"R  Mutate",ink); text(202,594,2,"Z  Undo",white);
  text(22,647,2,"Slot "+std::to_string(slot),mint);
  text(128,647,2,"S Save",white); text(234,647,2,"L Load",white);
  text(22,687,1.5f,status.empty()?"1-9 select slot   Tab next page":status,grey);
  text(380,28,2,"A / D  Orbit    Wheel  Zoom    F2  Quick battle",white);
  box(370,bottom-60,194,40,ink);
  text(384,bottom-47,2,walking?"Space  Stand":"Space  Walk",white);
  box(width-248,bottom-60,226,40,mint);
  text(width-230,bottom-47,2,"Enter  Battle >",ink);
  r.flushUi();
  return false;
}
}
