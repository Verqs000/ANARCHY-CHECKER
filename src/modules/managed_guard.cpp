// Mods and cheats for Gorilla Tag are .NET code. Whatever they are called and however they got in, Mono needs the assembly
// in memory, so this looks for assemblies by content and accepts only the ones Steam or Anarchy shipped.
#include "modules.h"
#include "../core/pe.h"
#include "../core/policy.h"
namespace anarchy {
namespace {
struct ManagedGuard : Module {
    ManagedGuard() : Module("managed-guard", "Mod and Script Check", "Finds every .NET assembly in the game, also ones that exist only in memory, and accepts only the game's own and the Anarchy guard.", 1, true) {}
    std::set<std::string> good, seen; std::map<std::string, std::wstring> names; std::set<std::wstring> files; std::set<u64> known; std::vector<Region> queue; size_t at = 0; u64 off = 0; Bytes buf; int approved = 0, bad = 0; bool firstDone = false; struct Wait { u64 at; size_t size; std::string hash; double due; }; std::vector<Wait> waiting;
    void attach(Engine& e, Session& s) override {
        good.clear(); seen.clear(); names.clear(); files.clear(); known.clear(); queue.clear(); waiting.clear(); at = 0; off = 0; approved = bad = 0; firstDone = false; buf.resize((1 << 20) + 4096);
        auto add = [&](const std::wstring& p, const WIN32_FIND_DATAW&) { if (extension(p) != L".dll") return; auto v = e.trust.evaluate(p); if (!v.trusted()) return; good.insert(v.sha256); names[lower(U(fileName(p)))] = p; }; walk(join(s.app.dir, L"Gorilla Tag_Data\\Managed"), 0, add); walk(join(s.app.dir, L"BepInEx"), 3, add);
    }
    static bool touchesGame(const Clr& c) { for (auto& r : c.assemblyRefs) for (auto p : { "UnityEngine", "Assembly-CSharp", "0Harmony", "BepInEx", "MonoMod", "Photon", "Fusion" }) if (r.rfind(p, 0) == 0) return true; return false; }
    void bad_(Engine& e, const std::string& sub, const std::string& n, const Clr& c, Evidence ev, const std::wstring& file) {
        bad++; e.report({ name, "unknown-assembly", sub, n + " is loaded in the game but is not part of it", .75, false, ev, file, {} }); if (touchesGame(c)) e.report({ name, "targets-game", sub, n + " is written against the game's own code", .6, false, ev, file, {} });
        if (!c.pinvokeModules.empty()) for (auto& p : c.pinvokes) if (p == "WriteProcessMemory" || p == "VirtualProtect" || p == "GetAsyncKeyState") { e.report({ name, "native-access", sub, n + " calls Windows directly (" + p + ")", .4, false, ev, file, {} }); break; }
    }
    void file(Engine& e, const std::wstring& p) { if (!files.insert(lower(p)).second) return; auto v = e.trust.evaluate(p); if (v.trusted()) { approved++; return; } auto b = readFile(p, 128u << 20); if (!b) return; auto pe = Pe::parse(b->data(), b->size()); if (!pe || !pe->managed) return; auto c = Clr::parse(*b); if (!c) return; seen.insert(v.sha256); bad_(e, "file:" + U(lower(p)), U(fileName(p)), *c, { {"path", U(p)}, {"trust", v.detail}, {"sha256", v.sha256} }, p); }
    void memory(Engine& e, Session& s, const Region& r, u64 a, const Pe& pe) {
        if (r.type == MEM_MAPPED && a == r.alloc) if (auto p = mappedPath(s.game, a); !p.empty()) { file(e, p); return; } if (pe.rawExtent < 0x400 || pe.rawExtent > (128u << 20)) return; Bytes img(pe.rawExtent); if (readMem(s.game, a, img.data(), img.size()) != img.size()) return; auto h = sha256(img.data(), img.size()); if (!seen.insert(h).second) return; if (good.count(h)) { approved++; return; }
        auto c = Clr::parse(img, true); if (!c || c->name.empty()) return; if (judge(*c, img.size()).kind == MemoryAssembly::Fine) { approved++; e.info(name, "loader-code", c->name + " is the Anarchy guard's own loader at work"); return; }
        waiting.push_back({ a, img.size(), h, nowSeconds() + policy::kSecondLookSeconds });     // it may be half-written or about to be reused: look again before saying anything
    }
    MemoryAssembly judge(const Clr& c, size_t size) {
        std::optional<Clr> t; if (auto i = names.find(lower(c.name) + ".dll"); i != names.end()) if (auto b = readFile(i->second)) t = Clr::parse(*b, true); return judgeMemoryAssembly(c, size, t ? &*t : nullptr, names.count("monomod.utils.dll") != 0);
    }
    void secondLook(Engine& e, Session& s) {
        for (size_t i = 0; i < waiting.size();) { auto w = waiting[i]; if (nowSeconds() < w.due) { i++; continue; } waiting.erase(waiting.begin() + i); Bytes img(w.size); std::optional<Clr> c;
            if (readMem(s.game, w.at, img.data(), img.size()) != img.size() || sha256(img.data(), img.size()) != w.hash || !(c = Clr::parse(img, true))) { seen.erase(w.hash); continue; }      // it changed: whatever is there now is read afresh
            auto v = judge(*c, w.size); if (v.kind == MemoryAssembly::Fine) { approved++; continue; } Evidence ev{ {"address", hexnum(w.at)}, {"size", std::to_string(w.size)}, {"sha256", w.hash}, {"where", "memory only, no file"}, {"compared", v.why} };
            if (v.kind == MemoryAssembly::Copy) { e.report({ name, "changed-copy", "copy:" + lower(c->name), "Memory holds a copy of " + c->name + " that differs from the original. Often a leftover the game no longer uses", .5, false, ev, {}, {} }); continue; }
            bad_(e, "assembly:" + w.hash.substr(0, 16), c->name, *c, ev, {}); }
    }
    void tick(Engine& e, Session& s) override {
        secondLook(e, s); s.refresh(3); for (auto& i : s.map.images) if (iends(i.path, L".dll") && !files.count(lower(i.path)) && (istarts(i.path, s.app.dir) || !istarts(i.path, windowsDir()))) { auto b = readFile(i.path, 128u << 20); auto pe = b ? Pe::parse(b->data(), b->size()) : std::nullopt; if (pe && pe->managed) file(e, i.path); else files.insert(lower(i.path)); }
        if (at >= queue.size()) { if (!queue.empty()) firstDone = true; queue.clear(); at = 0; off = 0; std::vector<Region> old; for (auto& r : s.map.regions) if (r.type != MEM_IMAGE && r.readable() && r.size >= 4096) (known.insert(r.base).second ? queue : old).push_back(r); queue.insert(queue.end(), old.begin(), old.end()); if (known.size() > 200000) known.clear(); }
        double until = nowSeconds() + (firstDone ? .012 : .035);          // new memory first, then a slow continuous re-check
        while (at < queue.size() && nowSeconds() < until) { auto& r = queue[at]; if (off >= r.size) { at++; off = 0; continue; } size_t want = (size_t)std::min<u64>(buf.size(), r.size - off), n = readMem(s.game, r.base + off, buf.data(), want), lim = std::min<size_t>(n, 1 << 20);
            for (const u8* p = buf.data(); n > 0x200 && (p = (const u8*)memchr(p, 'M', buf.data() + lim - p)); p++) { size_t k = p - buf.data(); if (k + 0x200 > n || p[1] != 'Z') continue; if (auto pe = Pe::parse(p, std::min<size_t>(4096, n - k)); pe && pe->managed) memory(e, s, r, r.base + off + k, *pe); } off += 1 << 20; }
        e.detail(*this, fmt("%d approved assemblies", approved) + (bad ? fmt(" · %d not allowed", bad) : "") + (firstDone ? "" : fmt(" · first memory pass %zu%%", queue.empty() ? 0 : at * 100 / queue.size())));
    }
};
}
std::unique_ptr<Module> makeManagedGuard() { return std::make_unique<ManagedGuard>(); }
}
