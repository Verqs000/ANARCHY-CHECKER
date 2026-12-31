// Answers two questions about the game and SteamVR without knowing any cheat:
//   1. Does every piece of running code come from a file Steam shipped or a publisher that is trusted?
//   2. Are the code bytes in memory still the bytes in that file?
#include "modules.h"
#include "../core/pe.h"
#include "../core/inject.h"
#include "../core/cheats.h"
#include <algorithm>
namespace anarchy {
namespace {
struct FileCode { Bytes file; std::optional<Pe> pe; std::vector<Pe::Dir> skip; };
struct Watched { bool decides = false; /* the game, or a program that decides what the game sees */ std::string label; bool game = false, jit = false; u32 pid = 0; Handle h; MemoryMap map; std::map<u64, std::wstring> paths; std::set<std::wstring> judged; std::set<u64> badRegions; std::map<u64, std::string> checkedImages; std::map<u64, std::pair<u64, double>> searched; size_t cursor = 0; double lastFull = 0; int images = 0, sections = 0; };
struct CodeGuard : Module {
    CodeGuard() : Module("code-guard", "Code Verification", "Checks that everything running inside Gorilla Tag and SteamVR comes from Steam or a trusted publisher, and that no code byte was changed.", 2, true) {}
    std::vector<Watched> w; double nextFind = 0; std::map<std::wstring, std::shared_ptr<FileCode>> files; double cacheBytes = 0; std::set<std::wstring> hooksNoted; std::set<u32> settingsRead;
    void attach(Engine&, Session& s) override { w.clear(); files.clear(); cacheBytes = 0; hooksNoted.clear(); settingsRead.clear(); nextFind = 0; Watched g; g.label = "Gorilla Tag"; g.game = g.jit = g.decides = true; g.pid = s.pid; HANDLE d = nullptr; DuplicateHandle(GetCurrentProcess(), s.game, GetCurrentProcess(), &d, 0, FALSE, DUPLICATE_SAME_ACCESS); g.h = Handle(d); w.push_back(std::move(g)); }
    void find(Engine& e) {
        w.erase(std::remove_if(w.begin(), w.end(), [](Watched& x) { return !x.game && WaitForSingleObject(x.h, 0) == WAIT_OBJECT_0; }), w.end());
        static const std::map<std::wstring, std::pair<const char*, bool>> names{ {L"vrserver.exe", {"SteamVR server", false}}, {L"vrcompositor.exe", {"SteamVR compositor", true}}, {L"vrmonitor.exe", {"SteamVR monitor", true}}, {L"vrdashboard.exe", {"SteamVR dashboard", true}} };
        for (auto& p : processes(true)) { auto n = names.find(lower(p.name)); if (n == names.end() || std::any_of(w.begin(), w.end(), [&](Watched& x) { return x.pid == p.pid; })) continue;
            Watched x; x.label = n->second.first; x.jit = n->second.second; x.decides = n->first != L"vrmonitor.exe" && n->first != L"vrdashboard.exe"; x.pid = p.pid; x.h = Handle(OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | SYNCHRONIZE, FALSE, p.pid)); if (!x.h) { e.info(name, "steamvr-unreadable", x.label + " could not be opened for checking"); continue; }
            if (!p.path.empty() && !e.trust.evaluate(p.path).trusted()) e.report({ name, "fake-steamvr", "file:" + U(lower(p.path)), "A program calling itself " + U(p.name) + " is running but is not Valve's", .92, true, { {"path", U(p.path)} }, p.path, {} }); w.push_back(std::move(x)); }
    }
    std::shared_ptr<FileCode> load(const std::wstring& p) { auto k = lower(p); if (auto i = files.find(k); i != files.end()) return i->second; auto c = std::make_shared<FileCode>(); if (auto b = readFile(p, 400u << 20)) { c->file = std::move(*b); c->pe = Pe::parse(c->file.data(), c->file.size()); if (c->pe) c->skip = mutableRanges(c->file, *c->pe); } if (cacheBytes > 300e6) { files.clear(); cacheBytes = 0; } cacheBytes += c->file.size(); return files[k] = c; }

    // Follows a patched jump to where it finally lands. 0 = not a jump.
    u64 landing(Watched& x, u64 at) {
        for (int hop = 0; hop < 6; hop++) { u8 b[32]{}; if (readMem(x.h, at, b, 16) < 14) return hop ? at : 0; u64 to = 0; int o = b[0] == 0x48 && b[1] == 0xFF && b[2] == 0x25 ? 1 : 0;
            if (b[0] == 0xE9) to = at + 5 + rd<int32_t>(b + 1); else if (b[0] == 0xEB) to = at + 2 + (int8_t)b[1]; else if (b[o] == 0xFF && b[o + 1] == 0x25) { u64 p = at + o + 6 + rd<int32_t>(b + o + 2); if (readMem(x.h, p, &to, 8) != 8) return at; }
            else if ((b[0] & 0xFE) == 0x48 && (b[1] & 0xF8) == 0xB8 && ((b[10] == 0xFF && (b[11] & 0xF8) == 0xE0) || (b[10] == 0x41 && b[11] == 0xFF) || (b[10] >= 0x50 && b[10] <= 0x57 && b[11] == 0xC3))) to = rd<u64>(b + 2);
            else if (b[0] == 0x68 && b[5] == 0xC7 && b[13] == 0xC3) to = (u64)rd<u32>(b + 1) | (u64)rd<u32>(b + 9) << 32; else return hop ? at : 0;
            if (!to) return at; at = to; } return at;
    }
    void judgeImage(Engine& e, Watched& x, const Image& i) {
        if (!x.judged.insert(lower(i.path) + (i.path.empty() ? std::to_wstring(i.base) : L"")).second) return; const std::string where = " inside " + x.label;
        if (i.path.empty()) { e.report({ name, "nameless-image", fmt("image:%u:%llx", x.pid, (unsigned long long)i.base), "Code with no file behind it is loaded" + where, .75, false, { {"address", hexnum(i.base)} }, {}, {} }); return; }
        if (!exists(i.path)) { x.judged.erase(lower(i.path)); if (!x.badRegions.insert(i.base).second) e.report({ name, "deleted-library", "file:" + U(lower(i.path)), U(fileName(i.path)) + " was loaded" + where + " and its file was then deleted", .7, false, { {"path", U(i.path)} }, i.path, {} }); return; }
        auto v = e.trust.evaluate(i.path); auto n = U(fileName(i.path)); if (v.fakeSignature) e.report({ name, "fake-signature", "file:" + U(lower(i.path)), n + where + " has a fake signature: it is " + v.detail, .8, false, { {"path", U(i.path)}, {"sha256", v.sha256} }, i.path, {} }); Evidence ev{ {"path", U(i.path)}, {"trust", v.detail}, {"sha256", v.sha256}, {"in", x.label} }; auto sub = "file:" + U(lower(i.path));
        if (v.trusted()) return;
        if (v.kind == Trust::Modified) { e.report({ name, "modified-file", sub, n + " was changed: it is not the file Steam shipped", .95, true, ev, i.path, {} }); return; }
        if (v.kind == Trust::SignedOther) { e.report({ name, "third-party-library", sub, n + " by " + v.publisher + " is loaded" + where, .2, false, ev, i.path, {} }); return; }
        auto f = load(i.path); if (f->pe && f->pe->managed && x.game) return;          // .NET assemblies are judged by the managed guard
        if (f->pe) if (auto k = knownCheat(f->file); !k.name.empty()) e.report({ name, "known-cheat", sub, n + where + " is the known cheat " + k.name, k.exact ? .9 : .8, false, ev, i.path, {} });
        e.report({ name, "unknown-library", sub, n + " is loaded" + where + ", but nobody trusted made it", x.decides ? .75 : .45, false, ev, i.path, {} });
        bool inWindows = istarts(i.path, windowsDir() + L"\\") && !isUserWritableLocation(i.path);   // the real one, or placed by an administrator: flag it, never close a match over one failed signature check
        if (!inWindows && exists(join(windowsDir() + L"\\System32", fileName(i.path)))) e.report({ name, "fake-windows-library", sub, n + " uses the name of a Windows library so the program loads it by mistake" + (x.decides ? "" : ". It is only in a SteamVR window, not in the game or the tracking, so the game stays open. Steam does not come with this file: ask what installed it"), x.decides ? .7 : .4, false, ev, i.path, {} });
        else if (isUserWritableLocation(i.path)) e.report({ name, "library-from-user-folder", sub, n + " was loaded from a download, temp or user folder", .5, false, ev, i.path, {} });
    }
    void verifyCode(Engine& e, Watched& x, const Image& i) {
        if (i.path.empty()) return; auto f = load(i.path); if (!f->pe || f->pe->managed) return; const Pe& pe = *f->pe;
        u8 head[1024]{}; if (readMem(x.h, i.base, head, sizeof head) == sizeof head) { auto m = Pe::parse(head, sizeof head); if (m && (m->timestamp != pe.timestamp || m->sizeOfImage != pe.sizeOfImage)) { auto v = e.trust.evaluate(i.path); if (v.trusted()) e.report({ name, "swapped-image", fmt("code:%u:", x.pid) + U(lower(fileName(i.path))), U(fileName(i.path)) + " in memory is not the file it claims to be (" + x.label + ")", .7, false, { {"path", U(i.path)} }, i.path, {} }); return; } }
        Bytes mem; for (auto& s : pe.sections) {
            if (s.writable()) continue; if (!s.exec()) { if (s.name == ".rdata" && (!x.jit || e.trust.isReference(i.path) || iends(i.path, L"\\vrclient_x64.dll"))) pointers(e, x, i, *f, s); continue; } auto want = relocatedSection(f->file, pe, s, i.base); if (want.empty()) continue; mem.resize(want.size()); if (readMem(x.h, i.base + s.rva, mem.data(), mem.size()) != mem.size()) continue; x.sections++;
            if (!memcmp(mem.data(), want.data(), mem.size())) continue; int runs = 0;
            for (size_t k = 0; k < mem.size() && runs < 40;) { if (mem[k] == want[k]) { k++; continue; } u32 rva = s.rva + (u32)k; auto sk = std::find_if(f->skip.begin(), f->skip.end(), [&](auto& d) { return rva >= d.rva && rva - d.rva < d.size; }); if (sk != f->skip.end()) { k += sk->rva + sk->size - rva; continue; }
                size_t end = k + 1, same = 0; for (size_t q = k + 1; q < mem.size() && same < 16; q++) { if (mem[q] != want[q]) { end = q + 1; same = 0; } else same++; } runs++; change(e, x, i, rva, mem.data() + k, want.data() + k, end - k); k = end + 16; }
        }
    }
    // Function-pointer tables and import tables: the quiet way to hook without touching a code byte.
    void pointers(Engine& e, Watched& x, const Image& i, const FileCode& f, const Section& s) {
        const Pe& pe = *f.pe; if (!pe.is64) return; auto want = relocatedSection(f.file, pe, s, i.base); if (want.empty()) return; Bytes mem(want.size()); if (readMem(x.h, i.base + s.rva, mem.data(), mem.size()) != mem.size()) return;
        auto& iat = pe.dir[12]; int bad = 0;
        for (size_t k = (8 - (s.rva & 7)) & 7; k + 8 <= mem.size() && bad < 3; k += 8) {
            u64 now = rd<u64>(&mem[k]), was = rd<u64>(&want[k]); if (now == was || !now) continue; u32 rva = s.rva + (u32)k; bool isImport = iat.rva && rva >= iat.rva && rva - iat.rva < iat.size;
            auto old = x.map.image(was); if (!isImport && !(old && old->base == i.base)) continue; auto r = x.map.region(now); if (!r || !r->exec()) continue; auto ti = x.map.image(now); std::string what;
            if (ti) { if (!isImport && ti->base == i.base) continue; auto v = e.trust.evaluate(ti->path); if (v.trusted() || v.kind == Trust::SignedOther) continue; what = U(fileName(ti->path)); } else what = "code that belongs to no file";
            bad++; e.report({ name, "pointer-hook", fmt("code:%u:", x.pid) + lower(U(fileName(i.path))), "A function pointer of " + U(fileName(i.path)) + " in " + x.label + " was redirected to " + what, .8, false, { {"library", U(i.path)}, {"offset", hexnum(rva)}, {"target", hexnum(now)} }, ti ? ti->path : L"", {} }); }
    }
    void change(Engine& e, Watched& x, const Image& i, u32 rva, const u8* now, const u8* was, size_t n) {
        u64 at = i.base + rva; u64 to = 0; for (int back = 0; back <= 2 && !to; back++) to = landing(x, at - back);   // the first byte of a jump can equal the original
        const Image* ti = to ? x.map.image(to) : nullptr; auto lib = U(fileName(i.path)); std::string sub = fmt("code:%u:", x.pid) + lower(lib); Evidence ev{ {"library", U(i.path)}, {"offset", hexnum(rva)}, {"now", hex(now, std::min<size_t>(n, 16))}, {"original", hex(was, std::min<size_t>(n, 16))}, {"in", x.label} }; { auto f = load(i.path); if (f->pe) { u32 best = 0; for (auto& [fn, a] : exports(f->file, *f->pe)) if (a <= rva && a >= best && rva - a < 0x400) { best = a; ev["function"] = fn; } } }
        if (to) ev["jumpsTo"] = ti ? U(ti->path) : hexnum(to); if (ti) { auto v = e.trust.evaluate(ti->path); if (v.trusted() || v.kind == Trust::SignedOther) { if (hooksNoted.insert(i.path + L">" + ti->path).second) e.info(name, "known-hook", U(fileName(ti->path)) + " (" + v.detail + ") adjusts " + lib + " in " + x.label, ev); return; }
            e.report({ name, "hooked-by-unknown", sub, "A function of " + lib + " in " + x.label + " was redirected into " + U(fileName(ti->path)), .85, false, ev, ti->path, {} }); return; }
        auto r = to ? x.map.region(to) : nullptr; if (r && r->exec()) { e.report({ name, "hooked-by-hidden-code", sub, "A function of " + lib + " in " + x.label + " was redirected into code that belongs to no file", .8, false, ev, {}, {} }); return; }
        bool core = e.trust.isReference(i.path); e.report({ name, "code-changed", sub, fmt("%zu code byte(s) of ", n) + lib + " in " + x.label + " were changed in memory", core ? .75 : !x.decides || icontains(i.path, L"\\System32\\DriverStore\\") ? .2 : .4, false, ev, {}, {} });
    }
    void hiddenCode(Engine& e, Watched& x) {
        Bytes b(4096); for (auto& r : x.map.regions) { if (r.type == MEM_IMAGE || !r.exec() || !r.readable()) continue; if (x.badRegions.count(r.base)) continue; size_t n = readMem(x.h, r.base, b.data(), 4096); auto pe = Pe::parse(b.data(), n); std::string sub = fmt("memory:%u:%llx", x.pid, (unsigned long long)r.alloc); Evidence ev{ {"address", hexnum(r.base)}, {"size", std::to_string(r.size)}, {"protection", hexnum(r.protect)}, {"in", x.label} };
            if (pe && !pe->managed) { x.badRegions.insert(r.base); e.report({ name, "hidden-library", sub, "A whole library was copied into " + x.label + " without Windows knowing (manual mapping)", .95, true, ev, {}, {} }); }
            else if (!x.jit) { x.badRegions.insert(r.base); if (std::all_of(b.begin(), b.begin() + n, [](u8 c) { return !c; })) continue; e.report({ name, "hidden-code", sub, "Executable memory that belongs to no file was found in " + x.label, r.size >= 0x10000 ? .65 : .2, false, ev, {}, {} }); } }
        for (auto& t : threads(x.pid)) { if (!t.start || x.map.image(t.start)) continue; auto r = x.map.region(t.start); if (!r || !r->exec()) continue; e.report({ name, "hidden-thread", fmt("memory:%u:%llx", x.pid, (unsigned long long)r->alloc), "A thread in " + x.label + " was started from code that belongs to no file", .75, false, { {"thread", std::to_string(t.tid)}, {"start", hexnum(t.start)}, {"in", x.label} }, {}, {} }); }
    }
    /// Mapped code whose header was wiped, also between the code a game's engine makes for itself. Every block is looked at again after a minute or when it grows.
    void wiped(Engine& e, Watched& x) {
        struct Block { u64 size = 0; bool exec = false; std::vector<const Region*> r; }; std::map<u64, Block> all; for (auto& r : x.map.regions) { if (r.type == MEM_IMAGE) continue; auto& b = all[r.alloc]; b.exec |= r.exec(); b.size += r.size; if (r.readable()) b.r.push_back(&r); } double now = nowSeconds(), until = now + .012; auto win = lower(windowsDir()) + L"\\"; std::map<u64, int> known; Bytes m;
        auto lib = [&](u64 a) { auto i = x.map.image(a); if (!i) return -1; auto k = known.find(i->base); if (k == known.end()) k = known.emplace(i->base, istarts(i->path, win) ? (int)known.size() : -1).first; if (k->second < 0) return -1; auto r = x.map.region(a); return r && r->exec() ? k->second : -1; };
        for (auto i = x.searched.begin(); i != x.searched.end();) i = all.count(i->first) ? std::next(i) : x.searched.erase(i);
        for (auto& [at, b] : all) { if (!b.exec) continue; auto& d = x.searched[at]; if (d.first == b.size && now - d.second < 60) continue; if (nowSeconds() > until) break; d = { b.size, now }; u64 left = 16u << 20; for (auto r : b.r) { if (!left) break; m.resize((size_t)std::min(r->size, left)); left -= m.size(); size_t n = readMem(x.h, r->base, m.data(), m.size()); m.resize(n); auto f = findImportList(m, r->base, lib); if (!f.found()) continue;
            e.report({ name, "wiped-library", fmt("memory:%u:%llx", x.pid, (unsigned long long)at), "Code was put into " + x.label + " with its name and header wiped. It brings its own list of Windows functions, as injected libraries do", .8, false, { {"address", hexnum(at)}, {"size", std::to_string(b.size)}, {"functions", std::to_string(f.functions)}, {"libraries", std::to_string(f.libraries)}, {"in", x.label} }, {}, {} }); break; } }
    }
    void tick(Engine& e, Session& s) override {
        if (nowSeconds() > nextFind) { find(e); nextFind = nowSeconds() + 5; } int libs = 0, sec = 0; bool unread = false;
        for (auto& x : w) if (settingsRead.insert(x.pid).second) for (auto& [k, val] : plantedSettings(x.h)) e.report({ name, "planted-setting", fmt("environment:%u", x.pid), x.label + " was started with a setting that loads other code or changes where SteamVR looks: " + U(k), x.decides ? .7 : .4, false, { {"setting", U(k)}, {"value", U(val).substr(0, 300)}, {"in", x.label} }, {}, {} });
        for (auto& x : w) { if (x.game) { s.refresh(); x.map = s.map; } else x.map = MemoryMap::capture(x.h, x.paths); if (x.map.images.empty()) { unread = true; continue; } for (auto& i : x.map.images) judgeImage(e, x, i); hiddenCode(e, x); wiped(e, x);
            // Code bytes: at most 25 ms per process per pass, continuing where the last pass stopped, so it never costs the game a frame.
            double until = nowSeconds() + .025; size_t n = x.map.images.size(); for (size_t k = 0; k < n && nowSeconds() < until; k++) { auto& i = x.map.images[x.cursor++ % n]; verifyCode(e, x, i); } libs += (int)n; sec += x.sections; }
        if (unread && !w.empty() && w[0].map.images.empty()) throw std::runtime_error("the game's memory cannot be read"); e.detail(*this, fmt("%zu programs · %d libraries · %d code sections compared", w.size(), libs, sec), unread);
    }
    void detach(Engine&, Session&) override { w.clear(); files.clear(); }
};
}
std::unique_ptr<Module> makeCodeGuard() { return std::make_unique<CodeGuard>(); }
}
