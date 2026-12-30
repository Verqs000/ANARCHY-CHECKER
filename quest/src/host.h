// The referee's side: every headset and every player's PC reports here while the match is played.
#pragma once
#include "quest.h"
#include <set>
namespace anarchy::quest {
inline constexpr int kPort = 47820;
Bytes sealMessage(const Bytes& key, const Bytes& nonce, const std::string& text); std::optional<std::string> openMessage(const Bytes& key, const Bytes& m);   // AES-128-GCM: nonce, then text and tag
struct JoinCode { int port = 0; Bytes key; std::vector<std::string> hosts; bool ok() const { return port && key.size() == 16 && !hosts.empty(); } };
std::string writeJoinCode(const JoinCode& c); JoinCode readJoinCode(const std::string& t);

struct Player {
    std::string name, code, model, game, gameVersion, gameHash; Bytes key; std::vector<Item> found; std::string log, prev; int lines = 0, pcCount = 0; bool broken = false, locked = false, ended = false, inGame = false; i64 joined = 0, headset = 0, pc = 0; int wifiOff = 0, stalls = 0;
    Grade worst() const { Grade g = Grade::Ok; for (auto& i : found) g = std::max(g, i.grade); return g; }
};
/// Everything the referee knows. Takes and gives plain JSON, so it is tested without a network.
class Table {
public:
    std::string answer(const std::string& json, i64 now); std::vector<Player> players() const; void remove(const std::string& code); void clear();
    static std::string state(const Player& p, i64 now); static Grade stateGrade(const Player& p, i64 now);
private: mutable std::mutex m_; std::map<std::string, Player> p_; void line(Player& p, const std::string& l); void compare(Player& p);
};
class Server {
public:
    explicit Server(Table& t) : table(t) {} ~Server() { stop(); } Table& table;
    std::string start(int port, const Bytes& key); void stop(); bool running() const { return on_; } std::atomic<int> refused{ 0 };
private: void serve(u64 s); std::atomic<bool> on_{ false }; std::atomic<int> busy_{ 0 }; u64 sock_ = ~0ull; std::thread thread_; Bytes key_; std::mutex m_; std::set<std::string> seen_;
};
/// One question to the referee. "" when nobody answered.
std::string askHost(const JoinCode& c, const std::string& json, int ms = 4000);
std::vector<std::string> ownAddresses();
/// Asks the router to let players in. `pub` gets the address on the internet. Returns "" or what is wrong.
struct Router { std::string control, service, local; int port = 0; }; std::string openRouter(int port, Router& r, std::string& pub); void closeRouter(const Router& r);
bool privateAddress(const std::string& ip);
void firewall(int port, bool open);

/// The player's own report to the referee.
std::string joinMessage(const Match& m, const std::string& player, const Result& r); std::string pcMessage(const Match& m, int count, const std::vector<Item>& items);
}
