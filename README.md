# Anarchy Checker v3

Anti-cheat and forensic checker for Gorilla Tag on SteamVR. One native Windows program (C++20, Dear ImGui) plus a small C#
guard that runs inside the game.

| Part | Where | Does |
| --- | --- | --- |
| Checker | `src/` | Checks the PC, starts the game, locks it, verifies code in memory, watches SteamVR, writes the sealed log |
| In-game guard | `plugin/Anarchy.Guard` | Holds game values, undoes play space abuse and pull mods, drops impossible tags |
| Referee | `src/net`, `src/app/host.cpp` | `AnarchyHost.exe`: players log in, the referee sees each player's findings live |
| Forensics | `src/forensics` | 27 sources in Windows, joined into findings with a grade |
| Rules | `src/core/policy.h`, `src/core/vrsettings.cpp`, `plugin/Anarchy.Guard/Logic.cs` | The policy. Compiled in, no settings file |


**Playing on a standalone Quest?** See [Anarchy Quest](https://github.com/Verqs000/ANARCHY-QUEST): a referee's host, a player's program and a headset app.

## Referee

1. **Referee:** open the host and press *Start hosting*. Send the join code to the players.
2. **Player:** open the *Referee* page, type a name, paste the code, press *Log in*. The referee presses *Let in*. Known players can come straight in.
3. The referee sees each player's checks, findings and live state, can ask for a deep scan, and can save a report or ban someone.

There is no paid server. The referee's PC takes the connections itself and asks the router to open one port (TCP 47821). If the router
refuses, forward that TCP port by hand. Each player has a permanent ID: a key made on their PC, so nobody can log in as somebody else. A new
Windows account or PC gives a new ID; the host then points out a name or Steam account it knows under another ID. The Steam account is read from
the player's PC, not confirmed by Steam.

**Unknown SteamVR drivers** (a driver decides where the hands are) are flagged. The official ALVR releases are recognised by exact content. For any
other, the referee can press *Allow* under *Before the match*; it counts for that exact file and only while the player is logged in to that referee.

**Discord:** paste a channel's webhook address in the host to get a message when players log in, start, finish, go silent or have a strong finding.
File paths are never sent.

## Fake signatures
Anyone can make a certificate called "Valve Corp." and tell their own PC to believe it. The checker therefore looks at who vouches for a signature in
the end: it has to be on Microsoft's own signed list of public certificate makers, not only on this PC. Added certificates are listed in the deep scan.

## Updates
The programs ask GitHub once per start whether there is a newer release and then show an *Update* button. Nothing is installed without a click, and
never during a match. The download is compared with the SHA-256 GitHub gives for it before it replaces the old program.

## Injectors and USB
Injectors are caught by what they leave in the game, not by name, whether the cheat is written in C++, C# or anything else: an unknown library, a library
copied in without Windows knowing, one whose name and header were wiped (its list of Windows functions gives it away), threads without a file, changed
code and redirected function pointers. Libraries loaded through Windows start-up hooks and OpenXR layers are checked before the match.

For USB it reports unknown programs that run from a stick, a stick pulled out while its program still runs, programmable boards that act as a keyboard, and
everything plugged in during the match. The deep scan also lists such boards used earlier.

## Lag switches
The checker notices the network card being switched off, the cable or Wi-Fi dropping again and again, firewall rules that cut the game off (switched
off again at once), programs with a packet catcher, and moments where nothing arrives while the PC keeps sending. Scripts are judged by what they do,
not by their name, and lag switch scripts are ended during a match. Connection trouble alone only flags a player and never closes the game.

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
