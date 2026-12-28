// Does what Unity 6 does while it starts: asks Windows for functions by number instead of by name. A mod loader that takes
// the number for an address crashes the game right there, which is what checker 3.0.0 and 3.0.1 did to people's games.
#include <windows.h>
#include <winhttp.h>
#include <cstdio>
int wmain() {
    HINTERNET h = WinHttpOpen(L"test", WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr, 0); if (h) WinHttpCloseHandle(h);      // makes the program load winhttp.dll, as the game does
    wchar_t p[MAX_PATH]; GetModuleFileNameW(GetModuleHandleW(L"winhttp.dll"), p, MAX_PATH); wprintf(L"%ls\n", p); fflush(stdout);
    HMODULE m = LoadLibraryW(L"d3d12.dll"); if (!m) m = GetModuleHandleW(L"kernel32.dll");
    int found = 0; const int numbers[] = { 101, 102, 1 }; for (int i : numbers) found += GetProcAddress(m, MAKEINTRESOURCEA(i)) != nullptr;
    printf("alive %d\n", found); fflush(stdout); return 7;
}
