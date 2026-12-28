#include "reinstall.h"
#include "policy.h"
#include "process.h"
#include "trust.h"
#include "session.h"
#include <nlohmann/json.hpp>
#include <shellapi.h>
#include <shlobj.h>
#include <regex>
namespace anarchy::clean {
using nlohmann::json;
const char* appName(App a) { return a == App::GorillaTag ? "Gorilla Tag" : "SteamVR"; }
u32 appId(App a) { return a == App::GorillaTag ? policy::kGameAppId : policy::kSteamVrAppId; }
static std::wstring folderName(App a) { return W(appName(a)); }          // the install folder Steam uses; anything else is refused
static std::wstring recordRoot() { return join(dataDir(), L"clean-installs"); }

Places Places::thisPc() {
    Places p; if (auto s = steamPath()) p.steam = *s;
    p.libraries = steamLibraries(); p.localAppData = env(L"LOCALAPPDATA");
    PWSTR w = nullptr; if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppDataLow, 0, nullptr, &w))) p.localLow = w;
    CoTaskMemFree(w); return p;
}

// ---- looking ----
static DWORD attributes(const std::wstring& p) { return GetFileAttributesW(p.c_str()); }
static bool present(const std::wstring& p) { return attributes(p) != INVALID_FILE_ATTRIBUTES; }
static bool plainName(const std::wstring& s) {
    return !s.empty() && s.size() < 100 && s.find_first_of(L"\\/:*?\"<>|") == std::wstring::npos && s.front() != L'.' && s.back() != L'.' && s.front() != L' ' && s.back() != L' ';
}
static std::wstring manifestPath(const std::wstring& lib, App a) { return lib + L"\\steamapps\\appmanifest_" + std::to_wstring(appId(a)) + L".acf"; }

static void add(Plan& plan, const std::wstring& path, std::string what, bool inLibrary) {
    // At least a drive, two folders and a name: a wrong path can never be a whole drive or a user folder.
    if (path.size() < 4 || path[1] != L':' || std::count(path.begin(), path.end(), L'\\') < 3 || !present(path)) return;
    for (auto& t : plan.targets) if (ieq(t.path, path)) return;
    Target t; t.path = path; t.what = std::move(what); t.inLibrary = inLibrary; auto a = attributes(path);
    if (a & FILE_ATTRIBUTE_REPARSE_POINT) t.files = 1;
    else if (a & FILE_ATTRIBUTE_DIRECTORY) walk(path, 40, [&](const std::wstring&, const WIN32_FIND_DATAW& d) {
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return;
        t.files++; t.bytes += (u64(d.nFileSizeHigh) << 32) | d.nFileSizeLow; });
    else { t.files = 1; WIN32_FILE_ATTRIBUTE_DATA d; if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d)) t.bytes = (u64(d.nFileSizeHigh) << 32) | d.nFileSizeLow; }
    plan.targets.push_back(std::move(t));
}

/// A headset's own driver (Quest, Pico, Vive, Virtual Desktop ...): every library in it is signed. Without it the headset may not work.
static bool signedDriver(const std::wstring& dir) {
    if (dir.size() < 4 || dir[1] != L':') return false; int n = 0; bool ok = true;
    walk(dir + L"\\bin\\win64", 1, [&](const std::wstring& f, const WIN32_FIND_DATAW& d) { if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || extension(f) != L".dll") return; n++; ok = ok && verifySignature(f).valid; }); return n && ok;
}
/// The driver list with only the signed drivers left in it; empty when there are none.
static std::string keptDrivers(const std::wstring& file) {
    auto j = json::parse(readText(file, 1 << 20), nullptr, false, true); if (!j.is_object() || !j.contains("external_drivers") || !j["external_drivers"].is_array()) return {};
    json keep = json::array(); for (auto& d : j["external_drivers"]) if (d.is_string() && signedDriver(W(d.get<std::string>()))) keep.push_back(d); if (keep.empty()) return {}; j["external_drivers"] = keep; return j.dump(1, '\t', false, json::error_handler_t::replace);
}

Plan makePlan(App app, const Places& p) {
    Plan plan; plan.app = app; auto id = std::to_wstring(appId(app)), folder = folderName(app);
    if (p.steam.empty()) { plan.problem = "Steam was not found on this PC."; return plan; }
    std::wstring company = L"Another Axiom", product = L"Gorilla Tag";
    for (auto& lib : p.libraries) {
        auto apps = lib + L"\\steamapps", acf = manifestPath(lib, app);
        if (exists(acf)) {
            auto m = parseAppManifest(readText(acf));
            if (!m || !ieq(W(m->name), folder)) { plan.problem = std::string("Steam's install record for ") + appName(app) + " names an unexpected folder, so nothing will be removed."; plan.targets.clear(); return plan; }
            plan.manifests.push_back(acf);
        }
        auto dir = apps + L"\\common\\" + folder;
        if (app == App::GorillaTag) {       // Unity writes the names it uses for settings into the game folder
            auto t = readText(dir + L"\\Gorilla Tag_Data\\app.info", 4096); auto n = t.find('\n');
            if (n != std::string::npos) {
                auto trim = [](std::string s) { while (!s.empty() && (s.back() == '\r' || s.back() == '\n')) s.pop_back(); return W(s); };
                auto a = trim(t.substr(0, n)), b = trim(t.substr(n + 1)); if (plainName(a) && icontains(b, L"gorilla") && plainName(b)) { company = a; product = b; }
            }
        }
        add(plan, dir, app == App::GorillaTag ? "The game folder with everything in it, mods and BepInEx included" : "The SteamVR folder with everything in it, added drivers included", true);
        add(plan, apps + L"\\shadercache\\" + id, "Shader cache", true);
        add(plan, apps + L"\\downloading\\" + id, "Unfinished download", true);
        add(plan, apps + L"\\temp\\" + id, "Unfinished download", true);
        add(plan, apps + L"\\workshop\\content\\" + id, "Workshop items", true);
        add(plan, apps + L"\\workshop\\appworkshop_" + id + L".acf", "Workshop list", true);
    }
    if (app == App::GorillaTag) {
        if (!p.localLow.empty()) add(plan, p.localLow + L"\\" + company + L"\\" + product, "Saved settings, logs and downloaded content on this PC", false);
        auto key = p.userKey + L"\\" + company + L"\\" + product; HKEY k;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, KEY_READ, &k) == ERROR_SUCCESS) {
            RegCloseKey(k); Target t; t.path = key; t.what = "Game settings in the registry"; t.registry = true; t.files = regValues(HKEY_CURRENT_USER, key).size(); plan.targets.push_back(t);
        }
        plan.notes.push_back("Game settings on this PC are lost, such as turning, voice and colour. You set them again in the game.");
    } else {
        auto cfg = p.steam + L"\\config";
        for (auto f : { L"steamvr.vrsettings", L"steamvr.vrsettings.bak" }) add(plan, cfg + L"\\" + f, "SteamVR settings", false);
        for (auto f : { L"chaperone_info.vrchap", L"chaperone_info.vrchap.bak" }) add(plan, cfg + L"\\" + f, "Room setup", false);
        add(plan, cfg + L"\\vrappconfig", "Settings and bindings per VR game", false);
        add(plan, cfg + L"\\lighthouse", "Stored base station and controller data", false);
        if (!p.localAppData.empty()) {
            add(plan, p.localAppData + L"\\openvr\\openvrpaths.vrpath", "List of added drivers and SteamVR folders. Signed drivers your headset may need stay connected", false);
            add(plan, p.localAppData + L"\\SteamVR", "SteamVR cache", false);
            auto j = json::parse(readText(p.localAppData + L"\\openvr\\openvrpaths.vrpath", 1 << 20), nullptr, false, true);
            if (j.is_object() && j.contains("external_drivers") && j["external_drivers"].is_array()) for (auto& d : j["external_drivers"]) if (d.is_string() && !signedDriver(W(d.get<std::string>())))
                plan.notes.push_back("This added driver will be disconnected from SteamVR: " + d.get<std::string>() + ". If your headset needs it, open or reinstall its program afterwards.");
        }
        plan.notes.push_back("You have to do the room setup again, and controller bindings go back to normal.");
    }
    plan.notes.push_back("Steam Cloud data and Steam's logs stay.");
    if (p.userKey == L"Software" && !regGet(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath")) plan.notes.push_back("The checker runs under a different Windows account than Steam, so leftovers in the player's own folders are not found.");
    return plan;
}

// ---- removing ----
bool removeTree(const std::wstring& path, size_t& files, u64& bytes, std::vector<std::wstring>& left) {
    auto a = attributes(path); if (a == INVALID_FILE_ATTRIBUTES) return true;
    if (a & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(path.c_str(), a & ~FILE_ATTRIBUTE_READONLY);
    if (!(a & FILE_ATTRIBUTE_DIRECTORY)) {
        WIN32_FILE_ATTRIBUTE_DATA d{}; GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d);
        if (!DeleteFileW(path.c_str())) { left.push_back(path); return false; }
        files++; bytes += (u64(d.nFileSizeHigh) << 32) | d.nFileSizeLow; return true;
    }
    bool ok = true;
    {   // The folder is held open while it is emptied, so nobody can swap it for a link to somewhere else in the meantime.
        Handle h(CreateFileW(path.c_str(), FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        BY_HANDLE_FILE_INFORMATION i{}; if (!h || !GetFileInformationByHandle(h, &i)) { left.push_back(path); return false; }
        if (!(i.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
            std::vector<std::wstring> inside; walk(path, 0, [&](const std::wstring& p, const WIN32_FIND_DATAW&) { inside.push_back(p); });
            for (auto& p : inside) ok &= removeTree(p, files, bytes, left);
        }
    }
    if (!ok) return false;
    if (!RemoveDirectoryW(path.c_str())) { left.push_back(path); return false; }
    return true;
}

// ---- the record ----
static std::string stamp() { auto s = timeText(unixNow()); for (auto& c : s) if (c == ' ' || c == ':') c = '-'; return s; }
static bool writeRecord(const Plan& plan, const Places& p, const Hooks& h, Outcome& o) {
    auto dir = join(recordRoot(), W(stamp() + "-" + (plan.app == App::GorillaTag ? "gorilla-tag" : "steamvr") + "-" + shortId()));
    json r{ { "app", appName(plan.app) }, { "time", unixNow() }, { "removed", json::array() }, { "foreign", json::array() } };
    std::set<std::string> ours; if (plan.app == App::GorillaTag) for (auto& f : guard::files()) ours.insert(f.sha256);
    h.status(std::string("Writing down what is in the ") + appName(plan.app) + " folder");
    for (auto& t : plan.targets) r["removed"].push_back({ { "path", U(t.path) }, { "what", t.what }, { "files", t.files }, { "bytes", t.bytes } });
    for (auto& acf : plan.manifests) {
        auto a = parseAppManifest(readText(acf)); if (!a) continue;
        a->steam = p.steam; a->library = dirName(dirName(acf)); a->dir = a->library + L"\\steamapps\\common\\" + folderName(plan.app);
        auto v = verifyApp(*a, [&](size_t d, size_t n) { h.status(fmt("Writing down what is in the %s folder (%zu of %zu)", appName(plan.app), d, n)); });
        r["build"] = a->buildId; r["check"] = v.detail;
        auto note = [&](const std::wstring& rel, const char* kind) {
            auto x = hashFile(join(a->dir, rel)); if (ours.count(x.sha256)) return;
            r["foreign"].push_back({ { "file", U(rel) }, { "kind", kind }, { "sha256", x.sha256 }, { "size", x.size } }); o.foreign.push_back(U(rel)); };
        for (auto& x : v.modified) note(x, "changed");
        for (auto& x : v.extra) note(x, "added");
        if (!v.available) walk(a->dir, 12, [&](const std::wstring& f, const WIN32_FIND_DATAW& d) { if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return; auto e = extension(f);
            if (e == L".dll" || e == L".exe") { auto x = hashFile(f); r["unchecked"].push_back({ { "file", U(f.substr(a->dir.size() + 1)) }, { "sha256", x.sha256 }, { "size", x.size } }); } });
    }
    SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    // Small settings and log files are copied as well: they are needed to look into something later, or to put a setting back by hand.
    int copied = 0; auto keep = [&](const std::wstring& f) {
        auto e = extension(f); if (copied >= 40 || (e != L".log" && e != L".vrsettings" && e != L".vrpath" && e != L".vrchap" && e != L".bak")) return;
        if (auto b = readFile(f, 16u << 20)) { copied++; writeFileAtomic(join(dir, W(fmt("%02d-", copied)) + fileName(f)), b->data(), b->size()); } };
    for (auto& t : plan.targets) { if (t.registry) continue; auto a = attributes(t.path); if (a & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        if (a & FILE_ATTRIBUTE_DIRECTORY) walk(t.path, 2, [&](const std::wstring& f, const WIN32_FIND_DATAW& d) { if (!(d.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) keep(f); }); else keep(t.path); }
    auto text = r.dump(1, ' ', false, json::error_handler_t::replace); o.record = join(dir, L"record.json"); o.recordHash = sha256(text);
    return writeText(o.record, text) && readText(o.record) == text;
}
std::vector<Record> records() {
    std::vector<Record> all; walk(recordRoot(), 1, [&](const std::wstring& p, const WIN32_FIND_DATAW&) {
        if (!ieq(fileName(p), L"record.json")) return; auto j = json::parse(readText(p), nullptr, false); if (!j.is_object()) return;
        try { Record r; r.app = j.value("app", ""); r.time = j.value("time", (i64)0); r.file = U(p); if (j.contains("foreign") && j["foreign"].is_array()) for (auto& f : j["foreign"]) r.foreign.push_back(f.value("file", "")); all.push_back(r); } catch (const std::exception&) {} });
    std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.time > b.time; }); return all;
}

// ---- the two actions ----
Hooks Hooks::real(std::function<void(std::string)> status, std::atomic<bool>& cancel) {
    Hooks h; h.status = std::move(status); h.cancel = &cancel;
    // Through Explorer, so Steam does not inherit administrator rights from the checker.
    h.openSteam = [](const std::wstring& url) { auto ex = windowsDir() + L"\\explorer.exe"; return (INT_PTR)ShellExecuteW(nullptr, L"open", ex.c_str(), url.c_str(), nullptr, SW_SHOWNORMAL) > 32; };
    h.blockedBy = [] { for (auto& p : processes(false)) for (auto n : { L"Gorilla Tag.exe", L"vrserver.exe", L"vrmonitor.exe", L"vrcompositor.exe", L"vrdashboard.exe", L"vrwebhelper.exe", L"vrstartup.exe" }) if (ieq(p.name, n)) return std::string(ieq(n, L"Gorilla Tag.exe") ? "Gorilla Tag" : "SteamVR"); return std::string(); };
    return h;
}
static bool stopped(const Hooks& h) { return h.cancel && *h.cancel; }
static bool anyManifest(App a, const Places& p) { for (auto& l : p.libraries) if (exists(manifestPath(l, a))) return true; return false; }

Outcome deepUninstall(const Plan& plan, const Places& p, const Hooks& h) {
    Outcome o; std::string name = appName(plan.app); if (!plan.problem.empty()) { o.message = plan.problem; return o; }
    if (auto b = h.blockedBy(); !b.empty()) { o.message = "Close " + b + " first, then try again. Nothing was removed."; return o; }
    if (!writeRecord(plan, p, h, o)) { o.message = "The record could not be saved, so nothing was removed."; return o; }
    if (stopped(h)) { o.message = "Cancelled. Nothing was removed."; return o; }
    if (anyManifest(plan.app, p)) {
        h.status("Confirm the uninstall in Steam. If no window opens: right-click " + name + " in your Steam library > Manage > Uninstall");
        if (!h.openSteam(L"steam://uninstall/" + std::to_wstring(appId(plan.app)))) { o.message = "Steam could not be opened. Nothing was removed."; return o; }
        double until = nowSeconds() + h.uninstallWait;
        while (anyManifest(plan.app, p)) { if (stopped(h) || nowSeconds() > until) { o.message = std::string(stopped(h) ? "Cancelled" : "Steam did not uninstall " + name) + ". The leftovers were not touched."; return o; } Sleep(200); }
        Sleep(1500);                                                       // Steam finishes its own clean-up
    }
    if (auto b = h.blockedBy(); !b.empty()) { o.message = "Close " + b + " first, then try again. The leftovers were not touched."; return o; }
    for (auto& t : plan.targets) {
        if (stopped(h)) { o.message = "Cancelled part-way. Run it again to remove the rest."; return o; }
        if (t.inLibrary && anyManifest(plan.app, p)) { o.message = "Steam started installing " + name + " again, so the rest was left alone."; return o; }
        h.status("Removing: " + t.what);
        if (t.registry) { auto e = RegDeleteTreeW(HKEY_CURRENT_USER, t.path.c_str()); if (e == ERROR_SUCCESS) { RegDeleteKeyW(HKEY_CURRENT_USER, t.path.c_str()); o.removed += t.files; } else if (e != ERROR_FILE_NOT_FOUND) o.left.push_back(L"HKCU\\" + t.path); }
        else { auto keep = iends(t.path, L"\\openvrpaths.vrpath") ? keptDrivers(t.path) : std::string(); removeTree(t.path, o.removed, o.bytes, o.left); if (!keep.empty()) writeText(t.path, keep); }
    }
    o.ok = o.left.empty();
    o.message = o.ok ? name + " and its leftovers are gone." : fmt("%s is uninstalled, but %zu files are in use. Restart the PC and run the deep uninstall again. First one: %s", name.c_str(), o.left.size(), U(o.left[0]).c_str());
    return o;
}

/// Lets Steam compare and repair the app's files, and waits until they are right. False when that did not happen in time.
static bool steamCheck(App app, const SteamApp& a, const Places&, const Hooks& h) {
    std::string name = appName(app); if (!h.openSteam(L"steam://validate/" + std::to_wstring(appId(app)))) return false; double until = nowSeconds() + h.installWait;
    while (!stopped(h) && nowSeconds() < until) { h.status("Steam is checking and repairing " + name + ". This can take a few minutes"); for (int i = 0; i < 15 && !stopped(h) && nowSeconds() < until; i++) Sleep(200);
        auto m = parseAppManifest(readText(manifestPath(a.library, app))); if (!m || m->busy) continue; m->steam = a.steam; m->library = a.library; m->dir = a.dir; if (verifyApp(*m).clean()) return true; }
    return false;
}

Outcome repair(const Places& p, const Hooks& h) {
    Outcome o; const std::string name = appName(App::GorillaTag); if (auto b = h.blockedBy(); b == name) { o.message = "Close " + b + " first, then try again."; return o; }
    std::optional<SteamApp> a; for (auto& l : p.libraries) if (auto m = parseAppManifest(readText(manifestPath(l, App::GorillaTag))); m && ieq(W(m->name), folderName(App::GorillaTag))) { m->steam = p.steam; m->library = l; m->dir = l + L"\\steamapps\\common\\" + folderName(App::GorillaTag); a = m; break; }
    if (!a) { o.message = "Gorilla Tag is not installed. Use \"Install a fresh copy\" below."; return o; }
    h.status("Taking the guard out of the game folder"); bool had = guard::present(a->dir); if (!guard::uninstall(a->dir, 5)) { o.message = "The guard's files are still in use. Restart the PC and press Repair again."; return o; }
    // Files the game needs come back from quarantine. Older checkers could move them; this one refuses to.
    int back = 0; if (auto own = steamFiles(*a)) for (auto& q : quarantineList()) { auto f = W(q.original); if (istarts(f, a->dir + L"\\") && !exists(f) && own->count(lower(f.substr(a->dir.size() + 1))) && restoreFile(q.id).empty()) back++; }
    std::string did = had ? "The guard was taken out. " : ""; if (back) did += fmt("%d file(s) were put back from quarantine. ", back);
    h.status("Comparing the game files with Steam's"); auto v = verifyApp(*a, [&](size_t d, size_t n) { h.status(fmt("Comparing the game files with Steam's (%zu of %zu)", d, n)); });
    if (!v.clean()) { if (steamCheck(App::GorillaTag, *a, p, h)) { did += "Steam repaired the game files. "; v = verifyApp(*a); } else { o.message = did + (stopped(h) ? "Stopped waiting; Steam carries on by itself." : v.available ? "Some game files are still damaged. In Steam: right-click Gorilla Tag > Properties > Installed files > Verify." : "Steam is still checking the game: " + v.detail); return o; } }
    for (auto& x : v.extra) o.foreign.push_back(U(x)); o.ok = true;
    o.message = did + fmt("All %zu game files are identical to Steam's. Start Gorilla Tag from Steam to test it.", v.checked) + (o.foreign.empty() ? "" : fmt(" %zu added file(s) are still in the game folder, for example %s.", o.foreign.size(), o.foreign[0].c_str())); return o;
}

Outcome freshInstall(App app, const Places& p, const Hooks& h) {
    Outcome o; std::string name = appName(app); auto number = [](const std::string& t, const char* k) { std::smatch m; std::regex re(std::string("\"") + k + "\"\\s+\"(\\d+)\"", std::regex::icase); return std::regex_search(t, m, re) ? strtoull(m[1].str().c_str(), nullptr, 10) : 0ull; };
    h.status("Choose the drive in the Steam window and press Install. If no window opens, install " + name + " from your Steam library");
    if (!h.openSteam(L"steam://install/" + std::to_wstring(appId(app)))) { o.message = "Steam could not be opened."; return o; }
    double until = nowSeconds() + h.installWait; std::optional<SteamApp> a;
    while (true) {
        auto libs = p.libraries; if (p.userKey == L"Software") libs = steamLibraries();                // a new library may have been added
        for (auto& l : libs) { auto t = readText(manifestPath(l, app)); auto m = parseAppManifest(t); if (!m || !ieq(W(m->name), folderName(app))) continue;
            if (!m->busy) { m->steam = p.steam; m->library = l; m->dir = l + L"\\steamapps\\common\\" + folderName(app); a = m; break; }
            auto all = number(t, "BytesToDownload"), got = number(t, "BytesDownloaded"); h.status(all ? fmt("Steam is downloading %s: %d%%", name.c_str(), (int)(std::min(got, all) * 100 / all)) : "Steam is installing " + name); }
        if (a) break;
        if (stopped(h) || nowSeconds() > until) { o.message = stopped(h) ? "Stopped waiting. Steam carries on with the installation by itself." : "Steam has not finished installing " + name + " yet."; return o; }
        Sleep(400);
    }
    auto v = verifyApp(*a, [&](size_t d, size_t n) { h.status(fmt("Comparing the new files with Steam's (%zu of %zu)", d, n)); });
    if (!v.available) { o.ok = true; o.message = name + " is installed again, but its files could not be compared: " + v.detail; return o; }
    if (!v.clean() && steamCheck(app, *a, p, h)) v = verifyApp(*a);         // a damaged download is repaired right away
    o.ok = v.clean() && v.extra.empty(); for (auto& x : v.extra) o.foreign.push_back(U(x));
    o.message = o.ok ? fmt("%s is freshly installed. All %zu checked files are identical to Steam's.", name.c_str(), v.checked) : fmt("%s is installed again, but %zu files are changed or missing and %zu do not belong to it.", name.c_str(), v.modified.size() + v.missing.size(), v.extra.size());
    return o;
}
}
