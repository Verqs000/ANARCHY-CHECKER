#include <winsock2.h>
#include <ws2tcpip.h>
#include "modules.h"
#include "../core/lag.h"
#include "../core/cheats.h"
#include "../core/live.h"
#include "../core/scripts.h"
#include <iphlpapi.h>
#include <netioapi.h>
namespace anarchy {
FirewallRule parseFirewallRule(const std::string& id, const std::string& t, const std::string& game) {
    FirewallRule r; r.id = id; std::string app; bool ports = false, tcp = false; for (size_t a = 0; a < t.size();) { auto e = t.find('|', a); if (e == std::string::npos) e = t.size(); auto p = t.substr(a, e - a); a = e + 1; auto q = lower(p); if (q == "action=block") r.block = true; else if (q == "active=true") r.active = true; else if (!q.rfind("app=", 0)) app = q.substr(4); else if (!q.rfind("name=", 0)) r.name = p.substr(5); else if (q == "protocol=6" || q == "protocol=1" || q == "protocol=58") tcp = true; else if (!q.rfind("lport", 0) || !q.rfind("svc=", 0)) ports = true; }
    auto g = lower(game); r.touches = !tcp && (app.empty() ? !ports : app == g || app.substr(app.rfind('\\') + 1) == g.substr(g.rfind('\\') + 1)); return r;
}
static constexpr const wchar_t* kRules = L"SYSTEM\\CurrentControlSet\\Services\\SharedAccess\\Parameters\\FirewallPolicy\\FirewallRules";
static std::map<std::string, std::string> readRules() { std::map<std::string, std::string> m; for (auto& v : regValues(HKEY_LOCAL_MACHINE, kRules)) { auto t = U(v.str()); if (t.find("Action=Block") != std::string::npos) m[U(v.name)] = t; } return m; }
std::vector<std::string> gameFirewallBlocks(const std::wstring& exe, bool activeOnly) { std::vector<std::string> r; for (auto& [id, t] : readRules()) { auto x = parseFirewallRule(id, t, U(exe)); if (x.block && x.touches && (x.active || !activeOnly)) r.push_back((x.name.empty() ? id : x.name) + (x.active ? "" : " (switched off now)")); } return r; }
namespace {
struct NetworkGuard : Module {
    NetworkGuard() : Module("network-guard", "Connection and Lag Switches", "Notices when the network is switched off and on, blocked in the firewall or held back during a match, and ends scripts that do it.", .25) {}
    LagMeter lag; std::map<std::string, std::string> rules; double nextRules = 0, nextScripts = 0, nextTools = 0, nextIf = 0; NET_LUID card{}; bool have = false, up = true, admin = true; int switchedOff = 0, unplugged = 0, blocked = 0; std::set<std::wstring> said; std::set<std::pair<u32, int>> pages; double nextPages = 0; std::wstring exe; bool first = true;
    void attach(Engine& e, Session& s) override { lag = {}; exe = s.exe; rules = readRules(); have = false; up = admin = true; switchedOff = unplugged = blocked = 0; said.clear(); pages.clear(); nextPages = 0; first = true; for (auto& h : redirectedServers()) e.report({ name, "servers-redirected", "network:hosts", "The hosts file of Windows sends a game server somewhere else: " + h, .4, false, { { "entry", h } }, {}, {} }); nextRules = nextScripts = nextTools = nextIf = 0; live().lagStalls = live().netOff = 0; findCard(); }
    void findCard() { MIB_IPFORWARDROW r{}; sockaddr_in a{}; inet_pton(AF_INET, "8.8.8.8", &a.sin_addr); if (GetBestRoute(a.sin_addr.s_addr, 0, &r)) return; if (!ConvertInterfaceIndexToLuid(r.dwForwardIfIndex, &card)) have = true; }
    void connection(Engine& e) {
        if (!have) { findCard(); if (!have) return; } MIB_IF_ROW2 r{}; r.InterfaceLuid = card; if (GetIfEntry2(&r)) return; bool a = r.AdminStatus != NET_IF_ADMIN_STATUS_DOWN, u = r.OperStatus == IfOperStatusUp; Evidence ev{ { "network card", U(r.Alias) } };
        if (admin && !a) { switchedOff++; live().netOff++; ev["times"] = std::to_string(switchedOff); e.report({ name, switchedOff > 1 ? "network-switched-again" : "network-switched-off", "game:network", switchedOff > 1 ? fmt("The network card was switched off %d times during the match", switchedOff) : "The network card was switched off during the match", switchedOff > 1 ? .75 : .4, false, ev, {}, {} }); }
        else if (up && !u && a) { unplugged++; live().netOff++; ev["times"] = std::to_string(unplugged); if (unplugged == 1) e.info(name, "network-dropped", "The network connection dropped during the match", ev); else if (unplugged == 3) e.report({ name, "network-keeps-dropping", "game:network", "The network cable or Wi-Fi was disconnected three times. A bad connection does that, and so does a switch in the cable", .45, false, ev, {}, {} }); } admin = a; up = u; if (u) { MIB_IPFORWARDROW x{}; if (GetBestRoute(0x08080808, 0, &x) == 0) { NET_LUID l{}; if (!ConvertInterfaceIndexToLuid(x.dwForwardIfIndex, &l)) card = l; } }
    }
    void firewall(Engine& e) {
        auto now = readRules(); for (auto& [id, t] : now) { auto o = rules.find(id); if (o != rules.end() && o->second == t) continue; auto r = parseFirewallRule(id, t, U(exe)); if (!r.block || !r.active || !r.touches) continue; blocked++;
            e.report({ name, "firewall-block", "firewall:" + (r.name.empty() ? id : r.name), "A firewall rule that cuts Gorilla Tag off was switched on during the match: " + r.name, blocked > 1 ? .85 : .7, false, { { "rule", r.name }, { "times", std::to_string(blocked) } }, {}, [n = W(r.name)] { if (n.empty() || n.find(L'"') != n.npos || n[0] == L'@') return std::string(); std::wstring c = L"netsh advfirewall firewall set rule name=\"" + n + L"\" new enable=no"; STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION pi{}; if (!CreateProcessW((windowsDir() + L"\\System32\\netsh.exe").c_str(), c.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return std::string(); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return std::string("switched the rule off"); } }); } rules = std::move(now);
    }
    void scripts(Engine& e) {
        for (auto& s : runningScripts()) { if (s.use == ScriptUse::None) continue; auto what = s.file.empty() ? s.command : s.file; bool bad = s.use == ScriptUse::Cheat; if (!said.insert(what).second && !bad) continue; u32 pid = s.pid; std::function<std::string()> fix; if (bad) fix = [pid] { Handle p(OpenProcess(PROCESS_TERMINATE, FALSE, pid)); return p && TerminateProcess(p, 1) ? std::string("ended the script") : std::string(); };
            e.report({ name, bad ? "cheat-script" : "suspicious-script", "script:" + U(lower(what)).substr(0, 300), (s.file.empty() ? U(s.name) : U(fileName(s.file))) + " is running: " + s.why, bad ? .85 : .4, false, { { "command", U(s.command).substr(0, 500) }, { "file", U(s.file) } }, {}, fix }); }
    }
    /// Programs that carry a packet catcher can delay or drop what the game sends. The library is what gives them away, not their name.
    void tools(Engine& e) { for (auto& p : processes(false)) { if (p.pid <= 4) continue; Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, p.pid)); if (!h) continue; HMODULE m[512]; DWORD n = 0; static auto list = (BOOL(WINAPI*)(HANDLE, HMODULE*, DWORD, LPDWORD, DWORD))(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32EnumProcessModulesEx"); static auto base = (DWORD(WINAPI*)(HANDLE, HMODULE, LPWSTR, DWORD))(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32GetModuleBaseNameW"); if (!list || !base || !list(h, m, sizeof m, &n, 3)) continue; for (DWORD i = 0; i < std::min<DWORD>(n / sizeof(HMODULE), 512); i++) { wchar_t b[MAX_PATH]; if (!base(h, m[i], b, MAX_PATH) || !istarts(b, L"WinDivert")) continue; auto path = processPath(p.pid); if (said.insert(L"divert:" + lower(path)).second) e.report({ name, "packet-catcher", "network:" + U(lower(path)), U(p.name) + " can catch, delay and drop network packets. Lag switches do that, and so do some VPN and anti-censorship tools", .5, false, { { "path", U(path) }, { "library", U(b) } }, {}, {} }); break; } } }
    void tick(Engine& e, Session&) override {
        double t = nowSeconds(); MIB_UDPSTATS u{}; if (!GetUdpStatistics(&u)) if (double g = lag.add(t, u.dwInDatagrams, u.dwOutDatagrams); g > 0) { live().lagStalls = lag.stalls; e.info(name, "connection-stall", fmt("Nothing arrived for %.1f seconds while the PC kept sending", g)); if (lag.when.size() == 5) e.report({ name, "repeated-stalls", "game:network", "The connection stopped five times within five minutes while the PC kept sending. Bad internet does that, and so does a lag switch", .45, false, { { "stalls", std::to_string(lag.stalls) }, { "longest", fmt("%.1f s", lag.longest) } }, {}, {} }); }
        connection(e); if (t > nextRules) { nextRules = t + 1; firewall(e); } if (t > nextScripts) { nextScripts = t + 2; scripts(e); } if (t > nextTools) { nextTools = t + 45; tools(e); } if (t > nextPages) { nextPages = t + 5; for (auto& c : controlPages([&](const std::wstring& p) { return e.trust.evaluate(p).trusted(); }, 1, pages)) e.report({ name, "cheat-control-page", fmt("process:%u", c.pid), U(fileName(c.path)) + fmt(" runs a control page for a cheat on port %d (%s)", c.port, c.found.c_str()), .85, false, { { "path", U(c.path) }, { "port", std::to_string(c.port) }, { "words", c.found } }, {}, {} }); }
        e.detail(*this, fmt("%d short stops · network switched off %d times", lag.stalls, switchedOff + unplugged) + (blocked ? fmt(" · %d firewall blocks", blocked) : ""));
    }
};
}
std::unique_ptr<Module> makeNetworkGuard() { return std::make_unique<NetworkGuard>(); }
}
