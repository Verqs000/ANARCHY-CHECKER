#include <winsock2.h>
#include "web.h"
#include "../core/pe.h"
#include <winhttp.h>
namespace anarchy::net {
using nlohmann::json;
namespace {
// Loaded by hand and only from Windows' own folder: a mod loader that uses the same file name may lie next to this program.
struct Http {
    HMODULE m = LoadLibraryExW(L"winhttp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
#define F(n) decltype(&WinHttp##n) n = (decltype(&WinHttp##n))(void*)GetProcAddress(m, "WinHttp" #n)
    F(Open); F(Connect); F(OpenRequest); F(SetTimeouts); F(SendRequest); F(ReceiveResponse); F(QueryHeaders); F(ReadData); F(CloseHandle); F(CrackUrl); F(SetOption);
#undef F
    bool ok() const { return m && Open && Connect && OpenRequest && SetTimeouts && SendRequest && ReceiveResponse && QueryHeaders && ReadData && CloseHandle && CrackUrl && SetOption; }
};
}
WebAnswer web(const char* method, const std::string& url, const std::string& body, size_t most, const std::function<bool(size_t)>& got) {
    static const Http h; WebAnswer a; if (!h.ok() || url.rfind("https://", 0) != 0) return a; auto u = W(url); wchar_t host[256]{}, path[4096]{}; URL_COMPONENTS c{}; c.dwStructSize = sizeof c; c.lpszHostName = host; c.dwHostNameLength = 256; c.lpszUrlPath = path; c.dwUrlPathLength = 4096; if (!h.CrackUrl(u.c_str(), 0, 0, &c)) return a;
    struct Close { const Http& h; HINTERNET x; ~Close() { if (x) h.CloseHandle(x); } operator HINTERNET() const { return x; } };
    Close s{ h, h.Open(L"AnarchyChecker", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0) }; if (!s) return a; h.SetTimeouts(s, 8000, 8000, 15000, 15000); Close n{ h, h.Connect(s, host, c.nPort, 0) }; if (!n) return a;
    Close r{ h, h.OpenRequest(n, W(method).c_str(), path, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE) }; if (!r) return a; DWORD never = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP; h.SetOption(r, WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof never);
    const wchar_t* head = body.empty() ? L"Accept: application/vnd.github+json, */*\r\n" : L"Content-Type: application/json\r\n"; if (!h.SendRequest(r, head, (DWORD)-1, body.empty() ? nullptr : (void*)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0) || !h.ReceiveResponse(r, nullptr)) return a;
    DWORD code = 0, z = sizeof code; h.QueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &z, nullptr); std::vector<char> b(1 << 16); DWORD k = 0; while (true) { if (!h.ReadData(r, b.data(), (DWORD)b.size(), &k)) return a; if (!k) break; if (a.body.size() + k > most) return a; a.body.append(b.data(), k); if (got && !got(a.body.size())) return a; } a.status = (int)code; return a;
}

// ---- newer versions ----
static std::vector<int> parts(const std::string& v) { std::vector<int> r; for (size_t i = 0; i < v.size();) if (isdigit((u8)v[i])) { int n = 0; while (i < v.size() && isdigit((u8)v[i])) n = std::min(n * 10 + (v[i++] - '0'), 100000000); r.push_back(n); if (i < v.size() && v[i] != '.') break; i++; } else if (r.empty()) i++; else break; r.resize(4); return r; }
bool newer(const std::string& a, const std::string& b) { return parts(a) > parts(b); }
static constexpr const char* kHome = "https://github.com/Verqs000/ANARCHY-CHECKER/releases/download/";
std::optional<Release> readRelease(const std::string& t, const std::string& program, const std::string& have) {
    auto j = json::parse(t, nullptr, false); if (!j.is_object() || !j.contains("assets") || !j["assets"].is_array()) return {}; auto str = [](const json& x, const char* k) { auto i = x.find(k); return i != x.end() && i->is_string() ? i->get<std::string>() : std::string(); }; for (auto k : { "draft", "prerelease" }) if (j.contains(k) && j[k] != false) return {}; auto tag = str(j, "tag_name"); if (!newer(tag, have)) return {};
    for (auto& a : j["assets"]) { if (!a.is_object()) continue; auto n = str(a, "name"), u = str(a, "browser_download_url"), d = str(a, "digest"); if (n.rfind(program, 0) != 0 || n.size() < 5 || lower(n.substr(n.size() - 4)) != ".exe" || u.rfind(kHome, 0) != 0 || d.rfind("sha256:", 0) != 0 || d.size() != 71) continue; std::string h = d.substr(7); for (auto& c : h) c = (char)toupper((u8)c); while (!tag.empty() && !isdigit((u8)tag[0])) tag.erase(0, 1); return Release{ tag.substr(0, 20), u, h }; } return {};
}
std::optional<Release> findUpdate(const std::string& program, const std::string& have) { auto a = web("GET", "https://api.github.com/repos/Verqs000/ANARCHY-CHECKER/releases/latest"); return a.ok() ? readRelease(a.body, program, have) : std::nullopt; }
std::string swapProgram(const std::wstring& exe, const Bytes& f, const std::string& sha) {
    if (sha256(f.data(), f.size()) != sha) return "The download is damaged. Nothing was changed"; auto pe = Pe::parse(f.data(), f.size()); if (!pe || !pe->is64 || pe->dll) return "The download is not a program for this PC. Nothing was changed";
    auto fresh = exe + L".new", old = exe + L".old"; DeleteFileW(old.c_str()); if (!writeFileAtomic(fresh, f.data(), f.size()) || hashFile(fresh).sha256 != sha) { DeleteFileW(fresh.c_str()); return "The new version could not be saved next to this one. Move the program to your desktop and try again"; }
    if (!MoveFileExW(exe.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(fresh.c_str()); return "This version could not be moved aside. Nothing was changed"; } if (!MoveFileExW(fresh.c_str(), exe.c_str(), 0)) { MoveFileExW(old.c_str(), exe.c_str(), MOVEFILE_REPLACE_EXISTING); DeleteFileW(fresh.c_str()); return "The new version could not be put in place. Nothing was changed"; } return {};
}
void removeOld(const std::wstring& exe) { auto o = exe + L".old"; for (int i = 0; i < 20 && exists(o) && !DeleteFileW(o.c_str()); i++) Sleep(250); }
std::string update(const Release& r, const std::function<bool(size_t)>& got) {
    bool stopped = false; auto a = web("GET", r.url, "", 200u << 20, [&](size_t k) { stopped = !got(k); return !stopped; }); if (stopped || !got(a.body.size())) return "The update was stopped. Try again when nothing is running"; if (!a.ok()) return "The new version could not be downloaded. Try again later"; auto exe = exePath(); if (auto e = swapProgram(exe, Bytes(a.body.begin(), a.body.end()), r.sha256); !e.empty()) return e;
    STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION pi{}; auto c = L"\"" + exe + L"\" --updated"; if (!CreateProcessW(exe.c_str(), c.data(), nullptr, nullptr, FALSE, 0, nullptr, dirName(exe).c_str(), &si, &pi)) return "The new version is in place. Close this window and open it again"; CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return {};
}

// ---- Discord ----
bool discordAddress(const std::string& u) { size_t n = 0; for (auto p : { "https://discord.com/api/webhooks/", "https://discordapp.com/api/webhooks/" }) if (u.rfind(p, 0) == 0) n = strlen(p); if (!n || u.size() > 300) return false; auto s = u.find('/', n); if (s == std::string::npos || s - n < 15 || u.size() - s < 30) return false; for (size_t i = n; i < s; i++) if (!isdigit((u8)u[i])) return false; for (size_t i = s + 1; i < u.size(); i++) if (!isalnum((u8)u[i]) && u[i] != '_' && u[i] != '-') return false; return true; }
std::string discordText(const std::string& s) { std::string r; for (char c : s) { if ((u8)c < 32) c = ' '; if (strchr("\\*_`~|>@#[]()<:", c)) r += '\\'; r += c; } return r; }
std::vector<std::string> Herald::news(const std::vector<Player>& v, i64 now) {
    std::vector<std::string> r; for (auto& p : v) { bool fresh = !seen_.count(p.id); auto& s = seen_[p.id]; auto who = "**" + discordText(p.name) + "**"; if (fresh) r.push_back(who + " logged in" + (p.steamName.empty() ? "" : " (Steam: " + discordText(p.steamName) + ")") + (p.entry == Entry::Waiting ? ". Waiting to be let in" : p.entry == Entry::Refused ? ". Not let in" : ""));
        if (p.code != s.code) { s.code = p.code; s.ended = s.broken = s.silent = false; if (!p.code.empty()) r.push_back(who + " started a protected match"); } if (p.broken && !s.broken) { s.broken = true; r.push_back(":red_circle: " + who + ": the match record is not valid"); }
        bool quiet = !p.code.empty() && !p.ended && p.live && now - p.live > 30; if (quiet && !s.silent) r.push_back(":yellow_circle: " + who + " stopped answering during the match"); if (!quiet && s.silent && !p.ended) r.push_back(who + " answers again"); s.silent = quiet;
        for (auto& i : p.found) if (i.grade >= Grade::Strong && s.found.insert(i.group + "|" + i.name + "|" + i.verdict).second && s.found.size() <= 25) { auto n = i.name.substr(0, 80); if (n.find('\\') != std::string::npos) n = n.substr(n.rfind('\\') + 1); r.push_back(":red_circle: " + who + ": " + discordText(n) + ", " + discordText(i.verdict.substr(0, 80))); }
        if (p.ended && !s.ended) { s.ended = true; r.push_back(who + " finished the match. " + fmt("%d strong, %d to look at", p.count(Grade::Strong) + p.count(Grade::Proof), p.count(Grade::Look))); } } return r;
}
std::vector<std::string> discordMessages(const std::vector<std::string>& l) { std::vector<std::string> r; std::string t; auto flush = [&] { if (!t.empty()) r.push_back(json{ { "username", "Anarchy Host" }, { "content", t }, { "allowed_mentions", { { "parse", json::array() } } } }.dump(-1, ' ', false, json::error_handler_t::replace)); t.clear(); }; for (auto& x : l) { if (t.size() + x.size() > 1800) flush(); t += (t.empty() ? "" : "\n") + x.substr(0, 1700); } flush(); return r; }
}
