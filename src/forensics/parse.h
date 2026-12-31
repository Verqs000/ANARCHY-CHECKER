// Decoders for the records Windows keeps. Pure functions over bytes and text, bounds-checked, covered by tests.
#pragma once
#include "../core/util.h"
namespace anarchy::fx {
std::wstring rot13(std::wstring s);
struct Shim { std::wstring path; i64 modified = 0; }; std::vector<Shim> parseShimCache(const Bytes& d);
struct Prefetch { std::wstring exe; u32 hash = 0, runs = 0; std::vector<i64> times; std::vector<std::wstring> files; }; std::optional<Prefetch> parsePrefetch(Bytes d); u32 prefetchNameHash(const std::wstring& pf);
struct UserAssist { u32 runs = 0; i64 last = 0; }; UserAssist parseUserAssist(const Bytes& d);
struct Usn { std::wstring name; u32 reason = 0; i64 time = 0; u64 file = 0, parent = 0; }; void parseUsn(const u8* p, size_t n, const std::function<void(const Usn&)>& f);
struct Recycled { std::wstring path; i64 deleted = 0; u64 size = 0; }; std::optional<Recycled> parseRecycled(const Bytes& d);
struct WinEvent { u32 id = 0; i64 time = 0; std::string provider; std::map<std::string, std::string> data; std::string at(const char* k) const { auto i = data.find(k); return i == data.end() ? "" : i->second; } }; WinEvent parseEvent(const std::string& xml);
/// An item list is a chain of sizes. Checked before Windows is asked to read it.
inline bool wellFormedIdList(const Bytes& b) { size_t a = 0; while (a + 2 <= b.size()) { u16 n = rd<u16>(&b[a]); if (!n) return a > 0; if (n < 3 || a + n > b.size()) return false; a += n; } return false; }
std::string command(const std::string& line, int& level);            // what a typed command does to the evidence; level 0 = nothing
class Hive { public: static std::optional<Hive> open(Bytes d); struct Key { u32 at = 0; std::wstring name; i64 written = 0; }; Key root() const; std::vector<Key> keys(const Key& k) const; std::optional<Key> find(const std::wstring& path) const; std::map<std::wstring, std::wstring> values(const Key& k) const; bool dirty = false;
private: Bytes d_; u32 root_ = 0; i64 cell(u32 off, u32 need) const; std::optional<Key> key(u32 off) const; void list(u32 off, int depth, std::vector<Key>& out) const; };
/// The word in a name that marks a cheat tool. A hint only: nothing is judged by name alone.
std::string toolWord(const std::wstring& name);
}
