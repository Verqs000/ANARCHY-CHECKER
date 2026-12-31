#include "modules.h"
#include "../core/analyze.h"
#include "../core/live.h"
#include "../core/policy.h"
#include "../core/vrclient.h"
namespace anarchy {
using json = nlohmann::json;
/// Corrects the settings file while SteamVR is closed. Returns what was changed.
std::vector<VrFix> fixVrSettingsFile(const std::wstring& file, const Gpu& gpu, std::string& error) {
    auto j = json::parse(readText(file), nullptr, false, true); if (!j.is_object()) { error = "SteamVR's settings file cannot be read"; return {}; } auto r = checkVrSettings(j, gpu); if (r.fixes.empty()) return {};
    CopyFileW(file.c_str(), join(dataDir(), L"steamvr.vrsettings.before").c_str(), FALSE); applyVrFixes(j, r.fixes); if (!writeText(file, j.dump(3))) { error = "SteamVR's settings file cannot be written"; return {}; } return r.fixes;
}
namespace {
struct SteamVrGuard : Module {
    SteamVrGuard() : Module("steamvr-guard", "SteamVR Settings and Drivers", "Holds SteamVR to the league's settings, puts back anything that is changed, and checks every tracking driver.", 2) {}
    Gpu gpu; Verification vr; bool verified = false; std::map<std::string, int> tries; double nextDrivers = 0; std::set<std::wstring> seen; u64 lastWrite = 0; double lastHz = 0; int drivers = 0; std::string rules;
    void attach(Engine& e, Session&) override { gpu = installedGpu(); tries.clear(); seen.clear(); nextDrivers = 0; lastWrite = 0; fewSince = 0; drivers = 0; rules = "Settings follow the league rules"; if (!verified) if (auto a = findApp(policy::kSteamVrAppId)) { vr = verifyApp(*a); verified = true; if (!vr.available) e.info(name, "steamvr-files", "SteamVR's own files could not be compared with Steam: " + vr.detail);
            for (auto& m : vr.modified) if (loadsCode(m)) { auto p = join(a->dir, m); if (!e.trust.evaluate(p).trusted()) e.report({ name, "steamvr-file-changed", "file:" + U(lower(p)), "SteamVR's file " + U(m) + " is not the one Steam shipped", .85, false, { {"path", U(p)} }, p, {} }); } } }
    void settings(Engine& e) {
        auto f = vrSettingsFile(); WIN32_FILE_ATTRIBUTE_DATA d{}; if (f.empty() || !GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &d)) { rules = "SteamVR's settings were not found"; return; } bool running = processRunning(L"vrserver.exe"); double hz = 0; if (live().vr) { std::lock_guard l(live().m); hz = live().hz; } if (ft64(d.ftLastWriteTime) == lastWrite && hz == lastHz && tries.empty()) return; lastWrite = ft64(d.ftLastWriteTime); lastHz = hz;
        auto j = json::parse(readText(f), nullptr, false, true); if (!j.is_object()) return; { std::lock_guard l(live().m); live().shown = shownRate(j, hz); } auto r = checkVrSettings(j, gpu, hz); if (r.fixes.empty()) { tries.clear(); rules = "Settings follow the league rules" + (r.notes.empty() ? "" : " · " + r.notes[0]); return; }
        if (!running) { std::string err; for (auto& x : fixVrSettingsFile(f, gpu, err)) { live().settingsReverted++; e.info(name, "setting-reverted", "Put back: " + x.rule, { {"setting", x.section + "." + x.key}, {"was", x.now} }); } if (!err.empty()) rules = err; return; }
        for (auto& x : r.fixes) { auto id = x.section + "." + x.key; int n = ++tries[id]; if (n == 1 || n % 5 == 0) { bool ok = VrClient::get().set(x); if (n == 1) { if (ok) live().settingsReverted++; e.report({ name, "setting-reverted", "vrsetting:" + id, (ok ? "Changed during the session and put back: " : "Changed during the session: ") + x.rule, .1, false, { {"setting", id}, {"was", x.now} }, {}, {} }); } }
            if (n == 10) e.report({ name, "setting-forced", "vrsetting:" + id, "A SteamVR setting keeps breaking the rules after being put back: " + x.rule, .5, false, { {"setting", id}, {"value", x.now} }, {}, {} }); }
        rules = fmt("%zu setting(s) being put back", r.fixes.size());
    }
    double fewSince = 0;                                                       // SteamVR needs a moment to find the base stations
    void driver(Engine& e, const std::wstring& dir, bool external) {
        std::wstring n = fileName(dir), bin = dir + L"\\bin\\win64"; if (!isDir(bin)) return; drivers++; walk(bin, 1, [&](const std::wstring& p, const WIN32_FIND_DATAW&) {
            if (extension(p) != L".dll" || !seen.insert(lower(p)).second) return; auto v = e.trust.evaluate(p); if (v.trusted()) return; bool main = istarts(fileName(p), L"driver_"); auto lp = lower(p);
            if (!external && vr.available) { bool listed = vr.reference.count(lp), same = listed && vr.reference[lp] == v.sha256; if (same) return; if (!listed && v.kind == Trust::SignedOther) { e.info(name, "signed-driver", "Tracking driver file " + U(fileName(p)) + " is signed by " + v.publisher, { {"path", U(p)} }); return; } e.report({ name, listed ? "driver-changed" : "driver-added", "file:" + U(lp), "SteamVR's own driver folder contains a file Valve did not ship: " + U(fileName(p)), main ? .85 : .6, false, { {"path", U(p)}, {"trust", v.detail} }, p, {} }); return; }
            if (v.kind == Trust::SignedOther) { e.info(name, "signed-driver", "Tracking driver file " + U(fileName(p)) + " is signed by " + v.publisher, { {"path", U(p)} }); return; }
            auto risk = analyzeFile(p); e.report({ name, "unknown-driver", "file:" + U(lp), "The driver '" + U(n) + "' is registered with SteamVR and nobody trusted made it. Drivers decide where the hands and head are", main ? .5 : .1, false, { {"path", U(p)}, {"analysis", risk.summary()} }, p, {} }); });
    }
    void tick(Engine& e, Session&) override {
        settings(e); if (nowSeconds() > nextDrivers) { nextDrivers = nowSeconds() + 30; drivers = 0; auto rt = vrRuntimeDir(); if (!rt.empty()) walk(rt + L"\\drivers", 0, [&](const std::wstring& p, const WIN32_FIND_DATAW& d) { if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) driver(e, p, false); }); for (auto& x : vrExternalDrivers()) driver(e, x, true); }
        int bs = live().baseStations; if (bs < 0 || bs >= policy::kMinBaseStations) fewSince = 0; else if (!fewSince) fewSince = nowSeconds(); else if (nowSeconds() - fewSince > 60) e.report({ name, "base-stations", "vr:base-stations", fmt("Only %d base station is tracking; the rules ask for at least %d", bs, policy::kMinBaseStations), .2, false, {}, {}, {} });
        e.detail(*this, rules + fmt(" · %d drivers checked", drivers) + (bs >= 0 ? fmt(" · %d base stations", bs) : ""));
    }
};
struct TrackingGuard : Module {
    TrackingGuard() : Module("tracking-guard", "Tracking and Play Space", "Reads the real headset and controllers 90 times a second, puts a moved play space back, and looks for reach, speed and micro-disconnect cheats.", 1) {}
    std::thread th; std::atomic<bool> run{ false }; std::atomic<double> hz{ 72 }; std::wstring dll; std::vector<Finding> found; std::vector<std::string> notes; std::mutex m; double nextDev = 0; int samples = 0; std::set<std::string> known;
    void attach(Engine&, Session& s) override { dll.clear(); for (auto& i : { L"Gorilla Tag_Data\\Plugins\\x86_64\\openvr_api.dll", L"Gorilla Tag_Data\\Plugins\\openvr_api.dll" }) if (auto p = join(s.app.dir, i); exists(p)) dll = p; if (dll.empty()) if (auto rt = vrRuntimeDir(); !rt.empty()) dll = rt + L"\\bin\\win64\\openvr_api.dll"; samples = 0; known.clear(); found.clear(); nextDev = 0; }
    void loop() {
        SpaceGuard space; Pose head, hand[2]; float m0[3][4]; double nextOrigin = 0; float good[3][4]{}; HANDLE tm = CreateWaitableTimerExW(nullptr, nullptr, 2 /*high resolution*/, TIMER_ALL_ACCESS); LARGE_INTEGER due; due.QuadPart = -110000;
        while (run) { if (tm && SetWaitableTimer(tm, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(tm, 50); else Sleep(11); double t = nowSeconds(); if (!VrClient::get().poses(head, hand)) { Sleep(200); continue; } samples++;
            { std::lock_guard l(live().m); auto f = live().track.add(t, head, hand); live().preds.real(t, head, hand); double shown = live().shown > 0 ? std::min<double>(live().shown, hz) : hz.load(); auto pf = live().preds.check(t, shown); f.insert(f.end(), pf.begin(), pf.end()); if (!f.empty()) { std::lock_guard k(m); found.insert(found.end(), f.begin(), f.end()); } }
            if (t > nextOrigin && VrClient::get().origin(m0)) { nextOrigin = t + .1; auto o = space.add(t, { m0[0][3], m0[1][3], m0[2][3] }, atan2(m0[0][2], m0[0][0])); 
                if (o.restore) { bool ok = VrClient::get().restoreOrigin(good); live().spaceRestored++; std::lock_guard k(m); found.push_back({ space.restored >= 3 ? "play-space-abuse" : "play-space-moved", "vr:playspace", (ok ? "Play space put back: " : "Play space could not be put back: ") + o.why, space.restored >= 3 ? .75 : .35, { {"times", std::to_string(space.restored)} } }); }
                else if (space.settled()) memcpy(good, m0, sizeof good); } }
        if (tm) CloseHandle(tm);
    }
    void tick(Engine& e, Session&) override {
        auto& c = VrClient::get(); if (!c.connected()) { if (!c.connect(dll, e.trust)) { live().vr = false; e.detail(*this, "Waiting for SteamVR: " + c.error()); return; } live().vr = true; if (!th.joinable()) { run = true; th = std::thread([this] { loop(); }); } }
        if (!processRunning(L"vrserver.exe")) { stop(); return; } std::vector<Finding> f; { std::lock_guard l(m); f.swap(found); } for (auto& x : f) e.report({ name, x.kind, x.subject, x.text, x.weight, false, x.evidence, {}, {} });
        if (nowSeconds() > nextDev) { nextDev = nowSeconds() + 10; int bs = 0; bool lh = false; std::set<std::string> serials; for (auto& d : c.devices()) { if (d.cls == 1) { lh = lower(d.system) == "lighthouse"; std::lock_guard l(live().m); live().headset = d.maker + " " + d.model; } if (d.cls == 4) bs++; auto id = d.system + "/" + d.serial;
                if (d.cls <= 2 && !d.serial.empty() && !serials.insert(id).second) e.report({ name, "duplicate-device", "vr:devices", "Two tracked devices claim to be the same one: " + d.model, .6, false, { {"serial", d.serial} }, {}, {} });
                if (d.cls <= 3 && known.insert(id).second) e.info(name, "device", d.model + " tracked by " + d.system); } if (auto r = c.refreshRate(); r > 30) { hz = r; std::lock_guard l(live().m); live().hz = r; } live().baseStations = lh ? bs : -1; }
        double r, sp, ga, tr, limitHz = hz; int p; { std::lock_guard l(live().m); if (live().shown > 0) limitHz = std::min(limitHz, live().shown); r = live().track.peakReach; sp = live().track.peakSpeed; p = live().track.pops; auto& q = live().preds; ga = std::fmax(q.gameLead[0], q.gameLead[1]); tr = std::fmax(q.trackLead[0], q.trackLead[1]); } auto ms = [](double v) { return std::isnan(v) ? std::string("measuring") : fmt("%.0f ms", v * 1000); }; e.detail(*this, fmt("%d samples · furthest reach %.2f m · fastest hand %.1f m/s · %d pops · play space put back %d times · prediction: tracking %s, game %s (limit %s)", samples, r, sp, p, (int)live().spaceRestored, ms(tr).c_str(), ms(ga).c_str(), ms(PredMeter::allowedGameLead(limitHz)).c_str()));
    }
    void stop() { run = false; if (th.joinable()) th.join(); VrClient::get().close(); live().vr = false; }
    void detach(Engine&, Session&) override { stop(); }
};
}
std::unique_ptr<Module> makeSteamVrGuard() { return std::make_unique<SteamVrGuard>(); } std::unique_ptr<Module> makeTrackingGuard() { return std::make_unique<TrackingGuard>(); }
}
