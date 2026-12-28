// Everything that happens before and around a protected match: checks, guard installation, launch, quarantine, report.
#pragma once
#include "engine.h"
#include "kernel.h"
#include "vrsettings.h"
namespace anarchy {
struct Check { enum State { Ok, Warn, Block } state = Ok; std::string title, detail; };
struct PreLaunch { std::vector<Check> checks; std::vector<std::wstring> unknownFiles; std::optional<SteamApp> app; Verification files; bool canLaunch() const { if (!app) return false; for (auto& c : checks) if (c.state == Check::Block) return false; return true; } };
namespace guard {                                            // the in-game guard, carried inside this program
    struct File { std::wstring path; const u8* data; size_t size; std::string sha256; }; const std::vector<File>& files();
    void approve(TrustService& t); std::string install(const std::wstring& gameDir); bool installed(const std::wstring& gameDir); bool uninstall(const std::wstring& gameDir); }
PreLaunch runPreLaunch(TrustService& trust, EventLog& log, const std::function<void(std::string)>& status);
/// Settings that make Windows or Unity load foreign code into the game before anything can check it.
struct Hook { std::string what, value; bool block; }; std::vector<Hook> launchHooks();
/// OpenXR layers sit between a game and the headset and can change every pose. Returns name -> library.
std::vector<std::pair<std::string, std::wstring>> openXrLayers();
struct Quarantined { std::string id, original, sha256, reason; i64 time = 0; };
std::string quarantineFile(const std::wstring& path, const std::string& reason); std::vector<Quarantined> quarantineList(); std::string restoreFile(const std::string& id);
/// Starts the game through Steam (without administrator rights) and returns it as soon as the process exists.
std::unique_ptr<Session> launchGame(const SteamApp& app, std::atomic<bool>& cancel, std::string& error);
std::string reportText(const Engine& e, const EventLog& log, const std::string& extra); std::wstring saveReport(const Engine& e, const EventLog& log, const std::string& extra);
/// One zip with everything needed to look into a problem. Goes to `folder` (empty = the desktop); the Windows user and PC name are taken out.
std::wstring exportTestPack(const Engine& e, const EventLog& log, const std::optional<PreLaunch>& checks, const std::string& scan, const std::string& notes, std::wstring folder, std::string& error);
std::string hideNames(std::string text, const std::wstring& user, const std::wstring& pc); Bytes makeZip(const std::vector<std::pair<std::string, std::string>>& files);
}
