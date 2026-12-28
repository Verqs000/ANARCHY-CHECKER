// Movement analysis on plain numbers: no SteamVR and no game needed, so every rule has a test.
#pragma once
#include "util.h"
#include <cmath>
#include <deque>
namespace anarchy {
struct V3 { double x = 0, y = 0, z = 0; V3 operator-(V3 o) const { return { x - o.x, y - o.y, z - o.z }; } V3 operator+(V3 o) const { return { x + o.x, y + o.y, z + o.z }; } V3 operator*(double k) const { return { x * k, y * k, z * k }; } double dot(V3 o) const { return x * o.x + y * o.y + z * o.z; } double len() const { return std::sqrt(dot(*this)); } double flat() const { return std::hypot(x, z); } bool finite() const { return std::isfinite(x + y + z); } };
struct Pose { V3 pos, vel; bool ok = false; };
struct Finding { std::string kind, subject, text; double weight; Evidence evidence; };
/// Real tracking, ~90 samples a second.
class TrackAnalyzer {
public:
    std::vector<Finding> add(double t, const Pose& head, const Pose (&hand)[2]);
    double reachNear(double t, int hand) const;            // real hand-to-head distance around a time, NaN when unknown
    double peakReach = 0, peakSpeed = 0; int pops = 0;
private:
    struct H { Pose last; double lastT = -1; std::deque<std::pair<double, int>> over; V3 jump; double jumpT = -1; std::deque<double> pops; int fast = 0; bool saidReach = false, saidFar = false, saidPop = false, saidFast = false; } h_[2];
    struct R { double t, d[2]; }; std::deque<R> reach_;
};
/// Extra predictions ("preds"): poses pushed ahead in time so a hand arrives before the real one does.
/// Outside the game it compares where SteamVR says a controller is with the speed it reports; inside the game it measures how
/// far the game's hands run ahead of the real ones. Every setup has some lead, so only clearly too much counts.
class PredMeter {
public:
    void real(double t, const Pose& head, const Pose (&hand)[2]);
    void game(double t, double left, double right);         // hand-to-head distance the game used in a frame
    std::vector<Finding> check(double t, double hz);
    double trackLead[2]{ NAN, NAN }, speedRatio[2]{ NAN, NAN }, gameLead[2]{ NAN, NAN }, baseLead = NAN, maxGame = NAN, maxTrack = NAN;
    static double allowedGameLead(double hz) { return 3.0 / (hz >= 60 && hz <= 240 ? hz : 72) + .045; }
private:
    struct S { double t; V3 p[2], v[2]; double d[2]; bool ok[2]; }; struct G { double t, d[2]; }; std::deque<S> s_; std::deque<G> g_; std::vector<double> base_; int badTrack_[2]{}, badSpeed_[2]{}, badGame_[2]{}, jump_ = 0; double next_ = 0; bool said_[4]{};
    void fitTrack(int i); void fitGame(int i);
};
/// The SteamVR play space origin. One recentre is normal; moving it again and again is play space abuse.
class SpaceGuard {
public:
    struct Out { bool restore = false; V3 to; double yaw = 0; std::string why; };
    Out add(double t, V3 origin, double yaw); int restored = 0; bool settled() const { return have_ && burst_ < 0 && bursts_.empty(); }
private:
    bool have_ = false; V3 good_, last_; double goodYaw_ = 0, lastYaw_ = 0, burst_ = -1, lastMove_ = -1; std::deque<double> bursts_;
};
}
