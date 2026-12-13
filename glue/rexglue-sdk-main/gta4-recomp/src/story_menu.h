#pragma once
#include "story_trainer.h"
#include <imgui.h>
#include <cstdio>
#include <vector>
#include <set>

namespace gta4::story {
struct Rect {
  float left,top,right,bottom;
  bool contains(float x,float y) const {return x>=left && x<right && y>=top && y<bottom;}
};
enum Action { Panel, Open, Player, Vehicle, Clock, Weather, Heal, Armor, God, Infinite,
  Wanted, Ammo, Money, Fix, Auto, Hidden, Accel, Speed, Earlier, Later, Hdown, Hup,
  Mdown, Mup, Apply, Morning, Noon, Evening, Night, Lock, Sky };
struct Hit {Rect rect; int action;};
inline std::vector<Hit> hits;
inline std::set<std::pair<uint64_t,uint64_t>> held;
inline int tab=Player,hour=12,minute=0;

inline void activate(int id) {
  auto& o=channel.options;
  auto& q=channel.commands;
  auto set=[&](int h,int m){hour=h;minute=m;q.time=h*60+m;q.shift=0;};
  switch(id) {
    case Open: channel.open=!channel.open; break;
    case Player: case Vehicle: case Clock: case Weather: tab=id; break;
    case Heal: q.heal=true; break;
    case Armor: q.armor=true; break;
    case Money: q.cash=true; break;
    case God: o.god=!o.god; break;
    case Infinite: o.armor=!o.armor; break;
    case Wanted: o.wanted=!o.wanted; break;
    case Ammo: o.ammo=!o.ammo; break;
    case Fix: q.fix=true; break;
    case Auto: o.repair=!o.repair; break;
    case Hidden: o.hidden=!o.hidden; break;
    case Accel: o.accel=!o.accel; break;
    case Speed: o.speed=!o.speed; break;
    case Earlier: --q.shift; break;
    case Later: ++q.shift; break;
    case Hdown: hour=(hour+23)%24; break;
    case Hup: hour=(hour+1)%24; break;
    case Mdown: minute=(minute+59)%60; break;
    case Mup: minute=(minute+1)%60; break;
    case Apply: set(hour,minute); break;
    case Morning: set(6,0); break;
    case Noon: set(12,0); break;
    case Evening: set(19,0); break;
    case Night: set(0,0); break;
    case Lock: o.lock=!o.lock; break;
    default: if(id>=Sky && id<Sky+8) q.weather=id-Sky;
  }
}
inline void CancelTouches() {
  std::lock_guard lock(channel.mutex);
  held.clear();
}
inline bool Touch(uint64_t device,uint64_t finger,float x,float y,bool down,bool end) {
  std::lock_guard lock(channel.mutex);
  auto key=std::pair{device,finger};
  if (!down) return end ? held.erase(key)!=0 : held.contains(key);
  held.erase(key);
  for(auto it=hits.rbegin();it!=hits.rend();++it) {
    if(!it->rect.contains(x,y)) continue;
    held.insert(key);
    activate(it->action);
    return true;
  }
  return false;
}
inline void DrawMenu(ImDrawList& draw, ImFont& font, float w,float h,bool visible) {
  std::lock_guard lock(channel.mutex);
  hits.clear();
  if(!visible || w<1 || h<1) return;
  const float u=std::min(w/15.f,h/10.f), x=w*.5f-7*u,y=h*.5f-4.8f*u;
  auto box=[&](float a,float b,float width,float height,const char* text,int id,bool active=false){
    ImVec2 p{x+a*u,y+b*u},q{p.x+width*u,p.y+height*u};
    if(id>=0) {
      hits.push_back({{p.x/w,p.y/h,q.x/w,q.y/h},id});
      draw.AddRectFilled(p,q,id==Panel ? IM_COL32(13,20,30,244) :
        active ? IM_COL32(79,222,184,255) : IM_COL32(42,59,80,252),.14f*u);
    }
    if(!*text) return;
    float size=.39f*u;
    auto d=font.CalcTextSizeA(size,1e6f,0,text);
    if(d.x>(width-.22f)*u) size*=(width-.22f)*u/d.x;
    d=font.CalcTextSizeA(size,1e6f,0,text);
    draw.AddText(&font,size,{(p.x+q.x-d.x)/2,(p.y+q.y-d.y)/2},
      active ? IM_COL32(9,34,32,255) : IM_COL32(239,246,255,255),text);
  };
  if(!channel.open) {box(5.5f,.14f,3,.91f,"TRAINER",Open);return;}
  box(0,0,14,9.6f,"",Panel);
  box(.25f,.18f,9.8f,.9f,"LIBERTY    /    STORY MODE",-1);
  box(10.3f,.18f,3.4f,.9f,"Close",Open);
  const char* tabs[]={"Player","Vehicle","Time","Weather"};
  for(int i=0;i<4;i++) box(.28f+3.4f*i,1.3f,3.22f,1,tabs[i],Player+i,tab==Player+i);
  auto cell=[&](int row,int col,const char* title,int action,bool on=false){
    box(.3f+6.78f*col,3.34f+1.12f*row,6.6f,1,title,action,on);
  };
  const auto& o=channel.options;
  const auto& v=channel.view;
  char info[96]={};
  if(tab==Player) {
    std::snprintf(info,sizeof info,"Health %u     /     Armor %u",v.hp,v.armor);
    cell(0,0,"Heal",Heal);cell(0,1,"Armor 100",Armor);
    cell(1,0,"God mode",God,o.god);cell(1,1,"Infinite armor",Infinite,o.armor);
    cell(2,0,"Never wanted",Wanted,o.wanted);cell(2,1,"Infinite ammo",Ammo,o.ammo);
    cell(3,0,"Add $100,000",Money);
  } else if(tab==Vehicle) {
    if(v.car) std::snprintf(info,sizeof info,"Vehicle HP %u",v.carHP);
    else std::snprintf(info,sizeof info,"Enter a live vehicle");
    cell(0,0,"Fix Vehicle",Fix);cell(0,1,"Auto Repair",Auto,o.repair);
    cell(1,0,"Invisibility",Hidden,o.hidden);cell(1,1,"Acceleration",Accel,o.accel);
    cell(2,0,"Speed",Speed,o.speed);
  } else if(tab==Clock) {
    if(v.clock>=0) std::snprintf(info,sizeof info,"Now %02d:%02d    /    Set %02d:%02d",v.clock/60,v.clock%60,hour,minute);
    else std::snprintf(info,sizeof info,"Set %02d:%02d",hour,minute);
    cell(0,0,"Hour -",Hdown);cell(0,1,"Hour +",Hup);
    cell(1,0,"Minute -",Mdown);cell(1,1,"Minute +",Mup);
    cell(2,0,"-1 h now",Earlier);cell(2,1,"+1 h now",Later);
    const char* presets[]={"Morning","Noon","Evening","Night"};
    for(int i=0;i<4;i++) box(.28f+3.4f*i,6.7f,3.22f,1,presets[i],Morning+i);
    box(.3f,7.82f,13.38f,.9f,"Set Time",Apply,true);
  } else {
    const char* names[]={"Clear","Sunny","Windy","Cloudy","Rain","Drizzle","Fog","Storm"};
    for(int i=0;i<8;i++) cell(i/2,i%2,names[i],Sky+i,v.weather==i);
    box(.3f,7.82f,13.38f,.9f,"Lock weather",Lock,o.lock);
  }
  box(.3f,2.38f,13.38f,.88f,info,-1);
  box(.3f,8.78f,13.38f,.74f,v.status.c_str(),-1);
}
} // namespace gta4::story
