#include "story_menu.h"
#include <imgui_internal.h>
#include <cassert>
#include <iostream>
using namespace gta4::story;
int main() {
  ImGui::CreateContext();
  auto* atlas=ImGui::GetIO().Fonts;
  auto* font=atlas->AddFontDefault();
  atlas->Build();
  {
    ImGui::GetDrawListSharedData()->SetCircleTessellationMaxError(0.30f);
    ImDrawList d(ImGui::GetDrawListSharedData());
    auto frame=[&](float w=1280,float h=720){
      d._ResetForNewFrame();d.PushClipRect({0,0},{w,h});d.PushTextureID(atlas->TexID);
      DrawMenu(d,*font,w,h,true);d.PopTextureID();d.PopClipRect();
      assert(d.VtxBuffer.Size>0);
      for(auto hit:hits) assert(hit.rect.left>=0 && hit.rect.right<=1 && hit.rect.top>=0 && hit.rect.bottom<=1);
    };
    auto tap=[&](int action){
      for(auto hit:hits) if(hit.action==action){
        auto r=hit.rect;
        assert(Touch(1,2,(r.left+r.right)/2,(r.top+r.bottom)/2,true,false));
        assert(Touch(1,2,0,0,false,true));return;
      }
      assert(false);
    };
    frame();tap(Open);frame(720,1280);tap(Vehicle);frame(854,480);tap(Fix);tap(Auto);
    assert(channel.commands.fix && channel.options.repair);
    tap(Clock);frame();tap(Mup);tap(Apply);assert(channel.commands.time==721);
    tap(Weather);frame();tap(Sky+7);assert(channel.commands.weather==7);
    tap(Open);frame();assert(!Touch(4,5,0,0,true,false));
  }
  ImGui::DestroyContext();
  U hp=600,car=5,minutes=1427,armor=25,weather=0,fixes=0,shown=0,cash=0,ammo=0,health=90;
  bool network=false,invincible=false,fail=false,exists=true,release=false;
  float speed=4,engineHP=1000;
  auto api=[&](std::string_view n,Args a,int out,U* second)->Result{
    auto p=a.begin();
    if(n=="IS_NETWORK_GAME_RUNNING") return network;
    if(n=="IS_PLAYER_PLAYING")return 1;
    if(n=="GET_PLAYER_CHAR")return 10;
    if(n=="SET_PLAYER_INVINCIBLE")invincible=p[1];
    if(n=="GET_CHAR_ARMOUR")return armor;
    if(n=="ADD_ARMOUR_TO_CHAR")armor+=p[1];
    if(n=="GET_CHAR_HEALTH")return health;
    if(n=="SET_CHAR_HEALTH")health=p[1];
    if(n=="GET_CURRENT_CHAR_WEAPON")return 7;
    if(n=="SET_CHAR_AMMO")ammo=p[2];
    if(n=="ADD_SCORE")cash+=p[1];
    if(n=="GET_TIME_OF_DAY"){assert(out==0 && second);*second=minutes%60;return minutes/60;}
    if(n=="SET_TIME_OF_DAY")minutes=p[0]*60+p[1];
    if(n=="GET_CURRENT_WEATHER")return weather;
    if(n=="FORCE_WEATHER_NOW")weather=p[0];
    if(n=="RELEASE_WEATHER")release=true;
    if(n=="IS_CHAR_IN_ANY_CAR")return car!=0;
    if(n=="GET_CAR_CHAR_IS_USING")return car;
    if(n=="GET_CAR_MODEL")return 1;
    if(n=="DOES_VEHICLE_EXIST")return exists;
    if(n=="GET_ENGINE_HEALTH")return std::bit_cast<U>(engineHP);
    if(n=="GET_CAR_HEALTH")return hp;
    if(n=="GET_DRIVER_OF_CAR")return 10;
    if(n=="GET_CAR_SPEED")return std::bit_cast<U>(speed);
    if(n=="SET_CAR_FORWARD_SPEED")speed=std::bit_cast<float>(p[1]);
    if(n=="SET_CAR_VISIBLE" && p[1])++shown;
    if(n=="FIX_CAR"){
      assert(*p==car && car);
      if(fail)return {};
      ++fixes;hp=1000;engineHP=1000;
    }
    return 0;
  };
  Engine e;
  Options o{.god=true,.armor=true,.ammo=true,.hidden=true,.lock=true};
  auto v=e.tick(api,100,1,0,o,{.heal=true,.fix=true,.cash=true,.shift=1,.weather=4});
  assert(v.clock==47 && v.carHP==1000 && invincible && health==200 && armor==100 && cash==100000 && ammo==999 && weather==4);
  engineHP=400;
  o={.repair=true};
  v=e.tick(api,150,1,0,o,{.shift=-1});assert(v.clock==1427 && fixes==2 && !invincible && shown==1 && release);
  hp=200;e.tick(api,200,1,0,o,{});assert(fixes==2);
  e.tick(api,510,1,0,o,{});assert(fixes==3);
  car=0;e.tick(api,550,1,0,o,{.fix=true});assert(fixes==3);
  car=7;network=true;e.tick(api,600,1,0,o,{.fix=true,.time=0});assert(fixes==3 && minutes==1427);
  network=false;fail=true;v=e.tick(api,610,1,0,o,{.fix=true});assert(v.status=="Unavailable: FIX_CAR");
  fail=false;o={.hidden=true};e.tick(api,650,1,0,o,{});exists=false;
  e.tick(api,700,1,0,{},{});assert(shown==1);
  exists=true;
  auto accelerate=[&](int frames){
    Engine test;speed=4;
    for(int i=0;i<=frames;i++)test.tick(api,1000+i*1000/frames,2,0,{.accel=true},{});
    return speed;
  };
  float a=accelerate(30),b=accelerate(60);
  assert(std::abs(a-b)<0.001f && a>4);
  std::cout<<"PASS: touch, layout, vehicle, clock, weather, player, offline gate, FPS\n";
}
