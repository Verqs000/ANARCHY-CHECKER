// Cheats that are known exactly. This list only adds certainty: everything else in this program works without knowing any cheat.
#pragma once
#include "util.h"
namespace anarchy {
/// The name of the cheat this file is; "" for anything else. By content, or by the marks the build leaves inside; never by file name.
struct KnownCheat { std::string name; bool exact = false; }; KnownCheat knownCheat(const Bytes& file);
/// Files and folders that known cheats leave behind.
struct CheatTrace { std::wstring path; std::string what; i64 when = 0; bool sure = true; }; std::vector<CheatTrace> cheatTraces(const std::vector<std::wstring>& userFolders, const std::wstring& steam, const std::wstring& steamVr);
/// Some cheats are steered from a phone or browser through a small web page on the PC. Looks at what untrusted programs, and Windows' service host, answer there.
struct ControlPage { u32 pid = 0; int port = 0; std::wstring path; std::string found; }; std::string controlWords(const std::string& answer); std::string askPage(int port); std::vector<ControlPage> controlPages(const std::function<bool(const std::wstring&)>& trusted, int most, std::set<std::pair<u32, int>>& asked);
/// Settings in a running program's own environment that load foreign code or change where SteamVR looks. Name -> value.
std::vector<std::pair<std::wstring, std::wstring>> plantedSettings(HANDLE process); std::vector<std::pair<std::wstring, std::wstring>> plantedIn(const std::wstring& block);
/// Game servers that the hosts file sends somewhere else.
std::vector<std::string> redirectedServers(const std::string& hostsFile); std::vector<std::string> redirectedServers();
/// The library of the OpenXR runtime games use on this PC.
std::wstring openXrRuntime();
}
