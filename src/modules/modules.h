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
std::unique_ptr<Module> makeNetworkGuard();      // lag switches: network card, firewall, stalls, scripts
std::unique_ptr<Module> makeUsbGuard();          // USB sticks and programmable boards
std::unique_ptr<Module> makeSelfGuard();         // the checker itself
}
