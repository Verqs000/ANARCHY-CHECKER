# Limits

- No program on a player's own PC can stop every cheat. A cheat in the Windows kernel, a DMA card with a second PC, or a player who
  controls Windows completely can stay hidden. The checker looks for traces of these (stray kernel threads, abused drivers, odd PCI
  devices) but cannot promise to find them.
- A USB board can pretend to be an ordinary brand of keyboard, and a DMA card can carry the ID of an ordinary card. Then only what they do afterwards can be noticed.
- Unknown boards are flagged, never punished: honest projects and home-made trackers use the same ones.
- Unsigned SteamVR files are compared with the lists Steam keeps on the PC. Somebody who rewrites those lists with care could hide a changed file.
- There is no kernel driver. An unsigned one would need test signing, which makes the PC easier to cheat on.
- Tag checks cover tags this PC sends or handles as room master. Another player who runs no checker is not covered.
- The names of Gorilla Tag's tag methods and some fields have not been checked against the current game. The Protection page shows
  what the guard could not find.
- Movement, tag and prediction limits come from simulated play. They undo and flag, but never close the game by themselves, and need tuning with real players before anyone is punished for them.
- A switch in the network cable, a second PC or a changed router can cause lag that looks like bad internet. The checker counts and shows it; it cannot prove who did it.
- Connection stops are read from the whole PC's traffic, so another program that is downloading over UDP can hide one.
- A player controls their own PC, so a rewritten checker could report good news to the referee. The Steam account shown is what that PC says.
- The referee's PC must be reachable from the internet. Behind a provider that shares one address between customers, players outside the referee's own network cannot connect without a VPN such as Tailscale.
- The exe is not code-signed. SmartScreen or an antivirus may warn about it until it is.

- The short list of known cheats is made of exact file marks. A new or rebuilt cheat is not on it; the general checks have to find that one.
- Updates are only as safe as the GitHub account that publishes them: the check stops a damaged download, not a stolen account.
- An allowed SteamVR driver is trusted completely. The referee should compare its SHA-256 with the official download first.
- A certificate maker is checked against Microsoft's list. A real certificate that was stolen or bought by a cheat maker still shows as signed; such programs are flagged only by what they do.

## Not included
A kernel driver (see above), and scanning code that is injected into SteamVR or the game: both can make the game crash or the PC less safe.

## Checked against real play

The in-game rules were replayed over one recorded scrim (41 minutes, 8 players, 232 player-minutes, 30 frames a second, seen from another PC).

- **Tags:** 37 player tags. The first limits refused one of them; the current limits refuse none. A tag from further away than about 2 m plus the lag allowance is still refused.
- **Pull and speed rule:** seven of the eight players were corrected 6 to 15 times altogether. One was corrected 18 to 118 times, depending on the speed limit assumed. The recording cannot show whether that is style, network smoothing or a mod.
- **Speed boosts, live rule:** no real player was slowed down in 220 player-minutes. With every movement made 1.6 times as fast, most of the clearly too fast jumps were slowed; at 1.3 times almost none were.
- **Speed boosts, whole-match rule:** the eight players measure 0.57 to 0.64 (usual) and 0.78 to 0.83 (fastest tenth) of hand speed. All stay clean. Made 1.3 times as fast, seven of the eight are flagged; at 1.4 times all eight; at 1.2 times none.
- **Pull mods:** the recording does not say when a hand touches something, so the forecast was only tested on simulated play. There, 40 minutes of honest play is never touched, about 70% of a 5 cm per frame pull is undone and 88% of a 10 cm one. A 1 to 2 cm pull is mostly not undone; from 2 cm it shows in the whole-match rule.
- **Not yet proven in the real game:** the forecast needs Gorilla Tag's own "hand is touching" state. If the game does not have it under a known name, or it turns out to be wrong, the forecast switches itself off, says so, and only the older, coarser rule stays (it undid about 9% of 20 cm steps and 34% of 35 cm steps at 30 frames a second).
- **Few recordings:** all speed limits rest on one scrim. More players are needed before anyone is punished for a movement flag alone.
- **Not covered by recordings:** predictions, raw controller reach, play space abuse, and anything that needs the real game running.
