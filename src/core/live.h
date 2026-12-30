// Small shared state between modules and the UI.
#pragma once
#include "motion.h"
#include <atomic>
namespace anarchy {
struct Live {
    std::mutex m; TrackAnalyzer track; PredMeter preds;                       // guarded by m
    std::atomic<bool> vr{ false }, guardConnected{ false }; std::atomic<int> baseStations{ -1 }, settingsReverted{ 0 }, spaceRestored{ 0 }, valuesReverted{ 0 }, movesUndone{ 0 }, tagsBlocked{ 0 }, lagStalls{ 0 }, netOff{ 0 };
    std::string guardStatus, headset; double hz = 0, shown = 0;                         // guarded by m
    void reset() { std::lock_guard l(m); track = {}; preds = {}; vr = false; guardConnected = false; baseStations = -1; settingsReverted = spaceRestored = valuesReverted = movesUndone = tagsBlocked = lagStalls = netOff = 0; guardStatus.clear(); }
};
inline Live& live() { static Live l; return l; }
}
