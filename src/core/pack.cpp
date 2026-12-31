#include "pack.h"
#include <array>
#include <cstring>
namespace anarchy {
std::string hideNames(std::string t, const std::wstring& user, const std::wstring& pc) {
    auto swap = [&](const std::string& what, const char* with, bool word) { if (what.size() < 2) return; auto low = lower(t), w = lower(what); std::string out; size_t a = 0; auto letter = [](char c) { return isalnum((unsigned char)c) || c == '_' || (unsigned char)c > 127; }; for (size_t i; (i = low.find(w, a)) != std::string::npos;) { bool whole = !word || ((!i || !letter(t[i - 1])) && (i + w.size() >= t.size() || !letter(t[i + w.size()]))); out.append(t, a, i - a); if (whole) out += with; else out.append(t, i, w.size()); a = i + w.size(); } out.append(t, a); t = std::move(out); };
    swap("\\Users\\" + U(user), "\\Users\\(user)", false); swap("\\\\Users\\\\" + U(user), "\\\\Users\\\\(user)", false); swap("/Users/" + U(user), "/Users/(user)", false); if (user.size() >= 4) swap(U(user), "(user)", true); if (pc.size() >= 4) swap(U(pc), "(pc)", true);
    // Folders of other Windows accounts carry names too.
    std::string out, low = lower(t); size_t a = 0; for (size_t i; (i = low.find("users", a)) != std::string::npos;) { size_t b = i + 5, e = b; while (e < t.size() && (t[e] == '\\' || t[e] == '/')) e++; bool path = e > b && i && (t[i - 1] == '\\' || t[i - 1] == '/'); size_t n = e; while (path && n < t.size() && !strchr("\\/:*?\"<>|\r\n", t[n])) n++; auto who = low.substr(e, n - e); if (!path || n == e || n >= t.size() || (t[n] != '\\' && t[n] != '/') || who[0] == '(' || who == "public" || who == "default") { out.append(t, a, e - a); a = e; continue; } out.append(t, a, e - a); out += "(other user)"; a = n; } out.append(t, a); return out;
}
Bytes makeZip(const std::vector<std::pair<std::string, std::string>>& files) {
    static const auto table = [] { std::array<u32, 256> r{}; for (u32 i = 0; i < 256; i++) { u32 c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >> 1) : c >> 1; r[i] = c; } return r; }(); Bytes z, dir; auto n = [](Bytes& b, u64 v, int size) { while (size--) { b.push_back((u8)v); v >>= 8; } }; SYSTEMTIME s; GetLocalTime(&s); u32 stamp = (u32)((s.wYear - 1980) << 9 | s.wMonth << 5 | s.wDay) << 16 | (s.wHour << 11 | s.wMinute << 5 | s.wSecond / 2);
    for (auto& [name, data] : files) { u32 c = ~0u; for (u8 b : data) c = table[(c ^ b) & 255] ^ (c >> 8); c = ~c; u32 at = (u32)z.size(); auto common = [&](Bytes& b) { n(b, 20, 2); n(b, 0x800, 2); n(b, 0, 2); n(b, stamp, 4); n(b, c, 4); n(b, data.size(), 4); n(b, data.size(), 4); n(b, name.size(), 2); n(b, 0, 2); }; n(z, 0x04034b50, 4); common(z); z.insert(z.end(), name.begin(), name.end()); z.insert(z.end(), data.begin(), data.end()); n(dir, 0x02014b50, 4); n(dir, 20, 2); common(dir); n(dir, 0, 6); n(dir, 0, 4); n(dir, at, 4); dir.insert(dir.end(), name.begin(), name.end()); }
    u32 start = (u32)z.size(); z.insert(z.end(), dir.begin(), dir.end()); n(z, 0x06054b50, 4); n(z, 0, 4); n(z, files.size(), 2); n(z, files.size(), 2); n(z, dir.size(), 4); n(z, start, 4); n(z, 0, 2); return z;
}
}
