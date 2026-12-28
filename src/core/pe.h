// PE and .NET metadata readers. Every offset is bounds-checked: these parse files and memory a cheat may control.
#pragma once
#include "util.h"
namespace anarchy {
struct Section { std::string name; u32 rva = 0, vsize = 0, raw = 0, rawSize = 0, flags = 0; bool exec() const { return flags & 0x20000000; } bool writable() const { return flags & 0x80000000; } };
struct Pe {
    bool is64 = false, managed = false, dll = false; u16 machine = 0; u32 sizeOfImage = 0, sizeOfHeaders = 0, timestamp = 0, entry = 0; u64 imageBase = 0;
    struct Dir { u32 rva = 0, size = 0; } dir[16]; std::vector<Section> sections;
    u32 rawExtent = 0;
    static std::optional<Pe> parse(const u8* p, size_t n);
    u32 rvaToRaw(u32 rva) const;                                    // 0 = not in file
    const Section* sectionAt(u32 rva) const;
};
struct Import { std::string dll, name; u32 iatRva = 0; };
std::vector<Import> imports(const Bytes& file, const Pe& pe);
std::map<std::string, u32> exports(const Bytes& file, const Pe& pe);  // name -> rva (forwarders skipped)
/// The section as the loader would lay it out at `base` (relocations applied). Empty when it cannot be built.
Bytes relocatedSection(const Bytes& file, const Pe& pe, const Section& s, u64 base);
/// Byte ranges (rva) inside executable sections the loader or runtime legitimately changes (import table, guard-CF pointers).
std::vector<Pe::Dir> mutableRanges(const Bytes& file, const Pe& pe);

/// Reads assembly identity, references and method bodies of a .NET image.
struct Clr {
    std::string name, mvid; bool isAssembly = false;
    std::vector<std::string> assemblyRefs, typeRefs, memberRefs, pinvokes, pinvokeModules, userStrings;
    std::vector<std::string> methodHashes;                           // IL with metadata tokens blanked
    std::vector<std::string> methodNames;
    std::map<size_t, Bytes> startupIl;                                // raw IL of static constructors, by method index
    static std::optional<Clr> parse(const Bytes& image, bool methods = false);   // file layout
};
/// Accepts an in-memory copy of a trusted assembly in which only the mod loader's start-up hook was added.
/// Returns "" when acceptable, otherwise the reason it is not.
std::string loaderPatchProblem(const Clr& trusted, const Clr& loaded);
std::string loaderHelperProblem(const Clr& c, size_t size);
/// What an assembly that exists only in memory is. The memory manager leaves half-overwritten copies of honest files lying
/// around, so something that is recognisably a copy of one is shown to a person and never closes the game.
struct MemoryAssembly { enum Kind { Fine, Copy, Foreign } kind = Foreign; std::string why; };
MemoryAssembly judgeMemoryAssembly(const Clr& loaded, size_t size, const Clr* trusted, bool loaderInstalled);
}
