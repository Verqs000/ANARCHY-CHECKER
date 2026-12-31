// Judges a program by what it can do and what it is aimed at. No cheat names are involved, so a renamed or brand-new tool
// is treated exactly like a known one.
#pragma once
#include "trust.h"
namespace anarchy {
struct FileRisk {
    bool parsed = false, managed = false, driver = false, packed = false;
    std::vector<std::string> can;                 // abilities: "write into other programs", "start code in other programs", ...
    std::vector<std::string> aimedAt;             // targets:   "Gorilla Tag", "SteamVR tracking", "Unity Mono", ...
    bool injects = false, loadsDrivers = false, reads = false;
    std::string known;                            // a cheat recognised by its exact content or build
    std::string builtWith;                        // a browser engine or language runtime that brings these abilities along
    double weight = 0; std::string summary() const;
};
FileRisk analyzeFile(const std::wstring& path);
FileRisk analyzeBytes(const Bytes& file);
}
