#include "pe.h"
#include <algorithm>
namespace anarchy {
std::optional<Pe> Pe::parse(const u8* p, size_t n) {
    if (n < 0x100 || p[0] != 'M' || p[1] != 'Z') return {};
    u32 h = rd<u32>(p + 0x3C); if (h < 4 || h > n || n - h < 24 + 96 || rd<u32>(p + h) != 0x4550) return {};
    Pe r; r.machine = rd<u16>(p + h + 4); if (r.machine != 0x8664 && r.machine != 0x14C && r.machine != 0xAA64) return {};
    u32 count = rd<u16>(p + h + 6), optSize = rd<u16>(p + h + 20); r.timestamp = rd<u32>(p + h + 8); r.dll = rd<u16>(p + h + 22) & 0x2000;
    const u32 o = h + 24; u16 magic = rd<u16>(p + o); if (magic != 0x20B && magic != 0x10B) return {}; r.is64 = magic == 0x20B;
    const u32 dirAt = o + (r.is64 ? 112 : 96); if (dirAt > n || count == 0 || count > 96) return {};
    r.entry = rd<u32>(p + o + 16); r.imageBase = r.is64 ? rd<u64>(p + o + 24) : rd<u32>(p + o + 28);
    r.sizeOfImage = rd<u32>(p + o + 56); r.sizeOfHeaders = rd<u32>(p + o + 60); if (!r.sizeOfImage || r.sizeOfImage > 0x7FFFFFFF) return {};
    u32 dirs = std::min<u32>(rd<u32>(p + dirAt - 4), 16);
    for (u32 i = 0; i < dirs && dirAt + (i + 1) * 8 <= n; i++) r.dir[i] = { rd<u32>(p + dirAt + i * 8), rd<u32>(p + dirAt + i * 8 + 4) };
    r.managed = r.dir[14].rva && r.dir[14].size; r.rawExtent = r.sizeOfHeaders;
    u64 at = (u64)o + optSize;
    for (u32 i = 0; i < count; i++, at += 40) {
        if (at + 40 > n) break; const u8* s = p + at; Section x;
        x.name.assign((const char*)s, strnlen((const char*)s, 8)); x.vsize = rd<u32>(s + 8); x.rva = rd<u32>(s + 12); x.rawSize = rd<u32>(s + 16); x.raw = rd<u32>(s + 20); x.flags = rd<u32>(s + 36);
        if (x.rawSize && (u64)x.raw + x.rawSize < 0xFFFFFFFF) r.rawExtent = std::max(r.rawExtent, x.raw + x.rawSize);
        r.sections.push_back(x);
    }
    if (r.sections.empty()) return {}; return r;
}
const Section* Pe::sectionAt(u32 rva) const { for (auto& s : sections) if (rva >= s.rva && rva - s.rva < std::max(s.vsize, s.rawSize)) return &s; return nullptr; }
u32 Pe::rvaToRaw(u32 rva) const { if (rva < sizeOfHeaders) return rva; auto s = sectionAt(rva); return s && rva - s->rva < s->rawSize ? rva - s->rva + s->raw : 0; }
static std::string cstr(const Bytes& f, u64 at, size_t max = 512) { if (at >= f.size()) return {}; size_t n = strnlen((const char*)f.data() + at, std::min(max, f.size() - (size_t)at)); return { (const char*)f.data() + at, n }; }
template<class T> static T get(const Bytes& f, u64 at) { return at + sizeof(T) <= f.size() ? rd<T>(f.data() + at) : T{}; }

std::vector<Import> imports(const Bytes& f, const Pe& pe) {
    std::vector<Import> out; if (!pe.dir[1].rva) return out; const u32 sz = pe.is64 ? 8 : 4;
    for (u32 d = pe.dir[1].rva, k = 0; k < 1024; k++, d += 20) {
        u32 at = pe.rvaToRaw(d); if (!at || at + 20 > f.size()) break;
        u32 ilt = get<u32>(f, at), nameRva = get<u32>(f, at + 12), iat = get<u32>(f, at + 16); if (!nameRva && !iat) break; if (!ilt) ilt = iat;
        std::string dll = lower(cstr(f, pe.rvaToRaw(nameRva)));
        for (u32 i = 0; i < 8192; i++) {
            u32 t = pe.rvaToRaw(ilt + i * sz); if (!t) break; u64 v = pe.is64 ? get<u64>(f, t) : get<u32>(f, t); if (!v) break;
            Import m; m.dll = dll; m.iatRva = iat + i * sz;
            if (v >> (pe.is64 ? 63 : 31)) m.name = fmt("#%u", (unsigned)(v & 0xFFFF)); else m.name = cstr(f, (u64)pe.rvaToRaw((u32)v) + 2);
            out.push_back(std::move(m));
        }
    }
    return out;
}
std::map<std::string, u32> exports(const Bytes& f, const Pe& pe) {
    std::map<std::string, u32> r; u32 e = pe.rvaToRaw(pe.dir[0].rva); if (!pe.dir[0].rva || !e) return r;
    u32 names = std::min<u32>(get<u32>(f, e + 24), 65536), fn = pe.rvaToRaw(get<u32>(f, e + 28)), nm = pe.rvaToRaw(get<u32>(f, e + 32)), od = pe.rvaToRaw(get<u32>(f, e + 36));
    if (!fn || !nm || !od) return r;
    for (u32 i = 0; i < names; i++) { u32 rva = get<u32>(f, fn + 4ull * get<u16>(f, od + 2ull * i)); if (!rva || (rva >= pe.dir[0].rva && rva - pe.dir[0].rva < pe.dir[0].size)) continue; r[cstr(f, pe.rvaToRaw(get<u32>(f, nm + 4ull * i)))] = rva; }
    return r;
}
Bytes relocatedSection(const Bytes& f, const Pe& pe, const Section& s, u64 base) {
    u32 n = std::min(s.vsize ? s.vsize : s.rawSize, s.rawSize); if (!n || (u64)s.raw + n > f.size()) return {};
    Bytes out(f.begin() + s.raw, f.begin() + s.raw + n); const u64 delta = base - pe.imageBase; if (!delta) return out;
    u32 at = pe.dir[5].rva, end = at + pe.dir[5].size; if (!at) return {};      // moved without relocation data: cannot reproduce
    while (at + 8 <= end) {
        u32 r = pe.rvaToRaw(at); if (!r) break; u32 page = get<u32>(f, r), size = get<u32>(f, r + 4); if (size < 8 || size > end - at) break;
        for (u32 i = 8; i + 2 <= size; i += 2) {
            u16 e = get<u16>(f, r + i); u32 rva = page + (e & 0xFFF); int t = e >> 12; int w = t == 10 ? 8 : t == 3 ? 4 : 0;
            // a relocation may straddle nothing here: compilers never split a pointer across sections
            if (!w || rva < s.rva || (u64)rva - s.rva + w > n) continue; u8* q = out.data() + (rva - s.rva);
            if (w == 8) { u64 v = rd<u64>(q) + delta; memcpy(q, &v, 8); } else { u32 v = rd<u32>(q) + (u32)delta; memcpy(q, &v, 4); }
        }
        at += size;
    }
    return out;
}
std::vector<Pe::Dir> mutableRanges(const Bytes& f, const Pe& pe) {
    std::vector<Pe::Dir> r; if (pe.dir[12].rva) r.push_back(pe.dir[12]);                          // import address table
    if (pe.dir[13].rva) for (u32 d = pe.dir[13].rva, k = 0; k < 256; k++, d += 32) {               // delay-load address tables
        u32 at = pe.rvaToRaw(d); if (!at || !get<u32>(f, at + 4)) break; u32 iat = get<u32>(f, at + 12), n = 0; const u32 w = pe.is64 ? 8 : 4;
        while (n < 8192) { u32 t = pe.rvaToRaw(iat + n * w); if (!t || !(pe.is64 ? get<u64>(f, t) : get<u32>(f, t))) break; n++; } r.push_back({ iat, n * w });
    }
    if (u32 lc = pe.rvaToRaw(pe.dir[10].rva); pe.dir[10].rva && lc && pe.is64) {
        auto field = [&](u32 off) { if (get<u32>(f, lc) >= off + 8) if (u64 va = get<u64>(f, lc + off); va > pe.imageBase && va - pe.imageBase < pe.sizeOfImage) r.push_back({ (u32)(va - pe.imageBase), 8 }); };
        field(0x58); field(0x70); field(0x78);                                                       // security cookie, CFG check + dispatch pointers
    }
    return r;
}

// ------------------------------------------------------------------ .NET metadata (ECMA-335)
namespace {
struct Meta {
    const Bytes& f; const Pe& pe; bool ok = false; u64 tables = 0, strings = 0, blob = 0, us = 0, guid = 0; u32 stringsN = 0, blobN = 0, usN = 0, guidN = 0;
    u32 rows[64]{}; u64 at[64]{}; u32 size[64]{}; int sw = 2, gw = 2, bw = 2;
    int idx(int t) const { return rows[t] > 0xFFFF ? 4 : 2; }
    int coded(std::initializer_list<int> ts, int bits) const { u32 m = 0; for (int t : ts) m = std::max(m, rows[t]); return m >= (1u << (16 - bits)) ? 4 : 2; }
    u32 val(u64 p, int w) const { return w == 4 ? get<u32>(f, p) : get<u16>(f, p); }
    std::string str(u32 i) const { return i < stringsN ? cstr(f, strings + i, stringsN - i) : std::string(); }
    int tdor() const { return coded({ 2, 1, 27 }, 2); }
    Meta(const Bytes& file, const Pe& p) : f(file), pe(p) {
        u32 cor = pe.rvaToRaw(pe.dir[14].rva); if (!cor) return; u32 md = pe.rvaToRaw(get<u32>(f, cor + 8)); if (!md || get<u32>(f, md) != 0x424A5342) return;
        u32 vlen = get<u32>(f, md + 12); if (vlen > 255) return; u64 q = (u64)md + 16 + vlen; u32 streams = get<u16>(f, q + 2); q += 4; if (streams > 16) return;
        for (u32 i = 0; i < streams; i++) {
            u64 off = (u64)md + get<u32>(f, q); u32 n = get<u32>(f, q + 4); std::string name = cstr(f, q + 8, 32); q += 8 + ((name.size() + 4) & ~3ull); if (off + n > f.size()) return;
            if (name == "#~" || name == "#-") tables = off; else if (name == "#Strings") { strings = off; stringsN = n; } else if (name == "#Blob") { blob = off; blobN = n; } else if (name == "#US") { us = off; usN = n; } else if (name == "#GUID") { guid = off; guidN = n; }
        }
        if (!tables) return; u8 heap = get<u8>(f, tables + 6); sw = heap & 1 ? 4 : 2; gw = heap & 2 ? 4 : 2; bw = heap & 4 ? 4 : 2;
        u64 valid = get<u64>(f, tables + 8); u64 r = tables + 24; for (int t = 0; t < 64; t++) if (valid >> t & 1) { rows[t] = get<u32>(f, r); r += 4; if (rows[t] > 1u << 24) return; }
        const int hca = coded({ 6, 4, 1, 2, 8, 9, 10, 0, 14, 23, 20, 17, 26, 27, 32, 35, 38, 39, 40, 42, 44, 43 }, 5), mdr = coded({ 6, 10 }, 1), rs = coded({ 0, 26, 35, 1 }, 2), mrp = coded({ 2, 1, 26, 6, 27 }, 3), impl = coded({ 38, 35, 39 }, 2);
        const int sz[45] = { 2 + sw + 3 * gw, rs + 2 * sw, 4 + 2 * sw + tdor() + idx(4) + idx(6), idx(4), 2 + sw + bw, idx(6), 8 + sw + bw + idx(8), idx(8), 4 + sw, idx(2) + tdor(), mrp + sw + bw,
            2 + coded({ 4, 8, 23 }, 2) + bw, hca + coded({ 6, 10 }, 3) + bw, coded({ 4, 8 }, 1) + bw, 2 + coded({ 2, 6, 32 }, 2) + bw, 6 + idx(2), 4 + idx(4), bw, idx(2) + idx(20), idx(20), 2 + sw + tdor(), idx(2) + idx(23), idx(23), 2 + sw + bw,
            2 + idx(6) + coded({ 20, 23 }, 1), idx(2) + 2 * mdr, sw, bw, 2 + coded({ 4, 6 }, 1) + sw + idx(26), 4 + idx(4), 8, 4, 16 + bw + 2 * sw, 4, 12, 12 + 2 * bw + 2 * sw, 4 + idx(35), 12 + idx(35), 4 + sw + bw, 8 + 2 * sw + impl, 8 + sw + impl, 2 * idx(2), 4 + coded({ 2, 6 }, 1) + sw, mdr + bw, idx(42) + tdor() };
        for (int t = 0; t < 64; t++) { if (!rows[t]) continue; if (t > 44) return; at[t] = r; size[t] = sz[t]; r += (u64)rows[t] * sz[t]; if (r > f.size()) return; }
        ok = true;
    }
    u64 row(int t, u32 i) const { return at[t] + (u64)i * size[t]; }                // i is 0-based
    std::string typeRef(u32 i) const { if (i >= rows[1]) return {}; int rs = coded({ 0, 26, 35, 1 }, 2); u64 p = row(1, i) + rs; auto ns = str(val(p + sw, sw)), n = str(val(p, sw)); return ns.empty() ? n : ns + "." + n; }
};
// operand size per single-byte IL opcode: 9 = switch, 0xF = unknown; bit 0x40 = operand is a metadata token
u8 ilOperand(u16 op) {
    if (op >= 0xFE00) { u8 b = op & 0xFF; if (b == 6 || b == 7 || b == 0x15 || b == 0x16 || b == 0x1C) return 4 | 0x40; if (b >= 9 && b <= 0xE) return 2; if (b == 0x12 || b == 0x19) return 1; return b <= 5 || b == 0xF || b == 0x11 || b == 0x13 || b == 0x14 || b == 0x17 || b == 0x18 || b == 0x1A || b == 0x1D || b == 0x1E ? 0 : 0xF; }
    if ((op >= 0x0E && op <= 0x13) || op == 0x1F || (op >= 0x2B && op <= 0x37) || op == 0xDE) return 1;
    if (op == 0x20 || op == 0x22 || (op >= 0x38 && op <= 0x44) || op == 0xDD) return 4;
    if (op == 0x21 || op == 0x23) return 8; if (op == 0x45) return 9;
    if ((op >= 0x27 && op <= 0x29) || (op >= 0x6F && op <= 0x75) || op == 0x79 || (op >= 0x7B && op <= 0x81) || op == 0x8C || op == 0x8D || op == 0x8F || (op >= 0xA3 && op <= 0xA5) || op == 0xC2 || op == 0xC6 || op == 0xD0) return 4 | 0x40;
    if (op == 0x24 || op == 0x77 || op == 0x78 || (op >= 0xA6 && op <= 0xB2) || (op >= 0xBB && op <= 0xC1) || op == 0xC4 || op == 0xC5 || (op >= 0xC7 && op <= 0xCF) || (op >= 0xE1 && op <= 0xFD)) return 0xF;
    return 0;
}
Bytes ilOf(const Bytes& f, u32 raw) {
    if (!raw || raw >= f.size()) return {}; u8 h = f[raw]; u64 code; u32 n;
    if ((h & 3) == 2) { code = raw + 1; n = h >> 2; } else if ((h & 3) == 3) { code = raw + 12; n = get<u32>(f, raw + 4); } else return {};
    if (n > (64u << 20) || code + n > f.size()) return {}; return { f.begin() + code, f.begin() + code + n };
}
Bytes blankTokens(Bytes il) {
    const u32 n = (u32)il.size(); for (u32 i = 0; i < n;) { u16 op = il[i++]; if (op == 0xFE && i < n) op = 0xFE00 | il[i++]; u8 k = ilOperand(op); if (k == 0xF) break;
        if (k == 9) { if (i + 4 > n) break; u32 c = rd<u32>(il.data() + i); if (c > (n - i) / 4) break; i += 4 + 4 * c; continue; }
        if ((k & 0x40) && i + 4 <= n) memset(il.data() + i, 0, 4); i += k & 0xF; }
    return il;
}
std::string bodyHash(const Bytes& f, u32 raw) { auto il = ilOf(f, raw); if (il.empty()) return {}; il = blankTokens(std::move(il)); return sha256(il.data(), il.size()); }
}
std::optional<Clr> Clr::parse(const Bytes& f, bool methods) {
    auto pe = Pe::parse(f.data(), f.size()); if (!pe || !pe->managed) return {}; Meta m(f, *pe); if (!m.ok) return {}; Clr r;
    if (m.rows[0]) { u32 g = m.val(m.row(0, 0) + 2 + m.sw, m.gw); r.name = m.str(m.val(m.row(0, 0) + 2, m.sw)); if (g && (u64)g * 16 <= m.guidN) r.mvid = hex(f.data() + m.guid + (g - 1) * 16, 16); }
    if (m.rows[32]) { r.isAssembly = true; r.name = m.str(m.val(m.row(32, 0) + 16 + m.bw, m.sw)); }
    for (u32 i = 0; i < m.rows[35]; i++) r.assemblyRefs.push_back(m.str(m.val(m.row(35, i) + 12 + m.bw, m.sw)));
    for (u32 i = 0; i < m.rows[1]; i++) r.typeRefs.push_back(m.typeRef(i));
    const int mrp = m.coded({ 2, 1, 26, 6, 27 }, 3);
    for (u32 i = 0; i < m.rows[10]; i++) { u64 p = m.row(10, i); u32 par = m.val(p, mrp); std::string owner = (par & 7) == 1 && par >> 3 ? m.typeRef((par >> 3) - 1) : ""; r.memberRefs.push_back(owner + "::" + m.str(m.val(p + mrp, m.sw))); }
    for (u32 i = 0; i < m.rows[26]; i++) r.pinvokeModules.push_back(lower(m.str(m.val(m.row(26, i), m.sw))));
    for (u32 i = 0; i < m.rows[28]; i++) r.pinvokes.push_back(m.str(m.val(m.row(28, i) + 2 + m.coded({ 4, 6 }, 1), m.sw)));
    if (methods) {
        for (u32 i = 0; i < m.rows[6]; i++) { u64 p = m.row(6, i); u32 rva = get<u32>(f, p); /* native methods never run IL; Cecil drops the stub body some files carry for them */ if ((get<u16>(f, p + 4) & 0x1003) || (get<u16>(f, p + 6) & 0x2000)) rva = 0; r.methodNames.push_back(m.str(m.val(p + 8, m.sw))); r.methodHashes.push_back(rva ? bodyHash(f, pe->rvaToRaw(rva)) : ""); if (r.methodNames.back() == ".cctor" && rva) r.startupIl[i] = ilOf(f, pe->rvaToRaw(rva)); }
        for (u64 p = m.us + 1, e = m.us + m.usN; m.us && p < e && r.userStrings.size() < 200000;) {
            u8 b = get<u8>(f, p); u32 n; if (!(b & 0x80)) { n = b; p += 1; } else if (!(b & 0x40)) { n = (b & 0x3F) << 8 | get<u8>(f, p + 1); p += 2; } else { n = (b & 0x1F) << 24 | get<u8>(f, p + 1) << 16 | get<u8>(f, p + 2) << 8 | get<u8>(f, p + 3); p += 4; }
            if (p + n > e) break; if (n > 1) { std::wstring s(n / 2, 0); memcpy(s.data(), f.data() + p, (n / 2) * 2); r.userStrings.push_back(U(s)); } p += n; }
    }
    return r;
}
std::string loaderPatchProblem(const Clr& t, const Clr& l) {
    if (t.name != l.name) return "different assembly name";
    std::map<std::string, int> have; for (auto& h : t.methodHashes) have[h]++; std::vector<size_t> extra;
    for (size_t i = 0; i < l.methodHashes.size(); i++) { auto it = have.find(l.methodHashes[i]); if (it != have.end() && it->second > 0) { it->second--; continue; } if (l.methodNames[i] != ".cctor") return "method " + l.methodNames[i] + " differs from the trusted file"; extra.push_back(i); }
    if (extra.size() > 1) return fmt("%zu start-up methods differ", extra.size());
    int missing = 0; for (auto& [h, n] : have) missing += n; if (missing > (extra.empty() ? 0 : 1)) return fmt("%d trusted methods are missing", missing);
    std::set<std::string> known(t.assemblyRefs.begin(), t.assemblyRefs.end()); for (auto& a : l.assemblyRefs) if (!known.count(a) && a != "BepInEx" && a != "BepInEx.Preloader") return "it additionally references " + a;
    std::set<std::string> pi(t.pinvokes.begin(), t.pinvokes.end()); for (auto& p : l.pinvokes) if (!pi.count(p)) return "it additionally imports " + p;
    if (extra.empty()) return {};
    // BepInEx 5 puts exactly this in front of the original start-up code: ldnull; ldc.i4.0; and three calls into itself.
    auto it = l.startupIl.find(extra[0]); if (it == l.startupIl.end()) return "its start-up method cannot be read"; const Bytes& il = it->second; const size_t hook = 17;
    if (il.size() <= hook || il[0] != 0x14 || il[1] != 0x16 || il[2] != 0x28 || il[7] != 0x28 || il[12] != 0x28) return "its start-up method was changed in a way the mod loader does not do";
    static const char* want[] = { "BepInEx.Preloader.PreloaderConsoleListener::get_LogEvents", "BepInEx.Bootstrap.Chainloader::Initialize", "BepInEx.Bootstrap.Chainloader::Start" };
    for (int k = 0; k < 3; k++) { u32 tok = rd<u32>(il.data() + 3 + k * 5), row = tok & 0xFFFFFF; if (tok >> 24 != 0x0A || !row || row > l.memberRefs.size() || l.memberRefs[row - 1] != want[k]) return "its start-up method calls something other than the mod loader"; }
    auto rest = blankTokens(Bytes(il.begin() + hook, il.end())); if (rest.size() == 1 && rest[0] == 0x2A) return {};
    for (auto& [i, b] : t.startupIl) if (blankTokens(b) == rest) return {}; return "the original start-up code was changed";
}
std::string loaderHelperProblem(const Clr& c, size_t size) {
    if (c.name != "MonoMod.Utils.Cil.ILGeneratorProxy" || size > (256u << 10)) return "not the mod loader's helper"; if (!c.pinvokeModules.empty() || !c.pinvokes.empty()) return "it contains native imports";
    static const std::set<std::string> refs{ "mscorlib", "netstandard", "System.Runtime", "System.Private.CoreLib", "System.Reflection.Emit", "System.Reflection.Emit.ILGeneration", "System.Reflection.Primitives", "MonoMod.Utils" }; for (auto& r : c.assemblyRefs) if (!refs.count(r)) return "it references " + r;
    for (auto& m : c.memberRefs) { auto o = m.substr(0, m.find("::")); auto dot = o.rfind('.'); auto n = dot == std::string::npos ? o : o.substr(dot + 1); if (!n.empty() && n != "ILGeneratorShim" && n != "ILGenerator" && n != "IgnoresAccessChecksToAttribute" && n != "Object") return "it uses " + o; } return {};
}
/// MonoMod compiles one tiny helper method into an assembly of its own ("DMDASM.<number>.Cecil").
static std::string scratchProblem(const Clr& c, size_t size) {
    if (size > (16u << 10)) return "it is too large"; if (!c.pinvokeModules.empty() || !c.pinvokes.empty()) return "it contains native imports";
    static const std::set<std::string> refs{ "mscorlib", "netstandard", "System.Runtime", "System.Private.CoreLib", "MonoMod.RuntimeDetour", "MonoMod.Utils" }; for (auto& r : c.assemblyRefs) if (!refs.count(r)) return "it references " + r;
    for (auto& m : c.methodNames) if (m.rfind("MemAllocScratch", 0) != 0) return "it contains " + m;
    for (auto& m : c.memberRefs) if (m != "MonoMod.RuntimeDetour.Platforms.DetourRuntimeILPlatform::MemAllocScratchDummy" && m.rfind("System.Security.UnverifiableCodeAttribute::", 0) != 0 && m.rfind("System.Runtime.CompilerServices.IgnoresAccessChecksToAttribute::", 0) != 0) return "it uses " + m; return {};
}
MemoryAssembly judgeMemoryAssembly(const Clr& l, size_t size, const Clr* t, bool loader) {
    using M = MemoryAssembly; bool game = !l.pinvokeModules.empty(); for (auto& r : l.assemblyRefs) for (auto p : { "UnityEngine", "Assembly-CSharp", "Photon", "Fusion" }) game |= r.rfind(p, 0) == 0;
    bool proxy = l.name == "MonoMod.Utils.Cil.ILGeneratorProxy", scratch = l.name.size() == 21 && l.name.rfind("DMDASM.", 0) == 0 && l.name.substr(15) == ".Cecil";
    if (proxy || scratch) { if (!loader) return { M::Foreign, "the mod loader is not installed" }; auto why = proxy ? loaderHelperProblem(l, size) : scratchProblem(l, size); if (why.empty()) return { M::Fine, {} }; return { !game && size <= (16u << 10) ? M::Copy : M::Foreign, why }; }
    if (!t) return { M::Foreign, "no trusted file has this name" }; auto why = loaderPatchProblem(*t, l); if (why.empty()) return { M::Fine, {} };
    std::map<std::string, int> have; for (auto& h : t->methodHashes) have[h]++; size_t same = 0; for (auto& h : l.methodHashes) if (auto i = have.find(h); i != have.end() && i->second > 0) { i->second--; same++; }
    why += fmt("; %zu of %zu methods match", same, t->methodHashes.size()); return { !t->methodHashes.empty() && same * 2 >= t->methodHashes.size() ? M::Copy : M::Foreign, why };
}
}
