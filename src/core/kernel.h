// What can be learned about the Windows kernel from user mode. Read-only: Anarchy Checker loads no driver of its own.
#pragma once
#include "trust.h"
#include "analyze.h"
namespace anarchy {
struct SecurityState { bool known = false, testSigning = false, integrityOff = false, debugger = false; int secureBoot = -1, memoryIntegrity = -1, driverBlocklist = -1, dmaProtection = -1; };
SecurityState securityState();
struct KernelModule { std::wstring path; u64 base = 0; u32 size = 0; };
std::vector<KernelModule> kernelModules();
struct StrayThread { u64 address = 0; std::string near_; };
/// System threads whose code belongs to no driver (what a "mapped" cheat driver looks like). `judged` is false when Windows hides the addresses.
std::vector<StrayThread> strayKernelThreads(const std::vector<KernelModule>& mods, bool& judged);
struct ServiceEntry { std::wstring name, image; u32 type = 0, start = 0; i64 changed = 0; };
std::vector<ServiceEntry> driverServices();
std::vector<std::string> abusedDevices();              // devices only a known-exploitable driver creates
struct PciDevice { std::wstring id, name; std::string vendor, device; u32 problem = 0; bool noDriver = false; };
std::vector<PciDevice> pciDevices(); std::string dmaSuspicion(const PciDevice& d, double& weight);
}
