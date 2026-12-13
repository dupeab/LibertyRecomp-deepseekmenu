// Story mode for the Android SDL host. Native dispatch and argument layout
// adapted from this tree's gta4_quicksave_hooks.cpp. See repo COPYING.
#include "story_trainer.h"
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <rex/runtime.h>
#include <rex/system/function_dispatcher.h>
#include <rex/system/kernel_state.h>
#include "gta4_init.h"

namespace gta4::story {
namespace {
std::mutex native_mutex;
std::atomic<uint64_t> world_epoch{1};
thread_local bool inside_poll=false;
bool Span(uint8_t* base, uint32_t address, size_t size, bool write = false) {
  if (!base || !address || !size || uint64_t(address) + size > uint64_t(UINT32_MAX) + 1)
    return false;
  auto* kernel = REX_KERNEL_STATE();
  auto* memory = kernel ? kernel->memory() : nullptr;
  auto* heap = memory ? memory->LookupHeap(address) : nullptr;
  const uint32_t last = uint32_t(uint64_t(address) + size - 1);
  if (!heap || heap != memory->LookupHeap(last))
    return false;
  const auto access = heap->QueryRangeAccess(address, last);
  using rex::memory::PageAccess;
  return access == PageAccess::kReadWrite || access == PageAccess::kExecuteReadWrite ||
         (!write && (access == PageAccess::kReadOnly || access == PageAccess::kExecuteReadOnly));
}
uint32_t Read(uint8_t* base, uint32_t address) {
  uint32_t v;
  std::memcpy(&v, rex::memory::GuestPtr(base, address), sizeof(v));
  return __builtin_bswap32(v);
}
void Write(uint8_t* base, uint32_t address, uint32_t v) {
  v = __builtin_bswap32(v);
  std::memcpy(rex::memory::GuestPtr(base, address), &v, sizeof(v));
}
std::string String(uint8_t* base, uint32_t address, size_t cap = 96) {
  std::string out;
  for (size_t i = 0; i < cap; ++i) {
    if (uint64_t(address) + i > UINT32_MAX || !Span(base, address + uint32_t(i), 1))
      return {};
    const char c = char(*rex::memory::GuestPtr(base, address + uint32_t(i)));
    if (!c)
      return out;
    out.push_back(c);
  }
  return {};
}
std::string ProgramName(uint8_t* base, uint32_t address) {
  auto name = String(base, address, 256);
  const auto slash = name.find_last_of("/\\");
  if (slash != std::string::npos)
    name.erase(0, slash + 1);
  for (char& c : name)
    if (c >= 'A' && c <= 'Z')
      c = char(c - 'A' + 'a');
  if (name.ends_with(".sco"))
    name.resize(name.size() - 4);
  return name;
}
uint64_t Now() {
  return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count());
}
struct NativeEntry {
  std::string_view name;
  uint32_t handler = 0;
};
std::array natives = {NativeEntry{"GET_PLAYER_ID"},
                      NativeEntry{"IS_PLAYER_PLAYING"},
                      NativeEntry{"GET_PLAYER_CHAR"},
                      NativeEntry{"IS_CHAR_DEAD"},
                      NativeEntry{"IS_NETWORK_GAME_RUNNING"},
                      NativeEntry{"NETWORK_IS_SESSION_STARTED"},
                      NativeEntry{"IS_WANTED_LEVEL_GREATER"},
                      NativeEntry{"ADD_ARMOUR_TO_CHAR"},
                      NativeEntry{"ADD_SCORE"},
                      NativeEntry{"CLEAR_WANTED_LEVEL"},
                      NativeEntry{"DOES_VEHICLE_EXIST"},
                      NativeEntry{"FIX_CAR"},
                      NativeEntry{"FORCE_WEATHER_NOW"},
                      NativeEntry{"GET_AMMO_IN_CHAR_WEAPON"},
                      NativeEntry{"GET_CAR_CHAR_IS_USING"},
                      NativeEntry{"GET_CAR_HEALTH"},
                      NativeEntry{"GET_CAR_MODEL"},
                      NativeEntry{"GET_CAR_SPEED"},
                      NativeEntry{"GET_CHAR_ARMOUR"},
                      NativeEntry{"GET_CHAR_HEALTH"},
                      NativeEntry{"GET_CURRENT_CHAR_WEAPON"},
                      NativeEntry{"GET_CURRENT_WEATHER"},
                      NativeEntry{"GET_DRIVER_OF_CAR"},
                      NativeEntry{"GET_ENGINE_HEALTH"},
                      NativeEntry{"GET_TIME_OF_DAY"},
                      NativeEntry{"IS_CAR_DEAD"},
                      NativeEntry{"IS_CAR_IN_AIR_PROPER"},
                      NativeEntry{"IS_CHAR_IN_ANY_CAR"},
                      NativeEntry{"RELEASE_WEATHER"},
                      NativeEntry{"SET_CAR_FORWARD_SPEED"},
                      NativeEntry{"SET_CAR_VISIBLE"},
                      NativeEntry{"SET_CHAR_AMMO"},
                      NativeEntry{"SET_CHAR_HEALTH"},
                      NativeEntry{"SET_PLAYER_INVINCIBLE"},
                      NativeEntry{"SET_TIME_OF_DAY"}};
uint32_t NativeAddress(std::string_view name) {
  std::lock_guard lock(native_mutex);
  for (const auto& n : natives)
    if (n.name == name)
      return n.handler;
  return 0;
}
// Use a separate PPC stack frame and the game's real native context layout.
// Existing VM argument arrays and return storage are never reused or overwritten.
std::optional<uint32_t> Invoke(PPCContext& parent, uint8_t* base, std::string_view name,
                               std::initializer_list<uint32_t> values = {},
                               int output_argument = -1, uint32_t* second = nullptr,
                               bool separate = false) {
  const uint32_t address = NativeAddress(name);
  auto* runtime = rex::Runtime::instance();
  auto* dispatcher = runtime ? runtime->function_dispatcher() : nullptr;
  auto* function = dispatcher && address ? dispatcher->GetFunction(address) : nullptr;
  if (!function || values.size() > 8 || parent.r1.u32 < 0x200)
    return std::nullopt;
  const uint32_t frame = (parent.r1.u32 - 0x200u) & ~15u;
  if (!Span(base, frame, 0x200, true))
    return std::nullopt;
  const uint32_t context = frame + 0x80, result = frame + 0xC0, arguments = frame + 0xD0;
  Write(base, frame, parent.r1.u32);
  Write(base, context, result);
  Write(base, context + 4, uint32_t(values.size()));
  Write(base, context + 8, arguments);
  Write(base, context + 12, 0);
  Write(base, result, 0);
  const uint32_t output = separate ? frame + 0x100 : result;
  if (separate) Write(base, output, 0);
  if (second) Write(base, output + 4, 60);
  size_t i = 0;
  for (const auto value : values) {
    uint32_t arg = int(i) == output_argument ? output : value;
    if (second && int(i) == output_argument + 1) arg = output + 4;
    Write(base, arguments + uint32_t(i) * 4, arg);
    ++i;
  }
  PPCContext call = parent;
  call.r1.u32 = frame;
  call.r3.u32 = context;
  call.lr = 0x82844BA0;
  function(call, base);
  if (second) *second = Read(base, output + 4);
  return Read(base, output_argument >= 0 ? output : result);
}
void ObserveNativeRegistration(PPCContext& context, uint8_t* base) {
  const auto name = String(base, context.r3.u32);
  if (name.empty())
    return;
  std::lock_guard lock(native_mutex);
  for (auto& entry : natives)
    if (entry.name == name) {
      entry.handler = context.r4.u32;
      return;
    }
}
void StoryPoll(PPCContext& parent, uint8_t* base, uint64_t now) {
  if (inside_poll) return;
  struct Guard {
    Guard() { inside_poll=true; }
    ~Guard() { inside_poll=false; }
  } scope;
  static std::mutex serial;
  std::unique_lock guard(serial, std::try_to_lock);
  static uint64_t next=0;
  static Engine engine;
  if (!guard || now<next) return;
  next=now+15;
  Options options;
  Commands cmd;
  {
    std::lock_guard lock(channel.mutex);
    options=channel.options;
    cmd=std::exchange(channel.commands, Commands{});
    if (!channel.open && !options.god && !options.armor && !options.wanted &&
        !options.ammo && !options.repair && !options.hidden && !options.accel &&
        !options.speed && !options.lock && !engine.hidden && !engine.protectedPlayer &&
        engine.locked<0 && !cmd.heal && !cmd.armor && !cmd.cash && !cmd.fix &&
        cmd.time<0 && !cmd.shift && cmd.weather<0) return;
  }
  const U player=Invoke(parent,base,"GET_PLAYER_ID").value_or(UINT32_MAX);
  auto call=[&](std::string_view name, Args args, int out, U* second) {
    return Invoke(parent,base,name,args,out,second,true);
  };
  auto view=engine.tick(call,now,world_epoch.load(),player,
                        options,cmd);
  std::lock_guard lock(channel.mutex);
  channel.view=std::move(view);
}
 } // namespace
void GameTick(PPCContext& ctx, uint8_t* base) {
  StoryPoll(ctx,base,Now());
}
} // namespace gta4::story

// This target does not link the standalone app's motion or quicksave owners.
extern "C" void sub_82845600(PPCContext& ctx, uint8_t* base) {
  gta4::story::ObserveNativeRegistration(ctx,base);
  __imp__sub_82845600(ctx,base);
}
extern "C" void sub_82846780(PPCContext& ctx, uint8_t* base) {
  const auto name=gta4::story::ProgramName(base,ctx.r4.u32);
  if (name=="main" || name=="initial") ++gta4::story::world_epoch;
  __imp__sub_82846780(ctx,base);
}
