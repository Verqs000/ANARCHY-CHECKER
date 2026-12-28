// The league's SteamVR rules, as pure functions over steamvr.vrsettings so they can be tested without SteamVR.
#pragma once
#include "util.h"
#include <nlohmann/json.hpp>
namespace anarchy {
struct Gpu { std::string name; int tier = -1; int watts = 0; };   // tier: -1 unknown, 0 below GTX 1660 Super, 1 = 1660 Super class, 2 = RTX 3060 class or better. watts 0 = unknown
Gpu classifyGpu(const std::string& name);
Gpu installedGpu();
struct VrFix { std::string section, key, now, rule; nlohmann::json want; bool remove = false; };   // remove = back to SteamVR's default
struct VrRules { std::vector<VrFix> fixes; std::vector<std::string> blockers, notes; };
/// `headsetHz` is what the headset itself reports, 0 while unknown.
VrRules checkVrSettings(const nlohmann::json& settings, const Gpu& gpu, double headsetHz = 0);
/// Frames a second the game is shown at: the headset's rate, halved by a 144 to 72 lock. 0 = unknown.
double shownRate(const nlohmann::json& settings, double headsetHz);
void applyVrFixes(nlohmann::json& settings, const std::vector<VrFix>& fixes);
std::wstring vrSettingsFile(); std::wstring vrRuntimeDir(); std::vector<std::wstring> vrExternalDrivers();
}
