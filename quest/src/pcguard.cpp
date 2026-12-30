#include "pcguard.h"
#include "core/process.h"
#include <shlobj.h>
#include <winternl.h>
namespace anarchy::quest {
/// Python writes ["adb", "shell", "svc", "wifi", "disable"], batch files write it plainly. Both become the same words.
static std::string words(const std::string& t) { std::string r; for (char c : t) { if (c == '^' || c == '`' || c == '\0') continue; char x = strchr("\"',[]()+;&|\t\r\n{}", c) ? ' ' : (char)tolower((u8)c); if (x != ' ' || (!r.empty() && r.back() != ' ')) r += x; } return r; }
Grade scriptRisk(const std::string& t, std::string& why) {
    auto w = words(t); auto has = [&](const char* s) { return w.find(s) != std::string::npos; }; bool adb = has("adb") || has("ppadb") || has(" shell ");
    if (adb || has("svc wifi")) { if (has("svc wifi") || has("cmd wifi") || has("cmd -w wifi") || has("set-wifi-enabled") || has("svc data") || has("airplane_mode_on") || has("cmd connectivity airplane-mode") || has("wlan0 down")) { why = "it switches the headset's Wi-Fi off and on, which works as a lag switch"; return Grade::Strong; }
        if (has("iptables") || has("tc qdisc") || has("pfctl")) { why = "it holds back the headset's network traffic"; return Grade::Strong; } if (has("frida")) { why = "it loads Frida into the headset"; return Grade::Strong; } if (has("setprop debug.oculus") && (has("while") || has("loop") || has("goto") || has("sleep") || has("timeout"))) { why = "it changes hidden headset settings over and over"; return Grade::Strong; }
        if (has("setprop debug.oculus")) { why = "it changes hidden headset settings"; return Grade::Look; } if (has("adb tcpip") || has("adb.exe tcpip") || has(" tcpip 5")) { why = "it opens the headset's debug connection over Wi-Fi"; return Grade::Look; } }
    return Grade::Ok;
}
static bool scriptFile(const std::wstring& p) { auto e = extension(p); for (auto x : { L".bat", L".cmd", L".ps1", L".py", L".pyw", L".ahk", L".vbs", L".js", L".sh", L".psm1" }) if (ieq(e, x)) return true; return false; }
static std::string plain(const std::wstring& f) { auto t = readText(f, 2u << 20); if (t.size() > 2 && (u8)t[0] == 0xFF && (u8)t[1] == 0xFE) return U(std::wstring((const wchar_t*)(t.data() + 2), (t.size() - 2) / 2)); return t; }
std::vector<Item> findScripts(const std::function<void(std::string)>& step, std::atomic<bool>* cancel, std::vector<std::wstring> dirs) {
    step("Looking for scripts that control the headset"); if (dirs.empty()) for (auto& id : { FOLDERID_Desktop, FOLDERID_Downloads, FOLDERID_Documents }) { PWSTR p = nullptr; if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) dirs.push_back(p); CoTaskMemFree(p); }
    std::vector<Item> r; int read = 0; double end = nowSeconds() + 60; for (auto& d : dirs) walk(d, 4, [&](const std::wstring& f, const WIN32_FIND_DATAW& x) { if ((x.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (cancel && *cancel) || !scriptFile(f) || x.nFileSizeHigh || x.nFileSizeLow > 2u << 20 || read > 20000 || nowSeconds() > end) return; read++; std::string why; auto g = scriptRisk(plain(f), why); if (g > Grade::Ok) { Item i{ "PC", U(fileName(f)), g == Grade::Strong ? "Cheat script" : "Headset script", U(f) + ": " + why, g, filetimeToUnix(ft64(x.ftLastWriteTime)) }; r.push_back(i); } }); return r;
}
std::wstring processCommand(u32 pid) {
    static auto q = ntdll<NTSTATUS(NTAPI*)(HANDLE, int, void*, ULONG, ULONG*)>("NtQueryInformationProcess"); if (!q) return L""; if (Handle p(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)); p) { Bytes b(1 << 17); ULONG n = 0; if (q(p, 60, b.data(), (ULONG)b.size(), &n) >= 0) { auto u = (UNICODE_STRING*)b.data(); if (u->Buffer && u->Length) return std::wstring(u->Buffer, u->Length / 2); } }
    // The other way, for systems that do not answer the question above: read it where the process itself keeps it.
    Handle p(OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid)); PROCESS_BASIC_INFORMATION i{}; if (!p || q(p, 0, &i, sizeof i, nullptr) < 0) return L""; auto rd = [&](const void* at, void* to, size_t n) { SIZE_T g = 0; return ReadProcessMemory(p, at, to, n, &g) && g == n; }; void* pp = nullptr; UNICODE_STRING u{}; if (!rd((u8*)i.PebBaseAddress + 0x20, &pp, 8) || !rd((u8*)pp + 0x70, &u, sizeof u) || !u.Buffer) return L""; std::wstring t(u.Length / 2, 0); return rd(u.Buffer, t.data(), u.Length) ? t : L"";
}
std::vector<Item> PcGuard::look(bool stop) {
    std::vector<Item> r; auto say = [&](const std::wstring& key, Item i) { if (said_.insert(key).second) { i.when = unixNow(); r.push_back(std::move(i)); } }; auto end = [&](u32 pid) { if (!stop) return false; Handle p(OpenProcess(PROCESS_TERMINATE, FALSE, pid)); return p && TerminateProcess(p, 1); }; u32 me = GetCurrentProcessId(); auto all = processes(false);
    for (auto& p : all) { if (p.pid == me || !p.pid) continue; if (ieq(p.name, L"Gorilla Tag.exe")) { say(L"pcgame", { "PC", "Gorilla Tag on the PC", "Running", "The PC version was running during a match that should be played on the headset", Grade::Strong }); continue; }
        bool adb = ieq(p.name, L"adb.exe"), host = false; for (auto h : { L"cmd.exe", L"python.exe", L"pythonw.exe", L"py.exe", L"powershell.exe", L"pwsh.exe", L"wscript.exe", L"cscript.exe", L"node.exe", L"bash.exe" }) host |= ieq(p.name, h); host |= istarts(p.name, L"AutoHotkey"); if (!adb && !host) continue; auto c = processCommand(p.pid); std::string why; auto g = scriptRisk((adb ? "adb " : "") + U(c), why); std::wstring file;
        if (host && g < Grade::Strong) { int n = 0; if (auto a = CommandLineToArgvW(c.c_str(), &n)) { for (int i = 1; i < n; i++) { std::wstring f = a[i]; while (!f.empty() && f[0] == L'"') f.erase(0, 1); if (!scriptFile(f) || !exists(f)) continue; std::string w; if (auto x = scriptRisk(plain(f), w); x > g) { g = x; why = w; file = f; } } LocalFree(a); } }
        if (g >= Grade::Strong) { bool ok = end(p.pid); say(file.empty() ? c : file, { "PC", file.empty() ? U(p.name) : U(fileName(file)), ok ? "Script stopped" : "Script running", (file.empty() ? U(c).substr(0, 200) : U(file)) + ": " + why, Grade::Strong }); } else if (adb && end(p.pid)) say(L"adb", { "PC", "Debug connection", "Closed", "A program on the PC kept a debug connection for the headset during the match. It was closed", Grade::Note });
    } return r;
}
}
