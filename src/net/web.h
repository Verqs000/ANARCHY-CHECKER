// The little this program does on the internet by itself: asking GitHub for a newer version, and the referee's Discord messages.
#pragma once
#include "referee.h"
#include <functional>
#include <optional>
#include <set>
#include <map>
namespace anarchy::net {
struct WebAnswer { int status = 0; std::string body; bool ok() const { return status >= 200 && status < 300; } };
/// https only. Windows checks the certificate. `most`: larger answers are refused.
WebAnswer web(const char* method, const std::string& url, const std::string& body = "", size_t most = 1 << 20, const std::function<bool(size_t)>& got = {});

// ---- newer versions ----
struct Release { std::string version, url, sha256; };
bool newer(const std::string& a, const std::string& than);                      // "3.10.0" is newer than "3.9.1"
/// Reads GitHub's answer. Only a finished release of this project, with the program in it and its SHA-256, and only when it is newer.
std::optional<Release> readRelease(const std::string& json, const std::string& program, const std::string& have);
std::optional<Release> findUpdate(const std::string& program, const std::string& have);
/// Downloads the program, compares it with the SHA-256, puts it in place of this one and starts it. "" = started, this one has to close now.
std::string update(const Release& r, const std::function<bool(size_t)>& got); std::string swapProgram(const std::wstring& exe, const Bytes& fresh, const std::string& sha256); void removeOld(const std::wstring& exe);

// ---- Discord ----
bool discordAddress(const std::string& url); std::string discordText(const std::string& s);      // discordText: nothing in a name can ping people or look like formatting
/// What is new since the last call, in words. File names stay out of it: they can hold private things.
class Herald { public: std::vector<std::string> news(const std::vector<Player>& p, i64 now); private: struct Seen { std::set<std::string> found; std::string code; bool said = false, ended = false, broken = false, silent = false; }; std::map<std::string, Seen> seen_; };
std::vector<std::string> discordMessages(const std::vector<std::string>& lines);                  // ready to send, each within Discord's limit
}
