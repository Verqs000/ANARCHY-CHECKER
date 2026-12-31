#include "analyze.h"
#include "pe.h"
#include "cheats.h"
#include <algorithm>
#include <cmath>
#include <functional>
namespace anarchy {
std::string FileRisk::summary() const { auto l = [](const std::vector<std::string>& v) { std::string s; for (auto& x : v) s += (s.empty() ? "" : ", ") + x; return s; }; std::string s; if (!can.empty()) s = "can " + l(can); if (!aimedAt.empty()) s += (s.empty() ? "" : "; ") + ("mentions " + l(aimedAt)); if (packed) s += (s.empty() ? "" : "; ") + std::string("its code is packed or encrypted"); if (!known.empty()) s = "is the known cheat " + known + (s.empty() ? "" : "; it " + s); if (!builtWith.empty()) s += "; " + builtWith + " brings these abilities along"; return s; }
static double entropy(const u8* p, size_t n) { if (!n) return 0; size_t c[256]{}; for (size_t i = 0; i < n; i++) c[p[i]]++; double e = 0; for (auto x : c) if (x) { double q = (double)x / n; e -= q * log2(q); } return e; }
FileRisk analyzeBytes(const Bytes& f) {
    FileRisk r; auto pe = Pe::parse(f.data(), f.size()); if (!pe) return r; r.parsed = true; r.managed = pe->managed;
    // One normalised copy: zero bytes removed (UTF-16 becomes ASCII) and lower-cased, so each pattern is searched once.
    std::string t; t.reserve(f.size()); for (u8 b : f) if (b) t += (b >= 'A' && b <= 'Z') ? char(b + 32) : char(b);
    auto has = [&](const char* s) { std::string n = s; return std::search(t.begin(), t.end(), std::boyer_moore_horspool_searcher(n.begin(), n.end())) != t.end(); };
    std::set<std::string> imp; for (auto& i : imports(f, *pe)) { imp.insert(lower(i.name)); if (i.dll == "ntoskrnl.exe" || i.dll == "fltmgr.sys" || i.dll == "hal.dll") r.driver = true; }
    auto api = [&](const char* s) { return imp.count(s) || has(s); };
    bool open = api("openprocess") || api("ntopenprocess") || api("zwopenprocess"), write = api("writeprocessmemory") || api("ntwritevirtualmemory") || api("zwwritevirtualmemory"), rd_ = api("readprocessmemory") || api("ntreadvirtualmemory");
    bool thread = api("createremotethread") || api("ntcreatethreadex") || api("rtlcreateuserthread") || api("queueuserapc") || api("setthreadcontext") || api("setwindowshookex"), alloc = api("virtualallocex") || api("ntallocatevirtualmemory") || api("ntmapviewofsection");
    if (write && (open || alloc)) r.can.push_back("write into other programs"); if (thread && (open || write)) r.can.push_back("start code inside other programs"); if (rd_ && open) { r.can.push_back("read other programs' memory"); r.reads = true; }
    r.injects = write && thread && (open || alloc);
    bool svc = (api("createservice") && api("startservice")) || api("ntloaddriver") || api("zwloaddriver"); bool vuln = has("\\\\.\\nal") || has("iqvw64e") || has("\\\\.\\gdrv") || has("rtcore64") || has("capcom.sys") || has("\\device\\physicalmemory") || has("dbutil_2_3") || has("piddbcachetable") || has("mmunloadeddrivers");
    if (vuln) { r.can.push_back("reach the Windows kernel through a vulnerable driver"); r.loadsDrivers = true; } else if (svc && has(".sys")) { r.can.push_back("load drivers"); r.loadsDrivers = true; }
    if (r.driver && (api("mmcopyvirtualmemory") || api("kestackattachprocess") || api("mmmapiospace")) && (api("pslookupprocessbyprocessid") || api("zwquerysysteminformation"))) r.can.push_back("read or write any program from a driver");
    if (has("gorilla tag") || has("gorillalocomotion") || has("gorillatagger") || has("gtplayer") || has("gorillanot")) r.aimedAt.push_back("Gorilla Tag");
    if (has("mono_runtime_invoke") && has("mono_image_open_from_data")) { r.aimedAt.push_back("loading code into Unity games"); if (write || thread) r.injects = true; }
    if ((has("vrserver.exe") || has("vrserver")) && (has("trackeddeviceposeupdated") || has("ivrserverdriverhost") || write || thread)) r.aimedAt.push_back("SteamVR tracking");
    if (has("minhook") || has("mh_createhook") || has("detourtransactionbegin")) r.can.push_back("hook functions");
    for (auto& s : pe->sections) if (s.exec() && s.rawSize > 0x4000 && (u64)s.raw + s.rawSize <= f.size() && entropy(f.data() + s.raw, s.rawSize) > 7.3) r.packed = true;
    for (auto& s : pe->sections) { auto n = lower(s.name); if (n == ".vmp0" || n == ".vmp1" || n == ".themida" || n == ".winlice" || n == "upx1" || n == ".enigma1") r.packed = true; }
    bool aimed = !r.aimedAt.empty(); if (r.injects) r.weight = .45; if (vuln) r.weight = std::max(r.weight, .6); if (r.loadsDrivers) r.weight = std::max(r.weight, .3); if (r.injects && aimed) r.weight = .85; else if (vuln && aimed) r.weight = .9; else if (aimed) r.weight = std::max(r.weight, .35); if (r.packed) r.weight = std::min(.95, r.weight + .1);
    // Chromium's crash reporter and Go's Windows library contain these functions in every program that uses them.
    if (r.weight >= .25 && !aimed && !vuln && !r.packed && !r.driver && f.size() > 400000) { if (has("crashpad")) r.builtWith = "the Chromium crash reporter"; else if (has("go build id") || has("go.buildinfo")) r.builtWith = "the Go language"; else if (has("mozglue.dll")) r.builtWith = "the Firefox engine"; if (!r.builtWith.empty()) r.weight = .2; }
    if (auto k = knownCheat(f); !k.name.empty()) { r.known = k.name + (k.exact ? "" : " (the same build marks, changed content)"); r.weight = .95; }
    return r;
}
FileRisk analyzeFile(const std::wstring& p) { static std::mutex m; static std::map<std::wstring, FileRisk> cache; WIN32_FILE_ATTRIBUTE_DATA d{}; if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) return {}; auto k = lower(p) + std::to_wstring(ft64(d.ftLastWriteTime)) + L"|" + std::to_wstring(d.nFileSizeLow); { std::lock_guard l(m); if (auto i = cache.find(k); i != cache.end()) return i->second; }
    auto b = readFile(p, 200u << 20); FileRisk r; if (b) r = analyzeBytes(*b); std::lock_guard l(m); cache[k] = r; return r; }
}
