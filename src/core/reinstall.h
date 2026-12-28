// Deep uninstall and fresh install of Gorilla Tag and SteamVR. Steam removes the app itself; this removes what Steam leaves behind.
// Nothing outside the listed places is ever touched, links are never followed, and a record of what was there is written first,
// so cleaning up cannot be used to hide what was in the game folder.
#pragma once
#include "steam.h"
#include <atomic>
namespace anarchy::clean {
enum class App { GorillaTag, SteamVr };
const char* appName(App a); u32 appId(App a);

/// Where to look. The tests point this at a pretend PC.
struct Places {
    std::wstring steam, localAppData, localLow, userKey = L"Software"; std::vector<std::wstring> libraries;
    static Places thisPc();
};
struct Target { std::wstring path; std::string what; u64 bytes = 0; size_t files = 0; bool registry = false, inLibrary = false; };
struct Plan {
    App app = App::GorillaTag; std::vector<Target> targets; std::vector<std::wstring> manifests; std::vector<std::string> notes; std::string problem;
    bool installed() const { return !manifests.empty(); } u64 bytes() const { u64 n = 0; for (auto& t : targets) n += t.bytes; return n; }
};
Plan makePlan(App app, const Places& p);

struct Hooks {                                              // everything that reaches outside the file system
    std::function<bool(const std::wstring&)> openSteam;     // opens a steam:// address
    std::function<std::string()> blockedBy;                 // a running program that has to be closed first ("" = none)
    std::function<void(std::string)> status; std::atomic<bool>* cancel = nullptr;
    double uninstallWait = 600, installWait = 4 * 3600.0;
    static Hooks real(std::function<void(std::string)> status, std::atomic<bool>& cancel);
};
struct Outcome { bool ok = false; std::string message; size_t removed = 0; u64 bytes = 0; std::vector<std::wstring> left; std::wstring record; std::string recordHash; std::vector<std::string> foreign; };
/// Writes the record, lets Steam uninstall, then removes the leftovers of exactly this plan.
Outcome deepUninstall(const Plan& plan, const Places& p, const Hooks& h);
/// Asks Steam to install the app, waits for it and compares every file with Steam's own list.
Outcome freshInstall(App app, const Places& p, const Hooks& h);
/// Makes Gorilla Tag start again: takes the guard out, puts quarantined game files back and lets Steam repair what is damaged.
Outcome repair(const Places& p, const Hooks& h);

/// Deletes a file or folder. A link is removed, never what it points to. Returns false and lists what is left when something is in use.
bool removeTree(const std::wstring& path, size_t& files, u64& bytes, std::vector<std::wstring>& left);

struct Record { std::string app, file; i64 time = 0; std::vector<std::string> foreign; }; std::vector<Record> records();
}
