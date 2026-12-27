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
enum Action { Side=-3, Reset=-2, Panel=0, Open, Player, Vehicle, Clock, Weather, Heal, Armor, God, Infinite,
  Wanted, Ammo, Money, Fix, Auto, Hidden, Accel, Speed, Earlier, Later, Hdown, Hup,
  Mdown, Mup, Apply, Morning, Noon, Evening, Night, Lock, Sky };
struct Hit {Rect rect; int action;};
inline std::vector<Hit> hits;
inline std::set<std::pair<uint64_t,uint64_t>> held;
inline bool rightSide=false;
inline int tab=Player,hour=12,minute=0;

inline void activate(int id) {
  auto& o=channel.options;
  auto& q=channel.commands;
  auto set=[&](int h,int m){hour=h;minute=m;q.time=h*60+m;q.shift=0;};
  switch(id) {
    case Side: rightSide=!rightSide; break;
    case Reset: channel.options={}; channel.commands={}; break;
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
  if (!visible || w<1 || h<1) return;
  const float s=std::min(w/530.f,h/720.f);
  const float x=rightSide?w-480*s-std::max(16*s,.04f*w):std::max(16*s,.04f*w);
  const float y=(h-680*s)*.5f;
  constexpr ImU32 bg=IM_COL32(10,15,23,245),row=IM_COL32(30,39,52,252),
    white=IM_COL32(248,251,255,255),dim=IM_COL32(171,186,202,255),
    gold=IM_COL32(255,190,57,255),green=IM_COL32(93,239,180,255);
  auto pt=[&](float a,float b){return ImVec2(x+s*a,y+s*b);};
  auto rect=[&](float a,float b,float l,float t,ImU32 c,int id=-1){
    auto p=pt(a,b),q=pt(a+l,b+t);
    draw.AddRectFilled(p,q,c);
    if(id!=-1) hits.push_back({{p.x/w,p.y/h,q.x/w,q.y/h},id});
  };
  auto text=[&](float a,float b,float width,float height,const char* str,
                float size,ImU32 color,float align=0.f){
    if (!str || !*str) return;
    float px=size*s;
    auto d=font.CalcTextSizeA(px,1e6f,0,str);
    if (d.x>width*s) {px*=width*s/d.x; d=font.CalcTextSizeA(px,1e6f,0,str);}
    draw.AddText(&font,px,pt(a+(width-d.x/s)*align,b+(height-d.y/s)*.5f),color,str);
  };
  const auto& o=channel.options;
  const auto& v=channel.view;
  const int n=int(o.god)+o.armor+o.wanted+o.ammo+o.repair+o.hidden+o.accel+o.speed+o.lock;
  char buf[128];
  if (!channel.open) {
    const float a=rightSide?344.f:0.f;
    rect(a,0,136,66,bg,Open); rect(a,0,6,66,n?green:gold);
    std::snprintf(buf,sizeof buf,"LC  /  %02d",n);
    text(a+9,0,122,66,buf,23,white,.5f);
    return;
  }
  rect(0,0,480,680,bg,Panel);
  rect(0,0,480,5,gold);
  text(16,6,146,62,"LIBERTY",31,white);
  text(170,6,134,62,"STORY MODE",16,gold);
  auto button=[&](float a,float b,float l,float t,const char* title,int id,bool active=false){
    rect(a,b,l,t,active?gold:row,id);
    text(a+6,b,l-12,t,title,21,active?bg:white,.5f);
  };
  button(314,9,85,54,rightSide?"< LEFT":"RIGHT >",Side);
  button(404,9,64,54,"X",Open);
  const char* tabs[]={"Player","Vehicle","Time","Weather"};
  for(int i=0;i<4;i++) button(12+115*i,70,111,59,tabs[i],Player+i,tab==Player+i);
  auto line=[&](int i,const char* name,int action,int enabled=-1){
    float b=175+58*i;
    rect(12,b,456,54,row,action);
    if (enabled==1) rect(12,b,5,54,green);
    text(28,b,313,54,name,22,white);
    text(346,b,103,54,enabled<0?"GO  >":enabled?"ON":"OFF",
         19,enabled<0?gold:enabled?green:dim,1.f);
  };
  if(tab==Player) {
    std::snprintf(buf,sizeof buf,"HP  %u     /     ARMOR  %u",v.hp,v.armor);
    line(0,"Restore health",Heal); line(1,"Armor 100",Armor);
    line(2,"God mode",God,o.god); line(3,"Infinite armor",Infinite,o.armor);
    line(4,"Never wanted",Wanted,o.wanted); line(5,"Infinite ammo",Ammo,o.ammo);
    line(6,"Add $100,000",Money);
  } else if(tab==Vehicle) {
    if(v.car) std::snprintf(buf,sizeof buf,"VEHICLE HP   %u",v.carHP);
    else std::snprintf(buf,sizeof buf,"ENTER A VEHICLE");
    line(0,"Repair now",Fix); line(1,"Auto repair",Auto,o.repair);
    line(2,"Invisible vehicle",Hidden,o.hidden); line(3,"Acceleration",Accel,o.accel);
    line(4,"Speed boost",Speed,o.speed);
  } else if(tab==Clock) {
    if(v.clock>=0) std::snprintf(buf,sizeof buf,"CURRENT TIME   %02d:%02d",v.clock/60,v.clock%60);
    else std::snprintf(buf,sizeof buf,"SET TIME");
    std::snprintf(buf+64,64,"%02d:%02d",hour,minute);
    text(12,175,456,72,buf+64,46,white,.5f);
    const char* labels[]={"Hour -","Hour +","Minute -","Minute +","-1 h now","+1 h now",
                          "Morning","Noon","Evening","Night"};
    const int ids[]={Hdown,Hup,Mdown,Mup,Earlier,Later,Morning,Noon,Evening,Night};
    for(int i=0;i<10;i++) button(12+230*(i%2),250+54*(i/2),226,50,labels[i],ids[i]);
    button(12,520,456,56,"Apply time",Apply,true);
  } else {
    std::snprintf(buf,sizeof buf,"WEATHER PRESETS");
    const char* names[]={"Clear","Sunny","Windy","Cloudy","Rain","Drizzle","Fog","Storm"};
    for(int i=0;i<8;i++) button(12+230*(i%2),175+83*(i/2),226,78,names[i],Sky+i,v.weather==i);
    line(6,"Lock weather",Lock,o.lock);
  }
  text(16,129,448,46,buf,18,dim);
  text(16,579,448,36,v.status.c_str(),17,dim);
  std::snprintf(buf,sizeof buf,"%02d   ACTIVE",n);
  text(16,616,204,54,buf,19,n?green:dim);
  button(229,616,239,54,"Turn all off",Reset);
}
} // namespace gta4::story
