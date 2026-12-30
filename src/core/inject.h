// Traces of injectors that hide: code copied into a program with its header wiped, and things plugged into USB.
#pragma once
#include "util.h"
namespace anarchy {
/// Every injected library needs Windows' functions, so a list of their addresses comes with it, even when header and name are wiped.
/// Code that a game's own engine makes while running has no such list. `library`: which Windows library an address is code of, -1 for none.
struct ImportList { u64 at = 0; int functions = 0, libraries = 0; bool found() const { return functions >= 12 && libraries >= 2; } };
ImportList findImportList(const Bytes& mem, u64 base, const std::function<int(u64)>& library);

struct UsbDevice { std::string vendor, product; std::wstring name; bool keyboard = false; std::string key() const { return vendor + ":" + product; } };
std::vector<UsbDevice> usbDevices(bool present = true);                                        // false: also everything plugged in before
bool readUsbId(const std::string& instance, UsbDevice& d);                                 // from "USB\VID_2E8A&PID_0003\..."
/// What a device could be used for in a cheat. "" for ordinary ones. These boards are also used for honest projects and home-made trackers.
std::string usbSuspicion(const UsbDevice& d, double& weight);
enum class DriveKind { None, Stick, Disk }; DriveKind usbDrive(const std::wstring& path);        // Stick: removable, Disk: a hard disk or SSD on USB
struct UsbProgram { u32 pid = 0; std::wstring path; DriveKind kind = DriveKind::None; }; std::vector<UsbProgram> usbPrograms();      // running from USB; Steam libraries left out
}
