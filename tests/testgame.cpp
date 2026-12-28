// Stands in for the game: sits there until it is closed.
#include <windows.h>
extern "C" __declspec(noinline) __declspec(dllexport) int Victim(int x) { volatile int y = x * 3 + 7; return y ^ 0x55; }
int wmain(int c, wchar_t** v) { if (c > 1) LoadLibraryW(v[1]); for (int i = 0; i < 3000; i++) { Victim(i); Sleep(20); } return 0; }
