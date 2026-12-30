// Lag switches: the connection goes away for a moment on purpose, so other players miss, and comes back.
#pragma once
#include "util.h"
#include <deque>
namespace anarchy {
/// Watches how much the game's connection says and hears. Counts moments where nothing comes in while the PC keeps sending.
/// Whole-PC UDP counters are used, so another program that is receiving hides a stall; it never invents one.
class LagMeter {
public:
    int stalls = 0; double longest = 0, last = 0; std::deque<double> when;                       // ends of stalls, last five minutes
    /// `in`, `out`: datagrams so far. Returns the length of a stall that just ended, 0 otherwise.
    double add(double t, u64 in, u64 out) {
        if (!have_ || in < in_ || out < out_) { have_ = true; in_ = in; out_ = out; heard_ = t; return 0; } u64 di = in - in_, o = out - out_; in_ = in; out_ = out; double r = 0;
        if (di) { double gap = t - heard_; if (gap >= .6 && gap <= 12 && steady_ && sent_ >= gap * 4) { stalls++; r = last = gap; longest = std::max(longest, gap); when.push_back(t); } if (gap >= .6) { hist_.clear(); steady_ = false; } heard_ = t; sent_ = 0; hist_.push_back({ t, di }); while (hist_.size() && t - hist_.front().first > 4) hist_.pop_front(); u64 n = 0; for (auto& h : hist_) n += h.second; steady_ = hist_.size() && t - hist_.front().first > 3 && n >= 20; }
        else sent_ += (double)o; while (when.size() && t - when.front() > 300) when.pop_front(); return r;
    }
private: bool have_ = false, steady_ = false; u64 in_ = 0, out_ = 0; double heard_ = 0, sent_ = 0; std::deque<std::pair<double, u64>> hist_;
};
struct FirewallRule { std::string id, name; bool active = false, block = false, touches = false; };
/// One line of Windows' own rule list. `touches`: it can stop the game (it names the game, or every program).
std::vector<std::string> gameFirewallBlocks(const std::wstring& exe, bool activeOnly);        // names of rules that cut the game off
FirewallRule parseFirewallRule(const std::string& id, const std::string& text, const std::string& game);
}
