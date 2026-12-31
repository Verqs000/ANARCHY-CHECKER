#include "kernel.h"
#include "process.h"
#include <setupapi.h>
#include <cfgmgr32.h>
#include <algorithm>
namespace anarchy {
using QSI = LONG(NTAPI*)(int, void*, ULONG, ULONG*); static QSI qsi() { static QSI q = ntdll<QSI>("NtQuerySystemInformation"); return q; }
SecurityState securityState() {
    SecurityState s; struct { ULONG n, o; } ci{ 8, 0 }; if (qsi()(103, &ci, 8, nullptr) >= 0) { s.known = true; s.integrityOff = !(ci.o & 1); s.testSigning = ci.o & 2; s.memoryIntegrity = (ci.o & 0x400) ? 1 : 0; }
    u8 kd[2]{}; if (qsi()(35, kd, 2, nullptr) >= 0) s.debugger = kd[0] && !kd[1]; u8 sb[2]{}; if (qsi()(145, sb, 2, nullptr) >= 0) s.secureBoot = sb[1] ? sb[0] : 0; u8 dma = 0; if (qsi()(202, &dma, 1, nullptr) >= 0) s.dmaProtection = dma;
    if (auto v = regGet(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\CI\\Config", L"VulnerableDriverBlocklistEnable")) s.driverBlocklist = v->dword(); return s;
}
std::vector<KernelModule> kernelModules() {
    std::vector<KernelModule> r; Bytes b(1 << 20); ULONG n = 0; LONG s; enablePrivilege(L"SeDebugPrivilege"); while ((s = qsi()(11, b.data(), (ULONG)b.size(), &n)) == (LONG)0xC0000004) b.resize(b.size() * 2); if (s < 0) return r;
    u32 c = rd<u32>(b.data()); for (u32 i = 0; i < c && 8 + (i + 1) * 296ull <= b.size(); i++) { const u8* p = b.data() + 8 + i * 296ull; std::string path((const char*)p + 40, strnlen((const char*)p + 40, 256)); r.push_back({ dosPath(W(path)), rd<u64>(p + 16), rd<u32>(p + 24) }); } return r;
}
std::vector<StrayThread> strayKernelThreads(const std::vector<KernelModule>& mods, bool& judged) {
    std::vector<StrayThread> r; judged = false; Bytes b(4 << 20); ULONG n = 0; LONG s; while ((s = qsi()(5, b.data(), (ULONG)b.size(), &n)) == (LONG)0xC0000004) b.resize(b.size() * 2); if (s < 0) return r;
    for (size_t at = 0; at + 256 <= b.size();) { const u8* p = b.data() + at; u32 next = rd<u32>(p), th = rd<u32>(p + 4); if (rd<u64>(p + 80) == 4) { int in = 0, total = 0; for (u32 i = 0; i < th && at + 256 + (i + 1) * 80ull <= b.size(); i++) { u64 a = rd<u64>(p + 256 + i * 80ull + 32); if (a < 0xFFFF800000000000ull) continue; total++; const KernelModule* lo = nullptr; bool hit = false; for (auto& m : mods) { if (a >= m.base && a < m.base + m.size) { hit = true; break; } if (m.base < a && (!lo || m.base > lo->base)) lo = &m; } if (hit) in++; else r.push_back({ a, lo ? U(fileName(lo->path)) : "" }); }
            judged = total >= 40 && in >= total * .95; if (!judged) r.clear(); return r; } if (!next) break; at += next; } return r;
}
std::vector<ServiceEntry> driverServices() { std::vector<ServiceEntry> r; const std::wstring root = L"SYSTEM\\CurrentControlSet\\Services"; for (auto& k : regKeys(HKEY_LOCAL_MACHINE, root)) { auto p = root + L"\\" + k; auto t = regGet(HKEY_LOCAL_MACHINE, p, L"Type"); if (!t || !(t->dword() & 3)) continue; ServiceEntry e; e.name = k; e.type = t->dword(); if (auto v = regGet(HKEY_LOCAL_MACHINE, p, L"ImagePath")) e.image = dosPath(v->str()); if (auto v = regGet(HKEY_LOCAL_MACHINE, p, L"Start")) e.start = v->dword(); if (auto w = regWriteTime(HKEY_LOCAL_MACHINE, p)) e.changed = filetimeToUnix(*w); r.push_back(e); } return r; }
std::vector<std::string> abusedDevices() { std::vector<std::string> r; for (auto d : { L"Nal", L"RTCore64", L"GIO", L"DBUtil_2_3", L"PROCEXP152_", L"EneIo", L"AsrDrv106", L"WinRing0_1_2_0_", L"PhyMemx64", L"ATSZIO", L"HwRwDrv", L"IQVW64E", L"EBIoDispatch", L"VpIo77" }) { Handle h(CreateFileW((std::wstring(L"\\\\.\\") + d).c_str(), 0, 7, nullptr, OPEN_EXISTING, 0, nullptr)); if (h || GetLastError() == ERROR_ACCESS_DENIED) r.push_back(U(d)); } return r; }
std::vector<PciDevice> pciDevices() {
    std::vector<PciDevice> r; HDEVINFO h = SetupDiGetClassDevsW(nullptr, L"PCI", nullptr, DIGCF_PRESENT | DIGCF_ALLCLASSES); if (h == INVALID_HANDLE_VALUE) return r; SP_DEVINFO_DATA d{}; d.cbSize = sizeof d;
    for (DWORD i = 0; SetupDiEnumDeviceInfo(h, i, &d); i++) { PciDevice x; wchar_t b[1024]; if (SetupDiGetDeviceInstanceIdW(h, &d, b, 1024, nullptr)) x.id = b; auto prop = [&](DWORD p) { wchar_t v[512]{}; return SetupDiGetDeviceRegistryPropertyW(h, &d, p, nullptr, (BYTE*)v, sizeof v - 2, nullptr) ? std::wstring(v) : std::wstring(); }; x.name = prop(SPDRP_FRIENDLYNAME); if (x.name.empty()) x.name = prop(SPDRP_DEVICEDESC); x.noDriver = prop(SPDRP_SERVICE).empty(); ULONG st = 0, pr = 0; if (CM_Get_DevNode_Status(&st, &pr, d.DevInst, 0) == CR_SUCCESS) x.problem = pr; auto u = lower(U(x.id)); if (auto k = u.find("ven_"); k != std::string::npos) x.vendor = u.substr(k + 4, 4); if (auto k = u.find("dev_"); k != std::string::npos) x.device = u.substr(k + 4, 4); r.push_back(x); }
    SetupDiDestroyDeviceInfoList(h); return r;
}
std::string dmaSuspicion(const PciDevice& d, double& w) { w = 0; if (d.vendor == "10ee") { w = .5; return "has the FPGA maker Xilinx's own ID, as unmodified DMA cheat cards do"; } if (d.vendor == "1172" || d.vendor == "1204" || d.vendor == "11aa" || d.vendor == "1d6c" || d.vendor == "1bb5") { w = .3; return "is a programmable (FPGA) board"; } if (d.problem == 28 || d.problem == 10) { w = .1; return "is plugged in but has no working driver"; } return {}; }
}
