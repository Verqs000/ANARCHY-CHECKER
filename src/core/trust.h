// Decides whether a file is trusted. Identity is content and signature, never the file name.
#pragma once
#include "util.h"
namespace anarchy {
enum class Trust { Steam, Approved, System, Publisher, SignedOther, Unsigned, Modified, Missing };
const char* trustName(Trust t);
struct Verdict { Trust kind = Trust::Missing; std::string publisher, sha256, detail; bool noList = false, fakeSignature = false; /* names somebody trusted, but the maker of the certificate is only known to this PC */ bool trusted() const { return kind <= Trust::Publisher; } bool isSigned() const { return kind == Trust::Publisher || kind == Trust::SignedOther || kind == Trust::System; } };
struct Signature { bool valid = false; std::string publisher; std::string root = {}; bool homemade = false, unlisted = false; };      // homemade: the root was added to this PC and nobody public vouches for it
bool trustedPublisher(const std::string& name);
Signature verifySignature(const std::wstring& path);
/// True for files in the parts of the Windows folder only administrators can write, owned by Windows itself.
bool isWindowsFile(const std::wstring& path);
bool isUserWritableLocation(const std::wstring& path);          // Downloads, Temp, Desktop, AppData, ProgramData, removable ...

class TrustService {
public:
    /// Files that must have exactly this content (full lower-case path -> SHA-256; empty = Steam says it is modified).
    void setReference(std::map<std::wstring, std::string> files);
    void approve(const std::string& sha256, const std::string& label); void revoke(const std::string& sha256);
    Verdict evaluate(const std::wstring& path);
    bool isReference(const std::wstring& path) const;
private:
    mutable std::mutex m_; std::map<std::wstring, std::string> ref_; std::map<std::string, std::string> approved_;
    std::map<std::wstring, Verdict> cache_;
};
}
