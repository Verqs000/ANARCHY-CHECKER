#include <winsock2.h>
#include <ws2tcpip.h>
#include "cheats.h"
#include "pe.h"
#include "process.h"
#include <iphlpapi.h>
#include <nlohmann/json.hpp>
namespace anarchy {
namespace {
struct Build { const char* sha1; u32 stamp, size; const char* name; };
constexpr Build kBuilds[] = {
    { "B8385D77722FD9DD162A99C4A2C1C4F80BA4350D", 1796852931u, 1540096u, "AnarchyKM" },
    { "47B07358EC6ABC73E9938AB486B131F5DA92FFC2", 1795480018u, 3911680u, "gtx_client" },
    { "AC88A403FABC929EB81AD95027F4353C2C1617C1", 1795629668u, 4018176u, "gtx_client" },
    { "49474C198E65C6648E255D20A1CBCC29546CC892", 1795543383u, 4018176u, "gtx_client" },
    { "73AB6641E1F605DDAB8F7C894979949C9D8A9241", 1795635980u, 4018176u, "gtx_client" },
    { "3DEB8461558F8E76F6227AB9DFA1CB67C2A1E5B8", 1795633107u, 4018176u, "gtx_client" },
    { "8ADECDB700BB77E4633370707156487C68263633", 1795632798u, 4018176u, "gtx_client" },
    { "E567E5135B4574B73B263015CA14D935ABC88B92", 1797026074u, 53248u, "gtx_core" },
    { "7CF80F4AE2F6CC554A1698DD0DC7522D99AB48D2", 1796852932u, 196608u, "kmload" },
    { "23D1D203BA17F64F466DE66B86390354D74E72C5", 1796852933u, 200704u, "kmprobe" },
    { "BBEB09D84E870728AA793A97149FA3BF710A2B00", 1796616453u, 24576u, "KmVault" },
    { "F32C88A399F22A72470A6BF7822688EC1BF2A071", 1796852904u, 36864u, "KmVaultMapped" },
    { "1049F4600B6CDAD1C6A5A5097F5D7FF5A2181817", 1797026096u, 204800u, "mapper" },
    { "348B28C1ECDCC710C7B4404A7C1F65EC550C9543", 1796610233u, 1585152u, "ModPanel" },
    { "E611AB74B9AE5B2D4632DE872EC062A876538C9A", 1796095336u, 1658880u, "ModPanel" },
    { "99974FA145FEFEF0B993DBC3709E2A91B356B2BA", 1796095336u, 1654784u, "ModPanel" },
};
/// The number the compiler gives a program's debug file. It stays the same while the cheat is rebuilt.
struct Debug { const char *guid, *name; }; constexpr Debug kDebug[] = { { "10355D6256A349F0B79919350DE93BDD", "Infinity driver" }, { "40A63EDD6D7B4496BB102084353817AE", "Infinity library" }, { "E2DC0C3A643346B29B940146BF1B9A78", "Infinity" } };
}
KnownCheat knownCheat(const Bytes& f) {
    auto pe = Pe::parse(f.data(), f.size()); if (!pe) return {};
    for (auto& b : kBuilds) if (pe->timestamp == b.stamp && pe->sizeOfImage == b.size) { Hasher h(L"SHA1"); h.add(f.data(), f.size()); return { b.name, h.done() == b.sha1 }; }
    auto d = pe->dir[6]; u32 at = d.rva ? pe->rvaToRaw(d.rva) : 0; for (u32 i = 0; at && i < d.size / 28 && i < 16 && (u64)at + (i + 1) * 28 <= f.size(); i++) { auto e = &f[at + i * 28]; u32 raw = rd<u32>(e + 24); if (rd<u32>(e + 12) != 2 || !raw || (u64)raw + 24 > f.size() || memcmp(&f[raw], "RSDS", 4)) continue; auto g = &f[raw + 4]; auto id = fmt("%08X%04X%04X", rd<u32>(g), rd<u16>(g + 4), rd<u16>(g + 6)) + hex(g + 8, 8); for (auto& k : kDebug) if (id == k.guid) return { k.name, false }; }
    return {};
}
std::vector<CheatTrace> cheatTraces(const std::vector<std::wstring>& users, const std::wstring& steam, const std::wstring& steamVr) {
    std::vector<CheatTrace> r; auto look = [&](const std::wstring& p, const char* what, bool sure = true) { WIN32_FILE_ATTRIBUTE_DATA d{}; if (!p.empty() && GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) r.push_back({ p, what, filetimeToUnix(ft64(d.ftLastWriteTime)), sure }); };
    const char *usb = "Left behind by a USB cheat that takes the place of the headset's driver", *hook = "Settings of a cheat that changes tracking";
    for (auto& u : users) { auto t = u + L"\\AppData\\Local\\Temp\\", l = u + L"\\AppData\\Local\\"; for (auto n : { L".s\\PrismUSB.exe", L".s\\prism.cfg", L".s\\apphost.exe", L"prism_boot.log", L"prism_mod.log" }) look(t + n, usb); for (auto n : { L"prism\\usb-conceal.json", L"prism\\device-identity.json" }) look(l + n, usb);
        for (auto n : { L"deep-stealth.json", L"posehook.cfg", L"vrhook.ini" }) for (auto& d : { t, l, u + L"\\AppData\\Roaming\\", u + L"\\", u + L"\\Documents\\" }) look(d + n, hook); for (auto n : { L"VR-Cheat", L"hook-source" }) for (auto d : { L"\\Desktop\\", L"\\Downloads\\", L"\\Documents\\", L"\\" }) look(u + d + n, "A folder with the name of a known cheat", false); look(u + L"\\AppData\\Roaming\\Microsoft\\Windows\\Themes\\CachedFiles\\plugin", "Windows keeps only pictures here. A known cheat hides its files in this folder"); }
    look(steamVr.empty() ? L"" : steamVr + L"\\drivers\\prism-original", "The headset driver was set aside so that another one could take its place"); look(steam.empty() ? L"" : steam + L"\\config\\steamvr.vrsettings.prism-backup", usb); look(env(L"ProgramData") + L"\\WinNetFormDriverService", "Folder of a known cheat"); return r;
}
std::string controlWords(const std::string& t) { auto l = lower(t); std::string f; int n = 0; for (auto w : { "armboost", "microdc", "predicthmd", "longarm", "tagaura", "speedboost", "playspaceabuse", "handprediction", "pullstrength", "velthreshold" }) if (l.find(w) != std::string::npos) { n++; f += (f.empty() ? "" : ", ") + std::string(w); } return n >= 2 ? f : ""; }
std::string askPage(int port) {
    static bool once = [] { WSADATA w; return !WSAStartup(MAKEWORD(2, 2), &w); }(); (void)once; SOCKET s = socket(AF_INET, SOCK_STREAM, 0); if (s == INVALID_SOCKET) return {}; DWORD ms = 250; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char*)&ms, sizeof ms); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (char*)&ms, sizeof ms); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((u16)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); std::string r;
    u_long nb = 1; ioctlsocket(s, FIONBIO, &nb); connect(s, (sockaddr*)&a, sizeof a); fd_set w; FD_ZERO(&w); FD_SET(s, &w); timeval t{ 0, 250000 }; bool ok = select(0, nullptr, &w, nullptr, &t) > 0; nb = 0; ioctlsocket(s, FIONBIO, &nb); const char q[] = "GET /api/status HTTP/1.0\r\nHost: localhost\r\n\r\n"; if (ok && send(s, q, sizeof q - 1, 0) > 0) { char b[4096]; double end = nowSeconds() + .4; for (int n; r.size() < 65536 && nowSeconds() < end && (n = recv(s, b, sizeof b, 0)) > 0;) r.append(b, n); } closesocket(s); return r.rfind("HTTP/", 0) == 0 ? r : std::string();
}
std::vector<ControlPage> controlPages(const std::function<bool(const std::wstring&)>& trusted, int most, std::set<std::pair<u32, int>>& asked) {
    std::vector<ControlPage> r; ULONG n = 0; GetExtendedTcpTable(nullptr, &n, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0); Bytes b(n + 4096); n = (ULONG)b.size(); if (GetExtendedTcpTable(b.data(), &n, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0)) return r; auto t = (MIB_TCPTABLE_OWNER_PID*)b.data();
    for (DWORD i = 0; i < t->dwNumEntries && most > 0; i++) { auto& e = t->table[i]; int port = ntohs((u16)e.dwLocalPort); if (port < 1024 || e.dwOwningPid <= 4 || e.dwOwningPid == GetCurrentProcessId() || asked.count({ e.dwOwningPid, port })) continue; auto p = processPath(e.dwOwningPid); bool host = ieq(fileName(p), L"svchost.exe"); if (p.empty() || (host && (port >= 49152 || port == 5040 || port == 7680)) || (!host && trusted(p))) { asked.insert({ e.dwOwningPid, port }); continue; }
        asked.insert({ e.dwOwningPid, port }); most--; if (auto f = controlWords(askPage(port)); !f.empty()) r.push_back({ e.dwOwningPid, port, p, f }); } return r;
}
std::vector<std::pair<std::wstring, std::wstring>> plantedIn(const std::wstring& b) {
    std::vector<std::pair<std::wstring, std::wstring>> r; for (size_t a = 0; a < b.size() && b[a];) { auto e = b.find(L'\0', a); if (e == std::wstring::npos) e = b.size(); auto s = b.substr(a, e - a); a = e + 1; auto q = s.find(L'=', 1); if (q == std::wstring::npos || q + 1 >= s.size()) continue; auto n = lower(s.substr(0, q)), v = s.substr(q + 1);
        bool on = (n == L"cor_enable_profiling" || n == L"coreclr_enable_profiling") && v != L"0"; for (auto k : { L"mono_env_options", L"mono_path", L"mono_debug", L"vr_override", L"vr_pathreg_override", L"vr_config_path" }) on |= n == k; if (on) r.push_back({ s.substr(0, q), v }); } return r;
}
std::vector<std::pair<std::wstring, std::wstring>> plantedSettings(HANDLE h) {
    BOOL wow = FALSE; IsWow64Process(h, &wow); using Q = LONG(NTAPI*)(HANDLE, int, void*, ULONG, ULONG*); static Q q = ntdll<Q>("NtQueryInformationProcess"); u64 bi[6]{}; if (wow || !q || q(h, 0, bi, sizeof bi, nullptr) < 0) return {}; u64 pp = 0, at = 0, n = 0; if (readMem(h, bi[1] + 0x20, &pp, 8) != 8 || readMem(h, pp + 0x80, &at, 8) != 8 || readMem(h, pp + 0x3F0, &n, 8) != 8 || !at || !n) return {}; n = std::min<u64>(n, 1 << 20); std::wstring b((size_t)n / 2, 0); size_t got = readMem(h, at, b.data(), b.size() * 2); b.resize(got / 2); return plantedIn(b);
}
std::vector<std::string> redirectedServers(const std::string& t) {
    std::vector<std::string> r; for (size_t a = 0; a < t.size();) { auto e = t.find('\n', a); if (e == std::string::npos) e = t.size(); auto l = lower(t.substr(a, e - a)); a = e + 1; l = l.substr(0, l.find('#')); auto s = l.find_first_not_of(" \t\r"); if (s == std::string::npos) continue; auto i = l.find_first_of(" \t", s); if (i == std::string::npos) continue; auto ip = l.substr(s, i - s); for (auto w : { "photonengine", "exitgames", "playfab", "gorillatag", "anotheraxiom" }) if (l.find(w, i) != std::string::npos) { auto h = l.find_first_not_of(" \t", i), z = l.find_last_not_of(" \t\r"); r.push_back(l.substr(h, z - h + 1) + " -> " + ip); break; } } return r;
}
std::vector<std::string> redirectedServers() { return redirectedServers(readText(windowsDir() + L"\\System32\\drivers\\etc\\hosts", 16u << 20)); }
std::wstring openXrRuntime() { auto v = regGet(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Khronos\\OpenXR\\1", L"ActiveRuntime"); if (!v || v->str().empty()) return {}; auto f = dosPath(v->str()); auto j = nlohmann::json::parse(readText(f, 1 << 20), nullptr, false); if (!j.is_object() || !j.contains("runtime") || !j["runtime"].is_object() || !j["runtime"].contains("library_path") || !j["runtime"]["library_path"].is_string()) return {}; auto l = W(j["runtime"]["library_path"].get<std::string>()); if (l.empty()) return {}; if (l.size() > 1 && l[1] == L':') return l; wchar_t b[4096]; DWORD n = GetFullPathNameW(join(dirName(f), l).c_str(), 4096, b, nullptr); return n && n < 4096 ? std::wstring(b, n) : L""; }
}
