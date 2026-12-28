#include "motion.h"
#include "policy.h"
#include <algorithm>
#include <utility>
namespace anarchy {
static constexpr double kTau = 6.283185307179586;
std::vector<Finding> TrackAnalyzer::add(double t, const Pose& head, const Pose (&hand)[2]) {
    std::vector<Finding> out; R r{ t, { NAN, NAN } };
    for (int i = 0; i < 2; i++) {
        auto& h = h_[i]; auto& p = hand[i]; const char* side = i ? "right" : "left"; if (!p.ok || !p.pos.finite() || !p.vel.finite()) { h.lastT = -1; h.jumpT = -1; h.fast = 0; continue; } double sp = p.vel.len();
        if (head.ok && head.pos.finite()) { double d = (p.pos - head.pos).len(); r.d[i] = d; if (sp > .3) { h.over.push_back({ t, d > policy::kMaxArmReach + .5 ? 2 : d > policy::kMaxArmReach ? 1 : 0 }); peakReach = std::max(peakReach, d); }
            while (!h.over.empty() && t - h.over.front().first > 3) h.over.pop_front(); size_t n = h.over.size(), o = 0, x = 0; for (auto& [_, v] : h.over) { o += v > 0; x += v > 1; } bool span = n >= 60 && t - h.over.front().first > 1.5; Evidence ev{ {"peak", fnum(peakReach) + " m"}, {"limit", fnum(policy::kMaxArmReach) + " m"} };
            if (span && o >= n * .9 && !h.saidReach) { h.saidReach = true; out.push_back({ "arm-reach", "vr:reach", std::string("The ") + side + " controller stays farther from the headset than an arm can reach", .6, ev }); } if (span && x >= n * .9 && !h.saidFar) { h.saidFar = true; out.push_back({ "arm-reach-extreme", "vr:reach", std::string("The ") + side + " controller is tracked far beyond human reach", .7, ev }); } }
        peakSpeed = std::max(peakSpeed, sp); h.fast = sp > policy::kMaxHandSpeed ? h.fast + 1 : 0; if (h.fast >= 25 && !h.saidFast) { h.saidFast = true; out.push_back({ "hand-speed", "vr:speed", std::string("The ") + side + " controller keeps reporting a speed no arm reaches", .5, { {"peak", fnum(peakSpeed) + " m/s"} } }); }
        if (h.lastT >= 0) { double dt = t - h.lastT;
            // The hand must go where its own speed says. Averaging both ends keeps fast, curved swings inside the margin.
            if (dt > .004 && dt < .03) { V3 want = (h.last.vel + p.vel) * (.5 * dt), miss = p.pos - h.last.pos - want; double margin = std::max(.06, .6 * std::max(want.len(), p.vel.len() * dt)); if (miss.len() > margin) {
                // A pop goes out and comes straight back. A tracking glitch or recentre does not do that over and over.
                if (h.jumpT >= 0 && t - h.jumpT < .25 && miss.dot(h.jump) < -.5 * h.jump.dot(h.jump)) { h.pops.push_back(t); pops++; h.jumpT = -1; while (h.pops.size() && t - h.pops.front() > 10) h.pops.pop_front(); if (h.pops.size() >= 6 && !h.saidPop) { h.saidPop = true; out.push_back({ "micro-disconnect", "vr:integrity", std::string("The ") + side + " controller keeps jumping away and back without moving there (micro-disconnect boost)", .6, { {"in10s", std::to_string(h.pops.size())}, {"lastJump", fnum(miss.len()) + " m"} } }); } } else { h.jump = miss; h.jumpT = t; } } } }
        h.last = p; h.lastT = t;
    }
    reach_.push_back(r); while (reach_.size() && t - reach_.front().t > 3) reach_.pop_front(); return out;
}
double TrackAnalyzer::reachNear(double t, int hand) const { double best = NAN; for (auto& r : reach_) if (std::fabs(r.t - t) < .3 && !std::isnan(r.d[hand])) best = std::isnan(best) ? r.d[hand] : std::max(best, r.d[hand]); return best; }
void PredMeter::real(double t, const Pose& head, const Pose (&hand)[2]) {
    S x{ t, {}, {}, { NAN, NAN }, {} }; for (int i = 0; i < 2; i++) { x.ok[i] = head.ok && hand[i].ok && head.pos.finite() && hand[i].pos.finite() && hand[i].vel.finite(); x.p[i] = hand[i].pos; x.v[i] = hand[i].vel; if (x.ok[i]) x.d[i] = (hand[i].pos - head.pos).len(); }
    s_.push_back(x); while (s_.size() && t - s_.front().t > 6) s_.pop_front();
}
void PredMeter::game(double t, double l, double r) { if (!g_.empty() && t <= g_.back().t) return; g_.push_back({ t, { l, r } }); while (g_.size() && t - g_.front().t > 5) g_.pop_front(); }
void PredMeter::fitTrack(int i) {
    // position change = k * reported speed + lead * acceleration. Honest tracking gives k = 1 and hardly any lead.
    trackLead[i] = speedRatio[i] = NAN; double vv = 0, va = 0, aa = 0, yv = 0, ya = 0, yy = 0; int n = 0;
    for (size_t j = 3; j + 3 < s_.size(); j++) { auto &a = s_[j - 3], &b = s_[j], &c = s_[j + 3]; double dt = c.t - a.t; bool ok = dt > .03 && dt < .12; for (size_t q = j - 3; q <= j + 3; q++) ok &= s_[q].ok[i]; if (!ok || b.v[i].len() < .4) continue;
        V3 v = (a.v[i] + b.v[i] * 4 + c.v[i]) * (1 / 6.), ac = (c.v[i] - a.v[i]) * (1 / dt), y = (c.p[i] - a.p[i]) * (1 / dt); if (y.len() > 20 || ac.len() > 400) continue; vv += v.dot(v); va += v.dot(ac); aa += ac.dot(ac); yv += y.dot(v); ya += y.dot(ac); yy += y.dot(y); n++; }
    double det = vv * aa - va * va; if (n < 120 || aa / n < 9 || det < 1e-6 * vv * aa) return; double k = (yv * aa - ya * va) / det, L = (ya * vv - yv * va) / det, left = yy - k * yv - L * ya; if (left > .15 * yy) return;      // the numbers do not fit: tracking noise, say nothing
    speedRatio[i] = k; trackLead[i] = k > .2 ? L / k : L;
}
void PredMeter::fitGame(int i) {
    gameLead[i] = NAN; if (g_.size() < 100 || s_.size() < 200) return; double best = 1e9, at = 0, err[81]; double end = s_.back().t;
    for (int k = 0; k <= 80; k++) { double lag = -.05 + k * .005, sx = 0, sy = 0, xx = 0, yy = 0, xy = 0; int n = 0; size_t j = 0; for (auto& g : g_) { double t = g.t + lag; if (std::isnan(g.d[i]) || g.t + .35 > end) continue; while (j + 1 < s_.size() && s_[j + 1].t < t) j++; if (j + 1 >= s_.size() || s_[j].t > t || s_[j + 1].t - s_[j].t > .05 || !s_[j].ok[i] || !s_[j + 1].ok[i]) continue; double f = (t - s_[j].t) / (s_[j + 1].t - s_[j].t), r = s_[j].d[i] * (1 - f) + s_[j + 1].d[i] * f; sx += r; sy += g.d[i]; xx += r * r; yy += g.d[i] * g.d[i]; xy += r * g.d[i]; n++; }
        err[k] = 1; if (n < 90) continue; double cx = xx - sx * sx / n, cy = yy - sy * sy / n, cv = xy - sx * sy / n; if (cx / n < .0016 || cy / n < .0016) continue; err[k] = 1 - cv / std::sqrt(cx * cy); if (err[k] < best) { best = err[k]; at = lag; } }
    if (best > .06 || at < -.045 || at > .345) return; if (std::max(err[0], err[80]) < best + .05) return; gameLead[i] = at;                              // the hands hardly moved, or nothing matches well
}
std::vector<Finding> PredMeter::check(double t, double hz) {
    std::vector<Finding> out; if (t < next_) return out; next_ = t + 2; double lim = allowedGameLead(hz); bool rose = false; auto ms = [](double s) { return fmt("%.0f ms", s * 1000); };
    for (int i = 0; i < 2; i++) { const char* side = i ? "right" : "left"; fitTrack(i); fitGame(i); maxTrack = std::fmax(maxTrack, trackLead[i]); maxGame = std::fmax(maxGame, gameLead[i]); auto count = [](int& c, double v, bool bad) { if (!std::isnan(v)) c = bad ? c + 1 : std::max(0, c - 1); return c; };
        if (count(badTrack_[i], trackLead[i], trackLead[i] > .055) >= 5 && !said_[0]) { said_[0] = true; out.push_back({ "extra-prediction-tracking", "vr:prediction", std::string("SteamVR gets the ") + side + " controller's position ahead of time: something outside the game adds predictions", trackLead[i] > .08 ? .6 : .4, { {"ahead", ms(trackLead[i])}, {"limit", ms(.055)} } }); }
        if (count(badSpeed_[i], speedRatio[i], speedRatio[i] < .62) >= 5 && !said_[1]) { said_[1] = true; out.push_back({ "extra-prediction-speed", "vr:prediction", std::string("The ") + side + " controller reports much more speed than it moves with, which makes every prediction longer", .55, { {"reported", fmt("%.1fx the real speed", 1 / std::max(.05, speedRatio[i]))} } }); }
        if (count(badGame_[i], gameLead[i], gameLead[i] > lim) >= 5 && !said_[2]) { said_[2] = true; out.push_back({ "extra-prediction-game", "game:prediction", std::string("In Gorilla Tag the ") + side + " hand runs too far ahead of the real one: extra predictions", gameLead[i] > lim + .04 ? .6 : .4, { {"ahead", ms(gameLead[i])}, {"limit", ms(lim)} } }); }
        if (!std::isnan(gameLead[i])) { if (base_.size() < 12) { base_.push_back(gameLead[i]); if (base_.size() == 12) { std::sort(base_.begin(), base_.end()); baseLead = base_[5]; } } else rose |= gameLead[i] > baseLead + .03; } }
    if (base_.size() == 12 && !(std::isnan(gameLead[0]) && std::isnan(gameLead[1]))) { jump_ = rose ? jump_ + 1 : 0; if (jump_ >= 6 && !said_[3]) { said_[3] = true; out.push_back({ "prediction-raised", "game:prediction", "The game's hands started running further ahead during the match", .35, { {"before", ms(baseLead)}, {"now", ms(std::fmax(gameLead[0], gameLead[1]))} } }); } } return out;
}
SpaceGuard::Out SpaceGuard::add(double t, V3 o, double yaw) {
    auto ang = [](double a, double b) { double d = std::fmod(a - b, kTau); return std::fabs(d > kTau / 2 ? d - kTau : d < -kTau / 2 ? d + kTau : d); };
    if (!have_) { have_ = true; good_ = last_ = o; goodYaw_ = lastYaw_ = yaw; return {}; }
    bool moved = (o - last_).len() > .015 || ang(yaw, lastYaw_) > .03; last_ = o; lastYaw_ = yaw;
    if (moved) { if (burst_ < 0) { burst_ = t; bursts_.push_back(t); } lastMove_ = t; while (bursts_.size() && t - bursts_.front() > 60) bursts_.pop_front();
        bool dragging = t - burst_ > 1.5, again = bursts_.size() >= 3; if (dragging || again) { restored++; burst_ = -1; bursts_.clear(); last_ = good_; lastYaw_ = goodYaw_; return { true, good_, goodYaw_, dragging ? "the play space was being dragged" : "the play space was moved several times within a minute" }; } }
    else if (burst_ >= 0 && t - lastMove_ > 1) burst_ = -1;                                      // a single recentre finished
    else if (burst_ < 0 && bursts_.empty()) { good_ = o; goodYaw_ = yaw; }
    else if (burst_ < 0 && t - bursts_.back() > 60) { good_ = o; goodYaw_ = yaw; bursts_.clear(); }   // it stayed put: accept the new place
    return {};
}

// ---- body movement over a whole match ----
static double quantile(const std::deque<double>& d, double q) { if (d.empty()) return NAN; std::vector<double> v(d.begin(), d.end()); auto i = v.begin() + std::min(v.size() - 1, (size_t)(q * v.size())); std::nth_element(v.begin(), i, v.end()); return *i; }
static void keep(std::deque<double>& d, double v) { d.push_back(v); if (d.size() > 400) d.pop_front(); }
void MoveMeter::endPush() { if (pN_ >= 3 && pCan_ > .15) keep(pull, pBody_ / pCan_); pN_ = 0; pBody_ = pCan_ = 0; }
void MoveMeter::endFlight(const BodyFrame& f) {
    double T = f.t - fT_, way = (path_ - fP_).flat(); if (fT_ >= 0 && T >= .35 && way / T > 2) { double g = (fV_.y - f.vel.y) / T; if (std::fabs(path_.y - fP_.y) > .15) keep(gravity, g); keep(gain, fTop_ - fV_.flat()); if (T > 2.5 && std::fabs(g) < 2) floating++; } fT_ = -1;
}
void MoveMeter::add(const BodyFrame& f) {
    if (!f.pos.finite() || !f.vel.finite() || !f.fix.finite() || !std::isfinite(f.t + f.hand + f.mult + f.scale)) return;
    frames++; double dt = f.t - last_.t, fix = f.fix.len(), scale = std::max(.1, f.scale); if (fix > 1e-4) { corrected++; undone += fix; rowFix_ += fix; } if (f.excused) quiet_ = f.t + .5; topSpeed = std::max(topSpeed, f.vel.flat()); mult_ = std::max(1., f.mult);
    V3 step = f.pos - last_.pos - last_.fix; bool broken = !have_ || dt <= 0 || dt > .1 || step.len() > 1 || f.t < quiet_; if (!have_ || dt > 0) { last_ = f; } else return; have_ = true;
    if (broken) { pN_ = 0; pBody_ = pCan_ = 0; fT_ = -1; b_.clear(); binN_ = 0; binHand_ = 0; binT_ = f.t; path_ = {}; }
    else {
        path_ = path_ + step; double before = prev_.len();
        // While a hand holds on, the body travels as far as the hand pulls, or keeps the speed it had.
        if (f.touch > 0) { pN_++; pBody_ += step.len(); pCan_ += std::max({ f.hand * scale, before, 0. }) * dt; } else endPush();
        // In the air there is only gravity. A landing or a wall ends the flight.
        bool bump = f.vel.y - prev_.y > .8; if (f.touch == 0 && !bump) { if (fT_ < 0) { fT_ = f.t; fV_ = f.vel; fP_ = path_; fTop_ = f.vel.flat(); } fTop_ = std::max(fTop_, f.vel.flat()); } else { if (fT_ >= 0) { BodyFrame e = f; e.vel = prev_; e.t = f.t - dt; endFlight(e); } fT_ = -1; }
    }
    prev_ = f.vel; binHand_ += f.hand; binN_++;
    if (f.t - binT_ < 1 / 30.) return;
    if (rows_.size() < (4u << 20)) rows_ += fmt("%.3f,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%.2f,%d,%d,%.3f\r\n", f.t, f.pos.x, f.pos.y, f.pos.z, f.vel.x, f.vel.y, f.vel.z, f.hand, f.touch, f.excused, rowFix_); rowFix_ = 0;
    b_.push_back({ f.t, path_, binHand_ / binN_ * scale }); binT_ = f.t; binHand_ = 0; binN_ = 0; if (b_.size() > 13) b_.pop_front(); if (b_.size() < 13) return;
    // A launch: the body is suddenly faster and at its peak. Compared with the fastest the hands were just before, the way it was
    // measured on the recorded scrim.
    auto v = [&](size_t i) { return (b_[i + 1].p - b_[i - 1].p) * (1 / (b_[i + 1].t - b_[i - 1].t)); }; const size_t i = 10; double now = v(i).flat(), low = 1e9, h = 0; if (now < 3 || now < v(i - 1).flat() || now < v(i + 1).flat() || b_[i].t - lastLaunch_ < .2) return;
    for (size_t j = i - 6; j < i; j++) low = std::min(low, v(j).flat()); if (now - low < 2) return; for (size_t j = i - 9; j <= i; j++) h = std::max(h, b_[j].hand); lastLaunch_ = b_[i].t; keep(launch, v(i).len() / std::max(.5, h));
}
std::vector<Finding> MoveMeter::check() {
    std::vector<Finding> out; auto say = [&](int i, bool bad, const char* kind, const char* text, double w, Evidence ev) { if (bad && !said_[i]) { said_[i] = true; out.push_back({ kind, "game:movement", text, w, std::move(ev) }); } };
    double p = quantile(pull, .5), l = quantile(launch, .5), l9 = quantile(launch, .9), k = std::max(1., mult_ / 1.3); auto n = [](size_t x) { return std::to_string(x); };
    say(0, pull.size() >= 60 && p > 1.12, "pull-pattern", "Over many pushes the body travels farther than the hands pull it (small pull mod)", .5, { {"body per hand distance", fmt("%.2f, normal is up to 1.0", p)}, {"pushes", n(pull.size())} });
    // Limits: eight players in a recorded scrim measure 0.57 to 0.64 and 0.78 to 0.83 with this very code.
    say(1, launch.size() >= 100 && (l > .82 * k || l9 > 1.05 * k), "boost-pattern", "Over many jumps the body leaves faster than the hands explain (small speed boost)", .5, { {"usual", fmt("%.2f of hand speed, recorded players 0.57 to 0.64", l)}, {"fastest tenth", fmt("%.2f, recorded players 0.78 to 0.83", l9)}, {"jumps", n(launch.size())} });
    say(2, gravity.size() >= 15 && quantile(gravity, .5) < 6.5, "low-gravity", "The player falls slower than gravity allows", .4, { {"measured", fmt("%.1f m/s2, normal is 9.8", quantile(gravity, .5))}, {"flights", n(gravity.size())} });
    say(3, gain.size() >= 15 && quantile(gain, .5) > 2.5, "air-speed", "The player keeps getting faster in the air without touching anything", .4, { {"usual gain", fmt("%.1f m/s", quantile(gain, .5))}, {"flights", n(gain.size())} });
    say(4, floating >= 5, "floating", "The player keeps gliding for seconds without falling or touching anything", .4, { {"times", std::to_string(floating)} }); return out;
}
std::string MoveMeter::summary() const {
    auto f = [](double v) { return std::isnan(v) ? std::string("not measured") : fmt("%.2f", v); };
    return fmt("%d frames, top speed %.1f m/s, %d corrected (%.1f m). ", frames, topSpeed, corrected, undone) + fmt("Pushes %zu: body per hand distance ", pull.size()) + f(quantile(pull, .5)) + fmt(". Jumps %zu: speed per hand speed ", launch.size()) + f(quantile(launch, .5)) + ", fastest tenth " + f(quantile(launch, .9)) + fmt(". Flights %zu: gravity ", gravity.size()) + f(quantile(gravity, .5)) + ", speed gained " + f(quantile(gain, .5)) + fmt(", floating %d", floating);
}
std::string MoveMeter::takeRows() { return std::exchange(rows_, {}); }
}
