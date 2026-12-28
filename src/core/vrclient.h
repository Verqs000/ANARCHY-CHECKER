// A background connection to SteamVR (never starts it). Shared by the settings guard and the tracking guard.
#pragma once
#include "motion.h"
#include "engine.h"
#include "vrsettings.h"
namespace anarchy {
class VrClient {
public:
    static VrClient& get(); bool connect(const std::wstring& openvrDll, TrustService& trust); void close(); bool connected(); std::string error();
    bool poses(Pose& head, Pose (&hand)[2]); bool origin(float (&m)[3][4]); bool restoreOrigin(const float (&m)[3][4]);
    struct Device { int cls; std::string system, serial, model, maker; bool ok; }; std::vector<Device> devices();
    bool set(const VrFix& f); double refreshRate(); std::optional<double> number(const std::string& section, const std::string& key, bool isBool);
private: std::recursive_mutex m_; void *sys_ = nullptr, *set_ = nullptr, *chap_ = nullptr; HMODULE lib_ = nullptr; std::string err_;
};
bool processRunning(const wchar_t* name);
}
