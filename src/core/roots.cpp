#include <memory>
#include "roots.h"
#include "publicroots.h"
#include <wincrypt.h>
namespace anarchy {
static std::string sha1Of(const u8* p, size_t n) { Hasher h(L"SHA1"); h.add(p, n); return h.done(); }
bool builtInRoot(const std::string& s) {                    // Microsoft's own roots, which come with Windows and are not on the list of public ones
    static const std::set<std::string> r{ "0119E81BE9A14CD8E22F40AC118C687ECBA3F4D8", "06F1AA330B927B753A40E68CDF22E34BCBEF3352", "18F7C1FCC3090203FD5BAA2F861A754976C8DD25", "245C97DF7514E7CF2DF8BE72AE957B9E04741E85",
        "31F9FC8BA3805986B721EA7295C65B3A44534274", "3B1EFD3A66EA28B16697394703A72CA340A05BD5", "7F88CD7223F3C813818C994614A89C99FA3B5247", "8F43288AD272F3103B6FB1428485EA3014C0BCFE", "92B46C76E13054E104F230517E6E504D43AB10B5",
        "A43489159A520F0D93D032CCAF37E7FE20A8B419", "BE36A4562FB2EE05DBB3D32323ADF445084ED656", "CDD4EEAE6000AC7F40C3802C171E30148030C072", "645984515AB9FB7AE8065B9DDB0E908F8E870ED5", "EBE112F56D5FE0BA23289319C89D7784A10CEB61" }; return r.count(s);
}
namespace {
struct Stores { std::set<std::string> listed; bool verified = false; std::string note; std::map<std::string, AddedRoot> added; std::set<std::string> windows; double read = 0; };
/// The list is signed by Microsoft. Checked down to one of the roots above, so a rewritten list does not count.
bool readList(std::set<std::string>& out, std::string& note) {
    auto v = regGet(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\SystemCertificates\\AuthRoot\\AutoUpdate", L"EncodedCtl"); if (!v || v->data.size() < 1000) { note = "Windows has not stored it"; return false; }
    auto c = CertCreateCTLContext(X509_ASN_ENCODING | PKCS_7_ASN_ENCODING, v->data.data(), (DWORD)v->data.size()); if (!c) { note = "it cannot be read"; return false; } bool ok = false; note = "its signature cannot be checked"; PCCERT_CONTEXT who = nullptr;
    if (CryptMsgGetAndVerifySigner(c->hCryptMsg, 1, (HCERTSTORE*)&c->hCertStore, 0, &who, nullptr) && who) {
        CERT_CHAIN_PARA p{}; p.cbSize = sizeof p; PCCERT_CHAIN_CONTEXT ch = nullptr; auto packed = CertOpenStore(CERT_STORE_PROV_MSG, X509_ASN_ENCODING | PKCS_7_ASN_ENCODING, 0, 0, c->hCryptMsg);   // the certificates between the list and the root come inside it
        if (CertGetCertificateChain(nullptr, who, nullptr, packed, &p, CERT_CHAIN_CACHE_ONLY_URL_RETRIEVAL, nullptr, &ch) && ch) { if (ch->cChain) { auto s = ch->rgpChain[0]; if (s->cElement && !(s->TrustStatus.dwErrorStatus & CERT_TRUST_IS_NOT_SIGNATURE_VALID)) { auto r = s->rgpElement[s->cElement - 1]->pCertContext; auto h = sha1Of(r->pbCertEncoded, r->cbCertEncoded); ok = builtInRoot(h); if (!ok) { wchar_t n[256]{}, i[256]{}; CertGetNameStringW(r, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, n, 256); CertGetNameStringW(r, CERT_NAME_SIMPLE_DISPLAY_TYPE, CERT_NAME_ISSUER_FLAG, nullptr, i, 256); note = "it is signed below " + h + " " + U(n) + ", made by " + U(i) + fmt(" (%lx, %lu steps)", s->TrustStatus.dwErrorStatus, s->cElement); } } } CertFreeCertificateChain(ch); }
        if (packed) CertCloseStore(packed, 0);
        CertFreeCertificateContext(who); }
    if (ok) for (DWORD i = 0; i < c->pCtlInfo->cCTLEntry; i++) { auto& s = c->pCtlInfo->rgCTLEntry[i].SubjectIdentifier; if (s.cbData == 20) out.insert(hex(s.pbData, 20)); }
    CertFreeCTLContext(c); if (ok) note.clear(); return ok && out.size() > 100;
}
/// A stored certificate is a row of records: number, 1, length, bytes. Record 32 is the certificate itself.
PCCERT_CONTEXT readStored(const Bytes& b) { for (size_t a = 0; a + 12 <= b.size();) { u32 id = rd<u32>(&b[a]), n = rd<u32>(&b[a + 8]); a += 12; if (n > b.size() - a) return nullptr; if (id == 32) return CertCreateCertificateContext(X509_ASN_ENCODING, &b[a], n); a += n; } return nullptr; }
const Stores& stores() {
    static std::mutex m; static std::shared_ptr<Stores> now; static thread_local std::shared_ptr<Stores> mine; std::lock_guard l(m); if (now && nowSeconds() - now->read < 30) { mine = now; return *mine; }
    auto s = std::make_shared<Stores>(); s->read = nowSeconds(); s->verified = readList(s->listed, s->note); for (auto r : kPublicRoots) s->listed.insert(r); const std::wstring C = L"SystemCertificates\\Root\\Certificates";
    for (auto k : { L"SOFTWARE\\Microsoft\\SystemCertificates\\AuthRoot\\Certificates" }) for (auto& x : regKeys(HKEY_LOCAL_MACHINE, k)) s->windows.insert(U(x));
    auto read = [&](HKEY root, const std::wstring& key, const char* store) { for (auto& k : regKeys(root, key)) { auto v = regGet(root, key + L"\\" + k, L"Blob"); auto c = v ? readStored(v->data) : nullptr; if (!c) continue; AddedRoot r; r.sha1 = sha1Of(c->pbCertEncoded, c->cbCertEncoded); r.store = store; r.from = filetimeToUnix(ft64(c->pCertInfo->NotBefore)); wchar_t n[256]{}; CertGetNameStringW(c, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, n, 256); r.name = U(n);
            DWORD z = 0; r.canSignPrograms = true; if (CertGetEnhancedKeyUsage(c, 0, nullptr, &z) && z) { Bytes b(z); auto u = (CERT_ENHKEY_USAGE*)b.data(); if (CertGetEnhancedKeyUsage(c, 0, u, &z) && u->cUsageIdentifier) { r.canSignPrograms = false; for (DWORD i = 0; i < u->cUsageIdentifier; i++) r.canSignPrograms |= !strcmp(u->rgpszUsageIdentifier[i], szOID_PKIX_KP_CODE_SIGNING); } }
            CertFreeCertificateContext(c); if (!builtInRoot(r.sha1) && !s->listed.count(r.sha1)) s->added.emplace(r.sha1, r); } };
    read(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\" + C, "this PC"); read(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\" + C, "a policy of this PC"); read(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\EnterpriseCertificates\\Root\\Certificates", "the company network");
    for (auto& u : regKeys(HKEY_USERS, L"")) if (!iends(u, L"_Classes")) { read(HKEY_USERS, u + L"\\Software\\Microsoft\\" + C, "a Windows account"); read(HKEY_USERS, u + L"\\Software\\Policies\\Microsoft\\" + C, "a policy of an account"); }
    now = s; mine = s; return *mine;
}
}
std::string rootListNote() { return stores().note; }
bool rootListVerified() { return stores().verified; }
RootKind rootKind(const std::string& s) { if (builtInRoot(s)) return RootKind::Public; auto& x = stores(); if (x.listed.count(s)) return RootKind::Public; if (x.added.count(s)) return x.verified || !x.windows.count(s) ? RootKind::Added : RootKind::Public; return x.verified && x.windows.count(s) ? RootKind::Unlisted : RootKind::Public; }
std::vector<AddedRoot> addedRoots() { std::vector<AddedRoot> r; for (auto& [k, v] : stores().added) r.push_back(v); return r; }
}
