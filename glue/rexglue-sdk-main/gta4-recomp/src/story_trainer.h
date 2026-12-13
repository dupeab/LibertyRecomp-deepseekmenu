#pragma once
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <initializer_list>

namespace gta4::story {
using U = uint32_t;
using Result = std::optional<U>;
using Args = std::initializer_list<U>;
struct Options {
  bool god{}, armor{}, wanted{}, ammo{}, repair{}, hidden{}, accel{}, speed{}, lock{};
};
struct Commands {
  bool heal{}, armor{}, fix{}, cash{};
  int time=-1, shift=0, weather=-1;
};
struct View {
  U hp{}, armor{}, car{}, carHP{};
  int clock=-1, weather=-1;
  std::string status="Waiting for story mode";
};
struct Channel {
  std::mutex mutex;
  Options options;
  Commands commands;
  View view;
  bool open=false;
};
inline Channel channel;

struct Engine {
  uint64_t epoch=0, last=0, repairAt=0;
  U hidden=0, model=0, priorCar=0;
  int locked=-1;
  bool protectedPlayer=false;
  U owner=0;
  std::string message="Ready";
  template<class Native>
  View tick(Native call, uint64_t now, uint64_t world, U player, Options opt, Commands cmd) {
    if (epoch!=world) { *this=Engine{}; epoch=world; }
    View v;
    auto stop=[&](const char* reason){ v.status=reason; last=0; return v; };
    std::string missing;
    auto run=[&](std::string_view name, Args args=Args{}, int out=-1, U* second=nullptr) -> Result {
      auto r=call(name,args,out,second);
      if (!r && missing.empty()) missing=std::string(name);
      return r;
    };
    if (player>=4 || run("IS_NETWORK_GAME_RUNNING").value_or(1) ||
        run("NETWORK_IS_SESSION_STARTED").value_or(1))
      return stop(missing.empty()?"Story mode only":"Waiting for network state");
    if (!run("IS_PLAYER_PLAYING",{player}).value_or(0)) return stop("Waiting for player");
    U ped=run("GET_PLAYER_CHAR",{player,0},1).value_or(0);
    if (!ped || run("IS_CHAR_DEAD",{ped}).value_or(1)) return stop("Waiting for live player");
    float dt=last && now>last ? std::min(0.1f,float(now-last)/1000.f) : 0.f;
    last=now;
    if (owner!=player) { owner=player; protectedPlayer=false; }
    if (opt.god || protectedPlayer)
      if (run("SET_PLAYER_INVINCIBLE",{player,U(opt.god)})) protectedPlayer=opt.god;
    if (cmd.heal) { run("SET_CHAR_HEALTH",{ped,200}); message="Heal requested"; }
    auto ar=run("GET_CHAR_ARMOUR",{ped,0},1);
    if ((cmd.armor || opt.armor) && ar && *ar<100) {
      run("ADD_ARMOUR_TO_CHAR",{ped,100-*ar});
      ar=run("GET_CHAR_ARMOUR",{ped,0},1);
    }
    v.armor=ar.value_or(0);
    v.hp=run("GET_CHAR_HEALTH",{ped,0},1).value_or(0);
    if (cmd.cash) { run("ADD_SCORE",{player,100000}); message="Cash requested"; }
    if (opt.wanted && run("IS_WANTED_LEVEL_GREATER",{player,0}).value_or(0))
      run("CLEAR_WANTED_LEVEL",{player});
    if (opt.ammo) {
      U w=run("GET_CURRENT_CHAR_WEAPON",{ped,0},1).value_or(0);
      if (w && run("GET_AMMO_IN_CHAR_WEAPON",{ped,w,0},2).value_or(999)<999)
        run("SET_CHAR_AMMO",{ped,w,999});
    }
    auto clock=[&](){
      U minute=60;
      auto h=run("GET_TIME_OF_DAY",{0,0},0,&minute);
      return h && *h<24 && minute<60 ? int(*h*60+minute) : -1;
    };
    v.clock=clock();
    if (cmd.time>=0 || cmd.shift) {
      int t=cmd.time>=0 ? cmd.time : v.clock;
      if (t>=0 && t<1440) {
        t=(t+1440+(cmd.shift%24)*60)%1440;
        run("SET_TIME_OF_DAY",{U(t/60),U(t%60)});
        v.clock=clock();
        message=v.clock==t ? "Time confirmed" : "Time change not confirmed";
      } else message="Clock unavailable";
    }
    auto weather=[&](){auto w=run("GET_CURRENT_WEATHER",{0},0);return w && *w<8 ? int(*w) : -1;};
    v.weather=weather();
    if (cmd.weather>=0 && cmd.weather<8) {
      if (run("FORCE_WEATHER_NOW",{U(cmd.weather)})) {
        locked=cmd.weather;
        message="Weather requested";
      }
    }
    if (opt.lock && locked<0 && v.weather>=0) {
      if (run("FORCE_WEATHER_NOW",{U(v.weather)})) locked=v.weather;
    }
    if (!opt.lock && locked>=0 && run("RELEASE_WEATHER")) locked=-1;
    if (opt.lock && locked>=0 && v.weather!=locked && cmd.weather<0)
      run("FORCE_WEATHER_NOW",{U(locked)});
    if (cmd.weather>=0) v.weather=weather();
    U car=0;
    if (run("IS_CHAR_IN_ANY_CAR",{ped}).value_or(0))
      car=run("GET_CAR_CHAR_IS_USING",{ped,0},1).value_or(0);
    auto exists=[&](U id){return id && run("DOES_VEHICLE_EXIST",{id}).value_or(0);};
    auto modelOf=[&](U id){return run("GET_CAR_MODEL",{id,0},1).value_or(0);};
    if (!exists(car) || run("IS_CAR_DEAD",{car}).value_or(1)) car=0;
    if (hidden && (!opt.hidden || car!=hidden)) {
      if (exists(hidden) && modelOf(hidden)==model) run("SET_CAR_VISIBLE",{hidden,1});
      hidden=0;
    }
    if (car!=priorCar) { priorCar=car; repairAt=0; dt=0; }
    v.car=car;
    if (!car && cmd.fix) message="Enter a live vehicle first";
    if (car) {
      if (opt.hidden && hidden!=car) {
        model=modelOf(car);
        if (model && run("SET_CAR_VISIBLE",{car,0})) hidden=car;
      }
      auto health=[&](){return run("GET_CAR_HEALTH",{car,0},1);};
      auto hp=health();
      bool fix=cmd.fix;
      if (opt.repair && now>=repairAt) {
        repairAt=now+350;
        auto raw=run("GET_ENGINE_HEALTH",{car});
        fix |= (hp && *hp<1000) || (raw && std::bit_cast<float>(*raw)<999.9f);
      }
      if (fix && run("FIX_CAR",{car})) {
        hp=health();
        message=hp && *hp>=1000 ? "Vehicle HP restored" : "Repair requested, check HP";
      }
      v.carHP=hp.value_or(0);
      if ((opt.accel || opt.speed) && dt>0 &&
          run("GET_DRIVER_OF_CAR",{car,0},1).value_or(0)==ped &&
          !run("IS_CAR_IN_AIR_PROPER",{car}).value_or(1)) {
        auto raw=run("GET_CAR_SPEED",{car,0},1);
        float speed=raw ? std::bit_cast<float>(*raw) : 0;
        float cap=opt.speed ? 110.f : 70.f;
        if (speed>0.5f && speed<cap) {
          float next=std::min(cap,speed*std::exp(dt*((opt.accel?1.188f:0)+(opt.speed?.359f:0))));
          run("SET_CAR_FORWARD_SPEED",{car,std::bit_cast<U>(next)});
        }
      }
    }
    v.status=missing.empty()?message:"Unavailable: "+missing;
    return v;
  }
};
} // namespace gta4::story
