# Anarchy Quest

A checker for Gorilla Tag on a standalone Meta Quest. It has three parts:

| Part | Who runs it | What it does |
|---|---|---|
| `AnarchyQuestHost.exe` | the referee | Hosts the table: every player, live, with findings |
| `AnarchyQuest.exe` | each player | Checks and cleans the headset over USB, starts the match, stops lag scripts on the PC, reads the result |
| Headset app | installed by the player's program | Guards the match inside the headset, with no cable |

## A match

1. **Referee:** open the host, press *Start hosting*, send the join code to the players.
2. **Player:** turn on Developer Mode in the Meta Horizon phone app, plug the headset in, choose *Allow* in the headset.
3. Type a name, paste the join code, press *Start protected match*, then unplug and play. Leave the program open.
4. Afterwards press *End match* in the headset, plug it in, press *Collect result*.

The headset's debug connection is off during the match. It comes back when the match ends, after a restart, or after five hours.

## What it goes after

| Method | Answer |
|---|---|
| Patched Gorilla Tag (mod menus, changed metadata, swapped Steam or Quest sign-in tickets) | Every one of these needs a changed APK, and a changed APK cannot carry the makers' signature. Refused. The game's files are also compared between players |
| Scripts that switch Wi-Fi off and on (`adb tcpip 5000`, `svc wifi`) | The debug connection they need is off. The open port is closed first, loops left in the headset are ended, the script on the PC is ended, and every Wi-Fi switch is reported to the referee |
| Hidden settings (`debug.oculus.*`) | Put back before the match and locked during it |
| Settings menu during a match | Changes to settings it recognises are put back and reported |
| Root, unlocked boot loader, Magisk | Refused |
| Frida | Looked for by port, process, file and loaded library |
| Tools with debug rights (Shizuku and similar) | Ended before the match; the apps are scored |
| Sideloaded cheats that claim to be from the store | Android also records who really started the install |
| Cheat apps under a harmless name | Every app from outside the store is opened: permissions, libraries, apps carried inside, and words in its code that only make sense in a tool aimed at the game, the headset's settings or the connection |
| APK files waiting to be installed | Found in Downloads and everywhere in shared storage, also inside archives or renamed to look like something else. Can be deleted from the Findings page |
| Apps nobody notices | Other accounts on the headset, switched-off apps, device managers, active accessibility services, and which apps may install from unknown sources |
| Apps left running in the background | Closed before the match |
| Playing through a PC (Link, Virtual Desktop, Steam Link) | Reported when opened; the PC game running is reported too |
| VPN and PC hotspot | Refused or reported |
| Uninstalling the cheat before the check | Battery history, app-use history, crash records and leftover files |

## What it cannot do

- No app can look inside another app on a headset without root, so it cannot see the game's memory. It relies on the game being the real one.
- A rooted headset that hides its root well, a changed router, or another device on the network can stay out of reach. Real proof of an untouched headset needs Meta's attestation service, which needs a registered app and a server.
- It cannot see which Steam or Meta account the game signs in with.
- A player controls their own PC. A rewritten player program could lie about the first check.
- Meta does not document how its settings menu is stored. The checker reports what it recognises; the Settings page lists what to look at by hand.

**Status:** the PC programs and all rules are tested automatically with a scripted headset. The headset app has been built and its rules tested, but it has **not yet run on a real Quest**. Turning the debug connection off, putting menu settings back and the Wi-Fi reports need a first try on real hardware.

## On the headset alone

Open *Anarchy Quest* in the headset and press *Check this headset*. It opens every app from outside the store and every app file, says why something looks wrong, and offers to uninstall it. For app files it needs to have been set up from the PC once. A protected match is always started from the PC, because only the PC can hand out the right to turn the debug connection off.

## Building

The PC programs build with the rest of the repository. The headset app is built with `quest/apk/build.sh` on Ubuntu; the result is kept in `quest/prebuilt` and is carried inside `AnarchyQuest.exe`.
