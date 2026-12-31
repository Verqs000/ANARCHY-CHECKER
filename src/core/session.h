// Everything that happens before and around a protected match: checks, guard installation, launch, quarantine, report.
#pragma once
#include "engine.h"
#include "pack.h"
#include "kernel.h"
#include "vrsettings.h"
namespace anarchy {
struct Check { enum State { Ok, Warn, Block } state = Ok; std::string title, detail; };
struct PreLaunch { std::vector<Check> checks; std::vector<std::wstring> unknownFiles; std::optional<SteamApp> app; Verification files; bool canLaunch() const { if (!app) return false; for (auto& c : checks) if (c.state == Check::Block) return false; return true; } };
namespace guard {                                            // the in-game guard, carried inside this program
    struct File { std::wstring path; const u8* data; size_t size; std::string sha256; }; const std::vector<File>& files();
    void approve(TrustService& t); std::string install(const std::wstring& gameDir); bool installed(const std::wstring& gameDir);
    bool ours(const std::string& sha256);                   // any version of the guard or its loader, also from older checkers
    bool present(const std::wstring& gameDir);              // something of ours is in the game folder
    void standDown(const std::wstring& gameDir);            // the running game keeps the guard, but a later start would not load it
    /// Takes everything of ours out again, so the game folder is exactly what Steam installed. False when something is still in use.
    bool uninstall(const std::wstring& gameDir, double wait = 0); std::wstring loaderLog(); }
PreLaunch runPreLaunch(TrustService& trust, EventLog& log, const std::function<void(std::string)>& status);
/// Settings that make Windows or Unity load foreign code into the game before anything can check it.
struct Hook { std::string what, value; bool block; }; std::vector<Hook> launchHooks();
/// OpenXR layers sit between a game and the headset and can change every pose. Returns name -> library.
std::vector<std::pair<std::string, std::wstring>> openXrLayers();
/// SteamVR drivers without a signature that nobody has allowed.
struct VrDriverFile { std::string name; std::wstring path; std::string sha256, detail; }; std::vector<VrDriverFile> unknownVrDrivers(TrustService& t);
struct Quarantined { std::string id, original, sha256, reason; i64 time = 0; };
/// Why the app needs this file; "" when it does not belong to it.
std::string neededBy(const SteamApp& app, const std::wstring& path);
/// Refuses anything Steam lists as part of a game or of SteamVR: moving those would break it.
std::string quarantineFile(const std::wstring& path, const std::string& reason); std::vector<Quarantined> quarantineList(); std::string restoreFile(const std::string& id);
/// Starts the game through Steam (without administrator rights) and returns it as soon as the process exists.
std::unique_ptr<Session> launchGame(const SteamApp& app, std::atomic<bool>& cancel, std::string& error);
/// Movement recordings of the last matches, newest first. Written by the guard connection, about 8 MB an hour.
std::wstring movementDir(); std::vector<std::wstring> movementRecords(); void trimMovement();
std::string reportText(const Engine& e, const EventLog& log, const std::string& extra); std::wstring saveReport(const Engine& e, const EventLog& log, const std::string& extra);
/// One zip with everything needed to look into a problem. Goes to `folder` (empty = the desktop); the Windows user and PC name are taken out.
std::wstring exportTestPack(const Engine& e, const EventLog& log, const std::optional<PreLaunch>& checks, const std::string& scan, const std::string& notes, std::wstring folder, std::string& error);

}
