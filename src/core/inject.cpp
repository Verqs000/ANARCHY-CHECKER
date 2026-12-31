#include <winsock2.h>
#include "inject.h"
#include "process.h"
#include <setupapi.h>
#include <winioctl.h>
namespace anarchy {
ImportList findImportList(const Bytes& m, u64 base, const std::function<int(u64)>& lib) {
    ImportList best; int n = 0, empty = 0; std::set<int> libs; u64 from = 0; auto done = [&] { if (n >= 12 && libs.size() >= 2 && n > best.functions) best = { from, n, (int)libs.size() }; n = empty = 0; libs.clear(); };
    for (size_t i = (8 - (base & 7)) & 7; i + 8 <= m.size(); i += 8) { u64 v; memcpy(&v, &m[i], 8); if (!v) { if (n && ++empty > 1) done(); continue; } int l = v >> 47 || v < 0x10000 ? -1 : lib(v); if (l < 0) { if (n) done(); continue; } if (!n) from = base + i; empty = 0; n++; libs.insert(l); } done(); return best;
}
bool readUsbId(const std::string& t, UsbDevice& d) { auto u = lower(t); auto v = u.find("vid_"), p = u.find("pid_"); if (v == std::string::npos || p == std::string::npos || v + 8 > u.size() || p + 8 > u.size()) return false; d.vendor = u.substr(v + 4, 4); d.product = u.substr(p + 4, 4); return true; }
std::vector<UsbDevice> usbDevices(bool present) {
    std::map<std::string, UsbDevice> r; for (auto e : { L"USB", L"HID" }) { HDEVINFO h = SetupDiGetClassDevsW(nullptr, e, nullptr, DIGCF_ALLCLASSES | (present ? DIGCF_PRESENT : 0)); if (h == INVALID_HANDLE_VALUE) continue; SP_DEVINFO_DATA d{}; d.cbSize = sizeof d;
        for (DWORD i = 0; SetupDiEnumDeviceInfo(h, i, &d); i++) { wchar_t b[1024]; UsbDevice x; if (!SetupDiGetDeviceInstanceIdW(h, &d, b, 1024, nullptr) || !readUsbId(U(b), x)) continue; auto prop = [&](DWORD p) { wchar_t v[512]{}; return SetupDiGetDeviceRegistryPropertyW(h, &d, p, nullptr, (BYTE*)v, sizeof v - 2, nullptr) ? std::wstring(v) : std::wstring(); }; x.name = prop(SPDRP_FRIENDLYNAME); if (x.name.empty()) x.name = prop(SPDRP_DEVICEDESC); x.keyboard = ieq(prop(SPDRP_CLASS), L"Keyboard"); auto [o, fresh] = r.emplace(x.key(), x); if (!fresh) { o->second.keyboard |= x.keyboard; if (o->second.name.empty()) o->second.name = x.name; } } SetupDiDestroyDeviceInfoList(h); }
    std::vector<UsbDevice> v; for (auto& [k, d] : r) v.push_back(d); return v;
}
std::string usbSuspicion(const UsbDevice& d, double& w) {
    static const std::map<std::string, const char*> boards{ { "2341", "Arduino" }, { "2a03", "Arduino" }, { "2e8a", "Raspberry Pi Pico" }, { "16c0", "Teensy or Digispark" }, { "16d0", "Digispark" }, { "1b4f", "SparkFun" }, { "239a", "Adafruit" } }; w = 0; if (d.vendor == "0403" && (d.product == "601f" || d.product == "601e")) { w = .4; return "has the fast USB chip that DMA cheat boards use to talk to a PC"; } if (d.vendor == "04b4" && (d.product == "00f3" || d.product == "00f1")) { w = .4; return "has a fast programmable USB chip (Cypress FX3) that some DMA cheat boards use to talk to a PC"; } auto b = boards.find(d.vendor); if (b == boards.end()) return "";
    w = d.keyboard ? .45 : .15; return std::string("is a programmable board (") + b->second + ")" + (d.keyboard ? " that acts as a keyboard, so it can type and start programs by itself" : "");
}
DriveKind usbDrive(const std::wstring& p) {
    if (p.size() < 3 || p[1] != L':') return DriveKind::None; auto t = GetDriveTypeW(p.substr(0, 2).append(L"\\").c_str()); if (t == DRIVE_REMOVABLE) return DriveKind::Stick; if (t != DRIVE_FIXED) return DriveKind::None; Handle h(CreateFileW((L"\\\\.\\" + p.substr(0, 2)).c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr)); if (!h) return DriveKind::None; STORAGE_PROPERTY_QUERY q{}; q.PropertyId = StorageDeviceProperty; q.QueryType = PropertyStandardQuery; u8 b[1024]{}; DWORD n = 0; if (!DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, b, sizeof b, &n, nullptr) || n < sizeof(STORAGE_DEVICE_DESCRIPTOR)) return DriveKind::None; return ((STORAGE_DEVICE_DESCRIPTOR*)b)->BusType == BusTypeUsb ? DriveKind::Disk : DriveKind::None;
}
std::vector<UsbProgram> usbPrograms() { std::vector<UsbProgram> r; std::map<wchar_t, DriveKind> k; for (auto& p : processes(true)) { if (p.path.size() < 3 || p.path[1] != L':' || icontains(p.path, L"\\steamapps\\common\\")) continue; auto l = (wchar_t)towlower(p.path[0]); auto i = k.find(l); if (i == k.end()) i = k.emplace(l, usbDrive(p.path)).first; if (i->second != DriveKind::None) r.push_back({ p.pid, p.path, i->second }); } return r; }
}
