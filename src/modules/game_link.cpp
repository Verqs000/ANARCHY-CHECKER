// The other end of the in-game guard. What the guard says is evidence, not truth: values are read a second time from outside,
// and a guard that goes quiet counts against the session.
#include "modules.h"
#include "../core/live.h"
#include "../core/policy.h"
#include "../core/session.h"
#include <sddl.h>
#include <deque>
namespace anarchy {
namespace {
std::vector<std::string> split(const std::string& s) { std::vector<std::string> r; size_t a = 0; for (size_t i; (i = s.find('\t', a)) != std::string::npos; a = i + 1) r.push_back(s.substr(a, i - a)); r.push_back(s.substr(a)); return r; }
double D(const std::string& s) { return s.empty() ? NAN : strtod(s.c_str(), nullptr); }
struct GameLink : Module {
    GameLink() : Module("game-link", "In-Game Guard", "Runs inside Gorilla Tag: holds game values, undoes play space abuse and pull mods, drops impossible tags, and reports other mods.", .25) {}
    Handle pipe; OVERLAPPED ov{}; Handle ev; bool pending = false, connected = false, hello = false, quit = false; std::string buf; char rb[8192]; double lastBeat = 0, lastSeen = 0; std::string version, missing; int tagHooks = -1; bool player = false, saidLate = false, saidQuiet = false, saidTags = false;
    struct Watch { u64 at; float good; bool fixed; int bad = 0; }; std::map<std::string, Watch> watch; std::deque<std::pair<double, bool>> far_[2], beyond[2]; bool saidFar = false, saidBeyond = false, stood = false; MoveMeter move; std::wstring record; Handle rec; std::string recHead; double nextMove = 0; std::vector<std::string> moveFound;
    bool open() {
        std::wstring sid; HANDLE t; if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) { Handle o(t); Bytes b(256); DWORD n; LPWSTR s; if (GetTokenInformation(t, TokenUser, b.data(), 256, &n) && ConvertSidToStringSidW(((TOKEN_USER*)b.data())->User.Sid, &s)) { sid = s; LocalFree(s); } }
        auto sd = L"D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGW;;;" + sid + L")S:(ML;;NW;;;ME)"; SECURITY_ATTRIBUTES sa{ sizeof sa, nullptr, FALSE }; ConvertStringSecurityDescriptorToSecurityDescriptorW(sd.c_str(), 1, &sa.lpSecurityDescriptor, nullptr);
        pipe = Handle(CreateNamedPipeW(L"\\\\.\\pipe\\AnarchyGuard", PIPE_ACCESS_INBOUND | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE, PIPE_REJECT_REMOTE_CLIENTS, 1, 0, 65536, 0, &sa)); if (sa.lpSecurityDescriptor) LocalFree(sa.lpSecurityDescriptor); return (bool)pipe;
    }
    void listen() { ov = {}; ov.hEvent = ev; ResetEvent(ev); connected = false; if (ConnectNamedPipe(pipe, &ov) || GetLastError() == ERROR_PIPE_CONNECTED) SetEvent(ev); pending = true; }
    void attach(Engine&, Session& s) override { ev = Handle(CreateEventW(nullptr, TRUE, FALSE, nullptr)); hello = quit = stood = saidTags = saidLate = saidQuiet = saidFar = saidBeyond = player = false; buf.clear(); watch.clear(); tagHooks = -1; for (int i = 0; i < 2; i++) { far_[i].clear(); beyond[i].clear(); } lastSeen = 0; move = {}; moveFound.clear(); rec.reset(); record.clear(); nextMove = 0; if (!open()) throw std::runtime_error("another program is using the guard's connection"); listen(); (void)s; }
    void reach(Engine& e, const std::vector<std::string>& p) {
        double t = nowSeconds(); bool excused = p[8] == "1"; for (int i = 0; i < 2; i++) { double c = D(p[1 + i]), f = D(p[3 + i]), real; { std::lock_guard l(live().m); real = live().track.reachNear(t, i); } auto push = [&](std::deque<std::pair<double, bool>>& q, bool over) { q.push_back({ t, over }); while (q.size() && t - q.front().first > 2) q.pop_front(); size_t n = 0; for (auto& x : q) n += x.second; return q.size() >= 15 && t - q.front().first > 1.6 && n >= q.size() * .85; };
            if (push(far_[i], !excused && !std::isnan(real) && c - real > .3) && !saidFar) { saidFar = true; e.report({ name, "hand-moved-in-game", "game:reach", "In the game a controller is farther out than the real one (long arms or an offset cheat)", .6, false, { {"inGame", fnum(c) + " m"}, {"real", fnum(real) + " m"} }, {}, {} }); }
            if (push(beyond[i], !excused && f - c > .35) && !saidBeyond) { saidBeyond = true; e.report({ name, "hand-beyond-controller", "game:reach", "An in-game hand stays farther out than the controller that moves it", .5, false, { {"hand", fnum(f) + " m"}, {"controller", fnum(c) + " m"} }, {}, {} }); } }
    }
    void line(Engine& e, const std::string& s) {
        auto p = split(s); if (p.empty() || p[0].empty()) return; char k = p[0][0]; lastBeat = nowSeconds();
        if (k == 'H' && p.size() >= 4) { hello = true; version = p[1]; e.info(name, "guard-connected", "The in-game guard is running", { {"guard", p[1]}, {"game", p[2]}, {"unity", p[3]} }); }
        else if (k == 'B' && p.size() >= 8) { auto& l = live(); l.valuesReverted = atoi(p[1].c_str()); l.movesUndone = atoi(p[2].c_str()); l.tagsBlocked = atoi(p[3].c_str()); player = p[5] == "1"; tagHooks = atoi(p[6].c_str()); if (p[7] != missing) { missing = p[7]; if (!missing.empty()) e.info(name, "guard-partial", "A game update renamed things the guard needs; those checks are off", { {"missing", missing} }); } }
        else if (k == 'E' && p.size() >= 5) { double w = std::clamp(D(p[2]), 0., .8); if (std::isnan(w)) w = 0; if (w <= 0) { e.info(name, p[1], p[3], { {"detail", p[4]} }); return; } auto c = p[1].find(':'); auto kind = p[1].substr(0, c); std::string sub = kind == "value" ? "game:values" : kind == "patch" || kind == "plugin" ? "game:mods" : kind == "impossible-tag" ? "game:tags" : "game:movement"; if (kind == "value") kind = p[1]; e.report({ name, kind, sub, p[3], w, false, { {"detail", p[4]} }, {}, {} }); }
        else if (k == 'M' && p.size() >= 9) reach(e, p);
        else if (k == 'P' && p.size() >= 4) { std::lock_guard l(live().m); live().preds.game(D(p[1]), D(p[2]), D(p[3])); }
        else if (k == 'F' && p.size() >= 10) { auto v = [](const std::string& s) { V3 r{ NAN, NAN, NAN }; sscanf(s.c_str(), "%lf %lf %lf", &r.x, &r.y, &r.z); return r; }; move.add({ D(p[1]), v(p[2]), v(p[3]), v(p[4]), D(p[5]), atoi(p[6].c_str()), p[7] == "1", D(p[8]), D(p[9]) }); }
        else if (k == 'A' && p.size() >= 5) watch[p[1]] = { strtoull(p[2].c_str(), nullptr, 10), (float)D(p[3]), p[4] == "1" };
        else if (k == 'Q') quit = true;
    }
    void outside(Engine& e, Session& s) {                 // second opinion on the locked values, straight from the game's memory
        for (auto& [n, w] : watch) { float v; if (readMem(s.game, w.at, &v, 4) != 4) { w.bad = 0; continue; } bool bad = w.fixed ? std::fabs(v - w.good) > std::max(1e-3f, std::fabs(w.good) * .01f) : v > (n == "maxJumpSpeed" ? 14.f : 2.5f); w.bad = bad ? w.bad + 1 : 0; if (w.bad == 6) e.report({ name, "value-not-held:" + n, "game:values", "Game value " + n + " stays changed although the guard should have put it back", .7, false, { {"value", fnum(v)}, {"expected", fnum(w.good)} }, {}, {} }); }
    }
    void write(const std::string& t) { DWORD n; if (rec && !t.empty()) WriteFile(rec, t.data(), (DWORD)t.size(), &n, nullptr); }
    void movement(Engine& e, bool last) {                 // judge the match so far and keep the recording for later
        double t = nowSeconds(); if (!last && t < nextMove) return; nextMove = t + 5; for (auto& f : move.check()) { moveFound.push_back(f.kind); e.report({ name, f.kind, f.subject, f.text, f.weight, false, f.evidence, {}, {} }); } auto rows = move.takeRows(); if (rows.empty() && !last) return;
        if (!rec && !rows.empty() && record.empty()) { auto when = timeText(unixNow()); std::replace(when.begin(), when.end(), ':', '-'); record = join(movementDir(), W("Movement " + when + ".csv")); rec = Handle(CreateFileW(record.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr)); write(MoveMeter::header()); trimMovement(); }
        write(rows); if (!last || !move.frames) return; std::string found; for (auto& x : moveFound) found += (found.empty() ? "" : " ") + x; write("# " + move.summary() + "\r\n# found: " + (found.empty() ? "nothing" : found) + "\r\n"); bool had = (bool)rec; rec.reset();
        e.info(name, "movement-record", "Movement in this match: " + move.summary(), { {"recording", had ? U(fileName(record)) : "could not be saved"}, {"sha256", had ? hashFile(record).sha256 : ""} }); move = {};
    }
    void tick(Engine& e, Session& s) override {
        for (int n = 0; n < 64 && pending; n++) { if (WaitForSingleObject(ev, 0) != WAIT_OBJECT_0) break; DWORD got = 0;
            if (!connected) { GetOverlappedResult(pipe, &ov, &got, FALSE); ULONG pid = 0; GetNamedPipeClientProcessId(pipe, &pid); if (pid != s.pid) { if (pid) e.report({ name, "fake-guard", fmt("program:%lu", pid), "Another program pretended to be the in-game guard", .7, false, { {"program", U(processPath(pid))} }, {}, {} }); DisconnectNamedPipe(pipe); listen(); break; } connected = true; live().guardConnected = true; buf.clear(); watch.clear(); lastBeat = nowSeconds(); }
            else { if (!GetOverlappedResult(pipe, &ov, &got, FALSE) || !got) { DisconnectNamedPipe(pipe); live().guardConnected = false; listen(); break; } buf.append(rb, got); if (buf.size() > (1 << 20)) buf.clear(); for (size_t i; (i = buf.find('\n')) != std::string::npos;) { line(e, buf.substr(0, i)); buf.erase(0, i + 1); } }
            ov = {}; ov.hEvent = ev; ResetEvent(ev); if (!ReadFile(pipe, rb, sizeof rb, nullptr, &ov) && GetLastError() != ERROR_IO_PENDING) { DisconnectNamedPipe(pipe); live().guardConnected = false; listen(); } }
        movement(e, false);
        if (hello && !stood) { stood = true; guard::standDown(s.app.dir); }      // loaded: should the PC lose power now, the game still starts normally next time
        outside(e, s); double t = nowSeconds(); if (player && !saidTags && s.age() > 30 && tagHooks >= 0) { saidTags = true; e.info(name, "tag-check", tagHooks ? fmt("The impossible-tag check is attached to %d game method(s)", tagHooks) : std::string("The impossible-tag check could not attach: the tag methods were not found in this build")); } if (!hello && s.age() > 90 && !saidLate) { saidLate = true; e.report({ name, "guard-missing", "protection:guard", "The in-game guard never started, so in-game protection is off for this match", .6, false, {}, {}, {} }); }
        if (hello && !quit && t - lastBeat > 20 && s.alive() && !saidQuiet) { saidQuiet = true; e.report({ name, "guard-silenced", "protection:guard", "The in-game guard stopped answering while the game kept running", .75, false, {}, {}, {} }); } else if (hello && t - lastBeat < 5) saidQuiet = false;
        auto& l = live(); std::string d = !hello ? "Waiting for the game to load the guard" : fmt("Connected · %d values put back · %d moves undone · %d tags dropped", (int)l.valuesReverted, (int)l.movesUndone, (int)l.tagsBlocked) + (player && tagHooks == 0 ? " · tag check unavailable on this build" : "") + (missing.empty() ? "" : " · not found: " + missing); e.detail(*this, d, hello && (!missing.empty() || !l.guardConnected));
    }
    void detach(Engine& e, Session&) override { movement(e, true); if (pipe) { CancelIoEx(pipe, nullptr); DisconnectNamedPipe(pipe); } pending = false; pipe.reset(); live().guardConnected = false; }
};
}
std::unique_ptr<Module> makeGameLink() { return std::make_unique<GameLink>(); }
}
