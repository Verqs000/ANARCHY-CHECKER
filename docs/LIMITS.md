# Limits

- No program on a player's own PC can stop every cheat. A cheat in the Windows kernel, a DMA card with a second PC, or a player who
  controls Windows completely can stay hidden. The checker looks for traces of these (stray kernel threads, abused drivers, odd PCI
  devices) but cannot promise to find them.
- There is no kernel driver. An unsigned one would need test signing, which makes the PC easier to cheat on.
- Tag checks cover tags this PC sends or handles as room master. Another player who runs no checker is not covered.
- The names of Gorilla Tag's tag methods and some fields have not been checked against the current game. The Protection page shows
  what the guard could not find.
- Movement, tag and prediction limits come from simulated play. They undo and flag, but never close the game by themselves, and need tuning with real players before anyone is punished for them.
- The exe is not code-signed. SmartScreen or an antivirus may warn about it until it is.

## Not included yet
Discord messages, a referee server connection, an admin tool, a self-updater and Quest tools.

## Checked against real play

The in-game rules were replayed over one recorded scrim (41 minutes, 8 players, 232 player-minutes, 30 frames a second, seen from another PC).

- **Tags:** 37 player tags. The first limits refused one of them; the current limits refuse none. A tag from further away than about 2 m plus the lag allowance is still refused.
- **Pull and speed rule:** seven of the eight players were corrected 6 to 15 times altogether. One was corrected 18 to 118 times, depending on the speed limit assumed. The recording cannot show whether that is style, network smoothing or a mod.
- **Known gap:** pull mods that add a little per frame while the hands swing fast are mostly missed. In this test at 30 frames a second, about 9% of added 20 cm steps and 34% of 35 cm steps was undone.
- **Not covered by recordings:** predictions, raw controller reach, play space abuse, and anything that needs the real game running.
