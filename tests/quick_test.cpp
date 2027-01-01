#include "check.h"
#include "client/quick_menu.h"
using namespace neo;

namespace {
const std::string data=std::string(NEO_SOURCE_DIR)+"/assets/data/";

struct TestRoster {
  Defs defs;
  Bestiary book;
  TestRoster() {
    std::vector<std::string> errors;
    defs=loadDefs(loadData(data+"units.txt",errors),errors);
    CHECK(errors.empty());
    std::string error;
    CHECK(book.load(data+"creatures.txt",error));
  }
  std::unique_ptr<Game> game() {
    std::vector<std::string> errors;
    auto rules=makePlaceholderRules(loadData(data+"powers.txt",errors),7,errors);
    CHECK(errors.empty());
    return std::make_unique<Game>(defs,std::move(rules),7);
  }
};
}

TEST(quick_menu_draft_and_limits) {
  TestRoster r;
  QuickMenu menu(r.defs,r.book,9);
  menu.key(Key::C);
  CHECK(menu.key(Key::Enter)==QuickMenu::Editing);
  menu.key(Key::Tab);
  menu.key(Key::Tab);
  menu.key(Key::A);
  menu.key(Key::K);
  menu.key(Key::E);
  CHECK(menu.squad().size()==1);
  CHECK(menu.squad().front().look.str("creature")=="Frostfang");
  CHECK(menu.foes().back().look.values==menu.squad().front().look.values);
  CHECK(menu.foes().back().powers!=menu.squad().front().powers);
  CHECK(menu.key(Key::Enter)==QuickMenu::Start);
  menu.key(Key::S);
  menu.key(Key::F);
  auto g=r.game();
  for (auto& hero : menu.squad()) {
    CHECK(hero.hero && !hero.powers.empty());
    for(auto& id : hero.powers) CHECK(g->rules->power(id));
  }
  for(int i=0;i<10;i++) { menu.key(Key::A); menu.key(Key::E); }
  CHECK(menu.squad().size()==4 && menu.foes().size()==8);
  CHECK(menu.key(Key::Escape)==QuickMenu::Back);
}

TEST(quick_practice_creature_takes_player_orders) {
  TestRoster r;
  auto beast=r.defs.units.at("big_monday");
  beast.id="test_beast";
  setValue(beast.look,"creature","Glass mantis");
  r.defs.units[beast.id]=beast;
  auto g=r.game();
  g->startSkirmish({beast.id},{});
  CHECK(g->practice && g->units.size()==1);
  auto& player=g->units.front();
  CHECK(player.team==Team::Heroes && g->slotPower(player,0));
  Vec3 start=player.pos;
  Command cmd;
  cmd.units={player.id};
  cmd.order.pos=start+Vec3{0,0,-8};
  g->command(cmd);
  for(int i=0;i<90;i++) g->tick();
  CHECK(distXZ(start,player.pos)>2);
  CHECK(g->units.size()==1 && g->outcome==Outcome::Playing);
}

TEST(quick_skirmish_only_selected_enemies) {
  TestRoster r;
  auto g=r.game();
  g->startSkirmish({"skylance","quickstep"},{"thug","old_brine"});
  g->tick();
  CHECK(g->units.size()==4 && g->units[3].team==Team::Villains);
  CHECK(g->units[2].alert==Alert::Fighting && g->units[3].target>=0);
  g->units[2].down=g->units[3].down=true;
  g->tick();
  CHECK(g->outcome==Outcome::Won && g->units.size()==4);
}

TEST(quick_heights_are_per_slot_and_drive_simulation) {
  TestRoster r;
  QuickMenu menu(r.defs,r.book,7);
  for (Key k : {Key::C,Key::X,Key::Tab,Key::Tab}) menu.key(k);
  for(int i=0;i<30;i++) menu.key(Key::Minus,true);
  menu.key(Key::A);
  for(int i=0;i<30;i++) menu.key(Key::Equals,true);
  menu.key(Key::K);
  menu.key(Key::E);
  menu.key(Key::Num0);
  menu.key(Key::A);
  auto small=menu.squad().front(), large=menu.foes().front();
  CHECK(small.height==.5f && large.height==24.f);
  CHECK(small.look.values==large.look.values);
  CHECK(menu.squad().back().height==r.defs.units.at(large.id).height);
  menu.key(Key::Minus);
  menu.key(Key::Equals);
  menu.key(Key::E);
  CHECK(menu.foes().back().height==menu.squad().back().height);
  r.defs.units["small"]=small;
  r.defs.units["large"]=large;
  auto g=r.game();
  g->startSkirmish({"small"},{"large"});
  auto& a=g->units[0];
  auto& b=g->units[1];
  CHECK(a.height==.5f && b.height==24.f);
  CHECK(b.scale.mass>a.scale.mass && b.radius()>a.radius());
  CHECK(b.scale.stride>a.scale.stride && b.scale.trample>a.height);
  CHECK(a.scale.usesPaths && !b.scale.usesPaths);
  g->tick();
  CHECK(std::isfinite(length(a.pos)) && std::isfinite(length(b.pos)));
}

TEST(quick_costume_parts_are_independent_and_cosmetic) {
  TestRoster r;
  QuickMenu menu(r.defs,r.book,5);
  for (Key k : {Key::Num1,Key::Num2,Key::Num3,Key::Num4,Key::Num5,Key::A}) menu.key(k);
  const auto& first=menu.squad().at(1);
  CHECK(first.look.str("headgear")=="sport goggles");
  CHECK(first.look.str("shoulders_part")=="sport caps");
  CHECK(first.look.str("wrist_part")=="cuffs");
  CHECK(first.look.str("waist_part")=="clasp belt");
  CHECK(first.look.str("shin_part")=="knee pads");
  CHECK(first.powers==menu.squad().front().powers);
  CHECK(!menu.squad().front().look.find("wrist_part"));
  for (Key k : {Key::Num1,Key::Num3,Key::Num4,Key::Num5,Key::E}) menu.key(k);
  const auto& second=menu.foes().back();
  CHECK(second.look.str("headgear")=="half helm");
  CHECK(second.look.str("wrist_part")=="bracers");
  CHECK(second.look.str("waist_part")=="utility belt");
  CHECK(second.look.str("shin_part")=="greaves");
  for(size_t i=2;i<Parts::names("waist_part").size();i++) menu.key(Key::Num4);
  menu.key(Key::A);
  CHECK(menu.squad().back().look.str("waist_part")=="none");
}

TEST(quick_skyline_outfits) {
  TestRoster r;
  Catalog catalog;
  std::string error;
  CHECK(catalog.load(data+"creator.txt",error));
  QuickMenu menu(r.defs,r.book,7,catalog);
  menu.key(Key::X);
  for (auto name : {"sun diadem","bubble helm","comms mask","petal mask"}) {
    menu.key(Key::O);
    menu.key(Key::E);
    auto& hero=menu.foes().back();
    CHECK(hero.look.str("headgear")==name);
    CHECK(hero.powers==menu.squad().front().powers);
    for(auto key : {"headgear","shoulders_part","wrist_part","waist_part","shin_part","back_part"}) {
      auto& names=Parts::names(key);
      CHECK(std::find(names.begin(),names.end(),hero.look.str(key))!=names.end());
    }
  }
  menu.key(Key::O);
  menu.key(Key::A);
  CHECK(menu.squad().back().look.values==menu.squad().front().look.values);
}

TEST(crossroads_complete_sets_and_mix) {
  TestRoster r;
  Catalog catalog;
  std::string error;
  CHECK(catalog.load(data+"creator.txt",error));
  QuickMenu menu(r.defs,r.book,12,catalog);
  int n=0;
  for(auto& d : catalog.outfits) if (d.str("collection")=="crossroads") {
    menu.key(Key::J);
    menu.key(Key::X);
    menu.key(Key::E);
    auto& hero=menu.foes().front();
    CHECK(hero.look.str("pattern")==d.str("pattern"));
    CHECK(std::count_if(catalog.emblems.begin(),catalog.emblems.end(),
      [&](auto& emblem){return emblem.name==d.str("emblem");})==1);
    CHECK(catalog.style("pattern",hero.look,"pattern")==22+n++);
    for(auto slot : {"headgear","shoulders_part","back_part","weapon","offhand"}) {
      const auto& names=Parts::names(slot);
      CHECK(hero.look.str(slot)==d.str(slot));
      CHECK(std::count(names.begin(),names.end(),d.str(slot))==1);
    }
  }
  CHECK(n==10);
  for(auto key : {Key::Num7,Key::Num8,Key::Num9,Key::A}) menu.key(key);
  CHECK(menu.squad().back().look.str("pattern")=="tide lines");
  CHECK(menu.squad().back().look.str("offhand")!=menu.foes().front().look.str("offhand"));
}

TEST(mantle_mix_and_reverse) {
  TestRoster r;
  Catalog catalog;
  std::string error;
  CHECK(catalog.load(data+"creator.txt",error));
  QuickMenu menu(r.defs,r.book,12,catalog);
  menu.key(Key::J);
  menu.key(Key::A);
  auto original=menu.squad().back().look.values;
  for (int i=1;i<=16;i++) {
    menu.key(Key::L);
    menu.key(Key::P);
    menu.key(Key::X);
    menu.key(Key::E);
    auto& look=menu.foes().front().look;
    CHECK(catalog.style("cape_style",look,"cape_style")==i%16);
    CHECK(catalog.style("cape_weave",look,"cape_weave")==i%11);
    CHECK(look.str("back_part")=="sonar mast");
  }
  menu.key(Key::L,true);
  menu.key(Key::P,true);
  menu.key(Key::A);
  CHECK(menu.squad().back().look.str("cape_style")=="comet");
  CHECK(menu.squad().back().look.str("cape_weave")=="sunrise");
  CHECK(menu.squad()[1].look.values==original);
}

TEST(mantle_sets) {
  TestRoster r;
  Catalog catalog;
  std::string error;
  CHECK(catalog.load(data+"creator.txt",error));
  QuickMenu menu(r.defs,r.book,12,catalog);
  for(int i=0;i<10;i++) {
    menu.key(Key::M);
    menu.key(Key::X);
    menu.key(Key::E);
    auto& look=menu.foes().front().look;
    CHECK(catalog.style("cape_style",look,"cape_style")==Pennant+i);
    CHECK(catalog.style("cape_weave",look,"cape_weave")==1+i);
    for(auto slot : {"weapon","offhand"})
      CHECK(Parts::names(slot).at(11+i)==look.str(slot));
    for(auto slot : {"headgear","shoulders_part","wrist_part","waist_part","shin_part"}) {
      if (i<8 && !look.find(slot)) continue;
      const auto& names=Parts::names(slot);
      CHECK(std::count(names.begin(),names.end(),look.str(slot))==1);
    }
  }
  menu.key(Key::J);
  menu.key(Key::A);
  CHECK(menu.squad().back().look.str("cape_style")=="none");
}
