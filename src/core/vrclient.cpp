#include "vrclient.h"
#include <openvr/openvr_capi.h>
namespace anarchy {
#define LOCK std::lock_guard l(m_)
#define SYS ((VR_IVRSystem_FnTable*)sys_)
#define SETT ((VR_IVRSettings_FnTable*)set_)
#define CHAP ((VR_IVRChaperoneSetup_FnTable*)chap_)
VrClient& VrClient::get() { static VrClient c; return c; }
bool processRunning(const wchar_t* n) { for (auto& p : processes(false)) if (ieq(p.name, n)) return true; return false; }
bool VrClient::connected() { LOCK; return sys_; } std::string VrClient::error() { LOCK; return err_; }
bool VrClient::connect(const std::wstring& dll, TrustService& trust) {
    LOCK; if (sys_) return true; if (!processRunning(L"vrserver.exe")) { err_ = "SteamVR is not running"; return false; }
    if (!lib_) { if (!exists(dll) || !trust.evaluate(dll).trusted()) { err_ = "openvr_api.dll is missing or not verified"; return false; } lib_ = LoadLibraryExW(dll.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32); }
    auto fn = [&](const char* n) { return (void*)GetProcAddress(lib_, n); }; auto init = (uint32_t(*)(int*, int, const char*))fn("VR_InitInternal2"); auto gen = (void*(*)(const char*, int*))fn("VR_GetGenericInterface"); if (!init || !gen) { err_ = "openvr_api.dll cannot be used"; return false; }
    int e = 0; init(&e, 3, nullptr); if (e) { err_ = fmt("SteamVR refused the connection (%d)", e); return false; } auto table = [&](const char* v) { e = 0; auto p = gen((std::string("FnTable:") + v).c_str(), &e); return e ? nullptr : p; };
    sys_ = table(IVRSystem_Version); set_ = table(IVRSettings_Version); chap_ = table(IVRChaperoneSetup_Version); if (!sys_) { err_ = "this SteamVR version is not supported yet"; close(); return false; } err_.clear(); return true;
}
void VrClient::close() { LOCK; if (lib_) if (auto f = (void(*)())(void*)GetProcAddress(lib_, "VR_ShutdownInternal")) f(); sys_ = set_ = chap_ = nullptr; }
static Pose toPose(const TrackedDevicePose_t& p) { Pose r; auto& m = p.mDeviceToAbsoluteTracking.m; r.pos = { m[0][3], m[1][3], m[2][3] }; r.vel = { p.vVelocity.v[0], p.vVelocity.v[1], p.vVelocity.v[2] }; r.ok = p.bPoseIsValid && p.eTrackingResult == 200; return r; }
bool VrClient::poses(Pose& head, Pose (&hand)[2]) { LOCK; if (!sys_) return false; TrackedDevicePose_t p[64]{}; SYS->GetDeviceToAbsoluteTrackingPose((ETrackingUniverseOrigin)2, 0, p, 64); head = toPose(p[0]); for (int i = 0; i < 2; i++) { auto d = SYS->GetTrackedDeviceIndexForControllerRole((ETrackedControllerRole)(i + 1)); hand[i] = d < 64 ? toPose(p[d]) : Pose{}; } return true; }
bool VrClient::origin(float (&m)[3][4]) { LOCK; if (!sys_) return false; auto x = SYS->GetRawZeroPoseToStandingAbsoluteTrackingPose(); memcpy(m, x.m, sizeof m); return true; }
bool VrClient::restoreOrigin(const float (&m)[3][4]) {      // m = raw -> standing; SteamVR stores the inverse
    LOCK; if (!chap_) return false; HmdMatrix34_t inv{}; for (int r = 0; r < 3; r++) { for (int c = 0; c < 3; c++) inv.m[r][c] = m[c][r]; inv.m[r][3] = -(m[0][r] * m[0][3] + m[1][r] * m[1][3] + m[2][r] * m[2][3]); }
    CHAP->RevertWorkingCopy(); CHAP->SetWorkingStandingZeroPoseToRawTrackingPose(&inv); return CHAP->CommitWorkingCopy((EChaperoneConfigFile)1, false); }
std::vector<VrClient::Device> VrClient::devices() { LOCK; std::vector<Device> r; if (!sys_) return r; TrackedDevicePose_t p[64]{}; SYS->GetDeviceToAbsoluteTrackingPose((ETrackingUniverseOrigin)1, 0, p, 64);
    for (uint32_t i = 0; i < 64; i++) { int c = SYS->GetTrackedDeviceClass(i); if (!c || !SYS->IsTrackedDeviceConnected(i)) continue; auto s = [&](int prop) { char b[256]{}; ETrackedPropertyError e; SYS->GetStringTrackedDeviceProperty(i, (ETrackedDeviceProperty)prop, b, sizeof b, &e); return std::string(b); }; auto sys = s(1054); r.push_back({ c, sys.empty() ? s(1000) : sys, s(1002), s(1001), s(1005), p[i].bPoseIsValid != 0 }); } return r; }
bool VrClient::set(const VrFix& f) { LOCK; if (!set_) return false; auto S = f.section, K = f.key; EVRSettingsError e = (EVRSettingsError)0; if (f.remove) SETT->RemoveKeyInSection(S.data(), K.data(), &e); else if (f.want.is_boolean()) SETT->SetBool(S.data(), K.data(), f.want.get<bool>(), &e); else if (f.want.is_number_integer()) { if (K == "preferredRefreshRate" || K == "resolutionScale") { SETT->SetFloat(S.data(), K.data(), f.want.get<float>(), &e); if (e) SETT->SetInt32(S.data(), K.data(), f.want.get<int>(), &e); } else SETT->SetInt32(S.data(), K.data(), f.want.get<int>(), &e); } else if (f.want.is_number()) SETT->SetFloat(S.data(), K.data(), f.want.get<float>(), &e); else SETT->SetString(S.data(), K.data(), f.want.get<std::string>().data(), &e); return e == 0; }
std::optional<double> VrClient::number(const std::string& s, const std::string& k, bool b) { LOCK; if (!set_) return {}; EVRSettingsError e = (EVRSettingsError)0; auto S = s, K = k; double v = b ? SETT->GetBool(S.data(), K.data(), &e) : SETT->GetFloat(S.data(), K.data(), &e); if (e) return {}; return v; }
double VrClient::refreshRate() { LOCK; if (!sys_) return 0; ETrackedPropertyError e; return SYS->GetFloatTrackedDeviceProperty(0, (ETrackedDeviceProperty)2002, &e); }
}
