# Test guide

You need Windows 10 or 11, SteamVR, the Steam version of Gorilla Tag, and about 30 minutes. Use a private room.
This is a first test build. It puts files into the Gorilla Tag folder, changes SteamVR settings that break the league rules, and
closes the game when it thinks it found tampering. Remove BepInEx and other mods first.

1. Download `release/AnarchyChecker.exe`. It is not code-signed, so Windows will warn about it. Compare its SHA-256 with
   `release/SHA256.txt` (`Get-FileHash AnarchyChecker.exe`). If your antivirus blocks it, stop and send its message. Do not turn the antivirus off.
2. Close Gorilla Tag. Start the checker and press **Run checks**, then **Start protected match**.
3. Play normally for 20 minutes: climb, wall run, branch jump, snap and smooth turn, swim, get launched, tag, get tagged, lean, recentre once.
   Watch for stutter or being moved when you should not be.
4. Walk about two metres across your room: the game should hold you back.
5. Close the game, but **leave the checker open**. On the Dashboard, write down anything odd and press **Export test pack**. It runs a scan first.
6. Send the zip that appears on your desktop. That is all that is needed.
7. The guard is taken out of the game folder when the match ends. If the game does not start, press **Clean install > Repair Gorilla Tag**.

The zip leaves out your Windows user name and PC name, but it lists programs and files from your PC. Look through it first and send it privately.
