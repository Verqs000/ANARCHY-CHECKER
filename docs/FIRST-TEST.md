# Test guide

You need Windows 10 or 11, SteamVR, the Steam version of Gorilla Tag, and about 30 minutes. Use a private room.
This is a first test build. It puts files into the Gorilla Tag folder, changes SteamVR settings that break the league rules, and
closes the game when it thinks it found tampering. Remove BepInEx and other mods first.

1. Download `release/AnarchyChecker.exe`. It is not code-signed, so Windows will warn about it. Compare its SHA-256 with
   `release/SHA256.txt` (`Get-FileHash AnarchyChecker.exe`). If your antivirus blocks it, stop and send its message. Do not turn the antivirus off.
2. Close Gorilla Tag. Start the checker and press **Run checks**. Take a screenshot if anything is red or orange.
3. Press **Start protected match**. After two minutes in the game, open **Protection** and take a screenshot.
4. Play normally for 20 minutes: climb, wall run, branch jump, snap and smooth turn, swim, get launched, tag, get tagged, lean, recentre once.
   Watch for stutter or being moved. The Dashboard counters should stay at 0; note what you were doing when one rises.
5. Take a screenshot of **SteamVR rules** while playing. It shows the measured prediction.
6. Walk about two metres across your room: the game should hold you back.
7. Close the game normally. Open **Forensics**, run a deep scan, and press **Save report**.
8. To clean up: **Diagnostics > Remove guard from the game folder**.

## Send back
- The report from step 7 (`%LOCALAPPDATA%\AnarchyChecker\reports`)
- The screenshots, your headset, refresh rate and graphics card, and whether it stuttered
- `%LOCALAPPDATA%\AnarchyChecker\last-crash.txt`, if it exists

The report lists programs and file paths from your PC, including your Windows user name. Read it first and send it privately.
