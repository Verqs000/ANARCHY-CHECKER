# Anarchy Checker v3

Anti-cheat and forensic checker for Gorilla Tag on SteamVR. One native Windows program (C++20, Dear ImGui) plus a small C#
guard that runs inside the game.

| Part | Where | Does |
| --- | --- | --- |
| Checker | `src/` | Checks the PC, starts the game, locks it, verifies code in memory, watches SteamVR, writes the sealed log |
| In-game guard | `plugin/Anarchy.Guard` | Holds game values, undoes play space abuse and pull mods, drops impossible tags |
| Forensics | `src/forensics` | 20 sources in Windows, joined into findings with a grade |
| Rules | `src/core/policy.h`, `src/core/vrsettings.cpp`, `plugin/Anarchy.Guard/Logic.cs` | The policy. Compiled in, no settings file |


**Playing on a standalone Quest?** See [Anarchy Quest](quest/README.md): a referee's host, a player's program and a headset app.

## How it follows game updates
Steam keeps a signed list of every file in each build. The checker compares the game with the list for the installed build, so a
Gorilla Tag update needs no new checker. If an update renames something the in-game guard uses, only that check switches off, and
the Protection page says which one.

## What it does to the game folder
The guard and its loader are added when a match starts, switched off for later starts as soon as the game has loaded them, and
removed when the match ends. Files that Steam lists as part of the game are never moved to quarantine.

## Extra predictions
Checked in three places: SteamVR's own settings (put back to 0; one is normal at 72 Hz), the tracking SteamVR delivers (a driver or tool that pushes poses
ahead or inflates controller speed), and the hands inside Gorilla Tag compared with the real ones. Every headset has some normal
lead, so the last two only report clearly more than that. One extra frame (about 7-14 ms) added outside the settings is too small to
tell from normal lead.

## Movement forecast
Pull mods, speed boosts and fly cheats are looked for three times, by comparing where the body is with where its speed and the
player's hands should have put it.

1. **Live, every frame (guard).** In the air only the body's own speed can move it; while a hand holds on, it goes as far as that hand
   pulls. What is ahead of that is moved back. A push that comes out much faster than the hand is slowed down.
2. **Over the match (checker).** Honest players move with nearly the same relation between hand and body. The checker measures it over
   dozens of pushes, jumps and flights, which shows cheats too small to see in one frame, low gravity and gliding.
3. **Afterwards.** Each match leaves a recording (`movement/*.csv` in the data folder, about 30 rows a second). Its hash is in the sealed
   log, the deep scan reports edited or unusual ones, and the test pack contains the last four.

These flag a player for a person to look at. They never close the game by themselves.

## Build
    cmake -G Ninja -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw.cmake    # on Linux; leave the last option out on Windows
    cmake --build build
    build/tests.exe

After changing the guard: `dotnet build plugin/Anarchy.Guard -c Release`, then copy `AnarchyGuard.dll` to `plugin/prebuilt/` and
build the checker again. The checker accepts only the exact guard it carries.

See [docs/LIMITS.md](docs/LIMITS.md) for what it cannot do and [docs/FIRST-TEST.md](docs/FIRST-TEST.md) for testing it on a real PC. The ready-made program is in `release/`.
