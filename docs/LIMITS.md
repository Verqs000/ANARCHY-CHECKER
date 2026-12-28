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
