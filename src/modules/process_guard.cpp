#include "modules.h"
#include "../core/policy.h"
#include "../core/analyze.h"
#include <aclapi.h>
#include <sddl.h>
namespace anarchy {
static std::wstring sidOfUser() { HANDLE t; if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return {}; Handle o(t); Bytes b(256); DWORD n; if (!GetTokenInformation(t, TokenUser, b.data(), 256, &n)) return {}; LPWSTR s; if (!ConvertSidToStringSidW(((TOKEN_USER*)b.data())->User.Sid, &s)) return {}; std::wstring r = s; LocalFree(s); return r; }
bool lockProcess(HANDLE h, u32 deny) {
    // The deny entry comes first; the OWNER RIGHTS entry stops the owner from simply rewriting this list.
    u32 allow = PROCESS_ALL_ACCESS & ~deny; auto a = W(hexnum(allow)); std::wstring s = L"D:P(D;;" + W(hexnum(deny)) + L";;;WD)(A;;" + a + L";;;" + sidOfUser() + L")(A;;" + a + L";;;SY)(A;;" + a + L";;;BA)(A;;0x20000;;;OW)";
    PSECURITY_DESCRIPTOR sd; if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(s.c_str(), 1, &sd, nullptr)) return false; bool ok = SetKernelObjectSecurity(h, DACL_SECURITY_INFORMATION, sd); LocalFree(sd); return ok;
}
static std::string sddl(HANDLE h) { DWORD n = 0; GetKernelObjectSecurity(h, DACL_SECURITY_INFORMATION, nullptr, 0, &n); Bytes b(n); LPWSTR s; if (!n || !GetKernelObjectSecurity(h, DACL_SECURITY_INFORMATION, b.data(), n, &n) || !ConvertSecurityDescriptorToStringSecurityDescriptorW(b.data(), 1, DACL_SECURITY_INFORMATION, &s, nullptr)) return {}; auto r = U(s); LocalFree(s); return r; }
/// Tries what an injector would need. The debug privilege bypasses the list, so it is dropped for the test.
static bool refused(u32 pid) { enablePrivilege(L"SeDebugPrivilege", false); Handle h(OpenProcess(PROCESS_VM_WRITE | PROCESS_VM_OPERATION, FALSE, pid)); return !h; }
bool hardenSelf() {
    Handle me(OpenProcess(WRITE_DAC | READ_CONTROL, FALSE, GetCurrentProcessId())); bool ok = me && lockProcess(me, kInjectRights | PROCESS_VM_READ | PROCESS_DUP_HANDLE);
    // Only Microsoft-independent settings that cannot break graphics drivers: no old-style input hooks, no DLLs from network or low-trust places.
    PROCESS_MITIGATION_EXTENSION_POINT_DISABLE_POLICY x{}; x.DisableExtensionPoints = 1; SetProcessMitigationPolicy(ProcessExtensionPointDisablePolicy, &x, sizeof x);
    PROCESS_MITIGATION_IMAGE_LOAD_POLICY i{}; i.NoRemoteImages = 1; i.NoLowMandatoryLabelImages = 1; i.PreferSystem32Images = 1; SetProcessMitigationPolicy(ProcessImageLoadPolicy, &i, sizeof i); return ok;
}
namespace {
struct ProcessGuard : Module {
    ProcessGuard() : Module("process-guard", "Game Process Lock", "Refuses outside access to the game's memory, closes handles that untrusted programs hold, and closes the game if protection stops.", 2, true) {}
    Handle job; std::string applied; bool full = false, ok = false; int closed = 0, pass = 0; double vrSeen = 0; std::set<std::string> stripped; std::set<std::wstring> noted;
    void attach(Engine& e, Session& s) override {
        full = ok = false; closed = pass = 0; vrSeen = 0; stripped.clear(); noted.clear(); applied.clear();
        job = Handle(CreateJobObjectW(nullptr, nullptr)); JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{}; li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_BREAKAWAY_OK;
        if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li) || !AssignProcessToJobObject(job, s.game)) { e.info(name, "job-unavailable", fmt("Windows did not let the game be tied to the checker (error %lu); the checker closes it itself instead", GetLastError())); job.reset(); }
        for (int i = 0; i < 5 && !ok; i++) { if (i) Sleep(200); lockProcess(s.game, kInjectRights | PROCESS_VM_READ); ok = refused(s.pid); } applied = sddl(s.game);
        e.info(name, "locked", ok ? "Game locked: other programs are refused write and inject access" : "The access lock was set but Windows still allows access");
    }
    void tick(Engine& e, Session& s) override {
        if (!full) { s.refresh(5); bool vr = false; for (auto& i : s.map.images) vr |= iends(i.path, L"\\vrclient_x64.dll"); if (vr && !vrSeen) vrSeen = nowSeconds();
            if ((s.age() > policy::kFullLockDelaySeconds && vrSeen && nowSeconds() - vrSeen > 10) || s.age() > policy::kFullLockDelaySeconds * 3) { lockProcess(s.game, kInjectRights | PROCESS_VM_READ | PROCESS_DUP_HANDLE); applied = sddl(s.game); full = true; } }
        else if (auto now = sddl(s.game); now != applied) { lockProcess(s.game, kInjectRights | PROCESS_VM_READ | PROCESS_DUP_HANDLE); applied = sddl(s.game); e.report({ name, "lock-removed", "tamper:lock", "Another program removed the game's access lock. It was put back", .8, false, { {"found", now} }, {}, {} }); }
        ok = refused(s.pid);
        BOOL dbg = FALSE; if (CheckRemoteDebuggerPresent(s.game, &dbg) && dbg) e.report({ name, "debugger", "tamper:debugger", "A debugger is attached to the game", .92, true, {}, {}, {} });
        bool complete = true; if (!full || pass++ % 3 == 0) audit(e, s, complete);
        e.detail(*this, std::string(ok ? (full ? "Fully locked" : "Locked (letting SteamVR finish connecting)") : "Lock NOT effective") + (complete ? "" : " · run as administrator to see every program") + (closed ? fmt(" · %d handle(s) closed", closed) : ""), !ok || !complete);
        if (!ok && s.age() > 10) throw std::runtime_error("Windows still allows other programs to write to the game");
    }
    void audit(Engine& e, Session& s, bool& complete) {
        const u32 write = kInjectRights | PROCESS_DUP_HANDLE;
        for (auto& f : foreignHandles(s.game, write | PROCESS_VM_READ, complete)) {
            auto v = f.path.empty() ? Verdict{} : e.trust.evaluate(f.path); auto who = f.path.empty() ? fmt("program %u", f.pid) : U(fileName(f.path)); bool w = f.access & write & ~PROCESS_SET_INFORMATION;
            if (v.trusted()) { if (noted.insert(lower(f.path)).second) e.info(name, "trusted-access", who + " opened the game (" + v.detail + ")", { {"access", hexnum(f.access)} }); continue; }
            std::string sub = fmt("program:%u:", f.pid) + U(lower(f.path)); Evidence ev{ {"program", U(f.path)}, {"access", hexnum(f.access)}, {"trust", v.detail} };
            if (v.kind == Trust::SignedOther) { e.report({ name, "signed-program-access", sub, who + " (" + v.publisher + ") can " + (w ? "change" : "read") + " the game's memory", w ? .4 : .15, false, ev, f.path, {} }); continue; }
            auto close = [this, f, sub]() -> std::string { if (!closeForeign(f)) return "Its access could not be closed"; closed++; stripped.insert(sub); return "Its access to the game was closed"; };
            if (stripped.count(sub)) { e.report({ name, "access-reopened", sub, who + " opened the game again after its access was closed", .7, false, ev, f.path, close }); continue; }
            auto risk = f.path.empty() ? FileRisk{} : analyzeFile(f.path); if (risk.parsed) ev["analysis"] = risk.summary();
            e.report({ name, w ? "write-access" : "read-access", sub, who + (w ? " can change the game's memory" : " can read the game's memory") + " and is not a verified program", w ? .65 : .5, false, ev, f.path, close });
            if (risk.injects) e.report({ name, "injector", sub, who + " is built to inject code into other programs and has the game open", .8, false, ev, f.path, {} });
        }
    }
    void detach(Engine&, Session&) override { job.reset(); }
};
}
std::unique_ptr<Module> makeProcessGuard() { return std::make_unique<ProcessGuard>(); }
}
