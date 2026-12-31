#include "trust.h"
#include "steam.h"
#include "policy.h"
#include "roots.h"
#include <wintrust.h>
#include <softpub.h>
#include <mscat.h>
#include <aclapi.h>
#include <sddl.h>
namespace anarchy {
const char* trustName(Trust t) { static const char* n[] = { "matches Steam", "approved by Anarchy", "Windows file", "trusted publisher", "signed, publisher not on the list", "unsigned", "modified", "missing" }; return n[(int)t]; }

static std::string publisherOf(const std::wstring& file) {
    HCERTSTORE store = nullptr; HCRYPTMSG msg = nullptr; std::string out;
    if (!CryptQueryObject(CERT_QUERY_OBJECT_FILE, file.c_str(), CERT_QUERY_CONTENT_FLAG_PKCS7_SIGNED_EMBED | CERT_QUERY_CONTENT_FLAG_PKCS7_SIGNED, CERT_QUERY_FORMAT_FLAG_BINARY, 0, nullptr, nullptr, nullptr, &store, &msg, nullptr)) return out;
    DWORD n = 0; if (CryptMsgGetParam(msg, CMSG_SIGNER_INFO_PARAM, 0, nullptr, &n)) {
        Bytes b(n); if (CryptMsgGetParam(msg, CMSG_SIGNER_INFO_PARAM, 0, b.data(), &n)) {
            auto si = (CMSG_SIGNER_INFO*)b.data(); CERT_INFO ci{}; ci.Issuer = si->Issuer; ci.SerialNumber = si->SerialNumber;
            if (auto c = CertFindCertificateInStore(store, X509_ASN_ENCODING | PKCS_7_ASN_ENCODING, 0, CERT_FIND_SUBJECT_CERT, &ci, nullptr)) { wchar_t name[256]; if (CertGetNameStringW(c, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, name, 256) > 1) out = U(name); CertFreeCertificateContext(c); } } }
    if (msg) CryptMsgClose(msg); if (store) CertCloseStore(store, 0); return out;
}
static bool wvt(DWORD choice, void* info, std::string& root) {
    WINTRUST_DATA d{}; d.cbStruct = sizeof d; d.dwUIChoice = WTD_UI_NONE; d.fdwRevocationChecks = WTD_REVOKE_NONE; d.dwUnionChoice = choice; d.pFile = (WINTRUST_FILE_INFO*)info;
    d.dwStateAction = WTD_STATEACTION_VERIFY; d.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL | WTD_REVOCATION_CHECK_NONE; GUID a = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    LONG r = WinVerifyTrust((HWND)INVALID_HANDLE_VALUE, &a, &d); root.clear();
    if (!r) if (auto p = WTHelperProvDataFromStateData(d.hWVTStateData)) if (auto s = WTHelperGetProvSignerFromChain(p, 0, FALSE, 0); s && s->csCertChain) if (auto c = WTHelperGetProvCertFromChain(s, s->csCertChain - 1); c && c->pCert) { Hasher h(L"SHA1"); h.add(c->pCert->pbCertEncoded, c->pCert->cbCertEncoded); root = h.done(); }
    d.dwStateAction = WTD_STATEACTION_CLOSE; WinVerifyTrust((HWND)INVALID_HANDLE_VALUE, &a, &d); return r == 0;
}
static Signature signedBy(const std::wstring& file, const std::string& root) { Signature s{ true, publisherOf(file), root }; if (!root.empty()) { auto k = rootKind(root); s.homemade = k == RootKind::Added; s.unlisted = k == RootKind::Unlisted; } return s; }
Signature verifySignature(const std::wstring& path) {
    std::string root;
    WINTRUST_FILE_INFO fi{}; fi.cbStruct = sizeof fi; fi.pcwszFilePath = path.c_str();
    if (wvt(WTD_CHOICE_FILE, &fi, root)) return signedBy(path, root);
    // Windows' own files are usually signed through a catalog instead.
    using Acquire2 = BOOL(WINAPI*)(HCATADMIN*, const GUID*, PCWSTR, void*, DWORD); using Calc2 = BOOL(WINAPI*)(HCATADMIN, HANDLE, DWORD*, BYTE*, DWORD);
    static HMODULE wt = LoadLibraryExW(L"wintrust.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    static auto acq = (Acquire2)(void*)GetProcAddress(wt, "CryptCATAdminAcquireContext2"); static auto calc = (Calc2)(void*)GetProcAddress(wt, "CryptCATAdminCalcHashFromFileHandle2");
    if (!acq || !calc) return {};
    for (const wchar_t* alg : { L"SHA256", L"SHA1" }) {
        HCATADMIN ad = nullptr; if (!acq(&ad, nullptr, alg, nullptr, 0)) continue; Signature out;
        Handle f(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr)); BYTE h[64]; DWORD n = sizeof h;
        if (f && calc(ad, f, &n, h, 0)) if (HCATINFO c = CryptCATAdminEnumCatalogFromHash(ad, h, n, 0, nullptr)) {
            CATALOG_INFO ci{}; ci.cbStruct = sizeof ci;
            if (CryptCATCatalogInfoFromContext(c, &ci, 0)) { auto tag = W(hex(h, n)); WINTRUST_CATALOG_INFO wi{}; wi.cbStruct = sizeof wi; wi.pcwszCatalogFilePath = ci.wszCatalogFile; wi.pcwszMemberTag = tag.c_str(); wi.pcwszMemberFilePath = path.c_str(); wi.hMemberFile = f;
                if (wvt(WTD_CHOICE_CATALOG, &wi, root)) out = signedBy(ci.wszCatalogFile, root); }
            CryptCATAdminReleaseCatalogContext(ad, c, 0);
        }
        CryptCATAdminReleaseContext(ad, 0); if (out.valid) return out;
    }
    return {};
}
bool isWindowsFile(const std::wstring& path) {
    const auto win = windowsDir() + L"\\"; if (!istarts(path, win) || path.find(L"..") != std::wstring::npos) return false; auto rel = path.substr(win.size());
    bool area = false; for (auto d : { L"System32\\", L"SysWOW64\\", L"WinSxS\\", L"Microsoft.NET\\", L"assembly\\", L"SystemApps\\", L"ImmersiveControlPanel\\" }) area |= istarts(rel, d);
    if (rel.find(L'\\') == std::wstring::npos && ieq(rel, L"explorer.exe")) area = true;
    // folders inside those trees that ordinary users can write to
    for (auto d : { L"System32\\Tasks\\", L"System32\\spool\\", L"System32\\Microsoft\\Crypto\\", L"System32\\com\\dmp\\", L"SysWOW64\\Tasks\\", L"SysWOW64\\com\\dmp\\", L"System32\\config\\systemprofile\\" }) if (istarts(rel, d)) return false;
    if (!area) return false;
    PSID owner = nullptr; PSECURITY_DESCRIPTOR sd = nullptr; bool ok = false;      // a file a user dropped is owned by that user
    if (GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner, nullptr, nullptr, nullptr, &sd) == ERROR_SUCCESS) { LPWSTR s = nullptr;
        if (ConvertSidToStringSidW(owner, &s)) { ok = std::wstring(s) == L"S-1-5-80-956008885-3418522649-1831038044-1853292631-2271478464"; LocalFree(s); } LocalFree(sd); }
    return ok;                                                                      // TrustedInstaller only; anything else must carry a signature
}
bool isUserWritableLocation(const std::wstring& p) {
    auto l = lower(p); if (l.size() < 3) return false;
    for (auto s : { L"\\downloads\\", L"\\temp\\", L"\\tmp\\", L"\\desktop\\", L"\\documents\\", L"\\appdata\\", L"\\programdata\\", L"\\users\\public\\", L"\\$recycle.bin\\", L"\\perflogs\\" }) if (l.find(s) != std::wstring::npos) return true;
    if (l[1] == L':') { UINT t = GetDriveTypeW(l.substr(0, 3).c_str()); if (t == DRIVE_REMOVABLE || t == DRIVE_REMOTE || t == DRIVE_CDROM || t == DRIVE_RAMDISK) return true; }
    return false;
}
static std::string plainName(std::string s) { s = lower(s); while (!s.empty() && (s.back() == '.' || s.back() == ' ')) s.pop_back(); return s; }      // "Inc" and "Inc." are the same company
static const std::set<std::string>& publishers() {
    static const std::set<std::string> s = [] { std::set<std::string> r; for (std::string p : { "Microsoft Windows", "Microsoft Corporation", "Microsoft Windows Publisher", "Microsoft Windows Hardware Compatibility Publisher", "Microsoft 3rd Party Application Component", ".NET",
        "Microsoft Windows Software Compatibility Publisher", "Valve", "Valve Corp.", "Valve Corporation", "Unity Technologies SF", "Unity Technologies ApS", "Unity Technologies Inc.", "NVIDIA Corporation", "Advanced Micro Devices, Inc.", "Advanced Micro Devices", "Advanced Micro Devices Inc.",
        "Intel Corporation", "Intel(R) Corporation", "Oculus VR, LLC", "Facebook Technologies, LLC", "Meta Platforms Technologies, LLC", "Meta Platforms, Inc.", "HTC Corporation", "HTC Corp.", "Virtual Desktop, Inc.", "Pimax Technology (Shanghai) Co., Ltd.", "Varjo Technologies Oy", "Bigscreen, Inc.", "Discord Inc." }) r.insert(plainName(p)); return r; }(); return s;
}
bool trustedPublisher(const std::string& n) { return publishers().count(plainName(n)) > 0; }
void TrustService::setReference(std::map<std::wstring, std::string> f) { std::lock_guard l(m_); ref_ = std::move(f); cache_.clear(); }
void TrustService::approve(const std::string& sha, const std::string& label) { std::lock_guard l(m_); approved_[sha] = label; cache_.clear(); }
void TrustService::revoke(const std::string& sha) { std::lock_guard l(m_); if (approved_.erase(sha)) cache_.clear(); }
bool TrustService::isReference(const std::wstring& p) const { std::lock_guard l(m_); return ref_.count(lower(p)); }
Verdict TrustService::evaluate(const std::wstring& path) {
    // Keyed by size, write time AND change time: the change time cannot be set back with the ordinary "timestomp" calls.
    Verdict v; Handle f(CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr));
    if (!f) { v.detail = "file does not exist or cannot be opened"; return v; }
    FILE_BASIC_INFO bi{}; LARGE_INTEGER sz{}; GetFileInformationByHandleEx(f, FileBasicInfo, &bi, sizeof bi); GetFileSizeEx(f, &sz); f.reset();
    auto low = lower(path); auto key = low + L"|" + std::to_wstring(sz.QuadPart) + L"|" + std::to_wstring(bi.LastWriteTime.QuadPart) + L"|" + std::to_wstring(bi.ChangeTime.QuadPart);
    std::string want; bool ref = false; { std::lock_guard l(m_); if (auto i = cache_.find(key); i != cache_.end()) return i->second; if (auto r = ref_.find(low); r != ref_.end()) { ref = true; want = r->second; } }
    auto h = hashFile(path); v.sha256 = h.sha256; if (!h.ok) { v.detail = "unreadable"; return v; }
    std::string label; { std::lock_guard l(m_); if (auto a = approved_.find(h.sha256); a != approved_.end()) label = a->second; }
    if (ref) { v.kind = !want.empty() && want == h.sha256 ? Trust::Steam : Trust::Modified; v.detail = v.kind == Trust::Steam ? "identical to the file Steam shipped" : "different from the file Steam shipped"; }
    else if (!label.empty()) { v.kind = Trust::Approved; v.detail = label; }
    else if (auto s = verifySignature(path); s.valid && !s.homemade) { v.publisher = s.publisher; v.kind = !s.unlisted && trustedPublisher(s.publisher) ? Trust::Publisher : Trust::SignedOther; v.detail = "signed by " + (s.publisher.empty() ? std::string("an unnamed publisher") : s.publisher); }
    else if (s.homemade && !isWindowsFile(path)) { v.kind = Trust::Unsigned; v.fakeSignature = trustedPublisher(s.publisher); v.detail = "signed as \"" + s.publisher + "\" with a certificate that only this PC was told to believe" + (v.fakeSignature ? ", so the signature is fake" : ""); }
    else if (isWindowsFile(path)) { v.kind = Trust::System; v.publisher = "Microsoft Windows"; v.detail = "Windows file owned by TrustedInstaller"; }
    else { v.kind = Trust::Unsigned; v.detail = "no valid signature"; }
    if (v.kind == Trust::Unsigned || v.kind == Trust::SignedOther) {      // much of what Steam installs is not signed; Steam's own list says whether it is the real file
        SteamApp a; auto r = steamFile(path, a); bool valve = a.appId == policy::kSteamVrAppId || a.appId == policy::kGameAppId; if (r == FromSteam::Same && valve) { v.kind = Trust::Steam; v.publisher = "Steam"; v.detail = "identical to the file Steam shipped with " + a.name; }
        else if (r == FromSteam::Same) { v.kind = Trust::SignedOther; v.publisher = a.name + " on Steam"; v.detail = "identical to the file Steam shipped with " + a.name; }          // real, but anyone can sell a tool on Steam: not trusted blindly
        else if (r == FromSteam::Changed) v.detail += ", and different from the file Steam shipped with " + a.name; else if (r == FromSteam::NoList && valve) { v.noList = true; v.detail += "; Steam's file list for " + a.name + " is not on this PC, so it could not be compared"; } }
    std::lock_guard l(m_); if (cache_.size() > 20000) cache_.clear(); if (!v.noList) cache_[key] = v; return v;
}
}
