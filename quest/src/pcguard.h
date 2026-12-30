// Scripts on the player's PC that reach into the headset: Wi-Fi off and on for a lag switch, hidden settings, a debug port left open.
#pragma once
#include "quest.h"
namespace anarchy::quest {
/// What a script or command line does to a headset, from its text. Works whatever the file is called.
Grade scriptRisk(const std::string& text, std::string& why);
std::vector<Item> findScripts(const std::function<void(std::string)>& step, std::atomic<bool>* cancel, std::vector<std::wstring> dirs = {});   // looks where people keep files; changes nothing
std::wstring processCommand(u32 pid);
/// Runs while a match is open: ends scripts that reach for the headset and other debug connections. `stop` false = only look.
class PcGuard { public: std::vector<Item> look(bool stop); private: std::set<std::wstring> said_; };
}
