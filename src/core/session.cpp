#include "session.h"
#include "policy.h"
#include "lag.h"
#include "inject.h"
#include "scripts.h"
#include "live.h"
#include "cheats.h"
#include "roots.h"
#include "vrfiles.h"
#include "vrclient.h"
#include <nlohmann/json.hpp>
#include <shellapi.h>
#include <shlobj.h>
#include <array>
#include <algorithm>
namespace anarchy {
using json = nlohmann::json; std::vector<VrFix> fixVrSettingsFile(const std::wstring& file, const Gpu& gpu, std::string& error);
namespace guard {
const std::vector<File>& files() {
    static const std::vector<File> f = [] { std::vector<File> r; static const wchar_t* names[] = { L"winhttp.dll", L"doorstop_config.ini", L"BepInEx\\core\\0Harmony.dll", L"BepInEx\\core\\0Harmony20.dll", L"BepInEx\\core\\BepInEx.dll", L"BepInEx\\core\\BepInEx.Harmony.dll", L"BepInEx\\core\\BepInEx.Preloader.dll", L"BepInEx\\core\\HarmonyXInterop.dll", L"BepInEx\\core\\Mono.Cecil.dll", L"BepInEx\\core\\Mono.Cecil.Mdb.dll", L"BepInEx\\core\\Mono.Cecil.Pdb.dll", L"BepInEx\\core\\Mono.Cecil.Rocks.dll", L"BepInEx\\core\\MonoMod.RuntimeDetour.dll", L"BepInEx\\core\\MonoMod.Utils.dll", L"BepInEx\\plugins\\AnarchyGuard.dll" };
        int id = 100; for (auto n : names) { HRSRC h = FindResourceW(nullptr, MAKEINTRESOURCEW(id++), MAKEINTRESOURCEW(10)); if (!h) continue; auto p = (const u8*)LockResource(LoadResource(nullptr, h)); size_t s = SizeofResource(nullptr, h); r.push_back({ n, p, s, sha256(p, s) }); } return r; }(); return f;
}
void approve(TrustService& t) { for (auto& f : files()) t.approve(f.sha256, "part of the Anarchy guard"); for (auto& f : kKnownVrFiles) t.approve(f.sha256, std::string("official release of ") + f.name); }
bool installed(const std::wstring& dir) { if (files().empty()) return false; for (auto& f : files()) if (hashFile(join(dir, f.path)).sha256 != f.sha256) return false; return true; }
static std::string sleeping() {                             // the loader's settings file with the loader switched off
    static const std::string t = [] { for (auto& f : files()) if (iends(f.path, L"doorstop_config.ini")) { std::string s((const char*)f.data, f.size); auto i = s.find("enabled = true"); if (i != std::string::npos) return s.replace(i, 14, "enabled = false"); } return std::string(); }(); return t;
}
bool ours(const std::string& sha) {
    static const std::set<std::string> all = [] { std::set<std::string> s{      // shipped with 3.0.0 and 3.0.1
        "1A21CC03424FC82C3DD1346905D16494536B9595AE4162228D99FB7C285C1031",
        "D256C5373692A184018F171144712460CED1A6F01562FDE26E742B077B36CBD6",
        "661E54E6BBF64AC0F97B4D5534500E62C42DE2CE22FC89AF7F8055C6321CD6B8",
        "821C9FC052FC956EA2D33F660B7584E8D6C2F8E689931A5CFF18C41B5E9D4A55",
        "D0739C4A13F369094CB164C205EE4CCA5392BDD7241B9F242EE13F0D4C0B1856",
        "116F8B879B1B87566F5CE30106FC5D5718DA69D3870315D184A4460379A765C7",
        "C65B42034BC8FFB9F0B336E416DC3884E3F99FC5A5A89EB1F2FF7868412322CD",
        "4D6175FA6DFEE743423380F62FB5CC7F1811B469748538BD1B974DED34F3F907",
        "5896D1898F616701FFF18F3B2C71E6B844D2390EF9F41E1C5FCCCE8CB27C698E",
        "174DB44A067F58561510AF746F3CAEB032037762C57A31C8D9EE32DB25174984",
        "54AC539FB5DDC8B44C0E9ACD0FCB7324F89D1A072EDF8EBC1B06DD691E3D3927",
        "7AE470288FFF4A402899C254D0A76CEFEF55877F5C54F96E83C797CC5BB6E2F6",
        "40E49BB314391CD7BDDC2644F8553EEBA92C194B940836B103DF16955C464E0C",
        "9D1495F147AC93C4F81F84538C1A326E8F8A6AEFC78D6289D798F3CE1162C5E9",
        "4D5C6DFA0F771C6A5B1B0C559ACA0BD0ECE7D08B08FFF894708DC3B73CE73CFC",
        "D3B62F4C9C3E2196EF82603C52D6B98C043A0D6C125C081FD33D7CA3798B41B8" }; for (auto& f : files()) s.insert(f.sha256); if (!sleeping().empty()) s.insert(sha256(sleeping())); return s; }(); return !sha.empty() && all.count(sha);
}
// The guard itself is the mark: it goes in first and comes out last. A mod loader without it is not ours to remove.
bool present(const std::wstring& dir) { return !dir.empty() && ours(hashFile(join(dir, L"BepInEx\\plugins\\AnarchyGuard.dll")).sha256); }
void standDown(const std::wstring& dir) { if (dir.empty() || sleeping().empty()) return; auto p = join(dir, L"doorstop_config.ini"); if (ours(hashFile(p).sha256)) writeFileAtomic(p, sleeping().data(), sleeping().size()); }
std::wstring loaderLog() { return join(dataDir(), L"last-loader.log"); }
std::string install(const std::wstring& dir) {
    if (files().empty()) return "this build does not contain the in-game guard"; if (installed(dir)) return {}; for (auto d : { L"BepInEx", L"BepInEx\\core", L"BepInEx\\plugins" }) CreateDirectoryW(join(dir, d).c_str(), nullptr);
    for (auto i = files().rbegin(); i != files().rend(); ++i) { auto& f = *i; auto p = join(dir, f.path); if (auto h = hashFile(p).sha256; h != f.sha256) { if (exists(p) && !ours(h)) if (auto e = quarantineFile(p, "Replaced by the Anarchy guard's own copy"); !e.empty()) return e; if (!writeFileAtomic(p, f.data, f.size)) return "could not write " + U(f.path) + fmt(" (error %lu)", GetLastError()); } } return {};
}
bool uninstall(const std::wstring& dir, double wait) {
    if (dir.empty()) return false; if (!present(dir)) return true; bool ok = false; double until = nowSeconds() + wait;
    do { ok = true; for (auto& f : files()) { auto p = join(dir, f.path); if (!ok) break; /* winhttp.dll comes first: while it is in use the rest has to stay as well */ if (exists(p) && ours(hashFile(p).sha256)) { SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL); ok &= DeleteFileW(p.c_str()) != 0; } } if (!ok && nowSeconds() < until) Sleep(200); } while (!ok && nowSeconds() < until);
    if (!ok) { standDown(dir); return false; }              // still in use: at least the next start does not load it
    // What the loader itself wrote. Its log is kept for the test pack. Somebody else's files, and folders that hold them, stay.
    auto b = join(dir, L"BepInEx"); if (auto l = join(b, L"LogOutput.log"); exists(l)) CopyFileW(l.c_str(), loaderLog().c_str(), FALSE);
    bool others = false; auto made = [&](const std::wstring& p) { auto r = lower(p.substr(b.size() + 1)); return r.rfind(L"logoutput.log", 0) == 0 || r == L"errorlog.log" || r == L"config\\bepinex.cfg" || (r.rfind(L"cache\\", 0) == 0 && iends(r, L".dat")); }; std::vector<std::wstring> gone;
    walk(b, 6, [&](const std::wstring& p, const WIN32_FIND_DATAW& d) { if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return; if (made(p)) gone.push_back(p); else others = true; }); if (!others) for (auto& p : gone) DeleteFileW(p.c_str());
    for (auto d : { L"BepInEx\\plugins", L"BepInEx\\patchers", L"BepInEx\\config", L"BepInEx\\cache", L"BepInEx\\core", L"BepInEx" }) RemoveDirectoryW(join(dir, d).c_str()); return true;      // only empty folders go
}
}
std::vector<Hook> launchHooks() {
    std::vector<Hook> r; const std::wstring E = L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Environment"; std::vector<std::pair<HKEY, std::wstring>> envs{ { HKEY_CURRENT_USER, L"Environment" }, { HKEY_LOCAL_MACHINE, E } };
    for (auto& [root, key] : envs) for (auto& v : regValues(root, key)) { auto n = lower(v.name); for (auto p : { L"doorstop_", L"mono_", L"cor_enable_profiling", L"cor_profiler", L"coreclr_", L"bepinex", L"vr_override", L"vr_pathreg_override", L"vr_config_path", L"xr_runtime_json", L"dotnet_startup_hooks" }) if (n.rfind(p, 0) == 0 && !v.str().empty()) r.push_back({ "Environment variable " + U(v.name), U(v.str()), n != L"xr_runtime_json" && n != L"dotnet_startup_hooks" }); }
    const std::wstring I = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Image File Execution Options\\"; for (auto x : { L"Gorilla Tag.exe", L"vrserver.exe", L"vrmonitor.exe", L"vrcompositor.exe", L"steam.exe" }) { if (auto d = regGet(HKEY_LOCAL_MACHINE, std::wstring(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\SilentProcessExit\\") + x, L"MonitorProcess"); d && !d->str().empty()) r.push_back({ "Windows starts a program when " + U(x) + " closes", U(d->str()), false }); for (auto v : { L"Debugger", L"VerifierDlls" }) if (auto d = regGet(HKEY_LOCAL_MACHINE, I + x, v); d && !d->str().empty()) r.push_back({ "Windows starts something else in place of " + U(x), U(d->str()), true }); }
    for (auto k : { L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Windows", L"SOFTWARE\\WOW6432Node\\Microsoft\\Windows NT\\CurrentVersion\\Windows" }) { auto on = regGet(HKEY_LOCAL_MACHINE, k, L"LoadAppInit_DLLs"); auto d = regGet(HKEY_LOCAL_MACHINE, k, L"AppInit_DLLs"); if (on && on->dword() && d && !d->str().empty()) r.push_back({ "A library is loaded into every program (AppInit)", U(d->str()), true }); }
    for (auto& v : regValues(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\AppCertDlls")) if (!v.str().empty()) r.push_back({ "A library is loaded into every new program (AppCert)", U(v.str()), true }); return r;
}
std::vector<std::pair<std::string, std::wstring>> openXrLayers() {
    std::vector<std::pair<std::string, std::wstring>> r; std::set<std::wstring> seen; for (HKEY root : { HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER }) for (auto kind : { L"Implicit", L"Explicit" }) for (auto& v : regValues(root, std::wstring(L"SOFTWARE\\Khronos\\OpenXR\\1\\ApiLayers\\") + kind)) {
        if (v.type != REG_DWORD || v.dword() != 0 || !seen.insert(lower(v.name)).second) continue; auto j = json::parse(readText(v.name, 1 << 20), nullptr, false); if (!j.is_object() || !j.contains("api_layer") || !j["api_layer"].is_object()) continue; auto& l = j["api_layer"]; auto str = [&](const char* k) { return l.contains(k) && l[k].is_string() ? l[k].get<std::string>() : std::string(); }; auto lib = W(str("library_path")); if (lib.empty()) continue; r.push_back({ str("name"), lib.size() > 1 && lib[1] == L':' ? lib : join(dirName(v.name), lib) }); } return r;
}
std::vector<VrDriverFile> unknownVrDrivers(TrustService& t) {
    std::vector<VrDriverFile> r; auto look = [&](const std::wstring& dir) { walk(dir + L"\\bin\\win64", 0, [&](const std::wstring& p, const WIN32_FIND_DATAW&) { if (extension(p) != L".dll" || !istarts(fileName(p), L"driver_")) return; auto v = t.evaluate(p); if (!v.trusted() && !v.isSigned() && !v.sha256.empty()) r.push_back({ U(fileName(dir)), p, v.sha256, v.detail }); }); };
    if (auto rt = vrRuntimeDir(); !rt.empty()) walk(rt + L"\\drivers", 0, [&](const std::wstring& p, const WIN32_FIND_DATAW& d) { if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) look(p); }); for (auto& x : vrExternalDrivers()) look(x); return r;
}
static std::wstring vault() { auto d = join(dataDir(), L"quarantine"); CreateDirectoryW(d.c_str(), nullptr); return d; }
static void flip(Bytes& b) { for (auto& x : b) x ^= 0xA5; }              // a quarantined file must not be able to run or be loaded by accident
std::string neededBy(const SteamApp& a, const std::wstring& p) {
    if (!istarts(p, a.dir + L"\\")) return {}; auto own = steamFiles(a); if (!own) return "Steam's file list cannot be read, so it is not certain that " + a.name + " works without it";
    return own->count(lower(p.substr(a.dir.size() + 1))) ? a.name + " needs it" : "";
}
/// Why a file has to stay where it is; "" when it may be moved.
static std::string needed(const std::wstring& path) {
    wchar_t full[4096]; DWORD n = GetFullPathNameW(path.c_str(), 4096, full, nullptr); std::wstring p = n && n < 4096 ? full : path; if (istarts(p, windowsDir() + L"\\")) return "it is part of Windows";
    for (u32 id : { policy::kGameAppId, policy::kSteamVrAppId }) if (auto a = findApp(id)) if (auto why = neededBy(*a, p); !why.empty()) return why;
    return {};
}
std::string quarantineFile(const std::wstring& path, const std::string& reason) {
    if (auto why = needed(path); !why.empty()) return U(fileName(path)) + " was left alone: " + why;
    auto b = readFile(path, 512u << 20); if (!b) return "could not read " + U(path); auto sha = sha256(b->data(), b->size()); auto id = shortId(); flip(*b); auto base = join(vault(), W(id));
    if (!writeFileAtomic(base + L".bin", b->data(), b->size()) || !writeText(base + L".json", json{ {"original", U(path)}, {"sha256", sha}, {"reason", reason}, {"time", unixNow()} }.dump(1, ' ', false, json::error_handler_t::replace))) return "could not write to the quarantine folder";
    auto back = readFile(base + L".bin"); if (!back) return "could not check the quarantined copy"; flip(*back); if (sha256(back->data(), back->size()) != sha) return "the quarantined copy is damaged; the original was left alone"; SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL); if (!DeleteFileW(path.c_str())) { DeleteFileW((base + L".bin").c_str()); DeleteFileW((base + L".json").c_str()); return "could not remove " + U(path) + " (is it in use?)"; } return {};
}
std::vector<Quarantined> quarantineList() { std::vector<Quarantined> r; walk(vault(), 0, [&](const std::wstring& p, const WIN32_FIND_DATAW&) { if (extension(p) != L".json") return; auto j = json::parse(readText(p), nullptr, false); if (!j.is_object()) return; auto n = U(fileName(p)); r.push_back({ n.substr(0, n.size() - 5), j.value("original", ""), j.value("sha256", ""), j.value("reason", ""), j.value("time", (i64)0) }); }); std::sort(r.begin(), r.end(), [](auto& a, auto& b) { return a.time > b.time; }); return r; }
std::string restoreFile(const std::string& id) { for (auto& q : quarantineList()) if (q.id == id) { auto base = join(vault(), W(id)); auto b = readFile(base + L".bin"); if (!b) return "the quarantined copy is gone"; flip(*b); if (sha256(b->data(), b->size()) != q.sha256) return "the quarantined copy is damaged"; auto to = W(q.original); if (exists(to)) return "a file with that name exists again"; if (!isDir(dirName(to))) return "its folder no longer exists"; if (!writeFileAtomic(to, b->data(), b->size())) return "could not write it back"; DeleteFileW((base + L".bin").c_str()); DeleteFileW((base + L".json").c_str()); return {}; } return "not in quarantine"; }
static std::string names(const std::vector<std::wstring>& v) { std::string s; for (size_t i = 0; i < v.size() && i < 6; i++) s += (i ? ", " : "") + U(v[i]); if (v.size() > 6) s += fmt(" and %zu more", v.size() - 6); return s; }
PreLaunch runPreLaunch(TrustService& trust, EventLog& log, const std::function<void(std::string)>& status) {
    PreLaunch p; auto add = [&](Check::State s, std::string t, std::string d) { p.checks.push_back({ s, std::move(t), std::move(d) }); }; guard::approve(trust);
    status("Looking for Gorilla Tag"); add(isElevated() ? Check::Ok : Check::Block, "Administrator", isElevated() ? "Running with the rights needed to protect the game" : "Start Anarchy Checker as administrator; without that, other programs cannot be kept out");
    p.app = findApp(policy::kGameAppId); if (!p.app) { add(Check::Block, "Gorilla Tag", "The Steam version of Gorilla Tag was not found on this PC"); return p; }
    if (processRunning(policy::kGameExe)) add(Check::Block, "Game closed", "Gorilla Tag is already running. Close it: it has to start under protection");
    else if (guard::present(p.app->dir)) guard::uninstall(p.app->dir, 2);              // leftovers of an earlier match or an older checker
    p.files = verifyApp(*p.app, [&](size_t a, size_t b) { status(fmt("Comparing game files with Steam: %zu of %zu", a, b)); }); trust.setReference(p.files.reference); auto build = "Build " + p.app->buildId;
    if (!p.files.available) add(Check::Block, "Game files", p.files.detail); else if (!p.files.clean()) { auto bad = p.files.modified; bad.insert(bad.end(), p.files.missing.begin(), p.files.missing.end()); add(Check::Block, "Game files", "Not what Steam shipped: " + names(bad) + ". In Steam: right-click Gorilla Tag > Properties > Installed Files > Verify"); } else add(Check::Ok, "Game files", build + " · " + p.files.detail + " · fingerprint " + p.files.fingerprint);
    status("Checking for added files"); 
    for (auto& x : p.files.extra) { auto f = join(p.app->dir, x); if (guard::ours(hashFile(f).sha256)) continue; if (auto v = trust.evaluate(f); v.trusted()) continue; p.unknownFiles.push_back(f); }
    if (!p.unknownFiles.empty()) add(Check::Block, "Added files", fmt("%zu file(s) in the game folder are not from Steam: ", p.unknownFiles.size()) + names(p.unknownFiles)); else add(Check::Ok, "Added files", "Nothing extra in the game folder");
    if (p.unknownFiles.empty() && p.files.clean()) add(guard::files().empty() ? Check::Block : Check::Ok, "In-game guard", guard::files().empty() ? "This build does not contain the in-game guard" : "Ready. It is added when the match starts and taken out when it ends");
    status("Checking Windows"); auto s = securityState(); std::string bad; if (policy::kBlockTestSigning && s.testSigning) bad = "Test signing is on, so unsigned drivers can load. Turn it off: bcdedit /set testsigning off, then restart"; if (s.known && s.integrityOff) bad = "Windows is not checking driver signatures"; if (policy::kBlockKernelDebugger && s.debugger) bad = "A kernel debugger is attached";
    add(!bad.empty() ? Check::Block : Check::Ok, "Driver signing", bad.empty() ? "Windows only loads signed drivers" : bad); std::string weak; if (s.secureBoot == 0) weak += "Secure Boot is off. "; if (s.memoryIntegrity == 0) weak += "Memory Integrity is off. "; if (s.driverBlocklist == 0) weak += "The vulnerable-driver blocklist is off. "; if (s.dmaProtection == 0) weak += "Kernel DMA protection is off. "; add(weak.empty() ? Check::Ok : Check::Warn, "Kernel protection", weak.empty() ? "Secure Boot and Memory Integrity are on" : weak + "Turning these on makes kernel and DMA cheats much harder");
    for (auto& d : pciDevices()) { double w; auto why = dmaSuspicion(d, w); if (w >= .3) add(Check::Warn, "Hardware", U(d.name) + " " + why); }
    { std::string stick, disk, board; for (auto& u : usbPrograms()) { auto v = trust.evaluate(u.path); if (v.trusted() || v.kind == Trust::SignedOther) continue; auto& t = u.kind == DriveKind::Stick ? stick : disk; t += (t.empty() ? "" : ", ") + U(fileName(u.path)); } for (auto& d : usbDevices()) { double w; auto why = usbSuspicion(d, w); if (w >= .3) board += (board.empty() ? "" : ". ") + (d.name.empty() ? d.key() : U(d.name)) + " " + why; }
      if (!stick.empty()) add(Check::Block, "USB stick", "Unknown programs are running from a USB stick. Close them: " + stick); else if (!disk.empty() || !board.empty()) add(Check::Warn, "USB", (disk.empty() ? "" : "Unknown programs are running from a USB disk: " + disk + ". ") + board); else add(Check::Ok, "USB", "No unknown program runs from USB, and no programmable keyboard is plugged in"); }
    auto hooks = launchHooks(); std::string hs; bool hb = false; for (auto& h : hooks) { hs += (hs.empty() ? "" : "; ") + h.what + " = " + h.value; hb |= h.block; } add(hooks.empty() ? Check::Ok : hb ? Check::Block : Check::Warn, "Start-up hooks", hooks.empty() ? "Nothing is set to load itself into the game" : hs);
    std::string xr; bool xb = false; for (auto& [n, lib] : openXrLayers()) { if (!exists(lib)) continue; auto v = trust.evaluate(lib); if (v.trusted()) continue; xb |= !v.isSigned(); xr += (xr.empty() ? "" : "; ") + n + " (" + v.detail + ")"; } if (auto rt = openXrRuntime(); !rt.empty() && exists(rt)) if (auto v = trust.evaluate(rt); !v.trusted() && !v.isSigned()) xr += (xr.empty() ? "" : "; ") + std::string("the OpenXR runtime itself, ") + U(rt) + " (" + v.detail + ")"; if (!xr.empty()) add(xb ? Check::Block : Check::Warn, "OpenXR layers", "These sit between the headset and games and can change tracking: " + xr);
    { std::string d; for (auto& x : unknownVrDrivers(trust)) d += (d.empty() ? "" : ", ") + x.name; if (!d.empty()) add(Check::Warn, "Tracking drivers", "Nobody trusted made these, and drivers decide where your hands are: " + d + ". The referee can allow a driver they know"); }
    { std::string c; for (auto& x : addedRoots()) if (x.canSignPrograms && trustedPublisher(x.name)) c += (c.empty() ? "" : ", ") + x.name; if (!c.empty()) add(Check::Block, "Fake certificates", "Certificates were added to this PC that pretend to be from: " + c + ". Remove them with certmgr.msc under Trusted Root Certification Authorities"); }
    status("Checking the connection"); if (auto h = redirectedServers(); !h.empty()) { std::string s; for (auto& x : h) s += (s.empty() ? "" : "; ") + x; add(Check::Warn, "Game servers", "The hosts file of Windows sends the game's servers somewhere else: " + s); } auto fw = gameFirewallBlocks(join(p.app->dir, policy::kGameExe), true); std::string sc; for (auto& x : runningScripts()) if (x.use != ScriptUse::None) sc += (sc.empty() ? "" : "; ") + (x.file.empty() ? U(x.name) : U(fileName(x.file))) + ": " + x.why; std::string fs; for (auto& n : fw) fs += (fs.empty() ? "" : ", ") + n;
    if (!sc.empty()) add(Check::Block, "Scripts", "Close these first. " + sc); add(fs.empty() ? Check::Ok : Check::Warn, "Connection", fs.empty() ? "Nothing in the firewall cuts Gorilla Tag off" : "These firewall rules cut Gorilla Tag off: " + fs);
    status("Checking SteamVR settings"); auto gpu = installedGpu(); auto vf = vrSettingsFile(); if (vf.empty()) add(Check::Warn, "SteamVR settings", "SteamVR has not been used on this PC yet; its settings are checked once it runs"); else { auto j = json::parse(readText(vf), nullptr, false, true); if (!j.is_object()) add(Check::Block, "SteamVR settings", "SteamVR's settings file is damaged"); else { auto r = checkVrSettings(j, gpu); for (auto& b : r.blockers) add(Check::Block, "Graphics card", b);
        if (r.fixes.empty()) add(Check::Ok, "SteamVR settings", "All settings are legal" + (r.notes.empty() ? "" : ". " + r.notes[0])); else if (processRunning(L"vrserver.exe")) add(Check::Warn, "SteamVR settings", fmt("%zu setting(s) break the rules and will be put back as soon as the match starts: ", r.fixes.size()) + r.fixes[0].rule); else { std::string err; auto done = fixVrSettingsFile(vf, gpu, err); std::string l; for (auto& x : done) { l += (l.empty() ? "" : "; ") + x.rule; Event ev; ev.module = "steamvr-guard"; ev.kind = "setting-reverted"; ev.subject = "vrsetting:" + x.section + "." + x.key; ev.summary = "Put back before launch: " + x.rule; ev.evidence = { {"was", x.now} }; log.append(ev); } add(err.empty() ? Check::Ok : Check::Block, "SteamVR settings", err.empty() ? fmt("%zu setting(s) put back: ", done.size()) + l : err); } } }
    return p;
}
std::unique_ptr<Session> launchGame(const SteamApp& app, std::atomic<bool>& cancel, std::string& error) {
    // Through Explorer, so Steam and the game do not inherit administrator rights from the checker.
    auto ex = windowsDir() + L"\\explorer.exe"; if ((INT_PTR)ShellExecuteW(nullptr, L"open", ex.c_str(), (L"steam://rungameid/" + std::to_wstring(app.appId)).c_str(), nullptr, SW_SHOWNORMAL) <= 32) { error = "Steam could not be opened"; return {}; }
    enablePrivilege(L"SeDebugPrivilege"); double until = nowSeconds() + 180; auto want = join(app.dir, policy::kGameExe);
    while (nowSeconds() < until && !cancel) { for (auto& p : processes(false)) { if (!ieq(p.name, policy::kGameExe)) continue; auto path = processPath(p.pid); if (path.empty()) continue; if (!ieq(path, want)) { error = "A different Gorilla Tag was started: " + U(path); return {}; } auto s = std::make_unique<Session>(); s->game = Handle(OpenProcess(PROCESS_ALL_ACCESS, FALSE, p.pid)); if (!s->game) { error = fmt("The game cannot be protected (error %lu)", GetLastError()); return {}; } s->pid = p.pid; s->exe = path; s->app = app; return s; } Sleep(40); }
    error = cancel ? "Cancelled" : "Gorilla Tag did not start within three minutes"; return {};
}
std::wstring movementDir() { auto d = join(dataDir(), L"movement"); CreateDirectoryW(d.c_str(), nullptr); return d; }
std::vector<std::wstring> movementRecords() { std::vector<std::pair<i64, std::wstring>> v; walk(movementDir(), 0, [&](const std::wstring& p, const WIN32_FIND_DATAW& d) { if (extension(p) == L".csv" && istarts(fileName(p), L"Movement ")) v.push_back({ (i64)ft64(d.ftLastWriteTime), p }); }); std::sort(v.rbegin(), v.rend()); std::vector<std::wstring> r; for (auto& x : v) r.push_back(x.second); return r; }
void trimMovement() { auto v = movementRecords(); for (size_t i = 12; i < v.size(); i++) DeleteFileW(v[i].c_str()); }
std::string reportText(const Engine& e, const EventLog& log, const std::string& extra) {
    auto when = timeText(unixNow()); std::string t = std::string(policy::kName) + " " + policy::kVersion + " report\r\nCreated " + when + " UTC\r\nVerdict: " + levelName(e.verdict()) + "\r\n" + (e.endReason().empty() ? "" : "Ended: " + e.endReason() + "\r\n") + "\r\n"; auto all = log.recent(5000);
    std::stable_sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.level > b.level; }); for (auto& x : all) { t += "[" + std::string(levelName(x.level)) + "] " + timeText(x.time) + "  " + x.summary + (x.action.empty() ? "" : "  -> " + x.action) + "\r\n"; for (auto& [k, v] : x.evidence) t += "      " + k + ": " + v + "\r\n"; } auto& l = live(); t += fmt("\r\nCounters of the last match: %d values put back, %d moves undone, %d tags dropped, %d play space resets\r\n", (int)l.valuesReverted, (int)l.movesUndone, (int)l.tagsBlocked, (int)l.spaceRestored); t += "\r\n" + extra; auto log_ = EventLog::verify(log.file()); t += "\r\nLog check: " + (log_.empty() ? std::string("intact") : log_) + "\r\nReport hash: " + sha256(t) + "\r\n"; return t;
}
std::wstring saveReport(const Engine& e, const EventLog& log, const std::string& extra) {
    auto dir = join(dataDir(), L"reports"); CreateDirectoryW(dir.c_str(), nullptr); auto t = reportText(e, log, extra), when = timeText(unixNow()); std::replace(when.begin(), when.end(), ':', '-'); auto f = join(dir, W("Anarchy report " + when + ".txt")); return writeText(f, t) ? f : L"";
}
std::wstring exportTestPack(const Engine& e, const EventLog& log, const std::optional<PreLaunch>& pre, const std::string& scan, const std::string& notes, std::wstring folder, std::string& error) {
    std::vector<std::pair<std::string, std::string>> f; std::string t = std::string(policy::kName) + " " + policy::kVersion + " test pack, " + timeText(unixNow()) + " UTC\r\n\r\n"; const std::wstring V = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion"; auto reg = [](const std::wstring& k, const wchar_t* v) { auto x = regGet(HKEY_LOCAL_MACHINE, k, v); return x ? x->type == REG_DWORD ? std::to_string(x->dword()) : U(x->str()) : std::string("?"); };
    t += "What the tester wrote:\r\n" + (notes.empty() ? "(nothing)" : notes) + "\r\n\r\nWindows build " + reg(V, L"CurrentBuildNumber") + "." + reg(V, L"UBR") + "\r\nProcessor: " + reg(L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString") + "\r\nGraphics card: " + installedGpu().name + "\r\nChecker: SHA-256 " + hashFile(exePath()).sha256 + "\r\n"; auto s = securityState(); auto on = [](int v) { return v < 0 ? "unknown" : v ? "on" : "off"; }; t += fmt("Secure Boot %s, Memory Integrity %s, driver blocklist %s, DMA protection %s\r\n", on(s.secureBoot), on(s.memoryIntegrity), on(s.driverBlocklist), on(s.dmaProtection));
    { auto& l = live(); std::lock_guard g(l.m); auto ms = [](double v) { return std::isnan(v) ? std::string("not measured") : fmt("%.0f ms", v * 1000); }; t += "\r\nHeadset: " + (l.headset.empty() ? "not seen since the checker was opened" : l.headset) + fmt(" at %.0f Hz\r\n", l.hz) + "Prediction in the game: usual " + ms(l.preds.baseLead) + ", highest " + ms(l.preds.maxGame) + ", limit " + ms(PredMeter::allowedGameLead(l.hz)) + "\r\nPrediction in tracking: highest " + ms(l.preds.maxTrack) + fmt("\r\nFurthest reach %.2f m, fastest hand %.1f m/s, %d pops\r\n", l.track.peakReach, l.track.peakSpeed, l.track.pops); }
    t += "\r\nProtections\r\n"; for (auto& m : e.status()) t += "  " + m.title + ": " + m.detail + fmt(" (average %.1f ms, longest %.1f ms, %d findings)\r\n", m.avgMs, m.maxMs, m.signals); t += "\r\nChecks before the match\r\n"; if (pre) for (auto& c : pre->checks) t += std::string("  [") + (c.state == Check::Ok ? "ok" : c.state == Check::Warn ? "warning" : "BLOCKED") + "] " + c.title + ": " + c.detail + "\r\n"; else t += "  (not run since the checker was opened)\r\n"; f.push_back({ "summary.txt", t });
    f.push_back({ "report.txt", reportText(e, log, scan.empty() ? "No forensic scan was run since the checker was opened.\r\n" : scan) }); if (auto c = readText(join(dataDir(), L"last-crash.txt")); !c.empty()) f.push_back({ "last-crash.txt", c });
    { std::wstring low; PWSTR w = nullptr; if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppDataLow, 0, nullptr, &w))) low = w; CoTaskMemFree(w); auto tail = [](const std::wstring& p) { auto x = readText(p, 64u << 20); return x.size() > (2u << 20) ? x.substr(0, 1u << 20) + "\r\n[...]\r\n" + x.substr(x.size() - (1u << 20)) : x; };
      if (!low.empty()) for (auto n : { L"Player.log", L"Player-prev.log" }) if (auto x = tail(low + L"\\Another Axiom\\Gorilla Tag\\" + n); !x.empty()) f.push_back({ "game/" + U(n), x }); if (auto x = tail(guard::loaderLog()); !x.empty()) f.push_back({ "game/loader.log", x }); }
    { auto m = movementRecords(); for (size_t i = 0; i < m.size() && i < 4; i++) f.push_back({ "movement/" + U(fileName(m[i])), readText(m[i], 48u << 20) }); }
    // Only the sections the rules look at, not the whole SteamVR settings file.
    if (auto j = json::parse(readText(vrSettingsFile()), nullptr, false, true); j.is_object()) { json k = json::object(); for (auto n : { "steamvr", "steam.app.1533390", "LastKnown", "GpuSpeed", "driver_lighthouse", "TrackingOverrides", "driver_null" }) if (j.contains(n)) k[n] = j[n]; f.push_back({ "steamvr-settings.json", k.dump(2, ' ', false, json::error_handler_t::replace) }); }
    std::vector<std::pair<i64, std::wstring>> logs; walk(dirName(log.file()), 0, [&](const std::wstring& p, const WIN32_FIND_DATAW& d) { if (extension(p) == L".jsonl") logs.push_back({ (i64)ft64(d.ftLastWriteTime), p }); }); std::sort(logs.rbegin(), logs.rend()); for (size_t i = 0; i < logs.size() && i < 5; i++) f.push_back({ "logs/" + U(fileName(logs[i].second)), readText(logs[i].second, 16u << 20) });
    wchar_t b[256]; DWORD n = 256; std::wstring user, pc; if (GetUserNameW(b, &n)) user = b; n = 256; if (GetComputerNameW(b, &n)) pc = b; auto profile = fileName(env(L"USERPROFILE")); for (auto& [name, text] : f) { text = hideNames(std::move(text), user, pc); if (!profile.empty() && !ieq(profile, user)) text = hideNames(std::move(text), profile, L""); }
    if (folder.empty()) { PWSTR p = nullptr; if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &p))) folder = p; CoTaskMemFree(p); if (folder.empty()) folder = dataDir(); } auto when = timeText(unixNow()); std::replace(when.begin(), when.end(), ':', '-'); auto out = join(folder, W("Anarchy test pack " + when + ".zip")); auto z = makeZip(f); if (!writeFileAtomic(out, z.data(), z.size())) { error = fmt("The test pack could not be saved (error %lu)", GetLastError()); return {}; } return out;
}
}
