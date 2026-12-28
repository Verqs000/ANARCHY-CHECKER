// A harmless library with the shape of an injector, so the capability check has something to find.
#include <windows.h>
extern "C" __declspec(dllexport) void Never(unsigned long pid) {
    if (!pid || FindWindowW(nullptr, L"Gorilla Tag") != nullptr) return; HANDLE h = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid); void* p = VirtualAllocEx(h, nullptr, 64, MEM_COMMIT, PAGE_READWRITE); WriteProcessMemory(h, p, "x", 1, nullptr); CreateRemoteThread(h, nullptr, 0, (LPTHREAD_START_ROUTINE)LoadLibraryA, p, 0, nullptr); }
