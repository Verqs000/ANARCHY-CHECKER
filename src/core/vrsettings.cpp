#include "vrsettings.h"
#include "policy.h"
#include "steam.h"
#include <dxgi.h>
#include <regex>
#include <cmath>
namespace anarchy {
using json = nlohmann::json;
Gpu classifyGpu(const std::string& raw) {
    Gpu g; g.name = raw; std::string s = raw; for (auto& c : s) c = (char)toupper((unsigned char)c); std::smatch m; bool laptop = s.find("LAPTOP") != std::string::npos || s.find("MAX-Q") != std::string::npos || s.find("MOBILE") != std::string::npos;
    if (std::regex_search(s, m, std::regex("\\b(RTX|GTX)\\s*(\\d{3,4})\\s*(TI SUPER|TI|SUPER)?"))) {
        bool rtx = m[1] == "RTX"; int n = std::stoi(m[2]); std::string x = m[3]; int gen = n / 100, k = n % 100;
        if (!rtx) { if (n < 1000) g.tier = n >= 980 && x == "TI" ? 1 : 0; else if (gen == 16) g.tier = k >= 60 && !x.empty() ? 1 : 0; else g.tier = n == 1080 && x == "TI" ? 2 : k >= 70 ? 1 : 0; }
        else if (n >= 2000) { if (gen == 20) g.tier = k >= 80 || (k == 70 && !x.empty()) ? 2 : 1; else g.tier = gen == 50 || k >= 60 ? 2 : 1; }
        static const std::map<std::string, int> w{ {"1650",75},{"1650 SUPER",100},{"1660",120},{"1660 SUPER",125},{"1660 TI",120},{"1060",120},{"1070",150},{"1070 TI",180},{"1080",180},{"1080 TI",250},{"980 TI",250},{"2060",160},{"2060 SUPER",175},{"2070",175},{"2070 SUPER",215},{"2080",215},{"2080 SUPER",250},{"2080 TI",250},
            {"3050",130},{"3060",170},{"3060 TI",200},{"3070",220},{"3070 TI",290},{"3080",320},{"3080 TI",350},{"3090",350},{"3090 TI",450},{"4060",115},{"4060 TI",160},{"4070",200},{"4070 SUPER",220},{"4070 TI",285},{"4070 TI SUPER",285},{"4080",320},{"4080 SUPER",320},{"4090",450},{"5050",130},{"5060",145},{"5060 TI",180},{"5070",250},{"5070 TI",300},{"5080",360},{"5090",575} };
        if (auto i = w.find(m[2].str() + (x.empty() ? "" : " " + x)); i != w.end() && !laptop) g.watts = i->second;
    } else if (std::regex_search(s, m, std::regex("\\bRX\\s*(VEGA\\s*)?(\\d{2,4})\\s*(XTX|XT|GRE)?"))) {
        int n = std::stoi(m[2]); std::string x = m[3]; if (m[1].matched || n < 100) g.tier = 1; else if (n < 5000) g.tier = 0; else { int k = n % 1000; g.tier = k < 600 ? 0 : n < 5700 ? 1 : 2; }
        static const std::map<std::string, int> w{ {"5600 XT",150},{"5700",180},{"5700 XT",225},{"6600",132},{"6600 XT",160},{"6650 XT",180},{"6700",175},{"6700 XT",230},{"6750 XT",250},{"6800",250},{"6800 XT",300},{"6900 XT",300},{"6950 XT",335},{"7600",165},{"7600 XT",190},{"7700 XT",245},{"7800 XT",263},{"7900 GRE",260},{"7900 XT",315},{"7900 XTX",355},{"9070",220},{"9070 XT",304} };
        if (auto i = w.find(m[2].str() + (x.empty() ? "" : " " + x)); i != w.end() && !laptop) g.watts = i->second;
    } else if (std::regex_search(s, m, std::regex("\\bARC.*\\b([AB])(\\d{3})\\b"))) { int n = std::stoi(m[2]); g.tier = m[1] == "B" ? 2 : n >= 750 ? 2 : n >= 580 ? 1 : 0; static const std::map<int, int> w{ {750,225},{770,225},{570,150} }; if (auto i = w.find(n); i != w.end()) g.watts = i->second; }
    return g;
}
Gpu installedGpu() {
    using F = HRESULT(WINAPI*)(REFIID, void**); static HMODULE d = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); auto f = (F)(void*)GetProcAddress(d, "CreateDXGIFactory1"); IDXGIFactory1* fac = nullptr; Gpu best; const GUID iid{ 0x770aae78, 0xf26f, 0x4dba, { 0xa8, 0x29, 0x25, 0x3c, 0x83, 0xd1, 0xb3, 0x87 } };
    if (!f || f(iid, (void**)&fac) < 0) return best; IDXGIAdapter1* a = nullptr; for (UINT i = 0; fac->EnumAdapters1(i, &a) >= 0; i++) { DXGI_ADAPTER_DESC1 ds; if (a->GetDesc1(&ds) >= 0 && !(ds.Flags & 2)) { auto g = classifyGpu(U(ds.Description)); if (best.name.empty() || g.tier > best.tier) best = g; } a->Release(); } fac->Release(); return best;
}
static const json* child(const json& o, const char* k) { if (!o.is_object()) return nullptr; auto i = o.find(k); if (i != o.end()) return &*i; for (auto& [n, v] : o.items()) if (lower(n) == lower(std::string(k))) return &v; return nullptr; }
static std::optional<double> num(const json* o, const char* k) { auto v = o ? child(*o, k) : nullptr; if (!v) return {}; if (v->is_number()) return v->get<double>(); if (v->is_boolean()) return v->get<bool>() ? 1 : 0; if (v->is_string()) { auto s = v->get<std::string>(); char* e; double d = strtod(s.c_str(), &e); if (e != s.c_str()) return d; if (lower(s) == "true") return 1; if (lower(s) == "false") return 0; } return {}; }
static std::string text(const json* o, const char* k) { auto v = o ? child(*o, k) : nullptr; return v && v->is_string() ? v->get<std::string>() : std::string(); }
static bool near_(double a, double b, double t = .6) { return std::fabs(a - b) <= t; }
double shownRate(const json& s, double headsetHz) {
    double hz = headsetHz > 0 ? headsetHz : num(child(s, "steamvr"), "preferredRefreshRate").value_or(0); auto app = child(s, "steam.app.1533390"); int t = app ? (int)num(app, "framesToThrottle").value_or(0) : 0; return hz > 0 && t > 0 && t < 5 ? hz / (t + 1) : hz;
}
VrRules checkVrSettings(const json& s, const Gpu& gpuIn, double headsetHz) {
    VrRules r; auto vr = child(s, "steamvr"), app = child(s, "steam.app.1533390"), last = child(s, "LastKnown"), lh = child(s, "driver_lighthouse"); Gpu gpu = gpuIn; if (gpu.tier < 0) if (auto g = child(s, "GpuSpeed")) { auto n = text(g, "gpuSpeedVendor"); if (!n.empty()) gpu = classifyGpu(n); }
    auto hmd = lower(text(last, "HMDManufacturer") + " " + text(last, "HMDModel")); bool index = hmd.find("valve") != std::string::npos || hmd.find("index") != std::string::npos; const char* A = "steam.app.1533390";
    auto set = [&](const char* sec, const char* k, double now, json want, const char* rule) { r.fixes.push_back({ sec, k, fnum(now), rule, std::move(want), false }); }; auto def = [&](const char* sec, const char* k, std::string now, const char* rule) { r.fixes.push_back({ sec, k, std::move(now), rule, nullptr, true }); };
    if (gpu.tier == 0) r.blockers.push_back("This graphics card (" + gpu.name + ") is below the GTX 1660 Super minimum for SteamVR comp"); else if (gpu.tier < 0) r.notes.push_back("Graphics card not recognised (" + (gpu.name.empty() ? std::string("no name") : gpu.name) + "): the card-specific rules were skipped");
    double hz = headsetHz; if (auto v = num(vr, "preferredRefreshRate"); v && *v > 0) { hz = *v; bool ok = false; for (double x : policy::kRefreshRates) ok |= near_(*v, x, 1.0); if (!ok) { set("steamvr", "preferredRefreshRate", *v, index || *v > 120 ? 144 : 90, "Refresh rate must be 80, 90 or 144 Hz (72 by halving 144)"); hz = index || *v > 120 ? 144 : 90; } }
    if (auto v = num(vr, "motionSmoothing"); v && *v != 0 && *v != 1) def("steamvr", "motionSmoothing", fnum(*v), "Motion Smoothing must be On or Off");
    if (num(vr, "supersampleManualOverride").value_or(0) != 0) if (auto v = num(vr, "supersampleScale")) { double pct = *v <= 10 ? *v * 100 : *v; if (pct < 99.9 || pct > 150.1) set("steamvr", "supersampleScale", *v, (pct < 100 ? 100. : 150.) / (*v <= 10 ? 100. : 1.), "Custom resolution must be 100% to 150%"); }
    for (auto k : { "supersampleFiltering", "supersampleFilterQuality", "supersampleFilteringQuality" }) if (auto v = num(vr, k)) { if (*v < 0 || *v > 3) def("steamvr", k, fnum(*v), "Advanced Supersample Filtering must be Auto, Low, Medium or High"); else if (*v == 3 && gpu.tier == 1) set("steamvr", k, *v, 2, "High filtering needs an RTX 3060 class card"); }
    if (gpu.watts && gpu.watts != policy::kGpuWattLine) { bool on = num(vr, "hdcp14legacyCompatibility").value_or(0) != 0, need = gpu.watts < policy::kGpuWattLine; if (on != need) set("steamvr", "hdcp14legacyCompatibility", on, need, need ? "HDCP 1.4 Legacy Compatibility must be On for cards under 170 W" : "HDCP 1.4 Legacy Compatibility must be Off for cards over 170 W"); }
    if (auto v = num(vr, "displayPortTrainingMode"); v && *v != 0 && *v != 2) set("steamvr", "displayPortTrainingMode", *v, 0, "DisplayPort Training Mode must be Auto or Compatibility Mode B");
    if (lh && num(lh, "indexHmdColumnCorrection").value_or(1) != 0) for (auto& [k, v] : lh->items()) if (lower(k).rfind("indexhmdcolumnoffset", 0) == 0 && v.is_number() && std::fabs(v.get<double>()) > 1e-4) def("driver_lighthouse", k.c_str(), fnum(v.get<double>()), "Index Display Column Correction must be Auto (0,0) or Off");
    const char* kPred = "Additional Predictions must be 0 (one is normal at 72 Hz)"; double shown = shownRate(s, headsetHz); bool said = false;
    auto fine = [&](double p) { if (p == 0 || (p == 1 && policy::allowedPredictions(shown))) return true; if (p == 1 && shown <= 0) { if (!said) r.notes.push_back("One additional prediction is set. That is only normal at 72 Hz, which is checked as soon as the headset is on"); said = true; return true; } return false; };
    if (app) {
        if (auto v = num(app, "motionSmoothingOverride"); v && (*v < 0 || *v > 2)) def(A, "motionSmoothingOverride", fnum(*v), "Motion Smoothing must be Use Global Setting, Off or On");
        if (auto v = num(app, "resolutionScale"); v && !near_(*v, 100, .01)) set(A, "resolutionScale", *v, 100, "Gorilla Tag's own resolution must be exactly 100%");
        for (auto k : { "fovScale", "fovScaleInner", "fovScaleUpper", "fovScaleLower" }) if (auto v = num(app, k); v && *v > policy::kFovMax + .01) set(A, k, *v, 100, "FOV must be 100% or lower");
        if (auto v = num(app, "worldScale"); v && !near_(*v, 1, .001) && !near_(*v, 100, .01)) def(A, "worldScale", fnum(*v), "Override World Scale must be off");
        if (num(app, "disableAsync").value_or(0) != 0) set(A, "disableAsync", 1, false, "Legacy Reprojection Mode must be off");
        if (auto t = num(app, "framesToThrottle").value_or(0); t > 0) if (!(index && near_(hz, 144, 1) && t == 1)) set(A, "framesToThrottle", t, 0, "Fixed throttling is only allowed on a Valve Index at 144 Hz, locked to 72");
        if (auto p = num(app, "additionalFramesToPredict").value_or(0); !fine(p)) set(A, "additionalFramesToPredict", p, 0, kPred);
    }
    if (vr && vr->is_object()) for (auto& [k, v] : vr->items()) if (lower(k).find("framestopredict") != std::string::npos && v.is_number() && !fine(v.get<double>())) def("steamvr", k.c_str(), fnum(v.get<double>()), kPred);
    if (auto v = num(vr, "ipdOffset"); v && std::fabs(*v) > 1e-4) set("steamvr", "ipdOffset", *v, 0.0, "The eye-distance offset must be 0: it changes how big the world looks");
    if (auto t = child(s, "TrackingOverrides"); t && t->is_object()) for (auto& [k, v] : t->items()) if (v.is_string() && (v.get<std::string>().find("/user/head") != std::string::npos || v.get<std::string>().find("/user/hand") != std::string::npos)) def("TrackingOverrides", k.c_str(), v.get<std::string>(), "Another device may not replace the tracking of the headset or a controller");
    if (auto d = child(s, "driver_null"); d && num(d, "enable").value_or(0) != 0) set("driver_null", "enable", 1, false, "The fake-headset driver must be off");
    if (!text(vr, "forcedDriver").empty()) def("steamvr", "forcedDriver", text(vr, "forcedDriver"), "SteamVR must pick the headset driver itself"); return r;
}
void applyVrFixes(json& s, const std::vector<VrFix>& fx) { for (auto& f : fx) { if (f.remove) { if (s.contains(f.section) && s[f.section].is_object()) s[f.section].erase(f.key); } else s[f.section][f.key] = f.want; } }
static json paths() { return json::parse(readText(join(env(L"LOCALAPPDATA"), L"openvr\\openvrpaths.vrpath"), 1 << 20), nullptr, false, true); }
static std::vector<std::wstring> list(const char* k) { std::vector<std::wstring> r; auto j = paths(); if (j.is_object() && j.contains(k) && j[k].is_array()) for (auto& x : j[k]) if (x.is_string()) r.push_back(W(x.get<std::string>())); return r; }
std::wstring vrSettingsFile() { for (auto& d : list("config")) if (auto p = join(d, L"steamvr.vrsettings"); exists(p)) return p; if (auto s = steamPath()) if (auto p = *s + L"\\config\\steamvr.vrsettings"; exists(p)) return p; return {}; }
std::wstring vrRuntimeDir() { if (auto a = findApp(policy::kSteamVrAppId)) return a->dir; for (auto& d : list("runtime")) if (isDir(d)) return d; return {}; }
std::vector<std::wstring> vrExternalDrivers() { return list("external_drivers"); }
}
