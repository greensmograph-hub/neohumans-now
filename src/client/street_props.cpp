#include "client/street_props.h"

namespace neo {
using namespace mat;

Volume streetProp(PropType t) {
  switch (t) {
    case PropType::FreightCrate: {
      Volume v(12,12,12);
      v.box(0,0,0,11,11,11,WoodLight);
      for (int x : {0,11}) for (int z : {0,11}) v.box(x,0,z,x,11,z,WoodDark);
      for (int i=0;i<12;i++) {
        for (int edge : {0,11}) {
          v.set(i,i,edge,WoodDark);
          v.set(edge,i,11-i,WoodDark);
        }
      }
      for (int y : {0,11}) v.box(0,y,0,11,y,11,WoodDark);
      for (int x : {2,9}) v.box(x,0,0,x,11,11,Steel);
      v.box(4,6,11,6,8,11,White);
      return v;
    }
    case PropType::Pallets: {
      Volume v(13,6,11);
      for (int y=0;y<6;y+=2) {
        for (int x : {0,6,12}) v.box(x,y,0,x,y,10,WoodDark);
        for (int z=0;z<11;z+=3) v.box(0,y+1,z,12,y+1,z+1,WoodLight);
      }
      return v;
    }
    case PropType::CableReel: {
      Volume v(10,12,12);
      for (int z=0;z<12;z++) for (int y=0;y<12;y++) {
        float r=std::hypot(y-5.5f,z-5.5f);
        if (r>6 || r<1.4f) continue;
        for (int x=0;x<10;x++) {
          if (x==0 || x==9) v.set(x,y,z,r<2.5f?Steel:WoodLight);
          else if (r<4.7f) v.set(x,y,z,x%2?Tire:MetalDark);
        }
      }
      return v;
    }
    case PropType::Forklift: {
      Volume v(14,23,26);
      v.box(1,2,0,12,6,15,Yellow);
      v.box(1,6,0,12,8,4,Yellow);
      v.box(2,7,5,11,7,12,MetalDark);
      v.box(4,8,5,9,12,6,Tire);
      for (int x : {0,11}) for (int z : {1,10}) {
        v.box(x,0,z,x+2,4,z+4,Tire);
        v.box(x,1,z+1,x+2,3,z+3,Steel);
      }
      for (int x : {2,11}) {
        for (int z : {4,13}) v.box(x,7,z,x,17,z,MetalDark);
        v.box(x,2,15,x,22,16,Steel);
        v.box(x,1,17,x+1,1,25,MetalDark);
      }
      v.box(1,18,3,12,18,14,Yellow);
      v.box(2,19,4,3,20,5,RedGlow);
      v.box(2,1,16,12,5,17,MetalDark);
      v.box(2,20,15,11,21,15,Steel);
      v.box(3,4,0,10,4,0,Black);
      return v;
    }
    case PropType::GasRack: {
      Volume v(11,15,7);
      v.box(0,0,0,10,0,6,MetalDark);
      for (int x : {3,7}) {
        v.box(x-1,1,1,x+1,11,5,Red);
        v.box(x-1,10,1,x+1,11,5,White);
        v.box(x,12,2,x,14,4,Steel);
        v.box(x-1,14,3,x+1,14,3,Gold);
      }
      for (int x : {0,10}) v.box(x,1,0,x,10,6,MetalDark);
      for (int z : {0,6}) v.box(0,5,z,10,5,z,Steel);
      return v;
    }
    case PropType::Generator: {
      Volume v(15,12,10);
      v.box(0,0,0,14,1,9,Tire);
      v.box(0,2,0,14,9,9,Yellow);
      for (int z : {0,9}) {
        for (int x=2;x<=8;x+=2) v.box(x,3,z,x,8,z,MetalDark);
        v.box(10,4,z,13,8,z,Black);
        v.set(11,7,z,RedGlow);
        v.set(12,7,z,LampGlow);
      }
      v.box(1,10,2,2,11,3,MetalDark);
      v.box(6,10,4,9,10,5,Steel);
      return v;
    }
    case PropType::Barricade: {
      Volume v(14,9,5);
      for (int x : {1,12}) {
        v.box(x,0,0,x,0,4,Tire);
        v.box(x,1,2,x,7,2,MetalDark);
        v.set(x,8,2,RedGlow);
      }
      for (int x=0;x<14;x++) for (int y=3;y<7;y++)
        v.box(x,y,1,x,y,3,(x+y)%6<3?White:Red);
      return v;
    }
    case PropType::LightTower: {
      Volume v(10,28,8);
      v.box(1,0,0,8,1,7,MetalDark);
      v.box(2,2,1,7,3,6,Yellow);
      v.box(4,4,3,5,24,4,Steel);
      v.box(0,23,2,9,27,5,MetalDark);
      for (int x : {1,6}) v.box(x,24,6,x+2,26,6,LampGlow);
      return v;
    }
    case PropType::PowerCell: {
      Volume v(12,18,12);
      v.box(2,0,2,9,17,9,CyanGlow);
      for (int y : {0,15}) v.box(0,y,0,11,y+2,11,MetalDark);
      for (int x : {1,10}) for (int z : {1,10}) v.box(x,3,z,x,14,z,Steel);
      for (int y : {5,11}) v.box(1,y,1,10,y,10,Metal);
      v.box(4,16,11,7,16,11,RedGlow);
      return v;
    }
    case PropType::Terminal: {
      Volume v(13,13,9);
      v.box(1,0,0,11,6,7,MetalDark);
      v.box(0,7,0,12,7,8,Steel);
      v.box(0,8,0,12,12,2,Black);
      for (int x : {1,7}) v.box(x,9,3,x+4,11,3,CyanGlow);
      v.box(1,8,5,7,8,6,Black);
      v.set(10,8,6,RedGlow);
      v.set(11,8,6,LampGlow);
      return v;
    }
    case PropType::Relay: {
      Volume v(12,29,12);
      v.box(0,0,0,11,2,11,Concrete);
      v.box(3,3,3,8,9,8,MetalDark);
      v.box(5,10,5,6,27,6,Steel);
      for (int x : {1,9}) {
        v.box(x,13,4,x+1,23,7,White);
      }
      for (int y : {16,20}) v.box(2,y,5,9,y,6,MetalDark);
      v.box(5,28,5,6,28,6,RedGlow);
      return v;
    }
    case PropType::CallBox: {
      Volume v(10,19,10);
      v.box(0,0,0,9,3,9,Red);
      v.box(0,4,0,9,15,9,Glass);
      for (int x : {0,5,9}) for (int z : {0,9}) v.box(x,4,z,x,15,z,Red);
      for (int y : {7,11,15,17}) v.box(0,y,0,9,y,9,Red);
      v.box(0,16,0,9,16,9,GlassLit);
      v.box(1,18,1,8,18,8,ShingleRed);
      v.box(7,6,9,7,8,9,Gold);
      return v;
    }
    case PropType::LunchCart: {
      Volume v(16,18,10);
      for (int x : {2,12}) for (int z : {1,7}) v.box(x,0,z,x+1,2,z+1,Tire);
      v.box(1,2,1,14,6,8,AwningBlue);
      v.box(0,7,0,15,7,9,Chrome);
      for (int x : {1,14}) v.box(x,8,3,x,15,3,Steel);
      v.box(3,8,2,7,10,6,Glass);
      v.box(3,11,2,7,11,6,White);
      v.box(10,8,6,10,10,6,Red);
      v.box(12,8,6,12,10,6,Yellow);
      for (int x=0;x<16;x++) {
        uint8_t stripe=x%4<2?White:Awning;
        v.box(x,15,0,x,16,9,stripe);
        v.box(x,17,2,x,17,7,stripe);
        v.set(x,14,9,stripe);
      }
      return v;
    }
    case PropType::Planter: {
      Volume v(11,10,11);
      v.box(1,0,1,9,4,9,BrickTan);
      v.box(0,4,0,10,5,10,Trim);
      v.box(1,5,1,9,6,9,LeafDark);
      for (int x : {2,5,8}) for (int z : {2,5,8}) {
        int y=(x+z)%2+7;
        v.box(x-1,6,z-1,x+1,y,z+1,Leaf);
        v.set(x,y+1,z,x==5?White:Yellow);
      }
      return v;
    }
    case PropType::Fountain: {
      Volume v(25,16,25);
      for (int x=0;x<25;x++) for (int z=0;z<25;z++) {
        float r=std::hypot(x-12.f,z-12.f);
        if (r<=12) v.box(x,0,z,x,3,z,r>10?Trim:Glass);
        if (r<=3) v.box(x,4,z,x,9,z,Concrete);
        if (r<=6) v.box(x,9,z,x,10,z,r>5?Trim:Glass);
      }
      for (int i : {-5,5}) {
        v.box(12+i,4,12,12+i,10,12,GlassLit);
        v.box(12,4,12+i,12,10,12+i,GlassLit);
      }
      v.box(11,11,11,13,14,13,Trim);
      v.ellipsoid({12.5f,14,12.5f},{2,2,2},Gold);
      return v;
    }
    case PropType::TrafficLight: {   // TintA is what those going east and west see, TintB the others
      Volume v(7,37,7);
      v.box(2,0,2,4,1,4,MetalDark);
      v.box(3,2,3,3,26,3,Steel);
      v.box(1,27,1,5,36,5,Black);
      for (int y : {28,31,34}) { v.box(0,y+1,2,6,y+1,4,Black); v.box(2,y+1,0,4,y+1,6,Black); }
      v.box(0,28,2,0,35,4,MetalDark); v.box(6,28,2,6,35,4,MetalDark); v.box(2,28,0,4,35,0,MetalDark); v.box(2,28,6,4,35,6,MetalDark);
      v.box(0,30,2,0,33,4,TintA); v.box(6,30,2,6,33,4,TintA);
      v.box(2,30,0,4,33,0,TintB); v.box(2,30,6,4,33,6,TintB);
      return v;
    }
    case PropType::NewsBox: {
      Volume v(7,10,6);
      v.box(0,0,0,6,0,5,MetalDark);
      v.box(2,1,1,4,4,4,Steel);
      v.box(0,4,0,6,9,5,Yellow);
      v.box(1,5,5,5,8,5,White);
      v.box(1,8,5,5,8,5,Red);
      v.box(2,6,5,3,7,5,Black);
      v.set(5,6,5,Steel);
      return v;
    }
    default: return {};
  }
}
}  // namespace neo
