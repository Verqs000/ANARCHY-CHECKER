#include "modules.h"
#include "../core/kernel.h"
#include "../core/pe.h"
#include "../core/cheats.h"
#include <algorithm>
#include <dwmapi.h>
namespace anarchy {
namespace {
struct SystemGuard : Module {
    SystemGuard() : Module("system-guard", "Programs, Overlays and Drivers", "Judges every running program and driver by what it can do, looks for disguised processes, hidden kernel code and see-through overlays.", 3) {}
    std::set<std::pair<u32, std::wstring>> seen; std::set<std::wstring> drivers, services; double nextK = 0; int judged = 0, risky = 0, mods = 0; bool first = true; std::map<u64, int> stray; std::string kernelNote; double nextFull = 0;
    void attach(Engine&, Session&) override { seen.clear(); drivers.clear(); services.clear(); nextK = 0; judged = risky = 0; first = true; stray.clear(); }
    void program(Engine& e, const ProcInfo& p, const std::map<u32, std::wstring>& names) {
        if (p.path.empty()) return; auto v = e.trust.evaluate(p.path); judged++; auto n = U(p.name), sub = "program:" + U(lower(p.path)); Evidence ev{ {"path", U(p.path)}, {"pid", std::to_string(p.pid)}, {"trust", v.detail}, {"sha256", v.sha256} };
        static const std::set<std::wstring> sys{ L"svchost.exe", L"lsass.exe", L"csrss.exe", L"services.exe", L"winlogon.exe", L"wininit.exe", L"smss.exe", L"dwm.exe", L"conhost.exe", L"dllhost.exe", L"runtimebroker.exe", L"taskhostw.exe", L"sihost.exe", L"fontdrvhost.exe", L"spoolsv.exe", L"rundll32.exe", L"explorer.exe" };
        if (sys.count(lower(p.name))) { if (!istarts(p.path, windowsDir() + L"\\")) { e.report({ name, "fake-system-program", sub, n + " pretends to be part of Windows but runs from another folder", .85, false, ev, p.path, {} }); return; }
            if (ieq(p.name, L"svchost.exe")) { auto i = names.find(p.parent); if (i != names.end() && !ieq(i->second, L"services.exe") && !ieq(i->second, L"MsMpEng.exe") && !ieq(i->second, L"svchost.exe")) { ev["parent"] = U(i->second); e.report({ name, "disguised-process", fmt("process:%u", p.pid), "A Windows service host was started by " + U(i->second) + ", not by Windows", .6, false, ev, {}, {} }); } } }
        if (v.kind == Trust::System || v.kind == Trust::Publisher) { hollow(e, p, ev); if (v.kind == Trust::System || !v.publisher.empty()) return; } if (v.trusted()) return;
        if (v.fakeSignature) e.report({ name, "fake-signature", sub, n + " is running with a fake signature: it is " + v.detail, .8, false, ev, p.path, {} });
        auto r = analyzeFile(p.path); if (!r.parsed) return; ev["analysis"] = r.summary(); bool sgn = v.kind == Trust::SignedOther; double w = r.weight * (sgn ? .4 : 1); if (!sgn && isUserWritableLocation(p.path) && w >= .3) w = std::min(.9, w + .1); if (!r.known.empty()) w = r.weight; if (w < .3) return; risky++;
        e.report({ name, r.aimedAt.empty() ? "injection-tool" : "tool-aimed-at-game", sub, n + " is running and " + (r.known.empty() ? "" : "it ") + r.summary(), w, false, ev, p.path, {} });
    }
    // "Hollowing": a real Windows program is started and its contents replaced. The header in memory then differs from the file.
    void hollow(Engine& e, const ProcInfo& p, Evidence& ev) {
        Handle h(OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, p.pid)); if (!h) return; BOOL wow = FALSE; IsWow64Process(h, &wow); if (wow) return; using Q = LONG(NTAPI*)(HANDLE, int, void*, ULONG, ULONG*); static Q q = ntdll<Q>("NtQueryInformationProcess"); u64 bi[6]{}; if (q(h, 0, bi, sizeof bi, nullptr) < 0) return; u64 base = 0; if (readMem(h, bi[1] + 0x10, &base, 8) != 8 || !base) return;
        MEMORY_BASIC_INFORMATION m{}; VirtualQueryEx(h, (void*)base, &m, sizeof m); auto mp = mappedPath(h, base); u8 a[1024]; if (readMem(h, base, a, 1024) != 1024) return; auto f = readFile(p.path, 200u << 20); if (!f || f->size() < 1024) return; auto x = Pe::parse(a, 1024), y = Pe::parse(f->data(), f->size()); if (!y || y->managed) return;
        bool swapped = m.Type != MEM_IMAGE || (!mp.empty() && !ieq(fileName(mp), fileName(p.path))) || !x || x->timestamp != y->timestamp || x->entry != y->entry; if (swapped) { ev["memory"] = m.Type == MEM_IMAGE ? U(mp) : "not a mapped file"; e.report({ name, "hollowed-process", fmt("process:%u", p.pid), U(p.name) + " looks like a trusted program but its contents were replaced in memory", .8, false, ev, {}, {} }); }
    }
    static std::string windowClass(HWND h) { wchar_t c[128]; int n = GetClassNameW(h, c, 128); return U({ c, (size_t)std::max(n, 0) }); }
    void overlays(Engine& e) {
        struct Ctx { std::vector<std::pair<HWND, u32>> w; } c; EnumWindows([](HWND h, LPARAM l) -> BOOL { if (IsWindowVisible(h)) { DWORD p; GetWindowThreadProcessId(h, &p); ((Ctx*)l)->w.push_back({ h, p }); } return TRUE; }, (LPARAM)&c);
        for (auto [h, pid] : c.w) { if (pid == GetCurrentProcessId()) continue; LONG ex = GetWindowLongW(h, GWL_EXSTYLE); DWORD aff = 0; GetWindowDisplayAffinity(h, &aff); bool top = (ex & (WS_EX_TOPMOST | WS_EX_LAYERED)) == (WS_EX_TOPMOST | WS_EX_LAYERED), click = ex & WS_EX_TRANSPARENT; if (!(top && click) && aff != 0x11 && aff != 1) continue; RECT r{}; GetWindowRect(h, &r); if (r.right - r.left < 400 || r.bottom - r.top < 300) continue; auto path = processPath(pid); if (path.empty()) continue; auto v = e.trust.evaluate(path); if (v.trusted() || v.kind == Trust::SignedOther) continue;
            e.report({ name, aff ? "hidden-window" : "overlay", "program:" + U(lower(path)), U(fileName(path)) + (aff ? " hides its window from screen sharing and recording" : " draws a see-through window over the screen"), aff ? .5 : .35, false, { {"path", U(path)}, {"window", windowClass(h)} }, path, {} }); }
    }
    bool kernel(Engine& e) {      // false = more drivers left; they are judged a few at a time so no other check has to wait
        auto list = kernelModules(); mods = (int)list.size(); double until = nowSeconds() + .04; bool done = true; for (auto& m : list) { auto k = lower(m.path); if (drivers.count(k)) continue; if (nowSeconds() > until) { done = false; break; } drivers.insert(k); if (istarts(m.path, windowsDir() + L"\\System32\\drivers\\dump_") || istarts(fileName(m.path), L"dump_")) continue; if (!exists(m.path)) { if (!first) e.report({ name, "driver-file-gone", "driver:" + U(k), "Driver " + U(fileName(m.path)) + " was loaded during the session and its file is already gone", .85, false, { {"path", U(m.path)} }, {}, {} }); continue; }
            auto v = e.trust.evaluate(m.path); if (v.kind == Trust::System || (first && v.trusted())) continue; auto r = v.trusted() ? FileRisk{} : analyzeFile(m.path); Evidence ev{ {"path", U(m.path)}, {"trust", v.detail}, {"analysis", r.summary()} }; auto n = U(fileName(m.path)), sub = "driver:" + U(k);
            if (!v.isSigned()) e.report({ name, "unsigned-driver", sub, "The unsigned driver " + n + " is loaded in the Windows kernel", .7, false, ev, m.path, {} }); else if (!first) e.report({ name, "driver-loaded-mid-game", sub, "Driver " + n + " (" + v.publisher + ") was loaded while the game was running", v.trusted() ? .1 : .4, false, ev, m.path, {} }); if (!v.trusted() && isUserWritableLocation(m.path)) e.report({ name, "driver-from-user-folder", sub, "Driver " + n + " was loaded from a user folder", .6, false, ev, m.path, {} }); }
        for (auto& d : abusedDevices()) e.report({ name, "abusable-driver", "device:" + d, "A driver that cheats use to reach the Windows kernel is active (" + d + ")", .45, false, { {"device", d} }, {}, {} });
        bool ok = false; auto s = strayKernelThreads(list, ok); std::map<u64, int> now; for (auto& t : s) { int c = now[t.address] = stray[t.address] + 1; if (c >= 2) e.report({ name, "hidden-kernel-code", "kernel:hidden", "Code is running in the Windows kernel that belongs to no driver (a mapped cheat driver looks like this)", .92, true, { {"address", hexnum(t.address)}, {"near", t.near_} }, {}, {} }); } stray = now; kernelNote = ok ? "" : " · kernel threads need administrator"; if (done) first = false; return done;
    }
    void tick(Engine& e, Session& s) override {
        auto list = processes(false); std::map<u32, std::wstring> names; for (auto& p : list) names[p.pid] = p.name; double until = nowSeconds() + .04; bool all = true; for (auto& p : list) { if (p.pid <= 4 || p.pid == GetCurrentProcessId() || p.pid == s.pid || seen.count({ p.pid, p.name })) continue; if (nowSeconds() > until) { all = false; break; } seen.insert({ p.pid, p.name }); p.path = processPath(p.pid); program(e, p, names); }
        overlays(e); if (nowSeconds() > nextK) { nextK = nowSeconds() + (kernel(e) ? 10 : 0); } e.detail(*this, fmt("%d programs judged", judged) + (all ? "" : " (still going)") + fmt(" · %d able to interfere · %d drivers", risky, mods) + kernelNote);
    }
};
struct SelfGuard : Module {
    SelfGuard() : Module("self-guard", "Checker Protection", "Protects Anarchy Checker itself: its memory, files and log, and notices when something pauses it.", 3, true) {}
    std::string hash; std::set<std::wstring> dlls; u64 last = 0; std::string acl;
    static u64 awake() { ULONGLONG t; QueryUnbiasedInterruptTime(&t); return t / 10000; }
    void attach(Engine&, Session&) override { hash = hashFile(exePath()).sha256; last = 0; dlls.clear(); }
    void tick(Engine& e, Session&) override {
        u64 n = awake(); if (last && n - last > 15000) e.report({ name, "checker-paused", "tamper:checker", fmt("Anarchy Checker was frozen for %llu seconds while the game kept running", (unsigned long long)(n - last) / 1000), .6, false, {}, {}, {} }); last = n; if (IsDebuggerPresent()) e.report({ name, "checker-debugged", "tamper:checker", "A debugger is attached to Anarchy Checker", .92, true, {}, {}, {} });
        if (auto err = e.log.verifyLive(); !err.empty()) e.report({ name, "log-tampered", "tamper:log", "The security log was changed by something else: " + err, .92, true, {}, {}, {} }); std::map<u64, std::wstring> c; auto m = MemoryMap::capture(GetCurrentProcess(), c); int bad = 0;
        for (auto& i : m.images) { if (i.path.empty() || ieq(i.path, exePath()) || !dlls.insert(lower(i.path)).second) continue; auto v = e.trust.evaluate(i.path); if (v.trusted()) continue; if (v.kind == Trust::SignedOther) { e.info(name, "library-in-checker", U(fileName(i.path)) + " by " + v.publisher + " is loaded in Anarchy Checker"); continue; } bad++; e.report({ name, "injected-into-checker", "file:" + U(lower(i.path)), "An unknown library was put into Anarchy Checker: " + U(fileName(i.path)), .9, true, { {"path", U(i.path)} }, i.path, {} }); }
        static int k = 0; if (++k % 20 == 0 && hashFile(exePath()).sha256 != hash) e.report({ name, "checker-replaced", "tamper:checker", "The Anarchy Checker program file was replaced while it was running", .92, true, {}, {}, {} }); e.detail(*this, bad ? "Something was injected into the checker" : "Checker, log and libraries intact");
    }
};
}
std::unique_ptr<Module> makeSystemGuard() { return std::make_unique<SystemGuard>(); } std::unique_ptr<Module> makeSelfGuard() { return std::make_unique<SelfGuard>(); }
void addAllModules(Engine& e) { e.modules.push_back(makeProcessGuard()); e.modules.push_back(makeCodeGuard()); e.modules.push_back(makeManagedGuard()); e.modules.push_back(makeGameLink()); e.modules.push_back(makeSteamVrGuard()); e.modules.push_back(makeTrackingGuard()); e.modules.push_back(makeSystemGuard()); e.modules.push_back(makeNetworkGuard()); e.modules.push_back(makeUsbGuard()); e.modules.push_back(makeSelfGuard()); }
}
