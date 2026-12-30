#include "modules.h"
#include "../core/inject.h"
#include "../core/analyze.h"
namespace anarchy {
namespace {
struct UsbGuard : Module {
    UsbGuard() : Module("usb-guard", "USB Devices and Drives", "Watches what is plugged in during a match: cheats started from a USB stick, sticks pulled out again, and boards that type by themselves.", 2) {}
    std::set<std::string> known, said; std::map<u32, std::pair<std::wstring, Handle>> running; DWORD drives = 0; bool first = true; int programs = 0;
    void attach(Engine&, Session&) override { known.clear(); said.clear(); running.clear(); drives = GetLogicalDrives(); first = true; programs = 0; }
    void tick(Engine& e, Session&) override {
        auto dev = usbDevices(); for (auto& d : dev) { bool fresh = known.insert(d.key()).second; if (!fresh) continue; double w = 0; auto why = usbSuspicion(d, w); auto n = d.name.empty() ? d.key() : U(d.name); Evidence ev{ { "device", d.key() }, { "name", n } }; if (w >= .3) e.report({ name, first ? "programmable-usb" : "programmable-usb-plugged-in", "usb:" + d.key(), n + " " + why + (first ? "" : ". It was plugged in during the match"), first ? w : w + .15, false, ev, {}, {} }); else if (!first) e.info(name, "usb-plugged-in", n + " was plugged in during the match" + (why.empty() ? "" : ". It " + why), ev); }
        DWORD now = GetLogicalDrives(); for (int i = 0; i < 26; i++) { bool a = drives >> i & 1, b = now >> i & 1; if (a == b) continue; std::wstring l{ (wchar_t)(L'A' + i), L':', L'\\' }; if (b ? usbDrive(l) != DriveKind::None : true) e.info(name, b ? "usb-drive-added" : "drive-removed", "Drive " + U(l) + (b ? " was plugged in over USB during the match" : " was taken out during the match")); } drives = now;
        for (auto& p : usbPrograms()) { auto o = running.find(p.pid); if (o != running.end() && o->second.first == p.path) continue; auto v = e.trust.evaluate(p.path); if (v.trusted() || v.kind == Trust::SignedOther) continue; programs++; running[p.pid] = { p.path, Handle(OpenProcess(SYNCHRONIZE, FALSE, p.pid)) }; auto r = analyzeFile(p.path); Evidence ev{ { "path", U(p.path) }, { "sha256", v.sha256 }, { "trust", v.detail } }; if (r.parsed) ev["analysis"] = r.summary(); e.report({ name, "runs-from-usb", "program:" + U(lower(p.path)), U(fileName(p.path)) + (p.kind == DriveKind::Stick ? " runs from a USB stick" : " runs from a USB disk") + " and nobody trusted made it", p.kind == DriveKind::Stick ? .6 : .35, false, ev, {}, {} }); }
        for (auto i = running.begin(); i != running.end();) { bool alive = i->second.second && WaitForSingleObject(i->second.second, 0) == WAIT_TIMEOUT; auto& path = i->second.first; if (!alive) { i = running.erase(i); continue; } if (!(now >> (towupper(path[0]) - L'A') & 1) && said.insert(U(path)).second) e.report({ name, "usb-pulled-out", "program:" + U(lower(path)), U(fileName(path)) + " is still running, but the USB stick it came from was pulled out", .85, false, { { "path", U(path) } }, {}, {} }); ++i; }
        first = false; e.detail(*this, fmt("%zu USB devices", dev.size()) + (programs ? fmt(" · %d unknown programs from USB", programs) : ""));
    }
    void detach(Engine&, Session&) override { running.clear(); }
};
}
std::unique_ptr<Module> makeUsbGuard() { return std::make_unique<UsbGuard>(); }
}
