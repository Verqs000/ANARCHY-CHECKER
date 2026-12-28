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
/// One frame of the player's body as the in-game guard saw it, before anything was corrected.
struct BodyFrame { double t = 0; V3 pos, fix, vel; double hand = 0; int touch = -1; bool excused = false; double mult = 1, scale = 1; };
/// A second opinion on movement, apart from the guard. One jump proves little, but every honest player moves with nearly the
/// same relation between hand and body, so a small speed boost or pull mod shows up over dozens of pushes.
class MoveMeter {
public:
    void add(const BodyFrame& f);
    std::vector<Finding> check();
    std::string summary() const; std::string takeRows();   // CSV rows since the last call, about 30 a second
    static const char* header() { return "time,x,y,z,vx,vy,vz,hand_speed,contact,excused,undone_m\r\n"; }
    int frames = 0, corrected = 0, floating = 0; double undone = 0, topSpeed = 0;
    std::deque<double> pull, launch, gravity, gain;         // body/hand distance per push, speed/hand speed per launch, m/s2 and m/s per flight
private:
    struct B { double t; V3 p; double hand; }; std::deque<B> b_; BodyFrame last_; bool have_ = false, said_[5]{}; V3 path_; double binT_ = 0, binHand_ = 0, quiet_ = -1, lastLaunch_ = -1, mult_ = 1, rowFix_ = 0; int binN_ = 0; std::string rows_;
    double pBody_ = 0, pCan_ = 0; int pN_ = 0; V3 prev_; double fT_ = -1, fTop_ = 0; V3 fV_, fP_; void endPush(); void endFlight(const BodyFrame& f);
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
