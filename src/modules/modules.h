#pragma once
#include "../core/engine.h"
namespace anarchy {
void addAllModules(Engine& e);
std::unique_ptr<Module> makeProcessGuard();      // access lock, foreign handles, debugger, lifetime
std::unique_ptr<Module> makeCodeGuard();         // what code runs inside the game and SteamVR, and whether it was changed
std::unique_ptr<Module> makeManagedGuard();      // .NET assemblies in the game, from disk or memory
std::unique_ptr<Module> makeSteamVrGuard();      // league settings (auto-revert) and tracking drivers
std::unique_ptr<Module> makeTrackingGuard();     // live poses: play space, reach, teleporting controllers
std::unique_ptr<Module> makeGameLink();          // in-game guard connection
std::unique_ptr<Module> makeSystemGuard();       // running programs, hollowed processes, drivers
std::unique_ptr<Module> makeSelfGuard();         // the checker itself
bool lockProcess(HANDLE h, u32 deny); bool hardenSelf();
constexpr u32 kInjectRights = PROCESS_CREATE_THREAD | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_CREATE_PROCESS | PROCESS_SET_QUOTA | PROCESS_SET_INFORMATION | PROCESS_SUSPEND_RESUME | WRITE_DAC | WRITE_OWNER;
}
